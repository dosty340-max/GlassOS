#include "xlsxio.h"
#include "workbook.h"

#include <KArchiveDirectory>
#include <KArchiveFile>
#include <KZip>

#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr qint64 EntryLimit = 256LL * 1024 * 1024;
constexpr int MostCells = 2'000'000;

QString tr(const char *text) { return QCoreApplication::translate("XlsxIo", text); }

bool readEntry(const KArchiveDirectory *root, const QString &name, QByteArray *bytes)
{
    const KArchiveEntry *entry = root->entry(name.startsWith(u'/') ? name.mid(1) : name);
    if (!entry || !entry->isFile())
        return false;
    const std::unique_ptr<QIODevice> device(static_cast<const KArchiveFile *>(entry)->createDevice());
    if (!device) // unknown compression
        return false;
    bytes->clear(); // the size in the header is not to be trusted, so it is read piece by piece
    while (bytes->size() <= EntryLimit) {
        const QByteArray piece = device->read(1 << 20);
        if (piece.isEmpty())
            return true;
        bytes->append(piece);
    }
    return false;
}

bool isOn(const QXmlStreamReader &xml)
{
    const auto v = xml.attributes().value("val"_L1);
    return v.isEmpty() || (v != "0"_L1 && v != "false"_L1);
}

// "#,##0.00 \"Kč\"" → currency with two decimals
void readNumberFormat(int id, const QString &code, Style *style)
{
    if (id == 49 || code == u"@") {
        style->kind = Style::Text;
        return;
    }
    if (id >= 14 && id <= 22) {
        style->kind = id < 18 ? Style::Date : Style::DateTime;
        return;
    }
    if (id >= 45 && id <= 47) {
        style->kind = Style::DateTime;
        return;
    }
    static const QHash<int, QString> known { { 1, u"0"_s }, { 2, u"0.00"_s }, { 3, u"#,##0"_s }, { 4, u"#,##0.00"_s },
        { 9, u"0%"_s }, { 10, u"0.00%"_s }, { 37, u"#,##0"_s }, { 38, u"#,##0"_s }, { 39, u"#,##0.00"_s },
        { 40, u"#,##0.00"_s } };
    QString f = known.value(id, code).section(u';', 0, 0);
    if (f.isEmpty() || f.compare(u"General", Qt::CaseInsensitive) == 0)
        return;
    static const QRegularExpression symbol(u"(Kč|€|\\$|£|zł|¥)"_s), local(u"\\[\\$([^\\]-]*)[^\\]]*\\]"_s),
        quiet(u"\"[^\"]*\"|\\\\.|\\[[^\\]]*\\]|_.|\\*."_s), digits(u"[0#](?:\\.([0#]+))?"_s);
    QString money;
    if (const auto m = local.match(f); m.hasMatch())
        money = m.captured(1).trimmed();
    if (const auto m = symbol.match(f); money.isEmpty() && m.hasMatch())
        money = m.captured(1);
    f.remove(quiet);
    if (!f.contains(u'0') && !f.contains(u'#')) {
        const bool day = f.contains(u'd', Qt::CaseInsensitive) || f.contains(u'y', Qt::CaseInsensitive),
                   hour = f.contains(u'h', Qt::CaseInsensitive);
        if (day || hour || f.contains(u'm', Qt::CaseInsensitive))
            style->kind = hour || !day ? Style::DateTime : Style::Date;
        return;
    }
    qsizetype last = 0;
    for (auto it = digits.globalMatch(f); it.hasNext();)
        last = std::max(last, it.next().capturedLength(1));
    style->decimals = qint8(std::min<qsizetype>(last, 10));
    style->kind = f.contains(u'%')     ? Style::Percent
        : !money.isEmpty()             ? Style::Currency
        : f.contains(u',') || last > 0 ? Style::Number
                                       : Style::General;
    if (style->decimals == 2 && (style->kind == Style::Number || style->kind == Style::Currency))
        style->decimals = -1; // the usual two
    else if (style->kind == Style::General && last == 0)
        style->decimals = known.value(id, code) == u"0" ? 0 : -1;
    if (style->kind == Style::Currency)
        style->symbol = money.left(5);
}

