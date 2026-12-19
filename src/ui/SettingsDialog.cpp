#include "ui/SettingsDialog.h"

#include "core/FfmpegLocator.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QStyle>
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

QString stripQuotes(QString text)
{
    text = text.trimmed();
    if (text.size() >= 2 && text.startsWith(QLatin1Char('"')) && text.endsWith(QLatin1Char('"')))
        text = text.mid(1, text.size() - 2).trimmed();
    return text;
}

QString ffmpegExeName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("ffmpeg.exe");
#else
    return QStringLiteral("ffmpeg");
#endif
}

} // namespace

SettingsDialog::SettingsDialog(const core::AppSettings& settings, platform::ShellIntegration* shell,
                               QWidget* parent)
    : QDialog(parent), m_shell(shell), m_exePath(QCoreApplication::applicationFilePath())
{
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(QStringLiteral("Настройки"));
    setModal(true);
    resize(620, 340);
    setMinimumWidth(540);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("Настройки"), this);
    title->setObjectName(QStringLiteral("dialogTitle"));
    root->addWidget(title);

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 4, 0, 0);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(8);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);

    auto* pathRow = new QHBoxLayout();
    pathRow->setContentsMargins(0, 0, 0, 0);
    pathRow->setSpacing(6);
    m_ffmpegPathEdit = new QLineEdit(this);
    m_ffmpegPathEdit->setObjectName(QStringLiteral("ffmpegPathEdit"));
    m_ffmpegPathEdit->setPlaceholderText(QStringLiteral("Например, C:\\ffmpeg\\bin\\ffmpeg.exe"));
    m_ffmpegPathEdit->setText(settings.ffmpegPath);
    m_ffmpegPathEdit->setToolTip(
        QStringLiteral("Путь к ffmpeg.exe или папке с ним. Пусто — автоматический поиск в PATH и типичных местах."));
    pathRow->addWidget(m_ffmpegPathEdit, 1);
    m_browseButton = new QPushButton(QStringLiteral("Обзор…"), this);
    m_browseButton->setObjectName(QStringLiteral("ffmpegBrowseButton"));
    m_browseButton->setAutoDefault(false);
    connect(m_browseButton, &QPushButton::clicked, this, &SettingsDialog::browseFfmpeg);
    pathRow->addWidget(m_browseButton);
    form->addRow(QStringLiteral("Путь к ffmpeg"), pathRow);

    auto* checkColumn = new QVBoxLayout();
    checkColumn->setContentsMargins(0, 0, 0, 0);
    checkColumn->setSpacing(4);
    m_checkButton = new QPushButton(QStringLiteral("Проверить"), this);
    m_checkButton->setObjectName(QStringLiteral("ffmpegCheckButton"));
    m_checkButton->setAutoDefault(false);
    connect(m_checkButton, &QPushButton::clicked, this, &SettingsDialog::verifyFfmpeg);
    auto* checkRow = new QHBoxLayout();
    checkRow->setContentsMargins(0, 0, 0, 0);
    checkRow->addWidget(m_checkButton);
    checkRow->addStretch(1);
    checkColumn->addLayout(checkRow);

    m_checkLabel = new QLabel(this);
    m_checkLabel->setObjectName(QStringLiteral("ffmpegCheckLabel"));
    m_checkLabel->setWordWrap(true);
    m_checkLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    checkColumn->addWidget(m_checkLabel);
    form->addRow(QString(), checkColumn);

    m_themeCombo = new QComboBox(this);
    m_themeCombo->setObjectName(QStringLiteral("themeCombo"));
    m_themeCombo->addItem(QStringLiteral("Тёмная"), QStringLiteral("dark"));
    m_themeCombo->addItem(QStringLiteral("Светлая"), QStringLiteral("light"));
    const int themeIndex = m_themeCombo->findData(settings.theme == QStringLiteral("light") ? QStringLiteral("light")
                                                                                          : QStringLiteral("dark"));
    m_themeCombo->setCurrentIndex(themeIndex >= 0 ? themeIndex : 0);
    form->addRow(QStringLiteral("Тема"), m_themeCombo);

    m_shellCheck = new QCheckBox(
        QStringLiteral("Пункт «Открыть в FFmpeg Manager» в контекстном меню проводника"), this);
    m_shellCheck->setObjectName(QStringLiteral("shellCheckBox"));
    if (m_shell && m_shell->isSupported()) {
        m_shellWasEnabled = m_shell->isEnabled(m_exePath);
        m_shellCheck->setChecked(m_shellWasEnabled);
        form->addRow(QString(), m_shellCheck);
    } else {
        m_shellCheck->setVisible(false);
    }

    root->addLayout(form);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName(QStringLiteral("settingsErrorLabel"));
    m_errorLabel->setProperty("error", true);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setVisible(false);
    root->addWidget(m_errorLabel);
    root->addStretch(1);

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);
    buttons->addStretch(1);
    m_cancelButton = new QPushButton(QStringLiteral("Отмена"), this);
    m_cancelButton->setObjectName(QStringLiteral("settingsCancelButton"));
    m_cancelButton->setAutoDefault(false);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    buttons->addWidget(m_cancelButton);
    m_saveButton = new QPushButton(QStringLiteral("Сохранить"), this);
    m_saveButton->setObjectName(QStringLiteral("settingsSaveButton"));
    m_saveButton->setProperty("primary", true);
    m_saveButton->setDefault(true);
    m_saveButton->setAutoDefault(true);
    connect(m_saveButton, &QPushButton::clicked, this, &SettingsDialog::accept);
    buttons->addWidget(m_saveButton);
    root->addLayout(buttons);

    verifyFfmpeg();
}

