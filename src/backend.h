#pragma once

#include <QObject>
#include <QString>
#include <QVector>

// A free chess board: any piece goes to any square, both sides move, and the
// position round-trips through FEN. No rules are enforced — the book is the
// rulebook. Index 0 is a8, row-major from White's viewpoint.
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

public:
    explicit Backend(QObject *parent = nullptr);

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

    static QString boardToFen(const QString &board, bool whiteToMove);
    static bool parseFen(const QString &fen, QString &board, bool &whiteToMove, QString &error);
    static QString startingBoard();

signals:
    void changed();

private:
    struct State {
        QString board;
        bool whiteToMove;
        int lastFrom;
        int lastTo;
    };

    void pushUndo();
    void restore(const State &state);

    QString m_board;
    bool m_whiteToMove = true;
    bool m_flipped = false;
    int m_selected = -1;
    QString m_palette;
    int m_lastFrom = -1;
    int m_lastTo = -1;
    QString m_error;
    QVector<State> m_undo;
    QVector<State> m_redo;
};