#include "photos.h"
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QLocale>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;

#define CHECK(x) \
    do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::English); // the plain C locale does not know that 2 comes before 10
    QTemporaryDir dir;
    QImage image(24, 18, QImage::Format_ARGB32);
    image.fill(Qt::red);
    for (const QString &name : { u"10.png"_s, u"2.png"_s, u"1 a#b.png"_s })
        CHECK(image.save(dir.filePath(name)));
    QFile broken(dir.filePath(u"broken.jpg"_s));
    CHECK(broken.open(QIODevice::WriteOnly) && broken.write("not an image") > 0);
    broken.close();
    QFile text(dir.filePath(u"notes.txt"_s));
    CHECK(text.open(QIODevice::WriteOnly));

    Photos photos;
    photos.open(QUrl::fromLocalFile(dir.path()));
    CHECK(photos.index() == -1 && photos.files().size() == 4);
    CHECK(photos.files()[0].fileName() == u"1 a#b.png" && photos.files()[2].fileName() == u"10.png");

    photos.open(QUrl::fromLocalFile(dir.filePath(u"2.png"_s)));
    CHECK(photos.index() == 1);
    photos.setIndex(99);
    CHECK(photos.index() == 3 && !photos.problem().isEmpty());

    photos.setIndex(1);
    CHECK(photos.trash() && photos.files().size() == 3 && photos.current().fileName() == u"10.png");
    CHECK(!QFile::exists(dir.filePath(u"2.png"_s)));
    std::puts("photos_test: all checks passed");
}