QString numberFormat(const Style &s)
{
    const auto digits = [&](int usual) {
        const int n = s.decimals < 0 ? usual : s.decimals;
        return n ? u'.' + QString(n, u'0') : QString();
    };
    switch (s.kind) {
    case Style::Number:
        return u"#,##0"_s + digits(2);
    case Style::Currency:
        return QStringView(u"$£").contains(s.symbol) ? u"\"%1\"#,##0%2"_s.arg(s.symbol, digits(2))
                                                     : u"#,##0%2\\ \"%1\""_s.arg(QString(s.symbol).remove(u'"'), digits(2));
    case Style::Percent:
        return u"0"_s + digits(0) + u'%';
    case Style::Date:
        return u"d\\ mmm\\ yyyy"_s;
    case Style::DateTime:
        return u"d\\ mmm\\ yyyy\\ hh:mm"_s;
    case Style::Text:
        return u"@"_s;
    default:
        return s.decimals < 0 ? QString() : u"0"_s + digits(0);
    }
}

QRgb colour(const QXmlStreamReader &xml)
{
    static const QRgb theme[] = { 0xffffffff, 0xff000000, 0xffe7e6e6, 0xff44546a, 0xff4472c4, 0xffed7d31, 0xffa5a5a5, 0xffffc000,
        0xff5b9bd5, 0xff70ad47 };
    const auto a = xml.attributes();
    bool ok = false;
    if (const uint rgb = a.value("rgb"_L1).toUInt(&ok, 16); ok)
        return 0xff000000 | rgb;
    const int t = a.value("theme"_L1).toInt(&ok);
    if (!ok || t < 0 || t > 9)
        return 0;
    const QColor base = QColor::fromRgb(theme[t]);
    const double tint = std::clamp(a.value("tint"_L1).toDouble(), -1.0, 1.0);
    const auto mix = [&](int c) { return int(tint < 0 ? c * (1 + tint) : c + (255 - c) * tint); };
    return qRgb(mix(base.red()), mix(base.green()), mix(base.blue()));
}

// Style numbers of the file → ours
QList<int> readStyles(const KArchiveDirectory *root, Workbook *book, bool *borders)
{
    QList<int> ids;
    QByteArray bytes;
    if (!readEntry(root, u"xl/styles.xml"_s, &bytes))
        return ids;
    QHash<int, QString> codes;
    QList<Style> fonts;
    QList<QRgb> fills;
    QXmlStreamReader xml(bytes);
    QString part;
    Style s;
    while (!xml.atEnd()) {
        xml.readNext();
        const QStringView name = xml.name();
        const auto a = xml.attributes();
        if (xml.isStartElement()) {
            if (name == "fonts"_L1 || name == "fills"_L1 || name == "borders"_L1 || name == "cellXfs"_L1
                || name == "cellStyleXfs"_L1 || name == "dxfs"_L1)
                part = name.toString();
            else if (name == "numFmt"_L1 && part != u"dxfs")
                codes[a.value("numFmtId"_L1).toInt()] = a.value("formatCode"_L1).toString();
            else if (part == u"fonts" && name == "font"_L1)
                fonts << Style();
            else if (part == u"fonts" && !fonts.isEmpty() && name == "b"_L1)
                fonts.last().bold = isOn(xml);
            else if (part == u"fonts" && !fonts.isEmpty() && name == "i"_L1)
                fonts.last().italic = isOn(xml);
            else if (part == u"fonts" && !fonts.isEmpty() && name == "color"_L1)
                fonts.last().color = colour(xml) == 0xff000000 ? 0 : colour(xml); // black is the usual colour
            else if (part == u"fills" && name == "fill"_L1)
                fills << 0;
            else if (part == u"fills" && !fills.isEmpty() && name == "fgColor"_L1)
                fills.last() = colour(xml);
            else if (part == u"borders" && a.hasAttribute("style"_L1) && a.value("style"_L1) != "none"_L1)
                *borders = true;
            else if (part == u"cellXfs" && name == "xf"_L1) {
                s = fonts.value(a.value("fontId"_L1).toInt());
                s.fill = fills.value(a.value("fillId"_L1).toInt());
                const int id = a.value("numFmtId"_L1).toInt();
                readNumberFormat(id, codes.value(id), &s);
            } else if (part == u"cellXfs" && name == "alignment"_L1) {
                const auto h = a.value("horizontal"_L1);
                s.align = h == "left"_L1 ? 1 : h == "center"_L1 ? 2 : h == "right"_L1 ? 3 : 0;
            }
        } else if (xml.isEndElement() && part == u"cellXfs" && name == "xf"_L1) {
            ids << book->styleId(s);
        }
    }
    return ids;
}

