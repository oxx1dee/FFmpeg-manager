#include "ui/MainWindow.h"

#include "core/JobRunner.h"
#include "platform/ShellIntegration.h"
#include "ui/ActionForm.h"
#include "ui/ProgressPanel.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

static void initAppResources()
{
    Q_INIT_RESOURCE(resources);
}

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

QString formatSize(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 Б").arg(bytes);
    const double kb = static_cast<double>(bytes) / 1024.0;
    if (kb < 1024.0) {
        QString text = QString::number(kb, 'f', 1);
        text.replace(QLatin1Char('.'), QLatin1Char(','));
        return text + QStringLiteral(" КБ");
    }
    const double mb = kb / 1024.0;
    if (mb < 1024.0) {
        QString text = QString::number(mb, 'f', 1);
        text.replace(QLatin1Char('.'), QLatin1Char(','));
        return text + QStringLiteral(" МБ");
    }
    const double gb = mb / 1024.0;
    QString text = QString::number(gb, 'f', 2);
    text.replace(QLatin1Char('.'), QLatin1Char(','));
    return text + QStringLiteral(" ГБ");
}

QString cleanUserPath(QString path)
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

MainWindow::MainWindow(QWidget* parent) : QWidget(parent)
{
    initAppResources();
    setObjectName(QStringLiteral("mainRoot"));
    setWindowTitle(QStringLiteral("FFmpeg Manager 0.3.1"));
    setWindowIcon(QIcon(QStringLiteral(":/logo.ico")));
    setAcceptDrops(true);
    setMinimumSize(720, 560);
    resize(940, 730);

    m_settings = core::loadSettings();
    applyTheme(m_settings.theme != QStringLiteral("light"));

    m_shell = platform::createShellIntegration();
    m_runner = new core::JobRunner(this);
    m_catalog = core::operationCatalog();

    buildUi();

    connect(m_runner, &core::JobRunner::jobStarted, this, &MainWindow::onJobStarted);
    connect(m_runner, &core::JobRunner::jobProgress, this, &MainWindow::onJobProgress);
    connect(m_runner, &core::JobRunner::jobFinished, this, &MainWindow::onJobFinished);
    connect(m_runner, &core::JobRunner::batchFinished, this, &MainWindow::onBatchFinished);

    m_ffmpeg = core::locateFfmpeg(m_settings.ffmpegPath);
    updateHeader();
    refreshActionList();
    m_stack->setCurrentWidget(m_actionsPage);
    m_pathEdit->setFocus(Qt::OtherFocusReason);
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(8);

    // Header
    auto* header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(8);

    auto* titleLabel = new QLabel(QStringLiteral("FFmpeg Manager"), this);
    titleLabel->setObjectName(QStringLiteral("appTitle"));
    header->addWidget(titleLabel);

    m_ffmpegStatusLabel = new QLabel(this);
    m_ffmpegStatusLabel->setObjectName(QStringLiteral("ffmpegStatus"));
    m_ffmpegStatusLabel->setMinimumWidth(80);
    m_ffmpegStatusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(m_ffmpegStatusLabel, 1);

    m_chooseFfmpegButton = new QPushButton(QStringLiteral("Указать путь"), this);
    m_chooseFfmpegButton->setObjectName(QStringLiteral("chooseFfmpegButton"));
    m_chooseFfmpegButton->setToolTip(QStringLiteral("Указать путь к ffmpeg в настройках"));
    m_chooseFfmpegButton->setAutoDefault(false);
    connect(m_chooseFfmpegButton, &QPushButton::clicked, this, [this]() { openSettingsDialog(true); });
    header->addWidget(m_chooseFfmpegButton);

    m_themeButton = new QPushButton(QStringLiteral("Тема"), this);
    m_themeButton->setObjectName(QStringLiteral("themeButton"));
    m_themeButton->setAutoDefault(false);
    connect(m_themeButton, &QPushButton::clicked, this, &MainWindow::toggleTheme);
    header->addWidget(m_themeButton);

    m_settingsButton = new QPushButton(QStringLiteral("Настройки"), this);
    m_settingsButton->setObjectName(QStringLiteral("settingsButton"));
    m_settingsButton->setToolTip(QStringLiteral("Настройки (Ctrl+,)"));
    m_settingsButton->setAutoDefault(false);
    connect(m_settingsButton, &QPushButton::clicked, this, [this]() { openSettingsDialog(false); });
    header->addWidget(m_settingsButton);

    m_helpButton = new QPushButton(QStringLiteral("?"), this);
    m_helpButton->setObjectName(QStringLiteral("helpButton"));
    m_helpButton->setToolTip(QStringLiteral("Справка по горячим клавишам (F1)"));
    m_helpButton->setAutoDefault(false);
    m_helpButton->setMinimumWidth(34);
    connect(m_helpButton, &QPushButton::clicked, this, &MainWindow::showHelp);
    header->addWidget(m_helpButton);

    root->addLayout(header);

    // Files zone
    auto* filesCard = new QFrame(this);
    filesCard->setObjectName(QStringLiteral("card"));
    auto* filesLayout = new QVBoxLayout(filesCard);
    filesLayout->setContentsMargins(10, 8, 10, 8);
    filesLayout->setSpacing(6);

    auto* pathRow = new QHBoxLayout();
    pathRow->setContentsMargins(0, 0, 0, 0);
    pathRow->setSpacing(6);
    m_pathEdit = new QLineEdit(filesCard);
    m_pathEdit->setObjectName(QStringLiteral("pathEdit"));
    m_pathEdit->setPlaceholderText(QStringLiteral("Перетащите файлы сюда или вставьте путь и нажмите Enter"));
    m_pathEdit->setToolTip(QStringLiteral("Путь к файлу или нескольким файлам. Enter — добавить, Ctrl+V — вставить."));
    m_pathEdit->installEventFilter(this);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, &MainWindow::loadPathFromEdit);
    pathRow->addWidget(m_pathEdit, 1);

    m_browseFilesButton = new QPushButton(QStringLiteral("Обзор…"), filesCard);
    m_browseFilesButton->setObjectName(QStringLiteral("browseFilesButton"));
    m_browseFilesButton->setToolTip(QStringLiteral("Выбрать файлы (Ctrl+O)"));
    m_browseFilesButton->setAutoDefault(false);
    connect(m_browseFilesButton, &QPushButton::clicked, this, &MainWindow::browseFiles);
    pathRow->addWidget(m_browseFilesButton);

    m_clearFilesButton = new QPushButton(QStringLiteral("Очистить"), filesCard);
    m_clearFilesButton->setObjectName(QStringLiteral("clearFilesButton"));
    m_clearFilesButton->setToolTip(QStringLiteral("Начать новую задачу (Ctrl+N)"));
    m_clearFilesButton->setAutoDefault(false);
    connect(m_clearFilesButton, &QPushButton::clicked, this, &MainWindow::startNewTask);
    pathRow->addWidget(m_clearFilesButton);
    filesLayout->addLayout(pathRow);

    m_filesMessageLabel = new QLabel(filesCard);
    m_filesMessageLabel->setObjectName(QStringLiteral("filesMessage"));
    m_filesMessageLabel->setWordWrap(true);
    m_filesMessageLabel->setVisible(false);
    filesLayout->addWidget(m_filesMessageLabel);

    m_filesList = new QListWidget(filesCard);
    m_filesList->setObjectName(QStringLiteral("filesList"));
    m_filesList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_filesList->setFocusPolicy(Qt::StrongFocus);
    m_filesList->setAcceptDrops(false);
    m_filesList->setFixedHeight(80);
    m_filesList->installEventFilter(this);
    filesLayout->addWidget(m_filesList);

    root->addWidget(filesCard);

    // Main stack: actions / form
    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("mainStack"));

    m_actionsPage = new QWidget(m_stack);
    m_actionsPage->setObjectName(QStringLiteral("actionsPage"));
    auto* actionsLayout = new QVBoxLayout(m_actionsPage);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(6);

    auto* actionsTitle = new QLabel(QStringLiteral("Что сделать?"), m_actionsPage);
    actionsTitle->setObjectName(QStringLiteral("sectionTitle"));
    actionsLayout->addWidget(actionsTitle);

    m_actionFilter = new QLineEdit(m_actionsPage);
    m_actionFilter->setObjectName(QStringLiteral("actionFilter"));
    m_actionFilter->setPlaceholderText(QStringLiteral("Поиск действия (например: png, сжать, mp3)"));
    m_actionFilter->setClearButtonEnabled(true);
    m_actionFilter->installEventFilter(this);
    connect(m_actionFilter, &QLineEdit::textChanged, this, [this]() { refreshActionList(); });
    actionsLayout->addWidget(m_actionFilter);

    m_actionsHintLabel = new QLabel(
        QStringLiteral("↑/↓ — выбор · Enter — открыть форму · поиск по названию, описанию и ключевым словам"),
        m_actionsPage);
    m_actionsHintLabel->setObjectName(QStringLiteral("actionsHint"));
    m_actionsHintLabel->setProperty("muted", true);
    m_actionsHintLabel->setWordWrap(true);
    actionsLayout->addWidget(m_actionsHintLabel);

    m_actionsEmptyLabel = new QLabel(m_actionsPage);
    m_actionsEmptyLabel->setObjectName(QStringLiteral("actionsEmpty"));
    m_actionsEmptyLabel->setProperty("muted", true);
    m_actionsEmptyLabel->setWordWrap(true);
    m_actionsEmptyLabel->setAlignment(Qt::AlignCenter);
    actionsLayout->addWidget(m_actionsEmptyLabel, 1);
    m_actionsEmptyLabel->setVisible(false);

    m_actionList = new QListWidget(m_actionsPage);
    m_actionList->setObjectName(QStringLiteral("actionList"));
    m_actionList->setFocusPolicy(Qt::StrongFocus);
    m_actionList->setAcceptDrops(false);
    m_actionList->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(m_actionList, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { openSelectedAction(); });
    connect(m_actionList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { openSelectedAction(); });
    actionsLayout->addWidget(m_actionList, 1);

    m_formPage = new QWidget(m_stack);
    m_formPage->setObjectName(QStringLiteral("formPage"));
    auto* formLayout = new QVBoxLayout(m_formPage);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(0);

    m_formScroll = new QScrollArea(m_formPage);
    m_formScroll->setObjectName(QStringLiteral("formScroll"));
    m_formScroll->setWidgetResizable(true);
    m_formScroll->setFrameShape(QFrame::NoFrame);
    m_formScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_formScroll->viewport()->setAutoFillBackground(false);
    m_actionForm = new ActionForm(m_formScroll);
    m_actionForm->setAutoFillBackground(false);
    m_actionForm->setAcceptDrops(false);
    connect(m_actionForm, &ActionForm::backRequested, this, &MainWindow::backToActions);
    connect(m_actionForm, &ActionForm::submitRequested, this, &MainWindow::submitCurrentForm);
    m_formScroll->setWidget(m_actionForm);
    formLayout->addWidget(m_formScroll);

    m_stack->addWidget(m_actionsPage);
    m_stack->addWidget(m_formPage);
    root->addWidget(m_stack, 1);

    // Progress panel
    m_progressPanel = new ProgressPanel(this);
    m_progressPanel->setVisible(false);
    connect(m_progressPanel, &ProgressPanel::cancelCurrentRequested, this, &MainWindow::cancelCurrentJob);
    connect(m_progressPanel, &ProgressPanel::cancelAllRequested, this, &MainWindow::cancelAllJobs);
    connect(m_progressPanel, &ProgressPanel::openFolderRequested, this, &MainWindow::openResultFolder);
    connect(m_progressPanel, &ProgressPanel::detailsRequested, this, &MainWindow::showErrorDetails);
    root->addWidget(m_progressPanel);

    // Shortcuts
    auto addShortcut = [this](const QString& sequence, auto&& handler) {
        auto* shortcut = new QShortcut(QKeySequence(sequence), this);
        shortcut->setContext(Qt::WindowShortcut);
        connect(shortcut, &QShortcut::activated, this, handler);
    };
    addShortcut(QStringLiteral("Ctrl+O"), [this]() { browseFiles(); });
    addShortcut(QStringLiteral("Ctrl+E"), [this]() { openResultFolder(); });
    addShortcut(QStringLiteral("Ctrl+N"), [this]() { startNewTask(); });
    addShortcut(QStringLiteral("Ctrl+,"), [this]() { openSettingsDialog(false); });
    addShortcut(QStringLiteral("F1"), [this]() { showHelp(); });
    addShortcut(QStringLiteral("Ctrl+Q"), [this]() { close(); });
    addShortcut(QStringLiteral("Ctrl+Esc"), [this]() { cancelAllJobs(); });

    disableChildDrops(this);
}

