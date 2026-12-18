#include "docxio.h"

#include <KArchiveDirectory>
#include <KArchiveFile>
#include <KZip>

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFont>
#include <QImage>
#include <QImageReader>
#include <QMap>
#include <QPixmap>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>
#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr qint64 EntryLimit = 64LL * 1024 * 1024;
constexpr int XmlDepthLimit = 256;
constexpr qreal TwipsPerPixel = 15; // 1440 twips against 96 pixels an inch
constexpr qreal EmuPerPixel = 9525;
const QString WordNs = u"http://schemas.openxmlformats.org/wordprocessingml/2006/main"_s;
const QString RelNs = u"http://schemas.openxmlformats.org/officeDocument/2006/relationships"_s;
const QString PackageRelNs = u"http://schemas.openxmlformats.org/package/2006/relationships"_s;
const QString DrawingNs = u"http://schemas.openxmlformats.org/drawingml/2006/"_s;

QString tr(const char *text) { return QCoreApplication::translate("DocxIo", text); }

// ---------------------------------------------------------------- reading

struct Style {
    QString basedOn, name, numId;
    int level = 0;
    QTextCharFormat character;
    QTextBlockFormat paragraph;
};
struct Context {
    QTextDocument *doc = nullptr;
    const KArchiveDirectory *root = nullptr;
    QMap<QString, QString> targets; // relationship id -> target
    QMap<QString, Style> styles;
    QString defaultStyle;
    QTextCharFormat characterDefaults;
    QTextBlockFormat paragraphDefaults;
    QMap<QString, QMap<int, QTextListFormat::Style>> numbering; // numId -> level -> marker
    QMap<QString, QTextList *> lists;
    QString error;
};

bool is(const QXmlStreamReader &xml, QLatin1StringView name) { return xml.name() == name; }

QString attr(const QXmlStreamReader &xml, QLatin1StringView name)
{
    const auto attributes = xml.attributes();
    for (const auto &a : attributes)
        if (a.name() == name)
            return a.value().toString();
    return {};
}

// <w:b/> means on, <w:b w:val="0"/> means off
bool isOn(const QXmlStreamReader &xml)
{
    const QString v = attr(xml, "val"_L1);
    return v != u"0" && v != u"false" && v != u"off" && v != u"none";
}

// Reads one file out of the package. The size in the zip header is not trusted.
bool readEntry(const KArchiveDirectory *root, const QString &name, QByteArray *bytes)
{
    const auto *entry = root->entry(name);
    if (!entry || !entry->isFile())
        return false;
    const std::unique_ptr<QIODevice> device(static_cast<const KArchiveFile *>(entry)->createDevice());
    if (!device || (!device->isOpen() && !device->open(QIODevice::ReadOnly)))
        return false;
    *bytes = device->read(EntryLimit + 1);
    return !bytes->isEmpty() && bytes->size() <= EntryLimit;
}

// Everything below may recurse or skip freely once the XML is known to be sound.
bool isSound(const QByteArray &data)
{
    QXmlStreamReader xml(data);
    for (int depth = 0; !xml.atEnd();) {
        xml.readNext();
        if (xml.isStartElement() && ++depth > XmlDepthLimit)
            return false;
        if (xml.isEndElement())
            --depth;
    }
    return !xml.hasError();
}

// Loads an optional part and steps into its root element
bool openPart(Context &ctx, const QString &name, QByteArray *data, QXmlStreamReader *xml)
{
    if (!readEntry(ctx.root, name, data))
        return false;
    if (!isSound(*data)) {
        ctx.error = tr("The Word document is damaged (%1).").arg(name);
        return false;
    }
    xml->addData(*data);
    return xml->readNextStartElement();
}

void readRunProperties(QXmlStreamReader &xml, QTextCharFormat *f, QString *styleId = nullptr)
{
    static const QMap<QString, QString> highlights{
        {u"yellow"_s, u"#FFFF00"_s}, {u"green"_s, u"#00FF00"_s}, {u"cyan"_s, u"#00FFFF"_s}, {u"magenta"_s, u"#FF00FF"_s},
        {u"red"_s, u"#FF0000"_s}, {u"blue"_s, u"#0000FF"_s}, {u"darkYellow"_s, u"#808000"_s}, {u"darkGreen"_s, u"#008000"_s},
        {u"darkCyan"_s, u"#008080"_s}, {u"darkRed"_s, u"#800000"_s}, {u"darkBlue"_s, u"#000080"_s}, {u"darkMagenta"_s, u"#800080"_s},
        {u"lightGray"_s, u"#C0C0C0"_s}, {u"darkGray"_s, u"#808080"_s}, {u"black"_s, u"#000000"_s}, {u"white"_s, u"#FFFFFF"_s}};
    const auto color = [](const QString &hex) { return hex.size() == 6 ? QColor(u'#' + hex) : QColor(); }; // not "auto"
    while (xml.readNextStartElement()) {
        const QString value = attr(xml, "val"_L1);
        if (is(xml, "rStyle"_L1)) {
            if (styleId)
                *styleId = value;
        } else if (is(xml, "b"_L1)) {
            f->setFontWeight(isOn(xml) ? QFont::Bold : QFont::Normal);
        } else if (is(xml, "i"_L1)) {
            f->setFontItalic(isOn(xml));
        } else if (is(xml, "u"_L1)) {
            f->setFontUnderline(isOn(xml));
        } else if (is(xml, "strike"_L1) || is(xml, "dstrike"_L1)) {
            f->setFontStrikeOut(isOn(xml));
        } else if (is(xml, "rFonts"_L1)) {
            QString family = attr(xml, "ascii"_L1);
            if (family.isEmpty())
                family = attr(xml, "hAnsi"_L1);
            if (!family.isEmpty())
                f->setFontFamilies({family});
        } else if (is(xml, "sz"_L1)) {
            if (const qreal halfPoints = value.toDouble(); halfPoints > 0)
                f->setFontPointSize(std::min(halfPoints / 2, 500.0));
        } else if (is(xml, "color"_L1)) {
            if (const QColor c = color(value); c.isValid())
                f->setForeground(c);
        } else if (is(xml, "highlight"_L1)) {
            if (highlights.contains(value))
                f->setBackground(QColor(highlights[value]));
        } else if (is(xml, "shd"_L1)) {
            if (const QColor c = color(attr(xml, "fill"_L1)); c.isValid())
                f->setBackground(c);
        } else if (is(xml, "vertAlign"_L1)) {
            f->setVerticalAlignment(value == u"superscript" ? QTextCharFormat::AlignSuperScript
                                    : value == u"subscript" ? QTextCharFormat::AlignSubScript : QTextCharFormat::AlignNormal);
        }
        xml.skipCurrentElement();
    }
}

