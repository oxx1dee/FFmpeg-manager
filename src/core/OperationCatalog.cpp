#include "Operation.h"

#include "OperationInternals.h"

#include <QPair>

namespace core {

namespace {

using detail::buildAudioAacArgs;
using detail::buildAudioCompressArgs;
using detail::buildAudioFlacArgs;
using detail::buildAudioMp3Args;
using detail::buildAudioNormalizeArgs;
using detail::buildAudioOggArgs;
using detail::buildAudioSpeedArgs;
using detail::buildAudioTrimArgs;
using detail::buildAudioWavArgs;
using detail::buildConcatArgs;
using detail::buildImageArgs;
using detail::buildImageCropArgs;
using detail::buildImageResizeArgs;
using detail::buildImageRotateArgs;
using detail::buildImageUpscaleArgs;
using detail::buildRemuxArgs;
using detail::buildReplaceAudioArgs;
using detail::buildVideoFrameArgs;
using detail::buildVideoFpsArgs;
using detail::buildVideoGifArgs;
using detail::buildVideoMp4Args;
using detail::buildVideoMuteArgs;
using detail::buildVideoResizeArgs;
using detail::buildVideoRotateArgs;
using detail::buildVideoSpeedArgs;
using detail::buildVideoTrimArgs;
using detail::buildVideoUpscaleArgs;
using detail::buildVideoWebmArgs;
using detail::resolveAudioCompress;
using detail::resolveAudioConvert;
using detail::resolveAudioMp3;
using detail::resolveAudioNormalize;
using detail::resolveAudioSpeed;
using detail::resolveAudioTrim;
using detail::resolveConcat;
using detail::resolveCrop;
using detail::resolveImageConversion;
using detail::resolveImageRotate;
using detail::resolveImageSameExt;
using detail::resolveImageUpscale;
using detail::resolveManual;
using detail::resolveRemux;
using detail::resolveReplaceAudio;
using detail::resolveVideoFrame;
using detail::resolveVideoFps;
using detail::resolveVideoGif;
using detail::resolveVideoMp4;
using detail::resolveVideoMute;
using detail::resolveVideoResize;
using detail::resolveVideoRotate;
using detail::resolveVideoSpeed;
using detail::resolveVideoTrim;
using detail::resolveVideoUpscale;
using detail::resolveVideoWebm;

const QString kCategoryImage = QStringLiteral("Изображения");
const QString kCategoryVideo = QStringLiteral("Видео");
const QString kCategoryAudio = QStringLiteral("Звук");
const QString kCategoryManual = QStringLiteral("Ручной режим");

FieldSpec widthField(bool required = false)
{
    FieldSpec field;
    field.key = QStringLiteral("width");
    field.label = QStringLiteral("Ширина");
    field.kind = FieldKind::Int;
    field.defaultValue = QString();
    field.min = 1;
    field.max = 16384;
    field.allowEmpty = !required;
    field.suffix = QStringLiteral("px");
    field.placeholder = required ? QStringLiteral("обязательно") : QStringLiteral("авто");
    field.hint = QStringLiteral("Можно оставить пустым. Если задано одно измерение, пропорции сохраняются.");
    return field;
}

FieldSpec heightField(bool required = false)
{
    FieldSpec field = widthField(required);
    field.key = QStringLiteral("height");
    field.label = QStringLiteral("Высота");
    return field;
}

FieldSpec keepAspectField()
{
    FieldSpec field;
    field.key = QStringLiteral("keepAspect");
    field.label = QStringLiteral("Сохранять пропорции");
    field.kind = FieldKind::Bool;
    field.defaultValue = false;
    field.hint = QStringLiteral("Если заданы оба размера: вписать изображение в рамку и дополнить полями. "
                                "Если задан один размер — пропорции сохраняются всегда.");
    return field;
}

FieldSpec qualityField(const QString& label, int defaultValue, int minValue, int maxValue, const QString& hint)
{
    FieldSpec field;
    field.key = QStringLiteral("quality");
    field.label = label;
    field.kind = FieldKind::Int;
    field.defaultValue = defaultValue;
    field.min = minValue;
    field.max = maxValue;
    field.allowEmpty = false;
    field.hint = hint;
    return field;
}

FieldSpec crfField(int defaultValue, int minValue, int maxValue)
{
    FieldSpec field;
    field.key = QStringLiteral("crf");
    field.label = QStringLiteral("CRF (%1–%2)").arg(minValue).arg(maxValue);
    field.kind = FieldKind::Int;
    field.defaultValue = defaultValue;
    field.min = minValue;
    field.max = maxValue;
    field.allowEmpty = false;
    field.hint = QStringLiteral("Меньше — лучше качество и больше размер файла.");
    return field;
}

FieldSpec choiceField(const QString& key, const QString& label, const QStringList& choices,
                      const QString& defaultValue, const QString& hint = {})
{
    FieldSpec field;
    field.key = key;
    field.label = label;
    field.kind = FieldKind::Choice;
    field.choices = choices;
    field.defaultValue = defaultValue;
    field.allowEmpty = false;
    field.hint = hint;
    return field;
}

FieldSpec timeField(const QString& key, const QString& label, const QString& defaultValue, bool allowEmpty,
                    const QString& placeholder, const QString& hint = {})
{
    FieldSpec field;
    field.key = key;
    field.label = label;
    field.kind = FieldKind::Time;
    field.defaultValue = defaultValue;
    field.allowEmpty = allowEmpty;
    field.placeholder = placeholder;
    field.hint = hint.isEmpty()
        ? QStringLiteral("Форматы: секунды (5), мм:сс (01:30) или чч:мм:сс (00:01:30); допускаются миллисекунды.")
        : hint;
    return field;
}

FieldSpec intField(const QString& key, const QString& label, int defaultValue, int minValue, int maxValue,
                   bool allowEmpty, const QString& suffix = {}, const QString& hint = {})
{
    FieldSpec field;
    field.key = key;
    field.label = label;
    field.kind = FieldKind::Int;
    field.defaultValue = defaultValue;
    field.min = minValue;
    field.max = maxValue;
    field.allowEmpty = allowEmpty;
    field.suffix = suffix;
    field.hint = hint;
    return field;
}

FieldSpec speedField(double defaultValue)
{
    FieldSpec field;
    field.key = QStringLiteral("speed");
    field.label = QStringLiteral("Скорость");
    field.kind = FieldKind::Double;
    field.defaultValue = defaultValue;
    field.min = 0.25;
    field.max = 4.0;
    field.allowEmpty = false;
    field.suffix = QStringLiteral("×");
    field.hint = QStringLiteral("0.5 — в два раза медленнее, 2 — в два раза быстрее. Допустимо от 0.25 до 4.0.");
    return field;
}

Operation makeOperation(const QString& id, const QString& title, const QString& description,
                        const QString& category, const QString& keywords, const QSet<MediaKind>& kinds,
                        const QList<FieldSpec>& fields,
                        std::function<ResolveResult(const ResolveContext&)> resolve,
                        std::function<QStringList(const BuildContext&)> build)
{
    Operation op;
    op.id = id;
    op.title = title;
    op.description = description;
    op.category = category;
    op.keywords = keywords;
    op.kinds = kinds;
    op.fields = fields;
    op.resolve = std::move(resolve);
    op.buildArgs = std::move(build);
    return op;
}

Operation imageConversion(const QString& id, const QString& title, const QString& ext, const QString& description,
                          const QString& keywords, const QList<FieldSpec>& extraFields = {})
{
    QList<FieldSpec> fields = {widthField(), heightField(), keepAspectField()};
    fields.append(extraFields);
    const QString suffix = QLatin1Char('_') + ext;
    return makeOperation(id, title, description, kCategoryImage, keywords, {MediaKind::Image}, fields,
                         [ext, suffix](const ResolveContext& ctx) {
                             return resolveImageConversion(ctx, ext, suffix);
                         },
                         [ext](const BuildContext& ctx) { return buildImageArgs(ctx, ext); });
}

} // namespace

QList<Operation> operationCatalog()
{
    QList<Operation> ops;

    // ---- Images ----
    ops << imageConversion(QStringLiteral("image_png"), QStringLiteral("PNG"), QStringLiteral("png"),
                           QStringLiteral("Сохранить изображение в PNG с изменением размера."),
                           QStringLiteral("png изображение image конвертировать формат иконка icon"));
    ops << imageConversion(
        QStringLiteral("image_jpg"), QStringLiteral("JPG"), QStringLiteral("jpg"),
        QStringLiteral("Сохранить изображение в JPG с настройкой качества."),
        QStringLiteral("jpg jpeg изображение image конвертировать формат фото"),
        {qualityField(QStringLiteral("Качество (2–31)"), 3, 2, 31,
                      QStringLiteral("Меньше — лучше качество, больше — меньше размер файла."))});
    ops << imageConversion(
        QStringLiteral("image_webp"), QStringLiteral("WebP"), QStringLiteral("webp"),
        QStringLiteral("Сохранить изображение в WebP с настройкой качества."),
        QStringLiteral("webp изображение image конвертировать формат"),
        {qualityField(QStringLiteral("Качество (0–100)"), 85, 0, 100, QStringLiteral("Больше — лучше качество."))});
    ops << imageConversion(QStringLiteral("image_bmp"), QStringLiteral("BMP"), QStringLiteral("bmp"),
                           QStringLiteral("Сохранить изображение в BMP без потерь."),
                           QStringLiteral("bmp изображение image конвертировать формат"));
    ops << imageConversion(QStringLiteral("image_tiff"), QStringLiteral("TIFF"), QStringLiteral("tiff"),
                           QStringLiteral("Сохранить изображение в TIFF без потерь."),
                           QStringLiteral("tiff tif изображение image конвертировать формат"));
    ops << imageConversion(QStringLiteral("image_ico"), QStringLiteral("ICO"), QStringLiteral("ico"),
                           QStringLiteral("Сохранить изображение в ICO (значок Windows)."),
                           QStringLiteral("ico icon иконка значок изображение image конвертировать формат"));

    ops << makeOperation(
        QStringLiteral("image_resize"), QStringLiteral("Изменить размер изображения"),
        QStringLiteral("Масштабировать изображение с сохранением формата."), kCategoryImage,
        QStringLiteral("изменить размер resize масштаб scale изображение image уменьшить увеличить"),
        {MediaKind::Image}, {widthField(), heightField(), keepAspectField()},
        [](const ResolveContext& ctx) { return resolveImageSameExt(ctx, true, QStringLiteral("_resized")); },
        buildImageResizeArgs);

    FieldSpec cropX = intField(QStringLiteral("x"), QStringLiteral("X"), 0, 0, 16384, true, QStringLiteral("px"),
                               QStringLiteral("Отступ слева в пикселях."));
    cropX.placeholder = QStringLiteral("0");
    FieldSpec cropY = intField(QStringLiteral("y"), QStringLiteral("Y"), 0, 0, 16384, true, QStringLiteral("px"),
                               QStringLiteral("Отступ сверху в пикселях."));
    cropY.placeholder = QStringLiteral("0");
    ops << makeOperation(QStringLiteral("image_crop"), QStringLiteral("Обрезать изображение"),
                         QStringLiteral("Вырезать прямоугольную область изображения по рамке на превью; формат сохраняется."),
                         kCategoryImage,
                         QStringLiteral("обрезать crop обрезка кадрировать изображение image рамка превью"),
                         {MediaKind::Image}, {widthField(true), heightField(true), cropX, cropY}, resolveCrop,
                         buildImageCropArgs);

    ops << makeOperation(
        QStringLiteral("image_rotate"), QStringLiteral("Повернуть / отразить"),
        QStringLiteral("Повернуть изображение на 90° или 180°, отразить по горизонтали или вертикали; формат "
                       "сохраняется."),
        kCategoryImage,
        QStringLiteral("повернуть поворот rotate отразить flip отражение зеркало изображение image"),
        {MediaKind::Image},
        {choiceField(QStringLiteral("mode"), QStringLiteral("Действие"), detail::rotateImageModes(),
                     detail::rotateImageModes().first())},
        resolveImageRotate, buildImageRotateArgs);

    const QString upscaleFactorHint =
        QStringLiteral("Ширина и высота результата умножаются на 2, 3, 4, 8 или 16; результат — не больше "
                       "16384 px по каждой стороне.");
    const QString upscaleBackendHint =
        QStringLiteral("Стандартный Lanczos работает всегда; libplacebo использует GPU через Vulkan и требует "
                       "полной сборки ffmpeg и рабочего Vulkan.");
    ops << makeOperation(
        QStringLiteral("image_upscale"), QStringLiteral("Увеличить изображение"),
        QStringLiteral("Увеличить изображение в 2, 3, 4, 8 или 16 раз; формат сохраняется. На полной сборке "
                       "ffmpeg доступен libplacebo (GPU, Vulkan)."),
        kCategoryImage,
        QStringLiteral("увеличить увеличение апскейл upscale разрешение качество изображение image"),
        {MediaKind::Image},
        {choiceField(QStringLiteral("factor"), QStringLiteral("Увеличение"), detail::upscaleFactors(),
                     detail::upscaleFactors().first(), upscaleFactorHint),
         choiceField(QStringLiteral("backend"), QStringLiteral("Алгоритм"), detail::upscaleBackends(),
                     detail::upscaleBackends().first(), upscaleBackendHint)},
        resolveImageUpscale, buildImageUpscaleArgs);

    // ---- Video ----
    ops << makeOperation(
        QStringLiteral("video_mp4"), QStringLiteral("MP4 (H.264)"),
        QStringLiteral("Перекодировать видео в MP4 (H.264 + AAC) с настройкой качества и размера."),
        kCategoryVideo,
        QStringLiteral("mp4 h264 h.264 libx264 видео video сжать конвертировать формат"),
        {MediaKind::Video},
        {crfField(23, 18, 32),
         choiceField(QStringLiteral("preset"), QStringLiteral("Пресет кодирования"), detail::transcodePresets(),
                     QStringLiteral("medium"),
                     QStringLiteral("Быстрее — больше размер файла при том же CRF.")),
         widthField(), heightField(), keepAspectField()},
        resolveVideoMp4, buildVideoMp4Args);

    ops << makeOperation(QStringLiteral("video_webm"), QStringLiteral("WebM (VP9)"),
                         QStringLiteral("Перекодировать видео в WebM (VP9 + Opus)."), kCategoryVideo,
                         QStringLiteral("webm vp9 libvpx видео video конвертировать формат"),
                         {MediaKind::Video},
                         {crfField(32, 20, 50), widthField(), heightField(), keepAspectField()},
                         resolveVideoWebm, buildVideoWebmArgs);

    ops << makeOperation(
        QStringLiteral("video_remux"), QStringLiteral("Сменить контейнер (без перекодирования)"),
        QStringLiteral("Сменить контейнер MP4 / MKV / MOV без перекодирования потоков."), kCategoryVideo,
        QStringLiteral("remux контейнер container mkv mov mp4 перепаковать без перекодирования видео video"),
        {MediaKind::Video},
        {choiceField(QStringLiteral("format"), QStringLiteral("Новый формат"),
                     {QStringLiteral("MP4"), QStringLiteral("MKV"), QStringLiteral("MOV")},
                     QStringLiteral("MP4"))},
        resolveRemux, buildRemuxArgs);

    ops << makeOperation(
        QStringLiteral("video_trim"), QStringLiteral("Обрезать видео"),
        QStringLiteral("Вырезать фрагмент видео по началу и длительности; результат в MP4 (H.264)."),
        kCategoryVideo, QStringLiteral("обрезать trim вырезать фрагмент видео video"), {MediaKind::Video},
        {timeField(QStringLiteral("start"), QStringLiteral("Начало"), QStringLiteral("00:00:00"), true,
                   QStringLiteral("00:00:00")),
         timeField(QStringLiteral("duration"), QStringLiteral("Длительность"), QString(), false,
                   QStringLiteral("например, 00:00:10"))},
        resolveVideoTrim, buildVideoTrimArgs);

    ops << makeOperation(
        QStringLiteral("video_resize"), QStringLiteral("Изменить размер видео"),
        QStringLiteral("Масштабировать видео с сохранением пропорций; результат в MP4 (H.264)."),
        kCategoryVideo, QStringLiteral("изменить размер resize масштаб scale видео video уменьшить"),
        {MediaKind::Video}, {widthField(), heightField(), keepAspectField()}, resolveVideoResize,
        buildVideoResizeArgs);

    ops << makeOperation(
        QStringLiteral("video_upscale"), QStringLiteral("Увеличить видео"),
        QStringLiteral("Увеличить видео в 2, 3, 4, 8 или 16 раз; результат в MP4 (H.264). На полной сборке "
                       "ffmpeg доступен libplacebo (GPU, Vulkan)."),
        kCategoryVideo,
        QStringLiteral("увеличить увеличение апскейл upscale разрешение качество видео video"), {MediaKind::Video},
        {choiceField(QStringLiteral("factor"), QStringLiteral("Увеличение"), detail::upscaleFactors(),
                     detail::upscaleFactors().first(), upscaleFactorHint),
         choiceField(QStringLiteral("backend"), QStringLiteral("Алгоритм"), detail::upscaleBackends(),
                     detail::upscaleBackends().first(), upscaleBackendHint)},
        resolveVideoUpscale, buildVideoUpscaleArgs);

    FieldSpec fpsField = intField(QStringLiteral("fps"), QStringLiteral("FPS"), 30, 1, 120, false, QStringLiteral("кадр/с"),
                                  QStringLiteral("Частота кадров результата."));
    ops << makeOperation(QStringLiteral("video_fps"), QStringLiteral("Изменить FPS"),
                         QStringLiteral("Изменить частоту кадров видео; результат в MP4 (H.264)."), kCategoryVideo,
                         QStringLiteral("fps кадры частота кадров видео video"), {MediaKind::Video}, {fpsField},
                         resolveVideoFps, buildVideoFpsArgs);

    ops << makeOperation(
        QStringLiteral("video_rotate"), QStringLiteral("Повернуть видео"),
        QStringLiteral("Повернуть видео на 90° или 180°; результат в MP4 (H.264)."), kCategoryVideo,
        QStringLiteral("повернуть поворот rotate transpose видео video"), {MediaKind::Video},
        {choiceField(QStringLiteral("mode"), QStringLiteral("Действие"), detail::rotateVideoModes(),
                     detail::rotateVideoModes().first())},
        resolveVideoRotate, buildVideoRotateArgs);

    ops << makeOperation(QStringLiteral("video_mute"), QStringLiteral("Убрать звук"),
                         QStringLiteral("Удалить аудиодорожку, видеопоток копируется без перекодирования."),
                         kCategoryVideo, QStringLiteral("убрать звук mute без звука аудио удалить видео video"),
                         {MediaKind::Video}, {}, resolveVideoMute, buildVideoMuteArgs);

    FieldSpec gifWidth = widthField();
    gifWidth.defaultValue = 480;
    gifWidth.placeholder = QStringLiteral("как в исходном видео");
    gifWidth.hint = QStringLiteral("Ширина GIF. По умолчанию 480 px; оставьте поле пустым, чтобы сохранить ширину "
                                   "исходного видео.");
    FieldSpec gifLoop;
    gifLoop.key = QStringLiteral("loop");
    gifLoop.label = QStringLiteral("Зацикливать");
    gifLoop.kind = FieldKind::Bool;
    gifLoop.defaultValue = true;
    FieldSpec gifFps = fpsField;
    gifFps.defaultValue = 10;
    gifFps.min = 1;
    gifFps.max = 30;
    ops << makeOperation(
        QStringLiteral("video_gif"), QStringLiteral("Видео в GIF"),
        QStringLiteral("Преобразовать видео в анимированный GIF с выбором FPS, ширины и палитры."),
        kCategoryVideo, QStringLiteral("gif анимация video видео конвертировать"), {MediaKind::Video},
        {gifFps, gifWidth,
         choiceField(QStringLiteral("palette"), QStringLiteral("Палитра"), detail::gifPalettes(),
                     detail::paletteFull(),
                     QStringLiteral("Режим построения палитры GIF: полный (2 прохода) или быстрый diff.")),
         gifLoop},
        resolveVideoGif, buildVideoGifArgs);

    ops << makeOperation(
        QStringLiteral("video_frame"), QStringLiteral("Кадр из видео (PNG)"),
        QStringLiteral("Извлечь один кадр из видео в формате PNG в указанный момент времени."), kCategoryVideo,
        QStringLiteral("кадр frame снимок скриншот png видео video"), {MediaKind::Video},
        {timeField(QStringLiteral("moment"), QStringLiteral("Момент времени"), QStringLiteral("00:00:01"), false,
                   QStringLiteral("00:00:01"))},
        resolveVideoFrame, buildVideoFrameArgs);

    FieldSpec secondVideo;
    secondVideo.key = QStringLiteral("second");
    secondVideo.label = QStringLiteral("Второй файл");
    secondVideo.kind = FieldKind::FilePath;
    secondVideo.allowEmpty = false;
    secondVideo.placeholder = QStringLiteral("видеофайл с аудио");
    secondVideo.hint = QStringLiteral("Оба видео должны иметь видеопоток и звук.");
    ops << makeOperation(
        QStringLiteral("video_concat"), QStringLiteral("Склеить с другим видео"),
        QStringLiteral("Соединить два видео с аудио в один MP4 (H.264)."), kCategoryVideo,
        QStringLiteral("склеить concat соединить объединить видео video"), {MediaKind::Video}, {secondVideo},
        resolveConcat, buildConcatArgs);

    FieldSpec secondAudio = secondVideo;
    secondAudio.label = QStringLiteral("Второй файл (аудио или видео)");
    secondAudio.placeholder = QStringLiteral("аудио или видеофайл");
    secondAudio.hint = QStringLiteral("Звук берётся из этого файла; видео исходного файла копируется.");
    ops << makeOperation(
        QStringLiteral("video_replace_audio"), QStringLiteral("Заменить звук у видео"),
        QStringLiteral("Заменить аудиодорожку видео звуком из второго файла; видео копируется без перекодирования."),
        kCategoryVideo, QStringLiteral("заменить звук аудио audio наложить видео video"), {MediaKind::Video},
        {secondAudio}, resolveReplaceAudio, buildReplaceAudioArgs);

    ops << makeOperation(
        QStringLiteral("video_speed"), QStringLiteral("Ускорить / замедлить видео"),
        QStringLiteral("Изменить скорость видео и звука; результат в MP4 (H.264)."), kCategoryVideo,
        QStringLiteral("ускорить замедлить скорость speed видео video"), {MediaKind::Video}, {speedField(2.0)},
        resolveVideoSpeed, buildVideoSpeedArgs);

    // ---- Audio ----
    const QSet<MediaKind> audioOrVideo = {MediaKind::Audio, MediaKind::Video};
    const QSet<MediaKind> audioOnly = {MediaKind::Audio};

    ops << makeOperation(
        QStringLiteral("audio_mp3"), QStringLiteral("В MP3"), QStringLiteral("Конвертировать звук в MP3 (libmp3lame)."),
        kCategoryAudio, QStringLiteral("mp3 lame libmp3lame аудио audio звук конвертировать формат"), audioOrVideo,
        {choiceField(QStringLiteral("bitrate"), QStringLiteral("Битрейт"), detail::mp3Bitrates(),
                     QStringLiteral("192k"))},
        resolveAudioMp3, buildAudioMp3Args);
    ops << makeOperation(QStringLiteral("audio_wav"), QStringLiteral("В WAV"),
                         QStringLiteral("Конвертировать звук в WAV (PCM 16 бит)."), kCategoryAudio,
                         QStringLiteral("wav pcm аудио audio звук конвертировать формат"), audioOrVideo, {},
                         [](const ResolveContext& ctx) {
                             return resolveAudioConvert(ctx, QStringLiteral("wav"), QStringLiteral("_wav"));
                         },
                         buildAudioWavArgs);
    ops << makeOperation(QStringLiteral("audio_flac"), QStringLiteral("В FLAC"),
                         QStringLiteral("Конвертировать звук в FLAC без потерь."), kCategoryAudio,
                         QStringLiteral("flac аудио audio звук конвертировать формат"), audioOrVideo, {},
                         [](const ResolveContext& ctx) {
                             return resolveAudioConvert(ctx, QStringLiteral("flac"), QStringLiteral("_flac"));
                         },
                         buildAudioFlacArgs);
    ops << makeOperation(QStringLiteral("audio_ogg"), QStringLiteral("В OGG"),
                         QStringLiteral("Конвертировать звук в OGG (Vorbis)."), kCategoryAudio,
                         QStringLiteral("ogg vorbis аудио audio звук конвертировать формат"), audioOrVideo, {},
                         [](const ResolveContext& ctx) {
                             return resolveAudioConvert(ctx, QStringLiteral("ogg"), QStringLiteral("_ogg"));
                         },
                         buildAudioOggArgs);
    ops << makeOperation(QStringLiteral("audio_m4a"), QStringLiteral("В AAC (M4A)"),
                         QStringLiteral("Конвертировать звук в AAC (контейнер M4A)."), kCategoryAudio,
                         QStringLiteral("aac m4a аудио audio звук конвертировать формат"), audioOrVideo, {},
                         [](const ResolveContext& ctx) {
                             return resolveAudioConvert(ctx, QStringLiteral("m4a"), QStringLiteral("_m4a"));
                         },
                         buildAudioAacArgs);

    ops << makeOperation(
        QStringLiteral("audio_trim"), QStringLiteral("Обрезать звук"),
        QStringLiteral("Вырезать фрагмент звука по началу и длительности без перекодирования; формат сохраняется."),
        kCategoryAudio, QStringLiteral("обрезать trim вырезать фрагмент аудио звук audio"), audioOnly,
        {timeField(QStringLiteral("start"), QStringLiteral("Начало"), QStringLiteral("00:00:00"), true,
                   QStringLiteral("00:00:00")),
         timeField(QStringLiteral("duration"), QStringLiteral("Длительность"), QString(), false,
                   QStringLiteral("например, 00:00:10"))},
        resolveAudioTrim, buildAudioTrimArgs);

    ops << makeOperation(QStringLiteral("audio_compress"), QStringLiteral("Сжать звук"),
                         QStringLiteral("Перекодировать звук в MP3 с пониженным битрейтом."), kCategoryAudio,
                         QStringLiteral("сжать compress сжатие mp3 битрейт аудио звук audio"), audioOnly,
                         {choiceField(QStringLiteral("bitrate"), QStringLiteral("Битрейт"),
                                      detail::compressBitrates(), QStringLiteral("128k"))},
                         resolveAudioCompress, buildAudioCompressArgs);

    ops << makeOperation(
        QStringLiteral("audio_normalize"), QStringLiteral("Нормализовать громкость"),
        QStringLiteral("Выровнять громкость по стандарту loudnorm; формат сохраняется."), kCategoryAudio,
        QStringLiteral("нормализовать громкость loudnorm normalize звук аудио audio"), audioOnly, {},
        resolveAudioNormalize, buildAudioNormalizeArgs);

    ops << makeOperation(QStringLiteral("audio_speed"), QStringLiteral("Ускорить / замедлить звук"),
                         QStringLiteral("Изменить скорость звука без изменения тональности; формат сохраняется."),
                         kCategoryAudio, QStringLiteral("ускорить замедлить скорость speed atempo звук аудио audio"),
                         audioOnly, {speedField(1.25)}, resolveAudioSpeed, buildAudioSpeedArgs);

    // ---- Manual mode ----
    FieldSpec manualArgs;
    manualArgs.key = QStringLiteral("args");
    manualArgs.label = QStringLiteral("Аргументы ffmpeg");
    manualArgs.kind = FieldKind::Text;
    manualArgs.allowEmpty = false;
    manualArgs.placeholder = QStringLiteral("-i {input} -c:v libx264 -crf 23 {output}");
    manualArgs.hint = QStringLiteral("Подстановки: {input} — исходный файл, {output} — результат. Если {input} или "
                                     "{output} не указаны, они подставляются автоматически. Для аргументов с "
                                     "пробелами используйте кавычки.");
    FieldSpec manualExt;
    manualExt.key = QStringLiteral("ext");
    manualExt.label = QStringLiteral("Расширение результата");
    manualExt.kind = FieldKind::Text;
    manualExt.allowEmpty = true;
    manualExt.placeholder = QStringLiteral("как у исходного файла");
    manualExt.hint = QStringLiteral("Только буквы и цифры, например mp4. Пусто — как у исходного файла.");
    ops << makeOperation(
        QStringLiteral("manual"), QStringLiteral("Ручной режим (свои аргументы ffmpeg)"),
        QStringLiteral("Свои аргументы ffmpeg. Подстановки: {input} — исходный файл, {output} — результат. "
                       "Примеры: -i {input} -vn -c:a libmp3lame {output} · -i {input} -vf hflip {output}"),
        kCategoryManual, QStringLiteral("ручной режим свои аргументы ffmpeg args manual custom команда"),
        {MediaKind::Image, MediaKind::Video, MediaKind::Audio, MediaKind::Unknown}, {manualArgs, manualExt},
        resolveManual, [](const BuildContext& ctx) { return buildManualArgs(ctx); });

    return ops;
}

QList<Operation> applicableOperations(const QList<Operation>& catalog, const QList<MediaInfo>& files,
                                      const QString& query)
{
    QList<Operation> result;
    if (files.isEmpty())
        return result;

    QStringList terms;
    for (const QString& term : query.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        const QString trimmed = term.trimmed();
        if (!trimmed.isEmpty())
            terms.append(trimmed);
    }

    for (const Operation& op : catalog) {
        bool appliesToAll = true;
        for (const MediaInfo& file : files) {
            if (!op.kinds.contains(file.kind)) {
                appliesToAll = false;
                break;
            }
        }
        if (!appliesToAll)
            continue;

        if (!terms.isEmpty()) {
            const QString haystack =
                (op.title + QLatin1Char('\n') + op.description + QLatin1Char('\n') + op.keywords + QLatin1Char('\n')
                 + op.category)
                    .toLower();
            bool allMatch = true;
            for (const QString& term : terms) {
                if (!haystack.contains(term)) {
                    allMatch = false;
                    break;
                }
            }
            if (!allMatch)
                continue;
        }
        result.append(op);
    }
    return result;
}

} // namespace core
