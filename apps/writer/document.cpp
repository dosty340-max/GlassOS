#include "document.h"
#if HAVE_DOCX
#include "docxio.h"
#endif

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QFontDatabase>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentWriter>
#include <QTextList>
#include <QTextTable>
#include <QRegularExpression>
#include <QPageSize>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

Document::Document(QObject *parent) : QObject(parent), m_statisticsTimer(new QTimer(this))
{
    m_statisticsTimer->setSingleShot(true);
    m_statisticsTimer->setInterval(250);
    connect(m_statisticsTimer, &QTimer::timeout, this, &Document::statisticsChanged);
}
QQuickTextDocument *Document::quickDocument() const { return m_quickDocument; }
void Document::setQuickDocument(QQuickTextDocument *d)
{
    if (m_quickDocument == d) return;
    m_quickDocument = d;
    if (d && d->textDocument()) {
        connect(d->textDocument(), &QTextDocument::contentsChanged, this, [this] {
            m_statisticsTimer->start(); emit currentFormatChanged();
        });
        connect(d->textDocument(), &QTextDocument::contentsChange, this, [this](int position, int, int added) {
            if (m_pending.isEmpty() || added <= 0 || position != m_selectionStart) return;
            const QTextCharFormat format = std::exchange(m_pending, {});
            // The document must not be edited while it reports a change
            QMetaObject::invokeMethod(this, [this, format, position, added] {
                QTextCursor c(textDocument());
                c.setPosition(position);
                c.setPosition(std::min(position + added, textDocument()->characterCount() - 1), QTextCursor::KeepAnchor);
                c.joinPreviousEditBlock(); c.mergeCharFormat(format); c.endEditBlock();
                emit currentFormatChanged();
            }, Qt::QueuedConnection);
        });
        connect(d->textDocument(), &QTextDocument::modificationChanged, this, &Document::modifiedChanged);
    }
    emit quickDocumentChanged(); emit statisticsChanged(); emit currentFormatChanged();
}
QTextDocument *Document::textDocument() const { return m_quickDocument ? m_quickDocument->textDocument() : nullptr; }
QTextCursor Document::cursor() const
{
    QTextDocument *doc = textDocument();
    if (!doc) return {};
    QTextCursor c(doc);
    const int start = std::clamp(m_selectionStart, 0, doc->characterCount() - 1);
    const int end = std::clamp(m_selectionEnd, 0, doc->characterCount() - 1);
    c.setPosition(start); c.setPosition(end, QTextCursor::KeepAnchor);
    return c;
}
QTextCursor Document::blockCursor() const
{
    QTextCursor c = cursor();
    const int start = c.selectionStart(), end = c.selectionEnd();
    c.setPosition(start); c.movePosition(QTextCursor::StartOfBlock);
    c.setPosition(end, QTextCursor::KeepAnchor); c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    return c;
}
void Document::select(int start, int end)
{
    if (start == m_selectionStart && end == m_selectionEnd) return;
    m_selectionStart = start; m_selectionEnd = end; m_pending = {};
    emit currentFormatChanged();
}
QTextCharFormat Document::currentFormat() const { QTextCharFormat f = cursor().charFormat(); f.merge(m_pending); return f; }
QString Document::fontFamily() const
{
    const QStringList families = currentFormat().fontFamilies().toStringList();
    return families.isEmpty() ? (textDocument() ? textDocument()->defaultFont().family() : QString()) : families.first();
}
int Document::fontSize() const { const qreal n = currentFormat().fontPointSize(); return qRound(n > 0 ? n : textDocument() ? textDocument()->defaultFont().pointSizeF() : 11); }
bool Document::bold() const { return currentFormat().fontWeight() >= QFont::DemiBold; }
bool Document::italic() const { return currentFormat().fontItalic(); }
bool Document::underline() const { return currentFormat().fontUnderline(); }
bool Document::strikeout() const { return currentFormat().fontStrikeOut(); }
QString Document::paragraphStyle() const
{
    const QTextBlockFormat b = cursor().blockFormat();
    if (b.headingLevel() > 0) return u"Heading "_s + QString::number(b.headingLevel());
    if (b.leftMargin() > 0 && b.rightMargin() > 0) return u"Quote"_s;
    return cursor().charFormat().fontPointSize() >= 28 ? u"Title"_s : u"Body"_s;
}
int Document::listStyle() const
{
    const QTextList *list = cursor().currentList();
    return !list ? 0 : list->format().style() == QTextListFormat::ListDecimal ? 2 : 1;
}
bool Document::docxSupported() const { return HAVE_DOCX; }
bool Document::losesFormatting(const QUrl &url) const { return url.fileName().endsWith(u".txt", Qt::CaseInsensitive); }
QColor Document::textColor() const { const QColor c = currentFormat().foreground().color(); return c.isValid() ? c : QColor(u"#16181D"_s); }
QColor Document::highlightColor() const { const QColor c = currentFormat().background().color(); return c.isValid() ? c : QColor(Qt::transparent); }
int Document::alignment() const { return int(cursor().blockFormat().alignment()); }
int Document::wordCount() const { return textDocument() ? textDocument()->toPlainText().split(QRegularExpression(u"\\s+"_s), Qt::SkipEmptyParts).size() : 0; }
int Document::characterCount() const { return textDocument() ? std::max(0, textDocument()->characterCount() - 1) : 0; }
bool Document::modified() const { return textDocument() && textDocument()->isModified(); }
QUrl Document::fileUrl() const { return m_fileUrl; }
bool Document::fail(const QString &message) { emit errorOccurred(message); return false; }
void Document::updateSignals() { emit currentFormatChanged(); emit statisticsChanged(); }