QStringList readStrings(const KArchiveDirectory *root)
{
    QStringList list;
    QByteArray bytes;
    if (!readEntry(root, u"xl/sharedStrings.xml"_s, &bytes))
        return list;
    QXmlStreamReader xml(bytes);
    QString text;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == "si"_L1)
            text.clear();
        else if (xml.isStartElement() && xml.name() == "rPh"_L1) // how to pronounce it
            xml.skipCurrentElement();
        else if (xml.isStartElement() && xml.name() == "t"_L1)
            text += xml.readElementText(QXmlStreamReader::SkipChildElements);
        else if (xml.isEndElement() && xml.name() == "si"_L1)
            list << text;
    }
    return list;
}

struct Seen {
    bool merged = false, pictures = false, rules = false, notes = false, arrays = false, hidden = false;
};

bool readSheet(const QByteArray &bytes, const QStringList &strings, const QList<int> &styleIds, bool since1904, Workbook *book,
    Sheet *sheet, Seen *seen)
{
    struct Master {
        QString text;
        int column, row;
    };
    QHash<QString, Master> shared;
    QXmlStreamReader xml(bytes);
    int row = -1, column = -1;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        const QStringView name = xml.name();
        const auto a = xml.attributes();
        if (name == "row"_L1) {
            row = a.hasAttribute("r"_L1) ? a.value("r"_L1).toInt() - 1 : row + 1;
            column = -1;
            seen->hidden |= a.value("hidden"_L1) == "1"_L1;
        } else if (name == "col"_L1) {
            const int from = a.value("min"_L1).toInt() - 1, to = std::min(a.value("max"_L1).toInt() - 1, 701);
            seen->hidden |= a.value("hidden"_L1) == "1"_L1;
            if (const double width = a.value("width"_L1).toDouble(); width > 0 && from >= 0)
                for (int c = from; c <= to; ++c)
                    sheet->widths[c] = std::clamp(width * 7 + 5, 24.0, 800.0);
        } else if (name == "mergeCell"_L1) {
            seen->merged = true;
        } else if (name == "drawing"_L1 || name == "legacyDrawing"_L1) {
            (name == "drawing"_L1 ? seen->pictures : seen->notes) = true;
        } else if (name == "conditionalFormatting"_L1 || name == "dataValidation"_L1 || name == "autoFilter"_L1
            || name == "tablePart"_L1) {
            seen->rules = true;
        } else if (name == "c"_L1) {
            ++column;
            if (a.hasAttribute("r"_L1)) {
                const QRect at = book->areaOf(a.value("r"_L1).toString());
                column = at.left();
                row = at.top();
            }
            const QString type = a.value("t"_L1).toString();
            const int styleId = styleIds.value(a.value("s"_L1).toInt());
            QString formula, value, kind, si;
            bool filled = false;
            while (xml.readNextStartElement()) {
                if (xml.name() == "f"_L1) {
                    kind = xml.attributes().value("t"_L1).toString();
                    si = xml.attributes().value("si"_L1).toString();
                    formula = xml.readElementText(QXmlStreamReader::SkipChildElements);
                } else if (xml.name() == "v"_L1) {
                    value = xml.readElementText(QXmlStreamReader::SkipChildElements);
                    filled = true;
                } else if (xml.name() == "is"_L1) {
                    while (xml.readNextStartElement()) {
                        if (xml.name() == "t"_L1)
                            value += xml.readElementText(QXmlStreamReader::SkipChildElements);
                        else if (xml.name() == "r"_L1)
                            value += xml.readElementText(QXmlStreamReader::IncludeChildElements);
                        else
                            xml.skipCurrentElement();
                    }
                    filled = true;
                } else {
                    xml.skipCurrentElement();
                }
            }
            if (column < 0 || row < 0 || column >= MaxColumns || row >= MaxRows)
                continue;
            if (kind == u"shared") { // the first cell has the text, the others only its number
                if (!formula.isEmpty())
                    shared[si] = { u'=' + formula, column, row };
                else if (const auto m = shared.constFind(si); m != shared.constEnd())
                    formula = Formulas::shifted(m->text, column - m->column, row - m->row).mid(1);
            }
            if (kind == u"array" || kind == u"dataTable") {
                seen->arrays = true;
                formula.clear();
            }
            Cell cell;
            cell.style = styleId;
            if (filled) {
                if (type == u"s")
                    cell.value = strings.value(value.toInt());
                else if (type == u"str" || type == u"inlineStr")
                    cell.value = value;
                else if (type == u"b")
                    cell.value = Value::boolean(value.toInt());
                else if (type == u"e")
                    cell.value = Value::error(value.toLatin1().constData());
                else if (type == u"d")
                    cell.value = Formulas::fromDate(QDateTime::fromString(value, Qt::ISODate));
                else
                    cell.value = value.toDouble()
                        + (since1904 && formula.isEmpty()
                                    && (book->styles[styleId].kind == Style::Date
                                        || book->styles[styleId].kind == Style::DateTime)
                                ? 1462
                                : 0);
                if (cell.value.type == Value::Text && cell.value.text.isEmpty())
                    cell.value = {};
            }
            if (!formula.isEmpty()) {
                cell.formula = u'=' + formula;
                auto parsed = std::make_shared<Formula>(Formulas::parse(cell.formula));
                cell.foreign = (parsed->unknown || !parsed->root) && cell.value.type != Value::Empty;
                cell.parsed = parsed;
            }
            if (!cell.isEmpty() || cell.style)
                sheet->cells[cellKey(column, row)] = cell;
            if (int(sheet->cells.size()) > MostCells)
                return false;
        }
    }
    return !xml.hasError();
}

