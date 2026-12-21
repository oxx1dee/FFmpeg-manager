#include "ui/Theme.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QPalette>

namespace ui {

namespace {

struct Colors {
    const char* bg;
    const char* surface;
    const char* field;
    const char* border;
    const char* text;
    const char* muted;
    const char* accent;
    const char* error;
    const char* success;
};

Colors colorsFor(bool dark)
{
    if (dark) {
        return {"#1e1f22", "#2b2d30", "#35373b", "#45484d", "#e6e6e6",
                "#9aa0a6", "#4c8dff", "#ff6b6b", "#4caf7a"};
    }
    return {"#f5f6f8", "#ffffff", "#ffffff", "#d7dbe0", "#1f2328",
            "#667085", "#2563eb", "#d92d20", "#15803d"};
}

} // namespace

QString styleSheet(bool dark)
{
    const Colors c = colorsFor(dark);
    QString qss = QStringLiteral(R"QSS(
QWidget { color: @text; }
QWidget#mainRoot, QDialog { background-color: @bg; }
QFrame#card {
    background-color: @surface;
    border: 1px solid @border;
    border-radius: 8px;
}
QLabel { background: transparent; }
QLabel[muted="true"] { color: @muted; }
QLabel[error="true"] { color: @error; }
QLabel#appTitle { font-size: 15pt; font-weight: 700; }
QLabel#sectionTitle { font-size: 12pt; font-weight: 600; }
QLabel#dialogTitle { font-size: 13pt; font-weight: 600; }
QLabel#formTitle { font-size: 12pt; font-weight: 600; }
QLabel#commandPreview {
    background-color: @field;
    border: 1px solid @border;
    border-radius: 4px;
    padding: 4px 6px;
    color: @text;
}
QWidget#cropEditor {
    background-color: @field;
    border: 1px solid @border;
    border-radius: 6px;
}
QWidget#cropEditor:focus { border: 2px solid @accent; }
QWidget#cropEditor:disabled { background-color: @surface; border-color: @border; }
QScrollArea#formScroll, QScrollArea#formScroll > QWidget, QScrollArea#formScroll > QWidget > QWidget {
    background: transparent;
}
QLabel[state="done"], QLabel[state="success"] { color: @success; }
QLabel[state="error"] { color: @error; }
QLabel[state="running"] { color: @accent; }
QLabel[state="pending"], QLabel[state="canceled"] { color: @muted; }
QLineEdit, QPlainTextEdit, QTextEdit, QComboBox {
    combobox-popup: 0;
    background-color: @field;
    color: @text;
    border: 1px solid @border;
    border-radius: 4px;
    padding: 4px 6px;
    selection-background-color: @accent;
    selection-color: #ffffff;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus, QComboBox:focus {
    border: 2px solid @accent;
    padding: 3px 5px;
}
QComboBox QAbstractItemView {
    background-color: @surface;
    color: @text;
    border: 1px solid @border;
    selection-background-color: @accent;
    selection-color: #ffffff;
}
QLineEdit:disabled, QPlainTextEdit:disabled, QTextEdit:disabled, QComboBox:disabled {
    color: @muted;
}
QPushButton, QToolButton {
    background-color: @surface;
    color: @text;
    border: 1px solid @border;
    border-radius: 4px;
    padding: 5px 12px;
}
QPushButton:hover, QToolButton:hover { border-color: @accent; }
QPushButton:pressed, QToolButton:pressed { background-color: @field; }
QPushButton:focus, QToolButton:focus { border: 2px solid @accent; padding: 4px 11px; }
QPushButton:disabled, QToolButton:disabled { color: @muted; border-color: @border; }
QPushButton[primary="true"] {
    background-color: @accent;
    color: #ffffff;
    border-color: @accent;
    font-weight: 600;
}
QPushButton[primary="true"]:hover { border-color: @text; }
QPushButton[primary="true"]:focus { border: 2px solid @text; padding: 4px 11px; }
QPushButton[primary="true"]:disabled { background-color: @border; color: @muted; border-color: @border; }
QCheckBox { background: transparent; spacing: 6px; border: 2px solid transparent; border-radius: 4px; padding: 2px; }
QCheckBox:focus { border: 2px solid @accent; }
QListWidget {
    background-color: @field;
    border: 1px solid @border;
    border-radius: 4px;
    padding: 2px;
    outline: 0;
}
QListWidget:focus { border: 2px solid @accent; padding: 1px; }
QListWidget::item { padding: 4px 6px; border-radius: 3px; color: @text; background: transparent; }
QListWidget::item:hover { background-color: @surface; }
QListWidget::item:selected { background-color: @accent; color: #ffffff; }
QListWidget#actionList { background-color: @surface; }
QListWidget#actionList::item { padding: 6px 8px; }
QListWidget#progressList { background-color: @surface; }
QListWidget#progressList::item { padding: 0px; }
QListWidget#progressList::item:selected {
    background-color: @field;
    border: 1px solid @accent;
    color: @text;
}
QProgressBar {
    border: 1px solid @border;
    border-radius: 4px;
    background-color: @field;
    text-align: center;
    color: @text;
}
QProgressBar::chunk { background-color: @accent; border-radius: 3px; }
QProgressBar[state="success"]::chunk { background-color: @success; }
QProgressBar[state="error"]::chunk { background-color: @error; }
QProgressBar[state="canceled"]::chunk { background-color: @muted; }
QProgressBar[state="pending"]::chunk { background-color: @border; }
QScrollArea { border: none; background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar::handle:vertical { background: @border; border-radius: 5px; min-height: 20px; }
QToolTip {
    background-color: @surface;
    color: @text;
    border: 1px solid @border;
    padding: 4px;
}
)QSS");

    struct Token {
        const char* name;
        const char* value;
    };
    const Token tokens[] = {
        {"@bg", c.bg},        {"@surface", c.surface}, {"@field", c.field}, {"@border", c.border},
        {"@text", c.text},    {"@muted", c.muted},     {"@accent", c.accent}, {"@error", c.error},
        {"@success", c.success},
    };
    for (const Token& token : tokens)
        qss.replace(QLatin1String(token.name), QLatin1String(token.value));
    return qss;
}

void applyTheme(QApplication& app, bool dark)
{
    app.setStyle(QStringLiteral("Fusion"));

    QFont font = app.font();
    font.setFamily(QStringLiteral("Segoe UI"));
    font.setPointSize(10);
    app.setFont(font);

    const Colors c = colorsFor(dark);
    QPalette palette = app.palette();
    palette.setColor(QPalette::Window, QColor(c.bg));
    palette.setColor(QPalette::WindowText, QColor(c.text));
    palette.setColor(QPalette::Base, QColor(c.field));
    palette.setColor(QPalette::AlternateBase, QColor(c.surface));
    palette.setColor(QPalette::ToolTipBase, QColor(c.surface));
    palette.setColor(QPalette::ToolTipText, QColor(c.text));
    palette.setColor(QPalette::Text, QColor(c.text));
    palette.setColor(QPalette::Button, QColor(c.surface));
    palette.setColor(QPalette::ButtonText, QColor(c.text));
    palette.setColor(QPalette::BrightText, QColor(c.error));
    palette.setColor(QPalette::Highlight, QColor(c.accent));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, QColor(c.muted));
    palette.setColor(QPalette::Link, QColor(c.accent));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(c.muted));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(c.muted));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(c.muted));
    palette.setColor(QPalette::Disabled, QPalette::Base, QColor(c.surface));
    app.setPalette(palette);
    app.setStyleSheet(styleSheet(dark));
}

} // namespace ui
