#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "core/FfmpegLocator.h"
#include "core/JobPlanner.h"
#include "core/JobRunner.h"
#include "core/MediaProbe.h"
#include "core/Operation.h"

using namespace core;

namespace {

QVariantMap V(std::initializer_list<std::pair<QString, QVariant>> items)
{
    QVariantMap map;
    for (const auto& item : items)
        map.insert(item.first, item.second);
    return map;
}

QString tokenAfter(const QStringList& args, const QString& key)
{
    const int index = args.indexOf(key);
    return index >= 0 && index + 1 < args.size() ? args.at(index + 1) : QString();
}

} // namespace

class TestRunner : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void plansPngJob();
    void runsPngFromJpg();
    void icoLargeAutoSize();
    void collisionsUseNumberedNames();
    void plannerValidationAndCustomNames();
    void batchContinuesAfterFailure();
    void cyrillicAndSpacesInPaths();
    void manualModeAndPreview();
    void relativeCropBatch();
    void videoAudioSmoke();
    void imageUpscaleSmoke();
    void videoUpscaleSmoke();
    void libplaceboSmoke();
    void oddDimensionsAreHandled();
    void invalidCommandFailsAndCleansTemp();
    void cancelAllStopsBatch();
    void cancelAllBeforeStartMarksAllCanceled();
    void cancelCurrentContinuesWithNextJob();

private:
    const Operation* op(const QString& id) const;
    QString fixture(const QString& name) const;
    QString generateFixture(const QString& name, const QStringList& args);
    QString copyFixture(QTemporaryDir& dir, const QString& fixtureName, const QString& newName = {}) const;
    MediaInfo probe(const QString& path) const;
    JobRequest makeRequest(const QString& path, const QString& opId, const QVariantMap& values = {},
                           const QString& customName = {}, const QString& outDir = {}) const;
    QList<PlannedJob> planOne(const QString& path, const QString& opId, const QVariantMap& values = {},
                              const QString& customName = {}, const QString& outDir = {}) const;
    static bool waitForSpy(QSignalSpy& spy, int minimumCount, int timeoutMs = 60000);
    static QStringList tempFiles(const QString& dir);
    static QByteArray readAll(const QString& path);

    QTemporaryDir m_fixtureDir;
    FfmpegInfo m_ffmpeg;
    QList<Operation> m_catalog;
};

const Operation* TestRunner::op(const QString& id) const
{
    for (const Operation& candidate : m_catalog) {
        if (candidate.id == id)
            return &candidate;
    }
    return nullptr;
}

QString TestRunner::fixture(const QString& name) const
{
    return QDir(m_fixtureDir.path()).filePath(name);
}

QString TestRunner::generateFixture(const QString& name, const QStringList& args)
{
    QStringList full = args;
    full << QStringLiteral("-y") << fixture(name);
    QProcess proc;
    proc.start(m_ffmpeg.ffmpegPath, full);
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(60000) || proc.exitCode() != 0) {
        qWarning() << "fixture failed:" << name << proc.readAllStandardError();
        return {};
    }
    return fixture(name);
}

QString TestRunner::copyFixture(QTemporaryDir& dir, const QString& fixtureName, const QString& newName) const
{
    const QString target = QDir(dir.path()).filePath(newName.isEmpty() ? fixtureName : newName);
    if (!QFile::copy(fixture(fixtureName), target))
        return {};
    return target;
}

MediaInfo TestRunner::probe(const QString& path) const
{
    return probeMedia(m_ffmpeg, path);
}

JobRequest TestRunner::makeRequest(const QString& path, const QString& opId, const QVariantMap& values,
                                   const QString& customName, const QString& outDir) const
{
    JobRequest request;
    request.info = probe(path);
    request.operation = op(opId);
    request.values = values;
    request.customName = customName;
    request.outputDirOverride = outDir;
    return request;
}

QList<PlannedJob> TestRunner::planOne(const QString& path, const QString& opId, const QVariantMap& values,
                                      const QString& customName, const QString& outDir) const
{
    return planBatch({makeRequest(path, opId, values, customName, outDir)}, m_ffmpeg.ffmpegPath);
}

bool TestRunner::waitForSpy(QSignalSpy& spy, int minimumCount, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (spy.size() < minimumCount) {
        const int remaining = timeoutMs - static_cast<int>(timer.elapsed());
        if (remaining <= 0)
            return false;
        if (!spy.wait(remaining))
            return spy.size() >= minimumCount;
    }
    return true;
}

