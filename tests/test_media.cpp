#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include "core/FfmpegLocator.h"
#include "core/MediaProbe.h"

using namespace core;

class TestMedia : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void locateFfmpegFindsInstalledTools();
    void locateFfmpegIgnoresBadConfiguredPath();
    void locateFfmpegDetectsLibplacebo();
    void filterListParsing();
    void probeImage();
    void probeVideoWithAudio();
    void probeAudio();
    void probeGifIsVideo();
    void probeBrokenFile();
    void probeMissingFile();
    void probeWithoutFfmpeg();
    void labelsAndSummary();

private:
    QString makeMedia(const QString& name, const QStringList& args);

    QTemporaryDir m_dir;
    FfmpegInfo m_ffmpeg;
};

QString TestMedia::makeMedia(const QString& name, const QStringList& args)
{
    QStringList full = args;
    full << QStringLiteral("-y") << QDir(m_dir.path()).filePath(name);
    QProcess proc;
    proc.start(m_ffmpeg.ffmpegPath, full);
    if (!proc.waitForFinished(60000) || proc.exitCode() != 0) {
        qWarning() << "fixture failed:" << name << proc.readAllStandardError();
        return {};
    }
    return QDir(m_dir.path()).filePath(name);
}

void TestMedia::initTestCase()
{
    QVERIFY2(m_dir.isValid(), "temporary dir");
    m_ffmpeg = locateFfmpeg();
    QVERIFY2(m_ffmpeg.valid, qPrintable(m_ffmpeg.error));
}

void TestMedia::locateFfmpegFindsInstalledTools()
{
    const FfmpegInfo info = locateFfmpeg();
    QVERIFY2(info.valid, qPrintable(info.error));
    QVERIFY(QFileInfo::exists(info.ffmpegPath));
    QVERIFY(QFileInfo::exists(info.ffprobePath));
    QVERIFY(info.version.contains(QRegularExpression(QStringLiteral("\\d+\\.\\d+"))));
}

void TestMedia::locateFfmpegIgnoresBadConfiguredPath()
{
    const FfmpegInfo info = locateFfmpeg(QStringLiteral("C:/definitely/not/here/ffmpeg.exe"));
    QVERIFY2(info.valid, qPrintable(info.error));
    QVERIFY(QFileInfo::exists(info.ffmpegPath));
}

void TestMedia::locateFfmpegDetectsLibplacebo()
{
    QProcess proc;
    proc.start(m_ffmpeg.ffmpegPath, {QStringLiteral("-hide_banner"), QStringLiteral("-filters")});
    QVERIFY(proc.waitForStarted(3000));
    QVERIFY(proc.waitForFinished(5000));
    QCOMPARE(proc.exitCode(), 0);
    const QString out = QString::fromUtf8(proc.readAllStandardOutput() + proc.readAllStandardError());
    const bool expected = hasFilterInList(out, QStringLiteral("libplacebo"));
    QCOMPARE(m_ffmpeg.hasLibplacebo, expected);
    if (m_ffmpeg.ffmpegPath.contains(QStringLiteral("essentials"), Qt::CaseInsensitive))
        QVERIFY(!m_ffmpeg.hasLibplacebo);
}

void TestMedia::filterListParsing()
{
    const QString sample = QStringLiteral(
        "Filters:\n"
        "  T.. = Timeline support\n"
        "  ------ --------------------------------------------\n"
        " .. scale             V->V       Scale the input video size and/or convert the image format.\n"
        " .. libplacebo        V->V       GPU accelerated video processing.\n"
        " .. vpp_qsv           V->V       Some description mentioning libplacebo.\n");
    QVERIFY(hasFilterInList(sample, QStringLiteral("libplacebo")));
    QVERIFY(hasFilterInList(sample, QStringLiteral("scale")));
    QVERIFY(!hasFilterInList(sample, QStringLiteral("placebo")));
    QVERIFY(!hasFilterInList(sample, QStringLiteral("libplacebo2")));
    QVERIFY(!hasFilterInList(sample, QStringLiteral("nonexistent")));
    QVERIFY(!hasFilterInList(QString(), QStringLiteral("libplacebo")));

    const QString descriptionOnly = QStringLiteral(
        "Filters:\n"
        " .. scale             V->V       Runs libplacebo internally.\n"
        " .. vpp_qsv           V->V       libplacebo-like processing.\n");
    QVERIFY(!hasFilterInList(descriptionOnly, QStringLiteral("libplacebo")));
}

void TestMedia::probeImage()
{
    const QString path = makeMedia(QStringLiteral("image.png"),
                                   {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                                    QStringLiteral("color=c=red:s=128x96"), QStringLiteral("-frames:v"),
                                    QStringLiteral("1")});
    QVERIFY(!path.isEmpty());
    const MediaInfo info = probeMedia(m_ffmpeg, path);
    QVERIFY2(info.readable, qPrintable(info.error));
    QCOMPARE(info.kind, MediaKind::Image);
    QCOMPARE(info.ext, QStringLiteral("png"));
    QCOMPARE(info.width, 128);
    QCOMPARE(info.height, 96);
    QVERIFY(info.sizeBytes > 0);
}

