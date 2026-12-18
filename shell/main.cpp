#include "apps.h"
#include "glass.h"
#include <KGlobalAccel>
#include <QAction>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QScreen>

using namespace Qt::StringLiterals;

class IconProvider : public QQuickImageProvider
{
public:
    IconProvider() : QQuickImageProvider(Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override
    {
        const QIcon icon = id.startsWith(u'/') ? QIcon(id) : QIcon::fromTheme(id);
        const QPixmap pixmap = icon.pixmap(requested.isValid() ? requested : QSize(128, 128), 1.0);
        if (size)
            *size = pixmap.size();
        return pixmap;
    }
};

// A virtual display reports no useful size, so the compositor guesses something like 105 %, which is
// blurry. Use 200 % on retina-sized screens and 100 % on the others.
// ponytail: a pixel count cannot tell a real 1440p monitor apart; a scale set in Settings must win once it exists
static void fitScale(QScreen *screen)
{
    const auto check = [screen] {
        auto *query = new QProcess(screen);
        QObject::connect(query, &QProcess::finished, screen, [screen, query] {
            query->deleteLater();
            const QJsonArray outputs = QJsonDocument::fromJson(query->readAllStandardOutput())[u"outputs"].toArray();
            for (const QJsonValue &output : outputs) {
                if (output[u"name"].toString() != screen->name())
                    continue;
                const QJsonArray modes = output[u"modes"].toArray();
                for (const QJsonValue &mode : modes) {
                    if (mode[u"id"] != output[u"currentModeId"])
                        continue;
                    const QJsonValue size = mode[u"size"];
                    const int scale = size[u"width"].toInt() >= 2200 && size[u"height"].toInt() >= 1300 ? 2 : 1;
                    if (!qFuzzyCompare(output[u"scale"].toDouble(), scale))
                        QProcess::startDetached(u"kscreen-doctor"_s, {u"output.%1.scale.%2"_s.arg(screen->name()).arg(scale)});
                }
            }
        });
        query->start(u"kscreen-doctor"_s, {u"-j"_s});
    };
    QObject::connect(screen, &QScreen::geometryChanged, screen, check);
    check();
}

int main(int argc, char **argv)
{
    QQuickWindow::setDefaultAlphaBuffer(true);
    QGuiApplication app(argc, argv);
    app.setApplicationName(u"glassos"_s);
    app.setDesktopFileName(u"org.glassos.shell"_s);
    app.setQuitOnLastWindowClosed(false);
    QFont font(u"Inter"_s);
    font.setPixelSize(13);
    app.setFont(font);

    for (QScreen *screen : app.screens())
        fitScale(screen);
    QObject::connect(&app, &QGuiApplication::screenAdded, &app, fitScale);

    Glass glass;
    Apps apps;
    QAction start;
    start.setObjectName(u"start"_s);
    start.setText(u"Start menu"_s);
    QObject::connect(&start, &QAction::triggered, &apps, &Apps::toggleStart);
    KGlobalAccel::setGlobalShortcut(&start, QList<QKeySequence>{QKeySequence(Qt::META), QKeySequence(Qt::ALT | Qt::Key_F1)});
    QQmlApplicationEngine engine;
    engine.addImageProvider(u"icon"_s, new IconProvider);
    engine.rootContext()->setContextProperty(u"Compositor"_s, &glass);
    engine.rootContext()->setContextProperty(u"Apps"_s, &apps);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Glass", "Main");
    return app.exec();
}