QStringList TestRunner::tempFiles(const QString& dir)
{
    return QDir(dir).entryList({QStringLiteral(".ffmpeg-manager-*")}, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
}

QByteArray TestRunner::readAll(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

void TestRunner::initTestCase()
{
    QVERIFY2(m_fixtureDir.isValid(), "fixture temp dir");
    m_ffmpeg = locateFfmpeg();
    QVERIFY2(m_ffmpeg.valid, qPrintable(m_ffmpeg.error));
    m_catalog = operationCatalog();
    QVERIFY(!m_catalog.isEmpty());

    QVERIFY2(!generateFixture(QStringLiteral("icon.jpg"),
                              {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("color=c=red:s=128x96"), QStringLiteral("-frames:v"),
                               QStringLiteral("1"), QStringLiteral("-q:v"), QStringLiteral("3")})
                 .isEmpty(),
             "icon.jpg fixture");
    QVERIFY2(!generateFixture(QStringLiteral("small.jpg"),
                              {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("color=c=blue:s=64x48"), QStringLiteral("-frames:v"),
                               QStringLiteral("1"), QStringLiteral("-q:v"), QStringLiteral("3")})
                 .isEmpty(),
             "small.jpg fixture");
    QVERIFY2(!generateFixture(QStringLiteral("big.png"),
                              {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("color=c=green:s=2000x1000"), QStringLiteral("-frames:v"),
                               QStringLiteral("1")})
                 .isEmpty(),
             "big.png fixture");
    QVERIFY2(!generateFixture(
                 QStringLiteral("video.mp4"),
                 {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                  QStringLiteral("testsrc=duration=1:size=160x120:rate=10"), QStringLiteral("-f"),
                  QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=frequency=440:duration=1"),
                  QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-pix_fmt"),
                  QStringLiteral("yuv420p"), QStringLiteral("-c:a"), QStringLiteral("aac"), QStringLiteral("-shortest")})
                 .isEmpty(),
             "video.mp4 fixture");
    QVERIFY2(!generateFixture(QStringLiteral("video_noaudio.mp4"),
                              {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("testsrc=duration=1:size=160x120:rate=10"), QStringLiteral("-c:v"),
                               QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p")})
                 .isEmpty(),
             "video_noaudio.mp4 fixture");
    QVERIFY2(!generateFixture(QStringLiteral("odd.mp4"),
                              {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("testsrc=duration=1:size=64x48:rate=10"), QStringLiteral("-f"),
                               QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("sine=frequency=440:duration=1"), QStringLiteral("-vf"),
                               QStringLiteral("scale=63:47"), QStringLiteral("-c:v"), QStringLiteral("libx264"),
                               QStringLiteral("-pix_fmt"), QStringLiteral("yuv444p"), QStringLiteral("-c:a"),
                               QStringLiteral("aac"), QStringLiteral("-shortest")})
                 .isEmpty(),
             "odd.mp4 fixture");
    QVERIFY2(!generateFixture(QStringLiteral("audio.wav"),
                              {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                               QStringLiteral("sine=frequency=440:duration=1")})
                 .isEmpty(),
             "audio.wav fixture");

    QFile broken(fixture(QStringLiteral("broken.jpg")));
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("this is definitely not a jpeg file");
    broken.close();
}

void TestRunner::plansPngJob()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());

    const QList<PlannedJob> jobs = planOne(input, QStringLiteral("image_png"), V({{"width", "64"}, {"height", "64"}}));
    QCOMPARE(jobs.size(), 1);
    const PlannedJob& job = jobs.first();
    QVERIFY2(job.planOk, qPrintable(job.planError));
    QCOMPARE(job.outputExt, QStringLiteral("png"));
    QCOMPARE(QFileInfo(job.finalPath).fileName(), QStringLiteral("icon.png"));
    QCOMPARE(QFileInfo(job.finalPath).absolutePath(), QDir(dir.path()).absolutePath());
    QVERIFY(job.tempPath != job.finalPath);
    QVERIFY(QFileInfo(job.tempPath).fileName().startsWith(QStringLiteral(".ffmpeg-manager-")));
    QVERIFY(QFileInfo(job.tempPath).fileName().endsWith(QStringLiteral(".png")));
    QCOMPARE(QFileInfo(job.tempPath).absolutePath(), QDir(dir.path()).absolutePath());
    QCOMPARE(job.args.first(), QStringLiteral("-i"));
    QCOMPARE(job.args.at(1), QFileInfo(input).absoluteFilePath());
    QCOMPARE(job.args.last(), job.tempPath);
    QVERIFY(job.producesFile);
    QVERIFY(job.commandLine.contains(QStringLiteral("-hide_banner")));
    QVERIFY(job.commandLine.contains(QStringLiteral("-progress")));
    QVERIFY(job.commandLine.contains(QFileInfo(m_ffmpeg.ffmpegPath).fileName()));
}

void TestRunner::runsPngFromJpg()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    const QByteArray originalBytes = readAll(input);
    QVERIFY(!originalBytes.isEmpty());
    const MediaInfo source = probe(input);
    QCOMPARE(source.width, 128);
    QCOMPARE(source.height, 96);

    const QList<PlannedJob> jobs = planOne(input, QStringLiteral("image_png"), V({{"width", "64"}, {"height", "64"}}));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    const QString finalPath = jobs.first().finalPath;

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QCOMPARE(runner.ffmpegPath(), m_ffmpeg.ffmpegPath);
    QSignalSpy startedSpy(&runner, SIGNAL(jobStarted(int,int,QString,QString,QString)));
    QSignalSpy progressSpy(&runner, SIGNAL(jobProgress(int,int)));
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    QVERIFY(startedSpy.isValid() && progressSpy.isValid() && finishedSpy.isValid() && batchSpy.isValid());

    runner.start(jobs);
    QVERIFY(runner.isRunning());
    QVERIFY2(waitForSpy(batchSpy, 1, 30000), "batch timeout");
    QVERIFY(!runner.isRunning());

    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);

    QCOMPARE(startedSpy.size(), 1);
    QCOMPARE(startedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(startedSpy.at(0).at(1).toInt(), 1);
    QCOMPARE(startedSpy.at(0).at(2).toString(), QStringLiteral("icon.jpg"));
    QCOMPARE(startedSpy.at(0).at(3).toString(), finalPath);
    QVERIFY(!startedSpy.at(0).at(4).toString().isEmpty());

    QCOMPARE(finishedSpy.size(), 1);
    QCOMPARE(finishedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(finishedSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(finishedSpy.at(0).at(2).toString(), finalPath);
    QVERIFY(finishedSpy.at(0).at(3).toString().isEmpty());
    QVERIFY(!finishedSpy.at(0).at(4).toString().isEmpty());
    QVERIFY(!progressSpy.isEmpty());
    for (const QList<QVariant>& call : progressSpy) {
        const int percent = call.at(1).toInt();
        QVERIFY(percent == -1 || (percent >= 0 && percent <= 100));
    }

    QVERIFY(QFileInfo::exists(finalPath));
    const MediaInfo result = probe(finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.kind, MediaKind::Image);
    QCOMPARE(result.ext, QStringLiteral("png"));
    QCOMPARE(result.width, 64);
    QCOMPARE(result.height, 64);
    QCOMPARE(readAll(input), originalBytes);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::icoLargeAutoSize()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("big.png"));
    QVERIFY(!input.isEmpty());
    const QByteArray originalBytes = readAll(input);
    QVERIFY(!originalBytes.isEmpty());

    const QList<PlannedJob> jobs = planOne(input, QStringLiteral("image_ico"));
    QCOMPARE(jobs.size(), 1);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    const QString finalPath = jobs.first().finalPath;
    QCOMPARE(QFileInfo(finalPath).fileName(), QStringLiteral("big.ico"));
    QVERIFY2(tokenAfter(jobs.first().args, QStringLiteral("-vf")) == QStringLiteral("scale=256:256"),
             qPrintable(jobs.first().args.join(QLatin1Char(' '))));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    QVERIFY(batchSpy.isValid());
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 30000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);

    const MediaInfo output = probe(finalPath);
    QVERIFY(output.readable);
    QCOMPARE(output.width, 256);
    QCOMPARE(output.height, 256);
    QCOMPARE(readAll(input), originalBytes);
    QVERIFY(tempFiles(dir.path()).isEmpty());
}

void TestRunner::collisionsUseNumberedNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    const QVariantMap size64 = V({{"width", "64"}, {"height", "64"}});

    auto runBatch = [this](const QList<PlannedJob>& jobs, int expectedOk) {
        JobRunner runner;
        runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
        QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
        runner.start(jobs);
        if (!waitForSpy(batchSpy, 1, 60000))
            return false;
        return batchSpy.at(0).at(0).toInt() == expectedOk && batchSpy.at(0).at(1).toInt() == 0
            && batchSpy.at(0).at(2).toInt() == 0;
    };

    // First run: icon.png.
    const QList<PlannedJob> first = planOne(input, QStringLiteral("image_png"), size64);
    QVERIFY2(first.first().planOk, qPrintable(first.first().planError));
    QCOMPARE(QFileInfo(first.first().finalPath).fileName(), QStringLiteral("icon.png"));
    QVERIFY(runBatch(first, 1));
    const QByteArray firstBytes = readAll(first.first().finalPath);
    QVERIFY(!firstBytes.isEmpty());

    // Second run with two files: icon (2).png and icon (3).png; icon.png stays untouched.
    const QList<JobRequest> requests = {makeRequest(input, QStringLiteral("image_png"), size64),
                                        makeRequest(input, QStringLiteral("image_png"), size64)};
    const QList<PlannedJob> second = planBatch(requests, m_ffmpeg.ffmpegPath);
    QCOMPARE(second.size(), 2);
    QVERIFY2(second.at(0).planOk, qPrintable(second.at(0).planError));
    QVERIFY2(second.at(1).planOk, qPrintable(second.at(1).planError));
    QCOMPARE(QFileInfo(second.at(0).finalPath).fileName(), QStringLiteral("icon (2).png"));
    QCOMPARE(QFileInfo(second.at(1).finalPath).fileName(), QStringLiteral("icon (3).png"));
    QVERIFY(second.at(0).finalPath != second.at(1).finalPath);
    QVERIFY(runBatch(second, 2));
    for (const PlannedJob& job : second) {
        const MediaInfo info = probe(job.finalPath);
        QVERIFY2(info.readable, qPrintable(info.error));
        QCOMPARE(info.width, 64);
        QCOMPARE(info.height, 64);
    }
    QCOMPARE(readAll(first.first().finalPath), firstBytes);

    // External reserved set is honored and extended with the chosen name.
    QSet<QString> reserved;
    reserved.insert(QDir::cleanPath(QDir(dir.path()).filePath(QStringLiteral("icon (4).png"))).toLower());
    const QList<PlannedJob> third =
        planBatch({makeRequest(input, QStringLiteral("image_png"), size64)}, m_ffmpeg.ffmpegPath, &reserved);
    QVERIFY2(third.first().planOk, qPrintable(third.first().planError));
    QCOMPARE(QFileInfo(third.first().finalPath).fileName(), QStringLiteral("icon (5).png"));
    QVERIFY(reserved.contains(QDir::cleanPath(third.first().finalPath).toLower()));
}