// Control characters may not stand in XML
QString clean(QString text)
{
    text.removeIf([](QChar c) {
        return (c < u' ' && c != u'\n' && c != u'\t' && c != u'\r') || c.unicode() == 0xfffe || c.unicode() == 0xffff;
    });
    return text;
}

template <typename Write> QByteArray document(const QString &root, const QString &space, Write write)
{
    QByteArray bytes;
    QXmlStreamWriter xml(&bytes);
    xml.writeStartDocument(u"1.0"_s, true);
    xml.writeStartElement(root);
    xml.writeDefaultNamespace(space);
    write(xml);
    xml.writeEndElement();
    xml.writeEndDocument();
    return bytes;
}

void element(QXmlStreamWriter &xml, const QString &name, std::initializer_list<std::pair<QString, QString>> attributes)
{
    xml.writeEmptyElement(name);
    for (const auto &[key, value] : attributes)
        xml.writeAttribute(key, value);
}

const QString Main = u"http://schemas.openxmlformats.org/spreadsheetml/2006/main"_s;
const QString Links = u"http://schemas.openxmlformats.org/officeDocument/2006/relationships"_s;
const QString Package = u"http://schemas.openxmlformats.org/package/2006/relationships"_s;

QByteArray stylesPart(const QList<Style> &styles)
{
    return document(u"styleSheet"_s, Main, [&](QXmlStreamWriter &xml) {
        const QString count = QString::number(styles.size());
        QList<int> formats;
        xml.writeStartElement(u"numFmts"_s);
        const qsizetype custom = std::ranges::count_if(styles, [](const Style &s) { return !numberFormat(s).isEmpty(); });
        xml.writeAttribute(u"count"_s, QString::number(custom + 1));
        element(
            xml, u"numFmt"_s, { { u"numFmtId"_s, u"164"_s }, { u"formatCode"_s, u"General"_s } }); // the list may not be empty
        for (qsizetype i = 0; i < styles.size(); ++i) {
            const QString code = numberFormat(styles[i]);
            formats << (code.isEmpty() ? 0 : int(165 + i));
            if (!code.isEmpty())
                element(xml, u"numFmt"_s, { { u"numFmtId"_s, QString::number(165 + i) }, { u"formatCode"_s, code } });
        }
        xml.writeEndElement();
        xml.writeStartElement(u"fonts"_s);
        xml.writeAttribute(u"count"_s, count);
        for (const Style &s : styles) {
            xml.writeStartElement(u"font"_s);
            if (s.bold)
                xml.writeEmptyElement(u"b"_s);
            if (s.italic)
                xml.writeEmptyElement(u"i"_s);
            element(xml, u"sz"_s, { { u"val"_s, u"11"_s } });
            if (s.color)
                element(xml, u"color"_s, { { u"rgb"_s, QString::number(s.color, 16).toUpper() } });
            element(xml, u"name"_s, { { u"val"_s, u"Calibri"_s } });
            xml.writeEndElement();
        }
        xml.writeEndElement();
        xml.writeStartElement(u"fills"_s);
        xml.writeAttribute(u"count"_s, QString::number(styles.size() + 2));
        for (const QString &pattern : { u"none"_s, u"gray125"_s }) { // the first two are fixed
            xml.writeStartElement(u"fill"_s);
            element(xml, u"patternFill"_s, { { u"patternType"_s, pattern } });
            xml.writeEndElement();
        }
        for (const Style &s : styles) {
            xml.writeStartElement(u"fill"_s);
            xml.writeStartElement(u"patternFill"_s);
            xml.writeAttribute(u"patternType"_s, s.fill ? u"solid"_s : u"none"_s);
            if (s.fill)
                element(xml, u"fgColor"_s, { { u"rgb"_s, QString::number(s.fill, 16).toUpper() } });
            xml.writeEndElement();
            xml.writeEndElement();
        }
        xml.writeEndElement();
        xml.writeStartElement(u"borders"_s);
        xml.writeAttribute(u"count"_s, u"1"_s);
        xml.writeEmptyElement(u"border"_s);
        xml.writeEndElement();
        xml.writeStartElement(u"cellStyleXfs"_s);
        xml.writeAttribute(u"count"_s, u"1"_s);
        element(xml, u"xf"_s,
            { { u"numFmtId"_s, u"0"_s }, { u"fontId"_s, u"0"_s }, { u"fillId"_s, u"0"_s }, { u"borderId"_s, u"0"_s } });
        xml.writeEndElement();
        xml.writeStartElement(u"cellXfs"_s);
        xml.writeAttribute(u"count"_s, count);
        for (qsizetype i = 0; i < styles.size(); ++i) {
            const Style &s = styles[i];
            xml.writeStartElement(u"xf"_s);
            xml.writeAttribute(u"numFmtId"_s, QString::number(formats[i]));
            xml.writeAttribute(u"fontId"_s, QString::number(i));
            xml.writeAttribute(u"fillId"_s, s.fill ? QString::number(i + 2) : u"0"_s);
            xml.writeAttribute(u"borderId"_s, u"0"_s);
            xml.writeAttribute(u"xfId"_s, u"0"_s);
            for (const QString &use : { u"applyNumberFormat"_s, u"applyFont"_s, u"applyFill"_s, u"applyAlignment"_s })
                xml.writeAttribute(use, u"1"_s);
            if (s.align)
                element(xml, u"alignment"_s,
                    { { u"horizontal"_s,
                        s.align == 1       ? u"left"_s
                            : s.align == 2 ? u"center"_s
                                           : u"right"_s } });
            xml.writeEndElement();
        }
        xml.writeEndElement();
    });
}

