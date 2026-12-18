#pragma once

#include <QString>

class QTextDocument;

namespace DocxIo {

bool load(const QString &path, QTextDocument *document, QString *error);
bool save(const QString &path, const QTextDocument *document, QString *error);

}
