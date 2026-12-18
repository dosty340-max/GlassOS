#include "filemodel.h"
#include "fileoperations.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;
using Ops = FileOperations;

#define CHECK(x) \
    do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static void write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
}
static QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<missing>");
}

int main(int argc, char **argv)
{
    QTemporaryDir temp;
    qputenv("XDG_DATA_HOME", temp.filePath(u"data"_s).toUtf8());
    QCoreApplication app(argc, argv);
    QLocale::setDefault(QLocale::English);
    const QDir dir(temp.path());
    const auto at = [&](const char *name) { return dir.filePath(QString::fromUtf8(name)); };
    std::atomic_bool stop = false;
    const auto never = [](const QString &, const QString &) { CHECK(!"must not ask"); return Ops::Cancel; };
    const auto choose = [](Ops::Choice choice) { return [choice](const QString &, const QString &) { return choice; }; };

    // names
    write(at("report.txt"), "old");
    CHECK(Ops::freeName(at("new.txt")) == at("new.txt"));
    CHECK(Ops::freeName(at("report.txt")) == at("report 2.txt"));
    write(at("report 2.txt"), "copy");
    CHECK(Ops::freeName(at("report.txt")) == at("report 3.txt"));
    dir.mkpath(u"v1.2"_s);
    CHECK(Ops::freeName(at("v1.2")) == at("v1.2 2"));

    // a folder with a link to itself: links are copied as links, never followed
    dir.mkpath(u"src/nested"_s);
    dir.mkpath(u"dst"_s);
    write(at("src/data.txt"), "payload");
    write(at("src/nested/.hidden"), "more");
    CHECK(QFile::link(at("src"), at("src/loop")));
    CHECK(QFile::link(u"/does/not/exist"_s, at("src/broken")));
    CHECK(Ops::put(at("src"), at("dst"), false, never, stop).isEmpty());
    CHECK(read(at("dst/src/data.txt")) == "payload" && read(at("dst/src/nested/.hidden")) == "more");
    CHECK(QFileInfo(at("dst/src/loop")).isSymLink() && QFileInfo(at("dst/src/broken")).isSymLink());

    // a folder cannot go into itself
    CHECK(!Ops::put(at("src"), at("src/nested"), false, never, stop).isEmpty());
    CHECK(!Ops::put(at("src"), at("src"), true, never, stop).isEmpty());

    // same folder: a copy gets a new name, a move does nothing, and the original survives both
    CHECK(Ops::put(at("report.txt"), temp.path(), false, never, stop).isEmpty() && read(at("report 3.txt")) == "old");
    CHECK(Ops::put(at("report.txt"), temp.path(), true, never, stop).isEmpty() && read(at("report.txt")) == "old");

    // conflicts
    write(at("dst/report.txt"), "theirs");
    CHECK(Ops::put(at("report.txt"), at("dst"), false, choose(Ops::Skip), stop).isEmpty() && read(at("dst/report.txt")) == "theirs");
    CHECK(Ops::put(at("report.txt"), at("dst"), false, choose(Ops::KeepBoth), stop).isEmpty() && read(at("dst/report 2.txt")) == "old");
    CHECK(Ops::put(at("report.txt"), at("dst"), false, choose(Ops::Replace), stop).isEmpty() && read(at("dst/report.txt")) == "old");
    CHECK(QDir(at("dst")).entryList(QDir::Files | QDir::Hidden).filter(u".replaced"_s).isEmpty());

    // cancelled while replacing: the old file comes back, nothing half-written stays
    write(at("big"), QByteArray(5 << 20, 'x'));
    write(at("dst/big"), "precious");
    CHECK(!Ops::put(at("big"), at("dst"), false, choose(Ops::Replace), stop, [&](qint64) { stop = true; }).isEmpty());
    stop = false;
    CHECK(read(at("dst/big")) == "precious");
    CHECK(QDir(at("dst")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size() == 4);

    // moving keeps links
    dir.mkpath(u"moved"_s);
    CHECK(Ops::put(at("src"), at("moved"), true, never, stop).isEmpty());
    CHECK(!QFileInfo::exists(at("src")) && QFileInfo(at("moved/src/broken")).isSymLink());

    // deleting a link leaves its target alone
    CHECK(QFile::link(at("dst"), at("moved/shortcut")));
    CHECK(Ops::removeTree(at("moved"), stop) && read(at("dst/report.txt")) == "old");

    // Trash and back, with a name that needs escaping
    write(at("100% žluť #1.txt"), "dear");
    CHECK(Ops::trashItem(at("100% žluť #1.txt")).isEmpty() && !QFileInfo::exists(at("100% žluť #1.txt")));
    const QString trashed = QDir(Ops::trash()).filePath(u"100% žluť #1.txt"_s);
    CHECK(read(trashed) == "dear");
    CHECK(Ops::restoreItem(trashed).isEmpty() && read(at("100% žluť #1.txt")) == "dear");
    CHECK(QDir(Ops::trash() + u"/../info"_s).entryList(QDir::Files).isEmpty());

    // the model: folders first, 2 before 10, and it follows changes
    dir.mkpath(u"list/zoo"_s);
    for (const char *name : { "list/10.txt", "list/2.txt", "list/B.txt", "list/a.txt", "list/.secret" })
        write(at(name), name);
    FileModel model;
    QSignalSpy loaded(&model, &FileModel::loaded);
    model.setPath(at("list"));
    CHECK(loaded.wait());
    const auto names = [&] {
        QStringList list;
        for (int i = 0; i < model.rowCount(); ++i)
            list << QFileInfo(model.pathAt(i)).fileName();
        return list.join(u' ');
    };
    CHECK(names() == u"zoo 2.txt 10.txt a.txt B.txt");
    QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
    write(at("list/5.txt"), "new");
    QFile::remove(at("list/a.txt"));
    CHECK(loaded.wait());
    CHECK(names() == u"zoo 2.txt 5.txt 10.txt B.txt");
    CHECK(reset.isEmpty()); // the view must not jump to the top
    model.sortBy(FileModel::NameRole, false);
    CHECK(names() == u"zoo B.txt 10.txt 5.txt 2.txt");
    model.setSearch(u"B"_s);
    CHECK(loaded.wait() && names() == u"B.txt");

    std::puts("files_test: all checks passed");
}
