#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// The pictures of one folder and which of them is shown. -1 shows the overview.
class Photos final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QList<QUrl> files READ files NOTIFY filesChanged)
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY indexChanged)
    Q_PROPERTY(QUrl current READ current NOTIFY indexChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY filesChanged)
public:
    explicit Photos(QObject *parent = nullptr);
    QList<QUrl> files() const { return m_files; }
    int index() const { return m_index; }
    void setIndex(int index);
    QUrl current() const { return m_files.value(m_index); }
    QString folder() const;

    Q_INVOKABLE void open(const QUrl &fileOrFolder);
    Q_INVOKABLE bool trash();
    Q_INVOKABLE void copy() const;
    Q_INVOKABLE QVariantMap details() const;
    // Why the shown file cannot be displayed, in words
    Q_INVOKABLE QString problem() const;

    static QList<QUrl> imagesIn(const QString &folder);

signals:
    void filesChanged();
    void indexChanged();
    // CLAUDE: the shell will connect to this once it can change the wallpaper
    void wallpaperRequested(const QUrl &file);

private:
    void rescan();
    QString m_folder;
    QList<QUrl> m_files;
    int m_index = -1;
    QFileSystemWatcher m_watcher;
    QTimer m_rescan;
};