void readParagraphProperties(QXmlStreamReader &xml, QTextBlockFormat *f, QString *styleId, QString *numId, int *level)
{
    while (xml.readNextStartElement()) {
        const QString value = attr(xml, "val"_L1);
        const auto pixels = [&xml](QLatin1StringView name, qreal *result) {
            bool ok = false;
            *result = std::clamp(attr(xml, name).toDouble(&ok) / TwipsPerPixel, -2000.0, 2000.0);
            return ok;
        };
        qreal px = 0;
        if (is(xml, "numPr"_L1)) {
            while (xml.readNextStartElement()) {
                if (is(xml, "numId"_L1))
                    *numId = attr(xml, "val"_L1);
                else if (is(xml, "ilvl"_L1))
                    *level = std::clamp(attr(xml, "val"_L1).toInt(), 0, 8);
                xml.skipCurrentElement();
            }
            continue; // the loop has already left numPr
        }
        if (is(xml, "pStyle"_L1)) {
            if (styleId)
                *styleId = value;
        } else if (is(xml, "jc"_L1)) {
            f->setAlignment(value == u"center" ? Qt::AlignHCenter : value == u"right" || value == u"end" ? Qt::AlignRight
                            : value == u"both" || value == u"distribute" ? Qt::AlignJustify : Qt::AlignLeft);
        } else if (is(xml, "ind"_L1)) {
            if (pixels("left"_L1, &px) || pixels("start"_L1, &px))
                f->setLeftMargin(px);
            if (pixels("right"_L1, &px) || pixels("end"_L1, &px))
                f->setRightMargin(px);
            if (pixels("firstLine"_L1, &px))
                f->setTextIndent(px);
            else if (pixels("hanging"_L1, &px))
                f->setTextIndent(-px);
        } else if (is(xml, "spacing"_L1)) {
            if (pixels("before"_L1, &px))
                f->setTopMargin(px);
            if (pixels("after"_L1, &px))
                f->setBottomMargin(px);
            const QString rule = attr(xml, "lineRule"_L1);
            if (const qreal line = attr(xml, "line"_L1).toDouble(); line > 0) {
                if (rule == u"exact" || rule == u"atLeast")
                    f->setLineHeight(line / TwipsPerPixel, rule == u"exact" ? QTextBlockFormat::FixedHeight : QTextBlockFormat::MinimumHeight);
                else
                    f->setLineHeight(line / 2.4, QTextBlockFormat::ProportionalHeight);
            }
        }
        xml.skipCurrentElement();
    }
}

void readRelationships(Context &ctx)
{
    QByteArray data;
    QXmlStreamReader xml;
    if (!openPart(ctx, u"word/_rels/document.xml.rels"_s, &data, &xml))
        return;
    while (xml.readNextStartElement()) {
        ctx.targets[attr(xml, "Id"_L1)] = attr(xml, "Target"_L1);
        xml.skipCurrentElement();
    }
}

void readStyles(Context &ctx)
{
    QByteArray data;
    QXmlStreamReader xml;
    if (!openPart(ctx, u"word/styles.xml"_s, &data, &xml))
        return;
    QMap<QString, Style> raw;
    while (xml.readNextStartElement()) {
        if (is(xml, "docDefaults"_L1)) {
            while (xml.readNextStartElement()) { // rPrDefault, pPrDefault
                while (xml.readNextStartElement()) {
                    Style unused;
                    if (is(xml, "rPr"_L1))
                        readRunProperties(xml, &ctx.characterDefaults);
                    else if (is(xml, "pPr"_L1))
                        readParagraphProperties(xml, &ctx.paragraphDefaults, nullptr, &unused.numId, &unused.level);
                    else
                        xml.skipCurrentElement();
                }
            }
        } else if (is(xml, "style"_L1)) {
            const QString id = attr(xml, "styleId"_L1);
            if (attr(xml, "type"_L1) == u"paragraph" && attr(xml, "default"_L1) == u"1")
                ctx.defaultStyle = id;
            Style s;
            while (xml.readNextStartElement()) {
                if (is(xml, "rPr"_L1)) {
                    readRunProperties(xml, &s.character);
                } else if (is(xml, "pPr"_L1)) {
                    readParagraphProperties(xml, &s.paragraph, nullptr, &s.numId, &s.level);
                } else {
                    if (is(xml, "name"_L1))
                        s.name = attr(xml, "val"_L1).toLower();
                    else if (is(xml, "basedOn"_L1))
                        s.basedOn = attr(xml, "val"_L1);
                    xml.skipCurrentElement();
                }
            }
            raw[id] = s;
        } else {
            xml.skipCurrentElement();
        }
    }
    const std::function<Style(const QString &, int)> resolve = [&](const QString &id, int depth) {
        Style s = raw.value(id);
        if (s.basedOn.isEmpty() || depth > 16 || !raw.contains(s.basedOn))
            return s;
        const Style base = resolve(s.basedOn, depth + 1);
        QTextCharFormat character = base.character;
        character.merge(s.character);
        s.character = character;
        QTextBlockFormat paragraph = base.paragraph;
        paragraph.merge(s.paragraph);
        s.paragraph = paragraph;
        if (s.numId.isEmpty()) {
            s.numId = base.numId;
            s.level = base.level;
        }
        return s;
    };
    for (auto it = raw.cbegin(); it != raw.cend(); ++it)
        ctx.styles[it.key()] = resolve(it.key(), 0);
}

