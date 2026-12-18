#include "filemodel.h"

#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QHash>
#include <QLocale>
#include <QMimeDatabase>
#include <QSet>
#include <QStorageInfo>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
// Which picture a file gets
QString kindOf(const QString &mime)
{
    static const QStringList archives = { u"zip"_s, u"tar"_s, u"compress"_s, u"gzip"_s, u"7z"_s, u"rar"_s, u"xz"_s, u"debian"_s };
    for (const QString &kind : { u"image"_s, u"audio"_s, u"video"_s })
        if (mime.startsWith(kind))
            return kind;
    if (mime.contains(u"spreadsheet"_s) || mime == u"text/csv" || mime.contains(u"ms-excel"_s))
        return u"sheet"_s;
    if (mime == u"application/pdf" || mime.contains(u"document"_s) || mime.contains(u"msword"_s) || mime == u"text/html")
        return u"document"_s;
    if (std::ranges::any_of(archives, [&](const QString &word) { return mime.contains(word); }))
        return u"archive"_s;
    if (mime.startsWith(u"text/x-"_s) || mime.contains(u"script"_s) || mime == u"application/json" || mime == u"text/css")
        return u"code"_s;
    return mime.startsWith(u"text/"_s) ? u"text"_s : u"file"_s;
}
}

FileModel::FileModel(QObject *parent) : QAbstractListModel(parent)
{
    m_changed.setSingleShot(true);
    m_changed.setInterval(150);
    connect(&m_changed, &QTimer::timeout, this, &FileModel::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (!m_changed.isActive()) // not restarted: a folder that changes all the time still updates
            m_changed.start();
    });
    // setFuture() drops the previous, slower answer
    connect(&m_loader, &QFutureWatcherBase::finished, this, [this] { accept(m_loader.result()); });
}

QVariant FileModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const FileEntry &e = m_entries[index.row()];
    switch (role) {
    case NameRole:
        return e.name;
    case PathRole:
        return e.path;
    case KindRole:
        return e.kind;
    case TypeRole:
        return e.type;
    case SizeRole:
        return e.directory ? u"–"_s : QLocale().formattedDataSize(e.size, 1, QLocale::DataSizeSIFormat);
    case ModifiedRole:
        return QLocale().toString(e.modified, QLocale::ShortFormat);
    case DirectoryRole:
        return e.directory;
    case LinkRole:
        return e.link;
    }
    return {};
}

QHash<int, QByteArray> FileModel::roleNames() const
{
    return { { NameRole, "name" }, { PathRole, "path" }, { KindRole, "kind" }, { TypeRole, "type" }, { SizeRole, "size" },
        { ModifiedRole, "modified" }, { DirectoryRole, "directory" }, { LinkRole, "link" } };
}

void FileModel::setPath(const QString &path)
{
    const QString clean = QDir::cleanPath(QDir().absoluteFilePath(path));
    if (clean == m_path)
        return refresh();
    m_path = clean;
    m_search.clear();
    m_fresh = true;
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (QFileInfo(m_path).isDir())
        m_watcher.addPath(m_path);
    emit pathChanged();
    emit searchChanged();
    refresh();
}

void FileModel::setSearch(const QString &text)
{
    if (m_search == text)
        return;
    m_search = text;
    m_fresh = true;
    emit searchChanged();
    refresh();
}

void FileModel::setShowHidden(bool show)
{
    if (m_showHidden == show)
        return;
    m_showHidden = show;
    emit showHiddenChanged();
    refresh();
}

QVariantList FileModel::drives() const
{
    QVariantList drives = { QVariantMap { { u"name"_s, u"GlassOS"_s }, { u"path"_s, u"/"_s } } };
    for (const QStorageInfo &drive : QStorageInfo::mountedVolumes()) {
        const QString path = drive.rootPath();
        if (path.startsWith(u"/media/"_s) || path.startsWith(u"/run/media/"_s) || path.startsWith(u"/mnt"_s))
            drives << QVariantMap { { u"name"_s, drive.name().isEmpty() ? QDir(path).dirName() : drive.name() },
                { u"path"_s, path } };
    }
    return drives;
}

int FileModel::indexOf(const QString &path) const
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].path == path)
            return i;
    return -1;
}

