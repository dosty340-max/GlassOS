#pragma once
#include <QStringList>

class Workbook;

namespace XlsxIo {
bool load(const QString &path, Workbook *book, QStringList *losses, QString *error);
bool save(const QString &path, Workbook *book, QString *error);
}
