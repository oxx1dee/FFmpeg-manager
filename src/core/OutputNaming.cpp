#include "OutputNaming.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUuid>

namespace core {

QString normalizeExt(const QString& ext)
{
    QString result = ext.trimmed().toLower();
    while (result.startsWith(QLatin1Char('.')))
        result.remove(0, 1);
    return result;
}

bool isValidExt(const QString& ext)
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9]{1,10}$"));
    const QString normalized = normalizeExt(ext);
    return re.match(normalized).hasMatch();
}

bool isValidFileName(const QString& name, QString* error)
{
    auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return false;
    };

    if (name.isEmpty())
        return fail(QStringLiteral("Имя файла не может быть пустым."));
    if (name != name.trimmed())
        return fail(QStringLiteral("Имя файла не может начинаться или заканчиваться пробелом."));
    if (name.startsWith(QLatin1Char('.')))
        return fail(QStringLiteral("Имя файла не может начинаться с точки."));
    if (name.endsWith(QLatin1Char('.')))
        return fail(QStringLiteral("Имя файла не может заканчиваться точкой."));
    if (name.size() > 200)
        return fail(QStringLiteral("Слишком длинное имя файла."));

    static const QString invalid = QStringLiteral("<>:\"/\\|?*");
    for (const QChar ch : name) {
        if (ch.unicode() < 0x20 || invalid.contains(ch))
            return fail(QStringLiteral("Имя содержит недопустимые символы: < > : \" / \\ | ? *"));
    }

    const qsizetype dot = name.indexOf(QLatin1Char('.'));
    const QString base = dot == -1 ? name : name.left(dot);
    if (base.isEmpty())
        return fail(QStringLiteral("Имя файла не может начинаться с точки."));
    static const QRegularExpression reserved(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"),
        QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(base).hasMatch())
        return fail(QStringLiteral("Это имя зарезервировано Windows."));

    if (error)
        error->clear();
    return true;
}

namespace {

bool isTaken(const QString& path, const QSet<QString>* reserved)
{
    if (QFileInfo::exists(path))
        return true;
    if (!reserved)
        return false;
    return reserved->contains(QDir::cleanPath(path).toLower());
}

QString joinUnique(const QString& dir, const QString& base, const QString& ext, const QString& suffix,
                   QSet<QString>* reserved)
{
    const QDir directory(dir);
    for (int n = 1; n < 1000000; ++n) {
        const QString number = n == 1 ? QString() : QStringLiteral(" (%1)").arg(n);
        const QString candidate = directory.filePath(base + suffix + number + QLatin1Char('.') + ext);
        if (!isTaken(candidate, reserved)) {
            if (reserved)
                reserved->insert(QDir::cleanPath(candidate).toLower());
            return candidate;
        }
    }
    // Fallback that is practically unreachable.
    const QString fallback = directory.filePath(base + suffix + QLatin1Char('_')
                                                + QUuid::createUuid().toString(QUuid::Id128) + QLatin1Char('.') + ext);
    if (reserved)
        reserved->insert(QDir::cleanPath(fallback).toLower());
    return fallback;
}

} // namespace

QString uniqueFilePath(const QString& dir, const QString& base, const QString& ext, const QString& suffix,
                       QSet<QString>* reserved)
{
    return joinUnique(dir, base, normalizeExt(ext), suffix, reserved);
}

QString uniqueCustomFilePath(const QString& dir, const QString& requestedName, const QString& ext, bool* ok,
                             QString* error, QSet<QString>* reserved)
{
    if (ok)
        *ok = false;
    auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return QString();
    };

    const QString wantedExt = normalizeExt(ext);
    if (!isValidExt(wantedExt))
        return fail(QStringLiteral("Недопустимое расширение результата: %1").arg(ext));

    QString name = requestedName.trimmed();
    if (name.isEmpty())
        return fail(QStringLiteral("Укажите имя файла результата."));

    const QString extWithDot = QLatin1Char('.') + wantedExt;
    const qsizetype lastDot = name.lastIndexOf(QLatin1Char('.'));
    if (lastDot > 0) {
        if (!name.endsWith(extWithDot, Qt::CaseInsensitive))
            return fail(QStringLiteral("Имя файла должно иметь расширение .%1 (получено: %2).")
                            .arg(wantedExt, name.mid(lastDot + 1)));
    } else {
        name += extWithDot;
    }

    if (name.size() <= extWithDot.size())
        return fail(QStringLiteral("Укажите имя файла результата."));

    QString validationError;
    if (!isValidFileName(name, &validationError))
        return fail(validationError);

    const QString base = name.left(name.size() - extWithDot.size());
    if (base.isEmpty())
        return fail(QStringLiteral("Укажите имя файла результата."));

    if (ok)
        *ok = true;
    if (error)
        error->clear();
    return joinUnique(dir, base, wantedExt, QString(), reserved);
}

QString tempOutputPath(const QString& dir, const QString& ext)
{
    const QString extNorm = normalizeExt(ext);
    const QString name = QStringLiteral(".ffmpeg-manager-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces) + QLatin1Char('.') + extNorm;
    return QDir(dir).filePath(name);
}

} // namespace core