void TestRunner::plannerValidationAndCustomNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("out")));
    const QString outDir = QDir(dir.path()).filePath(QStringLiteral("out"));
    const QVariantMap size64 = V({{"width", "64"}, {"height", "64"}});

    QVERIFY(planBatch({}, m_ffmpeg.ffmpegPath).isEmpty());

    // No operation.
    JobRequest noOp = makeRequest(input, QStringLiteral("image_png"), size64);
    noOp.operation = nullptr;
    QList<PlannedJob> jobs = planBatch({noOp}, m_ffmpeg.ffmpegPath);
    QCOMPARE(jobs.size(), 1);
    QVERIFY(!jobs.first().planOk);
    QVERIFY(!jobs.first().planError.isEmpty());

    // Missing required size for resize.
    jobs = planOne(input, QStringLiteral("image_resize"));
    QVERIFY(!jobs.first().planOk);
    QVERIFY2(jobs.first().planError.contains(QStringLiteral("ширин"), Qt::CaseInsensitive),
             qPrintable(jobs.first().planError));

    // Missing source file.
    JobRequest missing = makeRequest(input, QStringLiteral("image_png"), size64);
    missing.info.path = QDir(dir.path()).filePath(QStringLiteral("missing.jpg"));
    jobs = planBatch({missing}, m_ffmpeg.ffmpegPath);
    QVERIFY(!jobs.first().planOk);
    QVERIFY2(jobs.first().planError.contains(QStringLiteral("не найден"), Qt::CaseInsensitive),
             qPrintable(jobs.first().planError));

    // Single file custom name: extension appended, mismatch rejected, bad characters rejected.
    jobs = planOne(input, QStringLiteral("image_png"), size64, QStringLiteral("my icon"));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("my icon.png"));

    jobs = planOne(input, QStringLiteral("image_png"), size64, QStringLiteral("my icon.jpg"));
    QVERIFY(!jobs.first().planOk);
    QVERIFY2(jobs.first().planError.contains(QStringLiteral("png")), qPrintable(jobs.first().planError));

    jobs = planOne(input, QStringLiteral("image_png"), size64, QStringLiteral("bad/name.png"));
    QVERIFY(!jobs.first().planOk);

    // Custom name is ignored for multi-file batches.
    jobs = planBatch({makeRequest(input, QStringLiteral("image_png"), size64, QStringLiteral("shared")),
                      makeRequest(input, QStringLiteral("image_png"), size64, QStringLiteral("shared"))},
                     m_ffmpeg.ffmpegPath);
    QCOMPARE(jobs.size(), 2);
    QVERIFY2(jobs.at(0).planOk, qPrintable(jobs.at(0).planError));
    QVERIFY2(jobs.at(1).planOk, qPrintable(jobs.at(1).planError));
    QCOMPARE(QFileInfo(jobs.at(0).finalPath).fileName(), QStringLiteral("icon.png"));
    QCOMPARE(QFileInfo(jobs.at(1).finalPath).fileName(), QStringLiteral("icon (2).png"));

    // Output directory override.
    jobs = planOne(input, QStringLiteral("image_png"), size64, {}, outDir);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(QFileInfo(jobs.first().finalPath).absolutePath(), QDir(outDir).absolutePath());
    QCOMPARE(QFileInfo(jobs.first().tempPath).absolutePath(), QDir(outDir).absolutePath());

    jobs = planOne(input, QStringLiteral("image_png"), size64, {}, QDir(dir.path()).filePath(QStringLiteral("nope")));
    QVERIFY(!jobs.first().planOk);
    QVERIFY2(jobs.first().planError.contains(QStringLiteral("не найдена"), Qt::CaseInsensitive),
             qPrintable(jobs.first().planError));

    // Suffix is added only when the output extension equals the source extension.
    jobs = planOne(input, QStringLiteral("image_resize"), V({{"width", "64"}}));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("icon_resized.jpg"));

    jobs = planOne(input, QStringLiteral("audio_mp3"));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("icon.mp3"));
}