core::AppSettings SettingsDialog::settings() const
{
    core::AppSettings result;
    result.ffmpegPath = m_ffmpegPathEdit->text().trimmed();
    result.theme = m_themeCombo->currentData().toString();
    if (result.theme != QStringLiteral("light"))
        result.theme = QStringLiteral("dark");
    return result;
}

void SettingsDialog::focusFfmpegPath()
{
    m_ffmpegPathEdit->setFocus(Qt::OtherFocusReason);
    m_ffmpegPathEdit->selectAll();
}

void SettingsDialog::browseFfmpeg()
{
    QString start = m_ffmpegPathEdit->text().trimmed();
    if (!start.isEmpty()) {
        const QFileInfo info(start);
        start = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    }
    const QString filter = QStringLiteral("Программа ffmpeg (ffmpeg.exe ffmpeg);;Все файлы (*)");
    const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Выбрать ffmpeg"), start, filter);
    if (file.isEmpty())
        return;
    m_ffmpegPathEdit->setText(QDir::toNativeSeparators(file));
    verifyFfmpeg();
}

void SettingsDialog::setCheckResult(const QString& text, bool error)
{
    m_checkLabel->setText(text);
    m_checkLabel->setProperty("error", error);
    m_checkLabel->setProperty("state", error ? QString() : QStringLiteral("success"));
    repolish(m_checkLabel);
}

QString SettingsDialog::expectedTypedFfmpegPath(const QString& typed) const
{
    const QString cleaned = stripQuotes(typed);
    if (cleaned.isEmpty())
        return {};
    const QFileInfo info(cleaned);
    if (info.isDir())
        return QDir::cleanPath(info.absoluteFilePath() + QLatin1Char('/') + ffmpegExeName());
    if (cleaned.contains(QLatin1Char('/')) || cleaned.contains(QLatin1Char('\\')))
        return QDir::cleanPath(info.absoluteFilePath());
    const QString fromPath = QStandardPaths::findExecutable(cleaned);
    return fromPath.isEmpty() ? QString() : QDir::cleanPath(fromPath);
}

void SettingsDialog::verifyFfmpeg()
{
    const QString typed = m_ffmpegPathEdit->text().trimmed();
    const core::FfmpegInfo info = core::locateFfmpeg(typed);

    auto samePath = [](const QString& left, const QString& right) {
        const QString a = QDir::cleanPath(left);
        const QString b = QDir::cleanPath(right);
#ifdef Q_OS_WIN
        return QString::compare(a, b, Qt::CaseInsensitive) == 0;
#else
        return a == b;
#endif
    };

    if (info.valid) {
        const QString path = QDir::toNativeSeparators(info.ffmpegPath);
        if (typed.isEmpty()) {
            QString text = QStringLiteral("Найден ffmpeg %1 — %2").arg(info.version, path);
            if (!info.error.isEmpty())
                text += QLatin1Char('\n') + info.error;
            setCheckResult(text, !info.error.isEmpty());
            return;
        }
        const QString expected = expectedTypedFfmpegPath(typed);
        if (!expected.isEmpty() && samePath(expected, info.ffmpegPath)) {
            QString text = QStringLiteral("ffmpeg %1 — %2").arg(info.version, path);
            if (!info.error.isEmpty())
                text += QLatin1Char('\n') + info.error;
            setCheckResult(text, !info.error.isEmpty());
            return;
        }
        setCheckResult(QStringLiteral("По указанному пути ffmpeg не найден. Найден автоматически: ffmpeg %1 — %2")
                           .arg(info.version, path),
                       true);
        return;
    }

    QString text = info.error.isEmpty() ? QStringLiteral("ffmpeg не найден.") : info.error;
    if (!typed.isEmpty() && !text.contains(stripQuotes(typed)))
        text = QStringLiteral("Проверка не пройдена: %1").arg(text);
    setCheckResult(text, true);
}

void SettingsDialog::showError(const QString& text)
{
    m_errorLabel->setText(text);
    m_errorLabel->setVisible(!text.isEmpty());
}

void SettingsDialog::accept()
{
    if (m_shell && m_shell->isSupported() && m_shellCheck->isVisible()) {
        const bool wanted = m_shellCheck->isChecked();
        if (wanted != m_shellWasEnabled) {
            QString error;
            const bool ok = wanted ? m_shell->enable(m_exePath, &error) : m_shell->disable(&error);
            if (!ok) {
                showError(error.isEmpty() ? QStringLiteral("Не удалось изменить пункт контекстного меню.")
                                          : error);
                return;
            }
            m_shellWasEnabled = wanted;
        }
    }
    showError(QString());
    QDialog::accept();
}

} // namespace ui