int FileModel::findName(const QString &start, int after) const
{
    for (int i = 1; i <= m_entries.size(); ++i)
        if (const int row = (after + i) % m_entries.size(); m_entries[row].name.startsWith(start, Qt::CaseInsensitive))
            return row;
    return -1;
}

QList<FileEntry> FileModel::list(const QString &path, const QString &search, bool hidden)
{
    QList<FileEntry> entries;
    const QMimeDatabase mimes;
    QHash<QString, QPair<QString, QString>> known; // extension -> kind and description
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (hidden)
        filters |= QDir::Hidden;
    for (QDirIterator it(path, filters); it.hasNext();) {
        const QFileInfo info = it.nextFileInfo();
        if (!search.isEmpty() && !info.fileName().contains(search, Qt::CaseInsensitive))
            continue;
        FileEntry e { .name = info.fileName(),
            .path = info.filePath(),
            .size = info.size(),
            .modified = info.lastModified(),
            .directory = info.isDir(),
            .link = info.isSymLink() };
        if (e.directory) {
            e.kind = u"folder"_s;
            e.type = tr("Folder");
        } else {
            const QString suffix = info.suffix().toLower();
            auto found = known.constFind(suffix);
            if (found == known.constEnd()) {
                const QMimeType mime = mimes.mimeTypeForFile(info, QMimeDatabase::MatchExtension);
                QString type = mime.isDefault() ? tr("File") : mime.comment();
                type[0] = type[0].toUpper();
                found = known.insert(suffix, { kindOf(mime.name()), type });
            }
            std::tie(e.kind, e.type) = std::pair(found->first, found->second);
        }
        entries << e;
    }
    return entries;
}

void FileModel::refresh() { m_loader.setFuture(QtConcurrent::run(&FileModel::list, m_path, m_search, m_showHidden)); }

void FileModel::sort(QList<FileEntry> &entries) const
{
    QCollator names; // file 2 before file 10
    names.setNumericMode(true);
    names.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::sort(entries, [&](const FileEntry &a, const FileEntry &b) {
        if (a.directory != b.directory)
            return a.directory;
        int order = 0;
        if (m_sortRole == SizeRole)
            order = a.size < b.size ? -1 : a.size > b.size;
        else if (m_sortRole == TypeRole)
            order = names.compare(a.type, b.type);
        else if (m_sortRole == ModifiedRole)
            order = a.modified < b.modified ? -1 : a.modified > b.modified;
        if (order == 0 && (order = names.compare(a.name, b.name)) == 0)
            order = a.name.compare(b.name);
        return m_ascending ? order < 0 : order > 0;
    });
}

void FileModel::sortBy(int role, bool ascending)
{
    m_sortRole = role;
    m_ascending = ascending;
    beginResetModel();
    sort(m_entries);
    endResetModel();
}

void FileModel::accept(QList<FileEntry> entries)
{
    sort(entries);
    const QFileInfo folder(m_path);
    m_problem = !folder.isDir() ? tr("This folder is no longer there.")
        : !folder.isReadable()  ? tr("You do not have permission to open this folder.")
                                : QString();

    // Small changes go in row by row, so that the view stays where it is
    const auto paths = [](const QList<FileEntry> &list) {
        QSet<QString> set;
        for (const FileEntry &e : list)
            set << e.path;
        return set;
    };
    const QSet<QString> before = paths(m_entries), after = paths(entries);
    if (m_fresh || (before - after).size() + (after - before).size() > 200) {
        beginResetModel();
        m_entries = entries;
        endResetModel();
        m_fresh = false;
    } else {
        for (int i = m_entries.size() - 1; i >= 0; --i) {
            if (after.contains(m_entries[i].path))
                continue;
            beginRemoveRows({}, i, i);
            m_entries.removeAt(i);
            endRemoveRows();
        }
        for (int i = 0; i < entries.size(); ++i) {
            if (i < m_entries.size() && m_entries[i].path == entries[i].path) {
                if (m_entries[i] == entries[i])
                    continue;
                m_entries[i] = entries[i];
                emit dataChanged(index(i), index(i));
                continue;
            }
            if (before.contains(entries[i].path)) { // its size or date moved it
                const int old = indexOf(entries[i].path);
                beginRemoveRows({}, old, old);
                m_entries.removeAt(old);
                endRemoveRows();
            }
            beginInsertRows({}, i, i);
            m_entries.insert(i, entries[i]);
            endInsertRows();
        }
    }
    emit loaded();
}
