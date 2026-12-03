#include "backend.h"
#include "recognize.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

#include <cmath>

namespace {
bool isWhitePiece(QChar c) { return c.isUpper() && c != '.'; }
bool sameColor(QChar a, QChar b) { return a != '.' && b != '.' && isWhitePiece(a) == isWhitePiece(b); }
int rowOf(int i) { return i / 8; }
int colOf(int i) { return i % 8; }
bool onBoard(int r, int c) { return r >= 0 && r < 8 && c >= 0 && c < 8; }
QString squareName(int i) { return QString(QChar('a' + colOf(i))) + QChar('8' - rowOf(i)); }

void appendLe32(QByteArray &b, quint32 v) {
    for (int i = 0; i < 4; ++i)
        b.append(char((v >> (8 * i)) & 0xff));
}
void appendLe16(QByteArray &b, quint16 v) {
    b.append(char(v & 0xff));
    b.append(char((v >> 8) & 0xff));
}

// A short synthesized thock: decaying sine plus a touch of noise, no assets.
QByteArray makeThock(double freq, double ms, double decay, double noise) {
    const int rate = 22050;
    const int n = int(rate * ms / 1000.0);
    QByteArray pcm;
    pcm.reserve(n * 2);
    for (int i = 0; i < n; ++i) {
        const double t = double(i) / rate;
        const double env = std::exp(-t * decay);
        const double s = std::sin(2 * M_PI * freq * t) * env * 0.55 +
                         (double(std::rand()) / RAND_MAX - 0.5) * noise * env;
        const qint16 v = qint16(qBound(-1.0, s, 1.0) * 32767);
        appendLe16(pcm, quint16(v));
    }
    QByteArray wav;
    wav.append("RIFF");
    appendLe32(wav, quint32(36 + pcm.size()));
    wav.append("WAVEfmt ");
    appendLe32(wav, 16);
    appendLe16(wav, 1);
    appendLe16(wav, 1);
    appendLe32(wav, rate);
    appendLe32(wav, rate * 2);
    appendLe16(wav, 2);
    appendLe16(wav, 16);
    wav.append("data");
    appendLe32(wav, quint32(pcm.size()));
    return wav + pcm;
}

const int knightSteps[8][2] = {{-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
const int kingSteps[8][2] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};
const int diagSteps[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
const int orthoSteps[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

int kingSquare(const QString &board, bool white) {
    const QChar king = white ? 'K' : 'k';
    for (int i = 0; i < 64; ++i)
        if (board.at(i) == king)
            return i;
    return -1;
}

QVector<Backend::Move> pseudoMoves(const QString &board, bool white, const QString &castling, int ep) {
    QVector<Backend::Move> moves;
    const QString own = white ? QStringLiteral("PNBRQK") : QStringLiteral("pnbrqk");
    for (int from = 0; from < 64; ++from) {
        const QChar piece = board.at(from);
        if (piece == '.' || !own.contains(piece))
            continue;
        const QChar kind = piece.toUpper();
        const int r = rowOf(from), c = colOf(from);
        auto push = [&](int to, QChar promo = QChar(), bool epFlag = false, bool castle = false) {
            moves.append({from, to, promo, epFlag, castle});
        };
        if (kind == 'P') {
            const int dir = white ? -8 : 8;
            const int startRow = white ? 6 : 1;
            const int promoRow = white ? 0 : 7;
            const int one = from + dir;
            if (onBoard(rowOf(one), c) && board.at(one) == '.') {
                if (rowOf(one) == promoRow)
                    for (const QChar p : QStringLiteral("QRNB")) push(one, p);
                else push(one);
                const int two = from + 2 * dir;
                if (r == startRow && board.at(two) == '.')
                    push(two);
            }
            for (const int dc : {-1, 1}) {
                const int to = from + dir + dc;
                if (!onBoard(rowOf(from) + (white ? -1 : 1), c + dc))
                    continue;
                const QChar target = board.at(to);
                if (target != '.' && !sameColor(piece, target)) {
                    if (rowOf(to) == promoRow)
                        for (const QChar p : QStringLiteral("QRNB")) push(to, p);
                    else push(to);
                } else if (to == ep) {
                    push(to, QChar(), true);
                }
            }
        } else if (kind == 'N' || kind == 'K') {
            const auto &steps = kind == 'N' ? knightSteps : kingSteps;
            for (const auto &s : steps) {
                const int nr = r + s[0], nc = c + s[1];
                if (!onBoard(nr, nc))
                    continue;
                const int to = nr * 8 + nc;
                if (!sameColor(piece, board.at(to)))
                    push(to);
            }
            if (kind == 'K') {
                const int home = white ? 60 : 4;
                const QString rights = white ? QStringLiteral("KQ") : QStringLiteral("kq");
                const QChar rook = white ? 'R' : 'r';
                if (from == home && !Backend::attacked(board, home, !white)) {
                    if (castling.contains(rights.at(0)) && board.at(home + 3) == rook &&
                        board.at(home + 1) == '.' && board.at(home + 2) == '.' &&
                        !Backend::attacked(board, home + 1, !white) && !Backend::attacked(board, home + 2, !white))
                        push(home + 2, QChar(), false, true);
                    if (castling.contains(rights.at(1)) && board.at(home - 4) == rook &&
                        board.at(home - 1) == '.' && board.at(home - 2) == '.' && board.at(home - 3) == '.' &&
                        !Backend::attacked(board, home - 1, !white) && !Backend::attacked(board, home - 2, !white))
                        push(home - 2, QChar(), false, true);
                }
            }
        } else {
            const auto &steps = kind == 'B' ? diagSteps : kind == 'R' ? orthoSteps : kingSteps;
            const int count = kind == 'Q' ? 8 : 4;
            for (int s = 0; s < count; ++s) {
                int nr = r + steps[s][0], nc = c + steps[s][1];
                while (onBoard(nr, nc)) {
                    const int to = nr * 8 + nc;
                    const QChar target = board.at(to);
                    if (target == '.') {
                        push(to);
                    } else {
                        if (!sameColor(piece, target))
                            push(to);
                        break;
                    }
                    nr += steps[s][0];
                    nc += steps[s][1];
                }
            }
        }
    }
    return moves;
}
}

QString Backend::Move::uci() const {
    QString s = squareName(from) + squareName(to);
    if (!promo.isNull())
        s += promo.toLower();
    return s;
}

Backend::Backend(QObject *parent) : QObject(parent), m_board(startingBoard()) {
    m_startFen = fen();
    m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
    connect(&m_engine, &QProcess::readyRead, this, &Backend::onEngineOutput);
    connect(&m_engine, &QProcess::finished, this, [this] {
        m_engineReady = false;
        m_thinking = false;
        m_replyDelay.stop();
        if (m_mode == "play") {
            m_error = tr("Stockfish stopped unexpectedly");
            m_engineDown = true;
        }
        emit changed();
    });
    connect(&m_evalEngine, &QProcess::readyRead, this, &Backend::onEvalOutput);
    connect(&m_evalEngine, &QProcess::finished, this, [this] { m_evalReady = false; });
    // A breath before the engine answers, so replies do not feel instant.
    m_replyDelay.setSingleShot(true);
    m_replyDelay.setInterval(2000);
    connect(&m_replyDelay, &QTimer::timeout, this, [this] {
        if (m_mode == "play" && m_result.isEmpty() && m_whiteToMove != m_humanWhite)
            engineGo();
    });
    m_library = readLibrary();
    m_sessionSave.setSingleShot(true);
    m_sessionSave.setInterval(400);
    connect(this, &Backend::changed, &m_sessionSave, qOverload<>(&QTimer::start));
    connect(&m_sessionSave, &QTimer::timeout, this, &Backend::saveSession);
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(cache);
    m_moveSound = cache + "/move.wav";
    m_captureSound = cache + "/capture.wav";
    QFile moveFile(m_moveSound);
    if (!moveFile.exists() && moveFile.open(QIODevice::WriteOnly))
        moveFile.write(makeThock(190, 70, 60, 0.12));
    QFile captureFile(m_captureSound);
    if (!captureFile.exists() && captureFile.open(QIODevice::WriteOnly))
        captureFile.write(makeThock(320, 90, 45, 0.3));
}

Backend::~Backend() {
    for (QProcess *engine : {&m_engine, &m_evalEngine}) {
        if (engine->state() != QProcess::NotRunning) {
            engine->blockSignals(true);
            engine->kill();
            engine->waitForFinished(500);
        }
    }
}

QString Backend::startingBoard() {
    return QStringLiteral("rnbqkbnr"
                          "pppppppp"
                          "........"
                          "........"
                          "........"
                          "........"
                          "PPPPPPPP"
                          "RNBQKBNR");
}

QString Backend::pieceAt(int index) const {
    if (index < 0 || index >= 64)
        return QStringLiteral(".");
    return QString(m_board.at(index));
}

QString Backend::boardToFen(const QString &board, bool whiteToMove, const QString &castling,
                            int ep, int halfmove, int fullmove) {
    QStringList ranks;
    for (int rank = 0; rank < 8; ++rank) {
        QString row;
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const QChar c = board.at(rank * 8 + file);
            if (c == '.') {
                ++empty;
            } else {
                if (empty > 0) {
                    row += QString::number(empty);
                    empty = 0;
                }
                row += c;
            }
        }
        if (empty > 0)
            row += QString::number(empty);
        ranks += row;
    }
    return ranks.join('/') + (whiteToMove ? " w" : " b") + " " +
           (castling.isEmpty() ? "-" : castling) + " " + (ep < 0 ? "-" : squareName(ep)) + " " +
           QString::number(halfmove) + " " + QString::number(fullmove);
}

bool Backend::parseFenFull(const QString &fen, QString &board, bool &whiteToMove, QString &castling,
                           int &ep, int &halfmove, int &fullmove, QString &error) {
    if (!parseFen(fen, board, whiteToMove, error))
        return false;
    const QStringList fields = fen.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    castling.clear();
    ep = -1;
    halfmove = 0;
    fullmove = 1;
    if (fields.size() > 2 && fields.at(2) != "-") {
        for (const QChar c : fields.at(2)) {
            if (!QStringLiteral("KQkq").contains(c)) {
                error = tr("Invalid FEN: bad castling rights");
                return false;
            }
        }
        for (const QChar c : QStringLiteral("KQkq"))
            if (fields.at(2).contains(c))
                castling += c;
    }
    if (fields.size() > 3 && fields.at(3) != "-") {
        static const QRegularExpression epRe("^[a-h][1-8]$");
        if (!epRe.match(fields.at(3)).hasMatch()) {
            error = tr("Invalid FEN: bad en-passant square");
            return false;
        }
        ep = (8 - (fields.at(3).at(1).digitValue())) * 8 + (fields.at(3).at(0).toLatin1() - 'a');
    }
    if (fields.size() > 4) {
        bool ok = false;
        halfmove = fields.at(4).toInt(&ok);
        if (!ok || halfmove < 0) {
            error = tr("Invalid FEN: bad move counters");
            return false;
        }
    }
    if (fields.size() > 5) {
        bool ok = false;
        fullmove = fields.at(5).toInt(&ok);
        if (!ok || fullmove < 1) {
            error = tr("Invalid FEN: bad move counters");
            return false;
        }
    }
    return true;
}

Backend::Move Backend::moveFromUci(const QString &board, const QString &uci) {
    Move m;
    if (uci.size() < 4)
        return m;
    m.from = (8 - (uci.at(1).digitValue())) * 8 + (uci.at(0).toLatin1() - 'a');
    m.to = (8 - (uci.at(3).digitValue())) * 8 + (uci.at(2).toLatin1() - 'a');
    if (uci.size() >= 5)
        m.promo = uci.at(4).toUpper();
    const QChar piece = board.at(m.from);
    if (piece.toUpper() == 'K' && qAbs(m.to - m.from) == 2)
        m.castle = true;
    if (piece.toUpper() == 'P' && board.at(m.to) == '.' && colOf(m.from) != colOf(m.to))
        m.ep = true;
    return m;
}

bool Backend::parseFen(const QString &fen, QString &board, bool &whiteToMove, QString &error) {
    const QStringList fields = fen.trimmed().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    if (fields.isEmpty()) {
        error = tr("Invalid FEN: empty");
        return false;
    }
    const QStringList ranks = fields.at(0).split('/');
    if (ranks.size() != 8) {
        error = tr("Invalid FEN: expected 8 ranks, got %1").arg(ranks.size());
        return false;
    }
    QString parsed;
    parsed.reserve(64);
    for (int rank = 0; rank < 8; ++rank) {
        int file = 0;
        for (const QChar c : ranks.at(rank)) {
            if (c.isDigit()) {
                const int n = c.digitValue();
                if (n < 1 || n > 8 || file + n > 8) {
                    error = tr("Invalid FEN: rank %1 overflows").arg(8 - rank);
                    return false;
                }
                parsed += QString(n, '.');
                file += n;
            } else if (QStringLiteral("PNBRQKpnbrqk").contains(c)) {
                if (file >= 8) {
                    error = tr("Invalid FEN: rank %1 overflows").arg(8 - rank);
                    return false;
                }
                parsed += c;
                ++file;
            } else {
                error = tr("Invalid FEN: unexpected '%1'").arg(c);
                return false;
            }
        }
        if (file != 8) {
            error = tr("Invalid FEN: rank %1 has %2 files").arg(8 - rank).arg(file);
            return false;
        }
    }
    bool side = true;
    if (fields.size() > 1) {
        if (fields.at(1) == "b")
            side = false;
        else if (fields.at(1) != "w") {
            error = tr("Invalid FEN: side to move must be w or b");
            return false;
        }
    }
    board = parsed;
    whiteToMove = side;
    error.clear();
    return true;
}

bool Backend::attacked(const QString &board, int sq, bool byWhite) {
    if (sq < 0)
        return false;
    const int r = rowOf(sq), c = colOf(sq);
    const QChar knight = byWhite ? 'N' : 'n';
    const QChar king = byWhite ? 'K' : 'k';
    const QChar pawn = byWhite ? 'P' : 'p';
    const QChar bishop = byWhite ? 'B' : 'b';
    const QChar rook = byWhite ? 'R' : 'r';
    const QChar queen = byWhite ? 'Q' : 'q';
    for (const auto &s : knightSteps) {
        const int nr = r + s[0], nc = c + s[1];
        if (onBoard(nr, nc) && board.at(nr * 8 + nc) == knight)
            return true;
    }
    for (const auto &s : kingSteps) {
        const int nr = r + s[0], nc = c + s[1];
        if (onBoard(nr, nc) && board.at(nr * 8 + nc) == king)
            return true;
    }
    const int pawnRow = r + (byWhite ? 1 : -1);
    for (const int dc : {-1, 1}) {
        if (onBoard(pawnRow, c + dc) && board.at(pawnRow * 8 + c + dc) == pawn)
            return true;
    }
    for (const auto &s : diagSteps) {
        int nr = r + s[0], nc = c + s[1];
        while (onBoard(nr, nc)) {
            const QChar t = board.at(nr * 8 + nc);
            if (t != '.') {
                if (t == bishop || t == queen)
                    return true;
                break;
            }
            nr += s[0];
            nc += s[1];
        }
    }
    for (const auto &s : orthoSteps) {
        int nr = r + s[0], nc = c + s[1];
        while (onBoard(nr, nc)) {
            const QChar t = board.at(nr * 8 + nc);
            if (t != '.') {
                if (t == rook || t == queen)
                    return true;
                break;
            }
            nr += s[0];
            nc += s[1];
        }
    }
    return false;
}

bool Backend::inCheck(const QString &board, bool white) {
    return attacked(board, kingSquare(board, white), !white);
}

QString Backend::applyMove(const QString &board, const Move &move, bool white, QString &castling,
                           int &ep, int &halfmove, int &fullmove) {
    QString next = board;
    const QChar piece = board.at(move.from);
    const bool capture = board.at(move.to) != '.' || move.ep;
    halfmove = (piece.toUpper() == 'P' || capture) ? 0 : halfmove + 1;
    next[move.to] = move.promo.isNull() ? piece : (white ? move.promo.toUpper() : move.promo.toLower());
    next[move.from] = '.';
    if (move.ep)
        next[white ? move.to + 8 : move.to - 8] = '.';
    if (move.castle) {
        if (move.to == move.from + 2) {
            next[move.from + 1] = next.at(move.from + 3);
            next[move.from + 3] = '.';
        } else {
            next[move.from - 1] = next.at(move.from - 4);
            next[move.from - 4] = '.';
        }
    }
    ep = -1;
    if (piece.toUpper() == 'P' && qAbs(move.to - move.from) == 16)
        ep = (move.from + move.to) / 2;
    if (piece == 'K') castling.remove('K').remove('Q');
    if (piece == 'k') castling.remove('k').remove('q');
    for (const int corner : {move.from, move.to}) {
        if (corner == 63) castling.remove('K');
        if (corner == 56) castling.remove('Q');
        if (corner == 7) castling.remove('k');
        if (corner == 0) castling.remove('q');
    }
    if (!white)
        ++fullmove;
    return next;
}

QVector<Backend::Move> Backend::legalMoves(const QString &board, bool white, const QString &castling, int ep) {
    QVector<Move> legal;
    for (const Move &m : pseudoMoves(board, white, castling, ep)) {
        QString nextCastling = castling;
        int nextEp = -1, half = 0, full = 1;
        const QString next = applyMove(board, m, white, nextCastling, nextEp, half, full);
        if (!attacked(next, kingSquare(next, white), !white))
            legal.append(m);
    }
    return legal;
}

bool Backend::insufficientMaterial(const QString &board) {
    int minors = 0;
    bool allBishopsSameColor = true;
    int bishopColor = -1;
    for (int i = 0; i < 64; ++i) {
        const QChar c = board.at(i).toUpper();
        if (c == '.' || c == 'K')
            continue;
        if (c == 'P' || c == 'R' || c == 'Q')
            return false;
        ++minors;
        if (c == 'B') {
            const int color = (rowOf(i) + colOf(i)) % 2;
            if (bishopColor < 0)
                bishopColor = color;
            else if (bishopColor != color)
                allBishopsSameColor = false;
        } else {
            allBishopsSameColor = false;
        }
    }
    return minors <= 1 || (minors >= 2 && allBishopsSameColor);
}

int Backend::skillForLevel(int level) {
    static const int skills[5] = {0, 3, 7, 13, 20};
    return skills[qBound(1, level, 5) - 1];
}

int Backend::depthForLevel(int level) {
    static const int depths[5] = {2, 4, 8, 12, 18};
    return depths[qBound(1, level, 5) - 1];
}

QString Backend::fen() const {
    return boardToFen(m_board, m_whiteToMove, m_castling, m_ep, m_halfmove, m_fullmove);
}

Backend::State Backend::snapshot() const {
    return {m_board, m_whiteToMove, m_lastFrom, m_lastTo, m_castling, m_ep,
            m_halfmove, m_fullmove, m_startFen, m_history, m_lineSan, m_posKeys, m_cursor, false};
}

void Backend::pushUndo(bool breaksLine) {
    State state = snapshot();
    state.breaksLine = breaksLine;
    m_undo.append(state);
    if (m_undo.size() > 500)
        m_undo.removeFirst();
    m_redo.clear();
}

void Backend::restore(const State &state) {
    m_board = state.board;
    m_whiteToMove = state.whiteToMove;
    m_lastFrom = state.lastFrom;
    m_lastTo = state.lastTo;
    m_castling = state.castling;
    m_ep = state.ep;
    m_halfmove = state.halfmove;
    m_fullmove = state.fullmove;
    m_selected = -1;
    m_pendingFrom = m_pendingTo = -1;
}

void Backend::refreshResult() {
    if (legalMoves(m_board, m_whiteToMove, m_castling, m_ep).isEmpty())
        m_result = inCheck(m_board, m_whiteToMove) ? (m_whiteToMove ? "mate-black" : "mate-white")
                                                 : "stalemate";
    else if (insufficientMaterial(m_board))
        m_result = "material";
    else if (m_halfmove >= 100)
        m_result = "fifty";
    else if (m_posKeys.mid(0, m_cursor + 1).count(posKey(m_board, m_whiteToMove, m_castling, m_ep)) >= 3)
        m_result = "repetition";
    else
        m_result.clear();
}

QString Backend::posKey(const QString &board, bool white, const QString &castling, int ep) {
    return board + '|' + (white ? 'w' : 'b') + '|' + castling + '|' + QString::number(ep);
}

bool Backend::validatePlayFen(const QString &board, bool side, QString &error) {
    int kings[2] = {0, 0};
    for (int i = 0; i < 64; ++i) {
        const QChar c = board.at(i);
        if (c == 'K') ++kings[0];
        if (c == 'k') ++kings[1];
        if ((c == 'P' || c == 'p') && (rowOf(i) == 0 || rowOf(i) == 7)) {
            error = tr("Invalid FEN: pawns cannot stand on rank 1 or 8");
            return false;
        }
    }
    if (kings[0] != 1 || kings[1] != 1) {
        error = tr("Invalid FEN: each side needs exactly one king");
        return false;
    }
    if (inCheck(board, !side)) {
        error = tr("Invalid FEN: side not to move is in check");
        return false;
    }
    return true;
}

void Backend::movePiece(int from, int to) {
    if (from < 0 || from >= 64 || to < 0 || to >= 64 || from == to)
        return;
    if (m_mode == "play") {
        if (m_thinking || !m_result.isEmpty() || promoPending())
            return;
        if (m_board.at(from) == '.' || isWhitePiece(m_board.at(from)) != m_humanWhite)
            return;
        const auto moves = legalMoves(m_board, m_whiteToMove, m_castling, m_ep);
        for (const Move &m : moves) {
            if (m.from == from && m.to == to) {
                if (!m.promo.isNull()) {
                    m_pendingFrom = from;
                    m_pendingTo = to;
                    m_selected = -1;
                    emit changed();
                    return;
                }
                pushUndo();
                applyAndRecord(m);
                return;
            }
        }
        return;
    }
    if (m_board.at(from) == '.')
        return;
    pushUndo();
    const Move move{from, to, QChar(), false, false};
    invalidateRights();
    applyAndRecord(move);
    emit changed();
}

QVariantList Backend::targetsFrom(int from) const {
    QVariantList targets;
    if (from < 0 || from >= 64 || m_board.at(from) == '.')
        return targets;
    if (m_mode == "play") {
        if (m_thinking || !m_result.isEmpty() || isWhitePiece(m_board.at(from)) != m_humanWhite)
            return targets;
        for (const Move &m : legalMoves(m_board, m_whiteToMove, m_castling, m_ep))
            if (m.from == from)
                targets.append(m.to);
    }
    return targets;
}

void Backend::invalidateRights() {
    m_castling.clear();
    m_ep = -1;
}

QString Backend::status() const {
    if (m_mode == "edit")
        return m_whiteToMove ? tr("White to move") : tr("Black to move");
    if (m_thinking)
        return tr("Engine thinking…");
    if (m_result == "mate-white")
        return m_humanWhite ? tr("Checkmate — you win") : tr("Checkmate — engine wins");
    if (m_result == "mate-black")
        return m_humanWhite ? tr("Checkmate — engine wins") : tr("Checkmate — you win");
    if (m_result == "stalemate")
        return tr("Draw — stalemate");
    if (m_result == "material")
        return tr("Draw — insufficient material");
    if (m_result == "fifty")
        return tr("Draw — 50-move rule");
    if (m_result == "repetition")
        return tr("Draw — repetition");
    QString base = (m_whiteToMove == m_humanWhite) ? tr("Your move") : tr("Engine to move");
    if (inCheck(m_board, m_whiteToMove))
        base += QStringLiteral(" — ") + tr("Check!");
    return base;
}

void Backend::applyAndRecord(const Move &move) {
    const QString san = sanForMove(m_board, m_whiteToMove, m_castling, m_ep, move);
    const bool capture = m_board.at(move.to) != '.' || move.ep;
    if (m_cursor < m_history.size()) {
        m_history.resize(m_cursor);
        m_lineSan.resize(m_cursor);
        m_posKeys.resize(m_cursor + 1);
    }
    m_board = applyMove(m_board, move, m_whiteToMove, m_castling, m_ep, m_halfmove, m_fullmove);
    m_history += move.uci();
    m_lineSan += san;
    ++m_cursor;
    m_bestFrom = m_bestTo = -1;
    m_lastFrom = move.from;
    m_lastTo = move.to;
    m_selected = -1;
    m_whiteToMove = !m_whiteToMove;
    m_posKeys += posKey(m_board, m_whiteToMove, m_castling, m_ep);
    m_error.clear();
    refreshResult();
    emit changed();
    maybeEngineMove();
    evalRefresh();
    playSound(capture);
}

void Backend::playSound(bool capture) {
    if (!m_soundOn || QGuiApplication::platformName() == "offscreen")
        return;
    QString player = QStandardPaths::findExecutable("pw-play");
    if (player.isEmpty())
        player = QStandardPaths::findExecutable("paplay");
    if (player.isEmpty())
        player = QStandardPaths::findExecutable("aplay");
    if (player.isEmpty())
        return;
    QProcess::startDetached(player, {capture ? m_captureSound : m_moveSound});
}

void Backend::toggleSound() {
    m_soundOn = !m_soundOn;
    emit changed();
}

bool Backend::loadDiagram(const QString &path) {
    const QImage image(path);
    QString error;
    const QString placement = recognize::fenFromImage(image, error);
    if (placement.isEmpty()) {
        m_error = error;
        emit changed();
        return false;
    }
    // Diagrams carry no castling rights; infer them from king/rook placement.
    QString castling;
    if (placement.at(60) == 'K' && placement.at(63) == 'R')
        castling += 'K';
    if (placement.at(60) == 'K' && placement.at(56) == 'R')
        castling += 'Q';
    if (placement.at(4) == 'k' && placement.at(7) == 'r')
        castling += 'k';
    if (placement.at(4) == 'k' && placement.at(0) == 'r')
        castling += 'q';
    return loadFen(boardToFen(placement, true, castling, -1, 0, 1));
}

void Backend::maybeEngineMove() {
    if (m_mode == "play" && m_result.isEmpty() && m_whiteToMove != m_humanWhite) {
        m_thinking = true;
        m_replyDelay.start();
        emit changed();
    }
}

void Backend::clickSquare(int index) {
    if (index < 0 || index >= 64)
        return;
    if (m_mode == "play") {
        if (m_thinking || !m_result.isEmpty() || promoPending())
            return;
        const QChar piece = m_board.at(index);
        const bool humanPiece = piece != '.' && isWhitePiece(piece) == m_humanWhite;
        if (m_selected < 0) {
            if (humanPiece) {
                m_selected = index;
                emit changed();
            }
            return;
        }
        if (m_selected == index) {
            m_selected = -1;
            emit changed();
            return;
        }
        if (humanPiece) {
            m_selected = index;
            emit changed();
            return;
        }
        const auto moves = legalMoves(m_board, m_whiteToMove, m_castling, m_ep);
        for (const Move &m : moves) {
            if (m.from == m_selected && m.to == index) {
                if (!m.promo.isNull()) {
                    m_pendingFrom = m_selected;
                    m_pendingTo = index;
                    m_selected = -1;
                    emit changed();
                    return;
                }
                pushUndo();
                applyAndRecord(m);
                return;
            }
        }
        return;
    }
    if (m_palette == "erase") {
        removePiece(index);
        return;
    }
    if (!m_palette.isEmpty()) {
        pushUndo(true);
        m_board[index] = m_palette.at(0);
        invalidateRights();
        m_history.clear();
        m_lineSan.clear();
        m_cursor = 0;
        m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
        m_error.clear();
        emit changed();
        return;
    }
    if (m_selected < 0) {
        if (m_board.at(index) != '.') {
            m_selected = index;
            emit changed();
        }
        return;
    }
    if (m_selected == index) {
        m_selected = -1;
        emit changed();
        return;
    }
    if (sameColor(m_board.at(m_selected), m_board.at(index))) {
        m_selected = index;
        emit changed();
        return;
    }
    pushUndo();
    const Move move{m_selected, index, QChar(), false, false};
    invalidateRights();
    applyAndRecord(move);
    emit changed();
}

void Backend::removePiece(int index) {
    if (m_mode == "play" || index < 0 || index >= 64 || m_board.at(index) == '.')
        return;
    pushUndo(true);
    m_board[index] = '.';
    invalidateRights();
    m_history.clear();
    m_lineSan.clear();
    m_cursor = 0;
    m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
    m_selected = -1;
    m_error.clear();
    emit changed();
}

void Backend::selectPalette(const QString &piece) {
    m_palette = piece;
    m_selected = -1;
    emit changed();
}

bool Backend::loadFen(const QString &fen) {
    QString board;
    bool side = true;
    QString error;
    if (!parseFen(fen, board, side, error)) {
        m_error = error;
        emit changed();
        return false;
    }
    if (m_mode == "play") {
        if (!validatePlayFen(board, side, error)) {
            m_error = error;
            emit changed();
            return false;
        }
    }
    QString castling;
    int ep = -1, half = 0, full = 1;
    if (!parseFenFull(fen, board, side, castling, ep, half, full, error)) {
        m_error = error;
        emit changed();
        return false;
    }
    pushUndo(true);
    m_board = board;
    m_whiteToMove = side;
    m_castling = castling;
    m_ep = ep;
    m_halfmove = half;
    m_fullmove = full;
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_history.clear();
    m_lineSan.clear();
    m_cursor = 0;
    m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
    m_bestFrom = m_bestTo = -1;
    m_startFen = this->fen();
    m_error.clear();
    m_replyDelay.stop();
    m_thinking = false;
    refreshResult();
    emit changed();
    maybeEngineMove();
    evalRefresh();
    return true;
}

void Backend::reset() {
    if (m_mode == "play") {
        newGame();
        return;
    }
    pushUndo(true);
    m_board = startingBoard();
    m_whiteToMove = true;
    m_castling = "KQkq";
    m_ep = -1;
    m_halfmove = 0;
    m_fullmove = 1;
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_history.clear();
    m_lineSan.clear();
    m_cursor = 0;
    m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
    m_error.clear();
    emit changed();
}

void Backend::clear() {
    if (m_mode == "play")
        return;
    pushUndo(true);
    m_board = QString(64, '.');
    invalidateRights();
    m_halfmove = 0;
    m_fullmove = 1;
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_history.clear();
    m_lineSan.clear();
    m_cursor = 0;
    m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
    m_error.clear();
    emit changed();
}

void Backend::flip() {
    m_flipped = !m_flipped;
    emit changed();
}

void Backend::toggleSide() {
    if (m_mode == "play")
        return;
    pushUndo();
    m_whiteToMove = !m_whiteToMove;
    emit changed();
}

void Backend::undoOne() {
    if (m_undo.isEmpty())
        return;
    m_redo.append(snapshot());
    const State state = m_undo.takeLast();
    restore(state);
    // Stepping back keeps the whole line visible; only line-breaking edits
    // (load FEN, clear, stamps) restore their own line.
    if (state.breaksLine) {
        m_history = state.history;
        m_lineSan = state.lineSan;
        m_posKeys = state.posKeys;
        m_startFen = state.startFen;
    }
    m_cursor = state.cursor;
    m_replyDelay.stop();
    m_thinking = false;
    refreshResult();
    m_error.clear();
    emit changed();
    evalRefresh();
}

void Backend::redoOne() {
    if (m_redo.isEmpty())
        return;
    m_undo.append(snapshot());
    const State state = m_redo.takeLast();
    restore(state);
    if (state.breaksLine) {
        m_history = state.history;
        m_lineSan = state.lineSan;
        m_posKeys = state.posKeys;
        m_startFen = state.startFen;
    }
    m_cursor = state.cursor;
    m_replyDelay.stop();
    m_thinking = false;
    refreshResult();
    m_error.clear();
    emit changed();
    evalRefresh();
}

void Backend::undo() {
    undoOne();
    if (m_mode == "play" && m_whiteToMove != m_humanWhite && !m_undo.isEmpty() && m_result.isEmpty())
        undoOne();
}

void Backend::redo() {
    redoOne();
    if (m_mode == "play" && m_whiteToMove != m_humanWhite && !m_redo.isEmpty() && m_result.isEmpty())
        redoOne();
}

void Backend::jumpTo(int ply) {
    const int target = qMax(0, ply);
    while (cursor() > target && canUndo())
        undoOne();
    while (cursor() < target && canRedo())
        redoOne();
}

void Backend::stepBack() {
    undoOne();
}

void Backend::stepForward() {
    redoOne();
}

void Backend::choosePromo(const QString &piece) {
    if (!promoPending())
        return;
    const QChar promo = piece.isEmpty() ? QChar('Q') : piece.at(0).toUpper();
    const int from = m_pendingFrom, to = m_pendingTo;
    m_pendingFrom = m_pendingTo = -1;
    const auto moves = legalMoves(m_board, m_whiteToMove, m_castling, m_ep);
    for (const Move &m : moves) {
        if (m.from == from && m.to == to && m.promo == promo) {
            pushUndo();
            applyAndRecord(m);
            return;
        }
    }
    emit changed();
}

void Backend::copyLine() {
    QGuiApplication::clipboard()->setText(line());
}

bool Backend::input(const QString &text) {
    if (text.contains('/'))
        return loadFen(text);
    return applySan(text);
}

bool Backend::applySan(const QString &san) {
    if (m_mode == "play") {
        if (m_thinking || !m_result.isEmpty()) {
            m_error = tr("Game is over or the engine is thinking");
            emit changed();
            return false;
        }
        if (m_whiteToMove != m_humanWhite) {
            m_error = tr("Not your move");
            emit changed();
            return false;
        }
    }
    Move move;
    QString error;
    if (!parseSan(san, m_board, m_whiteToMove, m_castling, m_ep, move, error)) {
        m_error = error;
        emit changed();
        return false;
    }
    pushUndo();
    applyAndRecord(move);
    return true;
}

void Backend::copyFen() {
    QGuiApplication::clipboard()->setText(fen());
}

void Backend::compactWindow() {
    // Hyprland applies size rules only at map time, so a window tiled at launch
    // cannot become a small floating one by rule; ask the compositor directly.
    if (QStandardPaths::findExecutable("hyprctl").isEmpty()) {
        m_error = tr("Hyprland not found: cannot resize the window");
        emit changed();
        return;
    }
    const QString window = QStringLiteral("hl.get_window(\"class:gambit\")");
    const QString script = QStringLiteral(
                               "hyprctl dispatch 'hl.dsp.window.float({ action = \"on\", window = %1 })' && "
                               "hyprctl dispatch 'hl.dsp.window.resize({ x = 560, y = 720, relative = false, window = %1 })' && "
                               "hyprctl dispatch 'hl.dsp.window.center({ window = %1 })'")
                               .arg(window);
    QProcess::startDetached("bash", {"-c", script});
}

void Backend::toggleMode() {
    if (m_mode == "edit") {
        if (!engineEnsure())
            return;
        m_mode = "play";
        m_palette.clear();
        m_selected = -1;
        m_flipped = !m_humanWhite;
        pushUndo(true);
        m_startFen = fen();
        m_history.clear();
        m_lineSan.clear();
        m_cursor = 0;
        m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
        m_analyzing = false;
        m_bestFrom = m_bestTo = -1;
        refreshResult();
        emit changed();
        maybeEngineMove();
        evalRefresh();
    } else {
        if (m_thinking)
            m_engine.write("stop\n");
        m_thinking = false;
        m_replyDelay.stop();
        m_mode = "edit";
        m_analyzing = false;
        m_evalThinking = false;
        m_bestFrom = m_bestTo = -1;
        if (m_evalEngine.state() == QProcess::Running)
            m_evalEngine.write("stop\n");
        m_eval.clear();
        emit changed();
    }
}

void Backend::setLevel(int level) {
    m_level = qBound(1, level, 5);
    if (m_engine.state() == QProcess::Running && !m_thinking)
        engineSendSkill();
    else
        m_pendingSkill = true;
    emit changed();
}

void Backend::newGame() {
    pushUndo(true);
    m_board = startingBoard();
    m_whiteToMove = true;
    m_castling = "KQkq";
    m_ep = -1;
    m_halfmove = 0;
    m_fullmove = 1;
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_history.clear();
    m_lineSan.clear();
    m_cursor = 0;
    m_posKeys = QStringList{posKey(m_board, m_whiteToMove, m_castling, m_ep)};
    m_bestFrom = m_bestTo = -1;
    m_startFen = fen();
    m_result.clear();
    m_error.clear();
    m_flipped = !m_humanWhite;
    m_replyDelay.stop();
    m_thinking = false;
    refreshResult();
    emit changed();
    maybeEngineMove();
    evalRefresh();
}

void Backend::swapSide() {
    m_humanWhite = !m_humanWhite;
    newGame();
}

bool Backend::engineEnsure() {
    if (m_engine.state() != QProcess::NotRunning)
        return true;
    const QString path = QStandardPaths::findExecutable("stockfish").isEmpty()
                             ? QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"})
                             : QStandardPaths::findExecutable("stockfish");
    if (path.isEmpty()) {
        m_error = tr("Stockfish not found — install it to play (sudo pacman -S stockfish)");
        emit changed();
        return false;
    }
    m_engineBuffer.clear();
    m_engineReady = false;
    m_engineDown = false;
    m_engine.start(path);
    m_engine.write("uci\n");
    return true;
}

void Backend::engineSendSkill() {
    m_engine.write(QStringLiteral("setoption name Skill Level value %1\n").arg(skillForLevel(m_level)).toUtf8());
    m_pendingSkill = false;
}

void Backend::engineGo() {
    if (!engineEnsure())
        return;
    if (!m_engineReady) {
        m_pendingGo = true;
        return;
    }
    m_thinking = true;
    emit changed();
    QString position = "position fen " + m_startFen;
    if (!m_history.isEmpty())
        position += " moves " + m_history.join(' ');
    m_engine.write((position + "\ngo depth " + QString::number(depthForLevel(m_level)) + "\n").toUtf8());
}

void Backend::onEngineOutput() {
    m_engineBuffer += QString::fromUtf8(m_engine.readAll());
    int cut;
    while ((cut = m_engineBuffer.indexOf('\n')) >= 0) {
        const QString line = m_engineBuffer.left(cut).trimmed();
        m_engineBuffer.remove(0, cut + 1);
        if (line == "uciok") {
            engineSendSkill();
            m_engine.write("isready\n");
        } else if (line == "readyok") {
            m_engineReady = true;
            if (m_pendingSkill)
                engineSendSkill();
            if (m_pendingGo) {
                m_pendingGo = false;
                engineGo();
            }
        } else if (line.startsWith("bestmove")) {
            m_thinking = false;
            const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
            const QString uci = parts.size() > 1 ? parts.at(1) : QString();
            if (m_mode != "play" || uci.size() < 4 || uci == "(none)") {
                emit changed();
                continue;
            }
            const int from = (8 - (uci.at(1).digitValue())) * 8 + (uci.at(0).toLatin1() - 'a');
            const int to = (8 - (uci.at(3).digitValue())) * 8 + (uci.at(2).toLatin1() - 'a');
            const QChar promo = uci.size() >= 5 ? uci.at(4).toUpper() : QChar();
            const auto moves = legalMoves(m_board, m_whiteToMove, m_castling, m_ep);
            for (const Move &m : moves) {
                if (m.from == from && m.to == to && m.promo == promo) {
                    pushUndo();
                    applyAndRecord(m);
                    break;
                }
            }
            emit changed();
        }
    }
}

QString Backend::sanForMove(const QString &board, bool white, const QString &castling, int ep,
                            const Move &move) {
    const QChar kind = board.at(move.from).toUpper();
    QString san;
    if (move.castle) {
        san = move.to == move.from + 2 ? QStringLiteral("O-O") : QStringLiteral("O-O-O");
    } else {
        const bool capture = board.at(move.to) != '.' || move.ep;
        if (kind == 'P') {
            if (capture)
                san += QChar('a' + colOf(move.from));
        } else {
            san += kind;
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (const Move &m : legalMoves(board, white, castling, ep)) {
                if (m.from != move.from && m.to == move.to && board.at(m.from).toUpper() == kind) {
                    ambiguous = true;
                    sameFile |= colOf(m.from) == colOf(move.from);
                    sameRank |= rowOf(m.from) == rowOf(move.from);
                }
            }
            if (ambiguous) {
                if (!sameFile)
                    san += QChar('a' + colOf(move.from));
                else if (!sameRank)
                    san += QChar('8' - rowOf(move.from));
                else
                    san += squareName(move.from);
            }
        }
        if (capture)
            san += 'x';
        san += squareName(move.to);
        if (!move.promo.isNull())
            san += '=' + move.promo.toUpper();
    }
    QString nextCastling = castling;
    int nextEp = -1, half = 0, full = 1;
    const QString next = applyMove(board, move, white, nextCastling, nextEp, half, full);
    if (inCheck(next, !white))
        san += legalMoves(next, !white, nextCastling, nextEp).isEmpty() ? '#' : '+';
    return san;
}

bool Backend::parseSan(const QString &san, const QString &board, bool white,
                       const QString &castling, int ep, Move &out, QString &error) {
    QString s = san.trimmed();
    s.remove(QRegularExpression("[+#!?]"));
    const auto moves = legalMoves(board, white, castling, ep);
    if (s == "O-O" || s == "0-0" || s == "O-O-O" || s == "0-0-0") {
        const bool shortSide = s == "O-O" || s == "0-0";
        for (const Move &m : moves)
            if (m.castle && (m.to == m.from + 2) == shortSide) {
                out = m;
                return true;
            }
        error = tr("Illegal or unknown move: %1").arg(san);
        return false;
    }
    static const QRegularExpression re(
        "^([NBRQK])?([a-h])?([1-8])?(x)?([a-h][1-8])(=([NBRQ]))?$");
    const auto match = re.match(s);
    if (!match.hasMatch()) {
        error = tr("Illegal or unknown move: %1").arg(san);
        return false;
    }
    const QChar kind = match.captured(1).isEmpty() ? QChar('P') : match.captured(1).at(0);
    const QString fromFile = match.captured(2);
    const QString fromRank = match.captured(3);
    const bool captureGiven = !match.captured(4).isEmpty();
    const QString target = match.captured(5);
    const QChar promo = match.captured(7).isEmpty() ? QChar() : match.captured(7).at(0);
    const int to = (8 - (target.at(1).digitValue())) * 8 + (target.at(0).toLatin1() - 'a');
    if (kind == 'P' && !captureGiven && !fromFile.isEmpty()) {
        error = tr("Illegal or unknown move: %1").arg(san);
        return false;
    }
    QVector<Move> candidates;
    for (const Move &m : moves) {
        if (m.to != to || board.at(m.from).toUpper() != kind)
            continue;
        const bool capture = board.at(m.to) != '.' || m.ep;
        if (capture != captureGiven)
            continue;
        if (!fromFile.isEmpty() && colOf(m.from) != fromFile.at(0).toLatin1() - 'a')
            continue;
        if (!fromRank.isEmpty() && rowOf(m.from) != 8 - fromRank.at(0).digitValue())
            continue;
        if (!promo.isNull() && m.promo != promo)
            continue;
        if (promo.isNull() && !m.promo.isNull() && m.promo != 'Q')
            continue;
        candidates.append(m);
    }
    if (candidates.size() == 1) {
        out = candidates.at(0);
        return true;
    }
    error = candidates.isEmpty() ? tr("Illegal or unknown move: %1").arg(san)
                                 : tr("Ambiguous move: %1").arg(san);
    return false;
}

QString Backend::line() const {
    if (m_lineSan.isEmpty())
        return QString();
    const bool startWhite = m_startFen.split(' ').value(1) == "w";
    QString out;
    for (int i = 0; i < m_lineSan.size(); ++i) {
        const bool whiteMove = (i % 2 == 0) == startWhite;
        const int number = 1 + (i + (startWhite ? 0 : 1)) / 2;
        if (whiteMove)
            out += QString::number(number) + ". ";
        else if (i == 0)
            out += QString::number(number) + "... ";
        out += m_lineSan.at(i) + " ";
    }
    return out.trimmed();
}

QVariantList Backend::lineTokens() const {
    QVariantList tokens;
    const bool startWhite = m_startFen.split(' ').value(1) == "w";
    for (int i = 0; i < m_lineSan.size(); ++i) {
        const bool whiteMove = (i % 2 == 0) == startWhite;
        const int number = 1 + (i + (startWhite ? 0 : 1)) / 2;
        if (whiteMove || i == 0) {
            QVariantMap num;
            num["text"] = QString::number(number) + (whiteMove ? "." : "...");
            num["ply"] = -1;
            tokens.append(num);
        }
        QVariantMap token;
        token["text"] = m_lineSan.at(i);
        token["ply"] = i;
        tokens.append(token);
    }
    return tokens;
}

QVariantList Backend::capturedFor(const QString &board, const QString &baseline, bool white) {
    static const QString kinds = QStringLiteral("PNBRQ");
    int base[5] = {0, 0, 0, 0, 0}, current[5] = {0, 0, 0, 0, 0};
    for (int i = 0; i < 64; ++i) {
        const QChar b = baseline.at(i);
        if (b != '.' && isWhitePiece(b) == white) {
            const int k = kinds.indexOf(b.toUpper());
            if (k >= 0)
                ++base[k];
        }
        const QChar c = board.at(i);
        if (c != '.' && isWhitePiece(c) == white) {
            const int k = kinds.indexOf(c.toUpper());
            if (k >= 0)
                ++current[k];
        }
    }
    QVariantList lost;
    for (int k = 0; k < 5; ++k)
        for (int n = current[k]; n < base[k]; ++n)
            lost.append(QString(white ? kinds.at(k) : kinds.at(k).toLower()));
    return lost;
}

int Backend::materialDiffFor(const QString &board) {
    static const QString kinds = QStringLiteral("PNBRQ");
    static const int value[5] = {1, 3, 3, 5, 9};
    static const int initial[5] = {8, 2, 2, 2, 1};
    int whiteCount[5] = {0, 0, 0, 0, 0}, blackCount[5] = {0, 0, 0, 0, 0};
    for (int i = 0; i < 64; ++i) {
        const QChar c = board.at(i);
        if (c == '.')
            continue;
        const int k = kinds.indexOf(c.toUpper());
        if (k < 0)
            continue;
        if (isWhitePiece(c))
            ++whiteCount[k];
        else
            ++blackCount[k];
    }
    int diff = 0;
    for (int k = 0; k < 5; ++k)
        diff += ((initial[k] - blackCount[k]) - (initial[k] - whiteCount[k])) * value[k];
    return diff;
}

QVariantList Backend::capturedWhite() const {
    QString baseline;
    bool side;
    QString error;
    parseFen(m_startFen, baseline, side, error);
    return capturedFor(m_board, baseline, true);
}

QVariantList Backend::capturedBlack() const {
    QString baseline;
    bool side;
    QString error;
    parseFen(m_startFen, baseline, side, error);
    return capturedFor(m_board, baseline, false);
}

int Backend::materialDiff() const {
    return materialDiffFor(m_board);
}

bool Backend::evalEnsure() {
    if (m_evalEngine.state() != QProcess::NotRunning)
        return true;
    QString path = QStandardPaths::findExecutable("stockfish");
    if (path.isEmpty())
        path = QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"});
    if (path.isEmpty())
        return false;
    m_evalBuffer.clear();
    m_evalReady = false;
    m_evalEngine.start(path);
    m_evalEngine.write("uci\n");
    return true;
}

void Backend::evalRefresh() {
    const bool want = m_mode == "play" || (m_mode == "edit" && m_analyzing);
    if (!want || !evalEnsure())
        return;
    if (!m_evalReady) {
        m_evalPending = true;
        return;
    }
    m_bestFrom = m_bestTo = -1;
    m_evalThinking = true;
    QString position;
    if (m_mode == "play") {
        QStringList played = m_history;
        played.resize(m_cursor);
        position = "position fen " + m_startFen;
        if (!played.isEmpty())
            position += " moves " + played.join(' ');
    } else {
        // Edit mode may hold free (illegal) moves, so feed the board directly.
        position = "position fen " + fen();
    }
    m_evalEngine.write(("stop\n" + position + "\ngo depth 14\n").toUtf8());
    emit changed();
}

void Backend::onEvalOutput() {
    m_evalBuffer += QString::fromUtf8(m_evalEngine.readAll());
    int cut;
    while ((cut = m_evalBuffer.indexOf('\n')) >= 0) {
        const QString line = m_evalBuffer.left(cut).trimmed();
        m_evalBuffer.remove(0, cut + 1);
        if (line == "uciok") {
            m_evalEngine.write("isready\n");
        } else if (line == "readyok") {
            m_evalReady = true;
            if (m_evalPending) {
                m_evalPending = false;
                evalRefresh();
            }
        } else if (line.startsWith("info") && line.contains(" score ")) {
            static const QRegularExpression scoreRe("score (cp|mate) (-?\\d+)");
            const auto match = scoreRe.match(line);
            if (!match.hasMatch())
                continue;
            const int v = match.captured(2).toInt();
            QString text;
            if (match.captured(1) == "cp") {
                const int cp = m_whiteToMove ? v : -v;
                text = (cp > 0 ? "+" : cp < 0 ? "-" : "") + QString::number(qAbs(cp) / 100.0, 'f', 1);
            } else {
                const int mate = m_whiteToMove ? v : -v;
                text = (mate > 0 ? "+M" : "-M") + QString::number(qAbs(v));
            }
            if (text != m_eval) {
                m_eval = text;
                emit changed();
            }
        } else if (line.startsWith("bestmove")) {
            m_evalThinking = false;
            const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
            const QString uci = parts.size() > 1 ? parts.at(1) : QString();
            if (uci.size() >= 4 && uci != "(none)") {
                m_bestFrom = (8 - (uci.at(1).digitValue())) * 8 + (uci.at(0).toLatin1() - 'a');
                m_bestTo = (8 - (uci.at(3).digitValue())) * 8 + (uci.at(2).toLatin1() - 'a');
            } else {
                m_bestFrom = m_bestTo = -1;
            }
            emit changed();
        }
    }
}

QVariantList Backend::bestMove() const {
    if (m_bestFrom < 0 || m_bestTo < 0)
        return {};
    return {m_bestFrom, m_bestTo};
}

void Backend::toggleAnalysis() {
    if (m_mode != "edit")
        return;
    m_analyzing = !m_analyzing;
    if (m_analyzing) {
        evalRefresh();
    } else {
        if (m_evalEngine.state() == QProcess::Running)
            m_evalEngine.write("stop\n");
        m_eval.clear();
        m_evalThinking = false;
        m_bestFrom = m_bestTo = -1;
    }
    emit changed();
}

void Backend::restartEngine() {
    if (m_engine.state() != QProcess::NotRunning) {
        m_engine.blockSignals(true);
        m_engine.kill();
        m_engine.waitForFinished(500);
        m_engine.blockSignals(false);
    }
    m_engineDown = false;
    m_engineReady = false;
    engineEnsure();
    maybeEngineMove();
    evalRefresh();
    emit changed();
}

QString Backend::dataDir() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QVariantList Backend::readLibrary() {
    QFile file(dataDir() + "/library.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QVariantList out;
    for (const auto &v : QJsonDocument::fromJson(file.readAll()).array())
        out.append(v.toObject().toVariantMap());
    return out;
}

bool Backend::writeLibrary(const QVariantList &entries) {
    QJsonArray arr;
    for (const auto &v : entries)
        arr.append(QJsonObject::fromVariantMap(v.toMap()));
    QFile file(dataDir() + "/library.json");
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(QJsonDocument(arr).toJson()) > 0;
}

QVariantMap Backend::readSession() {
    QFile file(dataDir() + "/session.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}

void Backend::saveToLibrary(const QString &name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        m_error = tr("Name is empty");
        emit changed();
        return;
    }
    QVariantMap entry;
    entry["name"] = trimmed;
    entry["fen"] = fen();
    entry["startFen"] = m_startFen;
    entry["history"] = m_history;
    entry["lineSan"] = m_lineSan;
    entry["cursor"] = m_cursor;
    entry["line"] = line();
    entry["saved"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    QVariantList lib = m_library;
    bool replaced = false;
    for (int i = 0; i < lib.size(); ++i) {
        if (lib.at(i).toMap().value("name").toString() == trimmed) {
            lib[i] = entry;
            replaced = true;
        }
    }
    if (!replaced)
        lib.append(entry);
    if (writeLibrary(lib)) {
        m_library = lib;
        m_error.clear();
    } else {
        m_error = tr("Cannot write the library file");
    }
    emit changed();
}

void Backend::loadFromLibrary(int index) {
    if (index < 0 || index >= m_library.size())
        return;
    const QVariantMap entry = m_library.at(index).toMap();
    const QString savedMode = m_mode;
    m_mode = "edit";
    if (!loadFen(entry.value("fen").toString())) {
        m_mode = savedMode;
        return;
    }
    m_startFen = entry.value("startFen").toString();
    m_history = entry.value("history").toStringList();
    m_lineSan = entry.value("lineSan").toStringList();
    m_cursor = qBound(0, entry.value("cursor").toInt(), m_history.size());
    QString b0, err0, cast0;
    bool side0 = true;
    int ep0 = -1, h0 = 0, f0 = 1;
    if (parseFenFull(m_startFen, b0, side0, cast0, ep0, h0, f0, err0)) {
        m_posKeys = QStringList{posKey(b0, side0, cast0, ep0)};
        for (int i = 0; i < m_cursor; ++i) {
            const Move m = moveFromUci(b0, m_history.at(i));
            b0 = applyMove(b0, m, side0, cast0, ep0, h0, f0);
            side0 = !side0;
            m_posKeys += posKey(b0, side0, cast0, ep0);
        }
    }
    m_mode = savedMode;
    refreshResult();
    emit changed();
    evalRefresh();
}

void Backend::deleteFromLibrary(int index) {
    if (index < 0 || index >= m_library.size())
        return;
    QVariantList lib = m_library;
    lib.removeAt(index);
    if (writeLibrary(lib)) {
        m_library = lib;
        m_error.clear();
    } else {
        m_error = tr("Cannot write the library file");
    }
    emit changed();
}

void Backend::saveSession() {
    QVariantMap s;
    s["fen"] = fen();
    s["startFen"] = m_startFen;
    s["history"] = m_history;
    s["lineSan"] = m_lineSan;
    s["cursor"] = m_cursor;
    s["mode"] = m_mode;
    s["level"] = m_level;
    s["humanWhite"] = m_humanWhite;
    s["flipped"] = m_flipped;
    s["result"] = m_result;
    s["soundOn"] = m_soundOn;
    QFile file(dataDir() + "/session.json");
    if (file.open(QIODevice::WriteOnly))
        file.write(QJsonDocument::fromVariant(s).toJson());
}

bool Backend::restoreSession() {
    const QVariantMap s = readSession();
    const QString fen = s.value("fen").toString();
    if (fen.isEmpty())
        return false;
    const QString savedMode = m_mode;
    m_mode = "edit";
    if (!loadFen(fen)) {
        m_mode = savedMode;
        return false;
    }
    m_startFen = s.value("startFen").toString();
    if (m_startFen.isEmpty())
        m_startFen = fen;
    m_history = s.value("history").toStringList();
    m_lineSan = s.value("lineSan").toStringList();
    m_cursor = qBound(0, s.value("cursor").toInt(), m_history.size());
    QString b0, err0, cast0;
    bool side0 = true;
    int ep0 = -1, h0 = 0, f0 = 1;
    if (parseFenFull(m_startFen, b0, side0, cast0, ep0, h0, f0, err0)) {
        m_posKeys = QStringList{posKey(b0, side0, cast0, ep0)};
        for (int i = 0; i < m_cursor; ++i) {
            const Move m = moveFromUci(b0, m_history.at(i));
            b0 = applyMove(b0, m, side0, cast0, ep0, h0, f0);
            side0 = !side0;
            m_posKeys += posKey(b0, side0, cast0, ep0);
        }
    }
    const int savedLevel = s.value("level").toInt();
    m_level = qBound(1, savedLevel > 0 ? savedLevel : 3, 5);
    m_humanWhite = s.value("humanWhite").toBool();
    m_flipped = s.value("flipped").toBool();
    m_soundOn = s.contains("soundOn") ? s.value("soundOn").toBool() : true;
    const QString restoredMode = s.value("mode").toString();
    m_mode = restoredMode.isEmpty() ? QStringLiteral("edit") : restoredMode;
    refreshResult();
    emit changed();
    if (m_mode == "play") {
        evalRefresh();
        maybeEngineMove();
    }
    return true;
}

QString Backend::pgnText(const QString &startFen, const QStringList &lineSan, const QString &result) {
    QString token = "*";
    if (result == "mate-white")
        token = "1-0";
    else if (result == "mate-black")
        token = "0-1";
    else if (!result.isEmpty())
        token = "1/2-1/2";
    QString pgn = "[Event \"Gambit\"]\n[Site \"?\"]\n[Date \"????.??.??\"]\n[Round \"?\"]\n"
                  "[White \"?\"]\n[Black \"?\"]\n[Result \"" + token + "\"]\n";
    if (startFen != boardToFen(startingBoard(), true, "KQkq", -1, 0, 1))
        pgn += "[SetUp \"1\"]\n[FEN \"" + startFen + "\"]\n";
    pgn += "\n";
    const bool startWhite = startFen.split(' ').value(1) == "w";
    for (int i = 0; i < lineSan.size(); ++i) {
        const bool whiteMove = (i % 2 == 0) == startWhite;
        const int number = 1 + (i + (startWhite ? 0 : 1)) / 2;
        if (whiteMove)
            pgn += QString::number(number) + ". ";
        else if (i == 0)
            pgn += QString::number(number) + "... ";
        pgn += lineSan.at(i) + " ";
    }
    return pgn + token + "\n";
}

bool Backend::parsePgn(const QString &text, QString &setupFen, QStringList &sans, QString &error) {
    setupFen = boardToFen(startingBoard(), true, "KQkq", -1, 0, 1);
    QString body;
    bool haveSetup = false;
    QString fenHeader;
    for (const QString &line : text.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('[')) {
            if (trimmed.startsWith("[FEN "))
                fenHeader = trimmed.mid(5).remove('"').remove(']').trimmed();
            if (trimmed.startsWith("[SetUp ") && trimmed.contains("\"1\""))
                haveSetup = true;
            continue;
        }
        body += line + "\n";
    }
    if (haveSetup && !fenHeader.isEmpty())
        setupFen = fenHeader;
    body.remove(QRegularExpression("\\{[^}]*\\}"));
    body.remove(QRegularExpression(";[^\\n]*"));
    body.remove(QRegularExpression("\\$\\d+"));
    body.remove(QRegularExpression("\\d+\\.(\\.\\.)?"));
    sans.clear();
    for (const QString &t : body.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) {
        if (t == "1-0" || t == "0-1" || t == "1/2-1/2" || t == "*")
            continue;
        sans.append(t);
    }
    if (sans.isEmpty()) {
        error = tr("PGN contains no moves");
        return false;
    }
    return true;
}

bool Backend::exportPgn(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        m_error = tr("Cannot write %1").arg(path);
        emit changed();
        return false;
    }
    file.write(pgnText(m_startFen, m_lineSan, m_result).toUtf8());
    m_error.clear();
    emit changed();
    return true;
}

bool Backend::importPgn(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_error = tr("Cannot read %1").arg(path);
        emit changed();
        return false;
    }
    QString setupFen, error;
    QStringList sans;
    if (!parsePgn(QString::fromUtf8(file.readAll()), setupFen, sans, error)) {
        m_error = error;
        emit changed();
        return false;
    }
    if (!loadFen(setupFen))
        return false;
    for (const QString &san : sans) {
        if (!applySan(san))
            return false;
    }
    return true;
}