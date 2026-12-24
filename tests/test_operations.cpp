#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "core/Operation.h"

using namespace core;
using namespace Qt::StringLiterals;

namespace {

QVariantMap V(std::initializer_list<std::pair<QString, QVariant>> items)
{
    QVariantMap map;
    for (const auto& item : items)
        map.insert(item.first, item.second);
    return map;
}

MediaInfo imageInfo(const QString& ext = "png")
{
    MediaInfo info;
    info.path = "image." + ext;
    info.ext = ext;
    info.kind = MediaKind::Image;
    info.readable = true;
    info.width = 128;
    info.height = 96;
    info.hasVideo = true;
    info.sizeBytes = 4096;
    return info;
}

MediaInfo videoInfo(const QString& ext = "mp4", bool hasAudio = true)
{
    MediaInfo info;
    info.path = "video." + ext;
    info.ext = ext;
    info.kind = MediaKind::Video;
    info.readable = true;
    info.width = 640;
    info.height = 360;
    info.durationSec = 10.0;
    info.hasVideo = true;
    info.hasAudio = hasAudio;
    info.sizeBytes = 100000;
    return info;
}

MediaInfo audioInfo(const QString& ext = "wav")
{
    MediaInfo info;
    info.path = "audio." + ext;
    info.ext = ext;
    info.kind = MediaKind::Audio;
    info.readable = true;
    info.durationSec = 5.0;
    info.hasAudio = true;
    info.sizeBytes = 50000;
    return info;
}

const Operation* opById(const QList<Operation>& catalog, const QString& id)
{
    for (const Operation& op : catalog) {
        if (op.id == id)
            return &op;
    }
    return nullptr;
}

ResolveResult resolveWith(const Operation& op, const MediaInfo& info, const QVariantMap& values = {})
{
    ResolveContext ctx;
    ctx.info = info;
    ctx.values = values;
    return op.resolve(ctx);
}

QStringList argsWith(const Operation& op, const MediaInfo& info, const QVariantMap& values = {},
                     const QString& inputPath = "in.bin", const QString& outputPath = "out.bin")
{
    BuildContext ctx;
    ctx.inputPath = inputPath;
    ctx.outputPath = outputPath;
    ctx.info = info;
    ctx.values = values;
    return op.buildArgs(ctx);
}

bool hasPair(const QStringList& args, const QString& first, const QString& second)
{
    for (qsizetype i = 0; i + 1 < args.size(); ++i) {
        if (args.at(i) == first && args.at(i + 1) == second)
            return true;
    }
    return false;
}

bool hasTokenContaining(const QStringList& args, const QString& needle)
{
    for (const QString& arg : args) {
        if (arg.contains(needle))
            return true;
    }
    return false;
}

QString tokenAfter(const QStringList& args, const QString& key)
{
    const qsizetype i = args.indexOf(key);
    if (i == -1 || i + 1 >= args.size())
        return {};
    return args.at(i + 1);
}

} // namespace

class TestOperations : public QObject {
    Q_OBJECT

private slots:
    void catalogCompleteness();
    void imageConversions();
    void imageIcoLimits();
    void imageResizeCropRotate();
    void upscaleActions();
    void imageCropModes();
    void videoMp4AndWebm();
    void videoRemuxTrimResizeFpsRotateMute();
    void videoGifAndFrame();
    void videoConcatReplaceAudioSpeed();
    void audioConversions();
    void audioEdits();
    void manualMode();
    void helperFunctions();
    void applicabilityAndSearch();
};

void TestOperations::catalogCompleteness()
{
    const QList<Operation> catalog = operationCatalog();
    QVERIFY(catalog.size() >= 34);

    QSet<QString> ids;
    for (const Operation& op : catalog) {
        QVERIFY(!op.id.isEmpty());
        QVERIFY2(!ids.contains(op.id), qPrintable(op.id));
        ids.insert(op.id);
        QVERIFY(!op.title.isEmpty());
        QVERIFY(!op.category.isEmpty());
        QVERIFY(!op.description.isEmpty());
        QVERIFY(!op.kinds.isEmpty());
        QVERIFY(op.resolve != nullptr);
        QVERIFY(op.buildArgs != nullptr);

        QSet<QString> fieldKeys;
        for (const FieldSpec& field : op.fields) {
            QVERIFY(!field.key.isEmpty());
            QVERIFY(!field.label.isEmpty());
            QVERIFY2(!fieldKeys.contains(field.key), qPrintable(op.id + ":" + field.key));
            fieldKeys.insert(field.key);
            if (field.kind == FieldKind::Choice)
                QVERIFY2(!field.choices.isEmpty(), qPrintable(op.id + ":" + field.key));
        }
    }

    const QStringList expected = {
        "image_png", "image_jpg", "image_webp", "image_bmp", "image_tiff", "image_ico",
        "image_resize", "image_crop", "image_rotate", "image_upscale",
        "video_mp4", "video_webm", "video_remux", "video_trim", "video_resize", "video_upscale",
        "video_fps",
        "video_rotate", "video_mute", "video_gif", "video_frame", "video_concat",
        "video_replace_audio", "video_speed",
        "audio_mp3", "audio_wav", "audio_flac", "audio_ogg", "audio_m4a", "audio_trim",
        "audio_compress", "audio_normalize", "audio_speed",
        "manual",
    };
    for (const QString& id : expected)
        QVERIFY2(ids.contains(id), qPrintable(id));
}