void readNumbering(Context &ctx)
{
    static const QMap<QString, QTextListFormat::Style> markers{
        {u"bullet"_s, QTextListFormat::ListDisc}, {u"lowerLetter"_s, QTextListFormat::ListLowerAlpha}, {u"upperLetter"_s, QTextListFormat::ListUpperAlpha},
        {u"lowerRoman"_s, QTextListFormat::ListLowerRoman}, {u"upperRoman"_s, QTextListFormat::ListUpperRoman}};
    QByteArray data;
    QXmlStreamReader xml;
    if (!openPart(ctx, u"word/numbering.xml"_s, &data, &xml))
        return;
    QMap<QString, QMap<int, QTextListFormat::Style>> abstracts;
    while (xml.readNextStartElement()) {
        if (is(xml, "abstractNum"_L1)) {
            auto &levels = abstracts[attr(xml, "abstractNumId"_L1)];
            while (xml.readNextStartElement()) {
                if (!is(xml, "lvl"_L1)) {
                    xml.skipCurrentElement();
                    continue;
                }
                const int level = attr(xml, "ilvl"_L1).toInt();
                while (xml.readNextStartElement()) {
                    if (is(xml, "numFmt"_L1))
                        levels[level] = markers.value(attr(xml, "val"_L1), QTextListFormat::ListDecimal);
                    xml.skipCurrentElement();
                }
            }
        } else if (is(xml, "num"_L1)) {
            const QString id = attr(xml, "numId"_L1);
            while (xml.readNextStartElement()) {
                if (is(xml, "abstractNumId"_L1))
                    ctx.numbering[id] = abstracts.value(attr(xml, "val"_L1));
                xml.skipCurrentElement();
            }
        } else {
            xml.skipCurrentElement();
        }
    }
}

void readImage(Context &ctx, QXmlStreamReader &xml, QTextCursor &cursor)
{
    QString id;
    QSizeF size;
    for (int depth = 1; depth > 0 && !xml.atEnd();) {
        xml.readNext();
        if (xml.isEndElement())
            --depth;
        if (!xml.isStartElement())
            continue;
        ++depth;
        if (is(xml, "blip"_L1))
            id = attr(xml, "embed"_L1);
        else if (is(xml, "extent"_L1))
            size = QSizeF(attr(xml, "cx"_L1).toDouble(), attr(xml, "cy"_L1).toDouble()) / EmuPerPixel;
    }
    const QString target = ctx.targets.value(id);
    QByteArray bytes;
    if (id.isEmpty() || !readEntry(ctx.root, QDir::cleanPath(target.startsWith(u'/') ? target.mid(1) : u"word/"_s + target), &bytes))
        return; // linked or missing picture: the text is still worth opening
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer); // refuses pictures above 256 MB on its own
    const QImage image = reader.read();
    if (image.isNull())
        return;
    const QUrl url(u"docx-image:/"_s + target.section(u'/', -1));
    ctx.doc->addResource(QTextDocument::ImageResource, url, image);
    QTextImageFormat f;
    f.setName(url.toString());
    const bool sized = size.width() >= 1 && size.height() >= 1 && size.width() < 5000 && size.height() < 5000;
    f.setWidth(sized ? size.width() : image.width());
    f.setHeight(sized ? size.height() : image.height());
    cursor.insertImage(f);
}

// Reads the runs inside a paragraph, a hyperlink, a tracked insertion or a content control
void readRuns(Context &ctx, QXmlStreamReader &xml, QTextCursor &cursor, const QTextCharFormat &base)
{
    while (xml.readNextStartElement()) {
        if (is(xml, "r"_L1)) {
            QTextCharFormat format = base;
            while (xml.readNextStartElement()) {
                if (is(xml, "rPr"_L1)) {
                    QTextCharFormat direct;
                    QString styleId;
                    readRunProperties(xml, &direct, &styleId);
                    format.merge(ctx.styles.value(styleId).character);
                    format.merge(direct);
                } else if (is(xml, "t"_L1)) {
                    cursor.insertText(xml.readElementText(QXmlStreamReader::SkipChildElements).replace(u'\n', u' '), format);
                } else if (is(xml, "tab"_L1)) {
                    cursor.insertText(u"\t"_s, format);
                    xml.skipCurrentElement();
                } else if (is(xml, "br"_L1) || is(xml, "cr"_L1)) {
                    cursor.insertText(QString(QChar::LineSeparator), format);
                    xml.skipCurrentElement();
                } else if (is(xml, "noBreakHyphen"_L1)) {
                    cursor.insertText(QString(QChar(0x2011)), format);
                    xml.skipCurrentElement();
                } else if (is(xml, "drawing"_L1)) {
                    readImage(ctx, xml, cursor);
                } else if (is(xml, "instrText"_L1) || is(xml, "delText"_L1) || is(xml, "AlternateContent"_L1) || is(xml, "pict"_L1)) {
                    xml.skipCurrentElement(); // field codes, deleted text, drawn shapes
                } else {
                    const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
                    if (!text.isEmpty())
                        cursor.insertText(text, format);
                }
            }
        } else if (is(xml, "hyperlink"_L1)) {
            QTextCharFormat link = base;
            const QString target = ctx.targets.value(attr(xml, "id"_L1));
            if (!target.isEmpty()) {
                link.setAnchor(true);
                link.setAnchorHref(target);
            }
            readRuns(ctx, xml, cursor, link);
        } else if (is(xml, "ins"_L1) || is(xml, "moveTo"_L1) || is(xml, "smartTag"_L1) || is(xml, "fldSimple"_L1)
                   || is(xml, "sdt"_L1) || is(xml, "sdtContent"_L1)) {
            readRuns(ctx, xml, cursor, base);
        } else {
            xml.skipCurrentElement(); // deletions, bookmarks, comments, proofing marks
        }
    }
}

