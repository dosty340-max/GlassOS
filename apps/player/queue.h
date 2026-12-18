#pragma once
#include <QObject>
#include <QList>
#include <QRandomGenerator>
#include <QUrl>
#include <QStringList>
#include <QVector>

class PlayerQueue final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList files READ files NOTIFY filesChanged)
    Q_PROPERTY(int index READ index NOTIFY currentChanged)
    Q_PROPERTY(QUrl source READ source NOTIFY currentChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(int repeatMode READ repeatMode WRITE setRepeatMode NOTIFY repeatModeChanged)
public:
    enum RepeatMode { RepeatOff=0, RepeatAll=1, RepeatOne=2 };
    Q_ENUM(RepeatMode)
    explicit PlayerQueue(QObject *parent=nullptr);
    QStringList files()const; int index()const; QUrl source()const; bool shuffle()const; int repeatMode()const;
    Q_INVOKABLE void openArguments(const QStringList &arguments);
    Q_INVOKABLE bool next(); Q_INVOKABLE bool previous(); Q_INVOKABLE bool skipFailed(); Q_INVOKABLE void select(int row);
    Q_INVOKABLE void openUrls(const QList<QUrl> &urls);
    Q_INVOKABLE bool canGoNext()const; Q_INVOKABLE bool canGoPrevious()const;
    void setShuffle(bool enabled); void setRepeatMode(int mode);
    static QStringList supportedFiles(const QString &folder);
    static QStringList queueForArguments(const QStringList &arguments, int *initialIndex=nullptr);
signals:
    void filesChanged(); void currentChanged(); void shuffleChanged(); void repeatModeChanged();
private:
    void rebuildOrder(bool preserveCurrent);
    QStringList m_files; QVector<int> m_order; int m_cursor=-1; int m_index=-1; bool m_shuffle=false; int m_repeatMode=RepeatOff;
    QRandomGenerator m_random{QRandomGenerator::securelySeeded()};
};
