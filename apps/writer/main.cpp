#include "document.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"Writer"_s);
    QGuiApplication::setOrganizationName(u"GlassOS"_s);
    QGuiApplication::setDesktopFileName(u"org.glassos.writer"_s);

    Document document;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"document"_s, &document);
    engine.rootContext()->setContextProperty(u"initialFile"_s,
                                              argc > 1 ? QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1])) : QUrl());
    engine.loadFromModule(u"Writer"_s, u"Main"_s);
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
