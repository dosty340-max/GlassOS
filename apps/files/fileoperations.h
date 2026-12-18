#pragma once

#include <QFutureWatcher>
#include <QMutex>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QWaitCondition>
#include <atomic>
#include <functional>

// Everything that changes files. Long work runs in one background thread; the rules are:
// nothing is overwritten without a question, a failed or cancelled copy leaves no half-written
// file behind, and a replaced item is only deleted once its replacement is complete.
class FileOperations final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged) // percent
    Q_PROPERTY(QString current READ current NOTIFY progressChanged)
    Q_PROPERTY(QString trash READ trash CONSTANT)
    Q_PROPERTY(QString home READ home CONSTANT)
public:
    enum Choice { Replace, KeepBoth, Skip, Cancel };
    Q_ENUM(Choice)
    using Ask = std::function<Choice(const QString &source, const QString &target)>;

    explicit FileOperations(QObject *parent = nullptr);
    ~FileOperations() override;
    bool busy() const { return m_watcher.isRunning(); }
    int progress() const { return m_progress; }
    QString current() const { return m_current; }
    static QString trash();
    static QString home();

    Q_INVOKABLE void transfer(const QStringList &paths, const QString &folder, bool move);
    Q_INVOKABLE void moveToTrash(const QStringList &paths);
    Q_INVOKABLE void restore(const QStringList &paths);
    Q_INVOKABLE void remove(const QStringList &paths); // for good
    Q_INVOKABLE void emptyTrash();
    Q_INVOKABLE void answer(int choice, bool forAll);
    Q_INVOKABLE void cancel();

    Q_INVOKABLE QString newFolder(const QString &parent); // the new path, empty when it failed
    Q_INVOKABLE QString rename(const QString &path, const QString &name); // the new path, empty when it failed
    Q_INVOKABLE void openFile(const QString &path) const;
    Q_INVOKABLE void setClipboard(const QStringList &paths, bool cut) const;
    Q_INVOKABLE void paste(const QString &folder);
    Q_INVOKABLE bool canPaste() const;
    Q_INVOKABLE QVariantMap preview(const QString &path) const;
    Q_INVOKABLE QVariantList properties(const QString &path) const;
    Q_INVOKABLE QVariantList places() const;
    Q_INVOKABLE QString parentOf(const QString &path) const;
    Q_INVOKABLE QUrl url(const QString &path) const { return QUrl::fromLocalFile(path); }
    Q_INVOKABLE QStringList localPaths(const QList<QUrl> &urls) const;

    // The engine, without threads, so that it can be tested. Returns an empty string or what went wrong.
    static QString freeName(const QString &path);
    static QString put(const QString &source, const QString &folder, bool move, const Ask &ask, const std::atomic_bool &stop,
        const std::function<void(qint64)> &copied = {});
    static bool removeTree(const QString &path, const std::atomic_bool &stop);
    static QString trashItem(const QString &path);
    static QString restoreItem(const QString &path);

signals:
    void busyChanged();
    void progressChanged();
    void finished(const QString &error);
    void failed(const QString &error);
    void conflict(const QString &source, const QString &target);

private:
    void start(std::function<QString()> work);
    void report(int percent, const QString &name);
    Choice waitForAnswer(const QString &source, const QString &target);
    QFutureWatcher<QString> m_watcher;
    std::atomic_bool m_stop = false;
    QMutex m_mutex;
    QWaitCondition m_answered;
    int m_answer = -1;
    int m_answerForAll = -1;
    int m_progress = 0;
    QString m_current;
};
