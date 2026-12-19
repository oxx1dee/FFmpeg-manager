#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "core/AppSettings.h"
#include "platform/ShellIntegration.h"

using namespace core;
using namespace platform;

class TestShell : public QObject {
    Q_OBJECT

private slots:
    void appSettingsRoundTrip();
    void appSettingsNormalizesInvalidTheme();
    void supportedExtensionsAndBackend();
    void enableCreatesRegistryEntries();
    void enableIsIdempotent();
    void enableRejectsEmptyExePath();
    void disableRemovesOnlyOwnEntries();
    void disableOnCleanStoreSucceeds();
};

void TestShell::appSettingsRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = QDir(dir.path()).filePath(QStringLiteral("settings.ini"));

    {
        QSettings store(file, QSettings::IniFormat);
        const AppSettings defaults = loadSettings(&store);
        QVERIFY(defaults.ffmpegPath.isEmpty());
        QCOMPARE(defaults.theme, QStringLiteral("dark"));
    }

    const QString ffmpeg = QStringLiteral("C:/Tools/ffmpeg/bin/ffmpeg.exe");
    {
        QSettings store(file, QSettings::IniFormat);
        AppSettings settings;
        settings.ffmpegPath = ffmpeg;
        settings.theme = QStringLiteral("light");
        saveSettings(settings, &store);
    }

    {
        QSettings reread(file, QSettings::IniFormat);
        const AppSettings loaded = loadSettings(&reread);
        QCOMPARE(loaded.ffmpegPath, ffmpeg);
        QCOMPARE(loaded.theme, QStringLiteral("light"));
    }
}

void TestShell::appSettingsNormalizesInvalidTheme()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = QDir(dir.path()).filePath(QStringLiteral("settings.ini"));
    {
        QSettings store(file, QSettings::IniFormat);
        store.setValue(QStringLiteral("theme"), QStringLiteral("neon"));
        store.setValue(QStringLiteral("ffmpegPath"), QStringLiteral("  C:/ffmpeg.exe  "));
        store.sync();

        const AppSettings loaded = loadSettings(&store);
        QCOMPARE(loaded.theme, QStringLiteral("dark"));
        QCOMPARE(loaded.ffmpegPath, QStringLiteral("C:/ffmpeg.exe"));
    }
}

void TestShell::supportedExtensionsAndBackend()
{
    const QStringList exts = supportedShellExtensions();
    QVERIFY(exts.size() >= 30);
    QSet<QString> seen;
    for (const QString& ext : exts) {
        QVERIFY2(ext.startsWith(QLatin1Char('.')), qPrintable(ext));
        QVERIFY2(ext == ext.toLower(), qPrintable(ext));
        QVERIFY2(ext.size() >= 2, qPrintable(ext));
        QVERIFY2(!seen.contains(ext), qPrintable(ext));
        seen.insert(ext);
    }
    for (const QString& required : {QStringLiteral(".jpg"), QStringLiteral(".png"), QStringLiteral(".gif"),
                                    QStringLiteral(".mp4"), QStringLiteral(".mkv"), QStringLiteral(".mp3"),
                                    QStringLiteral(".wav"), QStringLiteral(".flac"), QStringLiteral(".m4a")})
        QVERIFY2(seen.contains(required), qPrintable(required));

    const std::unique_ptr<ShellIntegration> integration = createShellIntegration();
    QVERIFY(integration != nullptr);
    QVERIFY(!integration->backendName().isEmpty());
#ifdef Q_OS_WIN
    QVERIFY(integration->isSupported());
    QCOMPARE(integration->backendName(), QStringLiteral("windows-registry"));
    QVERIFY(!integration->isEnabled(QStringLiteral("C:/definitely/not/ffmpeg-manager.exe")));
#else
    QVERIFY(!integration->isSupported());
#endif
}

