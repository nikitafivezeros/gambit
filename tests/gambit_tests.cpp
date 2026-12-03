#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "book.h"
#include "recognize.h"
#include "theme.h"
#include "translator.h"

class GambitTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void librarySaveLoadDelete()
    {
        Backend backend;
        QVERIFY(backend.applySan("e4"));
        QVERIFY(backend.applySan("e5"));
        backend.saveToLibrary("Italian");
        QCOMPARE(backend.library().size(), 1);
        backend.reset();
        backend.loadFromLibrary(0);
        QCOMPARE(backend.cursor(), 2);
        QCOMPARE(backend.line(), QString("1. e4 e5"));
        backend.deleteFromLibrary(0);
        QCOMPARE(backend.library().size(), 0);
    }

    void sessionRestores()
    {
        Backend backend;
        QVERIFY(backend.applySan("e4"));
        QVERIFY(backend.applySan("c5"));
        backend.saveSession();
        Backend other;
        QVERIFY(other.restoreSession());
        QCOMPARE(other.fen(), backend.fen());
        QCOMPARE(other.line(), backend.line());
        QCOMPARE(other.cursor(), 2);
    }

    void pgnRoundTrip()
    {
        Backend backend;
        QVERIFY(backend.applySan("e4"));
        QVERIFY(backend.applySan("e5"));
        QVERIFY(backend.applySan("Nf3"));
        QTemporaryDir dir;
        const QString path = dir.filePath("game.pgn");
        QVERIFY(backend.exportPgn(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QString setup, error;
        QStringList sans;
        QVERIFY(Backend::parsePgn(QString::fromUtf8(file.readAll()), setup, sans, error));
        QCOMPARE(sans, QStringList({"e4", "e5", "Nf3"}));
        Backend other;
        QVERIFY(other.importPgn(path));
        QCOMPARE(other.line(), backend.line());
    }

    void cliFenCheck()
    {
        QProcess proc;
        proc.start(QCoreApplication::applicationDirPath() + "/../gambit",
                   {"fen", "check", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"});
        QVERIFY(proc.waitForFinished(5000));
        QCOMPARE(proc.exitCode(), 0);
        QProcess bad;
        bad.start(QCoreApplication::applicationDirPath() + "/../gambit", {"fen", "check", "8/8/8/8/8/8/8/K7 w"});
        QVERIFY(bad.waitForFinished(5000));
        QCOMPARE(bad.exitCode(), 1);
    }

    void movePieceAndTargets()
    {
        Backend backend;
        backend.movePiece(52, 36);
        QCOMPARE(backend.pieceAt(36), QString("P"));
        backend.movePiece(0, 40); // illegal free move in edit is allowed (editor)
        QCOMPARE(backend.pieceAt(40), QString("r"));
    }

    void fakeEngineHandshakeAndCrash()
    {
        QTemporaryDir dir;
        const QString script = dir.filePath("stockfish");
        auto writeScript = [&](const QByteArray &body) {
            QFile file(script);
            if (!file.open(QIODevice::WriteOnly))
                return false;
            file.write(body);
            file.close();
            return QFile::setPermissions(script, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        QVERIFY(writeScript("#!/bin/sh\nwhile IFS= read -r line; do\n"
                            "case \"$line\" in\n"
                            "uci) echo uciok;;\n"
                            "isready) echo readyok;;\n"
                            "go*) echo \"info depth 1 score cp 20\"; echo bestmove a7a6;;\n"
                            "stop) echo bestmove a7a6;;\n"
                            "quit) exit 0;;\n"
                            "esac\ndone\n"));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toUtf8() + ":" + oldPath);
        {
            Backend backend;
            backend.toggleMode();
            QCOMPARE(backend.mode(), QString("play"));
            QVERIFY(backend.applySan("e4"));
            QTRY_VERIFY_WITH_TIMEOUT(backend.cursor() == 2, 8000);
            QCOMPARE(backend.pieceAt(16), QString("p")); // a7a6
            QVERIFY(!backend.eval().isEmpty());
            QVERIFY(backend.targetsFrom(36).contains(28)); // e4-e5 after 1.e4 a6
            // crash on go
            QVERIFY(writeScript("#!/bin/sh\nwhile IFS= read -r line; do\n"
                                "case \"$line\" in\n"
                                "uci) echo uciok;;\n"
                                "isready) echo readyok;;\n"
                                "go*) exit 1;;\n"
                                "esac\ndone\n"));
            backend.restartEngine();
            QVERIFY(backend.applySan("d4"));
            QTRY_VERIFY_WITH_TIMEOUT(backend.engineDown(), 8000);
            QVERIFY(!backend.error().isEmpty());
            QVERIFY(writeScript("#!/bin/sh\nwhile IFS= read -r line; do\n"
                                "case \"$line\" in\n"
                                "uci) echo uciok;;\n"
                                "isready) echo readyok;;\n"
                                "go*) echo bestmove a7a6;;\n"
                                "stop) echo bestmove a7a6;;\n"
                                "quit) exit 0;;\n"
                                "esac\ndone\n"));
            backend.restartEngine();
            QTRY_VERIFY_WITH_TIMEOUT(!backend.engineDown(), 8000);
        }
        qputenv("PATH", oldPath);
    }

    void soundFilesAndToggle()
    {
        Backend backend;
        QVERIFY(backend.soundOn());
        QVERIFY(QFile::exists(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/move.wav"));
        QVERIFY(QFile::exists(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/capture.wav"));
        backend.toggleSound();
        QVERIFY(!backend.soundOn());
        backend.saveSession();
        Backend other;
        QVERIFY(other.restoreSession());
        QVERIFY(!other.soundOn());
        other.toggleSound();
        other.saveSession();
    }

    void recognizeRoundTrip()
    {
        const QString board = Backend::startingBoard();
        const QImage image = recognize::renderBoard(board, 480);
        QString error;
        QCOMPARE(recognize::fenFromImage(image, error), board);
        // A 180-degree (black-side) view reads back reversed: orientation is
        // assumed white-at-bottom, square colors cannot distinguish it.
        QString reversed;
        for (int i = 63; i >= 0; --i)
            reversed += board.at(i);
        QCOMPARE(recognize::fenFromImage(recognize::renderBoard(reversed, 480), error), reversed);
    }

    void recognizeMidGameAndLoadDiagram()
    {
        Backend backend;
        QVERIFY(backend.applySan("e4"));
        QVERIFY(backend.applySan("e5"));
        QVERIFY(backend.applySan("Nf3"));
        QVERIFY(backend.applySan("Nc6"));
        QVERIFY(backend.applySan("Bb5"));
        QString board;
        for (int i = 0; i < 64; ++i)
            board += backend.pieceAt(i);
        QTemporaryDir dir;
        const QString path = dir.filePath("diag.png");
        QVERIFY(recognize::renderBoard(board, 480).save(path));
        Backend other;
        QVERIFY(other.loadDiagram(path));
        QString loaded;
        for (int i = 0; i < 64; ++i)
            loaded += other.pieceAt(i);
        QCOMPARE(loaded, board);
    }

    void bookFb2AndEpub()
    {
        QTemporaryDir dir;
        QFile fb2(dir.filePath("book.fb2"));
        QVERIFY(fb2.open(QIODevice::WriteOnly));
        fb2.write("<?xml version=\"1.0\"?><FictionBook xmlns:l=\"http://www.w3.org/1999/xlink\"><description><title-info>"
                  "<book-title>Test Book</book-title></title-info></description>"
                  "<body><section><title><p>Chapter</p></title><p>Hello board</p>"
                  "<image l:href=\"#i1\"/>"
                  "<binary id=\"i1\" content-type=\"image/png\">iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==</binary>"
                  "</section></body></FictionBook>");
        fb2.close();
        Book book;
        QVERIFY(book.openBook(dir.filePath("book.fb2")));
        QCOMPARE(book.chapterCount(), 1);
        QCOMPARE(book.bookTitle(), QString("Test Book"));
        QVERIFY(book.bookHtml().contains("Hello board"));
        QVERIFY(book.bookHtml().contains("diagram:0"));

        QDir(dir.path()).mkpath("META-INF");
        QDir(dir.path()).mkpath("OEBPS");
        auto write = [&](const QString &rel, const QByteArray &data) {
            QFile f(dir.filePath(rel));
            if (!f.open(QIODevice::WriteOnly))
                return false;
            f.write(data);
            return true;
        };
        QVERIFY(write("META-INF/container.xml",
                      "<?xml version=\"1.0\"?><container><rootfiles>"
                      "<rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
                      "</rootfiles></container>"));
        QVERIFY(write("OEBPS/content.opf",
                      "<?xml version=\"1.0\"?><package xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><metadata><dc:title>EPUB Book</dc:title></metadata>"
                      "<manifest><item id=\"c1\" href=\"ch1.xhtml\" media-type=\"application/xhtml+xml\"/>"
                      "<item id=\"img\" href=\"diag.png\" media-type=\"image/png\"/></manifest>"
                      "<spine><itemref idref=\"c1\"/></spine></package>"));
        QVERIFY(write("OEBPS/ch1.xhtml",
                      "<html><body><p>Diagram below</p><img src=\"diag.png\"/></body></html>"));
        QVERIFY(recognize::renderBoard(Backend::startingBoard(), 480).save(dir.filePath("OEBPS/diag.png")));
        QProcess tar;
        tar.start("bsdtar", {"-a", "-cf", dir.filePath("book.epub"), "-C", dir.path(), "META-INF", "OEBPS"});
        QVERIFY(tar.waitForFinished(10000));
        Book epub;
        QVERIFY(epub.openBook(dir.filePath("book.epub")));
        QCOMPARE(epub.chapterCount(), 1);
        QCOMPARE(epub.bookTitle(), QString("EPUB Book"));
        QVERIFY(epub.bookHtml().contains("diagram:0"));
        QVERIFY(QFile::exists(epub.diagramPath(0)));
        Backend backend;
        QVERIFY(backend.loadDiagram(epub.diagramPath(0)));
        QCOMPARE(backend.fen(), QString("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));
    }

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
        QCOMPARE(moves.size(), 4);
        Backend::Move queen;
        for (const auto &m : moves)
            if (m.promo == 'Q')
                queen = m;
        QCOMPARE(queen.promo, QChar('Q'));
        QString castling;
        int ep = -1, half = 0, full = 1;
        const QString next = Backend::applyMove(board, queen, true, castling, ep, half, full);
        QCOMPARE(next.at(0), QString("Q"));
    }

    void sanLineAndNavigation()
    {
        Backend backend;
        QVERIFY(backend.applySan("e4"));
        QVERIFY(backend.applySan("e5"));
        QVERIFY(backend.applySan("Nf3"));
        QCOMPARE(backend.line(), QString("1. e4 e5 2. Nf3"));
        QCOMPARE(backend.cursor(), 3);
        backend.jumpTo(1);
        QCOMPARE(backend.cursor(), 1);
        QCOMPARE(backend.pieceAt(36), QString("P"));
        QCOMPARE(backend.pieceAt(28), QString("."));
        backend.stepForward();
        QCOMPARE(backend.cursor(), 2);
        backend.jumpTo(3);
        QCOMPARE(backend.cursor(), 3);
        backend.stepBack();
        QCOMPARE(backend.cursor(), 2);
        QCOMPARE(backend.line(), QString("1. e4 e5 2. Nf3"));
    }

    void sanDisambiguationAndErrors()
    {
        Backend backend;
        QVERIFY(backend.loadFen("8/8/8/8/8/5N2/8/1N2K3 w - - 0 1"));
        QVERIFY(!backend.applySan("Nd2"));
        QVERIFY(backend.error().contains("Ambiguous"));
        QVERIFY(backend.applySan("Nbd2"));
        QVERIFY(backend.line().contains("Nbd2"));
        QVERIFY(!backend.applySan("Ke5"));
        QVERIFY(!backend.applySan("garbage"));
    }

    void sanMateSuffixAndCastling()
    {
        Backend backend;
        QVERIFY(backend.applySan("f3"));
        QVERIFY(backend.applySan("e5"));
        QVERIFY(backend.applySan("g4"));
        QVERIFY(backend.applySan("Qh4#"));
        QCOMPARE(backend.line(), QString("1. f3 e5 2. g4 Qh4#"));
        Backend castler;
        QVERIFY(castler.loadFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"));
        QVERIFY(castler.applySan("O-O"));
        QCOMPARE(castler.pieceAt(61), QString("R"));
        QCOMPARE(castler.line(), QString("1. O-O"));
    }

    void sanPromotionInput()
    {
        Backend backend;
        QVERIFY(backend.loadFen("8/P7/8/8/8/8/8/K6k w - - 0 1"));
        QVERIFY(backend.applySan("a8=Q"));
        QCOMPARE(backend.pieceAt(0), QString("Q"));
    }

    void promoChoiceAndAutoFlip()
    {
        if (QStandardPaths::findExecutable("stockfish").isEmpty() &&
            QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"}).isEmpty())
            QSKIP("Stockfish not installed");
        Backend backend;
        backend.toggleMode();
        QCOMPARE(backend.mode(), QString("play"));
        QVERIFY(backend.loadFen("8/P7/8/8/8/8/8/K6k w - - 0 1"));
        backend.clickSquare(8);  // a7
        backend.clickSquare(0);  // a8 -> promotion choice
        QVERIFY(backend.promoPending());
        backend.choosePromo("N");
        QVERIFY(!backend.promoPending());
        QCOMPARE(backend.pieceAt(0), QString("N"));
        backend.swapSide();
        QCOMPARE(backend.humanWhite(), false);
        QCOMPARE(backend.flipped(), true);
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

    void capturedAndMaterial()
    {
        Backend backend;
        QCOMPARE(backend.capturedWhite().size(), 0);
        QCOMPARE(backend.capturedBlack().size(), 0);
        QCOMPARE(backend.materialDiff(), 0);
        QVERIFY(backend.applySan("e4"));
        QVERIFY(backend.applySan("d5"));
        QVERIFY(backend.applySan("exd5"));
        QCOMPARE(backend.capturedBlack().size(), 1);
        QCOMPARE(backend.capturedBlack().at(0).toString(), QString("p"));
        QCOMPARE(backend.capturedWhite().size(), 0);
        QCOMPARE(backend.materialDiff(), 1);
        Backend setup;
        QVERIFY(setup.loadFen("8/8/8/3n4/4P3/8/8/8 w - - 0 1"));
        QVERIFY(setup.applySan("exd5"));
        QCOMPARE(setup.capturedBlack().size(), 1);
        QCOMPARE(setup.capturedBlack().at(0).toString(), QString("n"));
        QCOMPARE(setup.materialDiff(), 1);
    }

    void evalDuringPlay()
    {
        if (QStandardPaths::findExecutable("stockfish").isEmpty() &&
            QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"}).isEmpty())
            QSKIP("Stockfish not installed");
        Backend backend;
        backend.toggleMode();
        QVERIFY(backend.applySan("e4"));
        QTRY_VERIFY_WITH_TIMEOUT(!backend.eval().isEmpty(), 8000);
        QVERIFY(backend.eval().startsWith("+"));
    }

    void replyIsDelayed()
    {
        if (QStandardPaths::findExecutable("stockfish").isEmpty() &&
            QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"}).isEmpty())
            QSKIP("Stockfish not installed");
        Backend backend;
        backend.toggleMode();
        QVERIFY(backend.applySan("e4"));
        QCOMPARE(backend.cursor(), 1);
        QVERIFY(backend.thinking());
        QTRY_VERIFY_WITH_TIMEOUT(backend.cursor() == 2, 8000);
    }

    void repetitionAndFiftyMoves()
    {
        Backend backend;
        for (const char *san : {"Nf3", "Nf6", "Ng1", "Ng8", "Nf3", "Nf6", "Ng1", "Ng8"})
            QVERIFY(backend.applySan(QString::fromUtf8(san)));
        QCOMPARE(backend.result(), QString("repetition"));
        Backend fifty;
        QVERIFY(fifty.loadFen("8/8/8/8/8/8/8/KR5k w - - 99 60"));
        QVERIFY(fifty.applySan("Rb2"));
        QCOMPARE(fifty.result(), QString("fifty"));
    }

    void playFenValidation()
    {
        if (QStandardPaths::findExecutable("stockfish").isEmpty() &&
            QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"}).isEmpty())
            QSKIP("Stockfish not installed");
        Backend backend;
        backend.toggleMode();
        QVERIFY(!backend.loadFen("8/8/8/8/8/8/8/K7 w - - 0 1"));
        QVERIFY(!backend.loadFen("P7/8/8/8/8/8/8/K6k w - - 0 1"));
        QVERIFY(!backend.loadFen("8/8/8/8/8/8/8/K6r b - - 0 1"));
        QVERIFY(backend.loadFen("8/8/8/8/8/8/8/K6k w - - 0 1"));
    }

    void analysisArrowInEdit()
    {
        if (QStandardPaths::findExecutable("stockfish").isEmpty() &&
            QStandardPaths::findExecutable("stockfish", {QDir::homePath() + "/.local/bin"}).isEmpty())
            QSKIP("Stockfish not installed");
        Backend backend;
        backend.toggleAnalysis();
        QVERIFY(backend.analyzing());
        QTRY_VERIFY_WITH_TIMEOUT(backend.bestMove().length() == 2, 8000);
        QVERIFY(!backend.eval().isEmpty());
        backend.toggleAnalysis();
        QVERIFY(!backend.analyzing());
        QCOMPARE(backend.bestMove().length(), 0);
        QCOMPARE(backend.eval(), QString());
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