#include "JobPlanner.h"

#include "core/OutputNaming.h"
#include "core/Operation.h"

#include <QDir>
#include <QFileInfo>

namespace core {

QStringList ffmpegCommonArgs()
{
    return {QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-nostdin"),     QStringLiteral("-y"),       QStringLiteral("-progress"),
            QStringLiteral("pipe:1"),       QStringLiteral("-nostats")};
}

QList<PlannedJob> planBatch(const QList<JobRequest>& requests, const QString& ffmpegPath, QSet<QString>* reserved)
{
    QSet<QString> localReserved;
    QSet<QString>* used = reserved ? reserved : &localReserved;
    const bool singleRequest = requests.size() == 1;

    QList<PlannedJob> jobs;
    jobs.reserve(requests.size());

    for (const JobRequest& request : requests) {
        PlannedJob job;
        job.request = request;
        auto fail = [&job, &jobs](const QString& message) {
            job.planOk = false;
            job.planError = message;
            jobs.append(job);
        };

        if (!request.operation) {
            fail(QStringLiteral("Действие не выбрано."));
            continue;
        }

        const MediaInfo& info = request.info;
        if (info.path.trimmed().isEmpty()) {
            fail(QStringLiteral("Не указан исходный файл."));
            continue;
        }
        const QFileInfo inputInfo(info.path);
        if (!inputInfo.exists() || !inputInfo.isFile()) {
            fail(QStringLiteral("Исходный файл не найден: %1").arg(QDir::toNativeSeparators(info.path)));
            continue;
        }

        ResolveContext resolveContext;
        resolveContext.info = info;
        resolveContext.values = request.values;
        const ResolveResult resolved = request.operation->resolve(resolveContext);
        if (!resolved.ok) {
            fail(resolved.error.isEmpty() ? QStringLiteral("Неверные параметры действия.") : resolved.error);
            continue;
        }

        const QString ext = normalizeExt(resolved.outputExt);
        if (!isValidExt(ext)) {
            fail(QStringLiteral("Недопустимое расширение результата."));
            continue;
        }

        const QString overrideDir = request.outputDirOverride.trimmed();
        const QString dir =
            overrideDir.isEmpty() ? inputInfo.absolutePath() : QDir::cleanPath(QDir(overrideDir).absolutePath());
        if (!QFileInfo(dir).isDir()) {
            fail(QStringLiteral("Папка результата не найдена: %1").arg(QDir::toNativeSeparators(dir)));
            continue;
        }

        const QString tempPath = tempOutputPath(dir, ext);
        BuildContext buildContext;
        buildContext.inputPath = inputInfo.absoluteFilePath();
        buildContext.outputPath = tempPath;
        buildContext.info = info;
        buildContext.values = request.values;
        const QStringList args = request.operation->buildArgs(buildContext);
        if (args.isEmpty()) {
            fail(QStringLiteral("Не удалось построить команду для выбранного действия."));
            continue;
        }

        QString finalPath;
        if (singleRequest && !request.customName.trimmed().isEmpty()) {
            bool ok = false;
            QString error;
            finalPath = uniqueCustomFilePath(dir, request.customName, ext, &ok, &error, used);
            if (!ok) {
                fail(error.isEmpty() ? QStringLiteral("Некорректное имя файла результата.") : error);
                continue;
            }
        } else {
            QString base = inputInfo.completeBaseName();
            if (base.isEmpty())
                base = inputInfo.fileName();
            const QString suffix = normalizeExt(info.ext) == ext ? resolved.suffix : QString();
            finalPath = uniqueFilePath(dir, base, ext, suffix, used);
        }

        job.planOk = true;
        job.outputExt = ext;
        job.finalPath = finalPath;
        job.tempPath = tempPath;
        job.args = args;
        job.producesFile = true;

        QStringList command;
        if (!ffmpegPath.isEmpty())
            command.append(ffmpegPath);
        command.append(ffmpegCommonArgs());
        command.append(args);
        job.commandLine = previewCommand(command);
        jobs.append(job);
    }

    return jobs;
}

} // namespace core