void readParagraph(Context &ctx, QXmlStreamReader &xml, QTextCursor &cursor)
{
    QString styleId = ctx.defaultStyle, numId;
    int level = -1;
    QTextBlockFormat direct;
    // pPr is always the first child, so peek at it before any run is read
    const auto begin = [&] {
        const Style style = ctx.styles.value(styleId);
        QTextBlockFormat block = ctx.paragraphDefaults;
        block.merge(style.paragraph);
        block.merge(direct);
        static const QString heading = u"heading "_s; // the name is English in every language, the id is not
        if (style.name.startsWith(heading) && style.name.mid(heading.size()).toInt() > 0)
            block.setHeadingLevel(std::min(style.name.mid(heading.size()).toInt(), 6));
        if (numId.isEmpty())
            numId = style.numId;
        if (level < 0)
            level = style.level;
        const bool listed = ctx.numbering.contains(numId); // "0" switches a list off
        if (listed) { // the list itself indents
            block.setLeftMargin(0);
            block.setTextIndent(0);
        }
        QTextCharFormat character = ctx.characterDefaults;
        character.merge(style.character);
        cursor.setBlockFormat(block);
        cursor.setBlockCharFormat(character);
        if (listed) {
            const QString key = numId + u':' + QString::number(level);
            if (QTextList *list = ctx.lists.value(key)) {
                list->add(cursor.block());
            } else {
                QTextListFormat format;
                format.setStyle(ctx.numbering[numId].value(level, QTextListFormat::ListDecimal));
                format.setIndent(level + 1);
                ctx.lists[key] = cursor.createList(format);
            }
        }
        return character;
    };

    // Split the element: properties first, then everything else goes through readRuns
    if (xml.readNextStartElement()) {
        if (is(xml, "pPr"_L1)) {
            readParagraphProperties(xml, &direct, &styleId, &numId, &level);
            readRuns(ctx, xml, cursor, begin());
        } else {
            // no pPr: the first child is already content, hand it over through a one-element reader
            const QTextCharFormat character = begin();
            QByteArray first;
            QXmlStreamWriter copy(&first);
            copy.writeStartElement(u"p"_s);
            copy.writeNamespace(WordNs, u"w"_s);
            for (int depth = 0;;) {
                copy.writeCurrentToken(xml);
                if (xml.isStartElement())
                    ++depth;
                if (xml.isEndElement() && --depth == 0)
                    break;
                xml.readNext();
            }
            copy.writeEndElement();
            QXmlStreamReader child(first);
            child.readNextStartElement();
            readRuns(ctx, child, cursor, character);
            readRuns(ctx, xml, cursor, character);
        }
    } else {
        begin();
    }
}

void readBlocks(Context &ctx, QXmlStreamReader &xml, QTextCursor &cursor, bool *fresh);

void readTable(Context &ctx, QXmlStreamReader &xml, QTextCursor &cursor)
{
    QTextTableFormat format;
    format.setCellPadding(6);
    format.setCellSpacing(0);
    format.setBorder(1);
    format.setBorderCollapse(true);
    format.setBorderBrush(QColor(0xB8, 0xBE, 0xC9));
    QTextTable *table = cursor.insertTable(1, 1, format);
    int row = -1;
    const std::function<void()> rows = [&] {
        while (xml.readNextStartElement()) {
            if (!is(xml, "tr"_L1)) {
                if (is(xml, "sdt"_L1) || is(xml, "sdtContent"_L1))
                    rows();
                else
                    xml.skipCurrentElement();
                continue;
            }
            if (++row >= table->rows())
                table->appendRows(1);
            int column = 0;
            while (xml.readNextStartElement()) {
                if (!is(xml, "tc"_L1) || column >= 63) {
                    xml.skipCurrentElement();
                    continue;
                }
                if (column >= table->columns())
                    table->appendColumns(1);
                QTextCursor cell = table->cellAt(row, column).firstCursorPosition();
                bool fresh = true;
                readBlocks(ctx, xml, cell, &fresh);
                ++column;
            }
        }
    };
    rows();
    cursor = table->lastCursorPosition();
    cursor.movePosition(QTextCursor::NextBlock); // a table is always followed by a block
}

// Body, table cell or content control. fresh: the cursor stands in a block nobody has used yet.
void readBlocks(Context &ctx, QXmlStreamReader &xml, QTextCursor &cursor, bool *fresh)
{
    while (xml.readNextStartElement()) {
        if (is(xml, "p"_L1)) {
            if (!*fresh)
                cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
            readParagraph(ctx, xml, cursor);
            *fresh = false;
        } else if (is(xml, "tbl"_L1)) {
            readTable(ctx, xml, cursor);
            *fresh = true;
        } else if (is(xml, "sdt"_L1) || is(xml, "sdtContent"_L1) || is(xml, "ins"_L1) || is(xml, "customXml"_L1)) {
            readBlocks(ctx, xml, cursor, fresh);
        } else {
            xml.skipCurrentElement();
        }
    }
}

// ---------------------------------------------------------------- writing

struct Part { QString name; QByteArray data; };
struct Relationship { QString type, target; bool external = false; };

class Writer
{
public:
    explicit Writer(const QTextDocument *doc) : m_doc(doc), m_xml(&m_body) {}

