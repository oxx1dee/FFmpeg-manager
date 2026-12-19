#pragma once

#include <QString>

class QSettings;

namespace core {

struct AppSettings {
    QString ffmpegPath;
    QString theme = QStringLiteral("dark");
};

AppSettings loadSettings(QSettings* store = nullptr);
void saveSettings(const AppSettings& settings, QSettings* store = nullptr);

} // namespace core
