#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include <functional>

#include "core/MediaProbe.h"

namespace core {

enum class FieldKind { Int, Double, Time, Choice, Bool, Text, FilePath };

struct FieldSpec {
    QString key;
    QString label;
    FieldKind kind = FieldKind::Text;
    QVariant defaultValue;
    int min = 0;
    int max = 0;
    bool allowEmpty = false;
    QString suffix;
    QString placeholder;
    QStringList choices;
    QString hint;
};

struct ResolveContext {
    MediaInfo info;
    QVariantMap values;
};

struct ResolveResult {
    bool ok = false;
    QString error;
    QString outputExt;
    QString suffix;
};

struct BuildContext {
    QString inputPath;
    QString outputPath;
    MediaInfo info;
    QVariantMap values;
};

struct Operation {
    QString id;
    QString title;
    QString description;
    QString category;
    QString keywords;
    QSet<MediaKind> kinds;
    QList<FieldSpec> fields;
    std::function<ResolveResult(const ResolveContext&)> resolve;
    std::function<QStringList(const BuildContext&)> buildArgs;
};

QList<Operation> operationCatalog();
QList<Operation> applicableOperations(const QList<Operation>& catalog, const QList<MediaInfo>& files,
                                      const QString& query);
QString sameExt(const MediaInfo& info);
bool parsePositiveIntField(const QVariantMap& values, const QString& key, int* out, bool* wasSet);
QString atempoChain(double speed);
QString scaleFilter(int w, int h, bool fit, bool video);
QString subtitleForOperation(const Operation& op);
QString previewCommand(const QStringList& args);
QStringList buildManualArgs(const BuildContext& ctx);

} // namespace core
