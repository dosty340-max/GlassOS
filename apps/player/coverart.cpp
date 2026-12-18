#include "coverart.h"
#include <QMutexLocker>
CoverArtProvider::CoverArtProvider():QQuickImageProvider(QQuickImageProvider::Image){}
void CoverArtProvider::setImage(const QImage &image){QMutexLocker lock(&m_mutex);m_image=image;}
QImage CoverArtProvider::requestImage(const QString &,QSize *size,const QSize &requestedSize){QImage result;{QMutexLocker lock(&m_mutex);result=m_image;}if(size)*size=result.size();if(!requestedSize.isEmpty()&&!result.isNull())result=result.scaled(requestedSize,Qt::KeepAspectRatio,Qt::SmoothTransformation);return result;}
CoverArtBridge::CoverArtBridge(CoverArtProvider *provider,QObject *parent):QObject(parent),m_provider(provider){}
QString CoverArtBridge::update(const QVariant &v){const QImage image=v.value<QImage>();m_provider->setImage(image);return image.isNull()?QString():QStringLiteral("image://coverart/cover?rev=%1").arg(++m_revision);}
