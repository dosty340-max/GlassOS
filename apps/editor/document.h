#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class Highlighter;
class QTextDocument;

// One open file: reading, writing, encoding, line endings, and watching for changes made elsewhere
class Document : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(QUrl url READ url NOTIFY urlChanged)
    Q_PROPERTY(QString name READ name NOTIFY urlChanged)
    Q_PROPERTY(QString language READ language NOTIFY urlChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(bool changedOutside READ changedOutside NOTIFY changedOutsideChanged)
    Q_PROPERTY(QString encoding READ encoding WRITE setEncoding NOTIFY formatChanged)
    Q_PROPERTY(QString lineEnding READ lineEnding WRITE setLineEnding NOTIFY formatChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool dark WRITE setDark READ dark NOTIFY darkChanged)
public:
    using QObject::QObject;
    QQuickTextDocument *target() const { return m_target; }
    void setTarget(QQuickTextDocument *target);
    void setTextDocument(QTextDocument *document);
    QUrl url() const { return m_url; }
    QString name() const;
    QString language() const;
    bool modified() const;
    bool changedOutside() const { return m_changedOutside; }
    QString encoding() const { return m_encoding; }
    void setEncoding(const QString &encoding);
    QString lineEnding() const { return m_lineEnding; }
    void setLineEnding(const QString &ending);
    QString error() const { return m_error; }
    bool dark() const { return m_dark; }
    void setDark(bool dark);

    Q_INVOKABLE bool load(const QUrl &url);
    Q_INVOKABLE bool save(const QUrl &url);
    Q_INVOKABLE void keepMine();
    Q_INVOKABLE QString text() const;

    // The visible lines, for the numbers on the left: [{number, y, height}]
    Q_INVOKABLE QVariantList lines(qreal top, qreal bottom) const;
    Q_INVOKABLE int lineAt(int position) const;
    Q_INVOKABLE int columnAt(int position) const;
    Q_INVOKABLE int positionOfLine(int line) const;
    Q_INVOKABLE QString indentAt(int position) const;
    Q_INVOKABLE QPoint find(const QString &text, int from, bool backwards, bool matchCase) const; // start and end, or -1, -1
    Q_INVOKABLE int replaceAll(const QString &text, const QString &with, bool matchCase);

    struct Decoded {
        QString text, encoding, lineEnding, error;
    };
    static Decoded decode(const QByteArray &bytes);
    static QByteArray encode(const QString &text, const QString &encoding, const QString &lineEnding, QString *error = nullptr);
    static QStringList encodings();

signals:
    void targetChanged();
    void urlChanged();
    void modifiedChanged();
    void changedOutsideChanged();
    void formatChanged();
    void errorChanged();
    void darkChanged();

private:
    bool fail(const QString &error);
    void setUrl(const QUrl &url);
    void rememberFile();
    void checkFile();
    QPointer<QQuickTextDocument> m_target;
    QPointer<QTextDocument> m_document;
    Highlighter *m_highlighter = nullptr;
    QUrl m_url;
    QString m_encoding = QStringLiteral("UTF-8"), m_lineEnding = QStringLiteral("LF"), m_error;
    bool m_changedOutside = false;
    bool m_dark = true;
    QFileSystemWatcher m_watcher;
    QTimer m_check;
    QDateTime m_time;
    qint64 m_size = -1;
};
