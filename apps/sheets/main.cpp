#include "grid.h"
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"GlassOS"_s);
    app.setApplicationName(u"sheets"_s);
    app.setApplicationDisplayName(u"Sheets"_s);
    app.setDesktopFileName(u"org.glassos.sheets"_s);

    QUrl file;
    if (app.arguments().size() > 1)
        file = QUrl::fromUserInput(app.arguments().at(1), QDir::currentPath(), QUrl::AssumeLocalFile);

    qmlRegisterType<Grid>("SheetsGrid", 1, 0, "Grid");
    Workbook book;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"book"_s, &book);
    engine.rootContext()->setContextProperty(u"initialFile"_s, file);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Sheets", "Main");
    return app.exec();
}
