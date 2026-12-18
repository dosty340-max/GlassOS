#include "game.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSettings>
using namespace Qt::StringLiterals;
int main(int argc,char **argv){QGuiApplication app(argc,argv);app.setOrganizationName(u"GlassOS"_s);app.setApplicationName(u"mines"_s);app.setApplicationDisplayName(u"Mines"_s);app.setDesktopFileName(u"org.glassos.mines"_s);MinesGame game;QSettings settings;game.setBestTimes(settings.value(u"bestTimes"_s).toList());if(!game.restoreSnapshot(settings.value(u"savedGame"_s).toMap()))game.newGame(0);QObject::connect(&app,&QCoreApplication::aboutToQuit,&game,[&]{settings.setValue(u"savedGame"_s,game.snapshot());settings.setValue(u"bestTimes"_s,game.bestTimes());});QQmlApplicationEngine engine;engine.rootContext()->setContextProperty(u"game"_s,&game);QObject::connect(&engine,&QQmlApplicationEngine::objectCreationFailed,&app,[]{QCoreApplication::exit(1);},Qt::QueuedConnection);engine.loadFromModule(u"Mines"_s,u"Main"_s);return app.exec();}