void TestOperations::imageConversions()
{
    const QList<Operation> catalog = operationCatalog();
    const Operation* png = opById(catalog, "image_png");
    QVERIFY(png);

    // PNG 64x64 with default fit=false gives exact scale=64:64.
    const QVariantMap size64 = V({{"width", "64"}, {"height", "64"}});
    ResolveResult r = resolveWith(*png, imageInfo("jpg"), size64);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "png");
    QCOMPARE(r.suffix, "_png");

    QStringList args = argsWith(*png, imageInfo("jpg"), size64, "C:/work/icon.jpg", "C:/work/icon.png");
    QCOMPARE(args.first(), "-i");
    QCOMPARE(args.at(1), "C:/work/icon.jpg");
    QCOMPARE(tokenAfter(args, "-vf"), "scale=64:64");
    QVERIFY(hasPair(args, "-frames:v", "1"));
    QCOMPARE(args.last(), "C:/work/icon.png");
    QVERIFY(!args.contains("-q:v"));

    // Fit mode letterboxes into the requested box.
    const QVariantMap fit64 = V({{"width", "64"}, {"height", "64"}, {"keepAspect", true}});
    r = resolveWith(*png, imageInfo("jpg"), fit64);
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*png, imageInfo("jpg"), fit64, "icon.jpg", "icon.png");
    const QString fitFilter = tokenAfter(args, "-vf");
    QVERIFY2(fitFilter.contains("force_original_aspect_ratio=decrease"), qPrintable(fitFilter));
    QVERIFY2(fitFilter.contains("pad=64:64:"), qPrintable(fitFilter));

    // One dimension preserves proportions.
    r = resolveWith(*png, imageInfo(), V({{"width", "64"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*png, imageInfo(), V({{"width", "64"}}), "in.jpg", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "scale=64:-1");

    // No size means no scaling filter.
    r = resolveWith(*png, imageInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*png, imageInfo(), {}, "in.jpg", "out.png");
    QVERIFY(!args.contains("-vf"));
    QVERIFY(hasPair(args, "-frames:v", "1"));

    // Invalid size values are rejected.
    QVERIFY(!resolveWith(*png, imageInfo(), V({{"width", "abc"}})).ok);
    QVERIFY(!resolveWith(*png, imageInfo(), V({{"width", "0"}})).ok);
    QVERIFY(!resolveWith(*png, imageInfo(), V({{"height", "-5"}})).ok);
    QVERIFY(!resolveWith(*png, imageInfo(), V({{"width", "99999"}})).ok);

    // JPG quality: 2..31, default 3.
    const Operation* jpg = opById(catalog, "image_jpg");
    QVERIFY(jpg);
    r = resolveWith(*jpg, imageInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "jpg");
    QCOMPARE(r.suffix, "_jpg");
    args = argsWith(*jpg, imageInfo(), {}, "in.png", "out.jpg");
    QVERIFY(hasPair(args, "-q:v", "3"));
    QVERIFY(hasPair(args, "-frames:v", "1"));
    args = argsWith(*jpg, imageInfo(), V({{"quality", "7"}}), "in.png", "out.jpg");
    QVERIFY(hasPair(args, "-q:v", "7"));
    QVERIFY(!resolveWith(*jpg, imageInfo(), V({{"quality", "1"}})).ok);
    QVERIFY(!resolveWith(*jpg, imageInfo(), V({{"quality", "32"}})).ok);
    QVERIFY(!resolveWith(*jpg, imageInfo(), V({{"quality", "abc"}})).ok);

    // WebP quality: 0..100, default 85.
    const Operation* webp = opById(catalog, "image_webp");
    QVERIFY(webp);
    r = resolveWith(*webp, imageInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "webp");
    QCOMPARE(r.suffix, "_webp");
    args = argsWith(*webp, imageInfo(), {}, "in.png", "out.webp");
    QVERIFY(hasPair(args, "-quality", "85"));
    args = argsWith(*webp, imageInfo(), V({{"quality", "90"}}), "in.png", "out.webp");
    QVERIFY(hasPair(args, "-quality", "90"));
    QVERIFY(resolveWith(*webp, imageInfo(), V({{"quality", "0"}})).ok);
    QVERIFY(!resolveWith(*webp, imageInfo(), V({{"quality", "101"}})).ok);
    QVERIFY(!resolveWith(*webp, imageInfo(), V({{"quality", "-1"}})).ok);

    // BMP, TIFF, ICO.
    const QList<QPair<QString, QString>> simple = {
        {"image_bmp", "bmp"}, {"image_tiff", "tiff"}, {"image_ico", "ico"}};
    for (const auto& [id, ext] : simple) {
        const Operation* op = opById(catalog, id);
        QVERIFY2(op, qPrintable(id));
        r = resolveWith(*op, imageInfo());
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.outputExt, ext);
        QCOMPARE(r.suffix, "_" + ext);
        args = argsWith(*op, imageInfo(), V({{"width", "32"}, {"height", "32"}}), "in.jpg", "out." + ext);
        QVERIFY(hasPair(args, "-frames:v", "1"));
        QVERIFY(hasTokenContaining(args, "scale=32:32"));
        QCOMPARE(args.last(), "out." + ext);
    }
}

void TestOperations::imageIcoLimits()
{
    const QList<Operation> catalog = operationCatalog();
    const Operation* ico = opById(catalog, "image_ico");
    QVERIFY(ico);

    MediaInfo big = imageInfo("png");
    big.width = 2000;
    big.height = 1000;

    // An oversized source without explicit dimensions becomes 256x256.
    ResolveResult r = resolveWith(*ico, big);
    QVERIFY2(r.ok, qPrintable(r.error));
    QStringList args = argsWith(*ico, big, {}, "big.png", "big.ico");
    QCOMPARE(tokenAfter(args, "-vf"), QStringLiteral("scale=256:256"));
    QVERIFY(hasPair(args, "-frames:v", "1"));
    QCOMPARE(args.last(), "big.ico");

    // Explicit dimensions above the ICO limit are clamped.
    args = argsWith(*ico, big, V({{"width", "512"}, {"height", "512"}}), "big.png", "big.ico");
    QCOMPARE(tokenAfter(args, "-vf"), QStringLiteral("scale=256:256"));
    args = argsWith(*ico, imageInfo(), V({{"width", "300"}, {"height", "100"}}), "in.png", "out.ico");
    QCOMPARE(tokenAfter(args, "-vf"), QStringLiteral("scale=256:100"));

    // Sources and explicit sizes within the limit keep the existing behavior.
    args = argsWith(*ico, imageInfo(), {}, "in.png", "out.ico");
    QVERIFY(!args.contains("-vf"));
    args = argsWith(*ico, imageInfo(), V({{"width", "64"}, {"height", "64"}}), "in.png", "out.ico");
    QCOMPARE(tokenAfter(args, "-vf"), QStringLiteral("scale=64:64"));
}

void TestOperations::imageResizeCropRotate()
{
    const QList<Operation> catalog = operationCatalog();

    const Operation* resize = opById(catalog, "image_resize");
    QVERIFY(resize);
    ResolveResult r = resolveWith(*resize, imageInfo("jpg"), V({{"width", "64"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "jpg");
    QCOMPARE(r.suffix, "_resized");
    QStringList args = argsWith(*resize, imageInfo("jpg"), V({{"width", "64"}}), "in.jpg", "out.jpg");
    QCOMPARE(tokenAfter(args, "-vf"), "scale=64:-1");
    QVERIFY(hasPair(args, "-frames:v", "1"));
    QVERIFY(!resolveWith(*resize, imageInfo(), {}).ok);
    QVERIFY(!resolveWith(*resize, imageInfo(), V({{"width", "bad"}})).ok);

    const Operation* crop = opById(catalog, "image_crop");
    QVERIFY(crop);
    const QVariantMap cropVals = V({{"width", "30"}, {"height", "20"}, {"x", "5"}, {"y", "7"}});
    r = resolveWith(*crop, imageInfo(), cropVals);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "png");
    QCOMPARE(r.suffix, "_cropped");
    args = argsWith(*crop, imageInfo(), cropVals, "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=30:20:5:7");
    QVERIFY(hasPair(args, "-frames:v", "1"));
    args = argsWith(*crop, imageInfo(), V({{"width", "30"}, {"height", "20"}}), "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=30:20:0:0");
    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"height", "20"}})).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"width", "30"}})).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"width", "200"}, {"height", "20"}})).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"width", "20"}, {"height", "20"}, {"x", "120"}})).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"width", "20"}, {"height", "20"}, {"x", "-1"}})).ok);

    const Operation* rotate = opById(catalog, "image_rotate");
    QVERIFY(rotate);
    r = resolveWith(*rotate, imageInfo("jpg"));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "jpg");
    QCOMPARE(r.suffix, "_rotated");
    args = argsWith(*rotate, imageInfo(), {}, "in.jpg", "out.jpg");
    QCOMPARE(tokenAfter(args, "-vf"), "transpose=1");
    QVERIFY(hasPair(args, "-frames:v", "1"));

    args = argsWith(*rotate, imageInfo(), V({{"mode", "90° против часовой"}}), "in.jpg", "out.jpg");
    QCOMPARE(tokenAfter(args, "-vf"), "transpose=2");
    args = argsWith(*rotate, imageInfo(), V({{"mode", "180°"}}), "in.jpg", "out.jpg");
    QVERIFY(tokenAfter(args, "-vf").contains("hflip"));
    QVERIFY(tokenAfter(args, "-vf").contains("vflip"));
    args = argsWith(*rotate, imageInfo(), V({{"mode", "Отразить по горизонтали"}}), "in.jpg", "out.jpg");
    QCOMPARE(tokenAfter(args, "-vf"), "hflip");
    args = argsWith(*rotate, imageInfo(), V({{"mode", "Отразить по вертикали"}}), "in.jpg", "out.jpg");
    QCOMPARE(tokenAfter(args, "-vf"), "vflip");
    QVERIFY(!resolveWith(*rotate, imageInfo(), V({{"mode", "по диагонали"}})).ok);
}

