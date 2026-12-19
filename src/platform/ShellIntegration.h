#pragma once

#include <QSettings>
#include <QString>
#include <QStringList>

#include <memory>

namespace platform {

QStringList supportedShellExtensions();

class ShellIntegration {
public:
    virtual ~ShellIntegration() = default;
    virtual bool isSupported() const = 0;
    virtual bool isEnabled(const QString& exePath) const = 0;
    virtual bool enable(const QString& exePath, QString* error = nullptr) = 0;
    virtual bool disable(QString* error = nullptr) = 0;
    virtual QString backendName() const = 0;
};

class ShellRegistry {
public:
    explicit ShellRegistry(QSettings& settings);

    bool isEnabled(const QString& exePath) const;
    bool enable(const QString& exePath, QString* error = nullptr);
    bool disable(QString* error = nullptr);

    static QString menuTitle();
    static QString normalizedExePath(const QString& exePath);
    static QString commandFor(const QString& exePath);

private:
    QSettings& m_settings;
};

std::unique_ptr<ShellIntegration> createShellIntegration();

} // namespace platform
