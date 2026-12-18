#include "glass.h"
#include <KWindowEffects>
#include <QImageReader>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <cmath>

static constexpr qreal CornerExponent = 2.6; // keep equal to N in shaders/glass.frag

static bool softwareRendering()
{
    QOffscreenSurface surface;
    surface.create();
    QOpenGLContext context;
    if (!context.create() || !context.makeCurrent(&surface))
        return true;
    const QByteArray renderer(reinterpret_cast<const char *>(context.functions()->glGetString(GL_RENDERER)));
    qInfo() << "GL renderer:" << renderer;
    return renderer.contains("llvmpipe") || renderer.contains("softpipe");
}

Glass::Glass(QObject *parent)
    : QObject(parent)
{
    const QByteArray forced = qgetenv("GLASSOS_GLASS"); // "full" or "reduced"
    m_reduced = forced.isEmpty() ? softwareRendering() : forced == "reduced";
}

bool Glass::backdropIsDark(qreal from, qreal to) const
{
    QImageReader reader(QStringLiteral("/usr/share/glassos/wallpaper.jpg"));
    reader.setScaledSize(QSize(64, 64));
    const QImage image = reader.read();
    if (image.isNull())
        return true; // the fallback gradient is dark at the top
    qreal sum = 0;
    int count = 0;
    for (int y = int(from * 64); y < std::max(int(from * 64) + 1, int(to * 64)) && y < 64; ++y)
        for (int x = 0; x < 64; ++x, ++count)
            sum += qGray(image.pixel(x, y));
    return sum / std::max(count, 1) < 140;
}

QRegion squircleRegion(const QRect &r, qreal radius)
{
    const int rad = std::min<int>(std::ceil(radius), std::min(r.width(), r.height()) / 2);
    if (rad <= 0)
        return r;
    QRegion region(r.adjusted(0, rad, 0, -rad));
    for (int y = 0; y < rad; ++y) {
        const qreal dy = rad - y - 0.5;
        const int inset = std::ceil(rad - std::pow(std::pow(rad, CornerExponent) - std::pow(dy, CornerExponent), 1 / CornerExponent));
        const int width = r.width() - 2 * inset;
        region += QRect(r.x() + inset, r.y() + y, width, 1);
        region += QRect(r.x() + inset, r.bottom() - y, width, 1);
    }
    return region;
}

void Glass::apply(QQuickWindow *window, const QRectF &rect, qreal radius, const QRectF &input)
{
    if (!window || rect.isEmpty())
        return;
    window->setMask(input.toAlignedRect());
    if (m_reduced)
        return;
    const QRegion region = squircleRegion(rect.toRect(), radius);
    KWindowEffects::enableBlurBehind(window, true, region);
    KWindowEffects::enableBackgroundContrast(window, true, 1.0, 1.0, 1.6, region);
}
