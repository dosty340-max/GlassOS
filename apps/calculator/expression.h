#pragma once
#include <QLocale>
#include <QString>

namespace Calculator {
bool evaluate(const QString &source, bool degrees, double *value, QString *error);
QString format(double value, const QLocale &locale = QLocale());
}
