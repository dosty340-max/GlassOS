#include "formula.h"

#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace Qt::StringLiterals;

Value::Value(double n) : type(std::isfinite(n) ? Number : Error), number(std::isfinite(n) ? n : 0)
{
    if (type == Error)
        text = u"#NUM!"_s;
}
Value Value::boolean(bool b)
{
    Value v(b ? 1.0 : 0.0);
    v.type = Bool;
    return v;
}
Value Value::error(const char *name)
{
    Value v;
    v.type = Error;
    v.text = QString::fromLatin1(name);
    return v;
}
QString Value::plain() const
{
    if (type == Number)
        return QLocale::c().toString(number, 'g', 15).remove(u'+');
    return type == Bool ? (number ? u"TRUE"_s : u"FALSE"_s) : text;
}

QString Formulas::columnName(int column)
{
    QString name;
    for (++column; column > 0; column = (column - 1) / 26)
        name.prepend(QChar(u'A' + (column - 1) % 26));
    return name;
}

QString Area::name() const
{
    if (broken)
        return u"#REF!"_s;
    QString prefix;
    if (!sheet.isEmpty()) {
        static const QRegularExpression simple(u"^[\\p{L}_][\\p{L}\\d_]*$"_s);
        prefix = simple.match(sheet).hasMatch() ? sheet + u'!' : u'\'' + QString(sheet).replace(u'\'', u"''"_s) + u"'!"_s;
    }
    const auto column = [](int c, bool fixed) { return (fixed ? u"$"_s : QString()) + Formulas::columnName(c); };
    const auto row = [](int r, bool fixed) { return (fixed ? u"$"_s : QString()) + QString::number(r + 1); };
    switch (shape) {
    case Cell:
        return prefix + column(left, fixedLeft) + row(top, fixedTop);
    case Range:
        return prefix + column(left, fixedLeft) + row(top, fixedTop) + u':' + column(right, fixedRight)
            + row(bottom, fixedBottom);
    case Columns:
        return prefix + column(left, fixedLeft) + u':' + column(right, fixedRight);
    default:
        return prefix + row(top, fixedTop) + u':' + row(bottom, fixedBottom);
    }
}

double Formulas::fromDate(const QDateTime &time)
{
    return QDate(1899, 12, 30).daysTo(time.date()) + time.time().msecsSinceStartOfDay() / 86400000.0;
}
QDateTime Formulas::toDate(double serial)
{
    if (!(serial >= 0 && serial < 2958466)) // the year 9999
        return {};
    const double day = std::floor(serial);
    const int seconds = int(std::round((serial - day) * 86400));
    return QDateTime(QDate(1899, 12, 30).addDays(qint64(day) + seconds / 86400), QTime(0, 0).addSecs(seconds % 86400));
}

bool Formulas::number(const QString &text, double *out)
{
    const QString t = text.trimmed();
    if (t.isEmpty() || !(t[0].isDigit() || QStringView(u"+-.,").contains(t[0]))) // no "inf", no "nan"
        return false;
    bool ok = false;
    *out = QLocale::c().toDouble(t, &ok);
    if (!ok)
        *out = QLocale().toDouble(t, &ok);
    if (!ok && t.count(u',') == 1 && !t.contains(u'.'))
        *out = QLocale::c().toDouble(QString(t).replace(u',', u'.'), &ok);
    return ok && std::isfinite(*out);
}

// Reading

struct Node {
    enum Kind { Literal, Place, Minus, Percent, Binary, Call, Missing } kind = Literal;
    Value value;
    Area area;
    QString name; // operator or function
    std::vector<std::unique_ptr<Node>> args;
};

