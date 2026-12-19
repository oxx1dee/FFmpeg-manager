#pragma once

#include <QString>

namespace core {

struct FfmpegInfo {
    bool valid = false;
    QString ffmpegPath;
    QString ffprobePath;
    QString version;
    QString error;
};

FfmpegInfo locateFfmpeg(const QString& configuredPath = {});

} // namespace core
