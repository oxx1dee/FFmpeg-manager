#include "platform/ShellIntegration.h"

#ifdef Q_OS_WIN

namespace platform {

namespace {

const QString kExplorerRoot = QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes\\SystemFileAssociations");

class WindowsShellIntegration final : public ShellIntegration {
public:
    WindowsShellIntegration() : m_settings(kExplorerRoot, QSettings::NativeFormat) {}

    bool isSupported() const override { return true; }

    bool isEnabled(const QString& exePath) const override
    {
        ShellRegistry registry(m_settings);
        return registry.isEnabled(exePath);
    }

    bool enable(const QString& exePath, QString* error = nullptr) override
    {
        ShellRegistry registry(m_settings);
        return registry.enable(exePath, error);
    }

    bool disable(QString* error = nullptr) override
    {
        ShellRegistry registry(m_settings);
        return registry.disable(error);
    }

    QString backendName() const override { return QStringLiteral("windows-registry"); }

private:
    mutable QSettings m_settings;
};

} // namespace

std::unique_ptr<ShellIntegration> createWindowsShellIntegration()
{
    return std::make_unique<WindowsShellIntegration>();
}

} // namespace platform

#endif // Q_OS_WIN
