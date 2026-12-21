#include "ui/ActionForm.h"

#include "core/JobPlanner.h"
#include "core/OutputNaming.h"
#include "core/TimeUtils.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QStringList>
#include <QStyle>
#include <QVBoxLayout>

namespace ui {

namespace {

constexpr int kCompactSizeFieldWidth = 104;

QString labelWithSuffix(const core::FieldSpec& spec)
{
    return spec.suffix.isEmpty() ? spec.label : spec.label + QStringLiteral(", ") + spec.suffix;
}

void repolish(QWidget* widget)
{
    if (!widget)
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

ActionForm::ActionForm(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("actionForm"));
    setAcceptDrops(false);

    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(0, 0, 0, 0);
    m_rootLayout->setSpacing(8);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("formTitle"));
    m_titleLabel->setWordWrap(true);
    m_rootLayout->addWidget(m_titleLabel);

    m_descriptionLabel = new QLabel(this);
    m_descriptionLabel->setProperty("muted", true);
    m_descriptionLabel->setWordWrap(true);
    m_rootLayout->addWidget(m_descriptionLabel);

    m_fieldsSlot = new QVBoxLayout();
    m_fieldsSlot->setContentsMargins(0, 0, 0, 0);
    m_fieldsSlot->setSpacing(0);
    m_rootLayout->addLayout(m_fieldsSlot);

    auto* grid = new QGridLayout();
    grid->setContentsMargins(0, 2, 0, 0);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);

    auto* dirLabel = new QLabel(QStringLiteral("Папка результата"), this);
    grid->addWidget(dirLabel, 0, 0);

    auto* dirRow = new QHBoxLayout();
    dirRow->setContentsMargins(0, 0, 0, 0);
    dirRow->setSpacing(6);
    m_outputDirValue = new QLabel(this);
    m_outputDirValue->setObjectName(QStringLiteral("outputDirValue"));
    m_outputDirValue->setMinimumWidth(120);
    m_outputDirValue->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    dirRow->addWidget(m_outputDirValue, 1);

    m_outputResetButton = new QPushButton(QStringLiteral("Рядом с исходником"), this);
    m_outputResetButton->setObjectName(QStringLiteral("outputResetButton"));
    m_outputResetButton->setToolTip(QStringLiteral("Вернуть папку исходного файла"));
    m_outputResetButton->installEventFilter(this);
    connect(m_outputResetButton, &QPushButton::clicked, this, &ActionForm::resetOutputDir);
    dirRow->addWidget(m_outputResetButton);

    m_outputBrowseButton = new QPushButton(QStringLiteral("Папка…"), this);
    m_outputBrowseButton->setObjectName(QStringLiteral("outputBrowseButton"));
    m_outputBrowseButton->setToolTip(QStringLiteral("Выбрать папку результата для всей задачи"));
    m_outputBrowseButton->installEventFilter(this);
    connect(m_outputBrowseButton, &QPushButton::clicked, this, &ActionForm::browseForOutputDir);
    dirRow->addWidget(m_outputBrowseButton);
    grid->addLayout(dirRow, 0, 1);

    m_resultNameLabel = new QLabel(QStringLiteral("Имя результата"), this);
    grid->addWidget(m_resultNameLabel, 1, 0);
    m_resultNameEdit = new QLineEdit(this);
    m_resultNameEdit->setObjectName(QStringLiteral("resultNameEdit"));
    m_resultNameEdit->installEventFilter(this);
    connect(m_resultNameEdit, &QLineEdit::textChanged, this, &ActionForm::onFieldEdited);
    grid->addWidget(m_resultNameEdit, 1, 1);

    m_batchNamesHint = new QLabel(QStringLiteral("Имена результатов будут выбраны автоматически для каждого файла."),
                                  this);
    m_batchNamesHint->setObjectName(QStringLiteral("batchNamesHint"));
    m_batchNamesHint->setProperty("muted", true);
    m_batchNamesHint->setWordWrap(true);
    grid->addWidget(m_batchNamesHint, 1, 1);

