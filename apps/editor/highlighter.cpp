#include "highlighter.h"
#include <QFileInfo>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

const Language &Highlighter::languageFor(const QString &fileName)
{
    const auto words = [](const char *list) {
        const QStringList split = QString::fromLatin1(list).split(u' ');
        return QSet<QString>(split.begin(), split.end());
    };
    static const Language plain { .name = u"Plain text"_s };
    static const Language cpp { u"C++"_s,
        words("alignas auto bool break case catch char class concept const consteval constexpr continue co_await co_return "
              "co_yield decltype default "
              "delete do double else enum explicit extern false final float for friend if inline int long mutable namespace new "
              "noexcept nullptr "
              "operator override private protected public requires return short signed sizeof static struct switch template this "
              "throw true try "
              "typedef typename union unsigned using virtual void volatile while"),
        { u"//"_s }, u"/*"_s, u"*/"_s, u"\"'"_s };
    static const Language script { u"JavaScript"_s,
        words("as async await break case catch class const continue default delete do else enum export extends false finally for "
              "from function if "
              "implements import in instanceof interface let new null of private public readonly return static super switch this "
              "throw true try type "
              "typeof undefined var void while yield property signal required component"),
        { u"//"_s }, u"/*"_s, u"*/"_s, u"\"'`"_s };
    static const Language python { u"Python"_s,
        words("False None True and as assert async await break class continue def del elif else except finally for from global "
              "if import in is lambda "
              "match nonlocal not or pass raise return self try while with yield"),
        { u"#"_s }, u"\"\"\""_s, u"\"\"\""_s, u"\"'"_s };
    static const Language shell { u"Shell"_s,
        words("case do done elif else esac exit export fi for function if in local read return set shift source then trap unset "
              "until while"),
        { u"#"_s }, {}, {}, u"\"'"_s };
    static const Language css { u"CSS"_s, words("important media import keyframes supports font-face auto none inherit initial"),
        {}, u"/*"_s, u"*/"_s, u"\"'"_s };
    static const Language json { u"JSON"_s, words("true false null"), {}, {}, {}, u"\""_s };
    static const Language config { u"Settings"_s, words("true false yes no on off"), { u"#"_s, u";"_s }, {}, {}, u"\"'"_s };
    static const Language html { .name = u"HTML"_s, .commentStart = u"<!--"_s, .commentEnd = u"-->"_s };
    static const Language markdown { .name = u"Markdown"_s };
    static const QHash<QString, const Language *> bySuffix = [] {
        QHash<QString, const Language *> map;
        const auto add = [&](const Language &language, const char *suffixes) {
            for (const QString &suffix : QString::fromLatin1(suffixes).split(u' '))
                map[suffix] = &language;
        };
        add(cpp, "c cc cpp cxx h hh hpp hxx java cs rs go swift kt");
        add(script, "js mjs cjs jsx ts tsx qml");
        add(python, "py pyw");
        add(shell, "sh bash zsh cmake mk chroot");
        add(css, "css scss less");
        add(json, "json jsonc");
        add(config, "ini conf cfg toml yaml yml desktop service list");
        add(html, "html htm xml svg xhtml ui plist");
        add(markdown, "md markdown");
        return map;
    }();
    const QFileInfo info(fileName);
    if (info.fileName() == u"CMakeLists.txt" || info.fileName() == u"Makefile" || info.fileName().startsWith(u".bash"_s))
        return shell;
    return *bySuffix.value(info.suffix().toLower(), &plain);
}

Highlighter::Highlighter(QTextDocument *document) : QSyntaxHighlighter(document), m_language(&languageFor({})) { }

void Highlighter::setLanguage(const QString &fileName, bool dark)
{
    m_language = &languageFor(fileName);
    const auto paint = [&](QTextCharFormat &format, const char *onDark, const char *onLight) {
        format.setForeground(QColor(QLatin1String(dark ? onDark : onLight)));
    };
    paint(m_word, "#8AB4FF", "#1B5FD0");
    paint(m_string, "#8FD6A0", "#22803F");
    paint(m_comment, "#8A93A3", "#6B7484");
    paint(m_number, "#F2B06B", "#B25A0A");
    paint(m_title, "#8AB4FF", "#1B5FD0");
    m_title.setFontWeight(QFont::DemiBold);
    // ponytail: no colours over 1 MB, colouring all of it at once would freeze the window
    if (document()->characterCount() > 1'000'000)
        m_language = &languageFor({});
    rehighlight();
}

