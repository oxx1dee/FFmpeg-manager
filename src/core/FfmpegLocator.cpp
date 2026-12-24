#include "FfmpegLocator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>

namespace core {

namespace {

QString exeName(const QString& base)
{
#ifdef Q_OS_WIN
    return base + QStringLiteral(".exe");
#else
    return base;
#endif
}

QString stripQuotes(const QString& raw)
{
    QString text = raw.trimmed();
    if (text.size() >= 2 && text.startsWith(QLatin1Char('"')) && text.endsWith(QLatin1Char('"')))
        text = text.mid(1, text.size() - 2).trimmed();
    return text;
}

bool runVersion(const QString& ffmpegPath, QString* version, QString* error)
{
    QProcess proc;
    proc.start(ffmpegPath, {QStringLiteral("-hide_banner"), QStringLiteral("-version")});
    if (!proc.waitForStarted(3000)) {
        if (error)
            *error = QStringLiteral("Не удалось запустить ffmpeg: %1").arg(ffmpegPath);
        return false;
    }
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        proc.waitForFinished(1000);
        if (error)
            *error = QStringLiteral("ffmpeg не ответил на запрос версии.");
        return false;
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput() + proc.readAllStandardError());
    if (proc.exitCode() != 0 || !out.contains(QStringLiteral("ffmpeg version"))) {
        if (error)
            *error = QStringLiteral("Файл не является рабочим ffmpeg: %1").arg(ffmpegPath);
        return false;
    }

    const QString firstLine = out.section(QLatin1Char('\n'), 0, 0).trimmed();
    const QStringList tokens = firstLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QString found = tokens.value(2);
    if (found.isEmpty())
        found = firstLine;
    if (version)
        *version = found;
    return true;
}

bool runFilterList(const QString& ffmpegPath)
{
    QProcess proc;
    proc.start(ffmpegPath, {QStringLiteral("-hide_banner"), QStringLiteral("-filters")});
    if (!proc.waitForStarted(3000))
        return false;
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    if (proc.exitCode() != 0)
        return false;
    const QString out = QString::fromUtf8(proc.readAllStandardOutput() + proc.readAllStandardError());
    return hasFilterInList(out, QStringLiteral("libplacebo"));
}

} // namespace

bool hasFilterInList(const QString& filterListOutput, const QString& filterName)
{
    const QStringList lines = filterListOutput.split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        const QStringList tokens = line.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (tokens.size() >= 3 && tokens.at(1) == filterName && tokens.at(2).contains(QStringLiteral("->")))
            return true;
    }
    return false;
}

FfmpegInfo locateFfmpeg(const QString& configuredPath)
{
    FfmpegInfo info;
    QStringList candidates;

    auto addCandidate = [&candidates](const QString& path) {
        if (path.isEmpty())
            return;
        const QString cleaned = QDir::cleanPath(path);
        if (!candidates.contains(cleaned, Qt::CaseInsensitive))
            candidates.append(cleaned);
    };

    // 1. Configured path (file, directory, or bare executable name).
    const QString configured = stripQuotes(configuredPath);
    if (!configured.isEmpty()) {
        const QFileInfo configuredInfo(configured);
        if (configuredInfo.isDir()) {
            addCandidate(QDir(configured).filePath(exeName(QStringLiteral("ffmpeg"))));
        } else if (configured.contains(QLatin1Char('/')) || configured.contains(QLatin1Char('\\'))) {
            addCandidate(configured);
        } else {
            const QString fromPath = QStandardPaths::findExecutable(configured);
            if (!fromPath.isEmpty())
                addCandidate(fromPath);
            else
                addCandidate(configured);
        }
    }

    // 2. PATH.
    const QString fromPath = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!fromPath.isEmpty())
        addCandidate(fromPath);

    // 3. Next to the application.
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        addCandidate(QDir(appDir).filePath(exeName(QStringLiteral("ffmpeg"))));
        addCandidate(QDir(appDir).filePath(QStringLiteral("bin/") + exeName(QStringLiteral("ffmpeg"))));
        addCandidate(QDir(appDir).filePath(QStringLiteral("ffmpeg/bin/") + exeName(QStringLiteral("ffmpeg"))));
    }

    // 4. Typical locations (Windows paths are inert on other systems).
    QStringList typicalDirs;
    typicalDirs << QStringLiteral("C:/ffmpeg/bin") << QStringLiteral("C:/Program Files/ffmpeg/bin")
                 << QStringLiteral("C:/Program Files (x86)/ffmpeg/bin");
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    if (!programFiles.isEmpty())
        typicalDirs << QDir(programFiles).filePath(QStringLiteral("ffmpeg/bin"));
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!localAppData.isEmpty()) {
        const QString wingetRoot = QDir(localAppData).filePath(QStringLiteral("Microsoft/WinGet"));
        typicalDirs << QDir(wingetRoot).filePath(QStringLiteral("Links"));
        const QDir packagesDir(QDir(wingetRoot).filePath(QStringLiteral("Packages")));
        const QStringList packages = packagesDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& pkg : packages) {
            if (!pkg.contains(QStringLiteral("FFmpeg"), Qt::CaseInsensitive))
                continue;
            const QDir pkgDir(packagesDir.filePath(pkg));
            const QStringList builds = pkgDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString& build : builds)
                typicalDirs << QDir(pkgDir.filePath(build)).filePath(QStringLiteral("bin"));
            typicalDirs << pkgDir.filePath(QStringLiteral("bin"));
        }
    }
    const QString programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty())
        typicalDirs << QDir(programData).filePath(QStringLiteral("chocolatey/bin"));
    typicalDirs << QStringLiteral("/usr/bin") << QStringLiteral("/usr/local/bin") << QStringLiteral("/snap/bin");

    for (const QString& dir : typicalDirs) {
        const QDir d(dir);
        if (!d.exists())
            continue;
        addCandidate(d.filePath(exeName(QStringLiteral("ffmpeg"))));
    }

    QString lastError;
    for (const QString& candidate : candidates) {
        const QFileInfo candidateInfo(candidate);
        if (!candidateInfo.exists() || !candidateInfo.isFile())
            continue;
        QString version;
        QString error;
        if (!runVersion(candidate, &version, &error)) {
            lastError = error;
            continue;
        }
        info.valid = true;
        info.ffmpegPath = candidateInfo.absoluteFilePath();
        info.version = version;
        info.hasLibplacebo = runFilterList(info.ffmpegPath);

        // ffprobe: next to ffmpeg, then PATH.
        const QDir ffmpegDir = candidateInfo.absoluteDir();
        const QString siblingProbe = ffmpegDir.filePath(exeName(QStringLiteral("ffprobe")));
        const QString legacyProbe = ffmpegDir.filePath(QStringLiteral("ffprobe.exe"));
        if (QFileInfo::exists(siblingProbe) && QFileInfo(siblingProbe).isFile())
            info.ffprobePath = QFileInfo(siblingProbe).absoluteFilePath();
        else if (QFileInfo::exists(legacyProbe) && QFileInfo(legacyProbe).isFile())
            info.ffprobePath = QFileInfo(legacyProbe).absoluteFilePath();
        else
            info.ffprobePath = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
        if (info.ffprobePath.isEmpty())
            info.error = QStringLiteral("ffprobe не найден рядом с ffmpeg или в PATH — файлы нельзя будет определить.");
        return info;
    }

    if (!lastError.isEmpty())
        info.error = lastError;
    else
        info.error = QStringLiteral("ffmpeg не найден. Установите ffmpeg или укажите путь к ffmpeg.exe в настройках.");
    return info;
}

} // namespace core