void MainWindow::disableChildDrops(QWidget* root)
{
    if (!root)
        return;
    const QList<QWidget*> children = root->findChildren<QWidget*>();
    for (QWidget* child : children)
        child->setAcceptDrops(false);
    if (root != this)
        root->setAcceptDrops(false);
}

void MainWindow::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()))
        ui::applyTheme(*app, dark);
    setProperty("darkTheme", dark);
    if (m_themeButton) {
        m_themeButton->setToolTip(m_darkTheme
                                      ? QStringLiteral("Сейчас тёмная тема. Переключить на светлую.")
                                      : QStringLiteral("Сейчас светлая тема. Переключить на тёмную."));
    }
}

void MainWindow::toggleTheme()
{
    applyTheme(!m_darkTheme);
    m_settings.theme = m_darkTheme ? QStringLiteral("dark") : QStringLiteral("light");
    core::saveSettings(m_settings);
}

void MainWindow::updateHeader()
{
    if (!m_ffmpegStatusLabel || !m_chooseFfmpegButton)
        return;

    if (m_ffmpeg.valid) {
        const bool warn = !m_ffmpeg.error.isEmpty();
        m_ffmpegStatusLabel->setText(
            warn ? QStringLiteral("ffmpeg %1 · предупреждение").arg(m_ffmpeg.version)
                 : QStringLiteral("ffmpeg %1").arg(m_ffmpeg.version));
        QString tip = QStringLiteral("ffmpeg: %1").arg(QDir::toNativeSeparators(m_ffmpeg.ffmpegPath));
        tip += QStringLiteral("\nffprobe: %1")
                   .arg(m_ffmpeg.ffprobePath.isEmpty()
                            ? QStringLiteral("не найден")
                            : QDir::toNativeSeparators(m_ffmpeg.ffprobePath));
        if (!m_ffmpeg.error.isEmpty())
            tip += QLatin1Char('\n') + m_ffmpeg.error;
        m_ffmpegStatusLabel->setToolTip(tip);
        m_ffmpegStatusLabel->setProperty("error", warn);
        m_ffmpegStatusLabel->setProperty("muted", !warn);
        m_chooseFfmpegButton->setVisible(false);
    } else {
        m_ffmpegStatusLabel->setText(QStringLiteral("ffmpeg не найден"));
        QString tip = m_ffmpeg.error.isEmpty()
                          ? QStringLiteral("ffmpeg не найден.")
                          : m_ffmpeg.error;
        tip += QStringLiteral("\nНажмите «Указать путь» или откройте настройки (Ctrl+,).");
        m_ffmpegStatusLabel->setToolTip(tip);
        m_ffmpegStatusLabel->setProperty("error", true);
        m_ffmpegStatusLabel->setProperty("muted", false);
        m_chooseFfmpegButton->setVisible(true);
    }
    repolish(m_ffmpegStatusLabel);
}

