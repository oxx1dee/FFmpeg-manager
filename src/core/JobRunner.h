#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>

#include "core/JobPlanner.h"
#include "core/ProgressParser.h"

namespace core {

class JobRunner : public QObject {
    Q_OBJECT

public:
    explicit JobRunner(QObject* parent = nullptr);
    ~JobRunner() override;

    void setFfmpegPath(const QString& path);
    QString ffmpegPath() const;
    bool isRunning() const;

public slots:
    void start(const QList<PlannedJob>& jobs);
    void cancelCurrent();
    void cancelAll();

signals:
    void jobStarted(int index, int total, const QString& inputName, const QString& finalPath,
                    const QString& commandLine);
    void jobProgress(int index, int percent);
    void jobFinished(int index, int outcome, const QString& finalPath, const QString& errorText,
                     const QString& commandLine, const QString& details);
    void batchFinished(int succeeded, int failed, int canceled);

private:
    void startNext();
    void launchCurrent(int index);
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError error);
    void finishCurrentJob(int outcome, const QString& errorText);
    void markRemainingCanceled();
    void finishBatch();
    void destroyProcess();
    void cleanupTemp(const PlannedJob& job);
    void appendStderr(const QByteArray& data);
    QString tailString() const;

    QString m_ffmpegPath;
    QList<PlannedJob> m_jobs;
    bool m_running = false;
    bool m_cancelAll = false;
    bool m_cancelCurrent = false;
    int m_nextIndex = 0;
    int m_currentIndex = -1;
    int m_succeeded = 0;
    int m_failed = 0;
    int m_canceled = 0;
    int m_lastPercent = -1;
    bool m_processHandled = false;
    QString m_processErrorString;

    QProcess* m_process = nullptr;
    QByteArray m_stdoutBuffer;
    QByteArray m_stderrTail;
    ProgressParser m_parser;
};

} // namespace core