    auto* previewCaption = new QLabel(QStringLiteral("Команда"), this);
    previewCaption->setProperty("muted", true);
    previewCaption->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    grid->addWidget(previewCaption, 2, 0);

    m_previewLabel = new QLabel(this);
    m_previewLabel->setObjectName(QStringLiteral("commandPreview"));
    m_previewLabel->setWordWrap(true);
    m_previewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_previewLabel->setFocusPolicy(Qt::ClickFocus);
    m_previewLabel->setMinimumHeight(32);
    grid->addWidget(m_previewLabel, 2, 1);
    grid->setColumnStretch(1, 1);
    m_rootLayout->addLayout(grid);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(QStringLiteral("formStatusLabel"));
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setMinimumHeight(18);
    m_rootLayout->addWidget(m_statusLabel);

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);
    buttons->addStretch(1);
    m_backButton = new QPushButton(QStringLiteral("Назад"), this);
    m_backButton->setObjectName(QStringLiteral("formBackButton"));
    m_backButton->setToolTip(QStringLiteral("Вернуться к списку действий (Esc)"));
    m_backButton->setAutoDefault(false);
    m_backButton->installEventFilter(this);
    connect(m_backButton, &QPushButton::clicked, this, &ActionForm::backRequested);
    buttons->addWidget(m_backButton);

    m_submitButton = new QPushButton(QStringLiteral("Выполнить"), this);
    m_submitButton->setObjectName(QStringLiteral("formSubmitButton"));
    m_submitButton->setProperty("primary", true);
    m_submitButton->setToolTip(QStringLiteral("Запустить обработку (Ctrl+Enter)"));
    m_submitButton->setAutoDefault(false);
    m_submitButton->installEventFilter(this);
    connect(m_submitButton, &QPushButton::clicked, this, &ActionForm::submitRequested);
    buttons->addWidget(m_submitButton);
    m_rootLayout->addLayout(buttons);

    updateOutputSummary();
    updateResultNameRow();
}

void ActionForm::setOperation(const core::Operation& operation, const QList<core::MediaInfo>& files,
                              const QString& ffmpegPath)
{
    m_operation = operation;
    m_files = files;
    m_ffmpegPath = ffmpegPath;
    m_titleLabel->setText(operation.title.isEmpty() ? QStringLiteral("Действие") : operation.title);
    m_descriptionLabel->setText(operation.description);
    m_descriptionLabel->setVisible(!operation.description.isEmpty());
    m_resultNameEdit->clear();
    clearStatus();
    rebuildFields();
    updateResultNameRow();
    updateOutputSummary();
    updatePreview();
}

