#pragma once
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVariant>

class PlayerPreferences final : public QObject {
    Q_OBJECT
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)
public:
    explicit PlayerPreferences(QObject *parent=nullptr);
    double volume()const;
    Q_INVOKABLE void saveVolume(double volume);
    Q_INVOKABLE qint64 rememberedPosition(const QString &path,qint64 duration)const;
    Q_INVOKABLE void savePosition(const QString &path,qint64 position,qint64 duration);
signals: void volumeChanged();
private: static QString positionKey(const QString &path); QSettings m_settings;
};
