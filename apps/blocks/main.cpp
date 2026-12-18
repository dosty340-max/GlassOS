#include "game.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSettings>
#include <algorithm>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"GlassOS"_s);
    app.setApplicationName(u"blocks"_s);
    app.setApplicationDisplayName(u"Blocks"_s);
    app.setDesktopFileName(u"org.glassos.blocks"_s);

    Game game;
    QSettings settings;
    game.setBest(settings.value(u"best"_s).toInt());
    QList<int> board;
    for (const QVariant &value : settings.value(u"board"_s).toList())
        board << value.toInt();
    const auto valid = [](int v) { return v == 0 || (v >= 2 && v <= 131072 && (v & (v - 1)) == 0); };
    if (board.size() == 16 && std::ranges::all_of(board, valid) && board.count(0) < 16)
        game.setBoard(board, settings.value(u"score"_s).toInt());
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &game, [&] {
        QVariantList values;
        for (int v : game.board())
            values << v;
        settings.setValue(u"board"_s, values);
        settings.setValue(u"score"_s, game.score());
        settings.setValue(u"best"_s, game.best());
    });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"game"_s, &game);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Blocks", "Main");
    return app.exec();
}
