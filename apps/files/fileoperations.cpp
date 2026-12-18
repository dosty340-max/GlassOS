#include "fileoperations.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>
#include <filesystem>

using namespace Qt::StringLiterals;
namespace fs = std::filesystem;

namespace {
const auto All = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
const QString CutFormat = u"application/x-kde-cutselection"_s; // other Linux apps use the same one

bool exists(const QString &path) { return QFileInfo::exists(path) || QFileInfo(path).isSymLink(); }
fs::path native(const QString &path) { return QFile::encodeName(path).toStdString(); }
QString name(const QString &path) { return QFileInfo(path).fileName(); }
QString stopped() { return QObject::tr("Cancelled."); }

// A symbolic link is copied as a link and never followed
QString copyTree(const QString &from, const QString &to, const std::atomic_bool &stop, const std::function<void(qint64)> &copied)
{
    if (stop)
        return stopped();
    const QFileInfo source(from);
    const QString cannot = QObject::tr("“%1” could not be copied.").arg(source.fileName());
    if (source.isSymLink()) {
        std::error_code error;
        fs::copy_symlink(native(from), native(to), error);
        return error ? cannot : QString();
    }
    if (source.isDir()) {
        if (!source.isReadable() || !QDir().mkdir(to))
            return cannot;
        const QStringList children = QDir(from).entryList(All);
        for (const QString &child : children)
            if (const QString error = copyTree(QDir(from).filePath(child), QDir(to).filePath(child), stop, copied);
                !error.isEmpty())
                return error;
        QFile::setPermissions(to, source.permissions());
        return {};
    }
    QFile input(from);
    QSaveFile output(to);
    if (!source.isFile() || !input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
        return cannot;
    QByteArray buffer(1 << 20, Qt::Uninitialized);
    while (true) {
        if (stop)
            return stopped(); // an uncommitted QSaveFile leaves nothing behind
        const qint64 count = input.read(buffer.data(), buffer.size());
        if (count == 0)
            break;
        if (count < 0 || output.write(buffer.constData(), count) != count)
            return cannot;
        if (copied)
            copied(count);
    }
    output.setPermissions(source.permissions());
    if (!output.commit())
        return QObject::tr("“%1” could not be written. Is the disk full?").arg(source.fileName());
    if (QFile written(to); written.open(QIODevice::ReadWrite | QIODevice::ExistingOnly))
        written.setFileTime(source.lastModified(), QFileDevice::FileModificationTime);
    return {};
}

qint64 sizeOf(const QString &path)
{
    const QFileInfo info(path);
    if (info.isSymLink())
        return 0;
    if (!info.isDir())
        return info.size();
    qint64 total = 0;
    for (QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();)
        total += it.nextFileInfo().size();
    return total;
}

QString trashInfo(const QString &trashed) // .../Trash/files/x -> .../Trash/info/x.trashinfo
{
    const QFileInfo item(trashed);
    return QDir(item.path()).filePath(u"../info/"_s + item.fileName() + u".trashinfo"_s);
}
}

FileOperations::FileOperations(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<QString>::finished, this, [this] {
        emit busyChanged();
        emit finished(m_watcher.result());
    });
}

FileOperations::~FileOperations()
{
    cancel();
    m_watcher.waitForFinished();
}

QString FileOperations::home() { return QDir::homePath(); }
QString FileOperations::trash()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/Trash/files"_s;
}

// Background work

void FileOperations::start(std::function<QString()> work)
{
    if (busy()) {
        emit failed(tr("Another file operation is still running."));
        return;
    }
    m_stop = false;
    m_answerForAll = -1;
    m_progress = 0;
    m_current.clear();
    m_watcher.setFuture(QtConcurrent::run(std::move(work)));
    emit progressChanged();
    emit busyChanged();
}

void FileOperations::report(int percent, const QString &name)
{
    QMetaObject::invokeMethod(
        this,
        [this, percent, name] {
            if (percent == m_progress && name == m_current)
                return;
            m_progress = percent;
            m_current = name;
            emit progressChanged();
        },
        Qt::QueuedConnection);
}