QByteArray sheetPart(Workbook *book, int index)
{
    return document(u"worksheet"_s, Main, [&](QXmlStreamWriter &xml) {
        const Sheet &sheet = book->contents()[index];
        if (!sheet.widths.isEmpty()) {
            xml.writeStartElement(u"cols"_s);
            for (auto it = sheet.widths.begin(); it != sheet.widths.end(); ++it)
                element(xml, u"col"_s,
                    { { u"min"_s, QString::number(it.key() + 1) }, { u"max"_s, QString::number(it.key() + 1) },
                        { u"width"_s, QString::number((it.value() - 5) / 7) }, { u"customWidth"_s, u"1"_s } });
            xml.writeEndElement();
        }
        std::vector<quint64> keys; // the file wants rows first
        keys.reserve(sheet.cells.size());
        for (const auto &[key, cell] : sheet.cells)
            keys.push_back(cellKey(rowOf(key), columnOf(key)));
        std::ranges::sort(keys);
        xml.writeStartElement(u"sheetData"_s);
        int row = -1;
        for (const quint64 key : keys) {
            const int c = rowOf(key), r = columnOf(key);
            if (r != row) {
                if (row >= 0)
                    xml.writeEndElement();
                row = r;
                xml.writeStartElement(u"row"_s);
                xml.writeAttribute(u"r"_s, QString::number(r + 1));
            }
            const Value v = book->valueOf(index, c, r); // the last result, for programs that only read
            const Cell &cell = sheet.cells.at(cellKey(c, r));
            xml.writeStartElement(u"c"_s);
            xml.writeAttribute(u"r"_s, Formulas::columnName(c) + QString::number(r + 1));
            if (cell.style)
                xml.writeAttribute(u"s"_s, QString::number(cell.style));
            const bool formula = !cell.formula.isEmpty();
            if (v.type == Value::Text)
                xml.writeAttribute(u"t"_s, formula ? u"str"_s : u"inlineStr"_s);
            else if (v.type == Value::Bool || v.isError())
                xml.writeAttribute(u"t"_s, v.isError() ? u"e"_s : u"b"_s);
            if (formula)
                xml.writeTextElement(u"f"_s, clean(cell.formula.mid(1)).replace(u';', u','));
            if (v.type == Value::Text && !formula) {
                xml.writeStartElement(u"is"_s);
                xml.writeStartElement(u"t"_s);
                xml.writeAttribute(u"xml:space"_s, u"preserve"_s);
                xml.writeCharacters(clean(v.text));
                xml.writeEndElement();
                xml.writeEndElement();
            } else if (v.type != Value::Empty) {
                // Excel does not know #CYCLE!
                xml.writeTextElement(u"v"_s,
                    v.type == Value::Number     ? QString::number(v.number, 'g', 17)
                        : v.type == Value::Bool ? QString::number(int(v.number))
                        : v.text == u"#CYCLE!"  ? u"#REF!"_s
                                                : clean(v.text));
            }
            xml.writeEndElement();
        }
        if (row >= 0)
            xml.writeEndElement();
        xml.writeEndElement();
    });
}
}

