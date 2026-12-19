#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include "core/MediaProbe.h"

class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QToolButton;

namespace ui {

struct ProgressRowInfo {
    QString inputName;
    QString finalPath;
    QString commandLine;
    QString errorText;
    QString details;
    int outcome = -1; // -1 pending/running, 0 success, 1 failed, 2 canceled
};

class ProgressPanel : public QWidget {
    Q_OBJECT

public:
    explicit ProgressPanel(QWidget* parent = nullptr);

    void beginBatch(const QList<core::MediaInfo>& files);
    void setJobStarted(int index, const QString& finalPath, const QString& commandLine);
    void setJobProgress(int index, int percent);
    void setJobFinished(int index, int outcome, const QString& finalPath, const QString& errorText,
                        const QString& commandLine, const QString& details);
    void setBatchFinished(int succeeded, int failed, int canceled);
    void reset();

    bool isCollapsed() const;
    void setCollapsed(bool collapsed);
    bool isRunning() const;
    QString summaryText() const;
    QString firstSuccessfulFinalPath() const;
    int rowCount() const;
    ProgressRowInfo rowInfo(int index) const;
    int selectedRow() const;
    void focusList();

signals:
    void cancelCurrentRequested();
    void cancelAllRequested();
    void openFolderRequested();
    void detailsRequested(int index);
    void collapsedChanged(bool collapsed);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Row {
        ProgressRowInfo info;
        QLabel* nameLabel = nullptr;
        QProgressBar* bar = nullptr;
        QLabel* statusLabel = nullptr;
        bool started = false;
    };

    void addRow(const QString& displayName, const QString& fullPath);
    void updateSummary();
    void updateButtons();
    bool selectedRowFailed() const;
    void emitDetailsForIndex(int index);

    QToolButton* m_toggleButton = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QWidget* m_body = nullptr;
    QListWidget* m_list = nullptr;
    QPushButton* m_cancelCurrentButton = nullptr;
    QPushButton* m_cancelAllButton = nullptr;
    QPushButton* m_openFolderButton = nullptr;
    QPushButton* m_detailsButton = nullptr;

    QList<Row> m_rows;
    bool m_collapsed = false;
    bool m_running = false;
    bool m_anyStarted = false;
    bool m_resetting = false;
    int m_succeeded = 0;
    int m_failed = 0;
    int m_canceled = 0;
    QString m_firstSuccessPath;
};

} // namespace ui
