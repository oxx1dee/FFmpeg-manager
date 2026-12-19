#pragma once

#include <QList>
#include <QString>
#include <QVariantMap>
#include <QWidget>

#include "core/MediaProbe.h"
#include "core/Operation.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QVBoxLayout;

namespace ui {

class ActionForm : public QWidget {
    Q_OBJECT

public:
    explicit ActionForm(QWidget* parent = nullptr);

    void setOperation(const core::Operation& operation, const QList<core::MediaInfo>& files,
                      const QString& ffmpegPath);
    QVariantMap values() const;
    bool validate(QString* error = nullptr) const;

    QString outputDirOverride() const;
    void setOutputDirOverride(const QString& dir);
    QString customName() const;
    bool isSingleFile() const;
    QString statusText() const;

    void setBusy(bool busy);
    void setStatus(const QString& text, bool error = false);
    void clearStatus();
    void focusFirstField();

signals:
    void valuesChanged();
    void commandPreviewChanged(const QString& command);
    void outputDirChanged(const QString& dir);
    void backRequested();
    void submitRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct FieldEntry {
        core::FieldSpec spec;
        QWidget* container = nullptr;
        QLineEdit* lineEdit = nullptr;
        QPlainTextEdit* textEdit = nullptr;
        QComboBox* combo = nullptr;
        QCheckBox* check = nullptr;
    };

    void rebuildFields();
    void applyBusyState();
    void onFieldEdited();
    void browseForOutputDir();
    void resetOutputDir();
    void browseSecondFile(const QString& label, QLineEdit* target);
    void updateOutputSummary();
    void updateOutputDirElide();
    void updateResultNameRow();
    void updatePreview();
    QString autoResultName() const;
    QString previewCommandText() const;

    core::Operation m_operation;
    QList<core::MediaInfo> m_files;
    QString m_ffmpegPath;
    QString m_outputDir;
    QString m_outputDirText;
    QList<FieldEntry> m_entries;
    bool m_busy = false;
    bool m_statusIsError = false;

    QVBoxLayout* m_rootLayout = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_descriptionLabel = nullptr;
    QVBoxLayout* m_fieldsSlot = nullptr;
    QLabel* m_outputDirValue = nullptr;
    QPushButton* m_outputBrowseButton = nullptr;
    QPushButton* m_outputResetButton = nullptr;
    QLabel* m_resultNameLabel = nullptr;
    QLineEdit* m_resultNameEdit = nullptr;
    QLabel* m_batchNamesHint = nullptr;
    QLabel* m_previewLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_backButton = nullptr;
    QPushButton* m_submitButton = nullptr;
};

} // namespace ui