    QList<Part> parts()
    {
        m_relationships = {{u"styles"_s, u"styles.xml"_s}, {u"numbering"_s, u"numbering.xml"_s}};
        const QByteArray document = documentXml();
        return QList<Part>{{u"[Content_Types].xml"_s, contentTypes()}, {u"_rels/.rels"_s, relationships({{u"officeDocument"_s, u"word/document.xml"_s}})},
                           {u"word/document.xml"_s, document}, {u"word/styles.xml"_s, styles()}, {u"word/numbering.xml"_s, numbering()},
                           {u"word/_rels/document.xml.rels"_s, relationships(m_relationships)}} + m_media;
    }

private:
    using Attributes = std::initializer_list<std::pair<QString, QString>>;
    static void empty(QXmlStreamWriter &w, const QString &name, Attributes attributes = {})
    {
        w.writeEmptyElement(name);
        for (const auto &[key, value] : attributes)
            w.writeAttribute(key, value);
    }
    static void open(QXmlStreamWriter &w, const QString &name, Attributes attributes = {})
    {
        w.writeStartElement(name);
        for (const auto &[key, value] : attributes)
            w.writeAttribute(key, value);
    }
    static void value(QXmlStreamWriter &w, const QString &name, const QString &v) { empty(w, name, {{u"w:val"_s, v}}); }
    static QString twips(qreal px) { return QString::number(qRound(px * TwipsPerPixel)); }
    static QString hex(const QBrush &brush) { return brush.color().name().mid(1).toUpper(); }

    QString relate(const Relationship &r)
    {
        m_relationships << r;
        return u"rId"_s + QString::number(m_relationships.size());
    }

    QByteArray documentXml()
    {
        m_xml.writeStartDocument();
        m_xml.writeStartElement(u"w:document"_s);
        m_xml.writeNamespace(WordNs, u"w"_s);
        m_xml.writeNamespace(RelNs, u"r"_s);
        m_xml.writeNamespace(DrawingNs + u"wordprocessingDrawing"_s, u"wp"_s);
        m_xml.writeNamespace(DrawingNs + u"main"_s, u"a"_s);
        m_xml.writeNamespace(DrawingNs + u"picture"_s, u"pic"_s);
        m_xml.writeStartElement(u"w:body"_s);
        frame(m_doc->rootFrame());
        open(m_xml, u"w:sectPr"_s); // A4 with 2.5 cm margins, as Writer shows it
        empty(m_xml, u"w:pgSz"_s, {{u"w:w"_s, u"11906"_s}, {u"w:h"_s, u"16838"_s}});
        empty(m_xml, u"w:pgMar"_s, {{u"w:top"_s, u"1417"_s}, {u"w:right"_s, u"1417"_s}, {u"w:bottom"_s, u"1417"_s}, {u"w:left"_s, u"1417"_s},
                                    {u"w:header"_s, u"708"_s}, {u"w:footer"_s, u"708"_s}, {u"w:gutter"_s, u"0"_s}});
        m_xml.writeEndDocument(); // closes everything that is open
        return m_body;
    }

    void frame(QTextFrame *f)
    {
        for (auto it = f->begin(); !it.atEnd(); ++it) {
            if (auto *t = qobject_cast<QTextTable *>(it.currentFrame()))
                table(t);
            else if (it.currentFrame())
                frame(it.currentFrame());
            else if (it.currentBlock().isValid())
                paragraph(it.currentBlock());
        }
    }

    void table(QTextTable *t)
    {
        open(m_xml, u"w:tbl"_s);
        open(m_xml, u"w:tblPr"_s);
        empty(m_xml, u"w:tblW"_s, {{u"w:w"_s, u"0"_s}, {u"w:type"_s, u"auto"_s}});
        open(m_xml, u"w:tblBorders"_s);
        for (const QString &side : {u"top"_s, u"left"_s, u"bottom"_s, u"right"_s, u"insideH"_s, u"insideV"_s})
            empty(m_xml, u"w:"_s + side, {{u"w:val"_s, u"single"_s}, {u"w:sz"_s, u"4"_s}, {u"w:space"_s, u"0"_s}, {u"w:color"_s, u"B8BEC9"_s}});
        m_xml.writeEndElement();
        m_xml.writeEndElement();
        const QString width = QString::number(9072 / std::max(1, t->columns()));
        open(m_xml, u"w:tblGrid"_s);
        for (int c = 0; c < t->columns(); ++c)
            empty(m_xml, u"w:gridCol"_s, {{u"w:w"_s, width}});
        m_xml.writeEndElement();
        for (int r = 0; r < t->rows(); ++r) {
            open(m_xml, u"w:tr"_s);
            for (int c = 0; c < t->columns(); ++c) {
                open(m_xml, u"w:tc"_s);
                open(m_xml, u"w:tcPr"_s);
                empty(m_xml, u"w:tcW"_s, {{u"w:w"_s, width}, {u"w:type"_s, u"dxa"_s}});
                m_xml.writeEndElement();
                // Writer has no merged or nested cells, so plain blocks are enough
                const QTextTableCell cell = t->cellAt(r, c);
                for (QTextBlock b = cell.firstCursorPosition().block(); b.isValid() && b.position() <= cell.lastPosition(); b = b.next())
                    paragraph(b);
                m_xml.writeEndElement();
            }
            m_xml.writeEndElement();
        }
        m_xml.writeEndElement();
    }

