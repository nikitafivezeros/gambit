#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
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

    static QString boardToFen(const QString &board, bool whiteToMove, const QString &castling,
                              int ep, int halfmove, int fullmove);
    static bool parseFen(const QString &fen, QString &board, bool &whiteToMove, QString &error);
    static QString startingBoard();
    static QVector<Move> legalMoves(const QString &board, bool white, const QString &castling, int ep);
    static bool attacked(const QString &board, int sq, bool byWhite);
    static bool inCheck(const QString &board, bool white);
    static QString applyMove(const QString &board, const Move &move, bool white, QString &castling,
                             int &ep, int &halfmove, int &fullmove);
    static int skillForLevel(int level);
    static int depthForLevel(int level);
    static bool insufficientMaterial(const QString &board);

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
    };

    void pushUndo();
    void restore(const State &state);
    void refreshResult();
    void invalidateRights();
    bool engineEnsure();
    void engineGo();
    void engineSendSkill();
    void onEngineOutput();
    void applyAndRecord(const Move &move);
    void maybeEngineMove();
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
    QVector<State> m_undo;
    QVector<State> m_redo;
    QProcess m_engine;
    QString m_engineBuffer;
    bool m_engineReady = false;
    bool m_pendingGo = false;
    bool m_pendingSkill = false;
};