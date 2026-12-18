#include "expression.h"
#include <QLocale>
#include <QtMath>
#include <cmath>
#include <limits>

namespace Calculator {
namespace {
    class Parser {
    public:
        Parser(QString text, bool degrees) : m_text(std::move(text)), m_degrees(degrees) { }
        double parse()
        {
            if (m_text.size() > 1000)
                fail(QObject::tr("This expression is too long."));
            const double v = expression();
            spaces();
            if (m_pos != m_text.size())
                fail(QObject::tr("Unexpected character."));
            if (!std::isfinite(v))
                fail(QObject::tr("Result is outside the supported range."));
            return v;
        }
        QString error;

    private:
        QString m_text;
        qsizetype m_pos = 0;
        bool m_degrees;
        bool m_percent = false; // the last term was a plain percentage: 200 + 10 % is 220
        void spaces()
        {
            while (m_pos < m_text.size() && m_text.at(m_pos).isSpace())
                ++m_pos;
        }
        bool eat(QChar c)
        {
            spaces();
            if (m_pos < m_text.size() && m_text.at(m_pos) == c) {
                ++m_pos;
                return true;
            }
            return false;
        }
        void fail(const QString &s)
        {
            if (error.isEmpty())
                error = s;
            throw 0;
        }
        double expression()
        {
            double v = term();
            for (;;) {
                if (eat(u'+')) {
                    double b = term();
                    v += m_percent ? v * b : b;
                } else if (eat(u'-')) {
                    double b = term();
                    v -= m_percent ? v * b : b;
                } else
                    break;
            }
            return v;
        }
        double term()
        {
            double v = unary();
            m_percent = false;
            for (;;) {
                if (eat(u'*')) {
                    v *= unary();
                    m_percent = false;
                } else if (eat(u'/')) {
                    double b = unary();
                    if (b == 0)
                        fail(QObject::tr("Cannot divide by zero."));
                    v /= b;
                    m_percent = false;
                } else if (eat(u'%')) {
                    v /= 100.0;
                    m_percent = true;
                } else
                    break;
            }
            return v;
        }
        double unary()
        {
            if (eat(u'+'))
                return unary();
            if (eat(u'-'))
                return -unary();
            return power();
        }
        double power()
        {
            double a = primary();
            if (eat(u'^'))
                a = std::pow(a, unary());
            return a;
        }
        double primary()
        {
            spaces();
            if (eat(u'(')) {
                double v = expression();
                if (!eat(u')'))
                    fail(QObject::tr("Missing closing parenthesis."));
                return v;
            }
            if (m_pos >= m_text.size())
                fail(QObject::tr("Enter an expression."));
            if (m_text.at(m_pos).isDigit() || m_text.at(m_pos) == u'.' || m_text.at(m_pos) == u',') {
                qsizetype start = m_pos;
                bool decimal = false;
                while (m_pos < m_text.size()) {
                    QChar c = m_text.at(m_pos);
                    if (c.isDigit()) {
                        ++m_pos;
                        continue;
                    }
                    if ((c == u'.' || c == u',') && !decimal) {
                        decimal = true;
                        ++m_pos;
                        continue;
                    }
                    break;
                }
                if (m_pos < m_text.size() && m_text.at(m_pos).toLower() == u'e') { // 1e+20, only when digits follow
                    qsizetype p = m_pos + 1;
                    if (p < m_text.size() && (m_text.at(p) == u'+' || m_text.at(p) == u'-'))
                        ++p;
                    if (p < m_text.size() && m_text.at(p).isDigit()) {
                        while (p < m_text.size() && m_text.at(p).isDigit())
                            ++p;
                        m_pos = p;
                    }
                }
                QString num = m_text.mid(start, m_pos - start);
                num.replace(u',', u'.');
                bool ok = false;
                double v = num.toDouble(&ok);
                if (!ok)
                    fail(QObject::tr("Invalid number."));
                return v;
            }
            if (m_text.at(m_pos).isLetter()) {
                qsizetype start = m_pos++;
                while (m_pos < m_text.size() && (m_text.at(m_pos).isLetter() || m_text.at(m_pos).isDigit()))
                    ++m_pos;
                const QString name = m_text.mid(start, m_pos - start).toLower();
                spaces();
                if (name == "pi")
                    return M_PI;
                if (name == "e")
                    return M_E;
                if (!eat(u'('))
                    fail(QObject::tr("Function needs parentheses."));
                double x = expression();
                if (!eat(u')'))
                    fail(QObject::tr("Missing closing parenthesis."));
                const double angle = m_degrees ? M_PI / 180.0 : 1.0;
                double r = 0;
                // sin(180°) is 0, not 1.2e-16
                const auto tidy = [](double v) { return std::round(v * 1e15) / 1e15; };
                if (name == "sin")
                    r = tidy(std::sin(x * angle));
                else if (name == "cos")
                    r = tidy(std::cos(x * angle));
                else if (name == "tan") {
                    if (tidy(std::cos(x * angle)) == 0)
                        fail(QObject::tr("The tangent has no value here."));
                    r = tidy(std::tan(x * angle));
                } else if (name == "asin" || name == "acos" || name == "atan") {
                    if (name == "asin") {
                        if (x < -1 || x > 1)
                            fail(QObject::tr("Value must be from −1 to 1."));
                        r = std::asin(x);
                    } else if (name == "acos") {
                        if (x < -1 || x > 1)
                            fail(QObject::tr("Value must be from −1 to 1."));
                        r = std::acos(x);
                    } else
                        r = std::atan(x);
                    if (m_degrees)
                        r *= 180.0 / M_PI;
                } else if (name == "sqrt") {
                    if (x < 0)
                        fail(QObject::tr("Square root needs a nonnegative value."));
                    r = std::sqrt(x);
                } else if (name == "ln" || name == "log") {
                    if (x <= 0)
                        fail(QObject::tr("Logarithm needs a positive value."));
                    r = name == "ln" ? std::log(x) : std::log10(x);
                } else if (name == "abs")
                    r = std::abs(x);
                else if (name == "exp")
                    r = std::exp(x);
                else
                    fail(QObject::tr("Unknown function: %1.").arg(name));
                return r;
            }
            fail(QObject::tr("Unexpected character."));
            return 0;
        }
    };
}
bool evaluate(const QString &source, bool degrees, double *value, QString *error)
{
    QString text = source;
    text.replace(u'×', u'*')
        .replace(u'÷', u'/')
        .replace(u'−', u'-')
        .replace(u'√', QStringLiteral("sqrt"))
        .replace(u'π', QStringLiteral("(pi)"));
    Parser p(text, degrees);
    try {
        const double v = p.parse();
        if (!std::isfinite(v)) {
            if (error)
                *error = QObject::tr("Result is outside the supported range.");
            return false;
        }
        if (value)
            *value = v;
        if (error)
            error->clear();
        return true;
    } catch (...) {
        if (error)
            *error = p.error;
        return false;
    }
}
QString format(double value, const QLocale &locale)
{
    if (!std::isfinite(value))
        return QObject::tr("Error");
    // 15 digits hide binary rounding: 0.1 + 0.2 is 0.3
    return QString::number(value == 0 ? 0 : value, 'g', 15).replace(u'.', locale.decimalPoint());
}
}
