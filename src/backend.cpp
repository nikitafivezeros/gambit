#include "backend.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>

namespace {
bool isWhitePiece(QChar c) { return c.isUpper() && c != '.'; }
bool sameColor(QChar a, QChar b) { return a != '.' && b != '.' && isWhitePiece(a) == isWhitePiece(b); }
}

Backend::Backend(QObject *parent) : QObject(parent), m_board(startingBoard()) {}

QString Backend::startingBoard() {
    // Row-major from a8: black back rank, black pawns, four empty ranks,
    // white pawns, white back rank.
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

QString Backend::boardToFen(const QString &board, bool whiteToMove) {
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
    return ranks.join('/') + (whiteToMove ? " w" : " b") + " - - 0 1";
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

QString Backend::fen() const {
    return boardToFen(m_board, m_whiteToMove);
}

void Backend::pushUndo() {
    m_undo.append({m_board, m_whiteToMove, m_lastFrom, m_lastTo});
    if (m_undo.size() > 500)
        m_undo.removeFirst();
    m_redo.clear();
}

void Backend::restore(const State &state) {
    m_board = state.board;
    m_whiteToMove = state.whiteToMove;
    m_lastFrom = state.lastFrom;
    m_lastTo = state.lastTo;
    m_selected = -1;
}

void Backend::clickSquare(int index) {
    if (index < 0 || index >= 64)
        return;
    if (m_palette == "erase") {
        removePiece(index);
        return;
    }
    if (!m_palette.isEmpty()) {
        pushUndo();
        m_board[index] = m_palette.at(0);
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
    m_board[index] = m_board.at(m_selected);
    m_board[m_selected] = '.';
    m_lastFrom = m_selected;
    m_lastTo = index;
    m_selected = -1;
    m_whiteToMove = !m_whiteToMove;
    m_error.clear();
    emit changed();
}

void Backend::removePiece(int index) {
    if (index < 0 || index >= 64 || m_board.at(index) == '.')
        return;
    pushUndo();
    m_board[index] = '.';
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
    pushUndo();
    m_board = board;
    m_whiteToMove = side;
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_error.clear();
    emit changed();
    return true;
}

void Backend::reset() {
    pushUndo();
    m_board = startingBoard();
    m_whiteToMove = true;
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_error.clear();
    emit changed();
}

void Backend::clear() {
    pushUndo();
    m_board = QString(64, '.');
    m_lastFrom = m_lastTo = -1;
    m_selected = -1;
    m_error.clear();
    emit changed();
}

void Backend::flip() {
    m_flipped = !m_flipped;
    emit changed();
}

void Backend::toggleSide() {
    pushUndo();
    m_whiteToMove = !m_whiteToMove;
    emit changed();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo.append({m_board, m_whiteToMove, m_lastFrom, m_lastTo});
    restore(m_undo.takeLast());
    m_error.clear();
    emit changed();
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo.append({m_board, m_whiteToMove, m_lastFrom, m_lastTo});
    restore(m_redo.takeLast());
    m_error.clear();
    emit changed();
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