void ActionForm::rebuildFields()
{
    m_entries.clear();
    while (QLayoutItem* item = m_fieldsSlot->takeAt(0)) {
        if (QWidget* widget = item->widget())
            delete widget;
        delete item;
    }
    if (m_operation.fields.isEmpty())
        return;

    auto* host = new QWidget(this);
    auto* form = new QFormLayout(host);
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(4);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    for (int fieldIndex = 0; fieldIndex < m_operation.fields.size(); ++fieldIndex) {
        const core::FieldSpec& spec = m_operation.fields.at(fieldIndex);
        if (spec.key == QStringLiteral("width") && fieldIndex + 1 < m_operation.fields.size()) {
            const core::FieldSpec& heightSpec = m_operation.fields.at(fieldIndex + 1);
            if (heightSpec.key == QStringLiteral("height") && spec.kind == core::FieldKind::Int
                && heightSpec.kind == core::FieldKind::Int) {
                auto* pair = new QWidget(host);
                pair->setObjectName(QStringLiteral("sizeFieldsRow"));
                auto* pairLayout = new QHBoxLayout(pair);
                pairLayout->setContentsMargins(0, 0, 0, 0);
                pairLayout->setSpacing(6);

                auto* widthLabel = new QLabel(labelWithSuffix(spec), host);
                auto* widthEdit = new QLineEdit(pair);
                widthEdit->setObjectName(QStringLiteral("field_") + spec.key);
                widthEdit->setPlaceholderText(spec.placeholder);
                widthEdit->setText(spec.defaultValue.toString());
                widthEdit->setToolTip(spec.hint);
                widthEdit->setFixedWidth(kCompactSizeFieldWidth);
                widthEdit->installEventFilter(this);
                connect(widthEdit, &QLineEdit::textChanged, this, &ActionForm::onFieldEdited);
                widthLabel->setBuddy(widthEdit);
                pairLayout->addWidget(widthEdit);
                pairLayout->addSpacing(12);

                auto* heightLabel = new QLabel(labelWithSuffix(heightSpec), pair);
                auto* heightEdit = new QLineEdit(pair);
                heightEdit->setObjectName(QStringLiteral("field_") + heightSpec.key);
                heightEdit->setPlaceholderText(heightSpec.placeholder);
                heightEdit->setText(heightSpec.defaultValue.toString());
                heightEdit->setToolTip(heightSpec.hint);
                heightEdit->setFixedWidth(kCompactSizeFieldWidth);
                heightEdit->installEventFilter(this);
                connect(heightEdit, &QLineEdit::textChanged, this, &ActionForm::onFieldEdited);
                heightLabel->setBuddy(heightEdit);
                pairLayout->addWidget(heightLabel);
                pairLayout->addWidget(heightEdit);
                pairLayout->addStretch(1);

                FieldEntry widthEntry;
                widthEntry.spec = spec;
                widthEntry.lineEdit = widthEdit;
                widthEntry.container = widthEdit;
                m_entries.append(widthEntry);
                FieldEntry heightEntry;
                heightEntry.spec = heightSpec;
                heightEntry.lineEdit = heightEdit;
                heightEntry.container = heightEdit;
                m_entries.append(heightEntry);

                form->addRow(widthLabel, pair);

                QStringList hints;
                if (!spec.hint.isEmpty())
                    hints.append(spec.hint);
                if (!heightSpec.hint.isEmpty() && heightSpec.hint != spec.hint)
                    hints.append(heightSpec.hint);
                if (!hints.isEmpty()) {
                    auto* hint = new QLabel(hints.join(QLatin1Char('\n')), host);
                    hint->setProperty("muted", true);
                    hint->setWordWrap(true);
                    form->addRow(QString(), hint);
                }
                ++fieldIndex;
                continue;
            }
        }

        FieldEntry entry;
        entry.spec = spec;

        QWidget* focusWidget = nullptr;
        QString labelText = labelWithSuffix(spec);
        auto* label = new QLabel(labelText, host);

        switch (spec.kind) {
        case core::FieldKind::Bool: {
            auto* check = new QCheckBox(spec.label, host);
            check->setObjectName(QStringLiteral("field_") + spec.key);
            check->setChecked(spec.defaultValue.toBool());
            check->setToolTip(spec.hint);
            check->installEventFilter(this);
            connect(check, &QCheckBox::toggled, this, &ActionForm::onFieldEdited);
            entry.check = check;
            entry.container = check;
            focusWidget = check;
            form->addRow(QString(), check);
            delete label;
            label = nullptr;
            break;
        }
        case core::FieldKind::Choice: {
            auto* combo = new QComboBox(host);
            combo->setObjectName(QStringLiteral("field_") + spec.key);
            combo->addItems(spec.choices);
            const QString wanted = spec.defaultValue.toString();
            const int index = wanted.isEmpty() ? 0 : combo->findText(wanted);
            combo->setCurrentIndex(index >= 0 ? index : 0);
            combo->setToolTip(spec.hint);
            combo->installEventFilter(this);
            connect(combo, &QComboBox::currentTextChanged, this, &ActionForm::onFieldEdited);
            entry.combo = combo;
            entry.container = combo;
            focusWidget = combo;
            break;
        }
        case core::FieldKind::FilePath: {
            auto* wrapper = new QWidget(host);
            auto* row = new QHBoxLayout(wrapper);
            row->setContentsMargins(0, 0, 0, 0);
            row->setSpacing(6);
            auto* edit = new QLineEdit(wrapper);
            edit->setObjectName(QStringLiteral("field_") + spec.key);
            edit->setPlaceholderText(spec.placeholder);
            edit->setText(spec.defaultValue.toString());
            edit->setToolTip(spec.hint);
            edit->installEventFilter(this);
            auto* browse = new QPushButton(QStringLiteral("Обзор…"), wrapper);
            browse->setObjectName(QStringLiteral("field_") + spec.key + QStringLiteral("_browse"));
            browse->setToolTip(spec.hint);
            browse->setAutoDefault(false);
            browse->installEventFilter(this);
            connect(edit, &QLineEdit::textChanged, this, &ActionForm::onFieldEdited);
            connect(browse, &QPushButton::clicked, this,
                    [this, edit, labelText]() { browseSecondFile(labelText, edit); });
            row->addWidget(edit, 1);
            row->addWidget(browse);
            entry.lineEdit = edit;
            entry.container = wrapper;
            focusWidget = edit;
            break;
        }
        case core::FieldKind::Text: {
            // The only multi-line text field is the manual ffmpeg arguments editor.
            if (spec.key == QStringLiteral("args")) {
                auto* text = new QPlainTextEdit(host);
                text->setObjectName(QStringLiteral("field_") + spec.key);
                text->setPlaceholderText(spec.placeholder);
                text->setPlainText(spec.defaultValue.toString());
                text->setToolTip(spec.hint);
                text->setFixedHeight(76);
                text->setTabChangesFocus(true);
                text->installEventFilter(this);
                connect(text, &QPlainTextEdit::textChanged, this, &ActionForm::onFieldEdited);
                entry.textEdit = text;
                entry.container = text;
                focusWidget = text;
            } else {
                auto* edit = new QLineEdit(host);
                edit->setObjectName(QStringLiteral("field_") + spec.key);
                edit->setPlaceholderText(spec.placeholder);
                edit->setText(spec.defaultValue.toString());
                edit->setToolTip(spec.hint);
                edit->installEventFilter(this);
                connect(edit, &QLineEdit::textChanged, this, &ActionForm::onFieldEdited);
                entry.lineEdit = edit;
                entry.container = edit;
                focusWidget = edit;
            }
            break;
        }
        default: {
            auto* edit = new QLineEdit(host);
            edit->setObjectName(QStringLiteral("field_") + spec.key);
            edit->setPlaceholderText(spec.placeholder);
            const QVariant def = spec.defaultValue;
            edit->setText(def.isValid() && !def.isNull() ? def.toString() : QString());
            edit->setToolTip(spec.hint);
            edit->installEventFilter(this);
            connect(edit, &QLineEdit::textChanged, this, &ActionForm::onFieldEdited);
            entry.lineEdit = edit;
            entry.container = edit;
            focusWidget = edit;
            break;
        }
        }

        if (label) {
            label->setBuddy(focusWidget);
            form->addRow(label, entry.container);
        }
        if (!spec.hint.isEmpty()) {
            auto* hint = new QLabel(spec.hint, host);
            hint->setProperty("muted", true);
            hint->setWordWrap(true);
            form->addRow(QString(), hint);
        }
        m_entries.append(entry);
    }

    m_fieldsSlot->addWidget(host);
    applyBusyState();
}