void MainWindow::applySettingsFromDialog(SettingsDialog* dialog)
{
    if (!dialog)
        return;
    const core::AppSettings updated = dialog->settings();
    const bool themeChanged = updated.theme != m_settings.theme;
    const bool pathChanged = updated.ffmpegPath != m_settings.ffmpegPath;
    m_settings = updated;
    core::saveSettings(m_settings);

    if (themeChanged)
        applyTheme(m_settings.theme != QStringLiteral("light"));

    if (pathChanged || !m_ffmpeg.valid) {
        reloadFfmpeg();
        if (m_runner->isRunning()) {
            m_reprobeAfterBatch = true;
        } else {
            reprobeAndRefresh();
        }
    }
}

void MainWindow::openSettingsDialog(bool focusFfmpeg)
{
    if (m_settingsDialog) {
        if (focusFfmpeg)
            m_settingsDialog->focusFfmpegPath();
        m_settingsDialog->raise();
        m_settingsDialog->activateWindow();
        return;
    }

    auto* dialog = new SettingsDialog(m_settings, m_shell.get(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    m_settingsDialog = dialog;

    connect(dialog, &QDialog::accepted, this, [this, dialog]() {
        applySettingsFromDialog(dialog);
        if (m_settingsDialog == dialog)
            m_settingsDialog = nullptr;
    });
    connect(dialog, &QDialog::finished, this, [this, dialog](int) {
        if (m_settingsDialog == dialog)
            m_settingsDialog = nullptr;
    });
    connect(dialog, &QObject::destroyed, this, [this, dialog]() {
        if (m_settingsDialog == dialog)
            m_settingsDialog = nullptr;
    });

    dialog->open();
    if (focusFfmpeg)
        dialog->focusFfmpegPath();
}

void MainWindow::reloadFfmpeg()
{
    m_ffmpeg = core::locateFfmpeg(m_settings.ffmpegPath);
    updateHeader();
}

void MainWindow::reprobeAndRefresh()
{
    // shortcut: probing is synchronous on the UI thread, move to a worker if slow/network files become common
    for (core::MediaInfo& info : m_files)
        info = core::probeMedia(m_ffmpeg, info.path);
    refreshFilesList();
    closeActionForm();
    refreshActionList();
    if (!isVisible() || !m_actionFilter->hasFocus())
        m_actionFilter->setFocus(Qt::OtherFocusReason);
}

void MainWindow::showFilesMessage(const QString& text, bool error)
{
    if (!m_filesMessageLabel)
        return;
    m_filesMessageLabel->setText(text);
    m_filesMessageLabel->setProperty("error", error);
    m_filesMessageLabel->setProperty("muted", !error);
    m_filesMessageLabel->setVisible(!text.isEmpty());
    repolish(m_filesMessageLabel);
}

void MainWindow::clearFilesMessage()
{
    showFilesMessage(QString(), false);
}

bool MainWindow::samePath(const QString& left, const QString& right) const
{
    const QString a = QDir::cleanPath(left);
    const QString b = QDir::cleanPath(right);
#ifdef Q_OS_WIN
    return QString::compare(a, b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}

bool MainWindow::addFiles(const QStringList& paths)
{
    if (m_runner && m_runner->isRunning()) {
        showFilesMessage(QStringLiteral("Дождитесь завершения обработки или отмените её (Esc)."), true);
        return false;
    }

    QStringList missing;
    QStringList notFiles;
    QList<core::MediaInfo> added;
    bool anyInput = false;

    for (const QString& raw : paths) {
        QString path = cleanUserPath(raw);
        if (path.isEmpty())
            continue;
        anyInput = true;

        const QFileInfo fileInfo(path);
        if (!fileInfo.exists()) {
            missing.append(QDir::toNativeSeparators(path));
            continue;
        }
        if (!fileInfo.isFile()) {
            notFiles.append(QDir::toNativeSeparators(path));
            continue;
        }

        const QString absolute = QDir::cleanPath(fileInfo.absoluteFilePath());
        bool duplicate = false;
        for (const core::MediaInfo& existing : m_files) {
            if (samePath(existing.path, absolute)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            for (const core::MediaInfo& candidate : added) {
                if (samePath(candidate.path, absolute)) {
                    duplicate = true;
                    break;
                }
            }
        }
        if (duplicate)
            continue;

        // shortcut: probing is synchronous on the UI thread, move to a worker if slow/network files become common
        core::MediaInfo probed = core::probeMedia(m_ffmpeg, absolute);
        probed.path = absolute;
        added.append(probed);
    }

    const bool hadInvalid = !missing.isEmpty() || !notFiles.isEmpty();
    if (!missing.isEmpty()) {
        QString text = QStringLiteral("Файл не найден: %1").arg(missing.first());
        if (missing.size() > 1)
            text += QStringLiteral(" (и ещё %1)").arg(missing.size() - 1);
        showFilesMessage(text, true);
    } else if (!notFiles.isEmpty()) {
        QString text = QStringLiteral("Это не файл: %1").arg(notFiles.first());
        if (notFiles.size() > 1)
            text += QStringLiteral(" (и ещё %1)").arg(notFiles.size() - 1);
        showFilesMessage(text, true);
    }

    if (added.isEmpty()) {
        if (!hadInvalid && anyInput)
            showFilesMessage(QStringLiteral("Эти файлы уже добавлены."), false);
        return false;
    }
    if (!hadInvalid)
        clearFilesMessage();

    m_files.append(added);
    closeActionForm();
    m_progressPanel->reset();
    m_progressPanel->setVisible(false);
    refreshFilesList();
    refreshActionList();
    focusActionsFilter();
    emit filesChanged();
    return true;
}

QStringList MainWindow::filePaths() const
{
    QStringList paths;
    paths.reserve(m_files.size());
    for (const core::MediaInfo& info : m_files)
        paths.append(info.path);
    return paths;
}

core::JobRunner* MainWindow::runner() const
{
    return m_runner;
}

const core::FfmpegInfo& MainWindow::ffmpegInfo() const
{
    return m_ffmpeg;
}

bool MainWindow::darkTheme() const
{
    return m_darkTheme;
}

const core::AppSettings& MainWindow::settings() const
{
    return m_settings;
}

void MainWindow::refreshFilesList()
{
    m_filesList->clear();
    for (const core::MediaInfo& info : m_files) {
        const QString name = QFileInfo(info.path).fileName();
        QStringList parts;
        parts.append(core::mediaKindLabel(info.kind));
        const QString summary = core::mediaSummary(info);
        if (!summary.isEmpty() && summary != parts.last() && summary != core::mediaKindLabel(info.kind))
            parts.append(summary);
        parts.append(formatSize(info.sizeBytes));
        auto* item = new QListWidgetItem(QStringLiteral("%1 — %2").arg(name, parts.join(QStringLiteral(" · "))),
                                         m_filesList);
        QString tip = QDir::toNativeSeparators(info.path);
        if (!info.readable && !info.error.isEmpty())
            tip += QLatin1Char('\n') + info.error;
        item->setToolTip(tip);
        item->setData(Qt::UserRole, info.path);
    }
}

void MainWindow::refreshActionList()
{
    if (!m_actionList)
        return;
    m_actionList->clear();
    m_filteredCatalogIndices.clear();

    if (!m_files.isEmpty()) {
        const QList<core::Operation> applicable =
            core::applicableOperations(m_catalog, m_files, m_actionFilter->text());
        for (const core::Operation& op : applicable) {
            int catalogIndex = -1;
            for (int i = 0; i < m_catalog.size(); ++i) {
                if (m_catalog.at(i).id == op.id) {
                    catalogIndex = i;
                    break;
                }
            }
            if (catalogIndex < 0)
                continue;
            m_filteredCatalogIndices.append(catalogIndex);
            auto* item = new QListWidgetItem(op.title, m_actionList);
            item->setData(Qt::UserRole, catalogIndex);
            item->setToolTip(op.description + QLatin1Char('\n') + core::subtitleForOperation(op));
        }
        if (m_actionList->count() > 0)
            m_actionList->setCurrentRow(0);
    }
    updateActionsEmptyState();
}

void MainWindow::updateActionsEmptyState()
{
    const bool empty = m_actionList->count() == 0;
    m_actionList->setVisible(!empty);
    m_actionsEmptyLabel->setVisible(empty);
    if (!empty)
        return;
    if (m_files.isEmpty())
        m_actionsEmptyLabel->setText(
            QStringLiteral("Добавьте файлы выше — здесь появятся подходящие действия."));
    else if (!m_actionFilter->text().trimmed().isEmpty())
        m_actionsEmptyLabel->setText(
            QStringLiteral("Ничего не найдено. Измените запрос или очистите фильтр."));
    else
        m_actionsEmptyLabel->setText(QStringLiteral("Нет подходящих действий."));
}

void MainWindow::focusActionsFilter()
{
    if (!m_actionFilter || m_stack->currentWidget() != m_actionsPage)
        return;
    m_actionFilter->setFocus(Qt::OtherFocusReason);
    m_actionFilter->selectAll();
}

void MainWindow::browseFiles()
{
    if (m_runner->isRunning())
        return;
    QString start;
    if (!m_files.isEmpty())
        start = QFileInfo(m_files.last().path).absolutePath();
    if (start.isEmpty())
        start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (start.isEmpty())
        start = QDir::homePath();
    const QStringList paths =
        QFileDialog::getOpenFileNames(this, QStringLiteral("Выбрать файлы"), start,
                                      QStringLiteral("Все файлы (*)"));
    if (!paths.isEmpty())
        addFiles(paths);
}

void MainWindow::loadPathFromEdit()
{
    const QString text = m_pathEdit->text().trimmed();
    if (text.isEmpty())
        return;
    const QStringList lines = text.split(QLatin1Char('\n'));
    if (addFiles(lines))
        m_pathEdit->clear();
}

void MainWindow::pasteFromClipboard()
{
    if (m_runner->isRunning())
        return;
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    if (!mime) {
        showFilesMessage(QStringLiteral("Буфер обмена пуст."), false);
        return;
    }

    QStringList files;
    if (mime->hasUrls()) {
        const QList<QUrl> urls = mime->urls();
        for (const QUrl& url : urls) {
            if (!url.isLocalFile())
                continue;
            const QString local = url.toLocalFile();
            if (!local.isEmpty())
                files.append(local);
        }
    }
    if (files.isEmpty() && mime->hasText()) {
        const QStringList lines = mime->text().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString& line : lines) {
            const QString cleaned = line.trimmed();
            if (!cleaned.isEmpty())
                files.append(cleaned);
        }
    }
    if (files.isEmpty()) {
        showFilesMessage(QStringLiteral("В буфере обмена нет файлов или пути."), false);
        return;
    }
    addFiles(files);
}

void MainWindow::removeSelectedFiles()
{
    if (m_runner->isRunning())
        return;
    QList<int> rows;
    const QList<QListWidgetItem*> selected = m_filesList->selectedItems();
    for (QListWidgetItem* item : selected)
        rows.append(m_filesList->row(item));
    if (rows.isEmpty())
        return;
    std::sort(rows.begin(), rows.end());
    for (auto it = rows.crbegin(); it != rows.crend(); ++it) {
        if (*it >= 0 && *it < m_files.size())
            m_files.removeAt(*it);
    }

    closeActionForm();
    m_progressPanel->reset();
    m_progressPanel->setVisible(false);
    refreshFilesList();
    refreshActionList();
    emit filesChanged();

    if (m_files.isEmpty())
        m_pathEdit->setFocus(Qt::OtherFocusReason);
    else
        m_filesList->setFocus(Qt::OtherFocusReason);
}

void MainWindow::startNewTask()
{
    if (m_runner->isRunning()) {
        m_resetPending = true;
        m_runner->cancelAll();
        return;
    }
    resetTask();
}

void MainWindow::resetTask()
{
    m_resetPending = false;
    m_reprobeAfterBatch = false;
    m_files.clear();
    clearFilesMessage();
    m_pathEdit->clear();
    m_actionForm->setBusy(false);
    m_actionForm->clearStatus();
    m_actionForm->setOutputDirOverride(QString());
    m_progressPanel->reset();
    m_progressPanel->setVisible(false);
    closeActionForm();
    refreshFilesList();
    {
        const QSignalBlocker blocker(m_actionFilter);
        m_actionFilter->clear();
    }
    refreshActionList();
    setFileEditingEnabled(true);
    m_stack->setCurrentWidget(m_actionsPage);
    m_pathEdit->setFocus(Qt::OtherFocusReason);
}

void MainWindow::closeActionForm()
{
    m_activeOperationIndex = -1;
    if (m_actionForm) {
        m_actionForm->setBusy(false);
        m_actionForm->clearStatus();
    }
    if (m_stack && m_actionsPage)
        m_stack->setCurrentWidget(m_actionsPage);
}

void MainWindow::openAction(int catalogIndex)
{
    if (catalogIndex < 0 || catalogIndex >= m_catalog.size() || m_files.isEmpty())
        return;
    if (m_runner->isRunning())
        return;
    m_activeOperationIndex = catalogIndex;
    m_actionForm->setBusy(false);
    m_actionForm->setOperation(m_catalog.at(catalogIndex), m_files,
                               m_ffmpeg.valid ? m_ffmpeg.ffmpegPath : QString());
    disableChildDrops(m_actionForm);
    m_formScroll->verticalScrollBar()->setValue(0);
    m_stack->setCurrentWidget(m_formPage);
    m_actionForm->focusFirstField();
}

void MainWindow::openSelectedAction()
{
    if (m_files.isEmpty())
        return;
    const int row = m_actionList->currentRow();
    if (row < 0 || row >= m_filteredCatalogIndices.size())
        return;
    openAction(m_filteredCatalogIndices.at(row));
}

void MainWindow::backToActions()
{
    if (m_runner->isRunning())
        return;
    QString previousId;
    if (m_activeOperationIndex >= 0 && m_activeOperationIndex < m_catalog.size())
        previousId = m_catalog.at(m_activeOperationIndex).id;
    m_activeOperationIndex = -1;
    m_actionForm->setBusy(false);
    m_stack->setCurrentWidget(m_actionsPage);
    refreshActionList();
    if (!previousId.isEmpty()) {
        for (int row = 0; row < m_filteredCatalogIndices.size(); ++row) {
            if (m_catalog.at(m_filteredCatalogIndices.at(row)).id == previousId) {
                m_actionList->setCurrentRow(row);
                break;
            }
        }
    }
    focusActionsFilter();
}

void MainWindow::moveActionSelection(int delta)
{
    const int count = m_actionList->count();
    if (count <= 0)
        return;
    const int row = m_actionList->currentRow();
    int next = 0;
    if (row < 0)
        next = delta > 0 ? 0 : count - 1;
    else
        next = qBound(0, row + delta, count - 1);
    m_actionList->setCurrentRow(next);
    if (QListWidgetItem* item = m_actionList->item(next))
        m_actionList->scrollToItem(item);
}

void MainWindow::submitCurrentForm()
{
    if (m_runner->isRunning() || m_activeOperationIndex < 0 || m_activeOperationIndex >= m_catalog.size())
        return;
    if (!m_ffmpeg.valid) {
        m_actionForm->setStatus(
            m_ffmpeg.error.isEmpty()
                ? QStringLiteral("ffmpeg не найден. Откройте настройки (Ctrl+,) и укажите путь к ffmpeg.exe.")
                : m_ffmpeg.error,
            true);
        return;
    }

    QString error;
    if (!m_actionForm->validate(&error)) {
        m_actionForm->setStatus(error.isEmpty() ? QStringLiteral("Проверьте параметры действия.") : error, true);
        return;
    }
    m_actionForm->clearStatus();

    const QVariantMap values = m_actionForm->values();
    const QString outputOverride = m_actionForm->outputDirOverride();
    const QString customName = m_actionForm->isSingleFile() ? m_actionForm->customName() : QString();

    QList<core::JobRequest> requests;
    requests.reserve(m_files.size());
    for (const core::MediaInfo& info : m_files) {
        core::JobRequest request;
        request.info = info;
        request.operation = &m_catalog.at(m_activeOperationIndex);
        request.values = values;
        request.outputDirOverride = outputOverride;
        request.customName = customName;
        requests.append(request);
    }

    const QList<core::PlannedJob> planned = core::planBatch(requests, m_ffmpeg.ffmpegPath);
    if (planned.isEmpty()) {
        m_actionForm->setStatus(QStringLiteral("Не удалось подготовить задание."), true);
        return;
    }
    if (planned.size() == 1 && !planned.first().planOk) {
        m_actionForm->setStatus(planned.first().planError.isEmpty()
                                    ? QStringLiteral("Не удалось подготовить задание.")
                                    : planned.first().planError,
                                true);
        return;
    }

    startBatch(planned);
}

void MainWindow::startBatch(const QList<core::PlannedJob>& jobs)
{
    m_resetPending = false;
    m_progressPanel->setVisible(true);
    m_progressPanel->beginBatch(m_files);
    m_actionForm->setBusy(true);
    setFileEditingEnabled(false);
    m_runner->setFfmpegPath(m_ffmpeg.ffmpegPath);
    m_runner->start(jobs);
    m_progressPanel->focusList();
}

void MainWindow::setFileEditingEnabled(bool enabled)
{
    m_pathEdit->setEnabled(enabled);
    m_browseFilesButton->setEnabled(enabled);
    m_clearFilesButton->setEnabled(enabled);
    m_filesList->setEnabled(enabled);
}

void MainWindow::cancelCurrentJob()
{
    if (m_runner->isRunning())
        m_runner->cancelCurrent();
}

void MainWindow::cancelAllJobs()
{
    if (m_runner->isRunning())
        m_runner->cancelAll();
}

void MainWindow::openResultFolder()
{
    const QString path = m_progressPanel->firstSuccessfulFinalPath();
    if (path.isEmpty())
        return;
    const QString folder = QFileInfo(path).absolutePath();
    if (folder.isEmpty())
        return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void MainWindow::onJobStarted(int index, int total, const QString& inputName, const QString& finalPath,
                              const QString& commandLine)
{
    Q_UNUSED(total);
    Q_UNUSED(inputName);
    m_progressPanel->setJobStarted(index, finalPath, commandLine);
}

void MainWindow::onJobProgress(int index, int percent)
{
    m_progressPanel->setJobProgress(index, percent);
}

void MainWindow::onJobFinished(int index, int outcome, const QString& finalPath, const QString& errorText,
                               const QString& commandLine, const QString& details)
{
    m_progressPanel->setJobFinished(index, outcome, finalPath, errorText, commandLine, details);
}

void MainWindow::onBatchFinished(int succeeded, int failed, int canceled)
{
    m_progressPanel->setBatchFinished(succeeded, failed, canceled);
    m_actionForm->setBusy(false);
    setFileEditingEnabled(true);
    emit batchFinished(succeeded, failed, canceled);

    if (m_resetPending) {
        resetTask();
        return;
    }
    if (m_reprobeAfterBatch) {
        m_reprobeAfterBatch = false;
        reprobeAndRefresh();
        focusActionsFilter();
    }
}

void MainWindow::showErrorDetails(int index)
{
    const ProgressRowInfo row = m_progressPanel->rowInfo(index);
    if (row.outcome != 1)
        return;

    auto* dialog = new QDialog(this);
    dialog->setObjectName(QStringLiteral("detailsDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QStringLiteral("Подробнее об ошибке"));
    dialog->setWindowModality(Qt::WindowModal);
    dialog->resize(740, 460);

    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto* title = new QLabel(row.inputName.isEmpty() ? QStringLiteral("Ошибка") : row.inputName, dialog);
    title->setObjectName(QStringLiteral("dialogTitle"));
    title->setWordWrap(true);
    layout->addWidget(title);

    auto* errorLabel = new QLabel(
        row.errorText.isEmpty() ? QStringLiteral("Не удалось выполнить обработку.") : row.errorText, dialog);
    errorLabel->setProperty("error", true);
    errorLabel->setWordWrap(true);
    errorLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(errorLabel);

    auto* text = new QPlainTextEdit(dialog);
    text->setObjectName(QStringLiteral("detailsText"));
    text->setReadOnly(true);
    QString body;
    if (row.commandLine.isEmpty())
        body += QStringLiteral("Команда не сформирована.\n\n");
    else
        body += QStringLiteral("Команда:\n%1\n\n").arg(row.commandLine);
    body += QStringLiteral("Вывод ffmpeg (stderr):\n");
    body += row.details.isEmpty() ? QStringLiteral("Вывод отсутствует.") : row.details;
    text->setPlainText(body);
    layout->addWidget(text, 1);

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->addStretch(1);
    auto* closeButton = new QPushButton(QStringLiteral("Закрыть"), dialog);
    closeButton->setObjectName(QStringLiteral("detailsCloseButton"));
    closeButton->setProperty("primary", true);
    closeButton->setDefault(true);
    connect(closeButton, &QPushButton::clicked, dialog, &QDialog::accept);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    dialog->open();
}

void MainWindow::showHelp()
{
    if (m_helpDialog) {
        m_helpDialog->raise();
        m_helpDialog->activateWindow();
        return;
    }

    auto* dialog = new QDialog(this);
    dialog->setObjectName(QStringLiteral("helpDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QStringLiteral("Справка — горячие клавиши"));
    dialog->setWindowModality(Qt::WindowModal);
    dialog->resize(600, 560);

    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("Горячие клавиши"), dialog);
    title->setObjectName(QStringLiteral("dialogTitle"));
    layout->addWidget(title);

    const QList<QPair<QString, QString>> rows = {
        {QStringLiteral("Ctrl+O"), QStringLiteral("Выбрать файлы")},
        {QStringLiteral("Ctrl+V"), QStringLiteral("Вставить путь или файлы из буфера обмена")},
        {QStringLiteral("Enter"), QStringLiteral("Загрузить путь из поля; в фильтре — открыть выделенное действие")},
        {QStringLiteral("↑ / ↓"), QStringLiteral("Выбор действия в списке")},
        {QStringLiteral("Tab / Shift+Tab"), QStringLiteral("Переход между полями формы")},
        {QStringLiteral("Ctrl+Enter"), QStringLiteral("Выполнить действие")},
        {QStringLiteral("Esc"), QStringLiteral("Назад к списку действий; во время выполнения — отменить текущий файл")},
        {QStringLiteral("Ctrl+Esc"), QStringLiteral("Отменить весь пакет")},
        {QStringLiteral("Ctrl+E"), QStringLiteral("Открыть папку с первым готовым результатом")},
        {QStringLiteral("Ctrl+N"), QStringLiteral("Новая задача")},
        {QStringLiteral("Ctrl+,"), QStringLiteral("Настройки")},
        {QStringLiteral("F1"), QStringLiteral("Эта справка")},
        {QStringLiteral("Ctrl+Q"), QStringLiteral("Выход")},
    };

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(6);
    for (int i = 0; i < rows.size(); ++i) {
        auto* keyLabel = new QLabel(rows.at(i).first, dialog);
        QFont font = keyLabel->font();
        font.setBold(true);
        keyLabel->setFont(font);
        keyLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        grid->addWidget(keyLabel, i, 0, Qt::AlignTop);
        auto* actionLabel = new QLabel(rows.at(i).second, dialog);
        actionLabel->setWordWrap(true);
        grid->addWidget(actionLabel, i, 1);
    }
    grid->setColumnStretch(1, 1);
    layout->addLayout(grid);

    auto* note = new QLabel(
        QStringLiteral("В списке файлов Delete удаляет выбранные файлы. Enter или двойной клик по строке с ошибкой "
                       "в панели прогресса открывает подробности. Двойной клик по действию открывает его форму."),
        dialog);
    note->setProperty("muted", true);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch(1);

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->addStretch(1);
    auto* closeButton = new QPushButton(QStringLiteral("Закрыть"), dialog);
    closeButton->setObjectName(QStringLiteral("helpCloseButton"));
    closeButton->setProperty("primary", true);
    closeButton->setDefault(true);
    connect(closeButton, &QPushButton::clicked, dialog, &QDialog::accept);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    m_helpDialog = dialog;
    connect(dialog, &QDialog::finished, this, [this, dialog](int) {
        if (m_helpDialog == dialog)
            m_helpDialog = nullptr;
    });
    connect(dialog, &QObject::destroyed, this, [this, dialog]() {
        if (m_helpDialog == dialog)
            m_helpDialog = nullptr;
    });
    dialog->open();
}

bool MainWindow::isTextInputFocused() const
{
    QWidget* widget = focusWidget();
    if (!widget)
        return false;
    return qobject_cast<QLineEdit*>(widget) || qobject_cast<QPlainTextEdit*>(widget)
           || qobject_cast<QTextEdit*>(widget);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        const int key = keyEvent->key();
        const Qt::KeyboardModifiers modifiers = keyEvent->modifiers();
        if (watched == m_actionFilter) {
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                openSelectedAction();
                return true;
            }
            if (key == Qt::Key_Down) {
                moveActionSelection(1);
                return true;
            }
            if (key == Qt::Key_Up) {
                moveActionSelection(-1);
                return true;
            }
        } else if (watched == m_filesList) {
            if (key == Qt::Key_Delete && modifiers == Qt::NoModifier) {
                removeSelectedFiles();
                return true;
            }
        } else if (watched == m_pathEdit) {
            if (key == Qt::Key_V && modifiers.testFlag(Qt::ControlModifier)) {
                if (const QMimeData* mime = QGuiApplication::clipboard()->mimeData()) {
                    if (mime->hasUrls()) {
                        const QList<QUrl> urls = mime->urls();
                        for (const QUrl& url : urls) {
                            if (url.isLocalFile()) {
                                pasteFromClipboard();
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent* event)
{
    const int key = event->key();
    const Qt::KeyboardModifiers modifiers = event->modifiers();

    if (key == Qt::Key_Escape && modifiers.testFlag(Qt::ControlModifier)) {
        cancelAllJobs();
        event->accept();
        return;
    }

    if (key == Qt::Key_Escape && modifiers == Qt::NoModifier) {
        if (m_runner && m_runner->isRunning())
            cancelCurrentJob();
        else if (m_stack->currentWidget() == m_formPage)
            backToActions();
        event->accept();
        return;
    }

    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && modifiers.testFlag(Qt::ControlModifier)) {
        if (m_stack->currentWidget() == m_formPage && !m_runner->isRunning())
            submitCurrentForm();
        event->accept();
        return;
    }

    if (key == Qt::Key_V && modifiers.testFlag(Qt::ControlModifier) && !isTextInputFocused()) {
        pasteFromClipboard();
        event->accept();
        return;
    }

    QWidget::keyPressEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_runner && m_runner->isRunning())
        return;
    const QMimeData* mime = event->mimeData();
    if (!mime)
        return;
    if (mime->hasUrls()) {
        const QList<QUrl> urls = mime->urls();
        for (const QUrl& url : urls) {
            if (url.isLocalFile()) {
                event->acceptProposedAction();
                return;
            }
        }
    } else if (mime->hasText() && !mime->text().trimmed().isEmpty()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event)
{
    if (m_runner && m_runner->isRunning()) {
        event->ignore();
        return;
    }
    const QMimeData* mime = event->mimeData();
    if (!mime)
        return;
    QStringList paths;
    if (mime->hasUrls()) {
        const QList<QUrl> urls = mime->urls();
        for (const QUrl& url : urls) {
            if (url.isLocalFile())
                paths.append(url.toLocalFile());
        }
    }
    if (paths.isEmpty() && mime->hasText())
        paths = mime->text().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (paths.isEmpty()) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    addFiles(paths);
}

} // namespace ui
