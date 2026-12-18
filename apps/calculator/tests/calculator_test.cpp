#include "../expression.h"
#include <QLocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
static void check(bool ok, const char *s)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", s);
        std::exit(1);
    }
}
static double eval(const QString &s, bool d = false)
{
    double v = 0;
    QString e;
    check(Calculator::evaluate(s, d, &v, &e), qPrintable(s + QStringLiteral(": ") + e));
    return v;
}
int main()
{
    check(std::abs(eval("2+3*4") - 14) < 1e-12, "precedence");
    check(std::abs(eval("-2^2") + 4) < 1e-12, "unary");
    check(std::abs(eval("(2+3)^2") - 25) < 1e-12, "nesting");
    check(std::abs(eval("200+10%") - 220) < 1e-12, "percent of a sum");
    check(std::abs(eval("200*10%") - 20) < 1e-12, "percent of a product");
    check(std::abs(eval("50%+1") - 1.5) < 1e-12, "leading percent");
    check(eval("2^3^2") == 512, "powers from the right");
    check(eval("2×3−8÷4") == 4, "typographic signs");
    check(eval("1e+20") == 1e20, "exponent");
    check(eval("√(16)") == 4, "root sign");
    check(eval("sin(180)", true) == 0, "sin 180");
    check(Calculator::format(1e-15) != "0", "small numbers survive");
    check(Calculator::format(.1 + .2) == "0.3", "format floating point");
    check(std::abs(eval("sin(30)", true) - .5) < 1e-12, "degrees");
    double v;
    QString e;
    check(!Calculator::evaluate("tan(90)", true, &v, &e), "tan 90");
    check(!Calculator::evaluate(QString(200000, u'('), true, &v, &e), "deep nesting does not crash");
    check(!Calculator::evaluate("1/0", true, &v, &e) && !e.isEmpty(), "division by zero");
    check(!Calculator::evaluate("1e9999", true, &v, &e), "overflow");
    check(!Calculator::evaluate("sqrt(-1)", true, &v, &e), "domain");
    check(Calculator::format(1.5, QLocale(QLocale::Czech)) == "1,5", "locale");
    return 0;
}