QVariantMap ActionForm::values() const
{
    QVariantMap map;
    for (const FieldEntry& entry : m_entries) {
        if (entry.check)
            map.insert(entry.spec.key, entry.check->isChecked());
        else if (entry.combo)
            map.insert(entry.spec.key, entry.combo->currentText());
        else if (entry.textEdit)
            map.insert(entry.spec.key, entry.textEdit->toPlainText().trimmed());
        else if (entry.lineEdit)
            map.insert(entry.spec.key, entry.lineEdit->text().trimmed());
    }
    return map;
}

bool ActionForm::validate(QString* error) const
{
    auto fail = [error](const QString& message) {
        if (error)
            *error = message;
        return false;
    };

    if (!m_operation.resolve)
        return fail(QStringLiteral("Действие не выбрано."));
    if (m_files.isEmpty())
        return fail(QStringLiteral("Сначала добавьте файлы."));

    for (const FieldEntry& entry : m_entries) {
        const core::FieldSpec& spec = entry.spec;
        if (entry.check || entry.combo)
            continue;
        QString raw;
        if (entry.textEdit)
            raw = entry.textEdit->toPlainText().trimmed();
        else if (entry.lineEdit)
            raw = entry.lineEdit->text().trimmed();
        if (raw.isEmpty()) {
            if (!spec.allowEmpty)
                return fail(QStringLiteral("Заполните поле «%1».").arg(spec.label));
            continue;
        }
        if (spec.kind == core::FieldKind::Int) {
            bool ok = false;
            const int value = raw.toInt(&ok);
            if (!ok) {
                return fail(QStringLiteral("«%1»: укажите целое число от %2 до %3.")
                                .arg(spec.label)
                                .arg(spec.min)
                                .arg(spec.max));
            }
            if (value < spec.min || value > spec.max) {
                return fail(QStringLiteral("«%1»: допустимое значение от %2 до %3.")
                                .arg(spec.label)
                                .arg(spec.min)
                                .arg(spec.max));
            }
        } else if (spec.kind == core::FieldKind::Double) {
            QString normalized = raw;
            normalized.replace(QLatin1Char(','), QLatin1Char('.'));
            bool ok = false;
            normalized.toDouble(&ok);
            if (!ok) {
                return fail(QStringLiteral("«%1»: укажите число (например, 2 или 0.5).").arg(spec.label));
            }
        } else if (spec.kind == core::FieldKind::Time) {
            double seconds = 0.0;
            if (!core::parseTime(raw, &seconds)) {
                return fail(QStringLiteral("«%1»: неверное время. Примеры: 5, 01:30, 00:01:30.")
                                .arg(spec.label));
            }
        }
    }

    core::ResolveContext ctx;
    ctx.info = m_files.first();
    ctx.values = values();
    const core::ResolveResult resolved = m_operation.resolve(ctx);
    if (!resolved.ok) {
        return fail(resolved.error.isEmpty() ? QStringLiteral("Проверьте параметры действия.")
                                             : resolved.error);
    }
    const QString ext = core::normalizeExt(resolved.outputExt);
    if (!core::isValidExt(ext))
        return fail(QStringLiteral("Недопустимое расширение результата."));
    QString resultDir = m_outputDir;
    if (resultDir.isEmpty())
        resultDir = QFileInfo(m_files.first().path).absolutePath();
    if (!QFileInfo(resultDir).isDir())
        return fail(QStringLiteral("Папка результата не найдена: %1").arg(QDir::toNativeSeparators(resultDir)));
    if (isSingleFile() && !customName().isEmpty()) {
        bool nameOk = false;
        QString nameError;
        core::uniqueCustomFilePath(resultDir, customName(), ext, &nameOk, &nameError);
        if (!nameOk) {
            return fail(nameError.isEmpty() ? QStringLiteral("Некорректное имя файла результата.") : nameError);
        }
    }
    if (error)
        error->clear();
    return true;
}