void TestRunner::batchContinuesAfterFailure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString good = copyFixture(dir, QStringLiteral("icon.jpg"));
    const QString bad = copyFixture(dir, QStringLiteral("broken.jpg"));
    QVERIFY(!good.isEmpty() && !bad.isEmpty());
    const QVariantMap size64 = V({{"width", "64"}, {"height", "64"}});

    // Request 0 fails planning (resize needs a size); 1 succeeds; 2 fails inside ffmpeg.
    const QList<JobRequest> requests = {makeRequest(good, QStringLiteral("image_resize")),
                                        makeRequest(good, QStringLiteral("image_png"), size64),
                                        makeRequest(bad, QStringLiteral("image_png"), size64)};
    const QList<PlannedJob> jobs = planBatch(requests, m_ffmpeg.ffmpegPath);
    QCOMPARE(jobs.size(), 3);
    QVERIFY(!jobs.at(0).planOk);
    QVERIFY(!jobs.at(0).planError.isEmpty());
    QVERIFY2(jobs.at(1).planOk, qPrintable(jobs.at(1).planError));
    QVERIFY2(jobs.at(2).planOk, qPrintable(jobs.at(2).planError));
    QCOMPARE(QFileInfo(jobs.at(1).finalPath).fileName(), QStringLiteral("icon.png"));
    QCOMPARE(QFileInfo(jobs.at(2).finalPath).fileName(), QStringLiteral("broken.png"));
    const MediaInfo badInfo = probe(bad);
    QVERIFY(!badInfo.readable);

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy startedSpy(&runner, SIGNAL(jobStarted(int,int,QString,QString,QString)));
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 60000), "batch timeout");

    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 2);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);
    QCOMPARE(startedSpy.size(), 2);
    QCOMPARE(startedSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(startedSpy.at(1).at(0).toInt(), 2);

    QCOMPARE(finishedSpy.size(), 3);
    // Index 0: plan failure reported without launching ffmpeg.
    QCOMPARE(finishedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(finishedSpy.at(0).at(1).toInt(), 1);
    QCOMPARE(finishedSpy.at(0).at(3).toString(), jobs.at(0).planError);
    // Index 1: success.
    QCOMPARE(finishedSpy.at(1).at(0).toInt(), 1);
    QCOMPARE(finishedSpy.at(1).at(1).toInt(), 0);
    QVERIFY(finishedSpy.at(1).at(3).toString().isEmpty());
    // Index 2: runtime failure with error and details.
    QCOMPARE(finishedSpy.at(2).at(0).toInt(), 2);
    QCOMPARE(finishedSpy.at(2).at(1).toInt(), 1);
    QVERIFY(!finishedSpy.at(2).at(3).toString().isEmpty());
    QVERIFY(!finishedSpy.at(2).at(4).toString().isEmpty());
    QVERIFY(!finishedSpy.at(2).at(5).toString().isEmpty());

    QVERIFY(QFileInfo::exists(jobs.at(1).finalPath));
    QVERIFY(!QFileInfo::exists(jobs.at(2).finalPath));
    QVERIFY(QFileInfo::exists(bad));
    QCOMPARE(readAll(bad), QByteArray("this is definitely not a jpeg file"));
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::cyrillicAndSpacesInPaths()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sub = QDir(dir.path()).filePath(QStringLiteral("папка с пробелами"));
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("папка с пробелами")));
    const QString input = QDir(sub).filePath(QStringLiteral("иконка сервера.jpg"));
    QVERIFY(QFile::copy(fixture(QStringLiteral("icon.jpg")), input));
    const QByteArray originalBytes = readAll(input);

    const QList<PlannedJob> jobs =
        planOne(input, QStringLiteral("image_png"), V({{"width", "48"}, {"height", "32"}}));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("иконка сервера.png"));
    QCOMPARE(QFileInfo(jobs.first().finalPath).absolutePath(), QDir(sub).absolutePath());
    QVERIFY(jobs.first().args.at(1).contains(QStringLiteral("папка с пробелами")));
    QVERIFY(jobs.first().args.at(1).contains(QStringLiteral("иконка сервера.jpg")));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 30000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    const MediaInfo result = probe(jobs.first().finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.width, 48);
    QCOMPARE(result.height, 32);
    QCOMPARE(readAll(input), originalBytes);
    QVERIFY(tempFiles(sub).isEmpty());
    QVERIFY(tempFiles(dir.path()).isEmpty());
}