    void paragraph(const QTextBlock &block)
    {
        const QTextBlockFormat f = block.blockFormat();
        const QTextCharFormat first = block.begin().atEnd() ? block.charFormat() : block.begin().fragment().charFormat();
        open(m_xml, u"w:p"_s);
        open(m_xml, u"w:pPr"_s); // Word insists on this order of the children
        if (f.headingLevel() > 0)
            value(m_xml, u"w:pStyle"_s, u"Heading"_s + QString::number(std::min(f.headingLevel(), 3)));
        else if (f.leftMargin() > 0 && f.rightMargin() > 0)
            value(m_xml, u"w:pStyle"_s, u"Quote"_s);
        else if (first.fontPointSize() >= 28)
            value(m_xml, u"w:pStyle"_s, u"Title"_s);
        if (QTextList *list = block.textList()) {
            qsizetype index = m_lists.indexOf(list);
            if (index < 0) {
                index = m_lists.size();
                m_lists << list;
            }
            open(m_xml, u"w:numPr"_s);
            value(m_xml, u"w:ilvl"_s, QString::number(std::clamp(list->format().indent() - 1, 0, 8)));
            value(m_xml, u"w:numId"_s, QString::number(index + 1));
            m_xml.writeEndElement();
        }
        empty(m_xml, u"w:spacing"_s, {{u"w:before"_s, twips(std::max(0.0, f.topMargin()))}, {u"w:after"_s, twips(std::max(0.0, f.bottomMargin()))}});
        if (f.lineHeight() > 0 && f.lineHeightType() == QTextBlockFormat::ProportionalHeight) {
            m_xml.writeAttribute(u"w:line"_s, QString::number(qRound(f.lineHeight() * 2.4)));
            m_xml.writeAttribute(u"w:lineRule"_s, u"auto"_s);
        } else if (f.lineHeight() > 0 && (f.lineHeightType() == QTextBlockFormat::FixedHeight || f.lineHeightType() == QTextBlockFormat::MinimumHeight)) {
            m_xml.writeAttribute(u"w:line"_s, twips(f.lineHeight()));
            m_xml.writeAttribute(u"w:lineRule"_s, f.lineHeightType() == QTextBlockFormat::FixedHeight ? u"exact"_s : u"atLeast"_s);
        }
        const qreal left = f.leftMargin() + (block.textList() ? 0 : f.indent() * m_doc->indentWidth());
        if (!block.textList() && (left != 0 || f.rightMargin() != 0 || f.textIndent() != 0)) {
            empty(m_xml, u"w:ind"_s, {{u"w:left"_s, twips(left)}, {u"w:right"_s, twips(f.rightMargin())}});
            m_xml.writeAttribute(f.textIndent() < 0 ? u"w:hanging"_s : u"w:firstLine"_s, twips(std::abs(f.textIndent())));
        }
        if (f.alignment() & (Qt::AlignHCenter | Qt::AlignRight | Qt::AlignJustify))
            value(m_xml, u"w:jc"_s, f.alignment() & Qt::AlignHCenter ? u"center"_s : f.alignment() & Qt::AlignRight ? u"right"_s : u"both"_s);
        m_xml.writeEndElement();
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (fragment.charFormat().isImageFormat())
                image(fragment.charFormat().toImageFormat());
            else
                run(fragment.text(), fragment.charFormat());
        }
        m_xml.writeEndElement();
    }

    void run(const QString &text, const QTextCharFormat &f)
    {
        const bool link = f.isAnchor() && !f.anchorHref().isEmpty();
        if (link)
            open(m_xml, u"w:hyperlink"_s, {{u"r:id"_s, relate({u"hyperlink"_s, f.anchorHref(), true})}});
        open(m_xml, u"w:r"_s);
        open(m_xml, u"w:rPr"_s); // again in Word's order
        if (const QString family = f.fontFamilies().toStringList().value(0); !family.isEmpty())
            empty(m_xml, u"w:rFonts"_s, {{u"w:ascii"_s, family}, {u"w:hAnsi"_s, family}, {u"w:cs"_s, family}});
        if (f.hasProperty(QTextFormat::FontWeight))
            value(m_xml, u"w:b"_s, f.fontWeight() >= QFont::DemiBold ? u"1"_s : u"0"_s);
        if (f.hasProperty(QTextFormat::FontItalic))
            value(m_xml, u"w:i"_s, f.fontItalic() ? u"1"_s : u"0"_s);
        if (f.fontStrikeOut())
            empty(m_xml, u"w:strike"_s);
        if (f.foreground().style() != Qt::NoBrush)
            value(m_xml, u"w:color"_s, hex(f.foreground()));
        if (f.fontPointSize() > 0)
            value(m_xml, u"w:sz"_s, QString::number(qRound(f.fontPointSize() * 2)));
        if (f.fontUnderline())
            value(m_xml, u"w:u"_s, u"single"_s);
        if (f.background().style() != Qt::NoBrush)
            empty(m_xml, u"w:shd"_s, {{u"w:val"_s, u"clear"_s}, {u"w:color"_s, u"auto"_s}, {u"w:fill"_s, hex(f.background())}});
        if (f.verticalAlignment() == QTextCharFormat::AlignSuperScript || f.verticalAlignment() == QTextCharFormat::AlignSubScript)
            value(m_xml, u"w:vertAlign"_s, f.verticalAlignment() == QTextCharFormat::AlignSuperScript ? u"superscript"_s : u"subscript"_s);
        m_xml.writeEndElement();
        QString piece;
        const auto flush = [&] {
            if (piece.isEmpty())
                return;
            open(m_xml, u"w:t"_s, {{u"xml:space"_s, u"preserve"_s}});
            m_xml.writeCharacters(piece);
            m_xml.writeEndElement();
            piece.clear();
        };
        for (const QChar ch : text) {
            if (ch == QChar::LineSeparator || ch == u'\n') {
                flush();
                empty(m_xml, u"w:br"_s);
            } else if (ch == u'\t') {
                flush();
                empty(m_xml, u"w:tab"_s);
            } else if (ch >= u' ' && ch != QChar::ObjectReplacementCharacter && ch != QChar(0xFFFE) && ch != QChar(0xFFFF)) {
                piece += ch; // XML has no room for control characters
            }
        }
        flush();
        m_xml.writeEndElement();
        if (link)
            m_xml.writeEndElement();
    }

    void image(const QTextImageFormat &f)
    {
        const QUrl url(f.name());
        const QVariant resource = m_doc->resource(QTextDocument::ImageResource, url);
        QImage picture = resource.typeId() == QMetaType::QPixmap ? resource.value<QPixmap>().toImage() : resource.value<QImage>();
        if (picture.isNull() && resource.typeId() == QMetaType::QByteArray)
            picture.loadFromData(resource.toByteArray());
        if (picture.isNull() && url.isLocalFile())
            picture.load(url.toLocalFile());
        if (picture.isNull())
            return;
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        picture.save(&buffer, "PNG");
        const QString number = QString::number(m_media.size() + 1), file = u"image%1.png"_s.arg(number);
        m_media << Part{u"word/media/"_s + file, bytes};
        const QString cx = QString::number(qRound64((f.width() > 0 ? f.width() : picture.width()) * EmuPerPixel));
        const QString cy = QString::number(qRound64((f.height() > 0 ? f.height() : picture.height()) * EmuPerPixel));
        QXmlStreamWriter &w = m_xml;
        open(w, u"w:r"_s);
        open(w, u"w:drawing"_s);
        open(w, u"wp:inline"_s, {{u"distT"_s, u"0"_s}, {u"distB"_s, u"0"_s}, {u"distL"_s, u"0"_s}, {u"distR"_s, u"0"_s}});
        empty(w, u"wp:extent"_s, {{u"cx"_s, cx}, {u"cy"_s, cy}});
        empty(w, u"wp:docPr"_s, {{u"id"_s, number}, {u"name"_s, file}});
        open(w, u"a:graphic"_s);
        open(w, u"a:graphicData"_s, {{u"uri"_s, DrawingNs + u"picture"_s}});
        open(w, u"pic:pic"_s);
        open(w, u"pic:nvPicPr"_s);
        empty(w, u"pic:cNvPr"_s, {{u"id"_s, number}, {u"name"_s, file}});
        empty(w, u"pic:cNvPicPr"_s);
        w.writeEndElement();
        open(w, u"pic:blipFill"_s);
        empty(w, u"a:blip"_s, {{u"r:embed"_s, relate({u"image"_s, u"media/"_s + file})}});
        open(w, u"a:stretch"_s);
        empty(w, u"a:fillRect"_s);
        w.writeEndElement();
        w.writeEndElement();
        open(w, u"pic:spPr"_s);
        open(w, u"a:xfrm"_s);
        empty(w, u"a:off"_s, {{u"x"_s, u"0"_s}, {u"y"_s, u"0"_s}});
        empty(w, u"a:ext"_s, {{u"cx"_s, cx}, {u"cy"_s, cy}});
        w.writeEndElement();
        open(w, u"a:prstGeom"_s, {{u"prst"_s, u"rect"_s}});
        empty(w, u"a:avLst"_s);
        w.writeEndElement();
        for (int i = 0; i < 7; ++i) // spPr, pic, graphicData, graphic, inline, drawing, r
            w.writeEndElement();
    }

    QByteArray styles() const
    {
        QByteArray out;
        QXmlStreamWriter w(&out);
        w.writeStartDocument();
        w.writeStartElement(u"w:styles"_s);
        w.writeNamespace(WordNs, u"w"_s);
        const QFont font = m_doc->defaultFont();
        open(w, u"w:docDefaults"_s);
        open(w, u"w:rPrDefault"_s);
        open(w, u"w:rPr"_s);
        empty(w, u"w:rFonts"_s, {{u"w:ascii"_s, font.family()}, {u"w:hAnsi"_s, font.family()}, {u"w:cs"_s, font.family()}});
        value(w, u"w:sz"_s, QString::number(qRound((font.pointSizeF() > 0 ? font.pointSizeF() : 11) * 2)));
        for (int i = 0; i < 3; ++i)
            w.writeEndElement();
        const auto style = [&w](const QString &id, const QString &name, int halfPoints, bool bold, bool italic) {
            open(w, u"w:style"_s, {{u"w:type"_s, u"paragraph"_s}, {u"w:styleId"_s, id}});
            if (id == u"Normal")
                w.writeAttribute(u"w:default"_s, u"1"_s);
            value(w, u"w:name"_s, name);
            if (id != u"Normal")
                value(w, u"w:basedOn"_s, u"Normal"_s);
            empty(w, u"w:qFormat"_s);
            if (id.startsWith(u"Heading")) {
                open(w, u"w:pPr"_s);
                value(w, u"w:outlineLvl"_s, QString::number(id.right(1).toInt() - 1));
                w.writeEndElement();
            }
            open(w, u"w:rPr"_s);
            if (bold)
                empty(w, u"w:b"_s);
            if (italic)
                empty(w, u"w:i"_s);
            if (halfPoints)
                value(w, u"w:sz"_s, QString::number(halfPoints));
            w.writeEndElement();
            w.writeEndElement();
        };
        style(u"Normal"_s, u"Normal"_s, 0, false, false);
        style(u"Title"_s, u"Title"_s, 56, true, false);
        style(u"Heading1"_s, u"heading 1"_s, 40, true, false);
        style(u"Heading2"_s, u"heading 2"_s, 32, true, false);
        style(u"Heading3"_s, u"heading 3"_s, 26, true, false);
        style(u"Quote"_s, u"Quote"_s, 0, false, true);
        w.writeEndDocument();
        return out;
    }

    // One definition per list, so a second numbered list starts at 1 again
    QByteArray numbering() const
    {
        static const QMap<int, QString> names{{QTextListFormat::ListDecimal, u"decimal"_s}, {QTextListFormat::ListLowerAlpha, u"lowerLetter"_s},
            {QTextListFormat::ListUpperAlpha, u"upperLetter"_s}, {QTextListFormat::ListLowerRoman, u"lowerRoman"_s}, {QTextListFormat::ListUpperRoman, u"upperRoman"_s}};
        QByteArray out;
        QXmlStreamWriter w(&out);
        w.writeStartDocument();
        w.writeStartElement(u"w:numbering"_s);
        w.writeNamespace(WordNs, u"w"_s);
        for (qsizetype i = 0; i < m_lists.size(); ++i) {
            const QString name = names.value(m_lists[i]->format().style());
            open(w, u"w:abstractNum"_s, {{u"w:abstractNumId"_s, QString::number(i + 1)}});
            for (int level = 0; level < 9; ++level) {
                open(w, u"w:lvl"_s, {{u"w:ilvl"_s, QString::number(level)}});
                value(w, u"w:start"_s, u"1"_s);
                value(w, u"w:numFmt"_s, name.isEmpty() ? u"bullet"_s : name);
                value(w, u"w:lvlText"_s, name.isEmpty() ? u"•"_s : u"%%1."_s.arg(level + 1));
                value(w, u"w:lvlJc"_s, u"left"_s);
                open(w, u"w:pPr"_s);
                empty(w, u"w:ind"_s, {{u"w:left"_s, QString::number(720 * (level + 1))}, {u"w:hanging"_s, u"360"_s}});
                w.writeEndElement();
                w.writeEndElement();
            }
            w.writeEndElement();
        }
        for (qsizetype i = 0; i < m_lists.size(); ++i) {
            open(w, u"w:num"_s, {{u"w:numId"_s, QString::number(i + 1)}});
            value(w, u"w:abstractNumId"_s, QString::number(i + 1));
            w.writeEndElement();
        }
        w.writeEndDocument();
        return out;
    }

    static QByteArray contentTypes()
    {
        QByteArray out;
        QXmlStreamWriter w(&out);
        w.writeStartDocument();
        w.writeStartElement(u"Types"_s);
        w.writeDefaultNamespace(u"http://schemas.openxmlformats.org/package/2006/content-types"_s);
        const auto extension = [&w](const QString &name, const QString &type) { empty(w, u"Default"_s, {{u"Extension"_s, name}, {u"ContentType"_s, type}}); };
        extension(u"rels"_s, u"application/vnd.openxmlformats-package.relationships+xml"_s);
        extension(u"xml"_s, u"application/xml"_s);
        extension(u"png"_s, u"image/png"_s);
        for (const auto &[part, type] : {std::pair(u"document"_s, u"document.main"_s), std::pair(u"styles"_s, u"styles"_s), std::pair(u"numbering"_s, u"numbering"_s)})
            empty(w, u"Override"_s, {{u"PartName"_s, u"/word/%1.xml"_s.arg(part)},
                                     {u"ContentType"_s, u"application/vnd.openxmlformats-officedocument.wordprocessingml.%1+xml"_s.arg(type)}});
        w.writeEndDocument();
        return out;
    }

    static QByteArray relationships(const QList<Relationship> &list)
    {
        QByteArray out;
        QXmlStreamWriter w(&out);
        w.writeStartDocument();
        w.writeStartElement(u"Relationships"_s);
        w.writeDefaultNamespace(PackageRelNs);
        for (qsizetype i = 0; i < list.size(); ++i) {
            empty(w, u"Relationship"_s, {{u"Id"_s, u"rId"_s + QString::number(i + 1)}, {u"Type"_s, RelNs + u'/' + list[i].type}, {u"Target"_s, list[i].target}});
            if (list[i].external)
                w.writeAttribute(u"TargetMode"_s, u"External"_s);
        }
        w.writeEndDocument();
        return out;
    }

    const QTextDocument *m_doc;
    QByteArray m_body;
    QXmlStreamWriter m_xml;
    QList<Relationship> m_relationships;
    QList<Part> m_media;
    QList<QTextList *> m_lists;
};
}