QString ActionForm::outputDirOverride() const
{
    return m_outputDir;
}

void ActionForm::setOutputDirOverride(const QString& dir)
{
    const QString cleaned = dir.trimmed().isEmpty() ? QString() : QDir::cleanPath(QDir(dir).absolutePath());
    if (cleaned == m_outputDir)
        return;
    m_outputDir = cleaned;
    updateOutputSummary();
    updatePreview();
    emit outputDirChanged(m_outputDir);
}

QString ActionForm::customName() const
{
    if (m_files.size() != 1 || !m_resultNameEdit)
        return QString();
    return m_resultNameEdit->text().trimmed();
}

bool ActionForm::isSingleFile() const
{
    return m_files.size() == 1;
}

QString ActionForm::statusText() const
{
    return m_statusLabel->text();
}

void ActionForm::setBusy(bool busy)
{
    m_busy = busy;
    applyBusyState();
}

void ActionForm::applyBusyState()
{
    for (const FieldEntry& entry : m_entries) {
        if (entry.container)
            entry.container->setEnabled(!m_busy);
    }
    m_outputBrowseButton->setEnabled(!m_busy);
    m_outputResetButton->setEnabled(!m_busy && !m_outputDir.isEmpty());
    m_resultNameEdit->setEnabled(!m_busy);
    m_backButton->setEnabled(!m_busy);
    m_submitButton->setEnabled(!m_busy);
}