void TestRunner::manualModeAndPreview()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    const QString absInput = QFileInfo(input).absoluteFilePath();

    auto runJobs = [this](const QList<PlannedJob>& jobs) {
        JobRunner runner;
        runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
        QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
        runner.start(jobs);
        return waitForSpy(batchSpy, 1, 30000) && batchSpy.at(0).at(0).toInt() == 1
            && batchSpy.at(0).at(1).toInt() == 0;
    };

    // Explicit placeholders; quotes are parsed out of the token; custom result name.
    QVariantMap values = V({{"args", "-i {input} -vf \"scale=40:40\" {output}"}, {"ext", "png"}});
    QList<PlannedJob> jobs = planOne(input, QStringLiteral("manual"), values, QStringLiteral("результат с пробелом"));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(jobs.first().outputExt, QStringLiteral("png"));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("результат с пробелом.png"));
    QVERIFY(jobs.first().args.contains(QStringLiteral("-vf")));
    QVERIFY(jobs.first().args.contains(QStringLiteral("scale=40:40")));
    QVERIFY(!jobs.first().args.contains(QStringLiteral("\"scale=40:40\"")));
    QVERIFY(jobs.first().commandLine.contains(QStringLiteral("scale=40:40")));
    QVERIFY(runJobs(jobs));
    MediaInfo result = probe(jobs.first().finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.width, 40);
    QCOMPARE(result.height, 40);
    QVERIFY(tempFiles(dir.path()).isEmpty());

    // Missing {input} and {output} are inserted automatically.
    values = V({{"args", "-vf hflip -frames:v 1"}, {"ext", "png"}});
    jobs = planOne(input, QStringLiteral("manual"), values, QStringLiteral("flipped"));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(jobs.first().args, QStringList({"-i", absInput, "-vf", "hflip", "-frames:v", "1", jobs.first().tempPath}));
    QVERIFY(runJobs(jobs));
    result = probe(jobs.first().finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.width, 128);
    QCOMPARE(result.height, 96);
    QVERIFY(tempFiles(dir.path()).isEmpty());

    // Extension defaults to the source extension and same-extension output gets the manual suffix.
    values = V({{"args", "-vf hflip {output}"}});
    jobs = planOne(input, QStringLiteral("manual"), values);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(jobs.first().outputExt, QStringLiteral("jpg"));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("icon_manual.jpg"));

    // Invalid manual arguments are rejected at plan time.
    jobs = planOne(input, QStringLiteral("manual"), V({{"args", "-vf \"unterminated"}, {"ext", "png"}}));
    QVERIFY(!jobs.first().planOk);
    QVERIFY2(jobs.first().planError.contains(QStringLiteral("кавыч"), Qt::CaseInsensitive),
             qPrintable(jobs.first().planError));

    jobs = planOne(input, QStringLiteral("manual"), V({{"args", "   "}, {"ext", "png"}}));
    QVERIFY(!jobs.first().planOk);

    jobs = planOne(input, QStringLiteral("manual"), V({{"args", "-i {input} {output}"}, {"ext", "bad ext"}}));
    QVERIFY(!jobs.first().planOk);
}

