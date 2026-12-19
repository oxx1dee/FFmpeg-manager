#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

#include "core/AppSettings.h"
#include "core/FfmpegLocator.h"
#include "core/JobPlanner.h"
#include "core/MediaProbe.h"
#include "core/Operation.h"

class QDialog;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QScrollArea;
class QStackedWidget;

namespace platform {
class ShellIntegration;
}

namespace core {
class JobRunner;
}

namespace ui {

class ActionForm;
class ProgressPanel;
class SettingsDialog;

class MainWindow : public QWidget {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    bool addFiles(const QStringList& paths);
    QStringList filePaths() const;
    core::JobRunner* runner() const;
    const core::FfmpegInfo& ffmpegInfo() const;
    bool darkTheme() const;
    const core::AppSettings& settings() const;

signals:
    void batchFinished(int succeeded, int failed, int canceled);
    void filesChanged();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildUi();
    void updateHeader();
    void applyTheme(bool dark);
    void toggleTheme();
    void openSettingsDialog(bool focusFfmpeg = false);
    void applySettingsFromDialog(SettingsDialog* dialog);
    void reloadFfmpeg();
    void reprobeAndRefresh();
    void refreshFilesList();
    void refreshActionList();
    void updateActionsEmptyState();
    void focusActionsFilter();
    void showFilesMessage(const QString& text, bool error = true);
    void clearFilesMessage();
    void browseFiles();
    void loadPathFromEdit();
    void pasteFromClipboard();
    void removeSelectedFiles();
    void startNewTask();
    void resetTask();
    void closeActionForm();
    void openAction(int catalogIndex);
    void openSelectedAction();
    void backToActions();
    void moveActionSelection(int delta);
    void submitCurrentForm();
    void startBatch(const QList<core::PlannedJob>& jobs);
    void cancelCurrentJob();
    void cancelAllJobs();
    void openResultFolder();
    void showErrorDetails(int index);
    void showHelp();
    void setFileEditingEnabled(bool enabled);
    void disableChildDrops(QWidget* root);
    bool isTextInputFocused() const;
    bool samePath(const QString& left, const QString& right) const;

    void onJobStarted(int index, int total, const QString& inputName, const QString& finalPath,
                      const QString& commandLine);
    void onJobProgress(int index, int percent);
    void onJobFinished(int index, int outcome, const QString& finalPath, const QString& errorText,
                       const QString& commandLine, const QString& details);
    void onBatchFinished(int succeeded, int failed, int canceled);

    core::JobRunner* m_runner = nullptr;
    std::unique_ptr<platform::ShellIntegration> m_shell;
    core::AppSettings m_settings;
    bool m_darkTheme = true;
    core::FfmpegInfo m_ffmpeg;
    QList<core::Operation> m_catalog;
    QList<core::MediaInfo> m_files;
    QList<int> m_filteredCatalogIndices;
    int m_activeOperationIndex = -1;
    bool m_resetPending = false;
    bool m_reprobeAfterBatch = false;

    QLabel* m_ffmpegStatusLabel = nullptr;
    QPushButton* m_chooseFfmpegButton = nullptr;
    QPushButton* m_themeButton = nullptr;
    QPushButton* m_settingsButton = nullptr;
    QPushButton* m_helpButton = nullptr;

    QLineEdit* m_pathEdit = nullptr;
    QPushButton* m_browseFilesButton = nullptr;
    QPushButton* m_clearFilesButton = nullptr;
    QLabel* m_filesMessageLabel = nullptr;
    QListWidget* m_filesList = nullptr;

    QStackedWidget* m_stack = nullptr;
    QWidget* m_actionsPage = nullptr;
    QWidget* m_formPage = nullptr;
    QLineEdit* m_actionFilter = nullptr;
    QListWidget* m_actionList = nullptr;
    QLabel* m_actionsHintLabel = nullptr;
    QLabel* m_actionsEmptyLabel = nullptr;
    QScrollArea* m_formScroll = nullptr;
    ActionForm* m_actionForm = nullptr;
    ProgressPanel* m_progressPanel = nullptr;

    SettingsDialog* m_settingsDialog = nullptr;
    QDialog* m_helpDialog = nullptr;
};

} // namespace ui
