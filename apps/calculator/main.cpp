#include "expression.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QLocale>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

using namespace Qt::StringLiterals;
class CalculatorBridge final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap calculate(const QString &text, bool degrees) const
    {
        double value = 0;
        QString error;
        if (!Calculator::evaluate(text, degrees, &value, &error))
            return { { u"ok"_s, false }, { u"error"_s, error } };
        return { { u"ok"_s, true }, { u"value"_s, value }, { u"text"_s, Calculator::format(value) } };
    }
    Q_INVOKABLE void copy(const QString &text) const { QGuiApplication::clipboard()->setText(text); }
    Q_INVOKABLE QString paste() const { return QGuiApplication::clipboard()->text(); }
};
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"GlassOS"_s);
    app.setApplicationName(u"calculator"_s);
    app.setApplicationDisplayName(u"Calculator"_s);
    app.setDesktopFileName(u"org.glassos.calculator"_s);
    CalculatorBridge bridge;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(u"calculator"_s, &bridge);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(u"Calculator"_s, u"Main"_s);
    return app.exec();
}
#include "main.moc"
