#include "ui/ActionForm.h"

#include "core/JobPlanner.h"
#include "core/OutputNaming.h"
#include "core/TimeUtils.h"
#include "ui/CropEditor.h"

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
#include <QSignalBlocker>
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

QString trimmedPercent(double value)
{
    QString text = QString::number(value, 'f', 1);
    if (text.endsWith(QStringLiteral(".0")))
        text.chop(2);
    return text;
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
                              const core::FfmpegInfo& ffmpeg)
{
    m_operation = operation;
    m_files = files;
    m_ffmpeg = ffmpeg;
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
    m_cropMode.clear();
    m_cropModeCombo = nullptr;
    m_cropModeHint = nullptr;
    m_cropVisualFields = nullptr;
    m_cropPreviewLabel = nullptr;
    m_cropEditor = nullptr;
    m_cropAspectCombo = nullptr;
    m_cropResetButton = nullptr;
    m_cropInfoLabel = nullptr;
    m_cropManualFields = nullptr;
    m_cropPreviewLoaded = false;
    m_cropPreviewAvailable = false;
    m_cropPreviewError.clear();
    while (QLayoutItem* item = m_fieldsSlot->takeAt(0)) {
        if (QWidget* widget = item->widget())
            delete widget;
        delete item;
    }
    if (m_operation.fields.isEmpty())
        return;

    auto* host = new QWidget(this);
    if (isImageCrop()) {
        buildCropFields(host);
    } else {
        QList<core::FieldSpec> fields = m_operation.fields;
        for (core::FieldSpec& spec : fields) {
            if (spec.key != QStringLiteral("backend") || spec.kind != core::FieldKind::Choice)
                continue;
            if (m_ffmpeg.hasLibplacebo) {
                spec.hint = QStringLiteral("Стандартный Lanczos работает всегда; libplacebo использует GPU через "
                                           "Vulkan и требует полной сборки ffmpeg и рабочего Vulkan.");
            } else {
                QStringList available;
                for (const QString& choice : spec.choices) {
                    if (!choice.contains(QStringLiteral("libplacebo")))
                        available.append(choice);
                }
                spec.choices = available;
                spec.hint = QStringLiteral(
                    "Встроенное увеличение Lanczos (фильтр scale); работает на любой сборке ffmpeg.");
            }
        }
        auto* form = new QFormLayout(host);
        form->setContentsMargins(0, 0, 0, 0);
        form->setHorizontalSpacing(12);
        form->setVerticalSpacing(4);
        form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        addFieldRows(form, host, fields, false);
    }

    m_fieldsSlot->addWidget(host);
    if (isImageCrop())
        setupTabOrder();
    applyBusyState();
}

