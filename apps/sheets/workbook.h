#pragma once

#include "formula.h"

#include <QColor>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QUndoStack>
#include <QUrl>
#include <QVariantMap>
#include <map>

struct Style {
    enum Kind : quint8 { General, Number, Currency, Percent, Date, DateTime, Text };
    Kind kind = General;
    qint8 decimals = -1; // as many as needed
    quint8 align = 0; // 0 by content, then Left, Centre, Right
    bool bold = false, italic = false;
    QRgb color = 0, fill = 0; // 0 is none
    QString symbol; // of the currency
    bool operator==(const Style &) const = default;
};

struct Cell {
    QString formula; // with the "=", or empty
    std::shared_ptr<const Formula> parsed;
    Value value; // what was typed, or the last result
    int style = 0; // in Workbook::styles
    quint32 calculated = 0;
    bool busy = false;
    bool foreign = false; // from a file, with a function Sheets does not know: keeps the value from the file
    bool isEmpty() const { return formula.isEmpty() && value.type == Value::Empty; }
};

constexpr quint64 cellKey(int column, int row) { return quint64(column) << 32 | quint32(row); }
constexpr int columnOf(quint64 key) { return int(key >> 32); }
constexpr int rowOf(quint64 key) { return int(key & 0xffffffff); }

struct Sheet {
    QString name;
    std::map<quint64, Cell> cells; // column by column, so that a range is quick to walk
    QMap<int, double> widths; // of the columns that differ
};

// The document: sheets, calculation, editing with undo, files
class Workbook final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl url READ url NOTIFY urlChanged)
    Q_PROPERTY(QString name READ name NOTIFY urlChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QStringList sheets READ sheetNames NOTIFY changed)
    Q_PROPERTY(int sheet READ sheet WRITE setSheet NOTIFY sheetChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QStringList losses READ losses NOTIFY urlChanged) // what the opened file has and saving would drop
public:
    static constexpr double DefaultWidth = 96;
    explicit Workbook(QObject *parent = nullptr);

    QUrl url() const { return m_url; }
    QString name() const;
    bool modified() const { return !m_undo.isClean(); }
    bool canUndo() const { return m_undo.canUndo(); }
    bool canRedo() const { return m_undo.canRedo(); }
    QStringList sheetNames() const;
    int sheet() const { return m_sheet; }
    void setSheet(int index);
    QString error() const { return m_error; }
    QStringList losses() const { return m_losses; }

    // Reading
    Value value(int column, int row) { return valueOf(m_sheet, column, row); }
    Value valueOf(int sheet, int column, int row);
    const Style &styleOf(int column, int row) const;
    QString shown(int column, int row); // the value as its format shows it
    QString format(const Value &value, const Style &style) const;
    const Sheet &page() const { return m_sheets[m_sheet]; }
    QSize used(); // columns and rows with something in them
    Q_INVOKABLE QString input(int column, int row) const; // what the editor shows
    Q_INVOKABLE QVariantMap style(int column, int row) const;
    Q_INVOKABLE QVariantMap summary(const QRect &area);
    Q_INVOKABLE QVariantMap chart(const QRect &area);
    Q_INVOKABLE QRect region(int column, int row); // the block of filled cells around a cell
    Q_INVOKABLE QPoint find(const QString &text, const QPoint &from, bool backwards);
    Q_INVOKABLE QString addressOf(const QRect &area) const;
    Q_INVOKABLE QRect areaOf(const QString &address) const;
    Q_INVOKABLE QString sumFor(int column, int row); // the formula that the Sum button suggests
    Q_INVOKABLE QVariantList functions() const;
    Q_INVOKABLE bool isFormula(const QString &text) const; // complete, not only begun
    Q_INVOKABLE bool onlyInXlsx(); // has formulas, formats or sheets that .csv would lose

    // Editing, every call is one step for Undo
    Q_INVOKABLE void undo() { m_undo.undo(); }
    Q_INVOKABLE void redo() { m_undo.redo(); }
    Q_INVOKABLE void setInput(int column, int row, const QString &text);
    Q_INVOKABLE void setStyle(const QRect &area, const QVariantMap &changes);
    Q_INVOKABLE void clear(const QRect &area);
    Q_INVOKABLE void copy(const QRect &area, bool cut = false);
    Q_INVOKABLE QRect paste(const QRect &area);
    Q_INVOKABLE void fill(const QRect &from, const QRect &to);
    Q_INVOKABLE void insertRows(int at, int count) { insert(false, at, count); }
    Q_INVOKABLE void insertColumns(int at, int count) { insert(true, at, count); }
    Q_INVOKABLE void removeRows(int at, int count) { insert(false, at, -count); }
    Q_INVOKABLE void removeColumns(int at, int count) { insert(true, at, -count); }
    Q_INVOKABLE void sort(const QRect &area, int column, bool ascending);
    Q_INVOKABLE void addSheet();
    Q_INVOKABLE void removeSheet(int index);
    Q_INVOKABLE bool renameSheet(int index, const QString &name);
    void setWidth(int column, double width);

    // Files
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE bool load(const QUrl &url);
    Q_INVOKABLE bool save(const QUrl &url);

    static bool read(const QString &text, Value *value, Style *style, bool decimalComma = false); // typed text to a value
    void put(Sheet &sheet, int column, int row, const QString &text, bool decimalComma = false); // without undo, for loading
    int styleId(const Style &style);
    QList<Style> styles { {} };
    QList<Sheet> &contents() { return m_sheets; }

signals:
    void changed();
    void urlChanged();
    void modifiedChanged();
    void sheetChanged();
    void errorChanged();
    void revealed(const QRect &area); // undo and redo show where something changed

private:
    friend struct CellChange;
    friend struct BookChange;
    struct Cells;
    using Changes = QHash<quint64, Cell>;
    Cell made(const QString &text, int style);
    void apply(const QString &name, const Changes &next);
    void restructure(const QString &name, const std::function<void(QList<Sheet> &)> &change, int show);
    void insert(bool columns, int at, int count); // a negative count removes
    void touch();
    int sheetNamed(const QString &name) const;
    Cell *cellAt(int sheet, quint64 key);
    void calculate(int sheet, Cell *cell);
    bool fail(const QString &error);
    bool readCsv(const QString &path, QString *error);
    bool writeCsv(const QString &path, QString *error);

    QList<Sheet> m_sheets;
    int m_sheet = 0;
    quint32 m_generation = 1;
    QSize m_used;
    quint32 m_usedAt = 0;
    QUndoStack m_undo;
    QUrl m_url;
    QString m_error;
    QStringList m_losses;
    QChar m_separator = u',';
};
