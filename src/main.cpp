// Gambit — a minimal chess board for checking positions from a book.

#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include <cstdio>

#include "backend.h"
#include "book.h"
#include "theme.h"
#include "translator.h"

namespace {
int fail(const QString &message) {
    fprintf(stderr, "%s\n", qPrintable(message));
    return 1;
}

// Headless commands, no display needed:
//   gambit fen check "<fen>"
//   gambit pgn export <out.pgn> | import <in.pgn>
//   gambit library list | export <out.json>
int runCli(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    const QString group = args.value(1);
    const QString cmd = args.value(2);

    if (group == "fen" && cmd == "check") {
        QString board, castling, error;
        bool side = true;
        int ep = -1, half = 0, full = 1;
        if (!Backend::parseFenFull(args.value(3), board, side, castling, ep, half, full, error))
            return fail(error);
        if (!Backend::validatePlayFen(board, side, error))
            return fail(error);
        printf("OK\n");
        return 0;
    }
    if (group == "library" && cmd == "list") {
        for (const auto &v : Backend::readLibrary()) {
            const QVariantMap e = v.toMap();
            printf("%s\t%s\n", qPrintable(e.value("name").toString()), qPrintable(e.value("fen").toString()));
        }
        return 0;
    }
    if (group == "library" && cmd == "export") {
        const QString path = args.value(3);
        if (path.isEmpty())
            return fail("usage: gambit library export <out.json>");
        QFile in(Backend::dataDir() + "/library.json");
        QFile out(path);
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly))
            return fail("cannot copy the library");
        out.write(in.readAll());
        printf("OK\n");
        return 0;
    }
    if (group == "pgn" && cmd == "export") {
        const QString path = args.value(3);
        if (path.isEmpty())
            return fail("usage: gambit pgn export <out.pgn>");
        const QVariantMap s = Backend::readSession();
        if (s.isEmpty())
            return fail("no saved session");
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly))
            return fail("cannot write " + path);
        out.write(Backend::pgnText(s.value("startFen").toString(),
                                   s.value("lineSan").toStringList(),
                                   s.value("result").toString()).toUtf8());
        printf("OK\n");
        return 0;
    }
    if (group == "pgn" && cmd == "import") {
        const QString path = args.value(3);
        if (path.isEmpty())
            return fail("usage: gambit pgn import <in.pgn>");
        Backend backend;
        if (!backend.importPgn(path))
            return fail(backend.error());
        backend.saveSession();
        printf("OK\n");
        return 0;
    }
    return fail("usage: gambit [fen check <fen> | pgn export <file> | pgn import <file> | "
                "library list | library export <file>]");
}
}

int main(int argc, char *argv[]) {
    if (argc > 1 && QStringList({"fen", "pgn", "library"}).contains(QString::fromUtf8(argv[1])))
        return runCli(argc, argv);

    QGuiApplication app(argc, argv);
    app.setApplicationName("gambit");
    app.setApplicationVersion("0.5.0");

    // Matches the window to gambit.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("gambit");
    app.setWindowIcon(QIcon::fromTheme("gambit"));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    Book book;
    backend.restoreSession();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::saveSession);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("book", &book);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}