void ActionForm::setStatus(const QString& text, bool error)
{
    m_statusIsError = error && !text.isEmpty();
    m_statusLabel->setText(text);
    m_statusLabel->setProperty("error", m_statusIsError);
    repolish(m_statusLabel);
}

void ActionForm::clearStatus()
{
    setStatus(QString(), false);
}

void ActionForm::focusFirstField()
{
    if (m_busy)
        return;
    if (m_entries.isEmpty()) {
        m_submitButton->setFocus(Qt::OtherFocusReason);
        return;
    }
    FieldEntry& entry = m_entries.first();
    QWidget* target = nullptr;
    if (entry.textEdit)
        target = entry.textEdit;
    else if (entry.lineEdit)
        target = entry.lineEdit;
    else if (entry.combo)
        target = entry.combo;
    else if (entry.check)
        target = entry.check;
    else if (entry.container)
        target = entry.container;
    if (!target)
        return;
    target->setFocus(Qt::OtherFocusReason);
    if (entry.lineEdit)
        entry.lineEdit->selectAll();
    else if (entry.textEdit)
        entry.textEdit->selectAll();
}

void ActionForm::onFieldEdited()
{
    if (m_busy)
        return;
    updateResultNameRow();
    updatePreview();
    if (m_statusIsError) {
        QString error;
        if (validate(&error))
            setStatus(QString(), false);
        else
            setStatus(error, true);
    }
    emit valuesChanged();
}

void ActionForm::browseForOutputDir()
{
    if (m_busy)
        return;
    QString start = m_outputDir;
    if (start.isEmpty() && !m_files.isEmpty())
        start = QFileInfo(m_files.first().path).absolutePath();
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Папка результата"), start);
    if (dir.isEmpty())
        return;
    m_outputDir = QDir::cleanPath(QDir(dir).absolutePath());
    updateOutputSummary();
    updatePreview();
    emit outputDirChanged(m_outputDir);
}

void ActionForm::resetOutputDir()
{
    if (m_busy || m_outputDir.isEmpty())
        return;
    m_outputDir.clear();
    updateOutputSummary();
    updatePreview();
    emit outputDirChanged(m_outputDir);
}

void ActionForm::browseSecondFile(const QString& label, QLineEdit* target)
{
    if (m_busy || !target)
        return;
    QString start;
    const QString current = target->text().trimmed();
    if (!current.isEmpty())
        start = QFileInfo(current).absolutePath();
    if (start.isEmpty() && !m_files.isEmpty())
        start = QFileInfo(m_files.first().path).absolutePath();
    const QString file = QFileDialog::getOpenFileName(this, label, start, QStringLiteral("Все файлы (*)"));
    if (file.isEmpty())
        return;
    target->setText(QDir::toNativeSeparators(file));
    target->setFocus(Qt::OtherFocusReason);
}

void ActionForm::updateOutputSummary()
{
    m_outputDirText = m_outputDir.isEmpty() ? QStringLiteral("Рядом с исходником")
                                           : QDir::toNativeSeparators(m_outputDir);
    m_outputDirValue->setToolTip(m_outputDir.isEmpty()
                                     ? QStringLiteral("Результат сохраняется в папку исходного файла.")
                                     : m_outputDirText);
    m_outputDirValue->setProperty("muted", m_outputDir.isEmpty());
    repolish(m_outputDirValue);
    m_outputResetButton->setVisible(!m_outputDir.isEmpty());
    m_outputResetButton->setEnabled(!m_busy && !m_outputDir.isEmpty());
    updateOutputDirElide();
}

void ActionForm::updateOutputDirElide()
{
    if (!m_outputDirValue)
        return;
    const int available = qMax(120, m_outputDirValue->width());
    m_outputDirValue->setText(m_outputDirValue->fontMetrics().elidedText(m_outputDirText, Qt::ElideMiddle,
                                                                         available));
}