void TestRunner::relativeCropBatch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString wide = copyFixture(dir, QStringLiteral("icon.jpg"));
    const QString small = copyFixture(dir, QStringLiteral("small.jpg"));
    QVERIFY(!wide.isEmpty() && !small.isEmpty());
    const QByteArray wideBytes = readAll(wide);
    const QByteArray smallBytes = readAll(small);
    QVERIFY(!wideBytes.isEmpty() && !smallBytes.isEmpty());

    const QVariantMap relative = V({{"cropMode", "relative"},
                                   {"relLeft", "0.25"},
                                   {"relTop", "0.25"},
                                   {"relRight", "0.75"},
                                   {"relBottom", "0.75"}});
    const QList<PlannedJob> jobs =
        planBatch({makeRequest(wide, QStringLiteral("image_crop"), relative),
                   makeRequest(small, QStringLiteral("image_crop"), relative)},
                  m_ffmpeg.ffmpegPath);
    QCOMPARE(jobs.size(), 2);
    QVERIFY2(jobs.at(0).planOk, qPrintable(jobs.at(0).planError));
    QVERIFY2(jobs.at(1).planOk, qPrintable(jobs.at(1).planError));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 60000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 2);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);

    const MediaInfo wideInfo = probe(jobs.at(0).finalPath);
    QVERIFY2(wideInfo.readable, qPrintable(wideInfo.error));
    QCOMPARE(wideInfo.width, 64);
    QCOMPARE(wideInfo.height, 48);
    const MediaInfo smallInfo = probe(jobs.at(1).finalPath);
    QVERIFY2(smallInfo.readable, qPrintable(smallInfo.error));
    QCOMPARE(smallInfo.width, 32);
    QCOMPARE(smallInfo.height, 24);
    QCOMPARE(readAll(wide), wideBytes);
    QCOMPARE(readAll(small), smallBytes);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::videoAudioSmoke()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString video = copyFixture(dir, QStringLiteral("video.mp4"));
    const QString noAudio = copyFixture(dir, QStringLiteral("video_noaudio.mp4"));
    const QString audio = copyFixture(dir, QStringLiteral("audio.wav"));
    QVERIFY(!video.isEmpty() && !noAudio.isEmpty() && !audio.isEmpty());

    const QList<JobRequest> requests = {
        makeRequest(video, QStringLiteral("audio_mp3")),
        makeRequest(video, QStringLiteral("video_webm"), V({{"width", "96"}})),
        makeRequest(video, QStringLiteral("video_gif"), V({{"fps", "5"}, {"width", "80"}})),
        makeRequest(video, QStringLiteral("video_frame"), V({{"moment", "0"}})),
        makeRequest(audio, QStringLiteral("audio_flac")),
        makeRequest(noAudio, QStringLiteral("video_speed")),
    };
    const QList<PlannedJob> jobs = planBatch(requests, m_ffmpeg.ffmpegPath);
    QCOMPARE(jobs.size(), requests.size());
    const QStringList expectedNames = {QStringLiteral("video.mp3"), QStringLiteral("video.webm"),
                                       QStringLiteral("video.gif"), QStringLiteral("video.png"),
                                       QStringLiteral("audio.flac"), QStringLiteral("video_noaudio_speed.mp4")};
    for (qsizetype i = 0; i < jobs.size(); ++i) {
        QVERIFY2(jobs.at(i).planOk, qPrintable(QStringLiteral("job %1: %2").arg(i).arg(jobs.at(i).planError)));
        QCOMPARE(QFileInfo(jobs.at(i).finalPath).fileName(), expectedNames.at(i));
    }

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 120000), "batch timeout");
    const QString failSummary = [&finishedSpy]() {
        QStringList lines;
        for (const QList<QVariant>& call : finishedSpy) {
            if (call.at(1).toInt() != 0)
                lines << QStringLiteral("job %1: %2").arg(call.at(0).toInt()).arg(call.at(5).toString());
        }
        return lines.join(QLatin1Char('\n'));
    }();
    QVERIFY2(failSummary.isEmpty(), qPrintable(failSummary));
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 6);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);
    if (QTest::currentTestFailed())
        return;

    const MediaInfo mp3 = probe(jobs.at(0).finalPath);
    QVERIFY2(mp3.readable, qPrintable(mp3.error));
    QCOMPARE(mp3.kind, MediaKind::Audio);
    QVERIFY(mp3.durationSec > 0.5 && mp3.durationSec < 1.6);

    const MediaInfo webm = probe(jobs.at(1).finalPath);
    QVERIFY2(webm.readable, qPrintable(webm.error));
    QCOMPARE(webm.kind, MediaKind::Video);
    QCOMPARE(webm.width, 96);
    QCOMPARE(webm.height, 72);
    QVERIFY(webm.hasAudio);

    const MediaInfo gif = probe(jobs.at(2).finalPath);
    QVERIFY2(gif.readable, qPrintable(gif.error));
    QCOMPARE(gif.kind, MediaKind::Video);
    QCOMPARE(gif.width, 80);
    QCOMPARE(gif.ext, QStringLiteral("gif"));

    const MediaInfo frame = probe(jobs.at(3).finalPath);
    QVERIFY2(frame.readable, qPrintable(frame.error));
    QCOMPARE(frame.kind, MediaKind::Image);
    QCOMPARE(frame.width, 160);
    QCOMPARE(frame.height, 120);

    const MediaInfo flac = probe(jobs.at(4).finalPath);
    QVERIFY2(flac.readable, qPrintable(flac.error));
    QCOMPARE(flac.kind, MediaKind::Audio);
    QVERIFY(flac.durationSec > 0.5 && flac.durationSec < 1.6);

    const MediaInfo speed = probe(jobs.at(5).finalPath);
    QVERIFY2(speed.readable, qPrintable(speed.error));
    QCOMPARE(speed.kind, MediaKind::Video);
    QVERIFY(!speed.hasAudio);
    QVERIFY2(speed.durationSec > 0.15 && speed.durationSec < 0.9, qPrintable(QString::number(speed.durationSec)));
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::imageUpscaleSmoke()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    const QByteArray originalBytes = readAll(input);
    QVERIFY(!originalBytes.isEmpty());

    const QList<PlannedJob> jobs = planOne(input, QStringLiteral("image_upscale"), V({{"factor", "×2"}}));
    QCOMPARE(jobs.size(), 1);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    const QString finalPath = jobs.first().finalPath;
    QCOMPARE(QFileInfo(finalPath).fileName(), QStringLiteral("icon_upscaled.jpg"));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 30000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);
    QVERIFY2(finishedSpy.at(0).at(1).toInt() == 0, qPrintable(finishedSpy.at(0).at(4).toString()));

    QVERIFY(QFileInfo::exists(finalPath));
    const MediaInfo result = probe(finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.kind, MediaKind::Image);
    QCOMPARE(result.ext, QStringLiteral("jpg"));
    QCOMPARE(result.width, 256);
    QCOMPARE(result.height, 192);
    QCOMPARE(readAll(input), originalBytes);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::videoUpscaleSmoke()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("video.mp4"));
    QVERIFY(!input.isEmpty());
    const QByteArray originalBytes = readAll(input);
    QVERIFY(!originalBytes.isEmpty());

    const QList<PlannedJob> jobs = planOne(input, QStringLiteral("video_upscale"), V({{"factor", "×2"}}));
    QCOMPARE(jobs.size(), 1);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    const QString finalPath = jobs.first().finalPath;
    QCOMPARE(QFileInfo(finalPath).fileName(), QStringLiteral("video_upscaled.mp4"));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 60000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);
    QVERIFY2(finishedSpy.at(0).at(1).toInt() == 0, qPrintable(finishedSpy.at(0).at(4).toString()));

    QVERIFY(QFileInfo::exists(finalPath));
    const MediaInfo result = probe(finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.kind, MediaKind::Video);
    QCOMPARE(result.ext, QStringLiteral("mp4"));
    QCOMPARE(result.width, 320);
    QCOMPARE(result.height, 240);
    QVERIFY(result.hasAudio);
    QCOMPARE(readAll(input), originalBytes);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));

    // Odd source dimensions with ×3 round down to even sides for H.264 yuv420p.
    const QString odd = copyFixture(dir, QStringLiteral("odd.mp4"));
    QVERIFY(!odd.isEmpty());
    const MediaInfo oddInfo = probe(odd);
    QCOMPARE(oddInfo.width, 63);
    QCOMPARE(oddInfo.height, 47);
    const QByteArray oddBytes = readAll(odd);
    const QList<PlannedJob> oddJobs = planOne(odd, QStringLiteral("video_upscale"), V({{"factor", "×3"}}));
    QCOMPARE(oddJobs.size(), 1);
    QVERIFY2(oddJobs.first().planOk, qPrintable(oddJobs.first().planError));
    JobRunner oddRunner;
    oddRunner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy oddFinishedSpy(&oddRunner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy oddBatchSpy(&oddRunner, SIGNAL(batchFinished(int,int,int)));
    oddRunner.start(oddJobs);
    QVERIFY2(waitForSpy(oddBatchSpy, 1, 60000), "odd batch timeout");
    QCOMPARE(oddBatchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(oddBatchSpy.at(0).at(1).toInt(), 0);
    QVERIFY2(oddFinishedSpy.at(0).at(1).toInt() == 0,
             qPrintable(oddFinishedSpy.at(0).at(4).toString()));
    const MediaInfo oddResult = probe(oddJobs.first().finalPath);
    QVERIFY2(oddResult.readable, qPrintable(oddResult.error));
    QCOMPARE(oddResult.width, 188);
    QCOMPARE(oddResult.height, 140);
    QCOMPARE(readAll(odd), oddBytes);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::libplaceboSmoke()
{
    if (!m_ffmpeg.hasLibplacebo)
        QSKIP("Локальная сборка ffmpeg без фильтра libplacebo");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    const QList<PlannedJob> jobs = planOne(input, QStringLiteral("image_upscale"),
                                           V({{"factor", "×2"}, {"backend", "libplacebo (GPU, Vulkan)"}}));
    QCOMPARE(jobs.size(), 1);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 60000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QVERIFY2(finishedSpy.at(0).at(1).toInt() == 0, qPrintable(finishedSpy.at(0).at(4).toString()));

    const MediaInfo result = probe(jobs.first().finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.width, 256);
    QCOMPARE(result.height, 192);
}

void TestRunner::oddDimensionsAreHandled()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString odd = copyFixture(dir, QStringLiteral("odd.mp4"));
    const QString even = copyFixture(dir, QStringLiteral("video.mp4"));
    QVERIFY(!odd.isEmpty() && !even.isEmpty());
    const MediaInfo oddInfo = probe(odd);
    QVERIFY2(oddInfo.readable, qPrintable(oddInfo.error));
    QCOMPARE(oddInfo.width, 63);
    QCOMPARE(oddInfo.height, 47);

    // Explicit odd sizes for H.264 are rejected at plan time.
    QList<PlannedJob> jobs =
        planOne(even, QStringLiteral("video_resize"), V({{"width", "641"}, {"height", "359"}}));
    QCOMPARE(jobs.size(), 1);
    QVERIFY(!jobs.first().planOk);
    QVERIFY2(jobs.first().planError.contains(QStringLiteral("чётн")), qPrintable(jobs.first().planError));
    jobs = planOne(even, QStringLiteral("video_mp4"), V({{"width", "641"}}));
    QVERIFY(!jobs.first().planOk);

    // Re-encoding odd-dimension sources without scaling still succeeds and rounds to even.
    const QList<JobRequest> requests = {
        makeRequest(odd, QStringLiteral("video_trim"), V({{"duration", "0.5"}})),
        makeRequest(odd, QStringLiteral("video_speed"), V({{"speed", "2"}})),
        makeRequest(odd, QStringLiteral("video_rotate")),
        makeRequest(even, QStringLiteral("video_resize"), V({{"width", "100"}, {"height", "80"}})),
    };
    jobs = planBatch(requests, m_ffmpeg.ffmpegPath);
    const QStringList expectedNames = {QStringLiteral("odd_trimmed.mp4"), QStringLiteral("odd_speed.mp4"),
                                       QStringLiteral("odd_rotated.mp4"), QStringLiteral("video_resized.mp4")};
    for (qsizetype i = 0; i < jobs.size(); ++i) {
        QVERIFY2(jobs.at(i).planOk, qPrintable(jobs.at(i).planError));
        QCOMPARE(QFileInfo(jobs.at(i).finalPath).fileName(), expectedNames.at(i));
    }

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 120000), "batch timeout");
    const QString failSummary = [&finishedSpy]() {
        QStringList lines;
        for (const QList<QVariant>& call : finishedSpy) {
            if (call.at(1).toInt() != 0)
                lines << QStringLiteral("job %1: %2").arg(call.at(0).toInt()).arg(call.at(5).toString());
        }
        return lines.join(QLatin1Char('\n'));
    }();
    QVERIFY2(failSummary.isEmpty(), qPrintable(failSummary));
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 4);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);

    const MediaInfo trimmed = probe(jobs.at(0).finalPath);
    QVERIFY2(trimmed.readable, qPrintable(trimmed.error));
    QCOMPARE(trimmed.width, 62);
    QCOMPARE(trimmed.height, 46);
    for (int i = 0; i < 4; ++i) {
        const MediaInfo info = probe(jobs.at(i).finalPath);
        QVERIFY2(info.readable, qPrintable(QStringLiteral("job %1: %2").arg(i).arg(info.error)));
        QCOMPARE(info.width % 2, 0);
        QCOMPARE(info.height % 2, 0);
    }
    const MediaInfo rotated = probe(jobs.at(2).finalPath);
    QCOMPARE(rotated.width, 46);
    QCOMPARE(rotated.height, 62);
    const MediaInfo resized = probe(jobs.at(3).finalPath);
    QCOMPARE(resized.width, 100);
    QCOMPARE(resized.height, 80);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::invalidCommandFailsAndCleansTemp()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString video = copyFixture(dir, QStringLiteral("video.mp4"));
    QVERIFY(!video.isEmpty());
    const QVariantMap values =
        V({{"args", "-i {input} -c:v definitely_not_a_codec {output}"}, {"ext", "mp4"}});
    const QList<PlannedJob> jobs = planOne(video, QStringLiteral("manual"), values);
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QVERIFY(QFileInfo(jobs.first().finalPath).fileName() == QStringLiteral("video_manual.mp4"));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(batchSpy, 1, 30000), "batch timeout");
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 0);
    QCOMPARE(finishedSpy.size(), 1);
    QCOMPARE(finishedSpy.at(0).at(1).toInt(), 1);
    const QString errorText = finishedSpy.at(0).at(3).toString();
    const QString commandLine = finishedSpy.at(0).at(4).toString();
    const QString details = finishedSpy.at(0).at(5).toString();
    QVERIFY(!errorText.isEmpty());
    QVERIFY(commandLine.contains(QStringLiteral("-hide_banner")));
    QVERIFY2(details.contains(QStringLiteral("definitely_not_a_codec")), qPrintable(details));
    QVERIFY(!QFileInfo::exists(jobs.first().finalPath));
    QVERIFY(QFileInfo::exists(video));
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

