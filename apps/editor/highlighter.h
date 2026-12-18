#pragma once
#include <QSet>
#include <QSyntaxHighlighter>

// What the highlighter needs to know about a language
struct Language {
    QString name;
    QSet<QString> words;
    QStringList lineComments;
    QString commentStart, commentEnd;
    QString quotes; // characters that open and close a string
};

class Highlighter final : public QSyntaxHighlighter {
public:
    explicit Highlighter(QTextDocument *document);
    void setLanguage(const QString &fileName, bool dark);
    static const Language &languageFor(const QString &fileName);

protected:
    void highlightBlock(const QString &text) override;

private:
    void code(const QString &text);
    void markup(const QString &text);
    void markdown(const QString &text);
    const Language *m_language;
    QTextCharFormat m_word, m_string, m_comment, m_number, m_title;
};
