// Title bar, window buttons and shadow for every app that does not draw its own.
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <KDecoration3/DecorationShadow>
#include <KPluginFactory>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

using namespace KDecoration3;
using namespace Qt::StringLiterals;

namespace {
constexpr qreal TitleHeight = 38;
constexpr qreal Radius = 12;
constexpr int ShadowSize = 44;

// Follows the system-wide light/dark setting through the desktop portal
class Scheme : public QObject
{
    Q_OBJECT
public:
    static Scheme &self() { static Scheme s; return s; }
    bool dark = true;

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void settingChanged(const QString &group, const QString &key, const QDBusVariant &value)
    {
        if (group == u"org.freedesktop.appearance" && key == u"color-scheme")
            set(value.variant());
    }

private:
    void set(const QVariant &value) { dark = value.toUInt() == 1; Q_EMIT changed(); }
    Scheme()
    {
        const QString service = u"org.freedesktop.portal.Desktop"_s, path = u"/org/freedesktop/portal/desktop"_s,
                      interface = u"org.freedesktop.portal.Settings"_s;
        auto bus = QDBusConnection::sessionBus();
        bus.connect(service, path, interface, u"SettingChanged"_s, this, SLOT(settingChanged(QString,QString,QDBusVariant)));
        auto call = QDBusMessage::createMethodCall(service, path, interface, u"ReadOne"_s);
        call << u"org.freedesktop.appearance"_s << u"color-scheme"_s;
        // Never wait here: the portal itself may be waiting for the compositor
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            const QDBusPendingReply<QDBusVariant> reply = *watcher;
            if (reply.isValid())
                set(reply.value().variant());
            watcher->deleteLater();
        });
    }
};

std::shared_ptr<DecorationShadow> makeShadow(qreal strength)
{
    const int corner = ShadowSize + Radius * 2, side = corner * 2 + 1;
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    const qreal half = side / 2.0 - ShadowSize, sigma = ShadowSize * 0.36, drop = 8;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const qreal qx = std::max(std::abs(x + 0.5 - side / 2.0) - half + Radius, 0.0);
            const qreal qy = std::max(std::abs(y + 0.5 - side / 2.0 - drop) - half + Radius, 0.0);
            const qreal d = std::max(std::hypot(qx, qy) - Radius, 0.0);
            const qreal fade = std::clamp((ShadowSize - d - drop) / 12.0, 0.0, 1.0);
            image.setPixelColor(x, y, QColor(0, 0, 0, qRound(255 * strength * fade * std::exp(-d * d / (2 * sigma * sigma)))));
        }
    }
    auto shadow = std::make_shared<DecorationShadow>();
    shadow->setShadow(image);
    shadow->setPadding(QMarginsF(ShadowSize, ShadowSize, ShadowSize, ShadowSize));
    shadow->setInnerShadowRect(QRectF(corner, corner, 1, 1));
    return shadow;
}

class Button : public DecorationButton
{
public:
    Button(DecorationButtonType type, Decoration *parent)
        : DecorationButton(type, parent, parent)
    {
        connect(this, &DecorationButton::hoveredChanged, this, [this] { update(); });
        connect(this, &DecorationButton::pressedChanged, this, [this] { update(); });
    }
    void paint(QPainter *p, const QRectF &) override
    {
        if (!isVisible())
            return;
        const bool dark = Scheme::self().dark, close = type() == DecorationButtonType::Close;
        QColor ink = dark ? QColor(0xF5F6F8) : QColor(0x16181D);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (isHovered() || isPressed()) {
            QColor fill = dark ? QColor(255, 255, 255, isPressed() ? 41 : 20) : QColor(0, 0, 0, isPressed() ? 31 : 15);
            if (close) {
                fill = isPressed() ? QColor(0xC93A40) : QColor(0xE5484D);
                ink = Qt::white;
            }
            p->setPen(Qt::NoPen);
            p->setBrush(fill);
            p->drawRoundedRect(geometry(), 8, 8);
        }
        if (!decoration()->window()->isActive() && !isHovered())
            ink.setAlphaF(0.5);
        p->setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->translate(geometry().center());
        if (close) {
            p->drawLine(QPointF(-4.5, -4.5), QPointF(4.5, 4.5));
            p->drawLine(QPointF(-4.5, 4.5), QPointF(4.5, -4.5));
        } else if (type() == DecorationButtonType::Minimize) {
            p->drawLine(QPointF(-5, 0), QPointF(5, 0));
        } else if (decoration()->window()->isMaximized()) {
            p->drawRoundedRect(QRectF(-5, -2.5, 7.5, 7.5), 2, 2);
            p->drawPolyline(QPolygonF{{-2, -5}, {3.5, -5}, {5, -3.5}, {5, 2}});
        } else {
            p->drawRoundedRect(QRectF(-4.75, -4.75, 9.5, 9.5), 2.5, 2.5);
        }
        p->restore();
    }
};
}

