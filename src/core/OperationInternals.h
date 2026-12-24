#pragma once

#include "Operation.h"

namespace core::detail {

inline QStringList rotateImageModes()
{
    return {QStringLiteral("90° по часовой"), QStringLiteral("90° против часовой"), QStringLiteral("180°"),
            QStringLiteral("Отразить по горизонтали"), QStringLiteral("Отразить по вертикали")};
}

inline QStringList rotateVideoModes()
{
    return {QStringLiteral("90° по часовой"), QStringLiteral("90° против часовой"), QStringLiteral("180°")};
}

inline QStringList transcodePresets()
{
    return {QStringLiteral("ultrafast"), QStringLiteral("veryfast"), QStringLiteral("faster"), QStringLiteral("fast"),
            QStringLiteral("medium"),    QStringLiteral("slow")};
}

inline QString paletteFull()
{
    return QStringLiteral("palettegen + paletteuse");
}

inline QString paletteDiff()
{
    return QStringLiteral("paletteuse (stats_mode=diff)");
}

inline QStringList gifPalettes()
{
    return {paletteFull(), paletteDiff()};
}

inline QStringList mp3Bitrates()
{
    return {QStringLiteral("128k"), QStringLiteral("192k"), QStringLiteral("256k"), QStringLiteral("320k")};
}

inline QStringList compressBitrates()
{
    return {QStringLiteral("64k"), QStringLiteral("96k"), QStringLiteral("128k"), QStringLiteral("192k")};
}

inline QStringList upscaleFactors()
{
    return {QStringLiteral("×2"), QStringLiteral("×3"), QStringLiteral("×4"), QStringLiteral("×8"),
            QStringLiteral("×16")};
}

inline QStringList upscaleBackends()
{
    return {QStringLiteral("Стандартный (Lanczos)"), QStringLiteral("libplacebo (GPU, Vulkan)")};
}

bool parseManualArgs(const QString& text, QStringList* tokens, QString* error);
QString formatNumber(double value);
QString formatSeconds(double value);

// ---- resolve ----
ResolveResult resolveImageConversion(const ResolveContext& ctx, const QString& ext, const QString& suffix);
ResolveResult resolveImageSameExt(const ResolveContext& ctx, bool requireSize, const QString& suffix);
ResolveResult resolveCrop(const ResolveContext& ctx);
ResolveResult resolveImageRotate(const ResolveContext& ctx);
ResolveResult resolveVideoMp4(const ResolveContext& ctx);
ResolveResult resolveVideoWebm(const ResolveContext& ctx);
ResolveResult resolveRemux(const ResolveContext& ctx);
ResolveResult resolveVideoTrim(const ResolveContext& ctx);
ResolveResult resolveVideoResize(const ResolveContext& ctx);
ResolveResult resolveImageUpscale(const ResolveContext& ctx);
ResolveResult resolveVideoUpscale(const ResolveContext& ctx);
ResolveResult resolveVideoFps(const ResolveContext& ctx);
ResolveResult resolveVideoRotate(const ResolveContext& ctx);
ResolveResult resolveVideoMute(const ResolveContext& ctx);
ResolveResult resolveVideoGif(const ResolveContext& ctx);
ResolveResult resolveVideoFrame(const ResolveContext& ctx);
ResolveResult resolveConcat(const ResolveContext& ctx);
ResolveResult resolveReplaceAudio(const ResolveContext& ctx);
ResolveResult resolveVideoSpeed(const ResolveContext& ctx);
ResolveResult resolveAudioMp3(const ResolveContext& ctx);
ResolveResult resolveAudioConvert(const ResolveContext& ctx, const QString& ext, const QString& suffix);
ResolveResult resolveAudioTrim(const ResolveContext& ctx);
ResolveResult resolveAudioCompress(const ResolveContext& ctx);
ResolveResult resolveAudioNormalize(const ResolveContext& ctx);
ResolveResult resolveAudioSpeed(const ResolveContext& ctx);
ResolveResult resolveManual(const ResolveContext& ctx);

// ---- build ----
QStringList buildImageArgs(const BuildContext& ctx, const QString& outExt);
QStringList buildImageResizeArgs(const BuildContext& ctx);
QStringList buildImageCropArgs(const BuildContext& ctx);
QStringList buildImageRotateArgs(const BuildContext& ctx);
QStringList buildVideoMp4Args(const BuildContext& ctx);
QStringList buildVideoWebmArgs(const BuildContext& ctx);
QStringList buildRemuxArgs(const BuildContext& ctx);
QStringList buildVideoTrimArgs(const BuildContext& ctx);
QStringList buildVideoResizeArgs(const BuildContext& ctx);
QStringList buildImageUpscaleArgs(const BuildContext& ctx);
QStringList buildVideoUpscaleArgs(const BuildContext& ctx);
QStringList buildVideoFpsArgs(const BuildContext& ctx);
QStringList buildVideoRotateArgs(const BuildContext& ctx);
QStringList buildVideoMuteArgs(const BuildContext& ctx);
QStringList buildVideoGifArgs(const BuildContext& ctx);
QStringList buildVideoFrameArgs(const BuildContext& ctx);
QStringList buildConcatArgs(const BuildContext& ctx);
QStringList buildReplaceAudioArgs(const BuildContext& ctx);
QStringList buildVideoSpeedArgs(const BuildContext& ctx);
QStringList buildAudioMp3Args(const BuildContext& ctx);
QStringList buildAudioWavArgs(const BuildContext& ctx);
QStringList buildAudioFlacArgs(const BuildContext& ctx);
QStringList buildAudioOggArgs(const BuildContext& ctx);
QStringList buildAudioAacArgs(const BuildContext& ctx);
QStringList buildAudioTrimArgs(const BuildContext& ctx);
QStringList buildAudioCompressArgs(const BuildContext& ctx);
QStringList buildAudioNormalizeArgs(const BuildContext& ctx);
QStringList buildAudioSpeedArgs(const BuildContext& ctx);

} // namespace core::detail
