#pragma once
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QVariant>

class CoverArtProvider final : public QQuickImageProvider {
public:
    CoverArtProvider();
    void setImage(const QImage &image);
    QImage requestImage(const QString &id,QSize *size,const QSize &requestedSize) override;
private: QMutex m_mutex; QImage m_image;
};
class CoverArtBridge final : public QObject {
    Q_OBJECT
public: explicit CoverArtBridge(CoverArtProvider *provider,QObject *parent=nullptr);
    Q_INVOKABLE QString update(const QVariant &image);
private: CoverArtProvider *m_provider;quint64 m_revision=0;
};
