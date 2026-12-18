#include "workbook.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

using namespace Qt::StringLiterals;

#define CHECK(x) \
    do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static void same(Workbook &book, int line, const char *cell, const QString &expected)
{
    const QPoint at = book.areaOf(QString::fromLatin1(cell)).topLeft();
    if (const QString is = book.shown(at.x(), at.y()); is != expected) {
        std::fprintf(stderr, "FAIL line %d: %s is \"%s\", not \"%s\"\n", line, cell, qPrintable(is), qPrintable(expected));
        std::exit(1);
    }
}
#define SAME(cell, expected) same(book, __LINE__, cell, expected)

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QTemporaryDir dir;
    const auto at = [&](const char *name) { return QUrl::fromLocalFile(dir.filePath(QString::fromUtf8(name))); };
    Workbook book;
    const auto put = [&](const char *cell, const QString &text) {
        const QPoint p = book.areaOf(QString::fromLatin1(cell)).topLeft();
        book.setInput(p.x(), p.y(), text);
    };
    const auto area = [&](const char *name) { return book.areaOf(QString::fromLatin1(name)); };

    // formulas
    const std::pair<const char *, const char *> sums[] = { { "=1+2*3", "7" }, { "=(1+2)*3", "9" }, { "=-2^2", "4" }, { "=2^3^2", "64" }, { "=10%", "0.1" }, { "=200*10%", "20" },
        { "=0.1+0.2=0.3", "TRUE" }, { "=1/0", "#DIV/0!" }, { "=\"a\"&1&\"b\"", "a1b" }, { "=\"say \"\"hi\"\"\"", "say \"hi\"" }, { "=\"5\"+1", "6" }, { "=\"x\"+1", "#VALUE!" },
        { "=NOPE(1)", "#NAME?" }, { "=1<>2", "TRUE" }, { "=\"A\"=\"a\"", "TRUE" }, { "=IF(1>2,\"yes\",\"no\")", "no" }, { "=IF(0;1;2)", "2" }, { "=ROUND(2.345,2)", "2.35" },
        { "=ROUND(1.005,2)", "1.01" }, { "=ROUND(1234,-2)", "1200" }, { "=MOD(-1,3)", "2" }, { "=SQRT(-1)", "#NUM!" }, { "=AND(TRUE,1)", "TRUE" }, { "=OR(FALSE,0)", "FALSE" },
        { "=LEN(\"čeština\")", "7" }, { "=MID(\"abcdef\",2,3)", "bcd" }, { "=UPPER(\"á\")", "Á" }, { "=TRIM(\"  a   b \")", "a b" }, { "=IFERROR(1/0,\"-\")", "-" },
        { "=YEAR(DATE(2026,12,15))", "2026" }, { "=DATE(2026,14,1)-DATE(2027,2,1)", "0" }, { "=WEEKDAY(DATE(2026,12,15))", "3" }, { "=SUM(1,2,\"3\")", "6" }, { "=PI()", "3.141592654" },
        { "=MEDIAN(5,1,3)", "3" }, { "=A0", "#REF!" }, { "=Nowhere!A1", "#REF!" }, { "=1e3", "1000" }, { "=LEFT(\"abc\",-1)", "#VALUE!" } };
    for (const auto &[formula, result] : sums) {
        put("Z99", QString::fromUtf8(formula));
        same(book, __LINE__, "Z99", QString::fromUtf8(result));
        put("Z99", {});
    }
    for (const char *bad : { "=", "=1+", "=SUM(", "=(1", "=1 2", "=ROUND()", "=\"a", "=)" })
        CHECK(!book.isFormula(QString::fromLatin1(bad)));
    CHECK(!book.isFormula(u'=' + QString(5000, u'(') + u'1' + QString(5000, u')')) && !book.isFormula(u'=' + QString(3000, u'(') + u'1' + QString(3000, u')')));

    // cells, ranges, changes
    put("A1", u"Item"_s), put("B1", u"Price"_s), put("A2", u"tea"_s), put("B2", u"3.5"_s), put("A3", u"bread"_s), put("B3", u"2"_s), put("A4", u"Teapot"_s), put("B4", u"20"_s);
    put("B5", u"=SUM(B2:B4)"_s), put("C5", u"=B5*2"_s);
    SAME("B5", u"25.5"_s), SAME("C5", u"51"_s);
    put("B2", u"4"_s);
    SAME("C5", u"52"_s);
    book.undo();
    SAME("C5", u"51"_s);
    put("D1", u"=SUMIF(A2:A4,\"tea*\",B2:B4)"_s), put("D2", u"=COUNTIF(B2:B4,\">2\")"_s), put("D3", u"=VLOOKUP(\"BREAD\",A2:B4,2,FALSE)"_s), put("D4", u"=VLOOKUP(\"milk\",A2:B4,2,FALSE)"_s);
    put("D5", u"=INDEX(A1:B4,MATCH(20,B1:B4,0),1)"_s), put("D6", u"=COUNT(A1:B4)&\"/\"&COUNTA(A:A)&\"/\"&COUNTBLANK(A1:B6)"_s), put("D7", u"=SUMIFS(B2:B4,A2:A4,\"t*\",B2:B4,\">5\")"_s);
    SAME("D1", u"23.5"_s), SAME("D2", u"2"_s), SAME("D3", u"2"_s), SAME("D4", u"#N/A"_s), SAME("D5", u"Teapot"_s), SAME("D6", u"3/4/3"_s), SAME("D7", u"20"_s);

    // circles end
    put("F1", u"=F2"_s), put("F2", u"=F3+1"_s), put("F3", u"=F1"_s), put("F4", u"=F4"_s), put("F5", u"=SUM(F1:F9)"_s);
    SAME("F1", u"#CYCLE!"_s), SAME("F4", u"#CYCLE!"_s), SAME("F5", u"#CYCLE!"_s);
    put("F3", u"1"_s);
    SAME("F1", u"2"_s);

    // what people type
    const std::pair<const char *, const char *> typed[] = { { "15.12.2026", "15 Dec 2026" }, { "2026-12-15", "15 Dec 2026" }, { "12/15/2026", "15 Dec 2026" }, { "08:30", "08:30" }, { "12.5%", "12.5%" },
        { "$5", "$5.00" }, { "1 500 Kč", "1,500.00 Kč" }, { "1,5", "1.5" }, { "1,500", "1500" }, { "00420", "00420" }, { "777 123 456", "777 123 456" }, { "1234567890123456789", "1234567890123456789" },
        { "'12", "12" }, { "nan", "nan" }, { "32.13.2026", "32.13.2026" }, { "1e5", "100000" }, { "true", "TRUE" } };
    for (const auto &[text, shown] : typed) {
        put("H1", QString::fromUtf8(text));
        same(book, __LINE__, "H1", QString::fromUtf8(shown));
        const QString again = book.input(7, 0); // editing without a change must not change anything
        put("H2", again);
        CHECK(book.value(7, 0) == book.value(7, 1));
        book.undo(), book.undo();
    }

    // rows, columns, sheets
    book.insertRows(2, 2);
    SAME("B7", u"25.5"_s);
    CHECK(book.input(1, 6) == u"=SUM(B2:B6)");
    book.undo();
    book.removeRows(1, 1);
    CHECK(book.input(1, 3) == u"=SUM(B2:B3)");
    SAME("B4", u"22"_s);
    book.undo();
    book.removeColumns(1, 1);
    SAME("B5", u"#REF!"_s);
    book.undo();
    SAME("C5", u"51"_s);
    book.addSheet();
    put("A1", u"='sheet 1'!C5+1"_s);
    SAME("A1", u"52"_s);
    CHECK(book.renameSheet(0, u"Shop's"_s) && !book.renameSheet(0, u"a/b"_s) && !book.renameSheet(1, u"shop's"_s));
    CHECK(book.input(0, 0) == u"='Shop''s'!C5+1");
    SAME("A1", u"52"_s);
    book.setSheet(0);

    // copying, filling, sorting
    book.copy(area("B5"));
    book.paste(area("B7"));
    CHECK(book.input(1, 6) == u"=SUM(B4:B6)");
    book.undo();
    book.copy(area("C5"));
    CHECK(book.paste(area("K1:K3")) == area("K1:K3") && book.input(10, 2) == u"=J3*2");
    book.undo();
    put("J1", u"$A$1"_s), put("J2", u"=$B$5+B2"_s);
    book.copy(area("J2"));
    book.paste(area("K4"));
    CHECK(book.input(10, 3) == u"=$B$5+C4");
    QGuiApplication::clipboard()->setText(u"1\t\"two\nlines\"\n3\t=1+1\n"_s);
    CHECK(book.paste(area("M1")) == area("M1:N2"));
    SAME("N1", u"two\nlines"_s), SAME("N2", u"2"_s);
    put("P1", u"1"_s), put("P2", u"1.1"_s), put("Q1", u"31.12.2026"_s);
    book.fill(area("P1:P2"), area("P1:P5"));
    book.fill(area("Q1"), area("Q1:Q2"));
    SAME("P5", u"1.4"_s), SAME("Q2", u"1 Jan 2027"_s);
    book.sort(area("B2"), 1, false);
    SAME("A1", u"Item"_s);
    book.undo(); // that one took the sums along
    book.sort(area("A1:B4"), 1, true);
    SAME("A1", u"Item"_s), SAME("A2", u"bread"_s), SAME("B2", u"2"_s), SAME("A4", u"Teapot"_s);
    book.undo();

    // there and back
    book.setStyle(area("A1:B1"), { { u"bold"_s, true }, { u"fill"_s, u"#CFE2FF"_s }, { u"align"_s, 2 } });
    book.setStyle(area("B2:B5"), { { u"kind"_s, Style::Currency }, { u"symbol"_s, u"Kč"_s } });
    put("E1", u"5%"_s), put("E2", u"15.12.2026"_s), put("E3", u"<&>\" \x01ž"_s), put("E4", u"'007"_s), put("E5", u"=A1=\"x\""_s), put("E6", u"08:30"_s);
    CHECK(book.modified() && book.onlyInXlsx());
    QStringList before;
    const QSize size = book.used();
    for (int c = 0; c < size.width(); ++c)
        for (int r = 0; r < size.height(); ++r)
            before << book.shown(c, r) + u'|' + book.input(c, r);
    CHECK(book.save(at("book.xlsx")) && !book.modified());
    Workbook other;
    CHECK(other.load(at("book.xlsx")) && other.losses().isEmpty());
    CHECK(other.sheetNames() == book.sheetNames() && other.used() == size);
    for (int c = 0, i = 0; c < size.width(); ++c)
        for (int r = 0; r < size.height(); ++r, ++i)
            if (const QString now = other.shown(c, r) + u'|' + other.input(c, r); now != QString(before[i]).remove(QChar(1))) {
                std::fprintf(stderr, "FAIL after saving, column %d row %d: \"%s\" was \"%s\"\n", c, r, qPrintable(now), qPrintable(before[i]));
                return 1;
            }
    CHECK(other.styleOf(0, 0) == book.styleOf(0, 0) && other.styleOf(1, 1) == book.styleOf(1, 1));

    const auto file = [&](const char *name, const QByteArray &bytes) {
        QFile f(at(name).toLocalFile());
        CHECK(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size());
        f.close();
        return book.load(at(name));
    };
    CHECK(file("a.csv", "name;price;when\r\n\"Tea; green\";1,50;15.12.2026\r\n\"a \"\"b\"\"\";1 000;007\r\n"));
    SAME("A2", u"Tea; green"_s), SAME("B2", u"1.5"_s), SAME("C2", u"15 Dec 2026"_s), SAME("A3", u"a \"b\""_s), SAME("C3", u"007"_s);
    CHECK(!book.onlyInXlsx() && book.save(at("b.csv")) && book.load(at("b.csv")));
    SAME("A2", u"Tea; green"_s), SAME("B2", u"1.5"_s), SAME("C2", u"15 Dec 2026"_s);
    // a broken file leaves the open one alone
    CHECK(!file("broken.xlsx", "PK\3\4 nothing") && !book.error().isEmpty());
    QFile whole(at("book.xlsx").toLocalFile());
    CHECK(whole.open(QIODevice::ReadOnly));
    const QByteArray bytes = whole.readAll();
    for (int cut = 100; cut < bytes.size(); cut += 97)
        file("cut.xlsx", bytes.left(cut));
    for (int i = 0; i < 400; ++i) {
        QByteArray hurt = bytes;
        hurt[(i * 7919) % hurt.size()] = char(i * 31);
        file("hurt.xlsx", hurt);
    }
    CHECK(book.load(at("b.csv")));
    SAME("A2", u"Tea; green"_s);

    // size: 20 000 rows with a sum over all of them and a chain from top to bottom
    QByteArray rows;
    for (int i = 1; i <= 20000; ++i)
        rows += QByteArray::number(i) + (i == 1 ? ",1\n" : ",=B" + QByteArray::number(i - 1) + "+1\n");
    QElapsedTimer timer;
    timer.start();
    CHECK(file("big.csv", rows));
    put("D1", u"=SUM(A1:A20000)"_s), put("D2", u"=SUM(B1:B20000)"_s);
    SAME("D1", u"200010000"_s), SAME("D2", u"200010000"_s);
    std::printf("20 000 rows opened and calculated: %lld ms\n", timer.restart());
    put("A1", u"2"_s);
    SAME("D1", u"200010001"_s), SAME("D2", u"200010000"_s);
    std::printf("one change: %lld ms\n", timer.elapsed());
    CHECK(timer.elapsed() < 200);
    std::puts("sheets_test: all checks passed");
}
