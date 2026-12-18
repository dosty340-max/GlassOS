#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QTimer>
#include <QVariantList>

struct FileEntry {
    QString name, path, kind, type;
    qint64 size = 0;
    QDateTime modified;
    bool directory = false;
    bool link = false;
    bool operator==(const FileEntry &) const = default;
};

// The contents of one folder, read in a background thread and kept up to date
class FileModel final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY loaded)
    Q_PROPERTY(QString problem READ problem NOTIFY loaded)
    Q_PROPERTY(QVariantList drives READ drives NOTIFY loaded)
public:
    enum Role { NameRole = Qt::UserRole, PathRole, KindRole, TypeRole, SizeRole, ModifiedRole, DirectoryRole, LinkRole };
    Q_ENUM(Role)
    explicit FileModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : m_entries.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString search() const { return m_search; }
    void setSearch(const QString &text);
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);
    QString problem() const { return m_problem; }
    QVariantList drives() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void sortBy(int role, bool ascending);
    Q_INVOKABLE QString pathAt(int row) const { return m_entries.value(row).path; }
    Q_INVOKABLE bool isDirectoryAt(int row) const { return m_entries.value(row).directory; }
    Q_INVOKABLE int indexOf(const QString &path) const;
    Q_INVOKABLE int findName(const QString &start, int after) const; // for typing the first letters

signals:
    void pathChanged();
    void searchChanged();
    void showHiddenChanged();
    void loaded();

private:
    static QList<FileEntry> list(const QString &path, const QString &search, bool hidden);
    void sort(QList<FileEntry> &entries) const;
    void accept(QList<FileEntry> entries);
    QString m_path, m_search, m_problem;
    bool m_showHidden = false;
    int m_sortRole = NameRole;
    bool m_ascending = true;
    bool m_fresh = true; // another folder or search: start at the top again
    QList<FileEntry> m_entries;
    QFileSystemWatcher m_watcher;
    QTimer m_changed;
    QFutureWatcher<QList<FileEntry>> m_loader;
};
