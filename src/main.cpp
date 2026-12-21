#include "app/AppController.h"
#include "app/SingleInstance.h"
#include "platform/ShellIntegration.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QTextStream>
#include <QUrl>

namespace {

QString cleanArgument(QString path)
{
    path = path.trimmed();
    if (path.size() >= 2 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"')))
        path = path.mid(1, path.size() - 2).trimmed();
    if (path.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QUrl url(path);
        if (url.isLocalFile())
            path = url.toLocalFile();
    }
    return path;
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("FFmpegManager"));
    QCoreApplication::setApplicationName(QStringLiteral("FFmpegManager"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.3.1"));
    Q_INIT_RESOURCE(resources);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/logo.ico")));

    const QStringList arguments = QCoreApplication::arguments();
    bool installShell = false;
    bool uninstallShell = false;
    QStringList positional;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString& arg = arguments.at(i);
        if (arg == QStringLiteral("--install-shell")) {
            installShell = true;
        } else if (arg == QStringLiteral("--uninstall-shell")) {
            uninstallShell = true;
        } else if (arg.startsWith(QLatin1Char('-'))) {
            continue;
        } else {
            positional.append(arg);
        }
    }

    if (installShell || uninstallShell) {
        auto shell = platform::createShellIntegration();
        if (!shell || !shell->isSupported()) {
            QTextStream(stderr) << "FFmpeg Manager: context menu integration is not supported on this system.\n";
            return 1;
        }
        QString error;
        const QString exePath = QCoreApplication::applicationFilePath();
        const bool ok = installShell ? shell->enable(exePath, &error) : shell->disable(&error);
        if (!ok) {
            QTextStream(stderr) << "FFmpeg Manager: " << error << '\n';
            return 1;
        }
        return 0;
    }

    QStringList initialFiles;
    for (const QString& raw : positional) {
        QString path = cleanArgument(raw);
        if (path.isEmpty())
            continue;
        const QString absolute = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
        if (!absolute.isEmpty())
            initialFiles.append(absolute);
    }

    app::SingleInstance instance;
    if (instance.sendToExisting(initialFiles))
        return 0;

    QString listenError;
    if (!instance.listen(&listenError)) {
        QMessageBox::warning(nullptr, QStringLiteral("FFmpeg Manager"),
                             QStringLiteral("Не удалось включить режим одного экземпляра: %1").arg(listenError));
    }

    app::AppController controller;
    QObject::connect(&instance, &app::SingleInstance::filesReceived, &controller,
                     &app::AppController::openFiles);
    QObject::connect(&instance, &app::SingleInstance::activateRequested, &controller,
                     &app::AppController::showWindow);
    controller.loadInitialFiles(initialFiles);
    return app.exec();
}