void TestShell::enableCreatesRegistryEntries()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = QDir(dir.path()).filePath(QStringLiteral("shell.ini"));
    QSettings store(file, QSettings::IniFormat);
    ShellRegistry registry(store);
    const QString exe = QStringLiteral("C:/Program Files/FFmpeg Manager/ffmpeg-manager.exe");
    const QString normalizedExe = ShellRegistry::normalizedExePath(exe);

    QVERIFY(!registry.isEnabled(exe));
    QString error = QStringLiteral("stale");
    QVERIFY2(registry.enable(exe, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(registry.isEnabled(exe));
    QVERIFY(!registry.isEnabled(QStringLiteral("C:/Other/ffmpeg-manager.exe")));

    for (const QString& ext : supportedShellExtensions()) {
        const QString base = ext + QStringLiteral("/shell/FFmpegManager");
        QCOMPARE(store.value(base + QStringLiteral("/Default")).toString(),
                 QStringLiteral("Открыть в FFmpeg Manager"));
        QCOMPARE(store.value(base + QStringLiteral("/Icon")).toString(), normalizedExe);
        QCOMPARE(store.value(base + QStringLiteral("/MultiSelectModel")).toString(), QStringLiteral("Document"));
        QCOMPARE(store.value(base + QStringLiteral("/command/Default")).toString(),
                 QStringLiteral("\"%1\" \"%2\"").arg(normalizedExe, QStringLiteral("%1")));
    }

    // Persisted to disk: a fresh QSettings sees the same entries.
    QSettings reread(file, QSettings::IniFormat);
    for (const QString& ext : {QStringLiteral(".jpg"), QStringLiteral(".mp4"), QStringLiteral(".mp3")}) {
        const QString base = ext + QStringLiteral("/shell/FFmpegManager");
        QCOMPARE(reread.value(base + QStringLiteral("/Default")).toString(),
                 QStringLiteral("Открыть в FFmpeg Manager"));
        QCOMPARE(reread.value(base + QStringLiteral("/command/Default")).toString(),
                 QStringLiteral("\"%1\" \"%2\"").arg(normalizedExe, QStringLiteral("%1")));
    }
}

void TestShell::enableIsIdempotent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = QDir(dir.path()).filePath(QStringLiteral("shell.ini"));
    QSettings store(file, QSettings::IniFormat);
    ShellRegistry registry(store);
    const QString exe = QStringLiteral("C:/Apps/ffmpeg-manager.exe");

    QString error;
    QVERIFY2(registry.enable(exe, &error), qPrintable(error));
    const QStringList keysAfterFirst = store.allKeys();
    QVERIFY(!keysAfterFirst.isEmpty());
    QVERIFY2(registry.enable(exe, &error), qPrintable(error));
    QCOMPARE(store.allKeys(), keysAfterFirst);
    QVERIFY(registry.isEnabled(exe));

    // Re-enabling with a new path updates the command and icon.
    const QString moved = QStringLiteral("D:/Tools/ffmpeg-manager.exe");
    QVERIFY2(registry.enable(moved, &error), qPrintable(error));
    QVERIFY(registry.isEnabled(moved));
    QVERIFY(!registry.isEnabled(exe));
    QCOMPARE(store.allKeys(), keysAfterFirst);
    QCOMPARE(store.value(QStringLiteral(".jpg/shell/FFmpegManager/Icon")).toString(),
             ShellRegistry::normalizedExePath(moved));
}

void TestShell::enableRejectsEmptyExePath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings store(QDir(dir.path()).filePath(QStringLiteral("shell.ini")), QSettings::IniFormat);
    ShellRegistry registry(store);
    QString error;
    QVERIFY(!registry.enable(QStringLiteral("   "), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(store.allKeys().isEmpty());
    QVERIFY(!registry.isEnabled(QString()));
}

void TestShell::disableRemovesOnlyOwnEntries()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = QDir(dir.path()).filePath(QStringLiteral("shell.ini"));
    QSettings store(file, QSettings::IniFormat);
    const QString exe = QStringLiteral("C:/Apps/ffmpeg-manager.exe");

    // Foreign entries in .jpg/shell and an unrelated value on the .jpg key must survive.
    store.setValue(QStringLiteral(".jpg/shell/OtherApp/Default"), QStringLiteral("Other"));
    store.setValue(QStringLiteral(".jpg/shell/OtherApp/command/Default"), QStringLiteral("other.exe \"%1\""));
    store.setValue(QStringLiteral(".jpg/SomeValue"), QStringLiteral("keep"));
    store.sync();

    ShellRegistry registry(store);
    QString error;
    QVERIFY2(registry.enable(exe, &error), qPrintable(error));
    QVERIFY(registry.isEnabled(exe));
    QVERIFY2(registry.disable(&error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(!registry.isEnabled(exe));
    store.sync();

    QSettings reread(file, QSettings::IniFormat);
    const QStringList keys = reread.allKeys();
    for (const QString& key : keys) {
        QVERIFY2(!key.contains(QStringLiteral("FFmpegManager")), qPrintable(key));
    }
    QVERIFY(keys.contains(QStringLiteral(".jpg/shell/OtherApp/Default")));
    QVERIFY(keys.contains(QStringLiteral(".jpg/shell/OtherApp/command/Default")));
    QVERIFY(keys.contains(QStringLiteral(".jpg/SomeValue")));

    // Extensions that had only our entries are cleaned up completely (including empty parents).
    for (const QString& key : keys) {
        for (const QString& ext : supportedShellExtensions()) {
            if (ext == QStringLiteral(".jpg"))
                continue;
            QVERIFY2(!key.startsWith(ext + QLatin1Char('/')), qPrintable(key));
        }
    }
}

void TestShell::disableOnCleanStoreSucceeds()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings store(QDir(dir.path()).filePath(QStringLiteral("shell.ini")), QSettings::IniFormat);
    ShellRegistry registry(store);
    QString error = QStringLiteral("stale");
    QVERIFY2(registry.disable(&error), qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(store.allKeys().isEmpty());
    QVERIFY2(registry.disable(&error), qPrintable(error));
}

QTEST_GUILESS_MAIN(TestShell)
#include "test_shell.moc"