class GlassDecoration : public Decoration
{
    Q_OBJECT
public:
    GlassDecoration(QObject *parent, const QVariantList &args) : Decoration(parent, args) {}

    bool init() override
    {
        using T = DecorationButtonType;
        for (const T type : {T::Close, T::Maximize, T::Minimize})
            m_buttons << new Button(type, this);
        connect(m_buttons[0], &DecorationButton::clicked, this, &Decoration::requestClose);
        connect(m_buttons[1], &DecorationButton::clicked, this, &Decoration::requestToggleMaximization);
        connect(m_buttons[2], &DecorationButton::clicked, this, &Decoration::requestMinimize);

        auto *w = window();
        connect(w, &DecoratedWindow::widthChanged, this, &GlassDecoration::layout);
        connect(w, &DecoratedWindow::maximizedChanged, this, &GlassDecoration::layout);
        connect(w, &DecoratedWindow::activeChanged, this, &GlassDecoration::restyle);
        connect(w, &DecoratedWindow::captionChanged, this, [this] { update(); });
        connect(&Scheme::self(), &Scheme::changed, this, &GlassDecoration::restyle);
        setBorders(QMarginsF(0, TitleHeight, 0, 0));
        setResizeOnlyBorders(QMarginsF(8, 4, 8, 8));
        layout();
        restyle();
        return true;
    }

    void paint(QPainter *p, const QRectF &area) override
    {
        const bool dark = Scheme::self().dark, active = window()->isActive();
        const QRectF bar(0, 0, size().width(), TitleHeight);
        const qreal r = window()->isMaximized() ? 0 : Radius;
        QPainterPath path; // only the top corners are round
        path.moveTo(0, TitleHeight);
        path.lineTo(0, r);
        path.arcTo(0, 0, 2 * r, 2 * r, 180, -90);
        path.lineTo(bar.width() - r, 0);
        path.arcTo(bar.width() - 2 * r, 0, 2 * r, 2 * r, 90, -90);
        path.lineTo(bar.width(), TitleHeight);
        path.closeSubpath();

        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->fillPath(path, dark ? QColor(0x202329) : QColor(0xF3F5F9));
        // glass edge light, brightest in the middle of the top edge
        QLinearGradient rim(0, 0, bar.width(), 0);
        const int alpha = dark ? 70 : 230;
        rim.setColorAt(0, QColor(255, 255, 255, alpha / 4));
        rim.setColorAt(0.35, QColor(255, 255, 255, alpha));
        rim.setColorAt(1, QColor(255, 255, 255, alpha / 4));
        p->setPen(QPen(QBrush(rim), 1));
        p->drawLine(QPointF(r, 0.5), QPointF(bar.width() - r, 0.5));

        QFont font(u"Inter"_s);
        font.setPixelSize(13);
        font.setWeight(QFont::DemiBold);
        p->setFont(font);
        QColor ink = dark ? QColor(0xF5F6F8) : QColor(0x16181D);
        ink.setAlphaF(active ? 1 : 0.5);
        p->setPen(ink);
        const qreal side = 3 * 34 + 16; // same room on both sides keeps the title centred
        const QRectF room = bar.adjusted(side, 0, -side, 0);
        p->drawText(room, Qt::AlignCenter, QFontMetricsF(font).elidedText(window()->caption(), Qt::ElideMiddle, room.width()));
        p->restore();
        for (Button *button : m_buttons)
            button->paint(p, area);
    }

private:
    void layout()
    {
        setTitleBar(QRectF(0, 0, size().width(), TitleHeight));
        qreal x = size().width() - 8;
        const bool visible[] = {window()->isCloseable(), window()->isMaximizeable(), window()->isMinimizeable()};
        for (int i = 0; i < 3; ++i) {
            m_buttons[i]->setVisible(visible[i]);
            if (!visible[i])
                continue;
            x -= 32;
            m_buttons[i]->setGeometry(QRectF(x, 5, 32, 28));
            x -= 2;
        }
        update();
    }
    void restyle()
    {
        static const auto strong = makeShadow(0.42), soft = makeShadow(0.22);
        setShadow(window()->isActive() ? strong : soft);
        update();
    }
    QList<Button *> m_buttons;
};

K_PLUGIN_FACTORY_WITH_JSON(GlassDecorationFactory, "metadata.json", registerPlugin<GlassDecoration>();)
#include "decoration.moc"
