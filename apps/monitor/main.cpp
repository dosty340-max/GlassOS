#include "processmodel.h"
#include "systemmonitor.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
using namespace Qt::StringLiterals;
int main(int argc,char **argv){QGuiApplication app(argc,argv);app.setOrganizationName(u"GlassOS"_s);app.setApplicationName(u"monitor"_s);app.setApplicationDisplayName(u"Monitor"_s);app.setDesktopFileName(u"org.glassos.monitor"_s);ProcessModel processes;SystemMonitor monitor(&processes);QQmlApplicationEngine engine;engine.rootContext()->setContextProperty(u"processes"_s,&processes);engine.rootContext()->setContextProperty(u"systemMonitor"_s,&monitor);QObject::connect(&engine,&QQmlApplicationEngine::objectCreationFailed,&app,[]{QCoreApplication::exit(1);},Qt::QueuedConnection);engine.loadFromModule(u"Monitor"_s,u"Main"_s);return app.exec();}
