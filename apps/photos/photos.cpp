#include "photos.h"
#include <QClipboard>
#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeData>
#include <QStandardPaths>
#include <algorithm>

using namespace Qt::StringLiterals;

Photos::Photos(QObject *parent) : QObject(parent)
{
    m_rescan.setSingleShot(true);
    m_rescan.setInterval(200);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_rescan, qOverload<>(&QTimer::start));
    connect(&m_rescan, &QTimer::timeout, this, &Photos::rescan);
}

QString Photos::folder() const { return QDir(m_folder).dirName(); }

QList<QUrl> Photos::imagesIn(const QString &folder)
{
    static const QStringList patterns = { u"*.png"_s, u"*.jpg"_s, u"*.jpeg"_s, u"*.webp"_s, u"*.gif"_s, u"*.bmp"_s, u"*.svg"_s };
    QStringList names = QDir(folder).entryList(patterns, QDir::Files);
    QCollator order; // picture 2 before picture 10
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::sort(names, order);
    QList<QUrl> files;
    for (const QString &name : std::as_const(names))
        files << QUrl::fromLocalFile(QDir(folder).filePath(name));
    return files;
}

void Photos::open(const QUrl &url)
{
    const QFileInfo info(url.toLocalFile());
    const bool folder = info.isDir();
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    m_folder = folder ? info.absoluteFilePath() : info.absolutePath();
    if (QFileInfo(m_folder).isDir())
        m_watcher.addPath(m_folder);
    m_files = imagesIn(m_folder);
    m_index = -1;
    if (!folder) {
        const QUrl file = QUrl::fromLocalFile(info.absoluteFilePath());
        // a file without a picture's name still opens, and shows what is wrong with it
        if (!m_files.contains(file))
            m_files.prepend(file);
        m_index = m_files.indexOf(file);
    }
    emit filesChanged();
    emit indexChanged();
}

void Photos::setIndex(int index)
{
    index = m_files.isEmpty() ? -1 : std::clamp<int>(index, -1, m_files.size() - 1);
    if (index == m_index)
        return;
    m_index = index;
    emit indexChanged();
}

void Photos::rescan()
{
    const QUrl shown = current();
    const QList<QUrl> files = imagesIn(m_folder);
    if (files == m_files)
        return;
    m_files = files;
    if (m_index >= 0) // the shown picture stays, or its neighbour takes over when it is gone
        m_index = files.contains(shown) ? files.indexOf(shown) : std::min<int>(m_index, files.size() - 1);
    emit filesChanged();
    emit indexChanged();
}

bool Photos::trash()
{
    // Qt does not create the parent folder of the Trash
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    if (!QFile::moveToTrash(current().toLocalFile()))
        return false;
    rescan();
    return true;
}

void Photos::copy() const
{
    auto *mime = new QMimeData;
    mime->setUrls({ current() });
    QImageReader reader(current().toLocalFile());
    reader.setAutoTransform(true);
    if (const QImage image = reader.read(); !image.isNull())
        mime->setImageData(image);
    QGuiApplication::clipboard()->setMimeData(mime);
}

QVariantMap Photos::details() const
{
    const QFileInfo info(current().toLocalFile());
    return { { u"name"_s, info.fileName() },
        { u"size"_s, QLocale().formattedDataSize(info.size(), 1, QLocale::DataSizeSIFormat) },
        { u"date"_s, QLocale().toString(info.lastModified(), QLocale::ShortFormat) }, { u"folder"_s, info.absolutePath() } };
}

QString Photos::problem() const
{
    const QFileInfo info(current().toLocalFile());
    if (!info.exists())
        return tr("The file is no longer there.");
    if (!info.isReadable())
        return tr("You do not have permission to open this file.");
    if (info.size() == 0)
        return tr("The file is empty.");
    return QImageReader(info.filePath()).canRead() ? tr("The file is damaged or too large.")
                                                   : tr("This is not a picture, or it is damaged.");
}
