#pragma once

#include <QSet>
#include <QString>

namespace core {

QString normalizeExt(const QString& ext);
bool isValidExt(const QString& ext);
bool isValidFileName(const QString& name, QString* error = nullptr);
QString uniqueFilePath(const QString& dir, const QString& base, const QString& ext, const QString& suffix,
                       QSet<QString>* reserved = nullptr);
QString uniqueCustomFilePath(const QString& dir, const QString& requestedName, const QString& ext, bool* ok,
                             QString* error = nullptr, QSet<QString>* reserved = nullptr);
QString tempOutputPath(const QString& dir, const QString& ext);

} // namespace core
