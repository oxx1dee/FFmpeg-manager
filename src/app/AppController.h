#pragma once

#include <QObject>
#include <QStringList>

namespace ui {
class MainWindow;
}

namespace app {

class AppController : public QObject {
    Q_OBJECT

public:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    ui::MainWindow* window() const;

    void loadInitialFiles(const QStringList& paths);

public slots:
    void showWindow();
    void openFiles(const QStringList& paths);

private:
    ui::MainWindow* m_window = nullptr;
};

} // namespace app
