#include "app/AppController.h"

#include "ui/MainWindow.h"

namespace app {

AppController::AppController(QObject* parent) : QObject(parent)
{
    m_window = new ui::MainWindow();
}

AppController::~AppController()
{
    delete m_window;
    m_window = nullptr;
}

ui::MainWindow* AppController::window() const
{
    return m_window;
}

void AppController::loadInitialFiles(const QStringList& paths)
{
    showWindow();
    if (!paths.isEmpty() && m_window)
        m_window->addFiles(paths);
}

void AppController::showWindow()
{
    if (!m_window)
        return;
    m_window->show();
    if (m_window->isMinimized())
        m_window->showNormal();
    m_window->raise();
    m_window->activateWindow();
}

void AppController::openFiles(const QStringList& paths)
{
    if (!m_window)
        return;
    m_window->addFiles(paths);
    showWindow();
}

} // namespace app
