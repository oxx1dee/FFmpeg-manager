#include "Operation.h"

#include "OperationInternals.h"
#include "core/OutputNaming.h"
#include "core/TimeUtils.h"

#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <cmath>

namespace core {

namespace detail {

QString formatNumber(double value)
{
    QString text = QString::number(value, 'f', 4);
    while (text.contains(QLatin1Char('.')) && text.endsWith(QLatin1Char('0')))
        text.chop(1);
    if (text.endsWith(QLatin1Char('.')))
        text += QLatin1Char('0');
    return text;
}

QString formatSeconds(double value)
{
    QString text = QString::number(value, 'f', 3);
    while (text.contains(QLatin1Char('.')) && text.endsWith(QLatin1Char('0')))
        text.chop(1);
    if (text.endsWith(QLatin1Char('.')))
        text.chop(1);
    return text;
}

bool parseManualArgs(const QString& text, QStringList* tokens, QString* error)
{
    const QString trimmed = text.trimmed();
    auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return false;
    };

    if (trimmed.isEmpty())
        return fail(QStringLiteral("Укажите аргументы ffmpeg. Например: -i {input} -vf hflip {output}"));

    // QProcess::splitCommand() silently accepts an unterminated quote, so handle it up front.
    bool inQuote = false;
    for (qsizetype i = 0; i < trimmed.size(); ++i) {
        if (trimmed.at(i) != QLatin1Char('"'))
            continue;
        if (inQuote && i + 1 < trimmed.size() && trimmed.at(i + 1) == QLatin1Char('"')) {
            ++i; // escaped double quote inside quotes
            continue;
        }
        inQuote = !inQuote;
    }
    if (inQuote)
        return fail(QStringLiteral("Незакрытая кавычка в аргументах ffmpeg."));

    const QStringList parsed = QProcess::splitCommand(trimmed);
    QStringList cleaned;
    cleaned.reserve(parsed.size());
    for (const QString& token : parsed) {
        if (!token.isEmpty())
            cleaned.append(token);
    }
    if (cleaned.isEmpty())
        return fail(QStringLiteral("Укажите аргументы ffmpeg."));

    if (tokens)
        *tokens = cleaned;
    if (error)
        error->clear();
    return true;
}

} // namespace detail

QString sameExt(const MediaInfo& info)
{
    const QString ext = normalizeExt(info.ext);
    return isValidExt(ext) ? ext : QString();
}

bool parsePositiveIntField(const QVariantMap& values, const QString& key, int* out, bool* wasSet)
{
    if (out)
        *out = 0;
    if (wasSet)
        *wasSet = false;

    const QVariant value = values.value(key);
    if (!value.isValid() || value.isNull())
        return true;
    const QString raw = value.toString().trimmed();
    if (raw.isEmpty())
        return true;

    bool ok = false;
    const int parsed = raw.toInt(&ok);
    if (!ok || parsed <= 0)
        return false;

    if (out)
        *out = parsed;
    if (wasSet)
        *wasSet = true;
    return true;
}

QString atempoChain(double speed)
{
    if (!(speed > 0.0))
        return QStringLiteral("atempo=1.0");

    QStringList parts;
    double remaining = speed;
    while (remaining > 2.0 + 1e-9) {
        parts.append(QStringLiteral("atempo=2.0"));
        remaining /= 2.0;
    }
    while (remaining < 0.5 - 1e-9) {
        parts.append(QStringLiteral("atempo=0.5"));
        remaining /= 0.5;
    }
    if (parts.isEmpty() || std::abs(remaining - 1.0) > 1e-9)
        parts.append(QStringLiteral("atempo=") + detail::formatNumber(remaining));
    return parts.join(QLatin1Char(','));
}

QString scaleFilter(int w, int h, bool fit, bool video)
{
    if (w <= 0 && h <= 0)
        return {};
    const int autoDim = video ? -2 : -1;
    if (w > 0 && h <= 0)
        return QStringLiteral("scale=%1:%2").arg(w).arg(autoDim);
    if (w <= 0 && h > 0)
        return QStringLiteral("scale=%1:%2").arg(autoDim).arg(h);
    if (!fit)
        return QStringLiteral("scale=%1:%2").arg(w).arg(h);
    return QStringLiteral("scale=%1:%2:force_original_aspect_ratio=decrease,pad=%1:%2:(ow-iw)/2:(oh-ih)/2")
        .arg(w)
        .arg(h);
}

QString subtitleForOperation(const Operation& op)
{
    QStringList kindLabels;
    for (MediaKind kind : {MediaKind::Image, MediaKind::Video, MediaKind::Audio, MediaKind::Unknown}) {
        if (!op.kinds.contains(kind))
            continue;
        kindLabels.append(kind == MediaKind::Unknown ? QStringLiteral("Любой файл") : mediaKindLabel(kind));
    }
    QString result = op.category;
    if (!kindLabels.isEmpty())
        result += QStringLiteral(" · ") + kindLabels.join(QStringLiteral(", "));
    return result;
}

QString previewCommand(const QStringList& args)
{
    QStringList parts;
    parts.reserve(args.size());
    for (const QString& arg : args) {
        if (arg.isEmpty()) {
            parts.append(QStringLiteral("\"\""));
            continue;
        }
        bool needsQuotes = false;
        for (const QChar ch : arg) {
            if (ch.isSpace() || ch == QLatin1Char('"')) {
                needsQuotes = true;
                break;
            }
        }
        if (!needsQuotes) {
            parts.append(arg);
            continue;
        }
        QString quoted = arg;
        quoted.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        parts.append(QLatin1Char('"') + quoted + QLatin1Char('"'));
    }
    return parts.join(QLatin1Char(' '));
}

QString substituteManualPlaceholders(const QString& token, const QString& input, const QString& output)
{
    QString result;
    result.reserve(token.size());
    for (qsizetype i = 0; i < token.size();) {
        if (token.mid(i, 7) == QLatin1String("{input}")) {
            result += input;
            i += 7;
        } else if (token.mid(i, 8) == QLatin1String("{output}")) {
            result += output;
            i += 8;
        } else {
            result += token.at(i);
            ++i;
        }
    }
    return result;
}

QStringList buildManualArgs(const BuildContext& ctx)
{
    QStringList tokens;
    QString error;
    if (!detail::parseManualArgs(ctx.values.value(QStringLiteral("args")).toString(), &tokens, &error))
        return {};

    bool hasInput = false;
    bool hasOutput = false;
    for (const QString& token : tokens) {
        if (token.contains(QStringLiteral("{input}")))
            hasInput = true;
        if (token.contains(QStringLiteral("{output}")))
            hasOutput = true;
    }

    QStringList args;
    if (!hasInput)
        args << QStringLiteral("-i") << ctx.inputPath;
    for (const QString& token : tokens)
        args.append(substituteManualPlaceholders(token, ctx.inputPath, ctx.outputPath));
    if (!hasOutput)
        args.append(ctx.outputPath);
    return args;
}

} // namespace core
