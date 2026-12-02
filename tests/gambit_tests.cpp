#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class GambitTests : public QObject {
    Q_OBJECT

private slots:
    void startingPositionFen()
    {
        Backend backend;
        QCOMPARE(backend.fen(), QString("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));
        QCOMPARE(backend.pieceAt(0), QString("r"));
        QCOMPARE(backend.pieceAt(63), QString("R"));
    }

    void fenRoundTrip()
    {
        const QString fen = "r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 4 4";
        QString board;
        bool side = true;
        QString error;
        QVERIFY(Backend::parseFen(fen, board, side, error));
        QVERIFY(error.isEmpty());
        QCOMPARE(side, false);
        QCOMPARE(Backend::boardToFen(board, side, "KQkq", -1, 4, 4), fen);
    }

    void fenRejectsBadInput()
    {
        QString board;
        bool side = true;
        QString error;
        QVERIFY(!Backend::parseFen("", board, side, error));
        QVERIFY(!Backend::parseFen("8/8/8", board, side, error));
        QVERIFY(!Backend::parseFen("9/8/8/8/8/8/8/8 w", board, side, error));
        QVERIFY(!Backend::parseFen("8p/8/8/8/8/8/8/8 w", board, side, error));
        QVERIFY(!Backend::parseFen("p8/8/8/8/8/8/8/8 w", board, side, error));
        QVERIFY(!Backend::parseFen("x7/8/8/8/8/8/8/8 w", board, side, error));
        QVERIFY(!Backend::parseFen("8/8/8/8/8/8/8/8 x", board, side, error));
        QVERIFY(!error.isEmpty());
    }

    void loadFenKeepsBoardOnError()
    {
        Backend backend;
        const QString before = backend.fen();
        QVERIFY(!backend.loadFen("garbage"));
        QCOMPARE(backend.fen(), before);
        QVERIFY(!backend.error().isEmpty());
        QVERIFY(backend.loadFen("8/8/8/8/8/8/8/K6k b"));
        QVERIFY(backend.error().isEmpty());
        QCOMPARE(backend.whiteToMove(), false);
    }

    void freeMoveCapturesAndSwitchesSide()
    {
        Backend backend;
        QVERIFY(backend.loadFen("8/8/8/3p4/4P3/8/8/8 w"));
        backend.clickSquare(36); // e4
        QCOMPARE(backend.selected(), 36);
        backend.clickSquare(36); // deselect
        QCOMPARE(backend.selected(), -1);
        backend.clickSquare(36); // e4
        backend.clickSquare(27); // d5, capture
        QCOMPARE(backend.pieceAt(27), QString("P"));
        QCOMPARE(backend.pieceAt(36), QString("."));
        QCOMPARE(backend.whiteToMove(), false);
        QCOMPARE(backend.lastFrom(), 36);
        QCOMPARE(backend.lastTo(), 27);
    }

    void sameColorClickReselects()
    {
        Backend backend;
        backend.clickSquare(52); // e2? row 6 file 4 = 52 -> e2 pawn
        backend.clickSquare(51); // d2 pawn, same color
        QCOMPARE(backend.selected(), 51);
    }

    void paletteStampsAndEraserRemoves()
    {
        Backend backend;
        backend.clear();
        backend.selectPalette("Q");
        backend.clickSquare(27);
        backend.clickSquare(28);
        QCOMPARE(backend.pieceAt(27), QString("Q"));
        QCOMPARE(backend.pieceAt(28), QString("Q"));
        backend.selectPalette("erase");
        backend.clickSquare(27);
        QCOMPARE(backend.pieceAt(27), QString("."));
        backend.selectPalette("");
        backend.removePiece(28);
        QCOMPARE(backend.pieceAt(28), QString("."));
    }

    void undoRedoRestoresEverything()
    {
        Backend backend;
        const QString start = backend.fen();
        backend.clickSquare(52); // e2
        backend.clickSquare(36); // e4
        const QString afterMove = backend.fen();
        QVERIFY(backend.canUndo());
        backend.undo();
        QCOMPARE(backend.fen(), start);
        QCOMPARE(backend.whiteToMove(), true);
        QVERIFY(backend.canRedo());
        backend.redo();
        QCOMPARE(backend.fen(), afterMove);
        backend.undo();
        backend.reset();
        QVERIFY(!backend.canRedo());
    }

    void flipKeepsFen()
    {
        Backend backend;
        const QString fen = backend.fen();
        backend.flip();
        QVERIFY(backend.flipped());
        QCOMPARE(backend.fen(), fen);
    }

    void toggleSideAndClear()
    {
        Backend backend;
        backend.toggleSide();
        QCOMPARE(backend.whiteToMove(), false);
        backend.clear();
        QCOMPARE(backend.fen(), QString("8/8/8/8/8/8/8/8 b - - 0 1"));
        backend.undo();
        QCOMPARE(backend.whiteToMove(), false);
        backend.undo();
        QCOMPARE(backend.whiteToMove(), true);
    }

    void startposHas20LegalMoves()
    {
        QCOMPARE(Backend::legalMoves(Backend::startingBoard(), true, "KQkq", -1).size(), 20);
    }

    void foolsMateIsMate()
    {
        QString board = Backend::startingBoard();
        QString castling = "KQkq";
        int ep = -1, half = 0, full = 1;
        bool white = true;
        const QStringList seq = {"f2f3", "e7e5", "g2g4", "d8h4"};
        for (const QString &uci : seq) {
            const int from = (8 - (uci.at(1).digitValue())) * 8 + (uci.at(0).toLatin1() - 'a');
            const int to = (8 - (uci.at(3).digitValue())) * 8 + (uci.at(2).toLatin1() - 'a');
            const auto moves = Backend::legalMoves(board, white, castling, ep);
            bool found = false;
            for (const auto &m : moves)
                if (m.from == from && m.to == to) {
                    board = Backend::applyMove(board, m, white, castling, ep, half, full);
                    white = !white;
                    found = true;
                    break;
                }
            QVERIFY(found);
        }
        QVERIFY(Backend::legalMoves(board, white, castling, ep).isEmpty());
        QVERIFY(Backend::inCheck(board, white));
    }

    void castlingMovesRookAndLosesRights()
    {
        QString board;
        bool side;
        QString error;
        QVERIFY(Backend::parseFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", board, side, error));
        const auto moves = Backend::legalMoves(board, true, "KQkq", -1);
        bool shortFound = false, longFound = false;
        for (const auto &m : moves) {
            if (m.from == 60 && m.to == 62) shortFound = true;
            if (m.from == 60 && m.to == 58) longFound = true;
        }
        QVERIFY(shortFound);
        QVERIFY(longFound);
        QString castling = "KQkq";
        int ep = -1, half = 0, full = 1;
        Backend::Move castle{60, 62, QChar(), false, true};
        const QString next = Backend::applyMove(board, castle, true, castling, ep, half, full);
        QCOMPARE(next.at(61), QString("R"));
        QCOMPARE(next.at(63), QString("."));
        QCOMPARE(castling, QString("kq"));
    }

    void enPassantCaptures()
    {
        QString board;
        bool side;
        QString error;
        QVERIFY(Backend::parseFen("8/8/8/3pP3/8/8/8/8 w - d6 0 1", board, side, error));
        const int ep = (8 - 6) * 8 + 3;
        const auto moves = Backend::legalMoves(board, true, "", ep);
        bool found = false;
        for (const auto &m : moves)
            if (m.from == 28 && m.to == 19 && m.ep)
                found = true;
        QVERIFY(found);
        QString castling;
        int ep2 = -1, half = 0, full = 1;
        Backend::Move epMove{28, 19, QChar(), true, false};
        const QString next = Backend::applyMove(board, epMove, true, castling, ep2, half, full);
        QCOMPARE(next.at(19), QString("P"));
        QCOMPARE(next.at(27), QString("."));
    }

    void promotionQueens()
    {
        QString board;
        bool side;
        QString error;
        QVERIFY(Backend::parseFen("8/P7/8/8/8/8/8/8 w - - 0 1", board, side, error));
        const auto moves = Backend::legalMoves(board, true, "", -1);
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves.at(0).promo, QChar('Q'));
        QString castling;
        int ep = -1, half = 0, full = 1;
        const QString next = Backend::applyMove(board, moves.at(0), true, castling, ep, half, full);
        QCOMPARE(next.at(0), QString("Q"));
    }

    void stalemateDetected()
    {
        QString board;
        bool side;
        QString error;
        QVERIFY(Backend::parseFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1", board, side, error));
        QVERIFY(Backend::legalMoves(board, false, "", -1).isEmpty());
        QVERIFY(!Backend::inCheck(board, false));
    }

    void pinnedRookStaysOnFile()
    {
        QString board;
        bool side;
        QString error;
        QVERIFY(Backend::parseFen("4k3/4r3/8/8/8/8/4R3/4K3 w - - 0 1", board, side, error));
        const auto moves = Backend::legalMoves(board, true, "", -1);
        for (const auto &m : moves)
            if (m.from == 52)
                QCOMPARE(m.to % 8, 4);
    }

    void insufficientMaterialCases()
    {
        auto board = [](const QString &fen) {
            QString b;
            bool side;
            QString error;
            Backend::parseFen(fen, b, side, error);
            return b;
        };
        QVERIFY(Backend::insufficientMaterial(board("8/8/8/8/8/8/8/K6k w")));
        QVERIFY(Backend::insufficientMaterial(board("8/8/8/8/8/8/8/KN5k w")));
        QVERIFY(!Backend::insufficientMaterial(board("8/8/8/8/8/8/8/KR5k w")));
        QVERIFY(!Backend::insufficientMaterial(board("8/8/8/8/8/8/8/KP5k w")));
    }

    void levelMapping()
    {
        QCOMPARE(Backend::skillForLevel(1), 0);
        QCOMPARE(Backend::skillForLevel(5), 20);
        QCOMPARE(Backend::depthForLevel(1), 2);
        QCOMPARE(Backend::depthForLevel(5), 18);
        QCOMPARE(Backend::skillForLevel(9), 20);
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
        QCOMPARE(theme.mode(), QString("dark"));
    }

    void themeReadsColors()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("mode = \"light\"\naccent = \"#205EA6\"\nbackground = \"#FFFCF0\"\n"
                     "foreground = \"#100F0F\"\nselection = \"#CECDC3\"\nmuted = \"#B7B5AC\"\nred = \"#D14D41\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#205EA6"));
        QCOMPARE(theme.accentForeground(), QString("white"));
        QCOMPARE(theme.mode(), QString("light"));
        QCOMPARE(theme.background(), QString("#FFFCF0"));
        QCOMPARE(theme.foreground(), QString("#100F0F"));
        QCOMPARE(theme.selection(), QString("#CECDC3"));
        QCOMPARE(theme.muted(), QString("#B7B5AC"));
        QCOMPARE(theme.red(), QString("#D14D41"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorReadsRussianCatalog()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/ru.json", R"({"White to move": "Ход белых"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("ru"));
        QCOMPARE(translator.translate("Main", "White to move"), QString("Ход белых"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QCOMPARE(Translator::pluralCategory("ru", 21), QString("one"));
        QCOMPARE(Translator::pluralCategory("ru", 22), QString("few"));
        QCOMPARE(Translator::pluralCategory("ru", 25), QString("many"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(GambitTests)
#include "gambit_tests.moc"