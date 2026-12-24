#include "OperationInternals.h"

#include "core/OutputNaming.h"
#include "core/TimeUtils.h"

#include <QFileInfo>
#include <QRect>
#include <QRegularExpression>

#include <cmath>

namespace core::detail {

namespace {

QString rawValue(const QVariantMap& values, const QString& key)
{
    const QVariant value = values.value(key);
    if (!value.isValid() || value.isNull())
        return {};
    if (value.metaType().id() == QMetaType::Bool)
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return value.toString().trimmed();
}

int parseIntValue(const QVariantMap& values, const QString& key, int fallback)
{
    const QString raw = rawValue(values, key);
    if (raw.isEmpty())
        return fallback;
    bool ok = false;
    const int value = raw.toInt(&ok);
    return ok ? value : fallback;
}

double parseDoubleValue(const QVariantMap& values, const QString& key, double fallback)
{
    QString raw = rawValue(values, key);
    if (raw.isEmpty())
        return fallback;
    raw.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double value = raw.toDouble(&ok);
    return ok ? value : fallback;
}

bool parseBoolValue(const QVariantMap& values, const QString& key, bool fallback)
{
    const QVariant value = values.value(key);
    if (!value.isValid() || value.isNull())
        return fallback;
    if (value.metaType().id() == QMetaType::Bool)
        return value.toBool();
    const QString raw = value.toString().trimmed().toLower();
    if (raw.isEmpty())
        return fallback;
    if (raw == QStringLiteral("true") || raw == QStringLiteral("1") || raw == QStringLiteral("да")
        || raw == QStringLiteral("yes"))
        return true;
    if (raw == QStringLiteral("false") || raw == QStringLiteral("0") || raw == QStringLiteral("нет")
        || raw == QStringLiteral("no"))
        return false;
    return fallback;
}

QString choiceValue(const QVariantMap& values, const QString& key, const QStringList& allowed,
                    const QString& fallback)
{
    const QString raw = rawValue(values, key);
    return allowed.contains(raw) ? raw : fallback;
}

double timeValue(const QVariantMap& values, const QString& key, double fallback)
{
    const QString raw = rawValue(values, key);
    if (raw.isEmpty())
        return fallback;
    double seconds = fallback;
    if (parseTime(raw, &seconds))
        return seconds;
    return fallback;
}

bool readIntChecked(const QVariantMap& values, const QString& key, const QString& label, int minValue,
                    int maxValue, int defaultValue, int* out, QString* error)
{
    const QString raw = rawValue(values, key);
    if (raw.isEmpty()) {
        *out = defaultValue;
        return true;
    }
    bool ok = false;
    const int value = raw.toInt(&ok);
    if (!ok || value < minValue || value > maxValue) {
        if (error)
            *error = QStringLiteral("Поле «%1»: целое число от %2 до %3.").arg(label).arg(minValue).arg(maxValue);
        return false;
    }
    *out = value;
    return true;
}

bool readDoubleChecked(const QVariantMap& values, const QString& key, const QString& label, double minValue,
                       double maxValue, double defaultValue, double* out, QString* error)
{
    QString raw = rawValue(values, key);
    if (raw.isEmpty()) {
        *out = defaultValue;
        return true;
    }
    raw.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double value = raw.toDouble(&ok);
    if (!ok || value < minValue || value > maxValue) {
        if (error) {
            *error = QStringLiteral("Поле «%1»: число от %2 до %3.")
                         .arg(label, formatNumber(minValue), formatNumber(maxValue));
        }
        return false;
    }
    *out = value;
    return true;
}

bool readChoiceChecked(const QVariantMap& values, const QString& key, const QString& label,
                       const QStringList& allowed, const QString& defaultValue, QString* out, QString* error)
{
    const QString raw = rawValue(values, key);
    const QString value = raw.isEmpty() ? defaultValue : raw;
    if (!allowed.contains(value)) {
        if (error)
            *error = QStringLiteral("Поле «%1»: недопустимое значение «%2».").arg(label, value);
        return false;
    }
    *out = value;
    return true;
}

struct UpscaleValues {
    int factor = 2;
    QString backend;
    qint64 width = 0;
    qint64 height = 0;
};

bool readUpscaleValues(const QVariantMap& values, const MediaInfo& info, UpscaleValues* out, QString* error)
{
    QString factorText;
    if (!readChoiceChecked(values, QStringLiteral("factor"), QStringLiteral("Увеличение"), upscaleFactors(),
                           upscaleFactors().first(), &factorText, error))
        return false;
    static const int kFactors[] = {2, 3, 4, 8, 16};
    out->factor = kFactors[upscaleFactors().indexOf(factorText)];
    if (!readChoiceChecked(values, QStringLiteral("backend"), QStringLiteral("Алгоритм"), upscaleBackends(),
                           upscaleBackends().first(), &out->backend, error))
        return false;
    if (info.width <= 0 || info.height <= 0) {
        if (error)
            *error = QStringLiteral("Не удалось определить размеры исходного файла для увеличения.");
        return false;
    }
    const qint64 width = qint64(info.width) * out->factor;
    const qint64 height = qint64(info.height) * out->factor;
    if (width > 16384 || height > 16384) {
        if (error)
            *error = QStringLiteral("Результат увеличения больше 16384 px по стороне: %1×%2.")
                         .arg(width)
                         .arg(height);
        return false;
    }
    out->width = width;
    out->height = height;
    return true;
}

QString upscaleFilter(const UpscaleValues& up, bool video)
{
    const QString factor = QString::number(up.factor);
    const QString width = video ? QStringLiteral("trunc(iw*%1/2)*2").arg(factor)
                                : QStringLiteral("iw*%1").arg(factor);
    const QString height = video ? QStringLiteral("trunc(ih*%1/2)*2").arg(factor)
                                 : QStringLiteral("ih*%1").arg(factor);
    if (up.backend == upscaleBackends().at(1))
        return QStringLiteral("libplacebo=w=%1:h=%2:upscaler=lanczos").arg(width, height);
    return QStringLiteral("scale=%1:%2:flags=lanczos+accurate_rnd+full_chroma_int").arg(width, height);
}

bool readOptionalSize(const QVariantMap& values, const QString& key, const QString& label, int* out,
                      QString* error)
{
    int value = 0;
    bool wasSet = false;
    if (!parsePositiveIntField(values, key, &value, &wasSet)) {
        if (error) {
            *error = QStringLiteral("Поле «%1»: укажите целое положительное число или оставьте поле пустым.")
                         .arg(label);
        }
        return false;
    }
    if (wasSet && value > 16384) {
        if (error)
            *error = QStringLiteral("Поле «%1»: не больше 16384.").arg(label);
        return false;
    }
    *out = wasSet ? value : 0;
    return true;
}

struct SizeValues {
    int width = 0;
    int height = 0;
    bool fit = false;
};

bool readSizeValues(const QVariantMap& values, bool requireAny, SizeValues* out, QString* error)
{
    int width = 0;
    int height = 0;
    if (!readOptionalSize(values, QStringLiteral("width"), QStringLiteral("Ширина"), &width, error))
        return false;
    if (!readOptionalSize(values, QStringLiteral("height"), QStringLiteral("Высота"), &height, error))
        return false;
    if (requireAny && width == 0 && height == 0) {
        if (error)
            *error = QStringLiteral("Укажите ширину и/или высоту.");
        return false;
    }
    out->width = width;
    out->height = height;
    out->fit = parseBoolValue(values, QStringLiteral("keepAspect"), false);
    return true;
}

bool readH264SizeValues(const QVariantMap& values, bool requireAny, SizeValues* out, QString* error)
{
    if (!readSizeValues(values, requireAny, out, error))
        return false;
    if (out->width > 0 && out->width % 2 != 0) {
        if (error)
            *error = QStringLiteral("Поле «Ширина»: для видео H.264 значение должно быть чётным.");
        return false;
    }
    if (out->height > 0 && out->height % 2 != 0) {
        if (error)
            *error = QStringLiteral("Поле «Высота»: для видео H.264 значение должно быть чётным.");
        return false;
    }
    return true;
}

QString evenVideoFilter()
{
    return QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2");
}

QString ensureEvenVideoFilter(const QString& filter)
{
    return filter.isEmpty() ? evenVideoFilter() : filter + QLatin1Char(',') + evenVideoFilter();
}

bool readRequiredPositive(const QVariantMap& values, const QString& key, const QString& label, int* out,
                          QString* error)
{
    int value = 0;
    bool wasSet = false;
    if (!parsePositiveIntField(values, key, &value, &wasSet) || !wasSet) {
        if (error)
            *error = QStringLiteral("Поле «%1»: укажите целое положительное число.").arg(label);
        return false;
    }
    if (value > 16384) {
        if (error)
            *error = QStringLiteral("Поле «%1»: не больше 16384.").arg(label);
        return false;
    }
    *out = value;
    return true;
}

bool readTimeChecked(const QVariantMap& values, const QString& key, const QString& label, bool required,
                     double defaultValue, double* out, QString* error, bool mustBePositive = false)
{
    const QString raw = rawValue(values, key);
    if (raw.isEmpty()) {
        if (required) {
            if (error)
                *error = QStringLiteral("Поле «%1»: укажите время, например 00:00:10.").arg(label);
            return false;
        }
        *out = defaultValue;
        return true;
    }
    double seconds = 0.0;
    if (!parseTime(raw, &seconds)) {
        if (error) {
            *error = QStringLiteral(
                         "Поле «%1»: неверное время. Формат: секунды (5), мм:сс или чч:мм:сс; допускаются "
                         "миллисекунды.")
                         .arg(label);
        }
        return false;
    }
    if (mustBePositive && seconds <= 0.0) {
        if (error)
            *error = QStringLiteral("Поле «%1»: значение должно быть больше нуля.").arg(label);
        return false;
    }
    *out = seconds;
    return true;
}

QString rotateImageFilter(const QString& mode, bool* ok)
{
    *ok = true;
    if (mode == QStringLiteral("90° по часовой"))
        return QStringLiteral("transpose=1");
    if (mode == QStringLiteral("90° против часовой"))
        return QStringLiteral("transpose=2");
    if (mode == QStringLiteral("180°"))
        return QStringLiteral("hflip,vflip");
    if (mode == QStringLiteral("Отразить по горизонтали"))
        return QStringLiteral("hflip");
    if (mode == QStringLiteral("Отразить по вертикали"))
        return QStringLiteral("vflip");
    *ok = false;
    return {};
}

QString rotateVideoFilter(const QString& mode, bool* ok)
{
    *ok = true;
    if (mode == QStringLiteral("90° по часовой"))
        return QStringLiteral("transpose=1");
    if (mode == QStringLiteral("90° против часовой"))
        return QStringLiteral("transpose=2");
    if (mode == QStringLiteral("180°"))
        return QStringLiteral("hflip,vflip");
    *ok = false;
    return {};
}

bool readSecondFile(const QVariantMap& values, QString* path, QString* error)
{
    const QString second = rawValue(values, QStringLiteral("second"));
    if (second.isEmpty()) {
        if (error)
            *error = QStringLiteral("Укажите второй файл.");
        return false;
    }
    const QFileInfo info(second);
    if (!info.exists() || !info.isFile()) {
        if (error)
            *error = QStringLiteral("Второй файл не найден: %1").arg(second);
        return false;
    }
    if (path)
        *path = second;
    return true;
}

QStringList mp4Tail(int crf, const QString& preset = {})
{
    QStringList tail;
    tail << QStringLiteral("-c:v") << QStringLiteral("libx264");
    if (!preset.isEmpty())
        tail << QStringLiteral("-preset") << preset;
    tail << QStringLiteral("-crf") << QString::number(crf) << QStringLiteral("-pix_fmt")
         << QStringLiteral("yuv420p") << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a")
         << QStringLiteral("192k") << QStringLiteral("-movflags") << QStringLiteral("+faststart");
    return tail;
}

QString sameExtOrError(const MediaInfo& info, QString* error)
{
    const QString ext = sameExt(info);
    if (ext.isEmpty() && error)
        *error = QStringLiteral("Не удалось определить формат исходного файла.");
    return ext;
}

bool resolveCropRect(const MediaInfo& info, const QVariantMap& values, QRect* out, QString* error)
{
    QString mode = rawValue(values, QStringLiteral("cropMode"));
    if (mode.isEmpty())
        mode = QStringLiteral("pixels");
    if (mode != QStringLiteral("pixels") && mode != QStringLiteral("manual")
        && mode != QStringLiteral("relative")) {
        if (error)
            *error = QStringLiteral("Неизвестный способ обрезки.");
        return false;
    }

    if (mode == QStringLiteral("relative")) {
        static const char* const keys[] = {"relLeft", "relTop", "relRight", "relBottom"};
        const QString labels[] = {QStringLiteral("Левый край"), QStringLiteral("Верхний край"),
                                  QStringLiteral("Правый край"), QStringLiteral("Нижний край")};
        double edges[4] = {};
        for (int i = 0; i < 4; ++i) {
            QString raw = rawValue(values, QLatin1String(keys[i]));
            if (raw.isEmpty()) {
                if (error)
                    *error = QStringLiteral("Поле «%1»: укажите долю от 0 до 1.").arg(labels[i]);
                return false;
            }
            raw.replace(QLatin1Char(','), QLatin1Char('.'));
            bool ok = false;
            const double value = raw.toDouble(&ok);
            if (!ok || !std::isfinite(value) || value < 0.0 || value > 1.0) {
                if (error)
                    *error = QStringLiteral("Поле «%1»: число от 0 до 1.").arg(labels[i]);
                return false;
            }
            edges[i] = value;
        }
        if (!(edges[0] < edges[2]) || !(edges[1] < edges[3])) {
            if (error)
                *error = QStringLiteral("Левый край должен быть левее правого, а верхний — выше нижнего.");
            return false;
        }
        if (info.width <= 0 || info.height <= 0) {
            if (error)
                *error = QStringLiteral(
                    "Не удалось определить размеры изображения для пропорциональной обрезки.");
            return false;
        }
        const qint64 width = info.width;
        const qint64 height = info.height;
        const int x0 = int(qBound<qint64>(0, qRound64(edges[0] * double(width)), width - 1));
        const int x1 = int(qBound<qint64>(qint64(x0) + 1, qRound64(edges[2] * double(width)), width));
        const int y0 = int(qBound<qint64>(0, qRound64(edges[1] * double(height)), height - 1));
        const int y1 = int(qBound<qint64>(qint64(y0) + 1, qRound64(edges[3] * double(height)), height));
        const int cropWidth = x1 - x0;
        const int cropHeight = y1 - y0;
        if (x0 > 16384 || y0 > 16384) {
            if (error)
                *error = QStringLiteral("Область обрезки выходит за допустимые координаты (не больше 16384 px).");
            return false;
        }
        if (cropWidth > 16384 || cropHeight > 16384) {
            if (error)
                *error = QStringLiteral("Область обрезки больше 16384 px по ширине или высоте.");
            return false;
        }
        *out = QRect(x0, y0, cropWidth, cropHeight);
        return true;
    }

    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
    if (!readRequiredPositive(values, QStringLiteral("width"), QStringLiteral("Ширина"), &width, error)
        || !readRequiredPositive(values, QStringLiteral("height"), QStringLiteral("Высота"), &height, error)
        || !readIntChecked(values, QStringLiteral("x"), QStringLiteral("X"), 0, 16384, 0, &x, error)
        || !readIntChecked(values, QStringLiteral("y"), QStringLiteral("Y"), 0, 16384, 0, &y, error)) {
        return false;
    }
    if (info.width > 0 && x + width > info.width) {
        if (error)
            *error = QStringLiteral("Область обрезки выходит за ширину изображения (%1 px).").arg(info.width);
        return false;
    }
    if (info.height > 0 && y + height > info.height) {
        if (error)
            *error = QStringLiteral("Область обрезки выходит за высоту изображения (%1 px).").arg(info.height);
        return false;
    }
    *out = QRect(x, y, width, height);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Resolve (validation + output naming)
// ---------------------------------------------------------------------------

ResolveResult resolveImageConversion(const ResolveContext& ctx, const QString& ext, const QString& suffix)
{
    ResolveResult result;
    SizeValues size;
    QString error;
    if (!readSizeValues(ctx.values, false, &size, &error)) {
        result.error = error;
        return result;
    }
    if (ext == QStringLiteral("jpg")) {
        int quality = 3;
        if (!readIntChecked(ctx.values, QStringLiteral("quality"), QStringLiteral("Качество"), 2, 31, 3,
                            &quality, &error)) {
            result.error = error;
            return result;
        }
    } else if (ext == QStringLiteral("webp")) {
        int quality = 85;
        if (!readIntChecked(ctx.values, QStringLiteral("quality"), QStringLiteral("Качество"), 0, 100, 85,
                            &quality, &error)) {
            result.error = error;
            return result;
        }
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = suffix;
    return result;
}

ResolveResult resolveImageSameExt(const ResolveContext& ctx, bool requireSize, const QString& suffix)
{
    ResolveResult result;
    QString error;
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    SizeValues size;
    if (!readSizeValues(ctx.values, requireSize, &size, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = suffix;
    return result;
}

ResolveResult resolveCrop(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    QRect rect;
    if (!resolveCropRect(ctx.info, ctx.values, &rect, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_cropped");
    return result;
}

ResolveResult resolveImageRotate(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    QString mode;
    if (!readChoiceChecked(ctx.values, QStringLiteral("mode"), QStringLiteral("Действие"), rotateImageModes(),
                           rotateImageModes().first(), &mode, &error)) {
        result.error = error;
        return result;
    }
    bool ok = false;
    rotateImageFilter(mode, &ok);
    if (!ok) {
        result.error = QStringLiteral("Недопустимое действие поворота.");
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_rotated");
    return result;
}

ResolveResult resolveVideoMp4(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    int crf = 23;
    QString preset;
    SizeValues size;
    if (!readIntChecked(ctx.values, QStringLiteral("crf"), QStringLiteral("CRF"), 18, 32, 23, &crf, &error)
        || !readChoiceChecked(ctx.values, QStringLiteral("preset"), QStringLiteral("Пресет"), transcodePresets(),
                              QStringLiteral("medium"), &preset, &error)
        || !readH264SizeValues(ctx.values, false, &size, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_mp4");
    return result;
}

ResolveResult resolveVideoWebm(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    int crf = 32;
    SizeValues size;
    if (!readIntChecked(ctx.values, QStringLiteral("crf"), QStringLiteral("CRF"), 20, 50, 32, &crf, &error)
        || !readSizeValues(ctx.values, false, &size, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("webm");
    result.suffix = QStringLiteral("_webm");
    return result;
}

ResolveResult resolveRemux(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    QString format;
    if (!readChoiceChecked(ctx.values, QStringLiteral("format"), QStringLiteral("Новый формат"),
                           {QStringLiteral("MP4"), QStringLiteral("MKV"), QStringLiteral("MOV")},
                           QStringLiteral("MP4"), &format, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = format.toLower();
    result.suffix = QStringLiteral("_remux");
    return result;
}

ResolveResult resolveVideoTrim(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    double start = 0.0;
    double duration = 0.0;
    if (!readTimeChecked(ctx.values, QStringLiteral("start"), QStringLiteral("Начало"), false, 0.0, &start,
                         &error)
        || !readTimeChecked(ctx.values, QStringLiteral("duration"), QStringLiteral("Длительность"), true, 0.0,
                            &duration, &error, true)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_trimmed");
    return result;
}

ResolveResult resolveVideoResize(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    SizeValues size;
    if (!readH264SizeValues(ctx.values, true, &size, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_resized");
    return result;
}

ResolveResult resolveVideoUpscale(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    UpscaleValues up;
    if (!readUpscaleValues(ctx.values, ctx.info, &up, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_upscaled");
    return result;
}

ResolveResult resolveImageUpscale(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    UpscaleValues up;
    if (!readUpscaleValues(ctx.values, ctx.info, &up, &error)) {
        result.error = error;
        return result;
    }
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_upscaled");
    return result;
}

ResolveResult resolveVideoFps(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    int fps = 30;
    if (!readIntChecked(ctx.values, QStringLiteral("fps"), QStringLiteral("FPS"), 1, 120, 30, &fps, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_fps");
    return result;
}

ResolveResult resolveVideoRotate(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    QString mode;
    if (!readChoiceChecked(ctx.values, QStringLiteral("mode"), QStringLiteral("Действие"), rotateVideoModes(),
                           rotateVideoModes().first(), &mode, &error)) {
        result.error = error;
        return result;
    }
    bool ok = false;
    rotateVideoFilter(mode, &ok);
    if (!ok) {
        result.error = QStringLiteral("Недопустимое действие поворота.");
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_rotated");
    return result;
}

ResolveResult resolveVideoMute(const ResolveContext& ctx)
{
    ResolveResult result;
    const QString inputExt = normalizeExt(ctx.info.ext);
    static const QStringList keepExts = {QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"),
                                         QStringLiteral("webm")};
    result.ok = true;
    result.outputExt = keepExts.contains(inputExt) ? inputExt : QStringLiteral("mp4");
    result.suffix = QStringLiteral("_muted");
    return result;
}

ResolveResult resolveVideoGif(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    int fps = 10;
    int width = 0;
    QString palette;
    if (!readIntChecked(ctx.values, QStringLiteral("fps"), QStringLiteral("FPS"), 1, 30, 10, &fps, &error)
        || !readOptionalSize(ctx.values, QStringLiteral("width"), QStringLiteral("Ширина"), &width, &error)
        || !readChoiceChecked(ctx.values, QStringLiteral("palette"), QStringLiteral("Палитра"), gifPalettes(),
                              paletteFull(), &palette, &error)) {
        result.error = error;
        return result;
    }
    if (width > 4096) {
        result.error = QStringLiteral("Поле «Ширина»: не больше 4096.");
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("gif");
    result.suffix = QStringLiteral("_gif");
    return result;
}

ResolveResult resolveVideoFrame(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    double moment = 1.0;
    if (!readTimeChecked(ctx.values, QStringLiteral("moment"), QStringLiteral("Момент времени"), false, 1.0,
                         &moment, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("png");
    result.suffix = QStringLiteral("_frame");
    return result;
}

ResolveResult resolveConcat(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    if (!readSecondFile(ctx.values, nullptr, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_merged");
    return result;
}

ResolveResult resolveReplaceAudio(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    if (!readSecondFile(ctx.values, nullptr, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_newaudio");
    return result;
}

ResolveResult resolveVideoSpeed(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    double speed = 2.0;
    if (!readDoubleChecked(ctx.values, QStringLiteral("speed"), QStringLiteral("Скорость"), 0.25, 4.0, 2.0,
                           &speed, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp4");
    result.suffix = QStringLiteral("_speed");
    return result;
}

ResolveResult resolveAudioMp3(const ResolveContext& ctx)
{
    QString error;
    QString bitrate;
    if (!readChoiceChecked(ctx.values, QStringLiteral("bitrate"), QStringLiteral("Битрейт"), mp3Bitrates(),
                           QStringLiteral("192k"), &bitrate, &error))
        return ResolveResult{false, error, {}, {}};
    return resolveAudioConvert(ctx, QStringLiteral("mp3"), QStringLiteral("_mp3"));
}

ResolveResult resolveAudioConvert(const ResolveContext& ctx, const QString& ext, const QString& suffix)
{
    Q_UNUSED(ctx);
    ResolveResult result;
    result.ok = true;
    result.outputExt = ext;
    result.suffix = suffix;
    return result;
}

ResolveResult resolveAudioTrim(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    double start = 0.0;
    double duration = 0.0;
    if (!readTimeChecked(ctx.values, QStringLiteral("start"), QStringLiteral("Начало"), false, 0.0, &start,
                         &error)
        || !readTimeChecked(ctx.values, QStringLiteral("duration"), QStringLiteral("Длительность"), true, 0.0,
                            &duration, &error, true)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_trimmed");
    return result;
}

ResolveResult resolveAudioCompress(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    QString bitrate;
    if (!readChoiceChecked(ctx.values, QStringLiteral("bitrate"), QStringLiteral("Битрейт"), compressBitrates(),
                           QStringLiteral("128k"), &bitrate, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = QStringLiteral("mp3");
    result.suffix = QStringLiteral("_compressed");
    return result;
}

ResolveResult resolveAudioNormalize(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_normalized");
    return result;
}

ResolveResult resolveAudioSpeed(const ResolveContext& ctx)
{
    ResolveResult result;
    QString error;
    const QString ext = sameExtOrError(ctx.info, &error);
    if (ext.isEmpty()) {
        result.error = error;
        return result;
    }
    double speed = 1.25;
    if (!readDoubleChecked(ctx.values, QStringLiteral("speed"), QStringLiteral("Скорость"), 0.25, 4.0, 1.25,
                           &speed, &error)) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_speed");
    return result;
}

ResolveResult resolveManual(const ResolveContext& ctx)
{
    ResolveResult result;
    QStringList tokens;
    QString error;
    if (!parseManualArgs(rawValue(ctx.values, QStringLiteral("args")), &tokens, &error)) {
        result.error = error;
        return result;
    }
    const QString rawExt = rawValue(ctx.values, QStringLiteral("ext"));
    const QString ext = normalizeExt(rawExt.isEmpty() ? ctx.info.ext : rawExt);
    if (ext.isEmpty()) {
        result.error = QStringLiteral("Укажите расширение результата (например, mp4).");
        return result;
    }
    static const QRegularExpression validExt(QStringLiteral("^[a-z0-9]{1,10}$"));
    if (!validExt.match(ext).hasMatch()) {
        result.error = QStringLiteral("Расширение результата — только буквы и цифры (до 10 символов), например mp4.");
        return result;
    }
    result.ok = true;
    result.outputExt = ext;
    result.suffix = QStringLiteral("_manual");
    return result;
}

// ---------------------------------------------------------------------------
// Builders
// ---------------------------------------------------------------------------

QStringList buildImageArgs(const BuildContext& ctx, const QString& outExt)
{
    QStringList args = {QStringLiteral("-i"), ctx.inputPath};
    SizeValues size;
    QString error;
    readSizeValues(ctx.values, false, &size, &error);
    if (outExt == QStringLiteral("ico")) {
        constexpr int kMaxIcoSize = 256;
        if (size.width == 0 && size.height == 0
            && (ctx.info.width > kMaxIcoSize || ctx.info.height > kMaxIcoSize)) {
            size.width = kMaxIcoSize;
            size.height = kMaxIcoSize;
        }
        if (size.width > kMaxIcoSize)
            size.width = kMaxIcoSize;
        if (size.height > kMaxIcoSize)
            size.height = kMaxIcoSize;
    }
    const QString filter = scaleFilter(size.width, size.height, size.fit, false);
    if (!filter.isEmpty())
        args << QStringLiteral("-vf") << filter;
    args << QStringLiteral("-frames:v") << QStringLiteral("1");

    if (outExt == QStringLiteral("jpg")) {
        int quality = 3;
        readIntChecked(ctx.values, QStringLiteral("quality"), QStringLiteral("Качество"), 2, 31, 3, &quality,
                       &error);
        args << QStringLiteral("-q:v") << QString::number(quality);
    } else if (outExt == QStringLiteral("webp")) {
        int quality = 85;
        readIntChecked(ctx.values, QStringLiteral("quality"), QStringLiteral("Качество"), 0, 100, 85, &quality,
                       &error);
        args << QStringLiteral("-quality") << QString::number(quality);
    }
    args << ctx.outputPath;
    return args;
}

QStringList buildImageResizeArgs(const BuildContext& ctx)
{
    SizeValues size;
    QString error;
    readSizeValues(ctx.values, true, &size, &error);
    const QString filter = scaleFilter(size.width, size.height, size.fit, false);
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"), filter, QStringLiteral("-frames:v"),
            QStringLiteral("1"), ctx.outputPath};
}

QStringList buildImageCropArgs(const BuildContext& ctx)
{
    QRect rect;
    QString error;
    if (!resolveCropRect(ctx.info, ctx.values, &rect, &error))
        return {};
    const QString filter = QStringLiteral("crop=%1:%2:%3:%4")
                               .arg(rect.width())
                               .arg(rect.height())
                               .arg(rect.x())
                               .arg(rect.y());
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"), filter, QStringLiteral("-frames:v"),
            QStringLiteral("1"), ctx.outputPath};
}

QStringList buildImageRotateArgs(const BuildContext& ctx)
{
    const QString mode = choiceValue(ctx.values, QStringLiteral("mode"), rotateImageModes(),
                                     rotateImageModes().first());
    bool ok = false;
    const QString filter = rotateImageFilter(mode, &ok);
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"), filter, QStringLiteral("-frames:v"),
            QStringLiteral("1"), ctx.outputPath};
}

QStringList buildVideoMp4Args(const BuildContext& ctx)
{
    int crf = 23;
    QString preset;
    QString error;
    SizeValues size;
    readIntChecked(ctx.values, QStringLiteral("crf"), QStringLiteral("CRF"), 18, 32, 23, &crf, &error);
    readChoiceChecked(ctx.values, QStringLiteral("preset"), QStringLiteral("Пресет"), transcodePresets(),
                      QStringLiteral("medium"), &preset, &error);
    readSizeValues(ctx.values, false, &size, &error);
    QStringList args = {QStringLiteral("-i"), ctx.inputPath};
    const QString filter = scaleFilter(size.width, size.height, size.fit, true);
    args << QStringLiteral("-vf") << (filter.isEmpty() ? evenVideoFilter() : filter);
    args << mp4Tail(crf, preset) << ctx.outputPath;
    return args;
}

QStringList buildVideoWebmArgs(const BuildContext& ctx)
{
    int crf = 32;
    QString error;
    SizeValues size;
    readIntChecked(ctx.values, QStringLiteral("crf"), QStringLiteral("CRF"), 20, 50, 32, &crf, &error);
    readSizeValues(ctx.values, false, &size, &error);
    QStringList args = {QStringLiteral("-i"), ctx.inputPath};
    const QString filter = scaleFilter(size.width, size.height, size.fit, true);
    if (!filter.isEmpty())
        args << QStringLiteral("-vf") << filter;
    args << QStringLiteral("-c:v") << QStringLiteral("libvpx-vp9") << QStringLiteral("-crf")
         << QString::number(crf) << QStringLiteral("-b:v") << QStringLiteral("0") << QStringLiteral("-c:a")
         << QStringLiteral("libopus") << QStringLiteral("-b:a") << QStringLiteral("128k") << ctx.outputPath;
    return args;
}

QStringList buildRemuxArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-c"), QStringLiteral("copy"), ctx.outputPath};
}

QStringList buildVideoTrimArgs(const BuildContext& ctx)
{
    const double start = timeValue(ctx.values, QStringLiteral("start"), 0.0);
    const double duration = timeValue(ctx.values, QStringLiteral("duration"), 0.0);
    QStringList args = {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-ss"), formatSeconds(start),
                        QStringLiteral("-t"), formatSeconds(duration), QStringLiteral("-vf"), evenVideoFilter()};
    args << mp4Tail(23) << ctx.outputPath;
    return args;
}

QStringList buildVideoResizeArgs(const BuildContext& ctx)
{
    SizeValues size;
    QString error;
    readSizeValues(ctx.values, true, &size, &error);
    QStringList args = {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"),
                        scaleFilter(size.width, size.height, size.fit, true)};
    args << mp4Tail(23) << ctx.outputPath;
    return args;
}

QStringList buildImageUpscaleArgs(const BuildContext& ctx)
{
    UpscaleValues up;
    QString error;
    if (!readUpscaleValues(ctx.values, ctx.info, &up, &error))
        return {};
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"), upscaleFilter(up, false),
            QStringLiteral("-frames:v"), QStringLiteral("1"), ctx.outputPath};
}

QStringList buildVideoUpscaleArgs(const BuildContext& ctx)
{
    UpscaleValues up;
    QString error;
    if (!readUpscaleValues(ctx.values, ctx.info, &up, &error))
        return {};
    QStringList args = {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"), upscaleFilter(up, true)};
    args << mp4Tail(23) << ctx.outputPath;
    return args;
}

QStringList buildVideoFpsArgs(const BuildContext& ctx)
{
    const int fps = parseIntValue(ctx.values, QStringLiteral("fps"), 30);
    QStringList args = {QStringLiteral("-i"),  ctx.inputPath, QStringLiteral("-r"),
                        QString::number(fps),     QStringLiteral("-vf"), evenVideoFilter()};
    args << mp4Tail(23) << ctx.outputPath;
    return args;
}

QStringList buildVideoRotateArgs(const BuildContext& ctx)
{
    const QString mode = choiceValue(ctx.values, QStringLiteral("mode"), rotateVideoModes(),
                                     rotateVideoModes().first());
    bool ok = false;
    const QString filter = rotateVideoFilter(mode, &ok);
    QStringList args = {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vf"),
                        ensureEvenVideoFilter(filter)};
    args << mp4Tail(23) << ctx.outputPath;
    return args;
}

QStringList buildVideoMuteArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-c:v"), QStringLiteral("copy"),
            QStringLiteral("-an"), ctx.outputPath};
}

QStringList buildVideoGifArgs(const BuildContext& ctx)
{
    const int fps = parseIntValue(ctx.values, QStringLiteral("fps"), 10);
    int width = 480; // field default; an explicitly empty value keeps the source width
    if (ctx.values.contains(QStringLiteral("width"))) {
        bool widthSet = false;
        parsePositiveIntField(ctx.values, QStringLiteral("width"), &width, &widthSet);
        if (!widthSet)
            width = 0;
    }
    const QString palette = choiceValue(ctx.values, QStringLiteral("palette"), gifPalettes(), paletteFull());
    const bool loop = parseBoolValue(ctx.values, QStringLiteral("loop"), true);

    QString graph = QStringLiteral("[0:v]fps=%1").arg(fps);
    if (width > 0)
        graph += QStringLiteral(",scale=%1:-1:flags=lanczos").arg(width);
    if (palette == paletteFull())
        graph += QStringLiteral(",split[a][b];[a]palettegen[p];[b][p]paletteuse");
    else
        graph += QStringLiteral(
            ",split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=5");
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-filter_complex"), graph, QStringLiteral("-loop"),
            loop ? QStringLiteral("0") : QStringLiteral("-1"), ctx.outputPath};
}

QStringList buildVideoFrameArgs(const BuildContext& ctx)
{
    const double moment = timeValue(ctx.values, QStringLiteral("moment"), 1.0);
    return {QStringLiteral("-ss"), formatSeconds(moment), QStringLiteral("-i"), ctx.inputPath,
            QStringLiteral("-frames:v"), QStringLiteral("1"), ctx.outputPath};
}

QStringList buildConcatArgs(const BuildContext& ctx)
{
    const QString second = rawValue(ctx.values, QStringLiteral("second"));
    QStringList args = {QStringLiteral("-i"),
                        ctx.inputPath,
                        QStringLiteral("-i"),
                        second,
                        QStringLiteral("-filter_complex"),
                        QStringLiteral("[0:v][0:a][1:v][1:a]concat=n=2:v=1:a=1[v0][a];[v0]%1[v]")
                            .arg(evenVideoFilter()),
                        QStringLiteral("-map"),
                        QStringLiteral("[v]"),
                        QStringLiteral("-map"),
                        QStringLiteral("[a]")};
    args << mp4Tail(23) << ctx.outputPath;
    return args;
}

QStringList buildReplaceAudioArgs(const BuildContext& ctx)
{
    const QString second = rawValue(ctx.values, QStringLiteral("second"));
    return {QStringLiteral("-i"),        ctx.inputPath,       QStringLiteral("-i"),
            second,                      QStringLiteral("-map"), QStringLiteral("0:v:0"),
            QStringLiteral("-map"),      QStringLiteral("1:a:0"), QStringLiteral("-c:v"),
            QStringLiteral("copy"),      QStringLiteral("-c:a"), QStringLiteral("aac"),
            QStringLiteral("-b:a"),      QStringLiteral("192k"), QStringLiteral("-shortest"),
            ctx.outputPath};
}

QStringList buildVideoSpeedArgs(const BuildContext& ctx)
{
    const double speed = parseDoubleValue(ctx.values, QStringLiteral("speed"), 2.0);
    const QString speedText = formatNumber(speed);
    QStringList args = {QStringLiteral("-i"), ctx.inputPath};
    if (ctx.info.hasAudio) {
        const QString graph = QStringLiteral("[0:v]setpts=PTS/%1,%2[v];[0:a]%3[a]")
                                  .arg(speedText, evenVideoFilter(), atempoChain(speed));
        args << QStringLiteral("-filter_complex") << graph << QStringLiteral("-map") << QStringLiteral("[v]")
             << QStringLiteral("-map") << QStringLiteral("[a]");
        args << mp4Tail(23) << ctx.outputPath;
    } else {
        args << QStringLiteral("-vf")
             << QStringLiteral("setpts=PTS/") + speedText + QLatin1Char(',') + evenVideoFilter();
        args << QStringLiteral("-c:v")
             << QStringLiteral("libx264") << QStringLiteral("-crf") << QStringLiteral("23")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p") << QStringLiteral("-an")
             << QStringLiteral("-movflags") << QStringLiteral("+faststart") << ctx.outputPath;
    }
    return args;
}

QStringList buildAudioMp3Args(const BuildContext& ctx)
{
    const QString bitrate = choiceValue(ctx.values, QStringLiteral("bitrate"), mp3Bitrates(),
                                        QStringLiteral("192k"));
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("libmp3lame"), QStringLiteral("-b:a"), bitrate, ctx.outputPath};
}

QStringList buildAudioWavArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("pcm_s16le"), ctx.outputPath};
}

QStringList buildAudioFlacArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("flac"), ctx.outputPath};
}

QStringList buildAudioOggArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("libvorbis"), QStringLiteral("-q:a"), QStringLiteral("5"), ctx.outputPath};
}

QStringList buildAudioAacArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("aac"), QStringLiteral("-b:a"), QStringLiteral("192k"), ctx.outputPath};
}

QStringList buildAudioTrimArgs(const BuildContext& ctx)
{
    const double start = timeValue(ctx.values, QStringLiteral("start"), 0.0);
    const double duration = timeValue(ctx.values, QStringLiteral("duration"), 0.0);
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-ss"), formatSeconds(start),
            QStringLiteral("-t"), formatSeconds(duration), QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("copy"), ctx.outputPath};
}

QStringList buildAudioCompressArgs(const BuildContext& ctx)
{
    const QString bitrate = choiceValue(ctx.values, QStringLiteral("bitrate"), compressBitrates(),
                                        QStringLiteral("128k"));
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-c:a"),
            QStringLiteral("libmp3lame"), QStringLiteral("-b:a"), bitrate, ctx.outputPath};
}

QStringList buildAudioNormalizeArgs(const BuildContext& ctx)
{
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-af"),
            QStringLiteral("loudnorm=I=-16:TP=-1.5:LRA=11"), ctx.outputPath};
}

QStringList buildAudioSpeedArgs(const BuildContext& ctx)
{
    const double speed = parseDoubleValue(ctx.values, QStringLiteral("speed"), 1.25);
    return {QStringLiteral("-i"), ctx.inputPath, QStringLiteral("-vn"), QStringLiteral("-af"), atempoChain(speed),
            ctx.outputPath};
}

} // namespace core::detail
