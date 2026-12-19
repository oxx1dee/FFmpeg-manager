#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "core/MediaProbe.h"
#include "core/Operation.h"

namespace core {

struct JobRequest {
    MediaInfo info;
    const Operation* operation = nullptr;
    QVariantMap values;
    QString outputDirOverride;
    QString customName;
};

struct PlannedJob {
    JobRequest request;
    bool planOk = false;
    QString planError;
    QString outputExt;
    QString finalPath;
    QString tempPath;
    QStringList args;
    QString commandLine;
    bool producesFile = true;
};

QList<PlannedJob> planBatch(const QList<JobRequest>& requests, const QString& ffmpegPath,
                            QSet<QString>* reserved = nullptr);

QStringList ffmpegCommonArgs();

} // namespace core