void FileOperations::cancel()
{
    m_stop = true;
    m_answered.wakeAll();
}

FileOperations::Choice FileOperations::waitForAnswer(const QString &source, const QString &target)
{
    QMutexLocker lock(&m_mutex);
    if (m_answerForAll >= 0)
        return Choice(m_answerForAll);
    m_answer = -1;
    emit conflict(source, target);
    while (m_answer < 0 && !m_stop)
        m_answered.wait(&m_mutex, 200);
    return m_stop ? Cancel : Choice(m_answer);
}

void FileOperations::answer(int choice, bool forAll)
{
    QMutexLocker lock(&m_mutex);
    m_answer = choice;
    if (forAll)
        m_answerForAll = choice;
    m_answered.wakeAll();
}

void FileOperations::transfer(const QStringList &paths, const QString &folder, bool move)
{
    if (paths.isEmpty())
        return;
    start([=, this] {
        qint64 total = 0, done = 0;
        for (const QString &path : paths)
            total += sizeOf(path);
        for (const QString &path : paths) {
            const QString error = put(
                path, folder, move, [this](const QString &a, const QString &b) { return waitForAnswer(a, b); }, m_stop,
                [&](qint64 bytes) {
                    done += bytes;
                    report(total ? int(std::min<qint64>(100, done * 100 / total)) : 0, name(path));
                });
            if (!error.isEmpty())
                return m_stop ? QString() : error;
        }
        return QString();
    });
}

void FileOperations::moveToTrash(const QStringList &paths)
{
    start([paths] {
        for (const QString &path : paths)
            if (const QString error = trashItem(path); !error.isEmpty())
                return error;
        return QString();
    });
}

void FileOperations::restore(const QStringList &paths)
{
    start([paths] {
        for (const QString &path : paths)
            if (const QString error = restoreItem(path); !error.isEmpty())
                return error;
        return QString();
    });
}

void FileOperations::remove(const QStringList &paths)
{
    start([this, paths] {
        for (const QString &path : paths) {
            if (!removeTree(path, m_stop))
                return m_stop ? QString() : tr("“%1” could not be deleted.").arg(name(path));
            if (QFileInfo(path).path() == trash())
                QFile::remove(trashInfo(path));
        }
        return QString();
    });
}

void FileOperations::emptyTrash()
{
    QStringList paths;
    const QDir dir(trash());
    for (const QString &name : dir.entryList(All))
        paths << dir.filePath(name);
    if (!paths.isEmpty())
        remove(paths);
}

// The engine

QString FileOperations::freeName(const QString &path)
{
    if (!exists(path))
        return path;
    const QFileInfo info(path);
    // ".bashrc" has no extension, and neither has a folder called "v1.2"
    const bool plain = info.isDir() || info.completeBaseName().isEmpty();
    const QString stem = plain ? info.fileName() : info.completeBaseName();
    const QString ending = plain || info.suffix().isEmpty() ? QString() : u"."_s + info.suffix();
    for (int i = 2;; ++i)
        if (const QString candidate = info.dir().filePath(u"%1 %2%3"_s.arg(stem).arg(i).arg(ending)); !exists(candidate))
            return candidate;
}

