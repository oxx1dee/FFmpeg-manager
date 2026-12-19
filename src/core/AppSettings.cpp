#include "core/AppSettings.h"

#include <QSettings>

#include <memory>

namespace core {

namespace {

std::unique_ptr<QSettings> defaultStore()
{
    return std::make_unique<QSettings>(QStringLiteral("FFmpegManager"), QStringLiteral("FFmpegManager"));
}

} // namespace

AppSettings loadSettings(QSettings* store)
{
    std::unique_ptr<QSettings> owned;
    if (!store) {
        owned = defaultStore();
        store = owned.get();
    }

    AppSettings settings;
    settings.ffmpegPath = store->value(QStringLiteral("ffmpegPath")).toString().trimmed();
    const QString theme = store->value(QStringLiteral("theme"), QStringLiteral("dark")).toString().trimmed().toLower();
    settings.theme = theme == QStringLiteral("light") ? QStringLiteral("light") : QStringLiteral("dark");
    return settings;
}

void saveSettings(const AppSettings& settings, QSettings* store)
{
    std::unique_ptr<QSettings> owned;
    if (!store) {
        owned = defaultStore();
        store = owned.get();
    }

    store->setValue(QStringLiteral("ffmpegPath"), settings.ffmpegPath.trimmed());
    store->setValue(QStringLiteral("theme"),
                    settings.theme == QStringLiteral("light") ? QStringLiteral("light") : QStringLiteral("dark"));
    store->sync();
}

} // namespace core
