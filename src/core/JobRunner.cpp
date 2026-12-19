#include "JobRunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

namespace core {

namespace {

constexpr int kOutcomeSucceeded = 0;
constexpr int kOutcomeFailed = 1;
constexpr int kOutcomeCanceled = 2;
constexpr qsizetype kStderrTailLimit = 16 * 1024;

} // namespace

JobRunner::JobRunner(QObject* parent) : QObject(parent) {}

JobRunner::~JobRunner()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    if (m_running && !m_processHandled && m_currentIndex >= 0 && m_currentIndex < m_jobs.size())
        cleanupTemp(m_jobs.at(m_currentIndex));
}

void JobRunner::setFfmpegPath(const QString& path)
{
    m_ffmpegPath = path;
}

QString JobRunner::ffmpegPath() const
{
    return m_ffmpegPath;
}

bool JobRunner::isRunning() const
{
    return m_running;
}

void JobRunner::start(const QList<PlannedJob>& jobs)
{
    if (m_running)
        return;
    m_jobs = jobs;
    m_running = true;
    m_cancelAll = false;
    m_cancelCurrent = false;
    m_nextIndex = 0;
    m_currentIndex = -1;
    m_succeeded = 0;
    m_failed = 0;
    m_canceled = 0;
    m_lastPercent = -1;
    m_processHandled = false;
    m_processErrorString.clear();
    m_stdoutBuffer.clear();
    m_stderrTail.clear();
    m_parser.reset();
    QTimer::singleShot(0, this, &JobRunner::startNext);
}

void JobRunner::cancelCurrent()
{
    if (!m_running || m_currentIndex < 0 || !m_process || m_processHandled)
        return;
    m_cancelCurrent = true;
    if (m_process->state() != QProcess::NotRunning)
        m_process->kill();
}

void JobRunner::cancelAll()
{
    if (!m_running)
        return;
    m_cancelAll = true;
    if (m_currentIndex >= 0 && m_process && !m_processHandled && m_process->state() != QProcess::NotRunning)
        m_process->kill();
}

void JobRunner::startNext()
{
    if (!m_running)
        return;
    if (m_cancelAll) {
        markRemainingCanceled();
        finishBatch();
        return;
    }

    while (m_nextIndex < m_jobs.size()) {
        if (m_cancelAll) {
            markRemainingCanceled();
            finishBatch();
            return;
        }
        const int index = m_nextIndex;
        const PlannedJob& job = m_jobs.at(index);
        if (!job.planOk) {
            ++m_nextIndex;
            ++m_failed;
            emit jobFinished(index, kOutcomeFailed, QString(), job.planError, QString(), job.planError);
            continue;
        }
        m_currentIndex = index;
        m_nextIndex = index + 1;
        launchCurrent(index);
        return;
    }
    finishBatch();
}

void JobRunner::launchCurrent(int index)
{
    const PlannedJob& job = m_jobs.at(index);
    m_processHandled = false;
    m_processErrorString.clear();
    m_stdoutBuffer.clear();
    m_stderrTail.clear();
    m_parser.reset();
    m_lastPercent = -1;

    // Remove a stale temp file; the temp name is unique, so this is only a safety net.
    if (QFileInfo::exists(job.tempPath))
        QFile::remove(job.tempPath);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &JobRunner::onReadyReadStdout);
    connect(m_process, &QProcess::readyReadStandardError, this, &JobRunner::onReadyReadStderr);
    connect(m_process, &QProcess::finished, this, &JobRunner::onProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &JobRunner::onProcessError);
    connect(m_process, &QProcess::started, this, [this]() {
        if ((m_cancelCurrent || m_cancelAll) && m_process && !m_processHandled
            && m_process->state() != QProcess::NotRunning)
            m_process->kill();
    });

    QStringList arguments = ffmpegCommonArgs();
    arguments.append(job.args);
    m_process->start(m_ffmpegPath, arguments);

    emit jobStarted(index, static_cast<int>(m_jobs.size()), QFileInfo(job.request.info.path).fileName(),
                    job.finalPath, job.commandLine);
    if (job.request.info.durationSec <= 0.0)
        emit jobProgress(index, -1);
}