QString FileOperations::put(const QString &source, const QString &folder, bool move, const Ask &ask, const std::atomic_bool &stop,
    const std::function<void(qint64)> &copied)
{
    const QFileInfo info(source);
    if (!exists(source))
        return tr("“%1” is no longer there.").arg(info.fileName());
    const QString into = QFileInfo(folder).canonicalFilePath();
    if (into.isEmpty() || !QFileInfo(into).isDir())
        return tr("The target folder is no longer there.");
    if (info.isDir() && !info.isSymLink() && (into + u'/').startsWith(info.canonicalFilePath() + u'/'))
        return tr("“%1” cannot be put inside itself.").arg(info.fileName());

    QString target = QDir(folder).filePath(info.fileName());
    QString old; // the item being replaced, kept until its replacement is complete
    if (QFileInfo(info.absolutePath()).canonicalFilePath() == into) {
        if (move)
            return {};
        target = freeName(target); // a copy next to the original needs no question
    } else if (exists(target)) {
        switch (ask(source, target)) {
        case Cancel:
            return stopped();
        case Skip:
            return {};
        case KeepBoth:
            target = freeName(target);
            break;
        case Replace:
            old = freeName(QDir(folder).filePath(u".replaced-"_s + info.fileName()));
            if (!QFile::rename(target, old))
                return tr("“%1” could not be replaced.").arg(info.fileName());
        }
    }

    QString error;
    bool moved = false;
    if (move) { // within one disk this is instant; across disks it fails and the item is copied
        std::error_code code;
        fs::rename(native(source), native(target), code);
        moved = !code;
    }
    if (!moved)
        error = copyTree(source, target, stop, copied);
    const std::atomic_bool never = false;
    if (!error.isEmpty()) {
        removeTree(target, never);
        if (!old.isEmpty())
            QFile::rename(old, target);
        return error;
    }
    if (!old.isEmpty())
        removeTree(old, never);
    if (move && !moved && !removeTree(source, never))
        return tr("“%1” was copied, but the original could not be deleted.").arg(info.fileName());
    return {};
}

bool FileOperations::removeTree(const QString &path, const std::atomic_bool &stop)
{
    if (stop)
        return false;
    const QFileInfo info(path);
    if (!exists(path))
        return true;
    if (info.isSymLink() || !info.isDir())
        return QFile::remove(path);
    const QStringList children = QDir(path).entryList(All);
    for (const QString &child : children)
        if (!removeTree(QDir(path).filePath(child), stop))
            return false;
    return QDir().rmdir(path);
}

QString FileOperations::trashItem(const QString &path)
{
    QDir().mkpath(trash()); // Qt does not create the parents
    return QFile::moveToTrash(path) ? QString() : tr("“%1” could not be moved to Trash.").arg(name(path));
}

// ponytail: only the Trash in the home folder; items deleted on another disk stay in that disk's own Trash
QString FileOperations::restoreItem(const QString &path)
{
    QFile info(trashInfo(path));
    QString original;
    if (info.open(QIODevice::ReadOnly)) {
        while (!info.atEnd() && original.isEmpty())
            if (const QByteArray line = info.readLine().trimmed(); line.startsWith("Path="))
                original = QString::fromUtf8(QByteArray::fromPercentEncoding(line.mid(5)));
    }
    if (!original.startsWith(u'/'))
        return tr("Nobody knows where “%1” came from. Drag it to a folder instead.").arg(name(path));
    QDir().mkpath(QFileInfo(original).path());
    std::error_code code;
    fs::rename(native(path), native(freeName(original)), code);
    if (code)
        return tr("“%1” could not be restored.").arg(name(path));
    info.remove();
    return {};
}

// Immediate actions

QString FileOperations::newFolder(const QString &parent)
{
    const QString path = freeName(QDir(parent).filePath(tr("New folder")));
    if (QDir().mkdir(path))
        return path;
    emit failed(tr("A folder cannot be created here."));
    return {};
}

QString FileOperations::rename(const QString &path, const QString &newName)
{
    const QString target = QFileInfo(path).dir().filePath(newName);
    if (newName == name(path))
        return path;
    if (newName.trimmed().isEmpty() || newName == u"."_s || newName == u".."_s || newName.contains(u'/'))
        emit failed(tr("This name cannot be used."));
    else if (exists(target))
        emit failed(tr("“%1” already exists here.").arg(newName));
    else if (!QFile::rename(path, target))
        emit failed(tr("“%1” could not be renamed.").arg(name(path)));
    else
        return target;
    return {};
}

void FileOperations::openFile(const QString &path) const { QProcess::startDetached(u"gio"_s, { u"open"_s, path }); }