QString longManualTemplate()
{
    return QStringLiteral("-re -f lavfi -i testsrc=duration=20:size=160x120:rate=10 -re -f lavfi -i sine=duration=20 "
                          "-metadata \"comment={input}\" -c:v libx264 -preset ultrafast -c:a aac -shortest {output}");
}

void TestRunner::cancelAllStopsBatch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString video = copyFixture(dir, QStringLiteral("video.mp4"));
    QVERIFY(!video.isEmpty());
    const QList<PlannedJob> jobs =
        planOne(video, QStringLiteral("manual"), V({{"args", longManualTemplate()}, {"ext", "mp4"}}), QStringLiteral("long"));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));
    QCOMPARE(QFileInfo(jobs.first().finalPath).fileName(), QStringLiteral("long.mp4"));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy startedSpy(&runner, SIGNAL(jobStarted(int,int,QString,QString,QString)));
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(startedSpy, 1, 5000), "job did not start");
    QTest::qWait(400);
    QVERIFY(runner.isRunning());

    QElapsedTimer timer;
    timer.start();
    runner.cancelAll();
    QVERIFY2(waitForSpy(batchSpy, 1, 10000), "cancel timeout");
    QVERIFY2(timer.elapsed() < 8000, qPrintable(QString::number(timer.elapsed())));
    QVERIFY(!runner.isRunning());
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 1);
    QCOMPARE(finishedSpy.size(), 1);
    QCOMPARE(finishedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(finishedSpy.at(0).at(1).toInt(), 2);
    QVERIFY(finishedSpy.at(0).at(3).toString().isEmpty());
    QVERIFY(!QFileInfo::exists(jobs.first().finalPath));
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

void TestRunner::cancelAllBeforeStartMarksAllCanceled()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString input = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!input.isEmpty());
    const QList<PlannedJob> jobs =
        planOne(input, QStringLiteral("image_png"), V({{"width", "64"}, {"height", "64"}}));
    QVERIFY2(jobs.first().planOk, qPrintable(jobs.first().planError));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy startedSpy(&runner, SIGNAL(jobStarted(int,int,QString,QString,QString)));
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    runner.cancelAll();
    QVERIFY2(waitForSpy(batchSpy, 1, 10000), "batch timeout");
    QCOMPARE(startedSpy.size(), 0);
    QCOMPARE(finishedSpy.size(), 1);
    QCOMPARE(finishedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(finishedSpy.at(0).at(1).toInt(), 2);
    QCOMPARE(batchSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 1);
    QVERIFY(!QFileInfo::exists(jobs.first().finalPath));
    QVERIFY(tempFiles(dir.path()).isEmpty());
}

