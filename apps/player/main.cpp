#include "coverart.h"
#include "preferences.h"
#include "queue.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
using namespace Qt::StringLiterals;
int main(int argc,char **argv){QGuiApplication app(argc,argv);app.setOrganizationName(u"GlassOS"_s);app.setApplicationName(u"player"_s);app.setApplicationDisplayName(u"Player"_s);app.setDesktopFileName(u"org.glassos.player"_s);PlayerQueue queue;PlayerPreferences preferences;CoverArtProvider coverProvider;CoverArtBridge coverArt(&coverProvider);const QStringList arguments=app.arguments().mid(1);QQmlApplicationEngine engine;engine.addImageProvider(u"coverart"_s,&coverProvider);engine.rootContext()->setContextProperty(u"playerQueue"_s,&queue);engine.rootContext()->setContextProperty(u"playerPreferences"_s,&preferences);engine.rootContext()->setContextProperty(u"coverArt"_s,&coverArt);engine.rootContext()->setContextProperty(u"playerArguments"_s,arguments);QObject::connect(&engine,&QQmlApplicationEngine::objectCreationFailed,&app,[]{QCoreApplication::exit(1);},Qt::QueuedConnection);engine.loadFromModule(u"Player"_s,u"Main"_s);return app.exec();}