bool XlsxIo::load(const QString &path, Workbook *book, QStringList *losses, QString *error)
{
    const auto fail = [&](const QString &text) {
        *error = text;
        return false;
    };
    const QString damaged = tr("This spreadsheet is damaged or too large.");
    KZip zip(path);
    if (!zip.open(QIODevice::ReadOnly) || !zip.directory())
        return fail(damaged);
    const KArchiveDirectory *root = zip.directory();
    QByteArray bytes;
    if (!readEntry(root, u"xl/workbook.xml"_s, &bytes))
        return fail(tr("This file is not an Excel spreadsheet (.xlsx)."));
    QList<std::pair<QString, QString>> sheets; // name and link
    bool since1904 = false, names = false;
    QXmlStreamReader xml(bytes);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == "sheet"_L1)
            sheets << std::pair { xml.attributes().value("name"_L1).toString(),
                xml.attributes().value(Links, "id"_L1).toString() };
        else if (xml.name() == "workbookPr"_L1)
            since1904 = xml.attributes().value("date1904"_L1) == "1"_L1 || xml.attributes().value("date1904"_L1) == "true"_L1;
        else if (xml.name() == "definedName"_L1)
            names = true;
    }
    if (xml.hasError() || sheets.isEmpty())
        return fail(damaged);
    QHash<QString, QString> targets;
    if (readEntry(root, u"xl/_rels/workbook.xml.rels"_s, &bytes)) {
        QXmlStreamReader links(bytes);
        while (!links.atEnd()) {
            links.readNext();
            if (links.isStartElement() && links.name() == "Relationship"_L1)
                targets[links.attributes().value("Id"_L1).toString()] = links.attributes().value("Target"_L1).toString();
        }
    }
    bool borders = false;
    const QList<int> styles = readStyles(root, book, &borders);
    const QStringList strings = readStrings(root);
    Seen seen;
    QList<Sheet> result;
    bool others = false;
    for (const auto &[name, id] : sheets) {
        const QString target = targets.value(id);
        if (!target.contains(u"worksheets/"_s)) { // a page with nothing but a chart
            others = true;
            continue;
        }
        Sheet sheet { name, {}, {} };
        if (!readEntry(root, target.startsWith(u'/') ? target : u"xl/"_s + target, &bytes)
            || !readSheet(bytes, strings, styles, since1904, book, &sheet, &seen))
            return fail(damaged);
        result << sheet;
    }
    if (result.isEmpty())
        return fail(damaged);
    book->contents() = result;
    const std::pair<bool, QString> kinds[] = { { seen.merged, tr("merged cells") },
        { seen.pictures || others, tr("charts and pictures") }, { seen.notes, tr("notes") },
        { seen.rules, tr("rules, filters and tables") }, { seen.arrays, tr("array formulas (their results stay)") },
        { borders, tr("cell borders") }, { names, tr("named ranges") }, { seen.hidden, tr("hidden rows and columns") } };
    for (const auto &[is, text] : kinds)
        if (is)
            *losses << text;
    return true;
}

