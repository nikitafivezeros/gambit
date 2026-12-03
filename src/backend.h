#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariant>
#include <QVector>

// A chess board with two modes. Edit: any piece goes to any square, both sides
// move, the position round-trips through FEN — the book is the rulebook.
// Play: full rules against Stockfish over UCI, five skill levels.
// Index 0 is a8, row-major from White's viewpoint.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString fen READ fen NOTIFY changed)
    Q_PROPERTY(bool whiteToMove READ whiteToMove NOTIFY changed)
    Q_PROPERTY(bool flipped READ flipped NOTIFY changed)
    Q_PROPERTY(int selected READ selected NOTIFY changed)
    Q_PROPERTY(QString palette READ palette NOTIFY changed)
    Q_PROPERTY(int lastFrom READ lastFrom NOTIFY changed)
    Q_PROPERTY(int lastTo READ lastTo NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(int level READ level NOTIFY changed)
    Q_PROPERTY(bool humanWhite READ humanWhite NOTIFY changed)
    Q_PROPERTY(bool thinking READ thinking NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString line READ line NOTIFY changed)
    Q_PROPERTY(QVariantList lineTokens READ lineTokens NOTIFY changed)
    Q_PROPERTY(int cursor READ cursor NOTIFY changed)
    Q_PROPERTY(bool promoPending READ promoPending NOTIFY changed)
    Q_PROPERTY(QString eval READ eval NOTIFY changed)
    Q_PROPERTY(bool evalThinking READ evalThinking NOTIFY changed)
    Q_PROPERTY(bool analyzing READ analyzing NOTIFY changed)
    Q_PROPERTY(QVariantList bestMove READ bestMove NOTIFY changed)
    Q_PROPERTY(QString result READ result NOTIFY changed)
    Q_PROPERTY(bool engineDown READ engineDown NOTIFY changed)
    Q_PROPERTY(QVariantList library READ library NOTIFY changed)
    Q_PROPERTY(bool soundOn READ soundOn NOTIFY changed)
    Q_PROPERTY(QVariantList capturedWhite READ capturedWhite NOTIFY changed)
    Q_PROPERTY(QVariantList capturedBlack READ capturedBlack NOTIFY changed)
    Q_PROPERTY(int materialDiff READ materialDiff NOTIFY changed)

public:
    struct Move {
        int from = -1;
        int to = -1;
        QChar promo;
        bool ep = false;
        bool castle = false;
        QString uci() const;
    };

    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QString fen() const;
    bool whiteToMove() const { return m_whiteToMove; }
    bool flipped() const { return m_flipped; }
    int selected() const { return m_selected; }
    QString palette() const { return m_palette; }
    int lastFrom() const { return m_lastFrom; }
    int lastTo() const { return m_lastTo; }
    QString error() const { return m_error; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString mode() const { return m_mode; }
    int level() const { return m_level; }
    bool humanWhite() const { return m_humanWhite; }
    bool thinking() const { return m_thinking; }
    QString status() const;
    QString line() const;
    QVariantList lineTokens() const;
    int cursor() const { return m_cursor; }
    bool promoPending() const { return m_pendingFrom >= 0; }
    QString eval() const { return m_eval; }
    bool evalThinking() const { return m_evalThinking; }
    bool analyzing() const { return m_analyzing; }
    QVariantList bestMove() const;
    QString result() const { return m_result; }
    bool engineDown() const { return m_engineDown; }
    QVariantList library() const { return m_library; }
    bool soundOn() const { return m_soundOn; }
    QVariantList capturedWhite() const;
    QVariantList capturedBlack() const;
    int materialDiff() const;

    Q_INVOKABLE QString pieceAt(int index) const;
    Q_INVOKABLE void clickSquare(int index);
    Q_INVOKABLE void removePiece(int index);
    Q_INVOKABLE void selectPalette(const QString &piece);
    Q_INVOKABLE bool loadFen(const QString &fen);
    Q_INVOKABLE void reset();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void flip();
    Q_INVOKABLE void toggleSide();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void copyFen();
    Q_INVOKABLE void compactWindow();
    Q_INVOKABLE void toggleMode();
    Q_INVOKABLE void setLevel(int level);
    Q_INVOKABLE void newGame();
    Q_INVOKABLE void swapSide();
    Q_INVOKABLE bool input(const QString &text);
    Q_INVOKABLE bool applySan(const QString &san);
    Q_INVOKABLE void jumpTo(int ply);
    Q_INVOKABLE void stepBack();
    Q_INVOKABLE void stepForward();
    Q_INVOKABLE void choosePromo(const QString &piece);
    Q_INVOKABLE void copyLine();
    Q_INVOKABLE void toggleAnalysis();
    Q_INVOKABLE void restartEngine();
    Q_INVOKABLE void movePiece(int from, int to);
    Q_INVOKABLE QVariantList targetsFrom(int from) const;
    Q_INVOKABLE void saveToLibrary(const QString &name);
    Q_INVOKABLE void loadFromLibrary(int index);
    Q_INVOKABLE void deleteFromLibrary(int index);
    Q_INVOKABLE bool exportPgn(const QString &path);
    Q_INVOKABLE bool importPgn(const QString &path);
    Q_INVOKABLE bool restoreSession();
    Q_INVOKABLE void saveSession();
    Q_INVOKABLE void toggleSound();
    Q_INVOKABLE bool loadDiagram(const QString &path);

    static QString dataDir();
    static QVariantList readLibrary();
    static bool writeLibrary(const QVariantList &entries);
    static QVariantMap readSession();
    static QString pgnText(const QString &startFen, const QStringList &lineSan, const QString &result);
    static bool parsePgn(const QString &text, QString &setupFen, QStringList &sans, QString &error);
    static bool validatePlayFen(const QString &board, bool side, QString &error);

    static QString sanForMove(const QString &board, bool white, const QString &castling, int ep,
                              const Move &move);
    static bool parseSan(const QString &san, const QString &board, bool white,
                         const QString &castling, int ep, Move &out, QString &error);

    static QString boardToFen(const QString &board, bool whiteToMove, const QString &castling,
                              int ep, int halfmove, int fullmove);
    static bool parseFen(const QString &fen, QString &board, bool &whiteToMove, QString &error);
    static bool parseFenFull(const QString &fen, QString &board, bool &whiteToMove, QString &castling,
                             int &ep, int &halfmove, int &fullmove, QString &error);
    static Move moveFromUci(const QString &board, const QString &uci);
    static QString startingBoard();
    static QVector<Move> legalMoves(const QString &board, bool white, const QString &castling, int ep);
    static bool attacked(const QString &board, int sq, bool byWhite);
    static bool inCheck(const QString &board, bool white);
    static QString applyMove(const QString &board, const Move &move, bool white, QString &castling,
                             int &ep, int &halfmove, int &fullmove);
    static int skillForLevel(int level);
    static int depthForLevel(int level);
    static bool insufficientMaterial(const QString &board);
    static QVariantList capturedFor(const QString &board, const QString &baseline, bool white);
    static int materialDiffFor(const QString &board);
    static QString posKey(const QString &board, bool white, const QString &castling, int ep);

signals:
    void changed();

private:
    struct State {
        QString board;
        bool whiteToMove;
        int lastFrom;
        int lastTo;
        QString castling;
        int ep;
        int halfmove;
        int fullmove;
        QString startFen;
        QStringList history;
        QStringList lineSan;
        QStringList posKeys;
        int cursor;
        bool breaksLine;
    };

    void pushUndo(bool breaksLine = false);
    void restore(const State &state);
    void undoOne();
    void redoOne();
    void refreshResult();
    void invalidateRights();
    bool engineEnsure();
    void engineGo();
    void engineSendSkill();
    void onEngineOutput();
    bool evalEnsure();
    void evalRefresh();
    void onEvalOutput();
    void applyAndRecord(const Move &move);
    void maybeEngineMove();
    void playSound(bool capture);
    State snapshot() const;

    QString m_board;
    bool m_whiteToMove = true;
    bool m_flipped = false;
    int m_selected = -1;
    QString m_palette;
    int m_lastFrom = -1;
    int m_lastTo = -1;
    QString m_error;
    QString m_castling = "KQkq";
    int m_ep = -1;
    int m_halfmove = 0;
    int m_fullmove = 1;
    QString m_mode = "edit";
    int m_level = 3;
    bool m_humanWhite = true;
    bool m_thinking = false;
    QString m_result;
    QString m_startFen;
    QStringList m_history;
    QStringList m_lineSan;
    QStringList m_posKeys;
    int m_cursor = 0;
    int m_pendingFrom = -1;
    int m_pendingTo = -1;
    QVector<State> m_undo;
    QVector<State> m_redo;
    QProcess m_engine;
    QString m_engineBuffer;
    bool m_engineReady = false;
    bool m_pendingGo = false;
    bool m_pendingSkill = false;
    QProcess m_evalEngine;
    QString m_evalBuffer;
    bool m_evalReady = false;
    bool m_evalPending = false;
    QString m_eval;
    bool m_evalThinking = false;
    bool m_analyzing = false;
    int m_bestFrom = -1;
    int m_bestTo = -1;
    bool m_engineDown = false;
    QTimer m_replyDelay;
    QVariantList m_library;
    QTimer m_sessionSave;
    bool m_soundOn = true;
    QString m_moveSound;
    QString m_captureSound;
};