#include "document.h"
#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"GlassOS"_s);
    app.setApplicationName(u"editor"_s);
    app.setApplicationDisplayName(u"Editor"_s);
    app.setDesktopFileName(u"org.glassos.editor"_s);

    QList<QUrl> files;
    const QStringList arguments = app.arguments().mid(1);
    for (const QString &argument : arguments)
        files << QUrl::fromUserInput(argument, QDir::currentPath(), QUrl::AssumeLocalFile);

    qmlRegisterType<Document>("EditorDocument", 1, 0, "Document");
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"initialFiles"_s, QVariant::fromValue(files));
    engine.rootContext()->setContextProperty(u"encodings"_s, Document::encodings());
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Editor", "Main");
    return app.exec();
}
