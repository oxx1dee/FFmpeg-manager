#include "ProgressParser.h"

namespace core {

ProgressParser::Update ProgressParser::feedLine(const QString& line)
{
    Update update;
    const QString trimmed = line.trimmed();
    if (trimmed == QStringLiteral("progress=end")) {
        update.ended = true;
        return update;
    }

    const QString prefixUs = QStringLiteral("out_time_us=");
    const QString prefixMs = QStringLiteral("out_time_ms=");
    QString value;
    if (trimmed.startsWith(prefixUs))
        value = trimmed.mid(prefixUs.size());
    else if (trimmed.startsWith(prefixMs))
        value = trimmed.mid(prefixMs.size());
    else
        return update;

    bool ok = false;
    const qint64 micros = value.toLongLong(&ok);
    if (!ok || micros < 0)
        return update;

    m_lastSeconds = static_cast<double>(micros) / 1000000.0;
    update.hasTime = true;
    update.seconds = m_lastSeconds;
    return update;
}

void ProgressParser::reset()
{
    m_lastSeconds = 0.0;
}

} // namespace core