void TestRunner::cancelCurrentContinuesWithNextJob()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString video = copyFixture(dir, QStringLiteral("video.mp4"));
    const QString image = copyFixture(dir, QStringLiteral("icon.jpg"));
    QVERIFY(!video.isEmpty() && !image.isEmpty());

    const QList<JobRequest> requests = {
        makeRequest(video, QStringLiteral("manual"), V({{"args", longManualTemplate()}, {"ext", "mp4"}}),
                    QStringLiteral("long")),
        makeRequest(image, QStringLiteral("image_png"), V({{"width", "64"}, {"height", "64"}})),
    };
    const QList<PlannedJob> jobs = planBatch(requests, m_ffmpeg.ffmpegPath);
    QCOMPARE(jobs.size(), 2);
    QVERIFY2(jobs.at(0).planOk, qPrintable(jobs.at(0).planError));
    QVERIFY2(jobs.at(1).planOk, qPrintable(jobs.at(1).planError));
    QCOMPARE(QFileInfo(jobs.at(0).finalPath).fileName(), QStringLiteral("video_manual.mp4"));
    QCOMPARE(QFileInfo(jobs.at(1).finalPath).fileName(), QStringLiteral("icon.png"));

    JobRunner runner;
    runner.setFfmpegPath(m_ffmpeg.ffmpegPath);
    QSignalSpy startedSpy(&runner, SIGNAL(jobStarted(int,int,QString,QString,QString)));
    QSignalSpy finishedSpy(&runner, SIGNAL(jobFinished(int,int,QString,QString,QString,QString)));
    QSignalSpy batchSpy(&runner, SIGNAL(batchFinished(int,int,int)));
    runner.start(jobs);
    QVERIFY2(waitForSpy(startedSpy, 1, 5000), "first job did not start");
    QTest::qWait(400);
    runner.cancelCurrent();
    QVERIFY2(waitForSpy(batchSpy, 1, 30000), "batch timeout");

    QCOMPARE(batchSpy.at(0).at(0).toInt(), 1);
    QCOMPARE(batchSpy.at(0).at(1).toInt(), 0);
    QCOMPARE(batchSpy.at(0).at(2).toInt(), 1);
    QCOMPARE(startedSpy.size(), 2);
    QCOMPARE(startedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(startedSpy.at(1).at(0).toInt(), 1);
    QCOMPARE(finishedSpy.size(), 2);
    QCOMPARE(finishedSpy.at(0).at(0).toInt(), 0);
    QCOMPARE(finishedSpy.at(0).at(1).toInt(), 2);
    QCOMPARE(finishedSpy.at(1).at(0).toInt(), 1);
    QCOMPARE(finishedSpy.at(1).at(1).toInt(), 0);

    QVERIFY(!QFileInfo::exists(jobs.at(0).finalPath));
    QVERIFY(QFileInfo::exists(jobs.at(1).finalPath));
    const MediaInfo result = probe(jobs.at(1).finalPath);
    QVERIFY2(result.readable, qPrintable(result.error));
    QCOMPARE(result.width, 64);
    QCOMPARE(result.height, 64);
    QVERIFY2(tempFiles(dir.path()).isEmpty(), qPrintable(tempFiles(dir.path()).join(QLatin1Char(','))));
}

QTEST_GUILESS_MAIN(TestRunner)
#include "test_runner.moc"



