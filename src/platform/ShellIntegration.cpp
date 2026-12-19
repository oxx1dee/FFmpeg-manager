#include "platform/ShellIntegration.h"

#include <QDir>
#include <QFileInfo>

#ifdef Q_OS_WIN
namespace platform {
std::unique_ptr<ShellIntegration> createWindowsShellIntegration();
}
#endif

namespace platform {

namespace {

class UnsupportedShellIntegration final : public ShellIntegration {
public:
    bool isSupported() const override { return false; }
    bool isEnabled(const QString& exePath) const override
    {
        Q_UNUSED(exePath);
        return false;
    }
    bool enable(const QString& exePath, QString* error = nullptr) override
    {
        Q_UNUSED(exePath);
        if (error)
            *error = QStringLiteral("Контекстное меню проводника доступно только в Windows.");
        return false;
    }
    bool disable(QString* error = nullptr) override
    {
        if (error)
            *error = QStringLiteral("Контекстное меню проводника доступно только в Windows.");
        return false;
    }
    QString backendName() const override { return QStringLiteral("unsupported"); }
};

bool isGroupEmpty(QSettings& settings, const QString& path)
{
    settings.beginGroup(path);
    const bool empty = settings.childKeys().isEmpty() && settings.childGroups().isEmpty();
    settings.endGroup();
    return empty;
}

QString commandText(const QString& exe)
{
    return QStringLiteral("\"%1\" \"%2\"").arg(exe, QStringLiteral("%1"));
}

} // namespace

QStringList supportedShellExtensions()
{
    return {
        // Images
        QStringLiteral(".jpg"),  QStringLiteral(".jpeg"), QStringLiteral(".png"),  QStringLiteral(".webp"),
        QStringLiteral(".bmp"),  QStringLiteral(".tif"),  QStringLiteral(".tiff"), QStringLiteral(".ico"),
        QStringLiteral(".gif"),  QStringLiteral(".avif"), QStringLiteral(".jfif"),
        // Video
        QStringLiteral(".mp4"),  QStringLiteral(".mkv"),  QStringLiteral(".mov"),  QStringLiteral(".avi"),
        QStringLiteral(".webm"), QStringLiteral(".m4v"),  QStringLiteral(".wmv"),  QStringLiteral(".flv"),
        QStringLiteral(".ts"),   QStringLiteral(".mts"),  QStringLiteral(".m2ts"), QStringLiteral(".mpg"),
        QStringLiteral(".mpeg"), QStringLiteral(".3gp"),  QStringLiteral(".ogv"),
        // Audio
        QStringLiteral(".mp3"),  QStringLiteral(".wav"),  QStringLiteral(".flac"), QStringLiteral(".ogg"),
        QStringLiteral(".oga"),  QStringLiteral(".opus"), QStringLiteral(".m4a"),  QStringLiteral(".aac"),
        QStringLiteral(".wma"),  QStringLiteral(".aiff"), QStringLiteral(".aif"),  QStringLiteral(".ac3"),
        QStringLiteral(".mka"),
    };
}

QString ShellRegistry::menuTitle()
{
    return QStringLiteral("Открыть в FFmpeg Manager");
}

QString ShellRegistry::normalizedExePath(const QString& exePath)
{
    const QString trimmed = exePath.trimmed();
    if (trimmed.isEmpty())
        return {};
    return QDir::toNativeSeparators(QFileInfo(trimmed).absoluteFilePath());
}

QString ShellRegistry::commandFor(const QString& exePath)
{
    const QString exe = normalizedExePath(exePath);
    return exe.isEmpty() ? QString() : commandText(exe);
}

ShellRegistry::ShellRegistry(QSettings& settings) : m_settings(settings) {}

bool ShellRegistry::isEnabled(const QString& exePath) const
{
    const QString exe = normalizedExePath(exePath);
    if (exe.isEmpty())
        return false;
    m_settings.sync();
    const QString command = commandText(exe);
    const QStringList extensions = supportedShellExtensions();
    for (const QString& ext : extensions) {
        const QString base = ext + QStringLiteral("/shell/FFmpegManager");
        if (m_settings.value(base + QStringLiteral("/Default")).toString() != menuTitle())
            return false;
        const QString icon = QDir::toNativeSeparators(m_settings.value(base + QStringLiteral("/Icon")).toString());
        if (QString::compare(icon, exe, Qt::CaseInsensitive) != 0)
            return false;
        if (m_settings.value(base + QStringLiteral("/MultiSelectModel")).toString() != QStringLiteral("Document"))
            return false;
        const QString storedCommand = m_settings.value(base + QStringLiteral("/command/Default")).toString();
        if (QString::compare(storedCommand, command, Qt::CaseInsensitive) != 0)
            return false;
    }
    return !extensions.isEmpty();
}

bool ShellRegistry::enable(const QString& exePath, QString* error)
{
    const QString exe = normalizedExePath(exePath);
    if (exe.isEmpty()) {
        if (error)
            *error = QStringLiteral("Не указан путь к программе.");
        return false;
    }

    const QString command = commandText(exe);
    const QStringList extensions = supportedShellExtensions();
    for (const QString& ext : extensions) {
        const QString base = ext + QStringLiteral("/shell/FFmpegManager");
        m_settings.setValue(base + QStringLiteral("/Default"), menuTitle());
        m_settings.setValue(base + QStringLiteral("/Icon"), exe);
        m_settings.setValue(base + QStringLiteral("/MultiSelectModel"), QStringLiteral("Document"));
        m_settings.setValue(base + QStringLiteral("/command/Default"), command);
    }
    m_settings.sync();
    if (m_settings.status() != QSettings::NoError) {
        if (error)
            *error = QStringLiteral("Не удалось записать пункт контекстного меню в реестр.");
        return false;
    }
    if (error)
        error->clear();
    return true;
}

bool ShellRegistry::disable(QString* error)
{
    const QStringList extensions = supportedShellExtensions();
    for (const QString& ext : extensions) {
        m_settings.remove(ext + QStringLiteral("/shell/FFmpegManager"));
        const QString shell = ext + QStringLiteral("/shell");
        if (isGroupEmpty(m_settings, shell))
            m_settings.remove(shell);
        if (isGroupEmpty(m_settings, ext))
            m_settings.remove(ext);
    }
    m_settings.sync();
    if (m_settings.status() != QSettings::NoError) {
        if (error)
            *error = QStringLiteral("Не удалось удалить пункт контекстного меню из реестра.");
        return false;
    }
    if (error)
        error->clear();
    return true;
}

std::unique_ptr<ShellIntegration> createShellIntegration()
{
#ifdef Q_OS_WIN
    return createWindowsShellIntegration();
#else
    return std::make_unique<UnsupportedShellIntegration>();
#endif
}

} // namespace platform