void FileOperations::setClipboard(const QStringList &paths, bool cut) const
{
    auto *mime = new QMimeData;
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls << QUrl::fromLocalFile(path);
    mime->setUrls(urls);
    mime->setData(CutFormat, cut ? "1" : "0");
    QGuiApplication::clipboard()->setMimeData(mime);
}

bool FileOperations::canPaste() const
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    return mime && !localPaths(mime->urls()).isEmpty();
}

void FileOperations::paste(const QString &folder)
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return;
    const bool cut = mime->data(CutFormat) == "1";
    transfer(localPaths(mime->urls()), folder, cut);
    if (cut)
        QGuiApplication::clipboard()->clear();
}

QStringList FileOperations::localPaths(const QList<QUrl> &urls) const
{
    QStringList paths;
    for (const QUrl &url : urls)
        if (url.isLocalFile())
            paths << QDir::cleanPath(url.toLocalFile());
    return paths;
}

QVariantMap FileOperations::preview(const QString &path) const
{
    if (QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name().startsWith(u"image/"))
        return { { u"image"_s, url(path) } };
    const QFileInfo info(path);
    QFile file(path);
    if (!info.isFile() || !file.open(QIODevice::ReadOnly))
        return { { u"message"_s, tr("This item cannot be previewed.") } };
    const QByteArray bytes = file.read(200'000);
    if (bytes.isEmpty())
        return { { u"message"_s, tr("This file is empty.") } };
    if (bytes.contains('\0'))
        return { { u"message"_s, tr("There is no preview for this kind of file.") } };
    return { { u"text"_s, QString::fromUtf8(bytes) + (info.size() > bytes.size() ? u"\n…"_s : QString()) } };
}

QVariantList FileOperations::properties(const QString &path) const
{
    const QFileInfo info(path);
    const QLocale locale;
    QVariantList rows;
    const auto add = [&](const QString &label, const QString &value) { rows << QVariant(QStringList { label, value }); };
    add(tr("Name"), info.fileName().isEmpty() ? path : info.fileName());
    add(tr("Kind"),
        info.isSymLink() ? tr("Link to %1").arg(info.symLinkTarget()) : QMimeDatabase().mimeTypeForFile(info).comment());
    if (info.isDir())
        add(tr("Contains"), tr("%n item(s)", nullptr, QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size()));
    else
        add(tr("Size"),
            tr("%1 (%2 bytes)")
                .arg(locale.formattedDataSize(info.size(), 1, QLocale::DataSizeSIFormat), locale.toString(info.size())));
    add(tr("Folder"), info.absolutePath());
    add(tr("Changed"), locale.toString(info.lastModified(), QLocale::ShortFormat));
    add(tr("You can"), info.isWritable() ? tr("Read and change it") : info.isReadable() ? tr("Only read it") : tr("Not open it"));
    return rows;
}

QVariantList FileOperations::places() const
{
    QVariantList places;
    const auto add = [&](const QString &name, const QString &icon, const QString &path) {
        QDir().mkpath(path);
        places << QVariantMap { { u"name"_s, name }, { u"icon"_s, icon }, { u"path"_s, path } };
    };
    const auto standard = [](QStandardPaths::StandardLocation where) { return QStandardPaths::writableLocation(where); };
    add(tr("Home"), u"home"_s, home());
    add(tr("Desktop"), u"desktop"_s, standard(QStandardPaths::DesktopLocation));
    add(tr("Documents"), u"documents"_s, standard(QStandardPaths::DocumentsLocation));
    add(tr("Downloads"), u"downloads"_s, standard(QStandardPaths::DownloadLocation));
    add(tr("Pictures"), u"pictures"_s, standard(QStandardPaths::PicturesLocation));
    add(tr("Music"), u"music"_s, standard(QStandardPaths::MusicLocation));
    add(tr("Videos"), u"videos"_s, standard(QStandardPaths::MoviesLocation));
    add(tr("Trash"), u"trash"_s, trash());
    return places;
}

QString FileOperations::parentOf(const QString &path) const { return QFileInfo(path).absolutePath(); }