bool XlsxIo::save(const QString &path, Workbook *book, QString *error)
{
    const int count = int(book->contents().size());
    KZip zip(path); // writes through QSaveFile, the old file survives a failure
    bool ok = zip.open(QIODevice::WriteOnly);
    const auto add = [&](const QString &name, const QByteArray &data) { ok = ok && zip.writeFile(name, data); };
    const auto sheetFile = [](int i) { return u"worksheets/sheet%1.xml"_s.arg(i + 1); };
    if (ok) {
        add(u"[Content_Types].xml"_s,
            document(u"Types"_s, u"http://schemas.openxmlformats.org/package/2006/content-types"_s, [&](QXmlStreamWriter &xml) {
                const QString base = u"application/vnd.openxmlformats-officedocument.spreadsheetml."_s;
                element(xml, u"Default"_s,
                    { { u"Extension"_s, u"rels"_s },
                        { u"ContentType"_s, u"application/vnd.openxmlformats-package.relationships+xml"_s } });
                element(xml, u"Default"_s, { { u"Extension"_s, u"xml"_s }, { u"ContentType"_s, u"application/xml"_s } });
                element(xml, u"Override"_s,
                    { { u"PartName"_s, u"/xl/workbook.xml"_s }, { u"ContentType"_s, base + u"sheet.main+xml"_s } });
                element(
                    xml, u"Override"_s, { { u"PartName"_s, u"/xl/styles.xml"_s }, { u"ContentType"_s, base + u"styles+xml"_s } });
                for (int i = 0; i < count; ++i)
                    element(xml, u"Override"_s,
                        { { u"PartName"_s, u"/xl/"_s + sheetFile(i) }, { u"ContentType"_s, base + u"worksheet+xml"_s } });
            }));
        add(u"_rels/.rels"_s, document(u"Relationships"_s, Package, [&](QXmlStreamWriter &xml) {
            element(xml, u"Relationship"_s,
                { { u"Id"_s, u"rId1"_s }, { u"Type"_s, Links + u"/officeDocument"_s }, { u"Target"_s, u"xl/workbook.xml"_s } });
        }));
        add(u"xl/_rels/workbook.xml.rels"_s, document(u"Relationships"_s, Package, [&](QXmlStreamWriter &xml) {
            for (int i = 0; i < count; ++i)
                element(xml, u"Relationship"_s,
                    { { u"Id"_s, u"rId%1"_s.arg(i + 1) }, { u"Type"_s, Links + u"/worksheet"_s },
                        { u"Target"_s, sheetFile(i) } });
            element(xml, u"Relationship"_s,
                { { u"Id"_s, u"rId%1"_s.arg(count + 1) }, { u"Type"_s, Links + u"/styles"_s },
                    { u"Target"_s, u"styles.xml"_s } });
        }));
        add(u"xl/workbook.xml"_s, document(u"workbook"_s, Main, [&](QXmlStreamWriter &xml) {
            xml.writeNamespace(Links, u"r"_s);
            xml.writeStartElement(u"sheets"_s);
            for (int i = 0; i < count; ++i)
                element(xml, u"sheet"_s,
                    { { u"name"_s, clean(book->contents()[i].name) }, { u"sheetId"_s, QString::number(i + 1) },
                        { u"r:id"_s, u"rId%1"_s.arg(i + 1) } });
            xml.writeEndElement();
        }));
        add(u"xl/styles.xml"_s, stylesPart(book->styles));
        for (int i = 0; i < count; ++i)
            add(u"xl/"_s + sheetFile(i), sheetPart(book, i));
        ok = zip.close() && ok;
    }
    if (!ok)
        *error = tr("The spreadsheet could not be saved. Is the disk full or the folder read-only?");
    return ok;
}
