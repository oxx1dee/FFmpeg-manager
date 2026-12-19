#pragma once

#include <QDialog>
#include <QString>

#include "core/AppSettings.h"
#include "platform/ShellIntegration.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace ui {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const core::AppSettings& settings, platform::ShellIntegration* shell,
                            QWidget* parent = nullptr);

    core::AppSettings settings() const;
    void focusFfmpegPath();

public slots:
    void accept() override;

private:
    void browseFfmpeg();
    void verifyFfmpeg();
    void setCheckResult(const QString& text, bool error);
    void showError(const QString& text);
    QString expectedTypedFfmpegPath(const QString& typed) const;

    platform::ShellIntegration* m_shell = nullptr;
    QString m_exePath;
    bool m_shellWasEnabled = false;

    QLineEdit* m_ffmpegPathEdit = nullptr;
    QPushButton* m_browseButton = nullptr;
    QPushButton* m_checkButton = nullptr;
    QLabel* m_checkLabel = nullptr;
    QComboBox* m_themeCombo = nullptr;
    QCheckBox* m_shellCheck = nullptr;
    QLabel* m_errorLabel = nullptr;
    QPushButton* m_saveButton = nullptr;
    QPushButton* m_cancelButton = nullptr;
};

} // namespace ui