bool DocxIo::load(const QString &path, QTextDocument *document, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    KZip zip(path);
    if (!zip.open(QIODevice::ReadOnly) || !zip.directory())
        return fail(tr("This file is not a readable Word document."));
    QByteArray body;
    if (!readEntry(zip.directory(), u"word/document.xml"_s, &body) || !isSound(body))
        return fail(tr("This Word document is damaged or too large."));

    const auto parse = [&](QTextDocument *target) {
        Context ctx;
        ctx.doc = target;
        ctx.root = zip.directory();
        readRelationships(ctx);
        readStyles(ctx);
        readNumbering(ctx);
        QXmlStreamReader xml(body);
        if (!xml.readNextStartElement() || !is(xml, "document"_L1))
            return tr("This file is not a readable Word document.");
        QTextCursor cursor(target);
        cursor.beginEditBlock();
        bool fresh = true;
        while (xml.readNextStartElement()) {
            if (is(xml, "body"_L1))
                readBlocks(ctx, xml, cursor, &fresh);
            else
                xml.skipCurrentElement();
        }
        cursor.endEditBlock();
        return ctx.error;
    };
    // A trial run first: the open document stays as it is when the file turns out to be broken
    QTextDocument trial;
    if (const QString message = parse(&trial); !message.isEmpty())
        return fail(message);
    document->clear();
    parse(document);
    document->clearUndoRedoStacks();
    document->setModified(false);
    return true;
}

bool DocxIo::save(const QString &path, const QTextDocument *document, QString *error)
{
    KZip zip(path); // writes through QSaveFile, the old file survives a failure
    bool ok = zip.open(QIODevice::WriteOnly);
    if (ok) {
        const auto parts = Writer(document).parts();
        for (const Part &part : parts)
            ok = zip.writeFile(part.name, part.data) && ok;
        ok = zip.close() && ok;
    }
    if (!ok && error)
        *error = tr("The Word document could not be written. Is the disk full or the folder read-only?");
    return ok;
}
