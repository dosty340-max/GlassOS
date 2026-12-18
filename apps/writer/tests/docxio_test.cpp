#include "../docxio.h"

#include <KZip>
#include <QBuffer>
#include <QColor>
#include <QFont>
#include <QTextFragment>
#include <QTextFormat>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextBlock>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {
void check(bool value, const char *what)
{
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", what); std::exit(1); }
}
#define CHECK(x) check(bool(x), #x)

void writeMinimalDocx(const QString &path, const QByteArray &docXml)
{
    KZip zip(path); CHECK(zip.open(QIODevice::WriteOnly));
    CHECK(zip.writeFile(u"word/document.xml"_s, docXml));
    CHECK(zip.writeFile(u"word/_rels/document.xml.rels"_s, QByteArray("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"/>")));
    CHECK(zip.writeFile(u"word/styles.xml"_s, QByteArray("<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"/>")));
    CHECK(zip.writeFile(u"word/numbering.xml"_s, QByteArray("<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"/>")));
    CHECK(zip.close());
}
}

int main()
{
    QTemporaryDir dir; CHECK(dir.isValid());
    const QString file = dir.filePath(u"roundtrip.docx"_s);
    QTextDocument source;
    QTextCursor c(&source);
    c.insertText(u"Příliš žluťoučký kůň — čárky: ěščřžýáíé"_s);
    c.select(QTextCursor::Document);
    QTextCharFormat character; character.setFontFamilies({u"Inter"_s}); character.setFontPointSize(16); character.setFontWeight(QFont::Bold); character.setFontItalic(true); character.setFontUnderline(true); character.setFontStrikeOut(true); character.setForeground(QColor(u"#2855AA"_s)); character.setBackground(QColor(u"#FFF18A"_s)); c.mergeCharFormat(character);
    c.movePosition(QTextCursor::End); c.insertBlock(); QTextBlockFormat center; center.setAlignment(Qt::AlignHCenter); c.setBlockFormat(center); c.insertText(u"Centered"_s);
    c.insertBlock(); c.insertText(u"Heading text"_s); QTextBlockFormat heading; heading.setHeadingLevel(2); c.setBlockFormat(heading);
    c.insertBlock(); QTextListFormat bullet; bullet.setStyle(QTextListFormat::ListDisc); bullet.setIndent(1); c.createList(bullet); c.insertText(u"List item"_s);
    c.insertBlock(); c.insertText(u"Second item"_s);
    c.insertBlock(); QTextListFormat numbered; numbered.setStyle(QTextListFormat::ListDecimal); numbered.setIndent(2); c.createList(numbered); c.insertText(u"Numbered item"_s);
    c.insertBlock(); QTextBlockFormat spaced; spaced.setLineHeight(150, QTextBlockFormat::ProportionalHeight); spaced.setLeftMargin(18); c.setBlockFormat(spaced); c.insertText(u"Indented, spaced paragraph"_s);
    c.insertBlock(); c.insertText(u"Linked word"_s); c.select(QTextCursor::WordUnderCursor); QTextCharFormat link; link.setAnchor(true); link.setAnchorHref(u"https://example.test/"_s); c.mergeCharFormat(link); c.movePosition(QTextCursor::End);
    c.insertBlock(); c.insertText(u"tab\tand line\nbreak"_s);
    QImage img(4,3,QImage::Format_ARGB32); img.fill(QColor(u"#E5484D"_s)); source.addResource(QTextDocument::ImageResource,QUrl(u"fixture.png"_s),img); QTextImageFormat image; image.setName(u"fixture.png"_s); image.setWidth(4); image.setHeight(3); c.movePosition(QTextCursor::End); c.insertImage(image);
    c.movePosition(QTextCursor::End); c.insertBlock(); QTextTable *table=c.insertTable(2,2); table->cellAt(0,0).firstCursorPosition().insertText(u"table cell"_s); table->cellAt(1,1).firstCursorPosition().insertText(u"end cell"_s);

    QString error; CHECK(DocxIo::save(file,&source,&error));
    QTextDocument loaded; CHECK(DocxIo::load(file,&loaded,&error));
    const QString text=loaded.toPlainText();
    CHECK(text.contains(u"Příliš žluťoučký kůň"_s)); CHECK(text.contains(u"Centered"_s)); CHECK(text.contains(u"Heading text"_s)); CHECK(text.contains(u"List item"_s)); CHECK(text.contains(u"Numbered item"_s)); CHECK(text.contains(u"Indented, spaced paragraph"_s)); CHECK(text.contains(u"Linked word"_s)); CHECK(text.contains(u"table cell"_s)); CHECK(text.contains(u"end cell"_s));
    bool foundBold=false,foundItalic=false,foundUnderline=false,foundStrike=false,foundColor=false,foundHighlight=false,foundLink=false;
    for(auto b=loaded.begin();b!=loaded.end();b=b.next()) for(auto it=b.begin();!it.atEnd();++it) { const QTextFragment f=it.fragment(); if(!f.isValid())continue; const auto cf=f.charFormat(); foundBold|=cf.fontWeight()>=QFont::DemiBold; foundItalic|=cf.fontItalic(); foundUnderline|=cf.fontUnderline(); foundStrike|=cf.fontStrikeOut(); foundColor|=cf.foreground().color()==QColor(u"#2855AA"_s); foundHighlight|=cf.background().color()==QColor(u"#FFF18A"_s); foundLink|=cf.isAnchor()&&cf.anchorHref()==u"https://example.test/"_s; }
    CHECK(foundBold); CHECK(foundItalic); CHECK(foundUnderline); CHECK(foundStrike); CHECK(foundColor); CHECK(foundHighlight); CHECK(foundLink);
    bool centeredBlock=false, headingBlock=false, bulletList=false, numberList=false, indentedBlock=false, spacedBlock=false;
    for(auto b=loaded.begin();b!=loaded.end();b=b.next()) { const auto bf=b.blockFormat(); centeredBlock|=bf.alignment().testFlag(Qt::AlignHCenter); headingBlock|=bf.headingLevel()==2; indentedBlock|=bf.leftMargin()>0; spacedBlock|=bf.lineHeight()>0; if(b.textList()) { bulletList|=b.textList()->format().style()==QTextListFormat::ListDisc; numberList|=b.textList()->format().style()==QTextListFormat::ListDecimal; } }
    CHECK(centeredBlock); CHECK(headingBlock); CHECK(bulletList); CHECK(numberList); CHECK(indentedBlock); CHECK(spacedBlock);
    bool hasImage=false; for(const QTextFormat &fmt:loaded.allFormats()) if(fmt.isImageFormat()) { hasImage=true; CHECK(!loaded.resource(QTextDocument::ImageResource,QUrl(fmt.toImageFormat().name())).isNull()); } CHECK(hasImage);

    QTextDocument empty; const QString emptyFile=dir.filePath(u"empty.docx"_s); CHECK(DocxIo::save(emptyFile,&empty,&error)); QTextDocument emptyOut; CHECK(DocxIo::load(emptyFile,&emptyOut,&error)); CHECK(emptyOut.toPlainText().isEmpty());
    const QString nonZip=dir.filePath(u"not-a-docx.docx"_s); { QFile f(nonZip); CHECK(f.open(QIODevice::WriteOnly)); f.write("plain text"); }
    QTextDocument unchanged; unchanged.setPlainText(u"keep this"_s); CHECK(!DocxIo::load(nonZip,&unchanged,&error)); CHECK(unchanged.toPlainText()==u"keep this"_s); CHECK(!error.isEmpty());
    const QString truncated=dir.filePath(u"truncated.docx"_s); { QFile in(file); CHECK(in.open(QIODevice::ReadOnly)); const QByteArray all=in.readAll(); QFile out(truncated); CHECK(out.open(QIODevice::WriteOnly)); out.write(all.left(all.size()/3)); }
    CHECK(!DocxIo::load(truncated,&unchanged,&error)); CHECK(unchanged.toPlainText()==u"keep this"_s);
    const QString unknown=dir.filePath(u"unknown.docx"_s); writeMinimalDocx(unknown,QByteArray("<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body><w:p><w:r><w:t>Before</w:t><w:instrText>PAGE</w:instrText><w:future><w:t>preserved text</w:t></w:future><w:t>After</w:t></w:r></w:p></w:body></w:document>"));
    QTextDocument unknownOut; CHECK(DocxIo::load(unknown,&unknownOut,&error)); CHECK(unknownOut.toPlainText().contains(u"preserved text"_s));
    CHECK(unknownOut.toPlainText() == u"Beforepreserved textAfter"_s); // field codes stay out

    { // two numbered lists count on their own, text after a list is no list, a line break is no paragraph
        QTextDocument d; QTextCursor k(&d);
        QTextBlockFormat h; h.setHeadingLevel(1); h.setTopMargin(18); k.setBlockFormat(h); k.insertText(u"First heading"_s);
        QTextListFormat dec; dec.setStyle(QTextListFormat::ListDecimal);
        k.insertBlock(QTextBlockFormat()); k.createList(dec); k.insertText(u"one"_s); k.insertBlock(); k.insertText(u"two"_s);
        k.insertBlock(); k.currentList()->remove(k.block()); k.setBlockFormat({}); k.insertText(u"between"_s + QChar(QChar::LineSeparator) + u"lines"_s);
        k.insertBlock(); k.createList(dec); k.insertText(u"again one"_s);
        k.insertBlock(); k.currentList()->remove(k.block()); k.setBlockFormat({});
        QTextTable *t = k.insertTable(1, 2); QTextCharFormat strong; strong.setFontWeight(QFont::Bold);
        t->cellAt(0, 0).firstCursorPosition().insertText(u"bold cell"_s, strong);
        const QString f = dir.filePath(u"lists.docx"_s); QTextDocument out; CHECK(DocxIo::save(f, &d, &error)); CHECK(DocxIo::load(f, &out, &error));
        CHECK(out.toPlainText() == d.toPlainText()); CHECK(out.blockCount() == d.blockCount());
        CHECK(out.begin().blockFormat().headingLevel() == 1); CHECK(out.begin().blockFormat().topMargin() == 18);
        QTextBlock b = out.begin().next(); QTextList *one = b.textList(); CHECK(one && one->count() == 2 && one->format().style() == QTextListFormat::ListDecimal);
        b = b.next().next(); CHECK(!b.textList());
        b = b.next(); CHECK(b.textList() && b.textList() != one && b.textList()->count() == 1);
        QTextCursor cell(&out); cell = out.find(u"bold cell"_s); CHECK(cell.currentTable() && cell.currentTable()->columns() == 2); CHECK(cell.charFormat().fontWeight() >= QFont::DemiBold);
        // saving what was loaded changes nothing
        const QString f2 = dir.filePath(u"lists2.docx"_s); QTextDocument again; CHECK(DocxIo::save(f2, &out, &error)); CHECK(DocxIo::load(f2, &again, &error)); CHECK(again.toHtml() == out.toHtml());
    }
    { // a document from another program: localised style ids, inheritance, direct formatting wins, deleted text
        const QString f = dir.filePath(u"foreign.docx"_s); KZip zip(f); CHECK(zip.open(QIODevice::WriteOnly));
        const QByteArray ns = " xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
        zip.writeFile(u"word/styles.xml"_s, "<w:styles" + ns + "><w:docDefaults><w:rPrDefault><w:rPr><w:sz w:val=\"24\"/></w:rPr></w:rPrDefault></w:docDefaults>"
            "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normln\"><w:name w:val=\"Normal\"/><w:pPr><w:jc w:val=\"right\"/></w:pPr></w:style>"
            "<w:style w:type=\"paragraph\" w:styleId=\"Nadpis2\"><w:name w:val=\"heading 2\"/><w:basedOn w:val=\"Normln\"/><w:rPr><w:b/></w:rPr></w:style></w:styles>");
        zip.writeFile(u"word/numbering.xml"_s, "<w:numbering" + ns + "><w:abstractNum w:abstractNumId=\"0\"><w:lvl w:ilvl=\"0\"><w:numFmt w:val=\"upperRoman\"/></w:lvl></w:abstractNum><w:num w:numId=\"7\"><w:abstractNumId w:val=\"0\"/></w:num></w:numbering>");
        zip.writeFile(u"word/document.xml"_s, "<w:document" + ns + "><w:body><w:p><w:pPr><w:pStyle w:val=\"Nadpis2\"/><w:jc w:val=\"center\"/></w:pPr><w:r><w:t>Nadpis</w:t></w:r></w:p>"
            "<w:p><w:r><w:t>Body </w:t></w:r><w:del><w:r><w:delText>gone</w:delText></w:r></w:del><w:ins><w:r><w:rPr><w:i/></w:rPr><w:t>kept</w:t></w:r></w:ins></w:p>"
            "<w:p><w:pPr><w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"7\"/></w:numPr><w:spacing w:after=\"150\"/></w:pPr><w:r><w:t>Roman</w:t></w:r></w:p></w:body></w:document>");
        CHECK(zip.close()); QTextDocument out; CHECK(DocxIo::load(f, &out, &error));
        CHECK(out.toPlainText() == u"Nadpis\nBody kept\nRoman"_s);
        QTextBlock b = out.begin(); CHECK(b.blockFormat().headingLevel() == 2); CHECK(b.blockFormat().alignment() & Qt::AlignHCenter);
        CHECK(b.begin().fragment().charFormat().fontWeight() >= QFont::DemiBold); CHECK(b.begin().fragment().charFormat().fontPointSize() == 12);
        b = b.next(); CHECK(b.blockFormat().alignment() & Qt::AlignRight);
        b = b.next(); CHECK(b.textList() && b.textList()->format().style() == QTextListFormat::ListUpperRoman); CHECK(b.blockFormat().bottomMargin() == 10);
    }
    if (const QByteArray keep = qgetenv("DOCX_KEEP"); !keep.isEmpty()) QFile::copy(file, QString::fromLocal8Bit(keep));
    std::puts("docxio_test: all checks passed"); return 0;
}