void TestOperations::upscaleActions()
{
    const QList<Operation> catalog = operationCatalog();
    const Operation* image = opById(catalog, "image_upscale");
    const Operation* video = opById(catalog, "video_upscale");
    QVERIFY(image);
    QVERIFY(video);
    QCOMPARE(image->title, QStringLiteral("Увеличить изображение"));
    QCOMPARE(video->title, QStringLiteral("Увеличить видео"));
    QCOMPARE(image->category, QStringLiteral("Изображения"));
    QCOMPARE(video->category, QStringLiteral("Видео"));
    QCOMPARE(image->kinds.size(), 1);
    QVERIFY(image->kinds.contains(MediaKind::Image));
    QCOMPARE(video->kinds.size(), 1);
    QVERIFY(video->kinds.contains(MediaKind::Video));
    QVERIFY(image->keywords.contains(QStringLiteral("апскейл")));
    QVERIFY(image->keywords.contains(QStringLiteral("upscale")));
    QVERIFY(video->keywords.contains(QStringLiteral("апскейл")));

    auto fieldOf = [](const Operation& op, const QString& key) -> const FieldSpec* {
        for (const FieldSpec& field : op.fields) {
            if (field.key == key)
                return &field;
        }
        return nullptr;
    };
    for (const Operation* op : {image, video}) {
        const FieldSpec* factor = fieldOf(*op, QStringLiteral("factor"));
        const FieldSpec* backend = fieldOf(*op, QStringLiteral("backend"));
        QVERIFY(factor);
        QVERIFY(backend);
        QCOMPARE(factor->kind, FieldKind::Choice);
        QCOMPARE(factor->label, QStringLiteral("Увеличение"));
        QCOMPARE(factor->choices, QStringList({"×2", "×3", "×4", "×8", "×16"}));
        QCOMPARE(factor->defaultValue.toString(), QStringLiteral("×2"));
        QCOMPARE(backend->kind, FieldKind::Choice);
        QCOMPARE(backend->label, QStringLiteral("Алгоритм"));
        QCOMPARE(backend->choices,
                 QStringList({"Стандартный (Lanczos)", "libplacebo (GPU, Vulkan)"}));
        QCOMPARE(backend->defaultValue.toString(), QStringLiteral("Стандартный (Lanczos)"));
    }

    // Image defaults: ×2 standard Lanczos, source format and suffix preserved.
    ResolveResult r = resolveWith(*image, imageInfo("jpg"));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, QStringLiteral("jpg"));
    QCOMPARE(r.suffix, QStringLiteral("_upscaled"));
    QStringList args = argsWith(*image, imageInfo("jpg"), {}, "in.jpg", "out.jpg");
    QCOMPARE(args, QStringList({"-i", "in.jpg", "-vf",
                                "scale=iw*2:ih*2:flags=lanczos+accurate_rnd+full_chroma_int", "-frames:v", "1",
                                "out.jpg"}));

    const QList<QPair<QString, int>> factors = {{QStringLiteral("×3"), 3},
                                                {QStringLiteral("×4"), 4},
                                                {QStringLiteral("×8"), 8},
                                                {QStringLiteral("×16"), 16}};
    for (const auto& f : factors) {
        const QVariantMap values = V({{"factor", f.first}});
        r = resolveWith(*image, imageInfo("png"), values);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.outputExt, QStringLiteral("png"));
        args = argsWith(*image, imageInfo("png"), values, "in.png", "out.png");
        QCOMPARE(tokenAfter(args, "-vf"),
                 QStringLiteral("scale=iw*%1:ih*%1:flags=lanczos+accurate_rnd+full_chroma_int").arg(f.second));
        QVERIFY(hasPair(args, "-frames:v", "1"));
    }

    const QVariantMap libplaceboImage = V({{"factor", "×4"}, {"backend", "libplacebo (GPU, Vulkan)"}});
    r = resolveWith(*image, imageInfo("png"), libplaceboImage);
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*image, imageInfo("png"), libplaceboImage, "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), QStringLiteral("libplacebo=w=iw*4:h=ih*4:upscaler=lanczos"));
    QVERIFY(hasPair(args, "-frames:v", "1"));

    // Image errors.
    r = resolveWith(*image, imageInfo("png"), V({{"factor", "×5"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("Увеличение")));
    QVERIFY(r.error.contains(QStringLiteral("недопустимое значение")));
    r = resolveWith(*image, imageInfo("png"), V({{"backend", "Нейросеть"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("Алгоритм")));
    MediaInfo noSize = imageInfo("png");
    noSize.width = 0;
    noSize.height = 0;
    r = resolveWith(*image, noSize);
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("размеры")));
    MediaInfo largeImage = imageInfo("png");
    largeImage.width = 2000;
    largeImage.height = 100;
    r = resolveWith(*image, largeImage, V({{"factor", "×8"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    r = resolveWith(*image, largeImage, V({{"factor", "×16"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("больше 16384")));
    MediaInfo exactLimit = imageInfo("png");
    exactLimit.width = 1024;
    exactLimit.height = 1024;
    r = resolveWith(*image, exactLimit, V({{"factor", "×16"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(argsWith(*image, imageInfo("png"), V({{"factor", "×5"}}), "in.png", "out.png").isEmpty());

    // Video defaults and tail.
    r = resolveWith(*video, videoInfo("mkv"));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, QStringLiteral("mp4"));
    QCOMPARE(r.suffix, QStringLiteral("_upscaled"));
    args = argsWith(*video, videoInfo("mp4"), {}, "in.mp4", "out.mp4");
    QCOMPARE(tokenAfter(args, "-vf"),
             "scale=trunc(iw*2/2)*2:trunc(ih*2/2)*2:flags=lanczos+accurate_rnd+full_chroma_int");
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-crf", "23"));
    QVERIFY(hasPair(args, "-pix_fmt", "yuv420p"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(hasPair(args, "-movflags", "+faststart"));
    QCOMPARE(args.last(), QStringLiteral("out.mp4"));

    for (const auto& f : factors) {
        const QVariantMap values = V({{"factor", f.first}});
        r = resolveWith(*video, videoInfo("mp4"), values);
        QVERIFY2(r.ok, qPrintable(r.error));
        args = argsWith(*video, videoInfo("mp4"), values, "in.mp4", "out.mp4");
        QCOMPARE(tokenAfter(args, "-vf"),
                 QStringLiteral("scale=trunc(iw*%1/2)*2:trunc(ih*%1/2)*2:flags=lanczos+accurate_rnd+full_chroma_int")
                     .arg(f.second));
    }

    const QVariantMap libplaceboVideo = V({{"factor", "×3"}, {"backend", "libplacebo (GPU, Vulkan)"}});
    r = resolveWith(*video, videoInfo("mkv"), libplaceboVideo);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, QStringLiteral("mp4"));
    args = argsWith(*video, videoInfo("mp4"), libplaceboVideo, "in.mp4", "out.mp4");
    QCOMPARE(tokenAfter(args, "-vf"),
             "libplacebo=w=trunc(iw*3/2)*2:h=trunc(ih*3/2)*2:upscaler=lanczos");
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-crf", "23"));
    QVERIFY(hasPair(args, "-pix_fmt", "yuv420p"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(hasPair(args, "-movflags", "+faststart"));

    // Video errors.
    r = resolveWith(*video, videoInfo("mp4"), V({{"factor", "×5"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("Увеличение")));
    r = resolveWith(*video, videoInfo("mp4"), V({{"backend", "Нейросеть"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("Алгоритм")));
    MediaInfo noSizeVideo = videoInfo("mp4");
    noSizeVideo.width = 0;
    noSizeVideo.height = 0;
    r = resolveWith(*video, noSizeVideo);
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("размеры")));
    MediaInfo largeVideo = videoInfo("mp4");
    largeVideo.width = 1025;
    largeVideo.height = 1024;
    r = resolveWith(*video, largeVideo, V({{"factor", "×16"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("больше 16384")));
    MediaInfo exactVideo = videoInfo("mp4");
    exactVideo.width = 1024;
    exactVideo.height = 1024;
    r = resolveWith(*video, exactVideo, V({{"factor", "×16"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(argsWith(*video, videoInfo("mp4"), V({{"factor", "×5"}}), "in.mp4", "out.mp4").isEmpty());

    // Applicability and search.
    auto idsFor = [&catalog](const QList<MediaInfo>& files, const QString& query = {}) {
        QStringList ids;
        for (const Operation& op : applicableOperations(catalog, files, query))
            ids.append(op.id);
        return ids;
    };
    const QStringList imageIds = idsFor({imageInfo()});
    QVERIFY(imageIds.contains("image_upscale"));
    QVERIFY(!imageIds.contains("video_upscale"));
    const QStringList videoIds = idsFor({videoInfo()});
    QVERIFY(videoIds.contains("video_upscale"));
    QVERIFY(!videoIds.contains("image_upscale"));
    const QStringList audioIds = idsFor({audioInfo()});
    QVERIFY(!audioIds.contains("image_upscale"));
    QVERIFY(!audioIds.contains("video_upscale"));
    QVERIFY(idsFor({imageInfo()}, QStringLiteral("апскейл")).contains("image_upscale"));
    QVERIFY(!idsFor({imageInfo()}, QStringLiteral("апскейл")).contains("video_upscale"));
    QVERIFY(idsFor({videoInfo()}, QStringLiteral("libplacebo")).contains("video_upscale"));
    QVERIFY(idsFor({imageInfo()}, QStringLiteral("увеличить")).contains("image_upscale"));
}

void TestOperations::imageCropModes()
{
    const QList<Operation> catalog = operationCatalog();
    const Operation* crop = opById(catalog, "image_crop");
    QVERIFY(crop);

    // Manual mode keeps the pixel rectangle contract.
    const QVariantMap manual = V({{"cropMode", "manual"},
                                  {"width", "30"},
                                  {"height", "20"},
                                  {"x", "5"},
                                  {"y", "7"}});
    ResolveResult r = resolveWith(*crop, imageInfo(), manual);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "png");
    QCOMPARE(r.suffix, "_cropped");
    QStringList args = argsWith(*crop, imageInfo(), manual, "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=30:20:5:7");

    auto relativeValues = [](const QString& left, const QString& top, const QString& right,
                             const QString& bottom) {
        return V({{"cropMode", "relative"},
                  {"relLeft", left},
                  {"relTop", top},
                  {"relRight", right},
                  {"relBottom", bottom}});
    };
    MediaInfo info = imageInfo();
    info.width = 100;
    info.height = 80;
    const QVariantMap relative = relativeValues("0.25", "0.25", "0.75", "0.75");
    r = resolveWith(*crop, info, relative);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "png");
    QCOMPARE(r.suffix, "_cropped");
    args = argsWith(*crop, info, relative, "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=50:40:25:20");
    QVERIFY(hasPair(args, "-frames:v", "1"));

    info.width = 64;
    info.height = 48;
    args = argsWith(*crop, info, relative, "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=32:24:16:12");

    info = imageInfo(); // 128x96
    args = argsWith(*crop, info, relativeValues("0", "0", "1", "1"), "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=128:96:0:0");

    info.width = 1;
    info.height = 1;
    r = resolveWith(*crop, info, relativeValues("0.2", "0.2", "0.4", "0.6"));
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*crop, info, relativeValues("0.2", "0.2", "0.4", "0.6"), "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=1:1:0:0");

    // 12-decimal edge fractions round-trip a right-edge crop on a 1024 px image.
    info.width = 1024;
    info.height = 100;
    const QVariantMap edge = relativeValues("0.001953125000", "0", "1.000000000000", "1");
    r = resolveWith(*crop, info, edge);
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*crop, info, edge, "in.png", "out.png");
    QCOMPARE(tokenAfter(args, "-vf"), "crop=1022:100:2:0");

    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"cropMode", "weird"}})).ok);
    QVERIFY(resolveWith(*crop, imageInfo(), V({{"cropMode", "weird"}})).error.contains(QStringLiteral("Неизвестный способ")));
    QVERIFY(!resolveWith(*crop, imageInfo(), V({{"cropMode", "relative"}, {"relLeft", "0.1"}})).ok);
    QVERIFY(argsWith(*crop, imageInfo(), V({{"cropMode", "relative"}, {"relLeft", "0.1"}}), "in.png", "out.png")
                .isEmpty());

    const QStringList badEdges = {
        QStringLiteral("-0.1"), QStringLiteral("0.5"), QStringLiteral("0.6"), QStringLiteral("1.1"),
    };
    QVERIFY(!resolveWith(*crop, imageInfo(), relativeValues("-0.1", "0", "0.5", "1")).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), relativeValues("0.5", "0", "0.5", "1")).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), relativeValues("0.6", "0", "0.5", "1")).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), relativeValues("0", "0", "1.1", "1")).ok);
    QVERIFY(!resolveWith(*crop, imageInfo(), relativeValues("0", "0.95", "1", "0.9")).ok);
    QVERIFY(badEdges.size() == 4);

    info = imageInfo();
    info.width = 0;
    info.height = 0;
    r = resolveWith(*crop, info, relativeValues("0", "0", "1", "1"));
    QVERIFY(!r.ok);
    QVERIFY2(r.error.contains(QStringLiteral("размеры")), qPrintable(r.error));

    info.width = 40000;
    info.height = 100;
    QVERIFY(!resolveWith(*crop, info, relativeValues("0.5", "0", "0.6", "1")).ok);
    info.width = 20000;
    info.height = 100;
    QVERIFY(!resolveWith(*crop, info, relativeValues("0", "0", "0.9", "1")).ok);
    info.width = 100;
    info.height = 20000;
    QVERIFY(!resolveWith(*crop, info, relativeValues("0", "0", "1", "0.9")).ok);
}

void TestOperations::videoMp4AndWebm()
{
    const QList<Operation> catalog = operationCatalog();

    const Operation* mp4 = opById(catalog, "video_mp4");
    QVERIFY(mp4);
    ResolveResult r = resolveWith(*mp4, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_mp4");

    QStringList args = argsWith(*mp4, videoInfo(), {}, "in.mov", "out.mp4");
    QCOMPARE(args.first(), "-i");
    QCOMPARE(args.at(1), "in.mov");
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-preset", "medium"));
    QVERIFY(hasPair(args, "-crf", "23"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(args.contains("+faststart"));
    QCOMPARE(tokenAfter(args, "-vf"), "scale=trunc(iw/2)*2:trunc(ih/2)*2");
    QCOMPARE(args.last(), "out.mp4");

    const QVariantMap custom = V({{"crf", "20"}, {"preset", "slow"}, {"width", "640"}, {"height", "360"}});
    r = resolveWith(*mp4, videoInfo(), custom);
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*mp4, videoInfo(), custom, "in.mov", "out.mp4");
    QVERIFY(hasPair(args, "-preset", "slow"));
    QVERIFY(hasPair(args, "-crf", "20"));
    QCOMPARE(tokenAfter(args, "-vf"), "scale=640:360");

    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"crf", "17"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"crf", "33"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"crf", "abc"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"preset", "turbo"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"width", "-2"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"width", "641"}, {"height", "360"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"width", "640"}, {"height", "359"}})).ok);
    QVERIFY(!resolveWith(*mp4, videoInfo(), V({{"width", "641"}})).ok);
    QVERIFY(resolveWith(*mp4, videoInfo(), V({{"width", "640"}, {"height", "360"}})).ok);

    const Operation* webm = opById(catalog, "video_webm");
    QVERIFY(webm);
    r = resolveWith(*webm, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "webm");
    QCOMPARE(r.suffix, "_webm");
    args = argsWith(*webm, videoInfo(), {}, "in.mp4", "out.webm");
    QVERIFY(hasPair(args, "-c:v", "libvpx-vp9"));
    QVERIFY(hasPair(args, "-crf", "32"));
    QVERIFY(hasPair(args, "-b:v", "0"));
    QVERIFY(hasPair(args, "-c:a", "libopus"));
    QVERIFY(hasPair(args, "-b:a", "128k"));
    QVERIFY(!args.contains("-vf"));
    QCOMPARE(args.last(), "out.webm");

    args = argsWith(*webm, videoInfo(), V({{"crf", "28"}, {"width", "320"}}), "in.mp4", "out.webm");
    QVERIFY(hasPair(args, "-crf", "28"));
    QCOMPARE(tokenAfter(args, "-vf"), "scale=320:-2");
    QVERIFY(!resolveWith(*webm, videoInfo(), V({{"crf", "19"}})).ok);
    QVERIFY(!resolveWith(*webm, videoInfo(), V({{"crf", "51"}})).ok);
}

void TestOperations::videoRemuxTrimResizeFpsRotateMute()
{
    const QList<Operation> catalog = operationCatalog();

    const Operation* remux = opById(catalog, "video_remux");
    QVERIFY(remux);
    ResolveResult r = resolveWith(*remux, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_remux");
    const QList<QPair<QString, QString>> formats = {{"MP4", "mp4"}, {"MKV", "mkv"}, {"MOV", "mov"}};
    for (const auto& [label, ext] : formats) {
        r = resolveWith(*remux, videoInfo(), V({{"format", label}}));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.outputExt, ext);
        QCOMPARE(r.suffix, "_remux");
        const QStringList args = argsWith(*remux, videoInfo(), V({{"format", label}}), "in.mp4", "out." + ext);
        QCOMPARE(args, QStringList({"-i", "in.mp4", "-c", "copy", "out." + ext}));
    }
    QVERIFY(!resolveWith(*remux, videoInfo(), V({{"format", "AVI"}})).ok);

    const Operation* trim = opById(catalog, "video_trim");
    QVERIFY(trim);
    r = resolveWith(*trim, videoInfo(), V({{"start", "00:00:02"}, {"duration", "5"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_trimmed");
    QStringList args = argsWith(*trim, videoInfo(), V({{"start", "00:00:02"}, {"duration", "5"}}), "in.mkv", "out.mp4");
    QCOMPARE(args.first(), "-i");
    QVERIFY(hasPair(args, "-ss", "2"));
    QVERIFY(hasPair(args, "-t", "5"));
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-crf", "23"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(args.contains("+faststart"));
    QCOMPARE(tokenAfter(args, "-vf"), "scale=trunc(iw/2)*2:trunc(ih/2)*2");
    QCOMPARE(args.last(), "out.mp4");

    args = argsWith(*trim, videoInfo(), V({{"duration", "00:10"}}), "in.mkv", "out.mp4");
    QVERIFY(hasPair(args, "-ss", "0"));
    QVERIFY(hasPair(args, "-t", "10"));
    args = argsWith(*trim, videoInfo(), V({{"start", "1:02"}, {"duration", "1:02:03.5"}}), "in.mkv", "out.mp4");
    QVERIFY(hasPair(args, "-ss", "62"));
    QVERIFY(hasPair(args, "-t", "3723.5"));
    QVERIFY(!resolveWith(*trim, videoInfo(), V({{"start", "00:00:01"}})).ok);
    QVERIFY(!resolveWith(*trim, videoInfo(), V({{"duration", "0"}})).ok);
    QVERIFY(!resolveWith(*trim, videoInfo(), V({{"start", "abc"}, {"duration", "5"}})).ok);

    const Operation* vresize = opById(catalog, "video_resize");
    QVERIFY(vresize);
    r = resolveWith(*vresize, videoInfo(), V({{"width", "320"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_resized");
    args = argsWith(*vresize, videoInfo(), V({{"width", "320"}}), "in.mkv", "out.mp4");
    QCOMPARE(tokenAfter(args, "-vf"), "scale=320:-2");
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-crf", "23"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(!resolveWith(*vresize, videoInfo(), {}).ok);
    QVERIFY(!resolveWith(*vresize, videoInfo(), V({{"width", "321"}})).ok);
    QVERIFY(!resolveWith(*vresize, videoInfo(), V({{"width", "320"}, {"height", "241"}})).ok);
    QVERIFY(resolveWith(*vresize, videoInfo(), V({{"width", "320"}, {"height", "240"}})).ok);

    const Operation* fps = opById(catalog, "video_fps");
    QVERIFY(fps);
    r = resolveWith(*fps, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_fps");
    args = argsWith(*fps, videoInfo(), {}, "in.mkv", "out.mp4");
    QVERIFY(hasPair(args, "-r", "30"));
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QCOMPARE(tokenAfter(args, "-vf"), "scale=trunc(iw/2)*2:trunc(ih/2)*2");
    args = argsWith(*fps, videoInfo(), V({{"fps", "24"}}), "in.mkv", "out.mp4");
    QVERIFY(hasPair(args, "-r", "24"));
    QVERIFY(!resolveWith(*fps, videoInfo(), V({{"fps", "0"}})).ok);
    QVERIFY(!resolveWith(*fps, videoInfo(), V({{"fps", "121"}})).ok);
    QVERIFY(!resolveWith(*fps, videoInfo(), V({{"fps", "abc"}})).ok);

    const Operation* vrotate = opById(catalog, "video_rotate");
    QVERIFY(vrotate);
    r = resolveWith(*vrotate, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_rotated");
    args = argsWith(*vrotate, videoInfo(), {}, "in.mkv", "out.mp4");
    QCOMPARE(tokenAfter(args, "-vf"), "transpose=1,scale=trunc(iw/2)*2:trunc(ih/2)*2");
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    args = argsWith(*vrotate, videoInfo(), V({{"mode", "180°"}}), "in.mkv", "out.mp4");
    QVERIFY(tokenAfter(args, "-vf").contains("hflip"));
    QVERIFY(tokenAfter(args, "-vf").contains("vflip"));
    QVERIFY(tokenAfter(args, "-vf").endsWith("scale=trunc(iw/2)*2:trunc(ih/2)*2"));
    QVERIFY(!resolveWith(*vrotate, videoInfo(), V({{"mode", "Отразить"}})).ok);

    const Operation* mute = opById(catalog, "video_mute");
    QVERIFY(mute);
    const QList<QPair<QString, QString>> muteExts = {
        {"mp4", "mp4"}, {"mkv", "mkv"}, {"mov", "mov"}, {"webm", "webm"}, {"gif", "mp4"}, {"avi", "mp4"}};
    for (const auto& [inputExt, expectedExt] : muteExts) {
        r = resolveWith(*mute, videoInfo(inputExt));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.outputExt, expectedExt);
        QCOMPARE(r.suffix, "_muted");
    }
    args = argsWith(*mute, videoInfo("mp4"), {}, "in.mp4", "out.mp4");
    QCOMPARE(args, QStringList({"-i", "in.mp4", "-c:v", "copy", "-an", "out.mp4"}));
}

void TestOperations::videoGifAndFrame()
{
    const QList<Operation> catalog = operationCatalog();

    const Operation* gif = opById(catalog, "video_gif");
    QVERIFY(gif);
    ResolveResult r = resolveWith(*gif, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "gif");
    QCOMPARE(r.suffix, "_gif");

    QStringList args = argsWith(*gif, videoInfo(), {}, "in.mp4", "out.gif");
    QCOMPARE(tokenAfter(args, "-filter_complex").isEmpty(), false);
    QString graph = tokenAfter(args, "-filter_complex");
    QVERIFY2(graph.startsWith("[0:v]"), qPrintable(graph));
    QVERIFY2(graph.contains("fps=10"), qPrintable(graph));
    QVERIFY2(graph.contains("scale=480:-1"), qPrintable(graph));
    QVERIFY2(graph.contains("palettegen"), qPrintable(graph));
    QVERIFY2(graph.contains("paletteuse"), qPrintable(graph));
    QVERIFY(hasPair(args, "-loop", "0"));
    QCOMPARE(args.last(), "out.gif");

    // Empty width keeps the source width.
    args = argsWith(*gif, videoInfo(), V({{"width", ""}}), "in.mp4", "out.gif");
    graph = tokenAfter(args, "-filter_complex");
    QVERIFY2(!graph.contains("scale="), qPrintable(graph));

    args = argsWith(*gif, videoInfo(), V({{"fps", "15"}, {"width", "320"}, {"loop", false}}), "in.mp4", "out.gif");
    graph = tokenAfter(args, "-filter_complex");
    QVERIFY2(graph.contains("fps=15"), qPrintable(graph));
    QVERIFY2(graph.contains("scale=320:-1"), qPrintable(graph));
    QVERIFY(hasPair(args, "-loop", "-1"));

    // Alternate palette mode.
    QCOMPARE(gif->fields.size(), 4);
    const FieldSpec paletteField = [&]() {
        for (const FieldSpec& f : gif->fields) {
            if (f.key == "palette")
                return f;
        }
        return FieldSpec{};
    }();
    QVERIFY(!paletteField.choices.isEmpty());
    QVERIFY(paletteField.choices.size() >= 2);
    r = resolveWith(*gif, videoInfo(), V({{"palette", paletteField.choices.at(1)}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    args = argsWith(*gif, videoInfo(), V({{"palette", paletteField.choices.at(1)}}), "in.mp4", "out.gif");
    QVERIFY(tokenAfter(args, "-filter_complex").contains("stats_mode=diff"));

    QVERIFY(!resolveWith(*gif, videoInfo(), V({{"fps", "0"}})).ok);
    QVERIFY(!resolveWith(*gif, videoInfo(), V({{"fps", "31"}})).ok);
    QVERIFY(!resolveWith(*gif, videoInfo(), V({{"width", "0"}})).ok);
    QVERIFY(!resolveWith(*gif, videoInfo(), V({{"palette", "webp"}})).ok);

    const Operation* frame = opById(catalog, "video_frame");
    QVERIFY(frame);
    r = resolveWith(*frame, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "png");
    QCOMPARE(r.suffix, "_frame");
    args = argsWith(*frame, videoInfo(), {}, "in.mp4", "out.png");
    QCOMPARE(args, QStringList({"-ss", "1", "-i", "in.mp4", "-frames:v", "1", "out.png"}));
    args = argsWith(*frame, videoInfo(), V({{"moment", "00:00:05"}}), "in.mp4", "out.png");
    QVERIFY(hasPair(args, "-ss", "5"));
    args = argsWith(*frame, videoInfo(), V({{"moment", "1:02:03.5"}}), "in.mp4", "out.png");
    QVERIFY(hasPair(args, "-ss", "3723.5"));
    QVERIFY(!resolveWith(*frame, videoInfo(), V({{"moment", "abc"}})).ok);
    QVERIFY(!resolveWith(*frame, videoInfo(), V({{"moment", "-1"}})).ok);
}

void TestOperations::videoConcatReplaceAudioSpeed()
{
    const QList<Operation> catalog = operationCatalog();
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString secondVideo = QDir(dir.path()).filePath("second.mp4");
    const QString secondAudio = QDir(dir.path()).filePath("second.wav");
    for (const QString& path : {secondVideo, secondAudio}) {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    const QString missing = QDir(dir.path()).filePath("missing.mp4");

    const Operation* concat = opById(catalog, "video_concat");
    QVERIFY(concat);
    QVERIFY(!resolveWith(*concat, videoInfo(), {}).ok);
    QVERIFY(!resolveWith(*concat, videoInfo(), V({{"second", missing}})).ok);
    ResolveResult r = resolveWith(*concat, videoInfo(), V({{"second", secondVideo}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_merged");

    QStringList args = argsWith(*concat, videoInfo(), V({{"second", secondVideo}}), "first.mp4", "out.mp4");
    QCOMPARE(args.mid(0, 4), QStringList({"-i", "first.mp4", "-i", secondVideo}));
    const QString graph = tokenAfter(args, "-filter_complex");
    QVERIFY2(graph.contains("concat=n=2:v=1:a=1"), qPrintable(graph));
    QVERIFY2(graph.contains("scale=trunc(iw/2)*2:trunc(ih/2)*2"), qPrintable(graph));
    QVERIFY(hasPair(args, "-map", "[v]"));
    QVERIFY(hasPair(args, "-map", "[a]"));
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-crf", "23"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(args.contains("+faststart"));
    QCOMPARE(args.last(), "out.mp4");

    const Operation* replace = opById(catalog, "video_replace_audio");
    QVERIFY(replace);
    QVERIFY(!resolveWith(*replace, videoInfo(), {}).ok);
    QVERIFY(!resolveWith(*replace, videoInfo(), V({{"second", missing}})).ok);
    r = resolveWith(*replace, videoInfo(), V({{"second", secondAudio}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_newaudio");
    args = argsWith(*replace, videoInfo(), V({{"second", secondAudio}}), "first.mp4", "out.mp4");
    QCOMPARE(args.mid(0, 4), QStringList({"-i", "first.mp4", "-i", secondAudio}));
    QVERIFY(hasPair(args, "-map", "0:v:0"));
    QVERIFY(hasPair(args, "-map", "1:a:0"));
    QVERIFY(hasPair(args, "-c:v", "copy"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(args.contains("-shortest"));
    QCOMPARE(args.last(), "out.mp4");

    const Operation* speed = opById(catalog, "video_speed");
    QVERIFY(speed);
    r = resolveWith(*speed, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_speed");

    // No audio: video-only setpts.
    args = argsWith(*speed, videoInfo("mp4", false), {}, "in.mp4", "out.mp4");
    QCOMPARE(tokenAfter(args, "-vf"), "setpts=PTS/2.0,scale=trunc(iw/2)*2:trunc(ih/2)*2");
    QVERIFY(args.contains("-an"));
    QVERIFY(!args.contains("-filter_complex"));
    QVERIFY(hasPair(args, "-c:v", "libx264"));
    QVERIFY(hasPair(args, "-crf", "23"));

    // With audio: setpts + atempo chain through filter_complex.
    args = argsWith(*speed, videoInfo("mp4", true), {}, "in.mp4", "out.mp4");
    const QString vGraph = tokenAfter(args, "-filter_complex");
    QVERIFY2(vGraph.contains("setpts=PTS/2.0,scale=trunc(iw/2)*2:trunc(ih/2)*2"), qPrintable(vGraph));
    QVERIFY2(vGraph.contains("atempo=2.0"), qPrintable(vGraph));
    QVERIFY(hasPair(args, "-map", "[v]"));
    QVERIFY(hasPair(args, "-map", "[a]"));
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(args.contains("+faststart"));
    QVERIFY(!args.contains("-vf"));

    args = argsWith(*speed, videoInfo("mp4", true), V({{"speed", "0.25"}}), "in.mp4", "out.mp4");
    QVERIFY(tokenAfter(args, "-filter_complex").contains("atempo=0.5,atempo=0.5"));
    QVERIFY(tokenAfter(args, "-filter_complex").contains("setpts=PTS/0.25"));

    QVERIFY(!resolveWith(*speed, videoInfo(), V({{"speed", "0.1"}})).ok);
    QVERIFY(!resolveWith(*speed, videoInfo(), V({{"speed", "4.1"}})).ok);
    QVERIFY(!resolveWith(*speed, videoInfo(), V({{"speed", "abc"}})).ok);
}

void TestOperations::audioConversions()
{
    const QList<Operation> catalog = operationCatalog();

    const Operation* mp3 = opById(catalog, "audio_mp3");
    QVERIFY(mp3);
    ResolveResult r = resolveWith(*mp3, audioInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp3");
    QCOMPARE(r.suffix, "_mp3");
    QStringList args = argsWith(*mp3, audioInfo(), {}, "in.wav", "out.mp3");
    QVERIFY(hasPair(args, "-c:a", "libmp3lame"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(args.contains("-vn"));
    QCOMPARE(args.last(), "out.mp3");
    args = argsWith(*mp3, audioInfo(), V({{"bitrate", "320k"}}), "in.wav", "out.mp3");
    QVERIFY(hasPair(args, "-b:a", "320k"));
    QVERIFY(!resolveWith(*mp3, audioInfo(), V({{"bitrate", "999k"}})).ok);
    // Applicable to video too.
    QVERIFY(resolveWith(*mp3, videoInfo()).ok);

    const Operation* wav = opById(catalog, "audio_wav");
    QVERIFY(wav);
    r = resolveWith(*wav, audioInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "wav");
    QCOMPARE(r.suffix, "_wav");
    args = argsWith(*wav, audioInfo(), {}, "in.mp3", "out.wav");
    QVERIFY(hasPair(args, "-c:a", "pcm_s16le"));
    QVERIFY(args.contains("-vn"));

    const Operation* flac = opById(catalog, "audio_flac");
    QVERIFY(flac);
    r = resolveWith(*flac, audioInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "flac");
    QCOMPARE(r.suffix, "_flac");
    args = argsWith(*flac, audioInfo(), {}, "in.wav", "out.flac");
    QVERIFY(hasPair(args, "-c:a", "flac"));
    QVERIFY(args.contains("-vn"));

    const Operation* ogg = opById(catalog, "audio_ogg");
    QVERIFY(ogg);
    r = resolveWith(*ogg, audioInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "ogg");
    QCOMPARE(r.suffix, "_ogg");
    args = argsWith(*ogg, audioInfo(), {}, "in.wav", "out.ogg");
    QVERIFY(hasPair(args, "-c:a", "libvorbis"));
    QVERIFY(hasPair(args, "-q:a", "5"));
    QVERIFY(args.contains("-vn"));

    const Operation* m4a = opById(catalog, "audio_m4a");
    QVERIFY(m4a);
    r = resolveWith(*m4a, videoInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "m4a");
    QCOMPARE(r.suffix, "_m4a");
    args = argsWith(*m4a, videoInfo(), {}, "in.mp4", "out.m4a");
    QVERIFY(hasPair(args, "-c:a", "aac"));
    QVERIFY(hasPair(args, "-b:a", "192k"));
    QVERIFY(args.contains("-vn"));
}

void TestOperations::audioEdits()
{
    const QList<Operation> catalog = operationCatalog();

    const Operation* trim = opById(catalog, "audio_trim");
    QVERIFY(trim);
    ResolveResult r = resolveWith(*trim, audioInfo("mp3"), V({{"start", "1"}, {"duration", "3"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp3");
    QCOMPARE(r.suffix, "_trimmed");
    QStringList args = argsWith(*trim, audioInfo("mp3"), V({{"start", "1"}, {"duration", "3"}}), "in.mp3", "out.mp3");
    QVERIFY(hasPair(args, "-ss", "1"));
    QVERIFY(hasPair(args, "-t", "3"));
    QVERIFY(hasPair(args, "-c:a", "copy"));
    QVERIFY(args.contains("-vn"));
    QCOMPARE(args.last(), "out.mp3");
    QVERIFY(!resolveWith(*trim, audioInfo(), {}).ok);
    QVERIFY(!resolveWith(*trim, audioInfo(""), V({{"duration", "3"}})).ok);

    const Operation* compress = opById(catalog, "audio_compress");
    QVERIFY(compress);
    r = resolveWith(*compress, audioInfo());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp3");
    QCOMPARE(r.suffix, "_compressed");
    args = argsWith(*compress, audioInfo(), {}, "in.wav", "out.mp3");
    QVERIFY(hasPair(args, "-c:a", "libmp3lame"));
    QVERIFY(hasPair(args, "-b:a", "128k"));
    QVERIFY(args.contains("-vn"));
    args = argsWith(*compress, audioInfo(), V({{"bitrate", "64k"}}), "in.wav", "out.mp3");
    QVERIFY(hasPair(args, "-b:a", "64k"));
    QVERIFY(!resolveWith(*compress, audioInfo(), V({{"bitrate", "100k"}})).ok);

    const Operation* normalize = opById(catalog, "audio_normalize");
    QVERIFY(normalize);
    r = resolveWith(*normalize, audioInfo("mp3"));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp3");
    QCOMPARE(r.suffix, "_normalized");
    args = argsWith(*normalize, audioInfo("mp3"), {}, "in.mp3", "out.mp3");
    QVERIFY(hasPair(args, "-af", "loudnorm=I=-16:TP=-1.5:LRA=11"));
    QVERIFY(args.contains("-vn"));
    QCOMPARE(args.last(), "out.mp3");

    const Operation* speed = opById(catalog, "audio_speed");
    QVERIFY(speed);
    r = resolveWith(*speed, audioInfo("wav"));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "wav");
    QCOMPARE(r.suffix, "_speed");
    args = argsWith(*speed, audioInfo("wav"), {}, "in.wav", "out.wav");
    QVERIFY(hasPair(args, "-af", "atempo=1.25"));
    QVERIFY(args.contains("-vn"));
    args = argsWith(*speed, audioInfo("wav"), V({{"speed", "4.0"}}), "in.wav", "out.wav");
    QVERIFY(hasPair(args, "-af", "atempo=2.0,atempo=2.0"));
    QVERIFY(!resolveWith(*speed, audioInfo(), V({{"speed", "5"}})).ok);
}

void TestOperations::manualMode()
{
    const QList<Operation> catalog = operationCatalog();
    const Operation* manual = opById(catalog, "manual");
    QVERIFY(manual);
    QVERIFY(manual->kinds.contains(MediaKind::Image));
    QVERIFY(manual->kinds.contains(MediaKind::Video));
    QVERIFY(manual->kinds.contains(MediaKind::Audio));
    QVERIFY(manual->kinds.contains(MediaKind::Unknown));
    QVERIFY(manual->description.contains("{input}"));
    QVERIFY(manual->description.contains("{output}"));

    QVERIFY(!resolveWith(*manual, imageInfo(), {}).ok);
    QVERIFY(!resolveWith(*manual, imageInfo(), V({{"args", "   "}})).ok);
    QVERIFY(!resolveWith(*manual, imageInfo(), V({{"args", "\"\""}})).ok);

    ResolveResult r = resolveWith(*manual, imageInfo("png"), V({{"args", "-vf hflip"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "png");
    QCOMPARE(r.suffix, "_manual");

    // Missing {input}/{output} placeholders are added automatically.
    BuildContext ctx;
    ctx.inputPath = "in.png";
    ctx.outputPath = "out.png";
    ctx.info = imageInfo();
    ctx.values = V({{"args", "-vf hflip"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "in.png", "-vf", "hflip", "out.png"}));

    ctx.values = V({{"args", "-i {input} -vf hflip {output}"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "in.png", "-vf", "hflip", "out.png"}));

    ctx.values = V({{"args", "-i {input} -frames:v 1"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "in.png", "-frames:v", "1", "out.png"}));

    ctx.values = V({{"args", "-vf hflip {output}"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "in.png", "-vf", "hflip", "out.png"}));

    // Quotes, spaces and Cyrillic in file paths.
    ctx.inputPath = "C:/My Files/иконка сервера.jpg";
    ctx.outputPath = "C:/My Files/icon.png";
    ctx.values = V({{"args", "-i {input} -vf \"scale=64:64\" {output}"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "C:/My Files/иконка сервера.jpg", "-vf", "scale=64:64",
                                                "C:/My Files/icon.png"}));

    ctx.values = V({{"args", "-i {input} -metadata \"title=My Video\" {output}"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "C:/My Files/иконка сервера.jpg", "-metadata",
                                                "title=My Video", "C:/My Files/icon.png"}));

    // Placeholder-looking text inside substituted paths is never re-expanded.
    ctx.inputPath = "C:/tmp/{output}/icon.jpg";
    ctx.outputPath = "C:/tmp/{input}/out.png";
    ctx.values = V({{"args", "-i {input} -metadata comment={output} {output}"}});
    QCOMPARE(buildManualArgs(ctx), QStringList({"-i", "C:/tmp/{output}/icon.jpg", "-metadata",
                                                "comment=C:/tmp/{input}/out.png", "C:/tmp/{input}/out.png"}));

    // Unbalanced quotes are rejected before launch.
    r = resolveWith(*manual, imageInfo(), V({{"args", "-vf \"scale=64:64"}}));
    QVERIFY(!r.ok);
    QVERIFY(r.error.contains("кавыч"));

    // Output extension.
    r = resolveWith(*manual, imageInfo("png"), V({{"args", "-vf hflip"}, {"ext", "mp4"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QCOMPARE(r.suffix, "_manual");
    r = resolveWith(*manual, imageInfo("png"), V({{"args", "-vf hflip"}, {"ext", ".MP4"}}));
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.outputExt, "mp4");
    QVERIFY(!resolveWith(*manual, imageInfo("png"), V({{"args", "-vf hflip"}, {"ext", "p ng"}})).ok);
    QVERIFY(!resolveWith(*manual, imageInfo("png"), V({{"args", "-vf hflip"}, {"ext", "a-b"}})).ok);
    QVERIFY(!resolveWith(*manual, imageInfo(""), V({{"args", "-vf hflip"}})).ok);

    // previewCommand.
    QCOMPARE(previewCommand({"-i", "{input}", "-vf", "scale=64:64", "{output}"}),
             "-i {input} -vf scale=64:64 {output}");
    QCOMPARE(previewCommand({"-i", "C:/My Files/a b.jpg", "-y"}), "-i \"C:/My Files/a b.jpg\" -y");
    QCOMPARE(previewCommand({"-metadata", "title=", ""}), "-metadata title= \"\"");
}

void TestOperations::helperFunctions()
{
    QCOMPARE(sameExt(imageInfo("png")), "png");
    MediaInfo upper = imageInfo();
    upper.ext = "PNG";
    QCOMPARE(sameExt(upper), "png");
    upper.ext = "bad ext";
    QVERIFY(sameExt(upper).isEmpty());
    upper.ext = "";
    QVERIFY(sameExt(upper).isEmpty());

    int out = -1;
    bool wasSet = true;
    QVERIFY(parsePositiveIntField(V({{"w", ""}}), "w", &out, &wasSet));
    QVERIFY(!wasSet);
    QCOMPARE(out, 0);
    wasSet = true;
    QVERIFY(parsePositiveIntField(V({}), "w", &out, &wasSet));
    QVERIFY(!wasSet);
    wasSet = false;
    QVERIFY(parsePositiveIntField(V({{"w", "42"}}), "w", &out, &wasSet));
    QVERIFY(wasSet);
    QCOMPARE(out, 42);
    wasSet = false;
    QVERIFY(parsePositiveIntField(V({{"w", 17}}), "w", &out, &wasSet));
    QVERIFY(wasSet);
    QCOMPARE(out, 17);
    QVERIFY(!parsePositiveIntField(V({{"w", "0"}}), "w", &out, &wasSet));
    QVERIFY(!parsePositiveIntField(V({{"w", "-3"}}), "w", &out, &wasSet));
    QVERIFY(!parsePositiveIntField(V({{"w", "abc"}}), "w", &out, &wasSet));
    QVERIFY(!parsePositiveIntField(V({{"w", "12.5"}}), "w", &out, &wasSet));

    QCOMPARE(atempoChain(4.0), "atempo=2.0,atempo=2.0");
    QCOMPARE(atempoChain(0.25), "atempo=0.5,atempo=0.5");
    QCOMPARE(atempoChain(1.25), "atempo=1.25");
    QCOMPARE(atempoChain(2.0), "atempo=2.0");
    QCOMPARE(atempoChain(0.5), "atempo=0.5");
    QCOMPARE(atempoChain(3.0), "atempo=2.0,atempo=1.5");

    QVERIFY(scaleFilter(0, 0, false, false).isEmpty());
    QVERIFY(scaleFilter(0, 0, true, true).isEmpty());
    QCOMPARE(scaleFilter(64, 0, false, false), "scale=64:-1");
    QCOMPARE(scaleFilter(0, 64, false, false), "scale=-1:64");
    QCOMPARE(scaleFilter(64, 0, false, true), "scale=64:-2");
    QCOMPARE(scaleFilter(0, 64, false, true), "scale=-2:64");
    QCOMPARE(scaleFilter(64, 64, false, false), "scale=64:64");
    QCOMPARE(scaleFilter(64, 64, false, true), "scale=64:64");
    const QString fitImage = scaleFilter(100, 80, true, false);
    QVERIFY2(fitImage.contains("scale=100:80"), qPrintable(fitImage));
    QVERIFY2(fitImage.contains("force_original_aspect_ratio=decrease"), qPrintable(fitImage));
    QVERIFY2(fitImage.contains("pad=100:80:"), qPrintable(fitImage));
    const QString fitVideo = scaleFilter(100, 80, true, true);
    QVERIFY2(fitVideo.contains("force_original_aspect_ratio=decrease"), qPrintable(fitVideo));
    QVERIFY2(fitVideo.contains("pad=100:80:"), qPrintable(fitVideo));

    const QList<Operation> catalog = operationCatalog();
    const Operation* png = opById(catalog, "image_png");
    const Operation* mp3 = opById(catalog, "audio_mp3");
    const Operation* manual = opById(catalog, "manual");
    QVERIFY(png && mp3 && manual);
    QVERIFY(subtitleForOperation(*png).contains("Изображения"));
    QVERIFY(subtitleForOperation(*mp3).contains("Звук"));
    QVERIFY(subtitleForOperation(*mp3).contains("Аудио"));
    QVERIFY(subtitleForOperation(*mp3).contains("Видео"));
    QVERIFY(subtitleForOperation(*manual).contains("Ручной режим"));
}

void TestOperations::applicabilityAndSearch()
{
    const QList<Operation> catalog = operationCatalog();
    auto idsFor = [&catalog](const QList<MediaInfo>& files, const QString& query = {}) {
        QStringList ids;
        for (const Operation& op : applicableOperations(catalog, files, query))
            ids << op.id;
        return ids;
    };

    // Empty batch.
    QVERIFY(idsFor({}).isEmpty());

    // Single image.
    const QStringList image = idsFor({imageInfo()});
    QVERIFY(image.contains("image_png"));
    QVERIFY(image.contains("image_resize"));
    QVERIFY(image.contains("manual"));
    QVERIFY(!image.contains("video_mp4"));
    QVERIFY(!image.contains("video_gif"));
    QVERIFY(!image.contains("video_frame"));
    QVERIFY(!image.contains("audio_mp3"));
    QVERIFY(!image.contains("audio_compress"));

    // Single video.
    const QStringList video = idsFor({videoInfo()});
    QVERIFY(video.contains("video_mp4"));
    QVERIFY(video.contains("video_gif"));
    QVERIFY(video.contains("video_frame"));
    QVERIFY(video.contains("audio_mp3"));
    QVERIFY(video.contains("manual"));
    QVERIFY(!video.contains("image_png"));
    QVERIFY(!video.contains("audio_trim"));
    QVERIFY(!video.contains("audio_normalize"));

    // Single audio.
    const QStringList audio = idsFor({audioInfo()});
    QVERIFY(audio.contains("audio_mp3"));
    QVERIFY(audio.contains("audio_trim"));
    QVERIFY(audio.contains("audio_compress"));
    QVERIFY(audio.contains("audio_normalize"));
    QVERIFY(audio.contains("audio_speed"));
    QVERIFY(audio.contains("manual"));
    QVERIFY(!audio.contains("video_mp4"));
    QVERIFY(!audio.contains("image_png"));

    // Mixed video + audio: only shared audio conversions and manual.
    const QStringList mixedAV = idsFor({videoInfo(), audioInfo()});
    for (const QString& id : {"audio_mp3", "audio_wav", "audio_flac", "audio_ogg", "audio_m4a", "manual"})
        QVERIFY2(mixedAV.contains(id), qPrintable(id));
    for (const QString& id : {"video_mp4", "video_gif", "video_frame", "audio_trim", "audio_compress", "image_png"})
        QVERIFY2(!mixedAV.contains(id), qPrintable(id));

    // Mixed image + video: only manual.
    const QStringList mixedIV = idsFor({imageInfo(), videoInfo()});
    QCOMPARE(mixedIV, QStringList({"manual"}));

    // Unknown/unreadable file: only manual.
    MediaInfo unknown;
    unknown.path = "broken.mp4";
    unknown.ext = "mp4";
    unknown.kind = MediaKind::Unknown;
    QCOMPARE(idsFor({unknown}), QStringList({"manual"}));

    // Search: title/description/keywords, case-insensitive, only among applicable.
    const QStringList pngSearch = idsFor({imageInfo()}, "png");
    QVERIFY(pngSearch.contains("image_png"));
    QVERIFY(pngSearch.contains("manual") == false);
    QVERIFY(!pngSearch.contains("video_frame"));
    const QStringList pngUpper = idsFor({imageInfo()}, "PNG");
    QVERIFY(pngUpper.contains("image_png"));

    const QStringList compressSearch = idsFor({audioInfo()}, "сжать");
    QVERIFY(compressSearch.contains("audio_compress"));
    QVERIFY(!compressSearch.contains("audio_mp3"));
    QVERIFY(!compressSearch.contains("manual"));

    const QStringList mp3Search = idsFor({audioInfo()}, "mp3");
    QVERIFY(mp3Search.contains("audio_mp3"));
    QVERIFY(!mp3Search.contains("audio_wav"));
    QVERIFY(!mp3Search.contains("audio_speed"));

    const QStringList gifSearch = idsFor({videoInfo()}, "gif");
    QVERIFY(gifSearch.contains("video_gif"));
    QVERIFY(!gifSearch.contains("video_frame"));

    // Search by keywords not present in title/description.
    const Operation* mp3 = opById(catalog, "audio_mp3");
    QVERIFY(mp3);
    QVERIFY(mp3->keywords.contains("lame"));
    QVERIFY(idsFor({audioInfo()}, "lame").contains("audio_mp3"));

    // Query with only whitespace acts like no filter.
    QCOMPARE(idsFor({imageInfo()}, "   ").size(), image.size());
}

QTEST_GUILESS_MAIN(TestOperations)
#include "test_operations.moc"
