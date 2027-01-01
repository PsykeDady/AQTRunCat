#pragma once

#include "backend.h"

#include "ui/menu.h"

#include <functional>
#include <memory>

namespace cutefish::ui {
class StatusItem;
class Window;
}

class PanelView;

// What a press on the bar item opens: a panel of metrics that looks and
// closes like Cutefish's own Battery and Sound panels (left button), and a
// menu (right button).
class Panel
{
public:
    Panel(cutefish::ui::StatusItem &item, Backend &backend);
    ~Panel();

    void toggle();
    void showMenu();
    // The metrics or the connection changed.
    void refresh();

    // Set when AQTRunCat started this program: what only it can do.
    std::function<void()> onDashboard;
    std::function<void()> onQuit;

private:
    void open();
    void close();
    void applySize();

    cutefish::ui::StatusItem &m_item;
    Backend &m_backend;
    std::unique_ptr<cutefish::ui::Window> m_window;
    PanelView *m_view = nullptr; // in m_window
    cutefish::ui::Menu m_menu;
};
