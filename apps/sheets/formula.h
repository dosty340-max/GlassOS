#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <functional>
#include <memory>

// Columns and rows count from 0 everywhere in the code, the limits are those of .xlsx
constexpr int MaxColumns = 16384, MaxRows = 1048576;

struct Value {
    enum Type : quint8 { Empty, Number, Text, Bool, Error };
    Type type = Empty;
    double number = 0;
    QString text;
    Value() = default;
    Value(double n);
    Value(int n) : Value(double(n)) { }
    Value(const QString &t) : type(Text), text(t) { }
    static Value boolean(bool b);
    static Value error(const char *name);
    bool operator==(const Value &) const = default;
    bool isError() const { return type == Error; }
    QString plain() const; // as text in a formula: 1.5, TRUE
};

// A1, $A$1, A1:B9, A:A, 1:3, each with an optional sheet name in front
struct Area {
    QString sheet;
    int left = 0, top = 0, right = 0, bottom = 0;
    bool fixedLeft = false, fixedTop = false, fixedRight = false, fixedBottom = false;
    enum Shape : quint8 { Cell, Range, Columns, Rows } shape = Cell;
    bool broken = false; // points outside the sheet: #REF!
    qsizetype start = 0, length = 0; // where it stands in the formula
    QString name() const;
};

struct Node;
struct Formula {
    std::shared_ptr<const Node> root; // empty if the text is not a formula that makes sense
    QList<Area> areas;
    bool unknown = false; // uses a function that Sheets does not have
};

struct Source { // where a formula finds its cells
    virtual ~Source() = default;
    virtual Value cell(const Area &area) = 0;
    // filled cells only, column by column; stops when the function returns false. False if there is no such sheet
    virtual bool each(const Area &area, const std::function<bool(int column, int row, const Value &)> &use) = 0;
};

struct Function {
    const char *name, *hint;
    int least, most; // number of arguments
};

namespace Formulas {
Formula parse(const QString &text); // with or without the "="
Value evaluate(const Formula &formula, Source &source);
QList<Area> areas(const QString &text); // also in unfinished formulas
QString rewrite(const QString &text, const std::function<void(Area &)> &change);
QString shifted(const QString &text, int columns, int rows); // what pasting does to relative references
QString columnName(int column);
QList<Function> functions();

double fromDate(const QDateTime &time);
QDateTime toDate(double serial);
bool number(const QString &text, double *out);
}
