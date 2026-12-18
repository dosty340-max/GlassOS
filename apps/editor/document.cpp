#include "document.h"
#include "highlighter.h"

#include <QAbstractTextDocumentLayout>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

using namespace Qt::StringLiterals;

namespace {
struct Encoding {
    QString name;
    const char *codec;
    QByteArray mark; // the bytes that start the file
};
// Windows-1250 is what older Czech and other Central European files use
const QList<Encoding> &known()
{
    static const QList<Encoding> list = { { u"UTF-8"_s, "UTF-8", "" }, { u"UTF-8 with BOM"_s, "UTF-8", "\xEF\xBB\xBF" },
        { u"UTF-16 LE"_s, "UTF-16LE", "\xFF\xFE" }, { u"UTF-16 BE"_s, "UTF-16BE", "\xFE\xFF" },
        { u"Windows-1250"_s, "windows-1250", "" } };
    return list;
}
constexpr qint64 Largest = 50'000'000;
}

QStringList Document::encodings()
{
    QStringList names;
    for (const Encoding &e : known())
        names << e.name;
    return names;
}

Document::Decoded Document::decode(const QByteArray &bytes)
{
    const Encoding *encoding = &known().first();
    for (const Encoding &e : known())
        if (!e.mark.isEmpty() && bytes.startsWith(e.mark))
            encoding = &e;
    const QByteArray body = bytes.mid(encoding->mark.size());
    const bool wide = encoding->name.startsWith(u"UTF-16"_s);
    if (!wide && body.contains('\0'))
        return { .error = tr("This is not a text file.") };

    QStringDecoder decoder(encoding->codec, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    QString text = decoder(body);
    if (decoder.hasError() && encoding == &known().first()) { // not UTF-8, so it comes from an older system
        encoding = &known().last();
        decoder = QStringDecoder(encoding->codec, QStringConverter::Flag::Stateless);
        text = decoder(body);
    }
    if (!decoder.isValid() || decoder.hasError() || (wide && body.size() % 2))
        return { .error = tr("The text in this file is damaged.") };

    const qsizetype crlf = text.count(u"\r\n"_s), lf = text.count(u'\n') - crlf, cr = text.count(u'\r') - crlf;
    return { text, encoding->name, crlf > lf && crlf >= cr ? u"CRLF"_s : cr > lf ? u"CR"_s : u"LF"_s, {} };
}

QByteArray Document::encode(const QString &text, const QString &name, const QString &ending, QString *error)
{
    QString body = text;
    if (ending != u"LF")
        body.replace(u'\n', ending == u"CRLF" ? u"\r\n"_s : u"\r"_s);
    for (const Encoding &e : known()) {
        if (e.name != name)
            continue;
        QStringEncoder encoder(e.codec, QStringConverter::Flag::Stateless);
        const QByteArray bytes = encoder(body);
        if (encoder.hasError() && error)
            *error = tr("Some characters do not exist in %1. Choose UTF-8 at the bottom of the window and save again.").arg(name);
        return e.mark + bytes;
    }
    return body.toUtf8();
}

void Document::setTarget(QQuickTextDocument *target)
{
    m_target = target;
    setTextDocument(target ? target->textDocument() : nullptr);
    emit targetChanged();
}

void Document::setTextDocument(QTextDocument *document)
{
    m_document = document;
    if (!document)
        return;
    m_highlighter = new Highlighter(document); // owned by the text document
    m_highlighter->setLanguage(name(), m_dark);
    connect(document, &QTextDocument::modificationChanged, this, &Document::modifiedChanged);
    m_check.setSingleShot(true);
    m_check.setInterval(200);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_check, qOverload<>(&QTimer::start));
    connect(&m_check, &QTimer::timeout, this, &Document::checkFile);
}

QString Document::name() const { return m_url.isEmpty() ? tr("Untitled") : m_url.fileName(); }
QString Document::language() const { return Highlighter::languageFor(name()).name; }
bool Document::modified() const { return m_document && m_document->isModified(); }

void Document::setDark(bool dark)
{
    if (m_dark == dark)
        return;
    m_dark = dark;
    if (m_highlighter)
        m_highlighter->setLanguage(name(), dark);
    emit darkChanged();
}

void Document::setEncoding(const QString &encoding)
{
    if (m_encoding == encoding)
        return;
    m_encoding = encoding;
    m_document->setModified(true);
    emit formatChanged();
}

void Document::setLineEnding(const QString &ending)
{
    if (m_lineEnding == ending)
        return;
    m_lineEnding = ending;
    m_document->setModified(true);
    emit formatChanged();
}

bool Document::fail(const QString &error)
{
    m_error = error;
    emit errorChanged();
    return false;
}

void Document::setUrl(const QUrl &url)
{
    m_url = url;
    m_highlighter->setLanguage(name(), m_dark);
    emit urlChanged();
}

