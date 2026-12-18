#pragma once
#include <QObject>
#include <QQuickWindow>
#include <QRectF>

// Asks the compositor to blur what is behind a glass panel and limits mouse input to it.
class Glass : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool reduced READ reduced CONSTANT)
public:
    explicit Glass(QObject *parent = nullptr);
    bool reduced() const { return m_reduced; }
    // True when that part of the wallpaper (0..1 from the top) needs light text
    Q_INVOKABLE bool backdropIsDark(qreal from, qreal to) const;
    Q_INVOKABLE void apply(QQuickWindow *window, const QRectF &rect, qreal radius, const QRectF &input);

private:
    bool m_reduced;
};

// Same corner curve as shaders/glass.frag, so blur and tint share one outline.
QRegion squircleRegion(const QRect &rect, qreal radius);