namespace {
struct Token {
    enum Kind { End, Literal, Place, Name, Operator } kind = End;
    QString text;
    Value value;
    Area area;
};

int columnNumber(QStringView letters)
{
    int n = 0;
    for (const QChar c : letters)
        n = n * 26 + (c.toUpper().unicode() - u'A' + 1);
    return n - 1;
}

std::optional<QList<Token>> tokens(const QString &text, bool lenient = false)
{
    static const QRegularExpression space(u"\\s+"_s), numeral(u"(\\d+\\.?\\d*|\\.\\d+)([eE][+-]?\\d+)?"_s),
        quoted(u"\"((?:[^\"]|\"\")*)\""_s), sheet(u"(?:'((?:[^']|'')+)'|([\\p{L}_][\\p{L}\\d_.]*))!"_s),
        cells(u"(\\$?)([A-Za-z]{1,3})(\\$?)(\\d{1,7})(?::(\\$?)([A-Za-z]{1,3})(\\$?)(\\d{1,7}))?(?![\\p{L}\\d_(.!])"_s),
        columns(u"(\\$?)([A-Za-z]{1,3}):(\\$?)([A-Za-z]{1,3})(?![\\p{L}\\d_(.!])"_s),
        rows(u"(\\$?)(\\d{1,7}):(\\$?)(\\d{1,7})(?![\\p{L}\\d_(.!])"_s), word(u"[\\p{L}_][\\p{L}\\d_.]*"_s),
        error(u"#(REF!|DIV/0!|VALUE!|NAME\\?|N/A|NUM!|NULL!|CYCLE!)"_s), sign(u"<=|>=|<>|[-+*/^&=<>%(),;]"_s);
    QList<Token> list;
    qsizetype i = text.startsWith(u'=') ? 1 : 0;
    QRegularExpressionMatch m;
    const auto at = [&](const QRegularExpression &what) {
        m = what.match(text, i, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
        return m.hasMatch();
    };
    while (i < text.size()) {
        if (at(space)) {
            i = m.capturedEnd();
            continue;
        }
        Token t;
        const qsizetype start = i;
        if (at(sheet)) {
            t.area.sheet = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1).replace(u"''"_s, u"'"_s);
            i = m.capturedEnd();
        }
        Area &a = t.area;
        const bool named = i > start;
        if (at(cells)) {
            a.fixedLeft = a.fixedRight = !m.capturedView(1).isEmpty();
            a.left = a.right = columnNumber(m.capturedView(2));
            a.fixedTop = a.fixedBottom = !m.capturedView(3).isEmpty();
            a.top = a.bottom = m.capturedView(4).toInt() - 1;
            if (m.lastCapturedIndex() > 4) {
                a.shape = Area::Range;
                a.fixedRight = !m.capturedView(5).isEmpty();
                a.right = columnNumber(m.capturedView(6));
                a.fixedBottom = !m.capturedView(7).isEmpty();
                a.bottom = m.capturedView(8).toInt() - 1;
            }
            t.kind = Token::Place;
        } else if (at(columns)) {
            a = { a.sheet, columnNumber(m.capturedView(2)), 0, columnNumber(m.capturedView(4)), MaxRows - 1,
                !m.capturedView(1).isEmpty(), true, !m.capturedView(3).isEmpty(), true, Area::Columns };
            t.kind = Token::Place;
        } else if (at(rows)) {
            a = { a.sheet, 0, m.capturedView(2).toInt() - 1, MaxColumns - 1, m.capturedView(4).toInt() - 1, true,
                !m.capturedView(1).isEmpty(), true, !m.capturedView(3).isEmpty(), Area::Rows };
            t.kind = Token::Place;
        } else if (at(error)) {
            t.kind = Token::Literal;
            t.value = Value::error(m.captured().toLatin1().constData());
        } else if (named) {
            if (!lenient)
                return {};
            continue;
        } else if (at(numeral)) {
            t.kind = Token::Literal;
            t.value = Value(m.captured().toDouble());
        } else if (at(quoted)) {
            t.kind = Token::Literal;
            t.value = Value(m.captured(1).replace(u"\"\""_s, u"\""_s));
        } else if (at(word)) {
            t.kind = Token::Name;
            t.text = m.captured().toUpper();
        } else if (at(sign)) {
            t.kind = Token::Operator;
            t.text = m.captured();
        } else {
            if (!lenient)
                return {};
            ++i;
            continue;
        }
        i = m.capturedEnd();
        if (t.kind == Token::Place) {
            if (a.left > a.right) {
                std::swap(a.left, a.right);
                std::swap(a.fixedLeft, a.fixedRight);
            }
            if (a.top > a.bottom) {
                std::swap(a.top, a.bottom);
                std::swap(a.fixedTop, a.fixedBottom);
            }
            a.broken = a.top < 0 || a.right >= MaxColumns || a.bottom >= MaxRows;
            a.start = start;
            a.length = i - start;
        }
        list << t;
    }
    return list;
}

struct Entry {
    Function info;
    std::function<Value(const Node &, Source &)> run;
};
const QList<Entry> &library();
const Entry *entry(const QString &name)
{
    static const QHash<QString, const Entry *> byName = [] {
        QHash<QString, const Entry *> map;
        for (const Entry &e : library())
            map[QString::fromLatin1(e.info.name)] = &e;
        return map;
    }();
    return byName.value(name);
}

class Parser {
public:
    explicit Parser(QList<Token> list, Formula &formula) : m_tokens(std::move(list)), m_formula(formula) { }
    std::unique_ptr<Node> all()
    {
        auto node = expression(0);
        return node && m_at == m_tokens.size() ? std::move(node) : nullptr;
    }

private:
    const Token &peek() const
    {
        static const Token end;
        return m_at < m_tokens.size() ? m_tokens[m_at] : end;
    }
    bool take(QStringView sign)
    {
        if (peek().kind != Token::Operator || peek().text != sign)
            return false;
        ++m_at;
        return true;
    }
    static int strength(const QString &op)
    {
        static const QHash<QString, int> levels { { u"="_s, 1 }, { u"<>"_s, 1 }, { u"<"_s, 1 }, { u">"_s, 1 }, { u"<="_s, 1 },
            { u">="_s, 1 }, { u"&"_s, 2 }, { u"+"_s, 3 }, { u"-"_s, 3 }, { u"*"_s, 4 }, { u"/"_s, 4 }, { u"^"_s, 5 } };
        return levels.value(op);
    }
    std::unique_ptr<Node> expression(int least)
    {
        if (++m_depth > 100) // brackets in brackets in …
            return nullptr;
        auto left = single();
        while (left && peek().kind == Token::Operator) {
            const QString op = peek().text;
            if (strength(op) <= least)
                break;
            ++m_at;
            auto node = std::make_unique<Node>();
            node->kind = Node::Binary;
            node->name = op;
            auto right = expression(strength(op));
            if (!right)
                return nullptr;
            node->args.push_back(std::move(left));
            node->args.push_back(std::move(right));
            left = std::move(node);
        }
        --m_depth;
        return left;
    }
    std::unique_ptr<Node> single()
    {
        auto node = std::make_unique<Node>();
        bool minus = false;
        while (peek().kind == Token::Operator && (peek().text == u"-" || peek().text == u"+"))
            minus ^= m_tokens[m_at++].text == u"-";
        const Token t = peek();
        if (take(u"(")) {
            node = expression(0);
            if (!node || !take(u")"))
                return nullptr;
        } else if (t.kind == Token::Literal) {
            ++m_at;
            node->value = t.value;
        } else if (t.kind == Token::Place) {
            ++m_at;
            node->kind = Node::Place;
            node->area = t.area;
            m_formula.areas << t.area;
        } else if (t.kind == Token::Name) {
            ++m_at;
            if (take(u"(")) {
                node->kind = Node::Call;
                node->name = t.text;
                if (node->name.startsWith(u"_XLFN."))
                    node->name.remove(0, 6);
                while (!take(u")")) {
                    if (!node->args.empty() && !(take(u",") || take(u";")))
                        return nullptr;
                    const QString &next = peek().text;
                    if (peek().kind == Token::Operator && (next == u"," || next == u";" || next == u")")) {
                        if (next == u")" && node->args.empty())
                            continue;
                        node->args.push_back(std::make_unique<Node>());
                        node->args.back()->kind = Node::Missing;
                    } else if (auto arg = expression(0)) {
                        node->args.push_back(std::move(arg));
                    } else {
                        return nullptr;
                    }
                }
                const Entry *e = entry(node->name);
                if (!e)
                    m_formula.unknown = true;
                else if (int(node->args.size()) < e->info.least || int(node->args.size()) > e->info.most)
                    return nullptr;
            } else if (t.text == u"TRUE" || t.text == u"FALSE") {
                node->value = Value::boolean(t.text == u"TRUE");
            } else {
                node->value = Value::error("#NAME?");
                m_formula.unknown = true; // a named range
            }
        } else {
            return nullptr;
        }
        const auto wrap = [&](Node::Kind kind) {
            auto outer = std::make_unique<Node>();
            outer->kind = kind;
            outer->args.push_back(std::move(node));
            node = std::move(outer);
        };
        if (minus) // before ^ and %, the way spreadsheets do it: -2^2 is 4
            wrap(Node::Minus);
        while (take(u"%"))
            wrap(Node::Percent);
        return node;
    }
    QList<Token> m_tokens;
    Formula &m_formula;
    qsizetype m_at = 0;
    int m_depth = 0;
};

// Calculating

Value run(const Node &node, Source &source);

// The number in a value, or an error in `fault`
double toNumber(const Value &v, Value *fault)
{
    double n = v.number;
    if (v.isError())
        *fault = v;
    else if (v.type == Value::Text && !Formulas::number(v.text, &n))
        *fault = Value::error("#VALUE!");
    return n;
}

int compare(const Value &a, const Value &b)
{
    const auto blank = [](const Value &v, const Value &other) {
        return v.type != Value::Empty ? v : other.type == Value::Text ? Value(QString()) : Value(0.0);
    };
    const Value x = blank(a, b), y = blank(b, a);
    if (x.type != y.type)
        return x.type < y.type ? -1 : 1;
    if (x.type == Value::Text)
        return QString::compare(x.text, y.text, Qt::CaseInsensitive);
    if (std::abs(x.number - y.number) <= 1e-15 * std::max(std::abs(x.number), std::abs(y.number))) // 0.1+0.2 equals 0.3
        return 0;
    return x.number < y.number ? -1 : x.number > y.number;
}

Value binary(const QString &op, const Value &a, const Value &b)
{
    if (a.isError())
        return a;
    if (b.isError())
        return b;
    if (op == u"&")
        return a.plain() + b.plain();
    const QChar c = op[0];
    if (c == u'=' || c == u'<' || c == u'>') {
        const int d = compare(a, b);
        return Value::boolean(op == u"=" ? !d
                : op == u"<>"            ? d
                : op == u"<"             ? d < 0
                : op == u">"             ? d > 0
                : op == u"<="            ? d <= 0
                                         : d >= 0);
    }
    Value fault;
    const double x = toNumber(a, &fault), y = toNumber(b, &fault);
    if (fault.isError())
        return fault;
    if (c == u'/')
        return y == 0 ? Value::error("#DIV/0!") : Value(x / y);
    if (c == u'^')
        return std::pow(x, y);
    const double r = c == u'+' ? x + y : c == u'-' ? x - y : x * y;
    // 0.3-0.1-0.2 is nothing, not -2.8e-17
    return (c == u'+' || c == u'-') && std::abs(r) < 1e-15 * std::max(std::abs(x), std::abs(y)) * 4 ? Value(0.0) : Value(r);
}

Value run(const Node &node, Source &source)
{
    switch (node.kind) {
    case Node::Literal:
        return node.value;
    case Node::Missing:
        return {};
    case Node::Place:
        if (node.area.broken)
            return Value::error("#REF!");
        return node.area.shape == Area::Cell ? source.cell(node.area) : Value::error("#VALUE!");
    case Node::Binary:
        return binary(node.name, run(*node.args[0], source), run(*node.args[1], source));
    case Node::Minus:
    case Node::Percent: {
        Value fault;
        const double n = toNumber(run(*node.args[0], source), &fault);
        return fault.isError() ? fault : Value(node.kind == Node::Minus ? -n : n / 100);
    }
    case Node::Call: {
        const Entry *e = entry(node.name);
        return e ? e->run(node, source) : Value::error("#NAME?");
    }
    }
    return {};
}

// Everything an argument holds. Cells come one by one, other things as they are.
Value each(const Node &arg, Source &source, const std::function<void(const Value &, bool inCell)> &use)
{
    if (arg.kind != Node::Place) {
        const Value v = run(arg, source);
        use(v, false);
        return v.isError() ? v : Value();
    }
    if (arg.area.broken)
        return Value::error("#REF!");
    Value fault;
    const bool there = source.each(arg.area, [&](int, int, const Value &v) {
        if (v.isError() && !fault.isError())
            fault = v;
        use(v, true);
        return true;
    });
    return there ? fault : Value::error("#REF!");
}

// All numbers of all arguments, as SUM understands them: text inside cells does not count
Value numbers(const Node &call, Source &source, std::vector<double> *list)
{
    Value fault;
    for (const auto &arg : call.args) {
        const Value bad = each(*arg, source, [&](const Value &v, bool inCell) {
            if (v.type == Value::Number || (!inCell && v.type != Value::Error && v.type != Value::Empty))
                list->push_back(toNumber(v, &fault));
        });
        if (bad.isError())
            return bad;
    }
    return fault;
}

// ">5", "<>done", "A*"
class Condition {
public:
    explicit Condition(const Value &v) : m_value(v)
    {
        if (v.type != Value::Text)
            return;
        QString t = v.text;
        for (const QString &op : { u"<="_s, u">="_s, u"<>"_s, u"<"_s, u">"_s, u"="_s }) {
            if (t.startsWith(op)) {
                m_op = op;
                t.remove(0, op.size());
                break;
            }
        }
        double n;
        m_value = Formulas::number(t, &n) ? Value(n) : Value(t);
        if (t.contains(u'*') || t.contains(u'?'))
            m_pattern = QRegularExpression(
                QRegularExpression::wildcardToRegularExpression(t, QRegularExpression::NonPathWildcardConversion),
                QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    }
    bool operator()(const Value &v) const
    {
        const bool negative = m_op == u"<>";
        if (v.isError())
            return false;
        if (m_pattern)
            return (v.type == Value::Text && m_pattern->match(v.text).hasMatch()) != negative;
        if (v.type == Value::Empty)
            return negative ? !m_value.text.isEmpty() || m_value.type != Value::Text
                            : m_value.type == Value::Text && m_value.text.isEmpty();
        if (v.type != m_value.type)
            return negative;
        return binary(m_op, v, m_value).number;
    }

private:
    QString m_op = u"="_s;
    Value m_value;
    std::optional<QRegularExpression> m_pattern;
};

// The cells of `values` (empty for a count) whose neighbours satisfy all the pairs of area and condition from argument `first`
Value where(const Node &call, Source &source, size_t first, const Node *values, const std::function<void(const Value &)> &use)
{
    const size_t last = first + (call.args.size() - first) / 2 * 2;
    std::vector<Condition> conditions;
    for (size_t i = first; i < last; i += 2) {
        if (call.args[i]->kind != Node::Place || call.args[i]->area.broken)
            return Value::error("#VALUE!");
        conditions.emplace_back(run(*call.args[i + 1], source));
    }
    if (conditions.empty() || (values && values->kind != Node::Place))
        return Value::error("#VALUE!");
    const Area &base = call.args[first]->area;
    const auto beside = [&](const Area &area, int column, int row) {
        Area one = area;
        one.shape = Area::Cell;
        one.left = one.right = area.left + column - base.left;
        one.top = one.bottom = area.top + row - base.top;
        return source.cell(one);
    };
    qint64 filled = 0, matches = 0;
    const bool there = source.each(base, [&](int column, int row, const Value &v) {
        ++filled;
        bool fits = conditions[0](v);
        for (size_t k = 1; fits && k < conditions.size(); ++k)
            fits = conditions[k](beside(call.args[first + 2 * k]->area, column, row));
        if (fits) {
            ++matches;
            use(values ? beside(values->area, column, row) : v);
        }
        return true;
    });
    if (!there)
        return Value::error("#REF!");
    // empty cells are not visited, but "=" and "<>x" match them
    if (!values && conditions.size() == 1 && conditions[0](Value()))
        for (qint64 rest = qint64(base.right - base.left + 1) * (base.bottom - base.top + 1) - filled;
            rest > 0 && rest <= MaxRows; --rest)
            use(Value());
    return {};
}

double rounded(double n, double digits, double (*how)(double))
{
    const double scale = std::pow(10.0, std::clamp(std::trunc(digits), -300.0, 300.0));
    const double big = n * scale;
    if (!std::isfinite(big) || std::abs(big) > 1e15)
        return n;
    // 1.005 is stored as 1.00499999999999989, people still expect 1.01
    return how(QLocale::c().toDouble(QLocale::c().toString(big, 'g', 15))) / scale;
}

const QList<Entry> &library()
{
    using N = const Node &;
    using S = Source &;
    // functions of plain numbers
    const auto math
        = [](const char *name, const char *hint, int least, int most, std::function<Value(const std::vector<double> &)> f) {
              return Entry { { name, hint, least, most }, [f](N call, S s) -> Value {
                                std::vector<double> x;
                                for (const auto &arg : call.args) {
                                    Value fault;
                                    x.push_back(toNumber(run(*arg, s), &fault));
                                    if (fault.isError())
                                        return fault;
                                }
                                return f(x);
                            } };
          };
    // functions of all the numbers in their arguments
    const auto list = [](const char *name, const char *hint, std::function<Value(std::vector<double> &)> f) {
        return Entry { { name, hint, 1, 255 }, [f](N call, S s) -> Value {
                          std::vector<double> x;
                          const Value fault = numbers(call, s, &x);
                          return fault.isError() ? fault : f(x);
                      } };
    };
    // functions of text
    const auto words = [](const char *name, const char *hint, int least, int most, std::function<Value(const QStringList &)> f) {
        return Entry { { name, hint, least, most }, [f](N call, S s) -> Value {
                          QStringList x;
                          for (const auto &arg : call.args) {
                              const Value v = run(*arg, s);
                              if (v.isError())
                                  return v;
                              x << v.plain();
                          }
                          return f(x);
                      } };
    };
    const auto date = [](const char *name, const char *hint, std::function<double(const QDateTime &)> f) {
        return Entry { { name, hint, 1, 1 }, [f](N call, S s) -> Value {
                          const Value v = run(*call.args[0], s);
                          Value fault;
                          double n = 0;
                          if (const QDate typed = QDate::fromString(v.text, Qt::ISODate);
                              v.type == Value::Text && typed.isValid())
                              n = Formulas::fromDate(typed.startOfDay());
                          else
                              n = toNumber(v, &fault);
                          const QDateTime time = Formulas::toDate(n);
                          return fault.isError() ? fault : time.isValid() ? Value(f(time)) : Value::error("#NUM!");
                      } };
    };
    const auto logic = [](const char *name, const char *hint, bool all) {
        return Entry { { name, hint, 1, 255 }, [all](N call, S s) -> Value {
                          bool result = all, any = false;
                          Value fault;
                          for (const auto &arg : call.args) {
                              const Value bad = each(*arg, s, [&](const Value &v, bool inCell) {
                                  if (v.type == Value::Empty || (inCell && v.type == Value::Text))
                                      return;
                                  const bool yes = toNumber(v, &fault) != 0;
                                  result = all ? result && yes : result || yes;
                                  any = true;
                              });
                              if (bad.isError())
                                  return bad;
                          }
                          return fault.isError() ? fault : any ? Value::boolean(result) : Value::error("#VALUE!");
                      } };
    };
    const auto count = [](const char *name, const char *hint, bool (*counts)(const Value &, bool)) {
        return Entry { { name, hint, 1, 255 }, [counts](N call, S s) -> Value {
                          int n = 0;
                          for (const auto &arg : call.args)
                              each(*arg, s, [&](const Value &v, bool inCell) { n += counts(v, inCell); });
                          return n;
                      } };
    };
    const auto conditional = [](const char *name, const char *hint, int least, int most, size_t first, char result) {
        return Entry { { name, hint, least, most },
            [first, result](N call, S s) -> Value {
                double sum = 0;
                int n = 0;
                Value fault;
                // SUMIFS names the cells to add first, SUMIF last, COUNTIF not at all
                const Node *values = result == 'c' ? nullptr
                    : first                        ? call.args[0].get()
                    : call.args.size() > 2         ? call.args[2].get()
                                                   : call.args[0].get();
                const Value bad = where(call, s, first, values, [&](const Value &v) {
                    if (v.isError())
                        fault = v;
                    if (result == 'c' || v.type == Value::Number)
                        ++n;
                    if (v.type == Value::Number)
                        sum += v.number;
                });
                if (bad.isError() || (fault.isError() && result != 'c'))
                    return bad.isError() ? bad : fault;
                return result == 'c' ? Value(n) : result == 's' ? Value(sum) : n ? Value(sum / n) : Value::error("#DIV/0!");
            } };
    };
    // Where in one row or column: exactly, or the last one that is not larger
    static const auto search = [](const Value &what, const Area &line, S s, bool exact) {
        int found = -1;
        const Condition fits(what);
        s.each(line, [&](int column, int row, const Value &v) {
            const int at = line.left == line.right ? row - line.top : column - line.left;
            if (exact ? (what.type == Value::Text ? fits(v) : v.type == what.type && compare(v, what) == 0)
                      : v.type == what.type && compare(v, what) <= 0) {
                found = at;
                return !exact;
            }
            return true;
        });
        return found;
    };
    const auto lookup = [](const char *name, const char *hint, bool vertical) {
        return Entry { { name, hint, 3, 4 }, [vertical](N call, S s) -> Value {
                          const Value what = run(*call.args[0], s), index = run(*call.args[2], s);
                          if (what.isError() || index.isError())
                              return what.isError() ? what : index;
                          if (call.args[1]->kind != Node::Place || index.type != Value::Number)
                              return Value::error("#VALUE!");
                          Area table = call.args[1]->area, line = table;
                          const int step = int(index.number) - 1;
                          if (step < 0 || step > (vertical ? table.right - table.left : table.bottom - table.top))
                              return Value::error("#REF!");
                          (vertical ? line.right : line.bottom) = vertical ? line.left : line.top;
                          const bool exact = call.args.size() > 3 && run(*call.args[3], s).number == 0;
                          const int at = search(what, line, s, exact);
                          if (at < 0)
                              return Value::error("#N/A");
                          table.left = table.right = table.left + (vertical ? step : at);
                          table.top = table.bottom = table.top + (vertical ? at : step);
                          table.shape = Area::Cell;
                          return s.cell(table);
                      } };
    };
    const auto size = [](const QString &t, int most = 32767) {
        double n = 0;
        Formulas::number(t, &n);
        return int(std::clamp(n, -1.0, double(most)));
    };

    static const QList<Entry> all {
        list("SUM", "Adds numbers: SUM(A1:A9)",
            [](auto &x) {
                double s = 0;
                for (double n : x)
                    s += n;
                return Value(s);
            }),
        list("AVERAGE", "The average of numbers: AVERAGE(A1:A9)",
            [](auto &x) {
                double s = 0;
                for (double n : x)
                    s += n;
                return x.empty() ? Value::error("#DIV/0!") : Value(s / x.size());
            }),
        list("MIN", "The smallest number: MIN(A1:A9)",
            [](auto &x) { return Value(x.empty() ? 0.0 : *std::ranges::min_element(x)); }),
        list("MAX", "The largest number: MAX(A1:A9)",
            [](auto &x) { return Value(x.empty() ? 0.0 : *std::ranges::max_element(x)); }),
        list("MEDIAN", "The middle number: MEDIAN(A1:A9)",
            [](auto &x) {
                if (x.empty())
                    return Value::error("#NUM!");
                std::ranges::sort(x);
                const size_t h = x.size() / 2;
                return Value(x.size() % 2 ? x[h] : (x[h - 1] + x[h]) / 2);
            }),
        list("PRODUCT", "Multiplies numbers: PRODUCT(A1:A9)",
            [](auto &x) {
                double p = x.empty() ? 0 : 1;
                for (double n : x)
                    p *= n;
                return Value(p);
            }),
        count(
            "COUNT", "How many cells hold a number: COUNT(A1:A9)", [](const Value &v, bool) { return v.type == Value::Number; }),
        count("COUNTA", "How many cells are filled: COUNTA(A1:A9)", [](const Value &v, bool) { return v.type != Value::Empty; }),
        Entry { { "COUNTBLANK", "How many cells are empty: COUNTBLANK(A1:A9)", 1, 1 },
            [](N call, S s) -> Value {
                if (call.args[0]->kind != Node::Place)
                    return Value::error("#VALUE!");
                const Area &a = call.args[0]->area;
                qint64 n = qint64(a.right - a.left + 1) * (a.bottom - a.top + 1);
                each(*call.args[0], s,
                    [&](const Value &v, bool) { n -= !(v.type == Value::Empty || (v.type == Value::Text && v.text.isEmpty())); });
                return double(n);
            } },
        conditional("SUMIF", "Adds the cells that fit: SUMIF(A1:A9,\">5\") or SUMIF(A1:A9,\"food\",B1:B9)", 2, 3, 0, 's'),
        conditional(
            "SUMIFS", "Adds the cells that fit several conditions: SUMIFS(C1:C9,A1:A9,\"food\",B1:B9,\">5\")", 3, 255, 1, 's'),
        conditional("COUNTIF", "How many cells fit: COUNTIF(A1:A9,\"yes\")", 2, 2, 0, 'c'),
        conditional("COUNTIFS", "How many rows fit several conditions: COUNTIFS(A1:A9,\"yes\",B1:B9,\">5\")", 2, 254, 0, 'c'),
        conditional("AVERAGEIF", "The average of the cells that fit: AVERAGEIF(A1:A9,\">5\")", 2, 3, 0, 'a'),
        Entry { { "IF", "One thing or another: IF(A1>5,\"yes\",\"no\")", 2, 3 },
            [](N call, S s) -> Value {
                Value fault;
                const bool yes = toNumber(run(*call.args[0], s), &fault) != 0;
                if (fault.isError())
                    return fault;
                const size_t branch = yes ? 1 : 2;
                const Value v = branch < call.args.size() ? run(*call.args[branch], s) : Value::boolean(false);
                return v.type == Value::Empty ? Value(0.0) : v;
            } },
        Entry { { "IFERROR", "Something else in place of an error: IFERROR(A1/B1,0)", 2, 2 },
            [](N call, S s) -> Value {
                const Value v = run(*call.args[0], s);
                return v.isError() ? run(*call.args[1], s) : v;
            } },
        logic("AND", "True if everything is true: AND(A1>0,A1<9)", true),
        logic("OR", "True if anything is true: OR(A1=1,A1=2)", false),
        math("NOT", "The opposite: NOT(A1>5)", 1, 1, [](auto &x) { return Value::boolean(x[0] == 0); }),
        math("ROUND", "Rounds to a number of decimals: ROUND(A1,2)", 1, 2,
            [](auto &x) { return Value(rounded(x[0], x.size() > 1 ? x[1] : 0, std::round)); }),
        math("ROUNDUP", "Rounds away from zero: ROUNDUP(A1,2)", 1, 2,
            [](auto &x) {
                return Value(
                    rounded(x[0], x.size() > 1 ? x[1] : 0, [](double n) { return n < 0 ? std::floor(n) : std::ceil(n); }));
            }),
        math("ROUNDDOWN", "Rounds towards zero: ROUNDDOWN(A1,2)", 1, 2,
            [](auto &x) { return Value(rounded(x[0], x.size() > 1 ? x[1] : 0, std::trunc)); }),
        math("INT", "The whole number below: INT(A1)", 1, 1, [](auto &x) { return Value(std::floor(x[0])); }),
        math("ABS", "The number without its sign: ABS(A1)", 1, 1, [](auto &x) { return Value(std::abs(x[0])); }),
        math("SQRT", "The square root: SQRT(A1)", 1, 1,
            [](auto &x) { return x[0] < 0 ? Value::error("#NUM!") : Value(std::sqrt(x[0])); }),
        math("POWER", "A number to a power: POWER(A1,2)", 2, 2, [](auto &x) { return Value(std::pow(x[0], x[1])); }),
        math("MOD", "What is left after a division: MOD(A1,3)", 2, 2,
            [](auto &x) { return x[1] == 0 ? Value::error("#DIV/0!") : Value(x[0] - x[1] * std::floor(x[0] / x[1])); }),
        math("PI", "3.14159…: PI()", 0, 0, [](auto &) { return Value(M_PI); }),
        lookup("VLOOKUP", "Finds a row by its first cell: VLOOKUP(\"tea\",A1:C9,3,FALSE)", true),
        lookup("HLOOKUP", "Finds a column by its first cell: HLOOKUP(\"May\",A1:M3,2,FALSE)", false),
        Entry { { "MATCH", "The position of something in a list: MATCH(\"tea\",A1:A9,0)", 2, 3 },
            [](N call, S s) -> Value {
                const Value what = run(*call.args[0], s);
                if (what.isError())
                    return what;
                const bool exact = call.args.size() > 2 && run(*call.args[2], s).number == 0;
                const Area &line = call.args[1]->area;
                if (call.args[1]->kind != Node::Place || (line.left != line.right && line.top != line.bottom))
                    return Value::error("#N/A");
                const int at = search(what, line, s, exact);
                return at < 0 ? Value::error("#N/A") : Value(at + 1);
            } },
        Entry { { "INDEX", "The cell at a position: INDEX(A1:C9,2,3)", 2, 3 },
            [](N call, S s) -> Value {
                Value fault;
                int row = int(toNumber(run(*call.args[1], s), &fault)),
                    column = call.args.size() > 2 ? int(toNumber(run(*call.args[2], s), &fault)) : 1;
                if (fault.isError() || call.args[0]->kind != Node::Place)
                    return fault.isError() ? fault : Value::error("#VALUE!");
                Area a = call.args[0]->area;
                if (call.args.size() == 2 && a.top == a.bottom)
                    std::swap(row, column);
                if (row < 1 || column < 1 || row > a.bottom - a.top + 1 || column > a.right - a.left + 1)
                    return Value::error("#REF!");
                a.left = a.right = a.left + column - 1;
                a.top = a.bottom = a.top + row - 1;
                a.shape = Area::Cell;
                return s.cell(a);
            } },
        Entry { { "CONCAT", "Joins text: CONCAT(A1,\" \",B1)", 1, 255 },
            [](N call, S s) -> Value {
                QString joined;
                for (const auto &arg : call.args)
                    if (const Value bad = each(*arg, s,
                            [&](const Value &v, bool) {
                                if (joined.size() < 32767)
                                    joined += v.plain();
                            });
                        bad.isError())
                        return bad;
                return joined;
            } },
        words("LEN", "How many characters: LEN(A1)", 1, 1, [](const QStringList &x) { return Value(double(x[0].size())); }),
        words("LEFT", "The first characters: LEFT(A1,3)", 1, 2,
            [size](const QStringList &x) {
                const int n = x.size() > 1 ? size(x[1]) : 1;
                return n < 0 ? Value::error("#VALUE!") : Value(x[0].left(n));
            }),
        words("RIGHT", "The last characters: RIGHT(A1,3)", 1, 2,
            [size](const QStringList &x) {
                const int n = x.size() > 1 ? size(x[1]) : 1;
                return n < 0 ? Value::error("#VALUE!") : Value(x[0].right(n));
            }),
        words("MID", "Characters from the middle: MID(A1,2,3)", 3, 3,
            [size](const QStringList &x) {
                const int from = size(x[1]), n = size(x[2]);
                return from < 1 || n < 0 ? Value::error("#VALUE!") : Value(x[0].mid(from - 1, n));
            }),
        words("UPPER", "Capital letters: UPPER(A1)", 1, 1, [](const QStringList &x) { return Value(x[0].toUpper()); }),
        words("LOWER", "Small letters: LOWER(A1)", 1, 1, [](const QStringList &x) { return Value(x[0].toLower()); }),
        words("TRIM", "Without extra spaces: TRIM(A1)", 1, 1, [](const QStringList &x) { return Value(x[0].simplified()); }),
        words("SUBSTITUTE", "Replaces text: SUBSTITUTE(A1,\"old\",\"new\")", 3, 3,
            [](const QStringList &x) { return Value(x[1].isEmpty() ? x[0] : QString(x[0]).replace(x[1], x[2]).left(32767)); }),
        math("TODAY", "Today's date: TODAY()", 0, 0,
            [](auto &) { return Value(std::floor(Formulas::fromDate(QDateTime::currentDateTime()))); }),
        math("NOW", "The date and time now: NOW()", 0, 0,
            [](auto &) { return Value(Formulas::fromDate(QDateTime::currentDateTime())); }),
        math("DATE", "A date from year, month and day: DATE(2026,12,24)", 3, 3,
            [](auto &x) {
                if (std::abs(x[0]) > 9999 || std::abs(x[1]) > 1e5 || std::abs(x[2]) > 1e6)
                    return Value::error("#NUM!");
                const double n
                    = Formulas::fromDate(QDate(int(x[0]), 1, 1).addMonths(int(x[1]) - 1).addDays(qint64(x[2]) - 1).startOfDay());
                return n < 0 ? Value::error("#NUM!") : Value(n);
            }),
        date("YEAR", "The year of a date: YEAR(A1)", [](const QDateTime &t) { return t.date().year(); }),
        date("MONTH", "The month of a date: MONTH(A1)", [](const QDateTime &t) { return t.date().month(); }),
        date("DAY", "The day of a date: DAY(A1)", [](const QDateTime &t) { return t.date().day(); }),
        date("WEEKDAY", "The day of the week, Sunday is 1: WEEKDAY(A1)",
            [](const QDateTime &t) { return t.date().dayOfWeek() % 7 + 1; }),
    };
    return all;
}
}

Formula Formulas::parse(const QString &text)
{
    Formula formula;
    if (text.size() > 8192)
        return formula;
    if (auto list = tokens(text))
        formula.root = Parser(std::move(*list), formula).all();
    return formula;
}

Value Formulas::evaluate(const Formula &formula, Source &source)
{
    if (!formula.root)
        return Value::error("#NAME?");
    const Value v = run(*formula.root, source);
    return v.type == Value::Empty ? Value(0.0) : v;
}

QList<Area> Formulas::areas(const QString &text)
{
    QList<Area> list;
    if (!text.startsWith(u'='))
        return list;
    const auto found = tokens(text, true); // named, so that it lives through the loop
    for (const Token &t : *found)
        if (t.kind == Token::Place && !t.area.broken)
            list << t.area;
    return list;
}

QString Formulas::rewrite(const QString &text, const std::function<void(Area &)> &change)
{
    QString result = text;
    const auto list = tokens(text, true);
    for (qsizetype i = list->size() - 1; i >= 0; --i) {
        const Token &t = list->at(i);
        if (t.kind != Token::Place || t.area.broken)
            continue;
        Area area = t.area;
        change(area);
        if (const QString name = area.name(); name != t.area.name())
            result.replace(t.area.start, t.area.length, name);
    }
    return result;
}

QString Formulas::shifted(const QString &text, int columns, int rows)
{
    return rewrite(text, [&](Area &a) {
        a.left += a.fixedLeft ? 0 : columns;
        a.right += a.fixedRight ? 0 : columns;
        a.top += a.fixedTop ? 0 : rows;
        a.bottom += a.fixedBottom ? 0 : rows;
        a.broken = a.left < 0 || a.top < 0 || a.right >= MaxColumns || a.bottom >= MaxRows;
    });
}

QList<Function> Formulas::functions()
{
    QList<Function> list;
    for (const Entry &e : library())
        list << e.info;
    return list;
}
