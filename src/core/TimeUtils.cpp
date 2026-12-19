#include "TimeUtils.h"

#include <QChar>
#include <QRegularExpression>
#include <QStringList>
#include <cmath>

namespace core {

bool parseTime(const QString& raw, double* seconds)
{
    if (!seconds)
        return false;

    QString text = raw.trimmed();
    if (text.isEmpty())
        return false;
    text.replace(QLatin1Char(','), QLatin1Char('.'));

    double fraction = 0.0;
    const qsizetype dot = text.lastIndexOf(QLatin1Char('.'));
    if (dot != -1) {
        const QString fracPart = text.mid(dot + 1);
        if (fracPart.isEmpty())
            return false;
        for (const QChar ch : fracPart) {
            if (!ch.isDigit())
                return false;
        }
        fraction = fracPart.toDouble() / std::pow(10.0, static_cast<double>(fracPart.size()));
        text = text.left(dot);
    }

    if (text.isEmpty())
        return false;
    const QStringList parts = text.split(QLatin1Char(':'));
    if (parts.isEmpty() || parts.size() > 3)
        return false;

    QList<qint64> values;
    values.reserve(parts.size());
    for (const QString& part : parts) {
        if (part.isEmpty())
            return false;
        for (const QChar ch : part) {
            if (!ch.isDigit())
                return false;
        }
        bool ok = false;
        const qint64 value = part.toLongLong(&ok);
        if (!ok || value < 0)
            return false;
        values.append(value);
    }

    double total = 0.0;
    if (values.size() == 1) {
        total = static_cast<double>(values[0]) + fraction;
    } else if (values.size() == 2) {
        if (values[1] >= 60)
            return false;
        total = static_cast<double>(values[0]) * 60.0 + static_cast<double>(values[1]) + fraction;
    } else {
        if (values[1] >= 60 || values[2] >= 60)
            return false;
        total = static_cast<double>(values[0]) * 3600.0 + static_cast<double>(values[1]) * 60.0
            + static_cast<double>(values[2]) + fraction;
    }

    *seconds = total;
    return true;
}

QString formatDuration(double seconds)
{
    if (!std::isfinite(seconds) || seconds <= 0.0)
        return QStringLiteral("00:00");

    const qint64 total = static_cast<qint64>(seconds);
    const qint64 h = total / 3600;
    const qint64 m = (total % 3600) / 60;
    const qint64 s = total % 60;
    const QString mm = QStringLiteral("%1").arg(m, 2, 10, QLatin1Char('0'));
    const QString ss = QStringLiteral("%1").arg(s, 2, 10, QLatin1Char('0'));
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(mm, ss);
    return QStringLiteral("%1:%2").arg(mm, ss);
}

} // namespace core
