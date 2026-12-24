#pragma once

#include <QString>

namespace core {

struct FfmpegInfo {
    bool valid = false;
    QString ffmpegPath;
    QString ffprobePath;
    QString version;
    QString error;
    bool hasLibplacebo = false;
};

bool hasFilterInList(const QString& filterListOutput, const QString& filterName);
FfmpegInfo locateFfmpeg(const QString& configuredPath = {});

} // namespace core
