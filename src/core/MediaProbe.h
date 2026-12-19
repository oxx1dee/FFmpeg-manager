#pragma once

#include <QString>

#include "core/FfmpegLocator.h"

namespace core {

enum class MediaKind { Image, Video, Audio, Unknown };

struct MediaInfo {
    QString path;
    QString ext;
    MediaKind kind = MediaKind::Unknown;
    double durationSec = 0.0;
    int width = 0;
    int height = 0;
    bool hasVideo = false;
    bool hasAudio = false;
    qint64 sizeBytes = 0;
    bool readable = false;
    QString error;
};

MediaInfo probeMedia(const FfmpegInfo& ffmpeg, const QString& path);
QString mediaKindLabel(MediaKind kind);
QString mediaSummary(const MediaInfo& info);

} // namespace core