void TestMedia::probeVideoWithAudio()
{
    const QString path = makeMedia(
        QStringLiteral("video.mp4"),
        {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
         QStringLiteral("testsrc=duration=1:size=160x120:rate=10"), QStringLiteral("-f"), QStringLiteral("lavfi"),
         QStringLiteral("-i"), QStringLiteral("sine=frequency=440:duration=1"), QStringLiteral("-c:v"),
         QStringLiteral("libx264"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), QStringLiteral("-c:a"),
         QStringLiteral("aac"), QStringLiteral("-shortest")});
    QVERIFY(!path.isEmpty());
    const MediaInfo info = probeMedia(m_ffmpeg, path);
    QVERIFY2(info.readable, qPrintable(info.error));
    QCOMPARE(info.kind, MediaKind::Video);
    QCOMPARE(info.width, 160);
    QCOMPARE(info.height, 120);
    QVERIFY(info.durationSec > 0.7 && info.durationSec < 1.6);
}

void TestMedia::probeAudio()
{
    const QString path = makeMedia(
        QStringLiteral("audio.wav"),
        {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
         QStringLiteral("sine=frequency=440:duration=1")});
    QVERIFY(!path.isEmpty());
    const MediaInfo info = probeMedia(m_ffmpeg, path);
    QVERIFY2(info.readable, qPrintable(info.error));
    QCOMPARE(info.kind, MediaKind::Audio);
    QVERIFY(info.durationSec > 0.7 && info.durationSec < 1.6);
    QCOMPARE(info.width, 0);
}

void TestMedia::probeGifIsVideo()
{
    const QString path = makeMedia(
        QStringLiteral("anim.gif"),
        {QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
         QStringLiteral("testsrc=duration=1:size=64x48:rate=5"), QStringLiteral("-c:v"), QStringLiteral("gif")});
    QVERIFY(!path.isEmpty());
    const MediaInfo info = probeMedia(m_ffmpeg, path);
    QVERIFY2(info.readable, qPrintable(info.error));
    QCOMPARE(info.kind, MediaKind::Video);
    QCOMPARE(info.ext, QStringLiteral("gif"));
}

void TestMedia::probeBrokenFile()
{
    const QString path = QDir(m_dir.path()).filePath(QStringLiteral("broken.mp4"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("this is not a media file");
    file.close();

    const MediaInfo info = probeMedia(m_ffmpeg, path);
    QVERIFY(!info.readable);
    QCOMPARE(info.kind, MediaKind::Unknown);
    QCOMPARE(info.ext, QStringLiteral("mp4"));
    QVERIFY(!info.error.isEmpty());
    QVERIFY(info.sizeBytes > 0);
}

void TestMedia::probeMissingFile()
{
    const MediaInfo info = probeMedia(m_ffmpeg, QDir(m_dir.path()).filePath(QStringLiteral("nope.png")));
    QVERIFY(!info.readable);
    QCOMPARE(info.kind, MediaKind::Unknown);
    QVERIFY(!info.error.isEmpty());
}

void TestMedia::probeWithoutFfmpeg()
{
    const MediaInfo info = probeMedia(FfmpegInfo{}, QDir(m_dir.path()).filePath(QStringLiteral("image.png")));
    QVERIFY(!info.readable);
    QCOMPARE(info.kind, MediaKind::Unknown);
    QVERIFY(!info.error.isEmpty());
}

void TestMedia::labelsAndSummary()
{
    QCOMPARE(mediaKindLabel(MediaKind::Image), QStringLiteral("Изображение"));
    QCOMPARE(mediaKindLabel(MediaKind::Video), QStringLiteral("Видео"));
    QCOMPARE(mediaKindLabel(MediaKind::Audio), QStringLiteral("Аудио"));
    QCOMPARE(mediaKindLabel(MediaKind::Unknown), QStringLiteral("Файл"));

    MediaInfo image;
    image.kind = MediaKind::Image;
    image.width = 128;
    image.height = 96;
    image.readable = true;
    QVERIFY(mediaSummary(image).contains(QStringLiteral("128×96")));

    MediaInfo video;
    video.kind = MediaKind::Video;
    video.width = 160;
    video.height = 120;
    video.durationSec = 65.0;
    video.readable = true;
    const QString videoSummary = mediaSummary(video);
    QVERIFY(videoSummary.contains(QStringLiteral("160×120")));
    QVERIFY(videoSummary.contains(QStringLiteral("01:05")));

    MediaInfo audio;
    audio.kind = MediaKind::Audio;
    audio.durationSec = 61.0;
    audio.readable = true;
    QCOMPARE(mediaSummary(audio), QStringLiteral("01:01"));
}

QTEST_GUILESS_MAIN(TestMedia)
#include "test_media.moc"