// Qt keeps the old "saved" state when the flag is already down, and the next layout would raise it again
static void startClean(QTextDocument *document)
{
    document->clearUndoRedoStacks();
    document->setModified(true);
    document->setModified(false);
}
bool Document::open(const QUrl &url)
{
    if (!textDocument() || !url.isLocalFile()) return fail(tr("The selected file cannot be opened."));
    const QString path = url.toLocalFile();
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == u"odt") return fail(tr("Writer can save OpenDocument files, but cannot open them yet."));
    QTextDocument *target = textDocument();
    if (suffix == u"docx") {
#if HAVE_DOCX
        QString error; // load() leaves the document alone when it fails
        if (!DocxIo::load(path, target, &error)) return fail(error);
#else
        return fail(tr("Word documents cannot be opened yet."));
#endif
    } else {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return fail(file.errorString());
        const QString text = QString::fromUtf8(file.readAll());
        if (suffix == u"txt") target->setPlainText(text);
        else if (suffix == u"html" || suffix == u"htm") target->setHtml(text);
        else return fail(tr("This file type is not supported."));
    }
    startClean(target);
    m_fileUrl = url; rememberFile(url); emit fileUrlChanged(); updateSignals();
    return true;
}
void Document::discardChanges() { if (textDocument()) textDocument()->setModified(false); }
bool Document::save() { return m_fileUrl.isValid() ? saveAs(m_fileUrl) : fail(tr("Choose a location with Save As first.")); }
bool Document::saveAs(const QUrl &url)
{
    if (!textDocument() || !url.isLocalFile()) return fail(tr("Choose a local file location."));
    const QString path = url.toLocalFile();
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == u"txt") {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return fail(file.errorString());
        if (file.write(textDocument()->toPlainText().toUtf8()) < 0 || !file.commit()) return fail(file.errorString());
    }
    else if (suffix == u"docx") {
#if HAVE_DOCX
        QString error;
        if (!DocxIo::save(path, textDocument(), &error)) return fail(error);
#else
        return fail(tr("Word documents cannot be saved yet."));
#endif
    } else if (suffix == u"odt") {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return fail(file.errorString());
        QTextDocumentWriter writer;
        writer.setDevice(&file);
        writer.setFormat("ODF");
        if (!writer.write(textDocument()) || !file.commit()) return fail(file.errorString());
    } else if (suffix == u"html" || suffix == u"htm") {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return fail(file.errorString());
        if (file.write(textDocument()->toHtml().toUtf8()) < 0 || !file.commit()) return fail(file.errorString());
    } else return fail(tr("Choose a .docx, .odt, .html or .txt file."));
    m_fileUrl = url; textDocument()->setModified(false); rememberFile(url); emit fileUrlChanged(); emit modifiedChanged(); return true;
}
bool Document::exportPdf(const QUrl &url)
{
    if (!textDocument() || !url.isLocalFile()) return fail(tr("Choose a local PDF location."));
    QSaveFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly)) return fail(file.errorString());
    {
        QPdfWriter pdf(&file);
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setTitle(QFileInfo(url.toLocalFile()).completeBaseName());
        textDocument()->print(&pdf);
    }
    return file.commit() || fail(file.errorString());
}
void Document::applyCharacterFormat(const QTextCharFormat &f)
{
    QTextCursor c = cursor();
    if (c.hasSelection()) { c.beginEditBlock(); c.mergeCharFormat(f); c.endEditBlock(); }
    else m_pending.merge(f);
    emit currentFormatChanged();
}
void Document::setFontFamily(const QString &s) { QTextCharFormat f; f.setFontFamilies({s}); applyCharacterFormat(f); }
void Document::setFontSize(int n) { QTextCharFormat f; f.setFontPointSize(std::clamp(n, 6, 96)); applyCharacterFormat(f); }
void Document::toggleBold() { QTextCharFormat f; f.setFontWeight(bold() ? QFont::Normal : QFont::Bold); applyCharacterFormat(f); }
void Document::toggleItalic() { QTextCharFormat f; f.setFontItalic(!italic()); applyCharacterFormat(f); }
void Document::toggleUnderline() { QTextCharFormat f; f.setFontUnderline(!underline()); applyCharacterFormat(f); }
void Document::toggleStrikeout() { QTextCharFormat f; f.setFontStrikeOut(!strikeout()); applyCharacterFormat(f); }
void Document::setTextColor(const QColor &c) { QTextCharFormat f; f.setForeground(c); applyCharacterFormat(f); }
void Document::setHighlightColor(const QColor &c) { QTextCharFormat f; f.setBackground(c); applyCharacterFormat(f); }
void Document::clearHighlight() { QTextCharFormat f; f.setBackground(Qt::transparent); applyCharacterFormat(f); }
static void applyStyle(QTextCursor &c, const QString &name)
{
    QTextBlockFormat b = c.blockFormat(); QTextCharFormat f;
    b.setHeadingLevel(0); b.setLeftMargin(0); b.setRightMargin(0); b.setTopMargin(0); b.setBottomMargin(6);
    f.setFontPointSize(11); f.setFontWeight(QFont::Normal); f.setFontItalic(false);
    if (name == u"Title") { b.setBottomMargin(12); f.setFontPointSize(28); f.setFontWeight(QFont::DemiBold); }
    else if (name.startsWith(u"Heading")) {
        const int level = name.right(1).toInt();
        b.setHeadingLevel(level); b.setTopMargin(level == 1 ? 18 : 12);
        f.setFontPointSize(level == 1 ? 20 : level == 2 ? 16 : 13); f.setFontWeight(QFont::DemiBold);
    } else if (name == u"Quote") { b.setLeftMargin(24); b.setRightMargin(24); f.setFontItalic(true); }
    c.setBlockFormat(b); c.mergeBlockCharFormat(f); c.mergeCharFormat(f);
}
void Document::setParagraphStyle(const QString &name)
{
    QTextCursor c = blockCursor(); c.beginEditBlock(); applyStyle(c, name); c.endEditBlock(); emit currentFormatChanged();
}
void Document::setAlignment(int a) { QTextCursor c = cursor(); QTextBlockFormat f; f.setAlignment(Qt::Alignment(a)); c.beginEditBlock(); c.mergeBlockFormat(f); c.endEditBlock(); emit currentFormatChanged(); }
void Document::setList(bool numbered)
{
    QTextCursor c = cursor(); c.beginEditBlock();
    if (listStyle() == (numbered ? 2 : 1)) { // pressed again: back to a normal paragraph
        QTextBlockFormat b = blockCursor().blockFormat(); b.setObjectIndex(-1); b.setIndent(0); blockCursor().setBlockFormat(b);
    } else {
        QTextListFormat f; f.setStyle(numbered ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc); f.setIndent(1); c.createList(f);
    }
    c.endEditBlock(); emit currentFormatChanged();
}
void Document::changeIndent(int direction)
{
    QTextCursor c = cursor(); c.beginEditBlock();
    if (QTextList *list = c.currentList()) { QTextListFormat f = list->format(); f.setIndent(std::max(1, f.indent() + direction)); list->setFormat(f); }
    else { QTextBlockFormat f = c.blockFormat(); f.setIndent(std::max(0, f.indent() + direction)); c.setBlockFormat(f); }
    c.endEditBlock();
}
void Document::setLineSpacing(qreal m) { QTextBlockFormat f; f.setLineHeight(std::clamp(m, 1.0, 3.0) * 100.0, QTextBlockFormat::ProportionalHeight); QTextCursor c = cursor(); c.beginEditBlock(); c.mergeBlockFormat(f); c.endEditBlock(); }
void Document::insertLink(const QString &url, const QString &label) { QTextCursor c = cursor(); c.beginEditBlock(); QTextCharFormat f; f.setAnchor(true); f.setAnchorHref(url); f.setForeground(QColor(u"#2F7CF6"_s)); f.setFontUnderline(true); if (c.hasSelection()) c.mergeCharFormat(f); else { c.insertText(label.isEmpty() ? url : label, f); } c.endEditBlock(); }
void Document::insertImage(const QUrl &url) { if (!url.isLocalFile()) return; QImage image(url.toLocalFile()); if (image.isNull()) { fail(tr("The image could not be opened.")); return; } QTextCursor c = cursor(); c.beginEditBlock(); QTextImageFormat f; f.setName(u"writer-image-"_s + QString::number(qHash(url.toString()))); f.setWidth(image.width()); f.setHeight(image.height()); textDocument()->addResource(QTextDocument::ImageResource, QUrl(f.name()), image); c.insertImage(f); c.endEditBlock(); }
void Document::insertTable(int rows, int cols) { QTextCursor c = cursor(); c.beginEditBlock(); QTextTableFormat f; f.setCellPadding(8); f.setCellSpacing(0); f.setBorder(1); f.setBorderBrush(QColor(u"#D6DAE2"_s)); c.insertTable(std::clamp(rows, 1, 20), std::clamp(cols, 1, 12), f); c.endEditBlock(); }
bool Document::findText(const QString &s, bool backwards)
{
    if (!textDocument() || s.isEmpty()) return false;
    const auto flags = backwards ? QTextDocument::FindBackward : QTextDocument::FindFlags();
    QTextCursor c = textDocument()->find(s, cursor(), flags);
    if (c.isNull()) { // wrap around
        QTextCursor edge(textDocument());
        if (backwards) edge.movePosition(QTextCursor::End);
        c = textDocument()->find(s, edge, flags);
    }
    if (c.isNull()) return false;
    emit selectionRequested(c.selectionStart(), c.selectionEnd());
    return true;
}
int Document::replaceAll(const QString &needle, const QString &replacement)
{
    if (needle.isEmpty() || !textDocument()) return 0;
    int count = 0;
    QTextCursor edit(textDocument()); edit.beginEditBlock();
    for (QTextCursor c = textDocument()->find(needle, 0); !c.isNull(); c = textDocument()->find(needle, c), ++count) c.insertText(replacement);
    edit.endEditBlock();
    return count;
}
void Document::newDocument(const QString &which)
{
    if (!textDocument()) return;
    textDocument()->clear(); m_fileUrl = QUrl(); emit fileUrlChanged();
    using Paragraph = std::pair<QString, QString>; // style, text
    QList<Paragraph> content;
    if (which == u"Letter") content = {
        {u"Body"_s, tr("Your name")}, {u"Body"_s, tr("Street address, City")}, {u"Body"_s, {}}, {u"Body"_s, tr("Date")}, {u"Body"_s, {}},
        {u"Body"_s, tr("Recipient name")}, {u"Body"_s, tr("Street address, City")}, {u"Body"_s, {}},
        {u"Body"_s, tr("Dear recipient,")}, {u"Body"_s, {}}, {u"Body"_s, tr("Write your letter here.")}, {u"Body"_s, {}},
        {u"Body"_s, tr("Sincerely,")}, {u"Body"_s, tr("Your name")}};
    else if (which == u"CV") content = {
        {u"Title"_s, tr("Your name")}, {u"Body"_s, tr("Professional title · Email · Phone · City")},
        {u"Heading 2"_s, tr("Profile")}, {u"Body"_s, tr("A short summary of your experience and strengths.")},
        {u"Heading 2"_s, tr("Experience")}, {u"Heading 3"_s, tr("Role, Company")}, {u"Body"_s, tr("Dates. Describe your work and achievements.")},
        {u"Heading 2"_s, tr("Education")}, {u"Body"_s, tr("Qualification, School, Year")},
        {u"Heading 2"_s, tr("Skills")}, {u"Body"_s, tr("Languages, tools, certificates")}};
    else if (which == u"Report") content = {
        {u"Title"_s, tr("Report title")}, {u"Body"_s, tr("Author, Date")},
        {u"Heading 1"_s, tr("Summary")}, {u"Body"_s, tr("The purpose, the main findings and the recommendation.")},
        {u"Heading 1"_s, tr("Introduction")}, {u"Body"_s, tr("The background and the goals.")},
        {u"Heading 1"_s, tr("Findings")}, {u"Body"_s, tr("The evidence and what it shows.")},
        {u"Heading 1"_s, tr("Conclusion")}, {u"Body"_s, tr("The conclusion and the next steps.")}};
    QTextCursor c(textDocument());
    for (qsizetype i = 0; i < content.size(); ++i) {
        if (i) c.insertBlock();
        applyStyle(c, content[i].first);
        c.insertText(content[i].second);
    }
    startClean(textDocument());
    emit selectionRequested(0, 0); updateSignals();
}
QStringList Document::recentFiles() const
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/recent.json"_s);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonArray a = QJsonDocument::fromJson(f.readAll()).array(); QStringList out;
    for (const QJsonValue &v : a) { const QUrl u(v.toString()); if (u.isLocalFile() && QFileInfo::exists(u.toLocalFile())) out.append(u.toString()); if (out.size() == 8) break; }
    return out;
}
void Document::rememberFile(const QUrl &url)
{
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)); QStringList list{url.toString()};
    for (const QString &item : recentFiles()) if (item != url.toString() && list.size() < 8) list.append(item);
    QFile f(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/recent.json"_s);
    if (f.open(QIODevice::WriteOnly)) { QJsonArray a; for (const QString &s : list) a.append(s); f.write(QJsonDocument(a).toJson(QJsonDocument::Compact)); }
}
