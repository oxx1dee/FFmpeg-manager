#include "ui/ProgressPanel.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

namespace ui {

namespace {

void repolish(QWidget* widget)
{
    if (!widget)
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

QString statusStateFor(int outcome)
{
    if (outcome == 0)
        return QStringLiteral("done");
    if (outcome == 1)
        return QStringLiteral("error");
    if (outcome == 2)
        return QStringLiteral("canceled");
    return QStringLiteral("pending");
}

} // namespace

ProgressPanel::ProgressPanel(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("progressPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(8);
    m_toggleButton = new QToolButton(this);
    m_toggleButton->setObjectName(QStringLiteral("progressToggle"));
    m_toggleButton->setText(QStringLiteral("Свернуть"));
    m_toggleButton->setToolTip(QStringLiteral("Свернуть панель прогресса"));
    m_toggleButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    connect(m_toggleButton, &QToolButton::clicked, this, [this]() { setCollapsed(!m_collapsed); });
    header->addWidget(m_toggleButton);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setObjectName(QStringLiteral("progressSummary"));
    header->addWidget(m_summaryLabel, 1);
    root->addLayout(header);

    m_body = new QWidget(this);
    auto* bodyLayout = new QVBoxLayout(m_body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(6);

    m_list = new QListWidget(m_body);
    m_list->setObjectName(QStringLiteral("progressList"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->setAcceptDrops(false);
    m_list->installEventFilter(this);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &ProgressPanel::updateButtons);
    connect(m_list, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem* item) { emitDetailsForIndex(m_list->row(item)); });
    m_list->setFixedHeight(42);
    bodyLayout->addWidget(m_list);

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);
    m_cancelCurrentButton = new QPushButton(QStringLiteral("Отменить"), m_body);
    m_cancelCurrentButton->setObjectName(QStringLiteral("progressCancelCurrentButton"));
    m_cancelCurrentButton->setToolTip(QStringLiteral("Отменить текущий файл (Esc)"));
    connect(m_cancelCurrentButton, &QPushButton::clicked, this, &ProgressPanel::cancelCurrentRequested);
    buttons->addWidget(m_cancelCurrentButton);

    m_cancelAllButton = new QPushButton(QStringLiteral("Отменить всё"), m_body);
    m_cancelAllButton->setObjectName(QStringLiteral("progressCancelAllButton"));
    m_cancelAllButton->setToolTip(QStringLiteral("Отменить весь пакет (Ctrl+Esc)"));
    connect(m_cancelAllButton, &QPushButton::clicked, this, &ProgressPanel::cancelAllRequested);
    buttons->addWidget(m_cancelAllButton);

    buttons->addStretch(1);
    m_openFolderButton = new QPushButton(QStringLiteral("Открыть папку"), m_body);
    m_openFolderButton->setObjectName(QStringLiteral("progressOpenFolderButton"));
    m_openFolderButton->setToolTip(QStringLiteral("Открыть папку первого готового результата (Ctrl+E)"));
    connect(m_openFolderButton, &QPushButton::clicked, this, &ProgressPanel::openFolderRequested);
    buttons->addWidget(m_openFolderButton);

    m_detailsButton = new QPushButton(QStringLiteral("Подробнее…"), m_body);
    m_detailsButton->setObjectName(QStringLiteral("progressDetailsButton"));
    m_detailsButton->setToolTip(QStringLiteral("Команда и вывод ffmpeg для выбранного файла с ошибкой"));
    connect(m_detailsButton, &QPushButton::clicked, this, [this]() { emitDetailsForIndex(m_list->currentRow()); });
    buttons->addWidget(m_detailsButton);
    bodyLayout->addLayout(buttons);
    root->addWidget(m_body);

    updateSummary();
    updateButtons();
}

void ProgressPanel::addRow(const QString& displayName, const QString& fullPath)
{
    auto* item = new QListWidgetItem();
    item->setSizeHint(QSize(0, 34));
    m_list->addItem(item);

    auto* rowWidget = new QWidget(m_list);
    rowWidget->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto* layout = new QHBoxLayout(rowWidget);
    layout->setContentsMargins(8, 2, 8, 2);
    layout->setSpacing(10);

    Row row;
    row.info.inputName = displayName;
    row.info.finalPath.clear();

    row.nameLabel = new QLabel(displayName, rowWidget);
    row.nameLabel->setObjectName(QStringLiteral("progressRowName"));
    row.nameLabel->setToolTip(QDir::toNativeSeparators(fullPath));
    row.nameLabel->setMinimumWidth(100);
    row.nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(row.nameLabel, 2);

    row.bar = new QProgressBar(rowWidget);
    row.bar->setObjectName(QStringLiteral("progressRowBar"));
    row.bar->setTextVisible(false);
    row.bar->setRange(0, 100);
    row.bar->setValue(0);
    row.bar->setProperty("state", QStringLiteral("pending"));
    row.bar->setFixedHeight(14);
    layout->addWidget(row.bar, 3);

    row.statusLabel = new QLabel(QStringLiteral("Ожидание"), rowWidget);
    row.statusLabel->setObjectName(QStringLiteral("progressRowStatus"));
    row.statusLabel->setProperty("state", QStringLiteral("pending"));
    row.statusLabel->setMinimumWidth(92);
    row.statusLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    layout->addWidget(row.statusLabel, 0);

    m_list->setItemWidget(item, rowWidget);
    m_rows.append(row);
}

void ProgressPanel::beginBatch(const QList<core::MediaInfo>& files)
{
    reset();
    m_running = true;
    m_anyStarted = false;
    setCollapsed(false);

    for (const core::MediaInfo& info : files) {
        const QFileInfo fileInfo(info.path);
        addRow(fileInfo.fileName(), info.path);
    }
    m_list->setFixedHeight(qBound(42, 38 * static_cast<int>(m_rows.size()) + 6, 150));
    m_list->clearSelection();
    m_list->setCurrentRow(-1);
    updateSummary();
    updateButtons();
}

void ProgressPanel::setJobStarted(int index, const QString& finalPath, const QString& commandLine)
{
    if (index < 0 || index >= m_rows.size())
        return;
    Row& row = m_rows[index];
    row.started = true;
    row.info.finalPath = finalPath;
    row.info.commandLine = commandLine;
    m_anyStarted = true;
    row.bar->setRange(0, 100);
    row.bar->setValue(0);
    row.bar->setProperty("state", QStringLiteral("running"));
    row.statusLabel->setText(QStringLiteral("Выполняется"));
    row.statusLabel->setProperty("state", QStringLiteral("running"));
    repolish(row.bar);
    repolish(row.statusLabel);
    updateButtons();
}

void ProgressPanel::setJobProgress(int index, int percent)
{
    if (index < 0 || index >= m_rows.size())
        return;
    Row& row = m_rows[index];
    if (percent < 0) {
        row.bar->setRange(0, 0);
        return;
    }
    if (row.bar->minimum() == 0 && row.bar->maximum() == 0)
        row.bar->setRange(0, 100);
    row.bar->setValue(qBound(0, percent, 100));
}

void ProgressPanel::setJobFinished(int index, int outcome, const QString& finalPath, const QString& errorText,
                                   const QString& commandLine, const QString& details)
{
    if (index < 0 || index >= m_rows.size())
        return;
    Row& row = m_rows[index];
    row.info.outcome = outcome;
    if (!finalPath.isEmpty())
        row.info.finalPath = finalPath;
    row.info.errorText = errorText;
    if (!commandLine.isEmpty())
        row.info.commandLine = commandLine;
    row.info.details = details;

    const QString state = statusStateFor(outcome);
    if (outcome == 0) {
        ++m_succeeded;
        if (m_firstSuccessPath.isEmpty() && !finalPath.isEmpty())
            m_firstSuccessPath = finalPath;
        row.bar->setRange(0, 100);
        row.bar->setValue(100);
        row.bar->setProperty("state", QStringLiteral("success"));
        row.statusLabel->setText(QStringLiteral("Готово"));
        row.statusLabel->setProperty("state", state);
    } else if (outcome == 1) {
        ++m_failed;
        if (row.bar->minimum() == 0 && row.bar->maximum() == 0)
            row.bar->setRange(0, 100);
        row.bar->setProperty("state", QStringLiteral("error"));
        row.statusLabel->setText(QStringLiteral("Ошибка"));
        row.statusLabel->setProperty("state", state);
    } else {
        ++m_canceled;
        row.bar->setRange(0, 100);
        row.bar->setValue(0);
        row.bar->setProperty("state", QStringLiteral("canceled"));
        row.statusLabel->setText(QStringLiteral("Отменено"));
        row.statusLabel->setProperty("state", state);
    }
    repolish(row.bar);
    repolish(row.statusLabel);
    updateSummary();
    updateButtons();
}

void ProgressPanel::setBatchFinished(int succeeded, int failed, int canceled)
{
    m_running = false;
    m_anyStarted = false;
    m_succeeded = succeeded;
    m_failed = failed;
    m_canceled = canceled;
    updateSummary();
    updateButtons();
}

void ProgressPanel::reset()
{
    m_resetting = true;
    m_list->clear();
    m_resetting = false;
    m_rows.clear();
    m_running = false;
    m_anyStarted = false;
    m_succeeded = 0;
    m_failed = 0;
    m_canceled = 0;
    m_firstSuccessPath.clear();
    m_list->setFixedHeight(42);
    updateSummary();
    updateButtons();
}

bool ProgressPanel::isCollapsed() const
{
    return m_collapsed;
}

void ProgressPanel::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    m_body->setVisible(!collapsed);
    m_toggleButton->setText(collapsed ? QStringLiteral("Развернуть") : QStringLiteral("Свернуть"));
    m_toggleButton->setToolTip(collapsed ? QStringLiteral("Развернуть панель прогресса")
                                         : QStringLiteral("Свернуть панель прогресса"));
    emit collapsedChanged(collapsed);
}

bool ProgressPanel::isRunning() const
{
    return m_running;
}

QString ProgressPanel::summaryText() const
{
    return m_summaryLabel->text();
}

QString ProgressPanel::firstSuccessfulFinalPath() const
{
    return m_firstSuccessPath;
}

int ProgressPanel::rowCount() const
{
    return static_cast<int>(m_rows.size());
}

ProgressRowInfo ProgressPanel::rowInfo(int index) const
{
    if (index < 0 || index >= m_rows.size())
        return {};
    return m_rows.at(index).info;
}

int ProgressPanel::selectedRow() const
{
    return m_list->currentRow();
}

void ProgressPanel::focusList()
{
    if (!m_collapsed && m_list->isVisible()) {
        m_list->setFocus(Qt::OtherFocusReason);
        if (m_rows.isEmpty())
            return;
        if (m_list->currentRow() < 0)
            m_list->setCurrentRow(0);
    } else {
        m_toggleButton->setFocus(Qt::OtherFocusReason);
    }
}

void ProgressPanel::updateSummary()
{
    m_summaryLabel->setText(QStringLiteral("Готово: %1 · Ошибок: %2 · Отменено: %3")
                                .arg(m_succeeded)
                                .arg(m_failed)
                                .arg(m_canceled));
}

bool ProgressPanel::selectedRowFailed() const
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_rows.size())
        return false;
    return m_rows.at(row).info.outcome == 1;
}

void ProgressPanel::updateButtons()
{
    if (m_resetting)
        return;
    m_cancelCurrentButton->setEnabled(m_running && m_anyStarted);
    m_cancelAllButton->setEnabled(m_running);
    m_openFolderButton->setEnabled(!m_firstSuccessPath.isEmpty());
    m_detailsButton->setEnabled(selectedRowFailed());
}

void ProgressPanel::emitDetailsForIndex(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    if (m_rows.at(index).info.outcome != 1)
        return;
    m_list->setCurrentRow(index);
    emit detailsRequested(index);
}

bool ProgressPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_list && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            emitDetailsForIndex(m_list->currentRow());
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace ui
