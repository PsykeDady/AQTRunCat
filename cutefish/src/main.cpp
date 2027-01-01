// AQTRunCat in Cutefish's menu bar, as a native status item
// (cutefish-status-item-v1). It is there while this program runs.
//
// --managed: started by the tray application (src/app/cutefishbar.h), which
// reads a word per line from the standard output: "ready" (the item is
// shown), "dashboard" and "quit" (the user asks for them), and writes what to
// show next to the runner to the standard input (content.h).

#include "backend.h"
#include "content.h"
#include "panel.h"
#include "runnerview.h"

#include "ui/application.h"
#include "ui/status_item.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {

void tell(const char *word)
{
    std::printf("%s\n", word);
    std::fflush(stdout);
}

} // namespace

int main(int argc, char **argv)
{
    int maxFps = 0;
    bool managed = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--max-fps") == 0 && i + 1 < argc && std::atoi(argv[i + 1]) > 0) {
            maxFps = std::atoi(argv[++i]);
            continue;
        }
        if (std::strcmp(argv[i], "--managed") == 0) {
            managed = true;
            continue;
        }
        const bool help = std::strcmp(argv[i], "--help") == 0;
        std::fprintf(help ? stdout : stderr, "Usage: aqtruncat-cutefish [--max-fps N] [--managed]\n");
        return help ? 0 : 2;
    }

    cutefish::ui::Application application(argc, argv);
    application.setApplicationId("aqtruncat");
    if (!cutefish::ui::StatusItem::isSupported()) {
        std::fprintf(stderr, "aqtruncat-cutefish: this compositor has no native status items\n");
        return 3;
    }
    if (!application.sessionBus()) {
        std::fprintf(stderr, "aqtruncat-cutefish: no session bus\n");
        return 1;
    }

    cutefish::ui::StatusItem item;
    item.setIdentifier("aqtruncat");
    auto content = std::make_unique<RunnerView>(item, maxFps);
    RunnerView &view = *content;
    item.setContentView(std::move(content));
    item.onAppearanceChanged = [&view] { view.barChanged(); };

    Backend backend(application.sessionBus());
    backend.onFps = [&view](int fps) { view.setFps(fps); };
    backend.onRunner = [&view](const Runner &runner) { view.setRunner(runner); };

    Panel panel(item, backend);
    std::unique_ptr<ContentReader> reader;
    if (managed) {
        reader = std::make_unique<ContentReader>(application.loop());
        reader->onContent = [&view](const BarContent &content) { view.setContent(content); };
        reader->onClosed = [&application] { application.quit(); };
        panel.onDashboard = [] { tell("dashboard"); };
        panel.onQuit = [] { tell("quit"); };
    }
    view.onPressed = [&panel] { panel.toggle(); };
    view.onMenuRequested = [&panel] { panel.showMenu(); };
    backend.onMetrics = [&panel] { panel.refresh(); };
    backend.start();

    // The first configuration: the bar took the item.
    item.onConfigured = [&view, managed, told = false]() mutable {
        view.barChanged();
        if (managed && !told)
            tell("ready");
        told = true;
    };
    item.show();
    return application.run();
}