void ActionForm::updateResultNameRow()
{
    const bool single = isSingleFile();
    m_resultNameLabel->setVisible(single);
    m_resultNameEdit->setVisible(single);
    m_batchNamesHint->setVisible(!single && !m_files.isEmpty());
    if (!single)
        return;
    const QString autoName = autoResultName();
    m_resultNameEdit->setPlaceholderText(autoName.isEmpty() ? QStringLiteral("автоматически")
                                                            : QStringLiteral("авто: %1").arg(autoName));
}

QString ActionForm::autoResultName() const
{
    if (m_files.isEmpty() || !m_operation.resolve)
        return {};
    core::ResolveContext ctx;
    ctx.info = m_files.first();
    ctx.values = values();
    const core::ResolveResult resolved = m_operation.resolve(ctx);
    if (!resolved.ok)
        return {};
    const QString ext = core::normalizeExt(resolved.outputExt);
    if (ext.isEmpty())
        return {};
    const QFileInfo info(m_files.first().path);
    QString base = info.completeBaseName();
    if (base.isEmpty())
        base = info.fileName();
    const QString suffix = core::normalizeExt(m_files.first().ext) == ext ? resolved.suffix : QString();
    return base + suffix + QLatin1Char('.') + ext;
}

QString ActionForm::previewCommandText() const
{
    if (m_files.isEmpty() || !m_operation.resolve)
        return {};
    const QVariantMap currentValues = values();
    core::ResolveContext ctx;
    ctx.info = m_files.first();
    ctx.values = currentValues;
    const core::ResolveResult resolved = m_operation.resolve(ctx);
    if (!resolved.ok) {
        if (m_operation.id == QStringLiteral("manual")) {
            if (currentValues.value(QStringLiteral("args")).toString().trimmed().isEmpty())
                return QStringLiteral("Введите аргументы, чтобы увидеть команду.");
            return QStringLiteral("Ошибка: %1").arg(resolved.error);
        }
        return QStringLiteral("Команда появится после заполнения обязательных полей.");
    }
    const QString ext = core::normalizeExt(resolved.outputExt);
    if (!core::isValidExt(ext))
        return QStringLiteral("Команда появится после исправления параметров.");

    const QFileInfo firstInfo(m_files.first().path);
    const QString dir = m_outputDir.isEmpty() ? firstInfo.absolutePath()
                                              : QDir::cleanPath(QDir(m_outputDir).absolutePath());
    QString resultName;
    if (isSingleFile() && !customName().isEmpty()) {
        resultName = customName();
        if (QFileInfo(resultName).suffix().isEmpty())
            resultName += QLatin1Char('.') + ext;
    } else {
        QString base = firstInfo.completeBaseName();
        if (base.isEmpty())
            base = firstInfo.fileName();
        const QString suffix =
            core::normalizeExt(m_files.first().ext) == ext ? resolved.suffix : QString();
        resultName = base + suffix + QLatin1Char('.') + ext;
    }

    core::BuildContext build;
    build.inputPath = QDir::cleanPath(firstInfo.absoluteFilePath());
    build.outputPath = QDir(dir).filePath(resultName);
    build.info = m_files.first();
    build.values = currentValues;
    const QStringList args = m_operation.buildArgs(build);
    if (args.isEmpty())
        return QStringLiteral("Команда появится после исправления параметров.");

    QStringList full;
    full << (m_ffmpegPath.isEmpty() ? QStringLiteral("ffmpeg") : m_ffmpegPath);
    full << core::ffmpegCommonArgs();
    full << args;
    return core::previewCommand(full);
}

void ActionForm::updatePreview()
{
    const QString text = previewCommandText();
    m_previewLabel->setText(text);
    emit commandPreviewChanged(text);
}

bool ActionForm::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        const int key = keyEvent->key();
        const Qt::KeyboardModifiers modifiers = keyEvent->modifiers();
        if ((key == Qt::Key_Return || key == Qt::Key_Enter) && modifiers.testFlag(Qt::ControlModifier)) {
            emit submitRequested();
            return true;
        }
        if (key == Qt::Key_Escape && modifiers == Qt::NoModifier) {
            emit backRequested();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ActionForm::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateOutputDirElide();
}

} // namespace ui
