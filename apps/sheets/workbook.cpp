#include "workbook.h"
#include "xlsxio.h"

#include <QClipboard>
#include <QDataStream>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace Qt::StringLiterals;

namespace {
constexpr int MostCells = 2'000'000;
constexpr qint64 LargestFile = 200'000'000;
const QString ClipboardType = u"application/x-glassos-sheets"_s;

// Filled cells of an area. `use` gets the key and the cell, false stops the walk.
template <typename Map, typename Use> bool walk(Map &cells, int left, int top, int right, int bottom, Use use)
{
    auto it = cells.lower_bound(cellKey(left, top));
    while (it != cells.end() && columnOf(it->first) <= right) {
        const int column = columnOf(it->first), row = rowOf(it->first);
        if (row < top) {
            it = cells.lower_bound(cellKey(column, top));
        } else if (row > bottom) {
            it = cells.lower_bound(cellKey(column + 1, top));
        } else {
            if (!use(it->first, it->second))
                return false;
            ++it;
        }
    }
    return true;
}
template <typename Map, typename Use> bool walk(Map &cells, const QRect &area, Use use)
{
    return walk(cells, area.left(), area.top(), area.right(), area.bottom(), use);
}

void place(std::map<quint64, Cell> &cells, quint64 key, const Cell &cell)
{
    if (cell.isEmpty() && !cell.style)
        cells.erase(key);
    else
        cells[key] = cell;
}
}

// Undo

struct CellChange final : QUndoCommand {
    Workbook *book;
    int sheet;
    QHash<quint64, Cell> before, after;
    void use(const QHash<quint64, Cell> &cells)
    {
        QRect area;
        for (auto it = cells.begin(); it != cells.end(); ++it) {
            place(book->m_sheets[sheet].cells, it.key(), it.value());
            area |= QRect(columnOf(it.key()), rowOf(it.key()), 1, 1);
        }
        book->setSheet(sheet);
        book->touch();
        emit book->revealed(area);
    }
    void undo() override { use(before); }
    void redo() override { use(after); }
};

// ponytail: rows, columns, sorting and sheets keep whole copies. Fine up to some 100 000 cells, store differences if larger files
// matter
struct BookChange final : QUndoCommand {
    Workbook *book;
    QList<Sheet> before, after;
    int sheetBefore, sheetAfter;
    void use(const QList<Sheet> &sheets, int show)
    {
        book->m_sheets = sheets;
        book->m_sheet = std::min(show, int(sheets.size()) - 1);
        book->touch();
        emit book->sheetChanged();
    }
    void undo() override { use(before, sheetBefore); }
    void redo() override { use(after, sheetAfter); }
};

Workbook::Workbook(QObject *parent) : QObject(parent)
{
    m_sheets << Sheet { tr("Sheet %1").arg(1), {}, {} };
    m_undo.setUndoLimit(100);
    connect(&m_undo, &QUndoStack::cleanChanged, this, &Workbook::modifiedChanged);
    connect(&m_undo, &QUndoStack::indexChanged, this, &Workbook::changed);
}

QString Workbook::name() const { return m_url.isEmpty() ? tr("Untitled") : m_url.fileName(); }

QStringList Workbook::sheetNames() const
{
    QStringList names;
    for (const Sheet &s : m_sheets)
        names << s.name;
    return names;
}

void Workbook::setSheet(int index)
{
    if (index == m_sheet || index < 0 || index >= m_sheets.size())
        return;
    m_sheet = index;
    m_usedAt = 0;
    emit sheetChanged();
}

void Workbook::touch()
{
    ++m_generation;
    emit changed();
}

bool Workbook::fail(const QString &error)
{
    m_error = error;
    emit errorChanged();
    return false;
}

// Calculating. Nothing is calculated ahead: a change only starts a new generation, and a formula
// runs when somebody (the window, another formula) asks for its value.

struct Workbook::Cells final : Source {
    Workbook &book;
    int home;
    Cells(Workbook &b, int sheet) : book(b), home(sheet) { }
    int sheetOf(const Area &a) const { return a.sheet.isEmpty() ? home : book.sheetNamed(a.sheet); }
    Value cell(const Area &a) override
    {
        const int sheet = sheetOf(a);
        if (sheet < 0 || a.left < 0 || a.top < 0 || a.left >= MaxColumns || a.top >= MaxRows)
            return Value::error("#REF!");
        const Cell *c = book.cellAt(sheet, cellKey(a.left, a.top));
        // a cell that calculate() could not know about comes from INDEX and the like and can still be old
        return !c ? Value()
            : c->parsed && c->calculated != book.m_generation
            ? (c->busy ? Value::error("#CYCLE!") : book.valueOf(sheet, a.left, a.top))
            : c->value;
    }
    bool each(const Area &a, const std::function<bool(int, int, const Value &)> &use) override
    {
        const int sheet = sheetOf(a);
        if (sheet < 0)
            return false;
        walk(book.m_sheets[sheet].cells, a.left, a.top, a.right, a.bottom,
            [&](quint64 key, const Cell &c) { return c.value.type == Value::Empty || use(columnOf(key), rowOf(key), c.value); });
        return true;
    }
};

