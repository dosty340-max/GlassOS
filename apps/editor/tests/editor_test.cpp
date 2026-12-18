#include "document.h"
#include "highlighter.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;

#define CHECK(x) \
    do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static QByteArray read(const QUrl &url)
{
    QFile file(url.toLocalFile());
    CHECK(file.open(QIODevice::ReadOnly));
    return file.readAll();
}
static void write(const QUrl &url, const QByteArray &bytes)
{
    QFile file(url.toLocalFile());
    CHECK(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    const auto at = [&](const char *name) { return QUrl::fromLocalFile(dir.filePath(QString::fromUtf8(name))); };
    QTextDocument text;
    Document document;
    document.setTextDocument(&text);

    // opening and saving must give back the same bytes, whatever the file uses
    const QString sample = u"Žluťoučký kůň\n\tno-break space “quotes”\n\nlast line without an end"_s;
    for (const QString &encoding : Document::encodings()) {
        for (const QString &ending : { u"LF"_s, u"CRLF"_s, u"CR"_s }) {
            const QByteArray bytes = Document::encode(sample, encoding, ending);
            write(at("round.txt"), bytes);
            CHECK(document.load(at("round.txt")));
            CHECK(document.encoding() == encoding && document.lineEnding() == ending && !document.modified());
            CHECK(document.text() == sample);
            CHECK(document.save(at("round 2.txt")) && read(at("round 2.txt")) == bytes);
        }
    }
    // what cannot be written is refused, and the file keeps its old contents
    document.setEncoding(u"Windows-1250"_s);
    text.setPlainText(u"日本"_s);
    CHECK(!document.save(at("round.txt")) && !document.error().isEmpty() && read(at("round.txt")).size() > 10);

    write(at("binary"), QByteArray("\x7f" "ELF\0\0", 6));
    CHECK(!document.load(at("binary")) && !document.load(at("missing")));

    // find and replace, one step to undo
    text.setPlainText(u"one two One"_s);
    CHECK(document.find(u"one"_s, 1, false, false) == QPoint(8, 11) && document.find(u"one"_s, 1, false, true) == QPoint(0, 3));
    CHECK(document.find(u"none"_s, 0, false, false) == QPoint(-1, -1));
    CHECK(document.replaceAll(u"one"_s, u"one one"_s, false) == 2 && document.text() == u"one one two one one");
    text.undo();
    CHECK(document.text() == u"one two One");

    // colours
    const auto colours = [&](const char *name, const QString &source, int line) {
        write(at(name), source.toUtf8());
        CHECK(document.load(at(name)));
        QStringList parts;
        for (const auto &range : text.findBlockByNumber(line).layout()->formats())
            parts << text.findBlockByNumber(line).text().mid(range.start, range.length);
        return parts;
    };
    CHECK(colours("a.cpp", u"#include <x>\nauto s = \"http://x\"; // note\n"_s, 0).isEmpty());
    CHECK(colours("a.cpp", u"#include <x>\nauto s = \"http://x\"; // note\n"_s, 1) == QStringList({ u"auto"_s, u"\"http://x\""_s, u"// note"_s }));
    CHECK(colours("b.cpp", u"/* a\nint b */ int c\n"_s, 1) == QStringList({ u"int b */"_s, u"int"_s }));
    CHECK(colours("c.py", u"def f(): # x\n"_s, 0) == QStringList({ u"def"_s, u"# x"_s }));

    // 5 MB log
    QByteArray log;
    while (log.size() < 5'000'000)
        log += "2026-12-15 10:00:00 service[123]: something ordinary happened, number " + QByteArray::number(log.size()) + "\n";
    write(at("big.log"), log);
    QElapsedTimer timer;
    timer.start();
    CHECK(document.load(at("big.log")));
    std::printf("5 MB log: %lld ms\n", timer.elapsed());
    CHECK(timer.elapsed() < 2000 && document.positionOfLine(1000000) > 4'000'000);
    std::puts("editor_test: all checks passed");
}