void JobRunner::onReadyReadStdout()
{
    if (!m_process)
        return;
    m_stdoutBuffer.append(m_process->readAllStandardOutput());
    qsizetype newline = -1;
    while ((newline = m_stdoutBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_stdoutBuffer.left(newline);
        m_stdoutBuffer.remove(0, newline + 1);
        if (m_currentIndex < 0 || m_currentIndex >= m_jobs.size())
            continue;
        const QString text = QString::fromUtf8(line).trimmed();
        const ProgressParser::Update update = m_parser.feedLine(text);
        if (!update.hasTime)
            continue;
        const double duration = m_jobs.at(m_currentIndex).request.info.durationSec;
        if (duration <= 0.0)
            continue;
        const int percent = qBound(0, static_cast<int>(update.seconds * 100.0 / duration), 100);
        if (percent != m_lastPercent) {
            m_lastPercent = percent;
            emit jobProgress(m_currentIndex, percent);
        }
    }
}

void JobRunner::onReadyReadStderr()
{
    if (!m_process)
        return;
    appendStderr(m_process->readAllStandardError());
}

void JobRunner::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (m_processHandled || m_currentIndex < 0 || m_currentIndex >= m_jobs.size())
        return;
    if (m_process) {
        onReadyReadStdout();
        appendStderr(m_process->readAllStandardError());
    }

    if (m_cancelAll || m_cancelCurrent) {
        m_cancelCurrent = false;
        finishCurrentJob(kOutcomeCanceled, QString());
        return;
    }

    if (exitStatus == QProcess::NormalExit && exitCode == 0) {
        const PlannedJob& job = m_jobs.at(m_currentIndex);
        if (job.producesFile) {
            const QFileInfo tempInfo(job.tempPath);
            if (!tempInfo.exists() || !tempInfo.isFile()) {
                finishCurrentJob(kOutcomeFailed, QStringLiteral("ffmpeg завершился без создания файла результата."));
                return;
            }
            if (tempInfo.size() <= 0) {
                finishCurrentJob(kOutcomeFailed, QStringLiteral("ffmpeg создал пустой файл результата."));
                return;
            }
            if (QFileInfo::exists(job.finalPath)) {
                finishCurrentJob(kOutcomeFailed,
                                 QStringLiteral("Не удалось сохранить результат: файл уже существует (%1).")
                                     .arg(QDir::toNativeSeparators(job.finalPath)));
                return;
            }
            if (!QFile::rename(job.tempPath, job.finalPath)) {
                finishCurrentJob(kOutcomeFailed,
                                 QStringLiteral("Не удалось сохранить результат в %1.")
                                     .arg(QDir::toNativeSeparators(job.finalPath)));
                return;
            }
        }
        finishCurrentJob(kOutcomeSucceeded, QString());
        return;
    }

    QString error = tailString();
    if (error.isEmpty())
        error = m_processErrorString;
    if (error.isEmpty()) {
        if (exitStatus == QProcess::CrashExit)
            error = QStringLiteral("ffmpeg аварийно завершился.");
        else
            error = QStringLiteral("ffmpeg завершился с кодом %1.").arg(exitCode);
    }
    finishCurrentJob(kOutcomeFailed, error);
}

void JobRunner::onProcessError(QProcess::ProcessError error)
{
    if (!m_process)
        return;
    if (error == QProcess::FailedToStart) {
        if (m_processHandled || m_currentIndex < 0)
            return;
        if (m_cancelAll || m_cancelCurrent) {
            m_cancelCurrent = false;
            finishCurrentJob(kOutcomeCanceled, QString());
            return;
        }
        const QString reason = m_process->errorString();
        finishCurrentJob(kOutcomeFailed,
                         reason.isEmpty() ? QStringLiteral("Не удалось запустить ffmpeg.")
                                          : QStringLiteral("Не удалось запустить ffmpeg: %1").arg(reason));
        return;
    }
    // Other errors (e.g. Crashed) are finalized by onProcessFinished().
    if (m_processErrorString.isEmpty())
        m_processErrorString = m_process->errorString();
}

void JobRunner::finishCurrentJob(int outcome, const QString& errorText)
{
    if (m_processHandled || m_currentIndex < 0 || m_currentIndex >= m_jobs.size())
        return;
    m_processHandled = true;

    const int index = m_currentIndex;
    const PlannedJob job = m_jobs.at(index);
    QString shortError;
    QString details;
    if (outcome == kOutcomeSucceeded) {
        ++m_succeeded;
        if (m_lastPercent != 100) {
            m_lastPercent = 100;
            emit jobProgress(index, 100);
        }
    } else if (outcome == kOutcomeCanceled) {
        ++m_canceled;
        cleanupTemp(job);
    } else {
        ++m_failed;
        cleanupTemp(job);
        shortError = errorText;
        const QStringList lines = errorText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (!lines.isEmpty())
            shortError = lines.constLast().trimmed();
        if (shortError.size() > 400)
            shortError = shortError.left(397) + QStringLiteral("...");
        details = errorText;
    }

    emit jobFinished(index, outcome, job.finalPath, shortError, job.commandLine, details);

    m_currentIndex = -1;
    destroyProcess();

    if (m_cancelAll) {
        markRemainingCanceled();
        finishBatch();
        return;
    }
    if (m_running)
        QTimer::singleShot(0, this, &JobRunner::startNext);
}

void JobRunner::markRemainingCanceled()
{
    while (m_nextIndex < m_jobs.size()) {
        const int index = m_nextIndex++;
        ++m_canceled;
        const PlannedJob& job = m_jobs.at(index);
        emit jobFinished(index, kOutcomeCanceled, job.finalPath, QString(), job.commandLine, QString());
        if (job.planOk)
            cleanupTemp(job);
    }
}

void JobRunner::finishBatch()
{
    if (!m_running)
        return;
    m_running = false;
    m_currentIndex = -1;
    m_nextIndex = m_jobs.size();
    const int succeeded = m_succeeded;
    const int failed = m_failed;
    const int canceled = m_canceled;
    m_jobs.clear();
    emit batchFinished(succeeded, failed, canceled);
}

void JobRunner::destroyProcess()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    m_process->deleteLater();
    m_process = nullptr;
}

void JobRunner::cleanupTemp(const PlannedJob& job)
{
    if (job.tempPath.isEmpty())
        return;
    if (QFileInfo::exists(job.tempPath))
        QFile::remove(job.tempPath);
}

void JobRunner::appendStderr(const QByteArray& data)
{
    if (data.isEmpty())
        return;
    m_stderrTail.append(data);
    if (m_stderrTail.size() > kStderrTailLimit)
        m_stderrTail = m_stderrTail.right(kStderrTailLimit);
}

QString JobRunner::tailString() const
{
    return QString::fromUtf8(m_stderrTail).trimmed();
}

} // namespace core
