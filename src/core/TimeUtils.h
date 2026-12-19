#pragma once

#include <QString>

namespace core {

bool parseTime(const QString& text, double* seconds);
QString formatDuration(double seconds);

} // namespace core
