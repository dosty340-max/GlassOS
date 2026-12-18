#include "filemodel.h"
#include "fileoperations.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"GlassOS"_s);
    app.setApplicationName(u"files"_s);
    app.setApplicationDisplayName(u"Files"_s);
    app.setDesktopFileName(u"org.glassos.files"_s);

    FileOperations operations;
    FileModel model;
    const QStringList arguments = app.arguments();
    const QFileInfo start(arguments.size() > 1
            ? QUrl::fromUserInput(arguments[1], QDir::currentPath(), QUrl::AssumeLocalFile).toLocalFile()
            : QDir::homePath());
    model.setPath(start.isDir() ? start.filePath() : start.absolutePath());

    QQmlApplicationEngine engine;
    qmlRegisterUncreatableType<FileModel>("FilesModel", 1, 0, "FileModel", QString()); // the sort roles
    engine.rootContext()->setContextProperty(u"files"_s, &model);
    engine.rootContext()->setContextProperty(u"operations"_s, &operations);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Files", "Main");
    return app.exec();
}