int Workbook::sheetNamed(const QString &name) const
{
    for (int i = 0; i < m_sheets.size(); ++i)
        if (m_sheets[i].name.compare(name, Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

Cell *Workbook::cellAt(int sheet, quint64 key)
{
    auto &cells = m_sheets[sheet].cells;
    const auto it = cells.find(key);
    return it == cells.end() ? nullptr : &it->second;
}

Value Workbook::valueOf(int sheet, int column, int row)
{
    Cell *cell = cellAt(sheet, cellKey(column, row));
    if (!cell)
        return {};
    if (cell->parsed && cell->calculated != m_generation && !cell->busy)
        calculate(sheet, cell);
    return cell->value;
}

// What a formula needs is calculated before it, on a stack of our own: A20000 may depend on A19999 and so on
void Workbook::calculate(int sheet, Cell *first)
{
    struct Frame {
        int sheet;
        Cell *cell;
        qsizetype area = 0; // how far the search for old values got
        quint64 from = 0;
        bool cycle = false;
    };
    std::vector<Frame> stack { { sheet, first } };
    first->busy = true;
    while (!stack.empty()) {
        Frame &f = stack.back();
        const Formula &formula = *f.cell->parsed;
        Frame next { -1, nullptr };
        for (; f.area < formula.areas.size() && !next.cell; ++f.area, f.from = 0) {
            const Area &a = formula.areas[f.area];
            const int there = a.sheet.isEmpty() ? f.sheet : sheetNamed(a.sheet);
            if (there < 0 || a.broken)
                continue;
            auto &cells = m_sheets[there].cells;
            const auto look = [&](quint64 key, Cell &c) {
                if (!c.parsed || c.calculated == m_generation)
                    return true;
                if (c.busy) {
                    f.cycle = true;
                    return true;
                }
                f.from = key;
                next = { there, &c };
                return false;
            };
            const int column = std::max(a.left, columnOf(f.from));
            if (f.from && columnOf(f.from) >= a.left) { // go on in the column where the search stopped
                if (!walk(cells, column, rowOf(f.from), column, a.bottom, look)
                    || !walk(cells, column + 1, a.top, a.right, a.bottom, look))
                    break;
            } else if (!walk(cells, a.left, a.top, a.right, a.bottom, look)) {
                break;
            }
        }
        if (next.cell) {
            next.cell->busy = true;
            stack.push_back(next);
            continue;
        }
        Cells source(*this, f.sheet);
        if (!f.cell->foreign)
            f.cell->value = f.cycle ? Value::error("#CYCLE!") : Formulas::evaluate(formula, source);
        f.cell->calculated = m_generation;
        f.cell->busy = false;
        stack.pop_back();
    }
}

// Reading

const Style &Workbook::styleOf(int column, int row) const
{
    const auto &cells = page().cells;
    const auto it = cells.find(cellKey(column, row));
    return styles[it == cells.end() ? 0 : it->second.style];
}

int Workbook::styleId(const Style &style)
{
    qsizetype id = styles.indexOf(style);
    if (id < 0) {
        id = styles.size();
        styles << style;
    }
    return int(id);
}

QString Workbook::format(const Value &v, const Style &style) const
{
    if (v.type != Value::Number)
        return v.plain();
    QLocale locale;
    const double n = v.number;
    const auto general = [&](double x) {
        locale.setNumberOptions(QLocale::OmitGroupSeparator);
        return x == std::trunc(x) && std::abs(x) < 1e15 ? locale.toString(x, 'f', 0) : locale.toString(x, 'g', 10);
    };
    const auto fixed = [&](double x, int usual) { return locale.toString(x, 'f', style.decimals < 0 ? usual : style.decimals); };
    switch (style.kind) {
    case Style::Number:
        return fixed(n, 2);
    case Style::Currency:
        return QStringView(u"$£").contains(style.symbol) ? (n < 0 ? u"-"_s : QString()) + style.symbol + fixed(std::abs(n), 2)
                                                         : fixed(n, 2) + QChar::Nbsp + style.symbol;
    case Style::Percent:
        return (style.decimals < 0 ? general(n * 100) : fixed(n * 100, 0)) + u'%';
    case Style::Date:
    case Style::DateTime: {
        const QDateTime time = Formulas::toDate(n);
        if (!time.isValid())
            return general(n);
        if (style.kind == Style::Date)
            return locale.toString(time.date(), u"d MMM yyyy"_s);
        return n < 1 ? time.time().toString(u"HH:mm"_s) : locale.toString(time, u"d MMM yyyy HH:mm"_s);
    }
    default:
        return style.decimals < 0 ? general(n) : fixed(n, 0);
    }
}

QString Workbook::shown(int column, int row) { return format(value(column, row), styleOf(column, row)); }

QSize Workbook::used()
{
    if (m_usedAt != m_generation) {
        m_used = {};
        for (const auto &[key, cell] : page().cells)
            m_used = m_used.expandedTo({ columnOf(key) + 1, rowOf(key) + 1 });
        m_usedAt = m_generation;
    }
    return m_used;
}

QString Workbook::input(int column, int row) const
{
    const auto &cells = page().cells;
    const auto it = cells.find(cellKey(column, row));
    if (it == cells.end())
        return {};
    const Cell &cell = it->second;
    const Style &style = styles[cell.style];
    if (!cell.formula.isEmpty())
        return cell.formula;
    if (cell.value.type == Value::Number) {
        if (const QDateTime time = Formulas::toDate(cell.value.number); time.isValid() && style.kind == Style::Date)
            return time.date().toString(Qt::ISODate);
        else if (time.isValid() && style.kind == Style::DateTime)
            return time.toString(cell.value.number < 1 ? u"HH:mm"_s : u"yyyy-MM-dd HH:mm"_s);
        if (style.kind == Style::Percent)
            return Value(cell.value.number * 100).plain() + u'%';
    }
    Value again;
    Style ignored;
    const bool plain = cell.value.type != Value::Text || style.kind == Style::Text
        || (read(cell.value.text, &again, &ignored) && again == cell.value);
    return plain ? cell.value.plain() : u'\'' + cell.value.text; // text that looks like something else
}

QVariantMap Workbook::style(int column, int row) const
{
    const Style &s = styleOf(column, row);
    return { { u"kind"_s, s.kind }, { u"decimals"_s, s.decimals }, { u"align"_s, s.align }, { u"bold"_s, s.bold },
        { u"italic"_s, s.italic }, { u"symbol"_s, s.symbol } };
}

// Typed text to a value. False if an unfinished formula or the like.
bool Workbook::read(const QString &text, Value *value, Style *style, bool decimalComma)
{
    static const QRegularExpression zeros(u"^0\\d"_s), digits(u"^\\d{16,}$"_s), comma(u"^[+-]?\\d+,\\d+$"_s),
        money(u"^(-?)\\s*(\\$|£|€)?\\s*(-?[\\d\\s.,]+?)\\s*(€|Kč|kč|CZK|EUR|USD)?$"_s),
        iso(u"^(\\d{4})-(\\d{1,2})-(\\d{1,2})(?:[T ](\\d{1,2}):(\\d{2})(?::\\d{2})?)?$"_s),
        dots(u"^(\\d{1,2})\\.\\s*(\\d{1,2})\\.\\s*(\\d{4})$"_s), slashes(u"^(\\d{1,2})/(\\d{1,2})/(\\d{4})$"_s),
        clock(u"^(\\d{1,2}):(\\d{2})$"_s), named(u"^\\d{1,2} [A-Za-z]{3} \\d{4}$"_s);
    const QString t = text.trimmed();
    if (text.startsWith(u'\'')) {
        *value = text.mid(1);
        return true;
    }
    *value = text;
    if (t.isEmpty() || t.size() > 40 || zeros.match(t).hasMatch()
        || digits.match(t).hasMatch()) { // 00420 and card numbers stay as typed
        if (clock.match(t).hasMatch()) // 08:30
            ;
        else
            return true;
    }
    if (const QString upper = t.toUpper(); upper == u"TRUE" || upper == u"FALSE") {
        *value = Value::boolean(upper == u"TRUE");
        return true;
    }
    const auto day = [&](const QDate &date, int hour = -1, int minute = 0) {
        if (!date.isValid() || date.year() < 1900 || hour > 23 || minute > 59)
            return false;
        *value = Formulas::fromDate(QDateTime(date, QTime(std::max(hour, 0), minute)));
        style->kind = hour < 0 ? Style::Date : Style::DateTime;
        return true;
    };
    const auto part = [](const QRegularExpressionMatch &m, int i) { return m.capturedView(i).toInt(); };
    if (const auto m = iso.match(t); m.hasMatch())
        return day(QDate(part(m, 1), part(m, 2), part(m, 3)), m.lastCapturedIndex() > 3 ? part(m, 4) : -1, part(m, 5)) || true;
    if (const auto m = dots.match(t); m.hasMatch())
        return day(QDate(part(m, 3), part(m, 2), part(m, 1))) || true;
    if (const auto m = slashes.match(t); m.hasMatch()) {
        const bool monthFirst = QLocale().dateFormat(QLocale::ShortFormat).startsWith(u'M');
        return day(QDate(part(m, 3), part(m, monthFirst ? 1 : 2), part(m, monthFirst ? 2 : 1))) || true;
    }
    if (named.match(t).hasMatch() && day(QLocale::c().toDate(t, u"d MMM yyyy"_s)))
        return true;
    if (const auto m = clock.match(t); m.hasMatch() && part(m, 1) < 24 && part(m, 2) < 60) {
        *value = (part(m, 1) * 60 + part(m, 2)) / 1440.0;
        style->kind = Style::DateTime;
        return true;
    }
    double n;
    if (decimalComma && comma.match(t).hasMatch()) {
        *value = QString(t).replace(u',', u'.').toDouble();
    } else if (t.endsWith(u'%') && Formulas::number(t.chopped(1), &n)) {
        *value = n / 100;
        style->kind = Style::Percent;
        const qsizetype point = std::max(t.indexOf(u'.'), t.indexOf(u','));
        style->decimals = qint8(point < 0 ? 0 : std::min<qsizetype>(t.size() - point - 2, 10));
    } else if (Formulas::number(t, &n)) {
        *value = n;
    } else if (const auto m = money.match(t); m.hasMatch() && (m.capturedLength(2) > 0) != (m.capturedLength(4) > 0)) {
        QString figure = m.captured(3);
        figure.remove(QRegularExpression(u"\\s"_s));
        if (!Formulas::number(figure, &n))
            return true;
        *value = m.capturedLength(1) ? -n : n;
        static const QHash<QString, QString> symbols { { u"kč"_s, u"Kč"_s }, { u"CZK"_s, u"Kč"_s }, { u"EUR"_s, u"€"_s },
            { u"USD"_s, u"$"_s } };
        const QString symbol = m.captured(2) + m.captured(4);
        style->kind = Style::Currency;
        style->symbol = symbols.value(symbol, symbol);
    }
    return true;
}

QVariantMap Workbook::summary(const QRect &area)
{
    double sum = 0, least = 0, most = 0;
    int numbers = 0, filled = 0;
    std::vector<quint64> keys;
    walk(page().cells, area, [&](quint64 key, const Cell &) { return keys.push_back(key), true; });
    Style style;
    for (const quint64 key : keys) {
        const Value v = value(columnOf(key), rowOf(key));
        filled += v.type != Value::Empty;
        if (v.type != Value::Number)
            continue;
        least = numbers ? std::min(least, v.number) : v.number;
        most = numbers ? std::max(most, v.number) : v.number;
        if (!numbers++)
            style = styleOf(columnOf(key), rowOf(key));
        sum += v.number;
    }
    if (style.kind == Style::Date || style.kind == Style::DateTime)
        return { { u"count"_s, filled }, { u"numbers"_s, 0 } };
    return { { u"count"_s, filled }, { u"numbers"_s, numbers }, { u"sum"_s, format(sum, style) },
        { u"average"_s, format(numbers ? sum / numbers : 0, style) }, { u"least"_s, format(least, style) },
        { u"most"_s, format(most, style) } };
}

QVariantMap Workbook::chart(const QRect &wanted)
{
    const QRect area = wanted & QRect(QPoint(0, 0), used());
    if (area.isEmpty())
        return {};
    const auto is = [&](int c, int r, Value::Type type) { return value(c, r).type == type; };
    const auto number = [&](int c, int r) {
        const Style &s = styleOf(c, r);
        return is(c, r, Value::Number) && s.kind != Style::Date && s.kind != Style::DateTime;
    };
    int left = area.left(), top = area.top();
    bool names = area.height() > 1, labels = area.width() > 1; // a row of names above and a column of labels on the left
    for (int c = area.right(); c > left || (c == left && area.width() == 1); --c)
        names &= !number(c, top);
    for (int r = top + names; r <= area.bottom(); ++r)
        labels &= !number(left, r);
    const int firstColumn = left + labels, firstRow = top + names;
    QVariantList series;
    QStringList texts;
    for (int r = firstRow; r <= area.bottom() && texts.size() < 200; ++r)
        texts << (labels ? shown(left, r) : QString::number(r - firstRow + 1));
    for (int c = firstColumn; c <= area.right() && series.size() < 6; ++c) {
        QVariantList values, shownValues;
        bool any = false;
        for (int r = firstRow; r < firstRow + texts.size(); ++r) {
            const bool ok = is(c, r, Value::Number);
            any |= ok;
            values << (ok ? value(c, r).number : 0.0);
            shownValues << (ok ? shown(c, r) : QString());
        }
        if (any)
            series << QVariantMap { { u"name"_s, names ? shown(c, top) : tr("Column %1").arg(Formulas::columnName(c)) },
                { u"values"_s, values }, { u"shown"_s, shownValues } };
    }
    return { { u"labels"_s, texts }, { u"series"_s, series } };
}

QRect Workbook::region(int column, int row)
{
    QRect area(column, row, 1, 1);
    const auto filled = [&](const QRect &r) {
        return !walk(page().cells, r & QRect(0, 0, MaxColumns, MaxRows), [](quint64, const Cell &c) { return c.isEmpty(); });
    };
    for (bool grew = true; grew;) {
        grew = false;
        for (const QMargins &side : { QMargins(1, 0, 0, 0), QMargins(0, 1, 0, 0), QMargins(0, 0, 1, 0), QMargins(0, 0, 0, 1) }) {
            const auto line = [&] { // the next line on that side, with its corners
                const QRect wide = area + side;
                return side.left() ? QRect(wide.left(), wide.top() - 1, 1, wide.height() + 2)
                    : side.right() ? QRect(wide.right(), wide.top() - 1, 1, wide.height() + 2)
                    : side.top()   ? QRect(wide.left() - 1, wide.top(), wide.width() + 2, 1)
                                   : QRect(wide.left() - 1, wide.bottom(), wide.width() + 2, 1);
            };
            while (filled(line())) {
                area += side;
                grew = true;
            }
        }
    }
    return area;
}

QPoint Workbook::find(const QString &text, const QPoint &from, bool backwards)
{
    if (text.isEmpty())
        return { -1, -1 };
    std::vector<QPoint> hits; // row by row, as people read
    std::vector<quint64> keys;
    for (const auto &[key, cell] : page().cells)
        if (!cell.isEmpty())
            keys.push_back(key);
    for (const quint64 key : keys)
        if (shown(columnOf(key), rowOf(key)).contains(text, Qt::CaseInsensitive)
            || input(columnOf(key), rowOf(key)).contains(text, Qt::CaseInsensitive))
            hits.push_back({ columnOf(key), rowOf(key) });
    if (hits.empty())
        return { -1, -1 };
    const auto before = [](const QPoint &a, const QPoint &b) { return a.y() != b.y() ? a.y() < b.y() : a.x() < b.x(); };
    std::ranges::sort(hits, before);
    if (backwards) {
        const auto it = std::lower_bound(hits.begin(), hits.end(), from, before);
        return it == hits.begin() ? hits.back() : *std::prev(it);
    }
    const auto it = std::upper_bound(hits.begin(), hits.end(), from, before);
    return it == hits.end() ? hits.front() : *it;
}

QString Workbook::addressOf(const QRect &r) const
{
    Area a { {}, r.left(), r.top(), r.right(), r.bottom() };
    a.shape = r.height() >= MaxRows           ? Area::Columns
        : r.width() >= MaxColumns             ? Area::Rows
        : r.width() * qint64(r.height()) == 1 ? Area::Cell
                                              : Area::Range;
    return a.name();
}

QRect Workbook::areaOf(const QString &address) const
{
    const auto list = Formulas::areas(u'=' + address.trimmed());
    return list.size() == 1 ? QRect(QPoint(list[0].left, list[0].top), QPoint(list[0].right, list[0].bottom)) : QRect();
}

QString Workbook::sumFor(int column, int row)
{
    const auto number = [&](int c, int r) { return c >= 0 && r >= 0 && value(c, r).type == Value::Number; };
    int first = row;
    while (number(column, first - 1))
        --first;
    if (first < row)
        return u"=SUM(%1)"_s.arg(addressOf({ column, first, 1, row - first }));
    first = column;
    while (number(first - 1, row))
        --first;
    return first < column ? u"=SUM(%1)"_s.arg(addressOf({ first, row, column - first, 1 })) : u"=SUM("_s;
}

QVariantList Workbook::functions() const
{
    QVariantList list;
    for (const Function &f : Formulas::functions())
        list << QVariantMap { { u"name"_s, QString::fromUtf8(f.name) }, { u"hint"_s, QString::fromUtf8(f.hint) } };
    return list;
}

bool Workbook::isFormula(const QString &text) const { return text.size() > 1 && Formulas::parse(text).root; }

bool Workbook::onlyInXlsx()
{
    if (m_sheets.size() > 1)
        return true;
    return std::ranges::any_of(page().cells, [&](const auto &item) {
        const Style &s = styles[item.second.style];
        return !item.second.formula.isEmpty() || s.bold || s.italic || s.color || s.fill || s.align || s.kind == Style::Currency
            || s.kind == Style::Percent;
    });
}

// Editing

Cell Workbook::made(const QString &text, int styleNow)
{
    Cell cell;
    cell.style = styleNow;
    Style style = styles[styleNow];
    if (style.kind == Style::Text) {
        if (!text.isEmpty())
            cell.value = text;
    } else if (text.startsWith(u'=') && text.size() > 1) {
        cell.formula = text;
        cell.parsed = std::make_shared<Formula>(Formulas::parse(text));
        static const QRegularExpression dates(u"^=\\s*(TODAY|DATE)\\([^()]*\\)$"_s, QRegularExpression::CaseInsensitiveOption),
            now(u"^=\\s*NOW\\(\\)$"_s, QRegularExpression::CaseInsensitiveOption);
        if (style.kind == Style::General && (dates.match(text).hasMatch() || now.match(text).hasMatch())) {
            style.kind = now.match(text).hasMatch() ? Style::DateTime : Style::Date;
            cell.style = styleId(style);
        }
    } else if (!text.isEmpty()) {
        Style typed;
        read(text, &cell.value, &typed);
        if (typed.kind != Style::General && typed.kind != style.kind) {
            style.kind = typed.kind;
            style.symbol = typed.symbol;
            style.decimals = typed.decimals;
            cell.style = styleId(style);
        }
    }
    return cell;
}

void Workbook::put(Sheet &sheet, int column, int row, const QString &text, bool decimalComma)
{
    Cell cell;
    if (text.startsWith(u'=') && text.size() > 1) {
        cell = made(text, 0);
        if (!cell.parsed->root) { // "=====" in an exported list
            cell = {};
            cell.value = text;
        }
    } else {
        Style style;
        read(text, &cell.value, &style, decimalComma);
        cell.style = styleId(style);
    }
    place(sheet.cells, cellKey(column, row), cell);
}

void Workbook::apply(const QString &name, const Changes &next)
{
    if (next.isEmpty())
        return;
    auto *change = new CellChange;
    change->setText(name);
    change->book = this;
    change->sheet = m_sheet;
    change->after = next;
    const auto &cells = page().cells;
    for (auto it = next.begin(); it != next.end(); ++it) {
        const auto old = cells.find(it.key());
        change->before[it.key()] = old == cells.end() ? Cell() : old->second;
    }
    m_undo.push(change);
}

void Workbook::setInput(int column, int row, const QString &text)
{
    if (text == input(column, row))
        return;
    const auto it = page().cells.find(cellKey(column, row));
    apply(tr("Typing"), { { cellKey(column, row), made(text, it == page().cells.end() ? 0 : it->second.style) } });
}

void Workbook::setStyle(const QRect &wanted, const QVariantMap &changes)
{
    // whole columns get their format down to a little below the last filled row
    const QRect area = wanted
        & QRect(0, 0, std::max(used().width() + 10, std::min(wanted.right() + 1, 200)),
            std::max(used().height() + 200, std::min(wanted.bottom() + 1, 1000)));
    if (qint64(area.width()) * area.height() > MostCells / 4)
        return;
    Changes next;
    for (int c = area.left(); c <= area.right(); ++c) {
        for (int r = area.top(); r <= area.bottom(); ++r) {
            const auto it = page().cells.find(cellKey(c, r));
            Cell cell = it == page().cells.end() ? Cell() : it->second;
            Style s = styles[cell.style];
            for (auto change = changes.begin(); change != changes.end(); ++change) {
                const QString &key = change.key();
                const QVariant &v = change.value();
                if (key == u"bold")
                    s.bold = v.toBool();
                else if (key == u"italic")
                    s.italic = v.toBool();
                else if (key == u"align")
                    s.align = quint8(v.toInt());
                else if (key == u"color" || key == u"fill")
                    (key == u"fill" ? s.fill : s.color) = v.toString().isEmpty() ? 0 : QColor(v.toString()).rgb();
                else if (key == u"kind")
                    s.kind = Style::Kind(v.toInt()), s.decimals = s.kind == Style::Percent ? 0 : -1;
                else if (key == u"symbol")
                    s.symbol = v.toString();
                else if (key == u"moreDecimals")
                    s.decimals = qint8(std::clamp((s.decimals >= 0                                               ? s.decimals
                                                          : s.kind == Style::Number || s.kind == Style::Currency ? 2
                                                                                                                 : 0)
                            + v.toInt(),
                        0, 10));
            }
            cell.style = styleId(s);
            if (s.kind == Style::Text && cell.value.type == Value::Number && cell.formula.isEmpty())
                cell.value = cell.value.plain();
            next[cellKey(c, r)] = cell;
        }
    }
    apply(tr("Format"), next);
}

void Workbook::clear(const QRect &area)
{
    Changes next;
    walk(page().cells, area, [&](quint64 key, const Cell &cell) {
        if (!cell.isEmpty()) {
            Cell bare;
            bare.style = cell.style;
            next[key] = bare;
        }
        return true;
    });
    apply(tr("Delete"), next);
}

// The clipboard holds plain text for other programs, and the cells themselves for this one
void Workbook::copy(const QRect &wanted, bool cut)
{
    const QRect area = wanted & QRect(QPoint(0, 0), used().expandedTo(QSize(wanted.left() + 1, wanted.top() + 1)));
    QString text;
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out << area << cut;
    for (int r = area.top(); r <= area.bottom(); ++r) {
        for (int c = area.left(); c <= area.right(); ++c) {
            QString t = shown(c, r);
            if (t.contains(u'\n') || t.contains(u'\t') || t.contains(u'"'))
                t = u'"' + t.replace(u'"', u"\"\""_s) + u'"';
            text += (c > area.left() ? u"\t"_s : QString()) + t;
        }
        text += u'\n';
    }
    walk(page().cells, area, [&](quint64 key, const Cell &cell) {
        const Style &s = styles[cell.style];
        out << qint32(columnOf(key)) << qint32(rowOf(key)) << cell.formula << quint8(cell.value.type) << cell.value.number
            << cell.value.text << quint8(s.kind) << s.decimals << s.align << s.bold << s.italic << s.color << s.fill << s.symbol;
        return true;
    });
    auto *mime = new QMimeData;
    mime->setText(text);
    mime->setData(ClipboardType, bytes);
    QGuiApplication::clipboard()->setMimeData(mime);
    if (cut) {
        Changes next;
        walk(page().cells, area, [&](quint64 key, const Cell &) { return next[key] = {}, true; });
        apply(tr("Cut"), next);
    }
}

QRect Workbook::paste(const QRect &selection)
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return {};
    const QPoint at = selection.topLeft();
    Changes next;
    if (mime->hasFormat(ClipboardType)) {
        QDataStream in(mime->data(ClipboardType));
        QRect from;
        bool cut;
        in >> from >> cut;
        if (in.status() != QDataStream::Ok || from.isEmpty() || from.width() > MaxColumns || from.height() > MaxRows)
            return {};
        // one cell fills the selection, a block repeats if the selection is a multiple of it
        const int across = selection.width() % from.width() ? 1 : selection.width() / from.width(),
                  down = selection.height() % from.height() ? 1 : selection.height() / from.height();
        const QRect target = QRect(at, QSize(from.width() * across, from.height() * down)) & QRect(0, 0, MaxColumns, MaxRows);
        if (qint64(target.width()) * target.height() > MostCells / 4)
            return {};
        for (int c = target.left(); c <= target.right(); ++c) // empty cells are pasted too
            for (int r = target.top(); r <= target.bottom(); ++r)
                next[cellKey(c, r)] = {};
        while (!in.atEnd()) {
            qint32 c, r;
            quint8 type, kind;
            Cell cell;
            Style s;
            in >> c >> r >> cell.formula >> type >> cell.value.number >> cell.value.text >> kind >> s.decimals >> s.align
                >> s.bold >> s.italic >> s.color >> s.fill >> s.symbol;
            if (in.status() != QDataStream::Ok || type > Value::Error || kind > Style::Text || !from.contains(c, r))
                return {};
            cell.value.type = Value::Type(type);
            s.kind = Style::Kind(kind);
            cell.style = styleId(s);
            const QString formula = cell.formula;
            for (int i = 0; i < across; ++i) {
                for (int j = 0; j < down; ++j) {
                    const QPoint to = at + QPoint(c, r) - from.topLeft() + QPoint(i * from.width(), j * from.height());
                    if (!target.contains(to))
                        continue;
                    if (!formula.isEmpty()) {
                        cell.formula = cut ? formula : Formulas::shifted(formula, to.x() - c, to.y() - r);
                        cell.parsed = std::make_shared<Formula>(Formulas::parse(cell.formula));
                    }
                    next[cellKey(to.x(), to.y())] = cell;
                }
            }
        }
        apply(tr("Paste"), next);
        return target;
    }
    if (!mime->hasText())
        return {};
    // text: lines and tabs, fields with line breaks in quotes
    const QString text = mime->text().replace(u"\r\n"_s, u"\n"_s);
    int c = at.x(), r = at.y(), widest = c;
    QString field;
    bool quoted = false;
    const auto finish = [&] {
        const auto it = page().cells.find(cellKey(c, r));
        if (c < MaxColumns && r < MaxRows && next.size() < MostCells / 4)
            next[cellKey(c, r)] = made(field, it == page().cells.end() ? 0 : it->second.style);
        field.clear();
        widest = std::max(widest, c);
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text[i];
        if (quoted) {
            if (ch != u'"')
                field += ch;
            else if (i + 1 < text.size() && text[i + 1] == u'"')
                field += text[++i];
            else
                quoted = false;
        } else if (ch == u'"' && field.isEmpty() && text.indexOf(u'"', i + 1) > 0) {
            quoted = true;
        } else if (ch == u'\t' || ch == u'\n') {
            finish();
            c = ch == u'\t' ? c + 1 : at.x();
            r += ch == u'\n';
        } else {
            field += ch;
        }
    }
    if (!field.isEmpty() || c > at.x())
        finish();
    else
        --r;
    apply(tr("Paste"), next);
    return QRect(at, QPoint(std::min(widest, MaxColumns - 1), std::clamp(r, at.y(), MaxRows - 1)));
}

// Continues a block: 1, 2 → 3, 4; a date → the next days; formulas move along; the rest repeats
void Workbook::fill(const QRect &from, const QRect &to)
{
    if (from == to || !to.contains(from) || qint64(to.width()) * to.height() > MostCells / 4)
        return;
    const bool down = to.height() > from.height();
    const int length = down ? from.height() : from.width();
    Changes next;
    for (int line = down ? from.left() : from.top(); line <= (down ? from.right() : from.bottom()); ++line) {
        const auto key = [&](int i) { return down ? cellKey(line, i) : cellKey(i, line); };
        const int start = down ? from.top() : from.left();
        std::vector<Cell> source;
        for (int i = 0; i < length; ++i) {
            const auto it = page().cells.find(key(start + i));
            source.push_back(it == page().cells.end() ? Cell() : it->second);
        }
        bool series
            = std::ranges::all_of(source, [](const Cell &c) { return c.formula.isEmpty() && c.value.type == Value::Number; });
        const bool date = series && styles[source[0].style].kind == Style::Date;
        const double step = length > 1 && series ? source[1].value.number - source[0].value.number : 1;
        series = series && (length > 1 || date);
        for (int i = 2; i < length; ++i)
            series = series
                && std::abs(source[i].value.number - source[i - 1].value.number - step) < 1e-9 * std::max(1.0, std::abs(step));
        for (int i = down ? to.top() : to.left(); i <= (down ? to.bottom() : to.right()); ++i) {
            if (i >= start && i < start + length)
                continue;
            const int distance = i - start, index = ((distance % length) + length) % length;
            Cell cell = source[index];
            if (series)
                cell.value = Value(QLocale::c().toDouble(Value(source[0].value.number + step * distance).plain()));
            if (!cell.formula.isEmpty()) {
                cell.formula = Formulas::shifted(cell.formula, down ? 0 : distance - index, down ? distance - index : 0);
                cell.parsed = std::make_shared<Formula>(Formulas::parse(cell.formula));
                cell.calculated = 0;
            }
            next[key(i)] = cell;
        }
    }
    apply(tr("Fill"), next);
}

void Workbook::restructure(const QString &name, const std::function<void(QList<Sheet> &)> &change, int show)
{
    auto *command = new BookChange;
    command->setText(name);
    command->book = this;
    command->before = command->after = m_sheets;
    command->sheetBefore = m_sheet;
    command->sheetAfter = show;
    change(command->after);
    m_undo.push(command);
}

void Workbook::insert(bool columns, int at, int count)
{
    const int limit = columns ? MaxColumns : MaxRows;
    if (!count || at < 0 || at >= limit || std::abs(count) > limit - at)
        return;
    const QString here = page().name;
    const int gone = std::max(0, -count);
    restructure(
        count > 0 ? tr("Insert") : tr("Delete"),
        [&](QList<Sheet> &sheets) {
            std::map<quint64, Cell> moved;
            for (auto &[key, cell] : sheets[m_sheet].cells) {
                int c = columnOf(key), r = rowOf(key);
                int &i = columns ? c : r;
                if (i >= at + gone)
                    i += count;
                else if (i >= at && gone)
                    continue;
                if (i < limit)
                    moved[cellKey(c, r)] = cell;
            }
            sheets[m_sheet].cells = std::move(moved);
            if (columns) {
                QMap<int, double> widths;
                for (auto it = sheets[m_sheet].widths.begin(); it != sheets[m_sheet].widths.end(); ++it)
                    if (it.key() < at || it.key() >= at + gone)
                        widths[it.key() < at ? it.key() : it.key() + count] = it.value();
                sheets[m_sheet].widths = widths;
            }
            for (int i = 0; i < sheets.size(); ++i) {
                for (auto &[key, cell] : sheets[i].cells) {
                    if (cell.formula.isEmpty())
                        continue;
                    const QString formula = Formulas::rewrite(cell.formula, [&](Area &a) {
                        if (a.sheet.isEmpty() ? i != m_sheet : a.sheet.compare(here, Qt::CaseInsensitive) != 0)
                            return;
                        if (a.shape == (columns ? Area::Rows : Area::Columns))
                            return;
                        int &first = columns ? a.left : a.top, &last = columns ? a.right : a.bottom;
                        if (count > 0) {
                            first += first >= at ? count : 0;
                            last += last >= at ? count : 0;
                        } else {
                            first = first >= at + gone ? first - gone : std::min(first, at);
                            last = last >= at + gone ? last - gone : std::min(last, at - 1);
                        }
                        a.broken = last < first || last >= limit;
                    });
                    if (formula != cell.formula) {
                        cell.formula = formula;
                        cell.parsed = std::make_shared<Formula>(Formulas::parse(formula));
                    }
                }
            }
        },
        m_sheet);
}

void Workbook::sort(const QRect &wanted, int column, bool ascending)
{
    QRect area = (wanted.width() * qint64(wanted.height()) == 1 ? region(wanted.left(), wanted.top()) : wanted)
        & QRect(QPoint(0, 0), used());
    // names above the columns stay where they are
    bool names = area.height() > 1, differs = false;
    for (int c = area.left(); c <= area.right() && names; ++c) {
        names = value(c, area.top()).type == Value::Text || value(c, area.top()).type == Value::Empty;
        differs |= value(c, area.top() + 1).type != Value::Text || styleOf(c, area.top()).bold != styleOf(c, area.top() + 1).bold;
    }
    if (names && differs)
        area.setTop(area.top() + 1);
    if (area.height() < 2)
        return;
    std::vector<std::pair<Value, int>> rows;
    for (int r = area.top(); r <= area.bottom(); ++r)
        rows.emplace_back(value(column, r), r);
    std::ranges::stable_sort(rows, [&](const auto &a, const auto &b) {
        const Value &x = a.first, &y = b.first;
        if (x.type == Value::Empty || y.type == Value::Empty)
            return x.type != Value::Empty && y.type == Value::Empty; // empty ones last in both directions
        if (x.type != y.type)
            return ascending ? x.type < y.type : y.type < x.type;
        const int d = x.type == Value::Text ? QString::localeAwareCompare(x.text, y.text)
            : x.number < y.number           ? -1
                                            : x.number > y.number;
        return ascending ? d < 0 : d > 0;
    });
    Changes next;
    for (int i = 0; i < int(rows.size()); ++i) {
        const int to = area.top() + i, from = rows[i].second;
        if (to == from)
            continue;
        for (int c = area.left(); c <= area.right(); ++c) {
            const auto it = page().cells.find(cellKey(c, from));
            Cell cell = it == page().cells.end() ? Cell() : it->second;
            if (!cell.formula.isEmpty()) {
                cell.formula = Formulas::shifted(cell.formula, 0, to - from);
                cell.parsed = std::make_shared<Formula>(Formulas::parse(cell.formula));
                cell.calculated = 0;
            }
            next[cellKey(c, to)] = cell;
        }
    }
    apply(tr("Sort"), next);
}

void Workbook::addSheet()
{
    int n = int(m_sheets.size()) + 1;
    while (sheetNamed(tr("Sheet %1").arg(n)) >= 0)
        ++n;
    restructure(
        tr("New sheet"), [&](QList<Sheet> &sheets) { sheets << Sheet { tr("Sheet %1").arg(n), {}, {} }; }, int(m_sheets.size()));
}

void Workbook::removeSheet(int index)
{
    if (m_sheets.size() > 1)
        restructure(
            tr("Delete sheet"), [&](QList<Sheet> &sheets) { sheets.removeAt(index); }, std::max(0, m_sheet - (index <= m_sheet)));
}

bool Workbook::renameSheet(int index, const QString &wanted)
{
    const QString name = wanted.trimmed(), old = m_sheets[index].name;
    static const QRegularExpression wrong(u"[\\\\/?*\\[\\]:]|^'|'$"_s);
    if (name == old)
        return true;
    if (name.isEmpty() || name.size() > 31 || wrong.match(name).hasMatch())
        return fail(tr("A sheet name has up to 31 characters, without \\ / ? * [ ] :"));
    if (const int other = sheetNamed(name); other >= 0 && other != index)
        return fail(tr("There already is a sheet called “%1”.").arg(name));
    restructure(
        tr("Rename sheet"),
        [&](QList<Sheet> &sheets) {
            sheets[index].name = name;
            for (Sheet &sheet : sheets) {
                for (auto &[key, cell] : sheet.cells) {
                    if (!cell.formula.contains(u'!'))
                        continue;
                    cell.formula = Formulas::rewrite(cell.formula, [&](Area &a) {
                        if (a.sheet.compare(old, Qt::CaseInsensitive) == 0)
                            a.sheet = name;
                    });
                    cell.parsed = std::make_shared<Formula>(Formulas::parse(cell.formula));
                }
            }
        },
        m_sheet);
    return true;
}

void Workbook::setWidth(int column, double width)
{
    m_sheets[m_sheet].widths[column] = std::clamp(width, 24.0, 800.0);
    m_undo.resetClean(); // worth saving, not worth an undo step
    emit changed();
}

// Files

void Workbook::clearAll()
{
    m_sheets = { Sheet { tr("Sheet %1").arg(1), {}, {} } };
    styles = { {} };
    m_undo.clear();
    m_url.clear();
    m_losses.clear();
    m_separator = u',';
    m_sheet = 0;
    touch();
    emit sheetChanged();
    emit urlChanged();
}

bool Workbook::load(const QUrl &url)
{
    const QFileInfo file(url.toLocalFile());
    if (!file.isFile())
        return fail(tr("“%1” does not exist.").arg(url.fileName()));
    if (!file.isReadable())
        return fail(tr("You do not have permission to open “%1”.").arg(url.fileName()));
    if (file.size() > LargestFile)
        return fail(tr("“%1” is too large. Sheets opens files up to 200 MB.").arg(url.fileName()));
    QList<Sheet> old;
    old.swap(m_sheets);
    const QList<Style> oldStyles = styles;
    styles = { {} };
    QString error;
    QStringList losses;
    QFile start(file.filePath());
    const bool zipped = start.open(QIODevice::ReadOnly) && start.read(2) == "PK";
    start.close();
    if (!(zipped ? XlsxIo::load(file.filePath(), this, &losses, &error) : readCsv(file.filePath(), &error))) {
        m_sheets.swap(old);
        styles = oldStyles;
        return fail(error);
    }
    m_undo.clear();
    m_url = url;
    m_losses = losses;
    m_sheet = 0;
    touch();
    emit sheetChanged();
    emit urlChanged();
    return true;
}

bool Workbook::save(const QUrl &url)
{
    const QString path = url.toLocalFile();
    const QString suffix = QFileInfo(path).suffix().toLower();
    QString error;
    if (!(suffix == u"csv" || suffix == u"tsv" || suffix == u"txt" ? writeCsv(path, &error) : XlsxIo::save(path, this, &error)))
        return fail(error);
    m_undo.setClean();
    m_url = url;
    m_losses.clear();
    emit urlChanged();
    return true;
}

bool Workbook::readCsv(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return false;
    }
    const QByteArray bytes = file.readAll();
    const auto encoding = QStringConverter::encodingForData(bytes);
    QStringDecoder decoder(encoding.value_or(QStringConverter::Utf8));
    QString text = decoder(bytes);
    if (decoder.hasError() && !encoding) // older programs in Central Europe
        text = QStringDecoder("windows-1250")(bytes);
    if (text.contains(QChar::Null)) {
        *error = tr("“%1” is not a table that Sheets can read.").arg(QFileInfo(path).fileName());
        return false;
    }
    text.remove(u'\r');

    // the separator is the one that is used most in the first lines, outside quotes
    QHash<QChar, int> seen;
    bool quoted = false;
    for (qsizetype i = 0, lines = 0; i < text.size() && lines < 10; ++i) {
        quoted ^= text[i] == u'"';
        if (!quoted && QStringView(u",;\t|").contains(text[i]))
            ++seen[text[i]];
        lines += !quoted && text[i] == u'\n';
    }
    m_separator = u',';
    for (const QChar c : { u';', u'\t', u'|' })
        if (seen[c] > seen[m_separator])
            m_separator = c;

    Sheet sheet { QFileInfo(path).completeBaseName().left(31).replace(QRegularExpression(u"[\\\\/?*\\[\\]:']"_s), u" "_s), {},
        {} };
    if (sheet.name.trimmed().isEmpty())
        sheet.name = tr("Sheet %1").arg(1);
    int c = 0, r = 0;
    QString field;
    QMap<int, qsizetype> longest;
    const auto finish = [&] {
        if (!field.isEmpty() && c < MaxColumns) {
            put(sheet, c, r, field, m_separator == u';');
            longest[c] = std::max(longest[c], field.size());
        }
        field.clear();
    };
    quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text[i];
        if (quoted) {
            if (ch != u'"')
                field += ch;
            else if (i + 1 < text.size() && text[i + 1] == u'"')
                field += text[++i];
            else
                quoted = false;
        } else if (ch == u'"' && field.isEmpty()) {
            quoted = true;
        } else if (ch == m_separator) {
            finish();
            ++c;
        } else if (ch == u'\n') {
            finish();
            c = 0;
            if (++r >= MaxRows || sheet.cells.size() > MostCells) {
                *error = tr("“%1” has too many rows for a table.").arg(QFileInfo(path).fileName());
                return false;
            }
        } else {
            field += ch;
        }
    }
    finish();
    for (auto it = longest.begin(); it != longest.end(); ++it)
        if (it.value() > 12)
            sheet.widths[it.key()] = std::min(320.0, it.value() * 7.5 + 20);
    m_sheets = { sheet };
    return true;
}

bool Workbook::writeCsv(const QString &path, QString *error)
{
    const QSize size = used();
    QString text;
    for (int r = 0; r < size.height(); ++r) {
        for (int c = 0; c < size.width(); ++c) {
            const Value v = value(c, r);
            const Style &s = styleOf(c, r);
            QString t = v.plain();
            if (const QDateTime time = Formulas::toDate(v.number);
                v.type == Value::Number && time.isValid() && (s.kind == Style::Date || s.kind == Style::DateTime))
                t = s.kind == Style::Date ? time.date().toString(Qt::ISODate) : time.toString(u"yyyy-MM-dd HH:mm"_s);
            else if (v.type == Value::Number && m_separator == u';')
                t.replace(u'.', u',');
            if (t.contains(m_separator) || t.contains(u'"') || t.contains(u'\n'))
                t = u'"' + t.replace(u'"', u"\"\""_s) + u'"';
            text += (c ? QString(m_separator) : QString()) + t;
        }
        text += u'\n';
    }
    const QByteArray bytes = text.toUtf8();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        *error = tr("“%1” could not be saved: %2").arg(QFileInfo(path).fileName(), file.errorString());
        return false;
    }
    return true;
}