void ActionForm::addFieldRows(QFormLayout* form, QWidget* host, const QList<core::FieldSpec>& fields,
                              bool cropManual)
{
    for (int fieldIndex = 0; fieldIndex < fields.size(); ++fieldIndex) {
        const core::FieldSpec& spec = fields.at(fieldIndex);
        if (spec.key == QStringLiteral("width") && fieldIndex + 1 < fields.size()) {
            const core::FieldSpec& heightSpec = fields.at(fieldIndex + 1);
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
                widthEntry.cropManual = cropManual;
                m_entries.append(widthEntry);
                FieldEntry heightEntry;
                heightEntry.spec = heightSpec;
                heightEntry.lineEdit = heightEdit;
                heightEntry.container = heightEdit;
                heightEntry.cropManual = cropManual;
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
        entry.cropManual = cropManual;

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
}

bool ActionForm::isImageCrop() const
{
    return m_operation.id == QStringLiteral("image_crop");
}

bool ActionForm::isCropVisualMode() const
{
    return m_cropMode == QStringLiteral("pixels") || m_cropMode == QStringLiteral("relative");
}

QLineEdit* ActionForm::lineEditForField(const QString& key) const
{
    for (const FieldEntry& entry : m_entries) {
        if (entry.spec.key == key)
            return entry.lineEdit;
    }
    return nullptr;
}

void ActionForm::buildCropFields(QWidget* host)
{
    auto* layout = new QVBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto* modeForm = new QFormLayout();
    modeForm->setContentsMargins(0, 0, 0, 0);
    modeForm->setHorizontalSpacing(12);
    modeForm->setVerticalSpacing(4);
    modeForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    m_cropModeCombo = new QComboBox(host);
    m_cropModeCombo->setObjectName(QStringLiteral("field_cropMode"));
    if (isSingleFile()) {
        m_cropModeCombo->addItem(QStringLiteral("Рамка на превью"), QStringLiteral("pixels"));
        m_cropModeCombo->addItem(QStringLiteral("Ручной ввод (пиксели)"), QStringLiteral("manual"));
        m_cropModeCombo->setCurrentIndex(0);
        m_cropMode = QStringLiteral("pixels");
    } else {
        m_cropModeCombo->addItem(QStringLiteral("Рамка: одинаковые пиксели"), QStringLiteral("pixels"));
        m_cropModeCombo->addItem(QStringLiteral("Рамка: пропорционально"), QStringLiteral("relative"));
        m_cropModeCombo->addItem(QStringLiteral("Ручной ввод (пиксели)"), QStringLiteral("manual"));
        m_cropModeCombo->setCurrentIndex(2);
        m_cropMode = QStringLiteral("manual");
    }
    m_cropModeCombo->setToolTip(QStringLiteral("Способ задания области обрезки."));
    m_cropModeCombo->installEventFilter(this);
    connect(m_cropModeCombo, &QComboBox::currentIndexChanged, this, &ActionForm::onCropModeChanged);
    modeForm->addRow(QStringLiteral("Способ обрезки"), m_cropModeCombo);

    m_cropModeHint = new QLabel(host);
    m_cropModeHint->setObjectName(QStringLiteral("cropModeHint"));
    m_cropModeHint->setProperty("muted", true);
    m_cropModeHint->setWordWrap(true);
    modeForm->addRow(QString(), m_cropModeHint);
    layout->addLayout(modeForm);

    m_cropVisualFields = new QWidget(host);
    m_cropVisualFields->setObjectName(QStringLiteral("cropVisualFields"));
    auto* visualLayout = new QVBoxLayout(m_cropVisualFields);
    visualLayout->setContentsMargins(0, 0, 0, 0);
    visualLayout->setSpacing(4);

    m_cropPreviewLabel = new QLabel(m_cropVisualFields);
    m_cropPreviewLabel->setObjectName(QStringLiteral("cropPreviewLabel"));
    m_cropPreviewLabel->setWordWrap(true);
    visualLayout->addWidget(m_cropPreviewLabel);

    m_cropEditor = new CropEditor(m_cropVisualFields);
    m_cropEditor->installEventFilter(this);
    connect(m_cropEditor, &CropEditor::cropRectChanged, this, &ActionForm::onCropEdited);
    visualLayout->addWidget(m_cropEditor);

    auto* aspectRow = new QHBoxLayout();
    aspectRow->setContentsMargins(0, 0, 0, 0);
    aspectRow->setSpacing(6);
    auto* aspectLabel = new QLabel(QStringLiteral("Пропорции"), m_cropVisualFields);
    m_cropAspectCombo = new QComboBox(m_cropVisualFields);
    m_cropAspectCombo->setObjectName(QStringLiteral("cropAspectCombo"));
    m_cropAspectCombo->addItems({QStringLiteral("Свободно"), QStringLiteral("Исходное"),
                                 QStringLiteral("1:1"), QStringLiteral("4:3"), QStringLiteral("3:2"),
                                 QStringLiteral("16:9"), QStringLiteral("9:16")});
    m_cropAspectCombo->setCurrentIndex(0);
    m_cropAspectCombo->setToolTip(QStringLiteral("Пропорции рамки обрезки."));
    m_cropAspectCombo->installEventFilter(this);
    aspectLabel->setBuddy(m_cropAspectCombo);
    connect(m_cropAspectCombo, &QComboBox::currentIndexChanged, this, &ActionForm::onCropAspectChanged);
    aspectRow->addWidget(aspectLabel);
    aspectRow->addWidget(m_cropAspectCombo);
    aspectRow->addStretch(1);

    m_cropResetButton = new QPushButton(QStringLiteral("Сбросить"), m_cropVisualFields);
    m_cropResetButton->setObjectName(QStringLiteral("cropResetButton"));
    m_cropResetButton->setToolTip(QStringLiteral("Вернуть всю картинку и свободные пропорции."));
    m_cropResetButton->setAutoDefault(false);
    m_cropResetButton->installEventFilter(this);
    connect(m_cropResetButton, &QPushButton::clicked, this, &ActionForm::onCropResetClicked);
    aspectRow->addWidget(m_cropResetButton);
    visualLayout->addLayout(aspectRow);

    m_cropInfoLabel = new QLabel(m_cropVisualFields);
    m_cropInfoLabel->setObjectName(QStringLiteral("cropInfoLabel"));
    m_cropInfoLabel->setWordWrap(true);
    visualLayout->addWidget(m_cropInfoLabel);
    layout->addWidget(m_cropVisualFields);

    m_cropManualFields = new QWidget(host);
    m_cropManualFields->setObjectName(QStringLiteral("cropManualFields"));
    auto* manualForm = new QFormLayout(m_cropManualFields);
    manualForm->setContentsMargins(0, 0, 0, 0);
    manualForm->setHorizontalSpacing(12);
    manualForm->setVerticalSpacing(4);
    manualForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    addFieldRows(manualForm, m_cropManualFields, m_operation.fields, true);
    layout->addWidget(m_cropManualFields);

    const bool previousUpdating = m_updatingCropMode;
    m_updatingCropMode = true;
    updateCropModeUi(true);
    m_updatingCropMode = previousUpdating;
}

void ActionForm::setupTabOrder()
{
    QList<QWidget*> order;
    order << m_outputResetButton << m_outputBrowseButton;
    if (isImageCrop() && m_cropModeCombo) {
        order << m_cropModeCombo << m_cropEditor << m_cropAspectCombo << m_cropResetButton;
        for (const FieldEntry& entry : m_entries) {
            if (entry.cropManual && entry.lineEdit)
                order << entry.lineEdit;
        }
    } else {
        for (const FieldEntry& entry : m_entries) {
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
            if (target)
                order << target;
        }
    }
    order << m_resultNameEdit << m_backButton << m_submitButton;
    QList<QWidget*> valid;
    for (QWidget* widget : order) {
        if (widget)
            valid.append(widget);
    }
    for (int i = 1; i < valid.size(); ++i)
        QWidget::setTabOrder(valid.at(i - 1), valid.at(i));
}

void ActionForm::updateCropModeUi(bool ensurePreview)
{
    if (!isImageCrop() || !m_cropVisualFields || !m_cropManualFields)
        return;
    const bool visual = isCropVisualMode();
    m_cropVisualFields->setVisible(visual);
    m_cropManualFields->setVisible(!visual);
    if (m_cropModeHint) {
        QString hint;
        if (m_cropMode == QStringLiteral("relative")) {
            hint = QStringLiteral(
                "Рамка задаётся пропорционально каждому файлу: доли краёв пересчитываются по его размерам.");
        } else if (m_cropMode == QStringLiteral("manual")) {
            hint = QStringLiteral("Ручной ввод: ширина, высота и отступы X/Y в пикселях.");
        } else if (m_files.size() > 1) {
            hint = QStringLiteral("Рамка: одинаковые пиксели для всех файлов; меньшие файлы могут получить "
                                  "ошибку, если область не помещается.");
        } else {
            hint = QStringLiteral("Перетащите рамку или её ручки на превью; стрелки двигают рамку на 1 px, "
                                  "Shift+стрелки меняют размер.");
        }
        m_cropModeHint->setText(hint);
    }
    if (!visual)
        return;
    if (ensurePreview)
        ensureCropPreviewLoaded();
    updateCropPreviewLabel();
    updateCropInfoLabel();
}

void ActionForm::ensureCropPreviewLoaded()
{
    if (!isImageCrop() || m_cropPreviewLoaded || !m_cropEditor)
        return;
    m_cropPreviewLoaded = true;
    m_cropPreviewAvailable = false;
    m_cropPreviewError.clear();
    if (m_files.isEmpty()) {
        m_cropPreviewError = QStringLiteral("Файл для превью не выбран.");
    } else {
        const core::MediaInfo& first = m_files.first();
        if (first.width <= 0 || first.height <= 0) {
            m_cropPreviewError = QStringLiteral("Не удалось определить размеры изображения для превью.");
        } else {
            QString error;
            const QImage image =
                loadCropPreviewImage(first.path, m_ffmpeg.ffmpegPath, QSize(first.width, first.height), &error);
            if (image.isNull()) {
                m_cropPreviewError =
                    error.isEmpty() ? QStringLiteral("Не удалось загрузить превью изображения.") : error;
            } else {
                m_cropEditor->setPreview(image, QSize(first.width, first.height));
                m_cropPreviewAvailable = true;
                if (m_cropAspectCombo) {
                    const QSignalBlocker blocker(m_cropAspectCombo);
                    m_cropAspectCombo->setCurrentIndex(0);
                }
            }
        }
    }
    if (!m_cropPreviewAvailable)
        m_cropEditor->setError(m_cropPreviewError);
}

void ActionForm::updateCropPreviewLabel()
{
    if (!m_cropPreviewLabel)
        return;
    if (!m_cropPreviewAvailable) {
        if (!isCropVisualMode())
            return;
        m_cropPreviewLabel->setText(m_cropPreviewError.isEmpty() ? QStringLiteral("Превью недоступно.")
                                                                 : m_cropPreviewError);
        return;
    }
    if (m_files.isEmpty()) {
        m_cropPreviewLabel->clear();
        return;
    }
    const core::MediaInfo& first = m_files.first();
    const QString name = QFileInfo(first.path).fileName();
    const QString suffix = m_files.size() > 1 ? QStringLiteral(" (первый файл)") : QString();
    m_cropPreviewLabel->setText(QStringLiteral("Превью: %1%2 · %3×%4 px")
                                    .arg(name, suffix)
                                    .arg(first.width)
                                    .arg(first.height));
}

void ActionForm::updateCropInfoLabel()
{
    if (!m_cropInfoLabel)
        return;
    if (!isCropVisualMode() || !m_cropPreviewAvailable || !m_cropEditor || !m_cropEditor->hasPreview()
        || m_cropEditor->cropRect().isEmpty() || m_files.isEmpty()) {
        m_cropInfoLabel->clear();
        return;
    }
    const QRect rect = m_cropEditor->cropRect();
    QString text = QStringLiteral("%1×%2 px · X %3, Y %4")
                       .arg(rect.width())
                       .arg(rect.height())
                       .arg(rect.x())
                       .arg(rect.y());
    const core::MediaInfo& first = m_files.first();
    if (m_cropMode == QStringLiteral("relative") && first.width > 0 && first.height > 0) {
        text += QStringLiteral(" · %1% × %2% · X %3%, Y %4%")
                    .arg(trimmedPercent(100.0 * rect.width() / first.width))
                    .arg(trimmedPercent(100.0 * rect.height() / first.height))
                    .arg(trimmedPercent(100.0 * rect.x() / first.width))
                    .arg(trimmedPercent(100.0 * rect.y() / first.height));
    }
    m_cropInfoLabel->setText(text);
}

void ActionForm::copyEditorFrameToManualFields()
{
    if (!m_cropEditor || !m_cropEditor->hasPreview())
        return;
    const QRect rect = m_cropEditor->cropRect();
    if (rect.isEmpty())
        return;
    auto setField = [this](const QString& key, int value) {
        if (QLineEdit* edit = lineEditForField(key))
            edit->setText(QString::number(value));
    };
    setField(QStringLiteral("width"), rect.width());
    setField(QStringLiteral("height"), rect.height());
    setField(QStringLiteral("x"), rect.x());
    setField(QStringLiteral("y"), rect.y());
}

void ActionForm::applyManualFieldsToEditor()
{
    if (!m_cropEditor || !m_cropEditor->hasPreview() || m_files.isEmpty())
        return;
    const core::MediaInfo& first = m_files.first();
    if (first.width <= 0 || first.height <= 0)
        return;
    auto readField = [this](const QString& key, bool allowEmpty, int fallback, int* out) {
        QLineEdit* edit = lineEditForField(key);
        if (!edit)
            return false;
        const QString raw = edit->text().trimmed();
        if (raw.isEmpty()) {
            if (!allowEmpty)
                return false;
            *out = fallback;
            return true;
        }
        bool ok = false;
        const int value = raw.toInt(&ok);
        if (!ok)
            return false;
        *out = value;
        return true;
    };
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
    if (!readField(QStringLiteral("width"), false, 0, &width)
        || !readField(QStringLiteral("height"), false, 0, &height)
        || !readField(QStringLiteral("x"), true, 0, &x)
        || !readField(QStringLiteral("y"), true, 0, &y))
        return;
    if (width < 1 || width > 16384 || height < 1 || height > 16384 || x < 0 || x > 16384 || y < 0
        || y > 16384)
        return;
    if (x + width > first.width || y + height > first.height)
        return;
    const QSignalBlocker blocker(m_cropEditor);
    m_cropEditor->setCropRect(QRect(x, y, width, height));
}

void ActionForm::onCropModeChanged(int index)
{
    if (!isImageCrop() || !m_cropModeCombo || m_busy || m_updatingCropMode)
        return;
    const QString newMode = m_cropModeCombo->itemData(index).toString();
    if (newMode.isEmpty() || newMode == m_cropMode)
        return;
    const QString oldMode = m_cropMode;
    const bool oldVisual = oldMode != QStringLiteral("manual");
    const bool newVisual = newMode != QStringLiteral("manual");
    m_updatingCropMode = true;
    m_cropMode = newMode;
    if (oldVisual && !newVisual)
        copyEditorFrameToManualFields();
    updateCropModeUi(newVisual);
    if (!oldVisual && newVisual)
        applyManualFieldsToEditor();
    m_updatingCropMode = false;
    updateCropPreviewLabel();
    updateCropInfoLabel();
    onFieldEdited();
}

void ActionForm::onCropAspectChanged(int index)
{
    if (!isImageCrop() || m_busy || m_updatingCropMode || !m_cropEditor)
        return;
    double ratio = 0.0;
    if (index == 1) {
        if (!m_files.isEmpty() && m_files.first().width > 0 && m_files.first().height > 0)
            ratio = double(m_files.first().width) / double(m_files.first().height);
    } else if (index == 2) {
        ratio = 1.0;
    } else if (index == 3) {
        ratio = 4.0 / 3.0;
    } else if (index == 4) {
        ratio = 3.0 / 2.0;
    } else if (index == 5) {
        ratio = 16.0 / 9.0;
    } else if (index == 6) {
        ratio = 9.0 / 16.0;
    }
    {
        const QSignalBlocker blocker(m_cropEditor);
        m_cropEditor->setAspectRatio(ratio);
    }
    updateCropInfoLabel();
    onFieldEdited();
}

void ActionForm::onCropResetClicked()
{
    if (!isImageCrop() || m_busy || m_updatingCropMode || !m_cropEditor)
        return;
    {
        const QSignalBlocker blocker(m_cropEditor);
        m_cropEditor->resetCrop();
    }
    if (m_cropAspectCombo) {
        const QSignalBlocker blocker(m_cropAspectCombo);
        m_cropAspectCombo->setCurrentIndex(0);
    }
    updateCropInfoLabel();
    onFieldEdited();
}

void ActionForm::onCropEdited()
{
    if (m_busy)
        return;
    updateCropInfoLabel();
    if (m_updatingCropMode)
        return;
    onFieldEdited();
}

QVariantMap ActionForm::values() const
{
    QVariantMap map;
    if (isImageCrop()) {
        map.insert(QStringLiteral("cropMode"), m_cropMode);
        if (isCropVisualMode()) {
            if (!m_cropPreviewAvailable || !m_cropEditor || !m_cropEditor->hasPreview())
                return map;
            const QRect rect = m_cropEditor->cropRect();
            if (m_cropMode == QStringLiteral("relative")) {
                if (m_files.isEmpty())
                    return map;
                const core::MediaInfo& first = m_files.first();
                if (first.width <= 0 || first.height <= 0)
                    return map;
                map.insert(QStringLiteral("relLeft"),
                           QString::number(double(rect.x()) / double(first.width), 'f', 12));
                map.insert(QStringLiteral("relTop"),
                           QString::number(double(rect.y()) / double(first.height), 'f', 12));
                map.insert(QStringLiteral("relRight"),
                           QString::number(double(rect.x() + rect.width()) / double(first.width), 'f', 12));
                map.insert(QStringLiteral("relBottom"),
                           QString::number(double(rect.y() + rect.height()) / double(first.height), 'f', 12));
            } else {
                map.insert(QStringLiteral("width"), QString::number(rect.width()));
                map.insert(QStringLiteral("height"), QString::number(rect.height()));
                map.insert(QStringLiteral("x"), QString::number(rect.x()));
                map.insert(QStringLiteral("y"), QString::number(rect.y()));
            }
            return map;
        }
    }
    for (const FieldEntry& entry : m_entries) {
        if (isImageCrop() && isCropVisualMode() && entry.cropManual)
            continue;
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
    if (isImageCrop() && isCropVisualMode()
        && (!m_cropPreviewAvailable || !m_cropEditor || !m_cropEditor->hasPreview())) {
        const QString detail =
            m_cropPreviewError.isEmpty() ? QStringLiteral("Превью недоступно.") : m_cropPreviewError;
        return fail(QStringLiteral("Превью недоступно: %1 Выберите «Ручной ввод (пиксели)».").arg(detail));
    }

    for (const FieldEntry& entry : m_entries) {
        if (isImageCrop() && isCropVisualMode() && entry.cropManual)
            continue;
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
    if (m_cropModeCombo)
        m_cropModeCombo->setEnabled(!m_busy);
    if (m_cropVisualFields)
        m_cropVisualFields->setEnabled(!m_busy);
    if (m_cropManualFields)
        m_cropManualFields->setEnabled(!m_busy);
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
    if (isImageCrop() && isCropVisualMode()) {
        if (m_cropEditor && m_cropPreviewAvailable && m_cropEditor->hasPreview()) {
            m_cropEditor->setFocus(Qt::OtherFocusReason);
            return;
        }
        if (m_cropModeCombo) {
            m_cropModeCombo->setFocus(Qt::OtherFocusReason);
            return;
        }
    }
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
    if (m_busy || m_updatingCropMode)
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
    if (isImageCrop() && isCropVisualMode()
        && (!m_cropPreviewAvailable || !m_cropEditor || !m_cropEditor->hasPreview())) {
        const QString detail =
            m_cropPreviewError.isEmpty() ? QStringLiteral("Превью недоступно.") : m_cropPreviewError;
        return QStringLiteral("Ошибка: %1").arg(detail);
    }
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
    full << (m_ffmpeg.ffmpegPath.isEmpty() ? QStringLiteral("ffmpeg") : m_ffmpeg.ffmpegPath);
    full << core::ffmpegCommonArgs();
    full << args;
    return core::previewCommand(full);
}

void ActionForm::updatePreview()
{
    if (isImageCrop()) {
        updateCropPreviewLabel();
        updateCropInfoLabel();
    }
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
