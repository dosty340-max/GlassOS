#include "photos.h"
#include <QDir>
#include <QGuiApplication>
#include <QImageReader>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"GlassOS"_s);
    app.setApplicationName(u"photos"_s);
    app.setApplicationDisplayName(u"Photos"_s);
    app.setDesktopFileName(u"org.glassos.photos"_s);
    QImageReader::setAllocationLimit(1024); // MB. Qt stops at 256, a 50-megapixel picture needs about 200.

    const QStringList arguments = app.arguments();
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QDir().mkpath(pictures);
    Photos photos;
    photos.open(arguments.size() > 1 ? QUrl::fromUserInput(arguments[1], QDir::currentPath(), QUrl::AssumeLocalFile)
                                     : QUrl::fromLocalFile(pictures));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"photos"_s, &photos);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Photos", "Main");
    return app.exec();
}
