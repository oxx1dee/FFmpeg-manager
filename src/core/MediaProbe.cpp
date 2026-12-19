#include "MediaProbe.h"

#include "core/OutputNaming.h"
#include "core/TimeUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSet>

namespace core {

namespace {

bool isImageExt(const QString& ext)
{
    static const QSet<QString> imageExts = {
        QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"),
        QStringLiteral("bmp"),  QStringLiteral("tif"),  QStringLiteral("tiff"), QStringLiteral("ico"),
        QStringLiteral("avif"), QStringLiteral("jfif"),
    };
    return imageExts.contains(ext);
}

double jsonDuration(const QJsonValue& value)
{
    if (value.isString()) {
        bool ok = false;
        const double seconds = value.toString().toDouble(&ok);
        return ok ? seconds : 0.0;
    }
    if (value.isDouble())
        return value.toDouble();
    return 0.0;
}

} // namespace

MediaInfo probeMedia(const FfmpegInfo& ffmpeg, const QString& path)
{
    MediaInfo info;
    info.path = path;
    const QFileInfo fileInfo(path);
    info.ext = normalizeExt(fileInfo.suffix());
    if (fileInfo.exists() && fileInfo.isFile())
        info.sizeBytes = fileInfo.size();

    if (!ffmpeg.valid || ffmpeg.ffmpegPath.isEmpty()) {
        info.error = ffmpeg.error.isEmpty() ? QStringLiteral("ffmpeg не найден.") : ffmpeg.error;
        return info;
    }
    if (ffmpeg.ffprobePath.isEmpty()) {
        info.error = QStringLiteral("ffprobe не найден рядом с ffmpeg или в PATH.");
        return info;
    }
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        info.error = QStringLiteral("Файл не найден: %1").arg(path);
        return info;
    }

    QProcess proc;
    const QStringList args = {QStringLiteral("-v"),          QStringLiteral("error"),
                              QStringLiteral("-print_format"), QStringLiteral("json"),
                              QStringLiteral("-show_format"),  QStringLiteral("-show_streams"),
                              fileInfo.absoluteFilePath()};
    proc.start(ffmpeg.ffprobePath, args);
    if (!proc.waitForStarted(3000)) {
        info.error = QStringLiteral("Не удалось запустить ffprobe.");
        return info;
    }
    if (!proc.waitForFinished(20000)) {
        proc.kill();
        proc.waitForFinished(1000);
        info.error = QStringLiteral("ffprobe не завершился за отведённое время.");
        return info;
    }

    const QByteArray stdErr = proc.readAllStandardError();
    const QByteArray stdOut = proc.readAllStandardOutput();
    if (proc.exitCode() != 0) {
        QString text = QString::fromUtf8(stdErr).trimmed();
        if (text.isEmpty())
            text = QStringLiteral("ffprobe завершился с кодом %1.").arg(proc.exitCode());
        info.error = text;
        return info;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(stdOut, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        info.error = QStringLiteral("Не удалось разобрать ответ ffprobe: %1").arg(parseError.errorString());
        return info;
    }

    const QJsonObject root = doc.object();
    const QJsonObject format = root.value(QStringLiteral("format")).toObject();
    const QJsonArray streams = root.value(QStringLiteral("streams")).toArray();

    bool hasVideo = false;
    bool hasAudio = false;
    double duration = jsonDuration(format.value(QStringLiteral("duration")));
    if (duration <= 0.0)
        duration = jsonDuration(format.value(QStringLiteral("tags")).toObject().value(QStringLiteral("DURATION")));

    for (const QJsonValue& value : streams) {
        const QJsonObject stream = value.toObject();
        const QString type = stream.value(QStringLiteral("codec_type")).toString();
        const double streamDuration = jsonDuration(stream.value(QStringLiteral("duration")));
        if (duration <= 0.0 && streamDuration > 0.0)
            duration = streamDuration;

        if (type == QStringLiteral("video")) {
            const bool attachedPic =
                stream.value(QStringLiteral("disposition")).toObject().value(QStringLiteral("attached_pic")).toInt() == 1;
            if (attachedPic)
                continue;
            const int streamWidth = stream.value(QStringLiteral("width")).toInt();
            const int streamHeight = stream.value(QStringLiteral("height")).toInt();
            // ffprobe returns exit code 0 for undecodable image stubs with 0x0 dimensions.
            if (streamWidth <= 0 || streamHeight <= 0)
                continue;
            if (!hasVideo) {
                hasVideo = true;
                info.width = streamWidth;
                info.height = streamHeight;
            }
        } else if (type == QStringLiteral("audio")) {
            hasAudio = true;
        }
    }

    if (!hasVideo && !hasAudio) {
        info.error = QStringLiteral("В файле не найдено видео- или аудиопотоков.");
        return info;
    }

    info.readable = true;
    info.hasVideo = hasVideo;
    info.hasAudio = hasAudio;
    info.durationSec = duration > 0.0 ? duration : 0.0;

    if (isImageExt(info.ext) && hasVideo)
        info.kind = MediaKind::Image;
    else if (hasVideo)
        info.kind = MediaKind::Video;
    else
        info.kind = MediaKind::Audio;

    if (info.kind == MediaKind::Audio) {
        info.width = 0;
        info.height = 0;
    }
    return info;
}

QString mediaKindLabel(MediaKind kind)
{
    switch (kind) {
    case MediaKind::Image:
        return QStringLiteral("Изображение");
    case MediaKind::Video:
        return QStringLiteral("Видео");
    case MediaKind::Audio:
        return QStringLiteral("Аудио");
    case MediaKind::Unknown:
        break;
    }
    return QStringLiteral("Файл");
}

QString mediaSummary(const MediaInfo& info)
{
    if (!info.readable)
        return QStringLiteral("Не удалось прочитать");

    QStringList parts;
    if (info.width > 0 && info.height > 0)
        parts << QStringLiteral("%1×%2").arg(info.width).arg(info.height);

    if (info.kind == MediaKind::Video) {
        if (info.durationSec > 0.0)
            parts << formatDuration(info.durationSec);
    } else if (info.kind == MediaKind::Audio) {
        if (info.durationSec > 0.0)
            parts << formatDuration(info.durationSec);
    }

    if (parts.isEmpty())
        return mediaKindLabel(info.kind);
    return parts.join(QStringLiteral(" · "));
}

} // namespace core
