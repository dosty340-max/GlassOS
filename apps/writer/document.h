#pragma once

#include <QObject>
#include <QColor>
#include <QFont>
#include <QQuickTextDocument>
#include <QUrl>
#include <QStringList>
#include <QTextCharFormat>
#include <QTextCursor>

class QTextDocument;
class QTimer;

class Document final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *quickDocument READ quickDocument WRITE setQuickDocument NOTIFY quickDocumentChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY currentFormatChanged)
    Q_PROPERTY(int fontSize READ fontSize NOTIFY currentFormatChanged)
    Q_PROPERTY(bool bold READ bold NOTIFY currentFormatChanged)
    Q_PROPERTY(bool italic READ italic NOTIFY currentFormatChanged)
    Q_PROPERTY(bool underline READ underline NOTIFY currentFormatChanged)
    Q_PROPERTY(bool strikeout READ strikeout NOTIFY currentFormatChanged)
    Q_PROPERTY(QColor textColor READ textColor NOTIFY currentFormatChanged)
    Q_PROPERTY(QColor highlightColor READ highlightColor NOTIFY currentFormatChanged)
    Q_PROPERTY(QString paragraphStyle READ paragraphStyle NOTIFY currentFormatChanged)
    Q_PROPERTY(int listStyle READ listStyle NOTIFY currentFormatChanged) // 0 none, 1 bullets, 2 numbers
    Q_PROPERTY(bool docxSupported READ docxSupported CONSTANT)
    Q_PROPERTY(int alignment READ alignment NOTIFY currentFormatChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY statisticsChanged)
    Q_PROPERTY(int characterCount READ characterCount NOTIFY statisticsChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(QUrl fileUrl READ fileUrl NOTIFY fileUrlChanged)

public:
    explicit Document(QObject *parent = nullptr);
    QQuickTextDocument *quickDocument() const;
    void setQuickDocument(QQuickTextDocument *document);
    QString fontFamily() const;
    int fontSize() const;
    bool bold() const;
    bool italic() const;
    bool underline() const;
    bool strikeout() const;
    QColor textColor() const;
    QColor highlightColor() const;
    int alignment() const;
    QString paragraphStyle() const;
    int listStyle() const;
    bool docxSupported() const;
    int wordCount() const;
    int characterCount() const;
    bool modified() const;
    QUrl fileUrl() const;

    Q_INVOKABLE void select(int start, int end); // the editor reports its selection here
    Q_INVOKABLE bool losesFormatting(const QUrl &url) const;
    Q_INVOKABLE bool open(const QUrl &url);
    Q_INVOKABLE void discardChanges();
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QUrl &url);
    Q_INVOKABLE bool exportPdf(const QUrl &url);
    Q_INVOKABLE void setFontFamily(const QString &family);
    Q_INVOKABLE void setFontSize(int points);
    Q_INVOKABLE void toggleBold();
    Q_INVOKABLE void toggleItalic();
    Q_INVOKABLE void toggleUnderline();
    Q_INVOKABLE void toggleStrikeout();
    Q_INVOKABLE void setTextColor(const QColor &color);
    Q_INVOKABLE void setHighlightColor(const QColor &color);
    Q_INVOKABLE void clearHighlight();
    Q_INVOKABLE void setParagraphStyle(const QString &style);
    Q_INVOKABLE void setAlignment(int alignment);
    Q_INVOKABLE void setList(bool numbered);
    Q_INVOKABLE void changeIndent(int direction);
    Q_INVOKABLE void setLineSpacing(qreal multiplier);
    Q_INVOKABLE void insertLink(const QString &url, const QString &label);
    Q_INVOKABLE void insertImage(const QUrl &url);
    Q_INVOKABLE void insertTable(int rows, int columns);
    Q_INVOKABLE bool findText(const QString &text, bool backwards = false);
    Q_INVOKABLE int replaceAll(const QString &needle, const QString &replacement);
    Q_INVOKABLE void newDocument(const QString &templateName = QString());
    Q_INVOKABLE QStringList recentFiles() const;

signals:
    void quickDocumentChanged();
    void currentFormatChanged();
    void statisticsChanged();
    void modifiedChanged();
    void fileUrlChanged();
    void selectionRequested(int start, int end);
    void errorOccurred(const QString &message);

private:
    QTextDocument *textDocument() const;
    QTextCursor cursor() const;
    QTextCursor blockCursor() const; // selection widened to whole paragraphs
    QTextCharFormat currentFormat() const;
    void applyCharacterFormat(const QTextCharFormat &format);
    void rememberFile(const QUrl &url);
    bool fail(const QString &message);
    void updateSignals();
    QQuickTextDocument *m_quickDocument = nullptr;
    QUrl m_fileUrl;
    QTextCharFormat m_pending; // chosen without a selection, applies to what is typed next
    int m_selectionStart = 0;
    int m_selectionEnd = 0;
    QTimer *m_statisticsTimer = nullptr;
};