bool Document::load(const QUrl &url)
{
    QFile file(url.toLocalFile());
    if (QFileInfo(file).isDir())
        return fail(tr("“%1” is a folder.").arg(url.fileName()));
    if (!file.open(QIODevice::ReadOnly))
        return fail(QFile::exists(file.fileName()) ? tr("You do not have permission to open “%1”.").arg(url.fileName())
                                                   : tr("“%1” does not exist.").arg(url.fileName()));
    if (file.size() > Largest)
        return fail(tr("“%1” is too large. Editor opens files up to 50 MB.").arg(url.fileName()));
    const Decoded decoded = decode(file.readAll());
    if (!decoded.error.isEmpty())
        return fail(u"“%1”: %2"_s.arg(url.fileName(), decoded.error));
    m_document->setPlainText(decoded.text);
    m_document->setModified(false);
    m_encoding = decoded.encoding;
    m_lineEnding = decoded.lineEnding;
    setUrl(url);
    rememberFile();
    emit formatChanged();
    return true;
}

// Not toPlainText(): that one turns no-break spaces into ordinary ones
QString Document::text() const { return m_document->toRawText().replace(QChar::ParagraphSeparator, u'\n'); }

bool Document::save(const QUrl &url)
{
    QString error;
    const QByteArray bytes = encode(text(), m_encoding, m_lineEnding, &error);
    if (!error.isEmpty())
        return fail(error);
    QSaveFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return fail(tr("“%1” could not be saved: %2").arg(url.fileName(), file.errorString()));
    m_document->setModified(false);
    if (url != m_url)
        setUrl(url);
    rememberFile();
    return true;
}

void Document::rememberFile()
{
    const QFileInfo info(m_url.toLocalFile());
    m_time = info.lastModified();
    m_size = info.size();
    if (info.exists())
        m_watcher.addPath(info.filePath()); // saving replaces the file, which ends the watch
    if (m_changedOutside) {
        m_changedOutside = false;
        emit changedOutsideChanged();
    }
}

void Document::checkFile()
{
    const QFileInfo info(m_url.toLocalFile());
    if (info.exists() && info.lastModified() == m_time && info.size() == m_size)
        return rememberFile();
    if (!modified() && info.exists()) {
        load(m_url);
        return;
    }
    m_document->setModified(true); // deleted or changed elsewhere: this is now the only copy of the text
    if (!m_changedOutside) {
        m_changedOutside = true;
        emit changedOutsideChanged();
    }
}

void Document::keepMine() { rememberFile(); }

// Positions

QVariantList Document::lines(qreal top, qreal bottom) const
{
    QVariantList lines;
    if (!m_document || !m_document->documentLayout())
        return lines;
    const auto *layout = m_document->documentLayout();
    int low = 0, high = m_document->blockCount() - 1; // the first line that reaches below the top edge
    while (low < high) {
        const int middle = (low + high) / 2;
        if (layout->blockBoundingRect(m_document->findBlockByNumber(middle)).bottom() < top)
            low = middle + 1;
        else
            high = middle;
    }
    for (QTextBlock block = m_document->findBlockByNumber(low); block.isValid(); block = block.next()) {
        const QRectF box = layout->blockBoundingRect(block);
        if (box.top() > bottom)
            break;
        lines << QVariantMap { { u"number"_s, block.blockNumber() + 1 }, { u"y"_s, box.top() } };
    }
    return lines;
}

int Document::lineAt(int position) const { return m_document ? m_document->findBlock(position).blockNumber() + 1 : 1; }
int Document::columnAt(int position) const { return m_document ? position - m_document->findBlock(position).position() + 1 : 1; }
int Document::positionOfLine(int line) const
{
    return m_document->findBlockByNumber(qBound(1, line, m_document->blockCount()) - 1).position();
}

QString Document::indentAt(int position) const
{
    const QTextBlock block = m_document->findBlock(position);
    const QString line = block.text().left(position - block.position());
    qsizetype end = 0;
    while (end < line.size() && (line[end] == u' ' || line[end] == u'\t'))
        ++end;
    return line.left(end);
}

QPoint Document::find(const QString &text, int from, bool backwards, bool matchCase) const
{
    QTextDocument::FindFlags flags;
    flags.setFlag(QTextDocument::FindBackward, backwards);
    flags.setFlag(QTextDocument::FindCaseSensitively, matchCase);
    if (text.isEmpty())
        return { -1, -1 };
    QTextCursor found = m_document->find(text, from, flags);
    if (found.isNull()) // go round
        found = m_document->find(text, backwards ? m_document->characterCount() - 1 : 0, flags);
    return found.isNull() ? QPoint(-1, -1) : QPoint(found.selectionStart(), found.selectionEnd());
}

int Document::replaceAll(const QString &text, const QString &with, bool matchCase)
{
    if (text.isEmpty())
        return 0;
    const auto flags = matchCase ? QTextDocument::FindCaseSensitively : QTextDocument::FindFlags();
    int count = 0;
    QTextCursor edit(m_document);
    edit.beginEditBlock(); // one step for Undo
    for (QTextCursor found = m_document->find(text, 0, flags); !found.isNull(); found = m_document->find(text, edit, flags)) {
        edit.setPosition(found.selectionStart());
        edit.setPosition(found.selectionEnd(), QTextCursor::KeepAnchor);
        edit.insertText(with);
        ++count;
    }
    edit.endEditBlock();
    return count;
}