void Highlighter::highlightBlock(const QString &text)
{
    if (m_language->name == u"HTML")
        markup(text);
    else if (m_language->name == u"Markdown")
        markdown(text);
    else if (!m_language->words.isEmpty())
        code(text);
}

// State 1: inside a comment that began on an earlier line
void Highlighter::code(const QString &text)
{
    const Language &l = *m_language;
    const bool docString = l.commentStart == l.commentEnd; // Python's """text"""
    const auto toEnd = [&](qsizetype start, qsizetype from) {
        const qsizetype end = text.indexOf(l.commentEnd, from);
        const qsizetype stop = end < 0 ? text.size() : end + l.commentEnd.size();
        setFormat(start, stop - start, docString ? m_string : m_comment);
        setCurrentBlockState(end < 0 ? 1 : 0);
        return stop;
    };
    setCurrentBlockState(0);
    qsizetype i = previousBlockState() == 1 ? toEnd(0, 0) : 0;
    while (i < text.size()) {
        const QChar c = text[i];
        const QStringView rest = QStringView(text).mid(i);
        if (!l.commentStart.isEmpty() && rest.startsWith(l.commentStart)) {
            i = toEnd(i, i + l.commentStart.size());
            continue;
        }
        // "#" starts a comment only at the beginning of a word: $# and a#b are not comments
        if (std::ranges::any_of(l.lineComments, [&](const QString &mark) {
                return rest.startsWith(mark) && (mark != u"#" || i == 0 || text[i - 1].isSpace());
            })) {
            setFormat(i, text.size() - i, m_comment);
            return;
        }
        if (l.quotes.contains(c)) {
            qsizetype end = i + 1;
            while (end < text.size() && text[end] != c)
                end += text[end] == u'\\' ? 2 : 1;
            end = std::min(end + 1, text.size());
            setFormat(i, end - i, m_string);
            i = end;
        } else if (c.isDigit()) {
            qsizetype end = i + 1;
            while (end < text.size() && (text[end].isLetterOrNumber() || text[end] == u'.'))
                ++end;
            setFormat(i, end - i, m_number);
            i = end;
        } else if (c.isLetter() || c == u'_') {
            qsizetype end = i + 1;
            while (end < text.size() && (text[end].isLetterOrNumber() || text[end] == u'_'))
                ++end;
            if (l.words.contains(text.mid(i, end - i)))
                setFormat(i, end - i, m_word);
            i = end;
        } else {
            ++i;
        }
    }
}

void Highlighter::markup(const QString &text)
{
    static const QRegularExpression tag(u"</?[\\w:!?-]+|/?>|\\?>"_s), value(u"\"[^\"]*\"|'[^']*'"_s);
    for (auto it = tag.globalMatch(text); it.hasNext();)
        if (const auto m = it.next(); true)
            setFormat(m.capturedStart(), m.capturedLength(), m_word);
    for (auto it = value.globalMatch(text); it.hasNext();)
        if (const auto m = it.next(); true)
            setFormat(m.capturedStart(), m.capturedLength(), m_string);
    setCurrentBlockState(0);
    qsizetype start = previousBlockState() == 1 ? 0 : text.indexOf(m_language->commentStart);
    while (start >= 0) {
        const qsizetype end = text.indexOf(m_language->commentEnd, start);
        const qsizetype stop = end < 0 ? text.size() : end + m_language->commentEnd.size();
        setFormat(start, stop - start, m_comment);
        if (end < 0)
            return setCurrentBlockState(1);
        start = text.indexOf(m_language->commentStart, stop);
    }
}

void Highlighter::markdown(const QString &text)
{
    static const QRegularExpression title(u"^#{1,6}\\s.*"_s), mark(u"^\\s*([-*+]|\\d+\\.|>)\\s"_s), code(u"`[^`]+`"_s),
        link(u"\\[[^\\]]*\\]\\([^)]*\\)"_s);
    const bool fence = text.startsWith(u"```"_s), inside = previousBlockState() == 1;
    setCurrentBlockState(fence != inside ? 1 : 0);
    if (fence || inside)
        return setFormat(0, text.size(), m_string);
    if (title.match(text).hasMatch())
        return setFormat(0, text.size(), m_title);
    const auto paint = [&](const QRegularExpression &what, const QTextCharFormat &format) {
        for (auto it = what.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), format);
        }
    };
    paint(mark, m_number);
    paint(link, m_word);
    paint(code, m_string);
}
