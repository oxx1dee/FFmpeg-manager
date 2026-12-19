#pragma once

#include <QString>

class QApplication;

namespace ui {

QString styleSheet(bool dark);
void applyTheme(QApplication& app, bool dark);

} // namespace ui
