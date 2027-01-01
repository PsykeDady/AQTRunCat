#include "trayapp.h"

#include "api/backendclient.h"
#include "applicationquit.h"
#include "appsettings.h"
#include "cinnamonpaneltheme.h"
#include "cli/runnercommands.h"
#include "cutefishbar.h"
#include "dashboardwindow.h"
#include "hoversummary.h"
#include "logging.h"
#include "metricsbarmodel.h"
#include "metricsbarpresenter.h"
#include "providerintegration.h"
#include "runner/runneranimator.h"
#include "runpreferences.h"
#include "runnerpresentation.h"
#include "runnerselection.h"
#include "settingswindow.h"
#include "settingsactivation.h"
#include "snapshotthrottle.h"
#include "symbolictrayicons.h"
#include "traypresenter.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <csignal>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <optional>
#include <sys/socket.h>
#include <unistd.h>

namespace {

int signalPipe[2] = {-1, -1};

void onUnixSignal(int)
{
    const char c = 1;
    [[maybe_unused]] const auto n = ::write(signalPipe[1], &c, 1);
}

} // namespace

int runTrayApplication(QApplication &app, const aqtruncat::RunnerService &runners, const RunOptions &options)
{
    if (options.verbose)
        QLoggingCategory::setFilterRules(QStringLiteral("aqtruncat.*.debug=true"));

    QStringList discoveryNotes;
    runners.entries(&discoveryNotes);
    for (const QString &note : std::as_const(discoveryNotes))
        qCInfo(lcRunner).noquote() << note;

    aqtruncat::AppSettings settings(options.defaultRunnerId);
    const aqtruncat::EffectiveRunPreferences preferences =
        aqtruncat::resolveRunPreferences(options.runnerId, options.fixedFps, settings);
    const bool cliRunnerOverride = preferences.runnerFromCommandLine;
    const QString requestedRunner = preferences.runnerId;

    QElapsedTimer loadTime;
    loadTime.start();
    StartupRunnerSelection startup = selectStartupRunner(runners, requestedRunner,
                                                         options.defaultRunnerId, cliRunnerOverride);
    aqtruncat::RunnerChoice choice = std::move(startup.choice);
    if (startup.repairPersistedRunner)
        settings.setRunnerId(choice.runner->id);
    for (const QString &note : std::as_const(choice.notes))
        qCWarning(lcRunner).noquote() << note;
    if (!choice.runner) {
        // Straight to stderr: Qt logging may go to journald.
        std::fprintf(stderr, "aqtruncat: %s\n", qPrintable(choice.error));
        if (choice.errorKind == aqtruncat::RunnerError::NotFound)
            std::fprintf(stderr, "Run \"aqtruncat runner list\" to see the available runners.\n");
        return aqtruncat::cli::exitCodeFor(choice.errorKind);
    }
    aqtruncat::Runner activeRunner = std::move(*choice.runner);
    qCInfo(lcRunner).noquote() << QStringLiteral("runner \"%1\" (%2, %3 frames, %4x%5, %6) loaded in %7 ms")
                                      .arg(activeRunner.id, aqtruncat::sourceName(activeRunner.source))
                                      .arg(activeRunner.frames.size())
                                      .arg(activeRunner.frameSize.width())
                                      .arg(activeRunner.frameSize.height())
                                      .arg(activeRunner.monochrome ? QStringLiteral("monochrome") : QStringLiteral("color"))
                                      .arg(loadTime.elapsed());
    for (const QString &warning : activeRunner.warnings)
        qCWarning(lcRunner).noquote() << QStringLiteral("runner \"%1\": %2").arg(activeRunner.id, warning);

    if (!QSystemTrayIcon::isSystemTrayAvailable())
        qWarning("no system tray available yet; the icon appears when one is");
    QApplication::setQuitOnLastWindowClosed(false);

    // Before the presenters: their first icons already use the colour.
    CinnamonPanelTheme panelTheme;
    // Sinty: white is its panel's text colour except over a bright wallpaper;
    // for what cannot be a symbolic icon (Metrics Bar).
    setPanelTextColour(symbolictray::supported(qgetenv("XDG_CURRENT_DESKTOP")) ? QColor(Qt::white)
                                                                             : panelTheme.textColour());
    TrayPresenter tray;
    const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    // F4.1: the metrics, Custom Metrics (with the Claude Code/Codex
    // adapters), the runner speed and autostart live in the backend
    // (aqtruncatd); this frontend only presents them. The backend is
    // D-Bus activated, or started from next to this executable.
    BackendClient::Options backendOptions;
    const QFileInfo backendExecutable(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("aqtruncatd")));
    if (backendExecutable.isFile() && backendExecutable.isExecutable())
        backendOptions.backendExecutable = backendExecutable.absoluteFilePath();
    BackendClient backend(backendOptions);
    DashboardWindow dashboard(home.toStdString());
    auto applyMetricVisibility = [&settings, &dashboard](MetricsBarModel *bar = nullptr) {
        dashboard.setBuiltInMetricVisibility(settings.showCpuTemperature(), settings.showGpuMemory(),
                                             settings.showGpuTemperature(), settings.showFps());
        if (bar)
            bar->setMetricVisibility(settings.showCpuTemperature(), settings.showGpuMemory(),
                                     settings.showGpuTemperature(), settings.showFps());
    };
    applyMetricVisibility();
    QObject::connect(&settings, &aqtruncat::AppSettings::displaySettingsChanged, &dashboard,
                     [&] { applyMetricVisibility(); });
    SnapshotThrottle dashboardUpdates(settings.dashboardRefreshSeconds());
    aqtruncat::RunnerAnimator animator;
    QObject::connect(&animator, &aqtruncat::RunnerAnimator::frameChanged, &tray, &TrayPresenter::showFrame);
    QObject::connect(&backend, &BackendClient::systemSnapshot, &dashboardUpdates, &SnapshotThrottle::submit);
    QObject::connect(&dashboardUpdates, &SnapshotThrottle::snapshotReady, &dashboard, &DashboardWindow::updateSnapshot);
    QObject::connect(&backend, &CustomMetricsModel::sourcesChanged, &dashboard, &DashboardWindow::updateCustomMetrics);
    // v2F1.7: an icon clicked asks the backend for a fresh sample; the
    // values come back to every frontend with the usual updates.
    QObject::connect(&dashboard, &DashboardWindow::refreshRequested, &backend, &CustomMetricsModel::refreshMetric);
    QObject::connect(&backend, &CustomMetricsModel::refreshFinished, &dashboard, &DashboardWindow::showRefreshResult);
    // One settings file: whatever the backend reports changed is re-read.
    QObject::connect(&backend, &BackendClient::settingsChanged, &settings, &aqtruncat::AppSettings::reload);
    QObject::connect(&tray, &TrayPresenter::dashboardToggleRequested, &dashboard, &DashboardWindow::toggleVisible);
    QObject::connect(&dashboard, &DashboardWindow::visibilityChanged, &tray, &TrayPresenter::setDashboardVisible);
    tray.setRunner(activeRunner);
    animator.setSequence(activeRunner.sequence);

    // F6: hover summary (CPU, RAM, swap) from the snapshots the backend
    // already sends; nothing is sampled for it. A lost backend says so
    // instead of showing values that are no longer current.
    std::optional<aqtruncat::metrics::SystemMetricsSnapshot> hoverSnapshot;
    auto hoverConnection = aqtruncat::hover::Connection::Connecting;
    auto updateHoverSummary = [&] {
        tray.setSummary(aqtruncat::hover::summaryLines(hoverConnection, hoverSnapshot ? &*hoverSnapshot : nullptr));
    };
    updateHoverSummary();
    QObject::connect(&backend, &BackendClient::connectionChanged, &tray, [&](bool connected) {
        hoverConnection = connected ? aqtruncat::hover::Connection::Connected : aqtruncat::hover::Connection::Unavailable;
        updateHoverSummary();
    });
    QObject::connect(&backend, &BackendClient::systemSnapshot, &tray,
                     [&](const aqtruncat::metrics::SystemMetricsSnapshot &snapshot) {
                         hoverSnapshot = snapshot;
                         updateHoverSummary();
                     });

    // Metrics Bar: separate tray items fed by the same snapshots. The runner
    // item above is registered first, so hosts list the bar after it.
    MetricsBarModel metricsBar(home.toStdString());
    MetricsBarPresenter metricsBarTray;
    QObject::connect(&panelTheme, &CinnamonPanelTheme::textColourChanged, &metricsBarTray, [&] {
        setPanelTextColour(panelTheme.textColour());
        tray.rebuildIcons();
        metricsBarTray.rerenderAll();
    });
    auto applyMetricsBarSettings = [&settings, &metricsBar] {
        metricsBar.setConfiguration(settings.metricsBarEnabled(), settings.metricsBarItems());
        metricsBar.setMetricVisibility(settings.showCpuTemperature(), settings.showGpuMemory(),
                                       settings.showGpuTemperature(), settings.showFps());
    };
    applyMetricsBarSettings();
    QObject::connect(&settings, &aqtruncat::AppSettings::metricsBarChanged, &metricsBar, applyMetricsBarSettings);
    QObject::connect(&settings, &aqtruncat::AppSettings::displaySettingsChanged, &metricsBar, applyMetricsBarSettings);
    QObject::connect(&backend, &BackendClient::systemSnapshot, &metricsBar, &MetricsBarModel::updateSystem);
    QObject::connect(&backend, &CustomMetricsModel::sourcesChanged, &metricsBar, &MetricsBarModel::updateCustom);
    // Cutefish: with the native menu bar item, the same items are shown there.
    CutefishBar cutefishBar;
    QObject::connect(&metricsBar, &MetricsBarModel::itemsChanged, &metricsBarTray,
                     [&](const QList<aqtruncat::metricsbar::Item> &items) {
                         if (!cutefishBar.isShown())
                             metricsBarTray.setItems(items);
                     });
    QObject::connect(&metricsBarTray, &MetricsBarPresenter::dashboardToggleRequested, &dashboard, &DashboardWindow::toggleVisible);
    QObject::connect(&metricsBarTray, &MetricsBarPresenter::refreshRequested, &backend, &CustomMetricsModel::refreshMetric);
    QObject::connect(&dashboard, &DashboardWindow::visibilityChanged, &metricsBarTray, &MetricsBarPresenter::setDashboardVisible);

    QObject::connect(&settings, &aqtruncat::AppSettings::dashboardRefreshSecondsChanged,
                     &dashboardUpdates, &SnapshotThrottle::setIntervalSeconds);
    // Network selection and autostart are applied by the backend.

    auto openSettings = [] {
        QString error;
        if (!aqtruncat::settings::requestShow(&error))
            qWarning().noquote() << QStringLiteral("cannot open AQTRunCat Settings: %1").arg(error);
    };
    QObject::connect(&tray, &TrayPresenter::settingsRequested, &app, openSettings);
    QObject::connect(&metricsBarTray, &MetricsBarPresenter::settingsRequested, &app, openSettings);

    // The native item takes the tray icons' place while it is shown, with the
    // same content; the frames are not drawn twice then.
    QObject::connect(&cutefishBar, &CutefishBar::shownChanged, &tray, [&](bool shown) {
        tray.setSuppressed(shown);
        animator.setPaused(shown);
        metricsBarTray.setItems(shown ? QList<aqtruncat::metricsbar::Item>() : metricsBar.items());
    });
    QObject::connect(&cutefishBar, &CutefishBar::dashboardRequested, &dashboard, &DashboardWindow::toggleVisible);
    QObject::connect(&cutefishBar, &CutefishBar::quitRequested, &app, [] { requestApplicationQuit(); });
    if (CutefishBar::isAvailable()) {
        CutefishBar::announceApplication();
        auto updateContent = [&] {
            if (settings.cutefishBarEnabled())
                cutefishBar.setContent(tray.fullToolTip(), metricsBar.items());
        };
        auto applyEnabled = [&cutefishBar, &settings, updateContent] {
            updateContent();
            cutefishBar.setEnabled(settings.cutefishBarEnabled());
        };
        QObject::connect(&settings, &aqtruncat::AppSettings::cutefishBarEnabledChanged, &cutefishBar, applyEnabled);
        QObject::connect(&metricsBar, &MetricsBarModel::itemsChanged, &cutefishBar, updateContent);
        QObject::connect(&tray, &TrayPresenter::fullToolTipChanged, &cutefishBar, updateContent);
        applyEnabled();
    }

    QObject::connect(&settings, &aqtruncat::AppSettings::runnerIdChanged, &app, [&](const QString &id) {
        aqtruncat::RunnerChoice next = runners.choose(id, options.defaultRunnerId);
        if (!next.runner) {
            qCWarning(lcRunner).noquote() << QStringLiteral("cannot switch to saved runner \"%1\": %2").arg(id, next.error);
            return;
        }
        activeRunner = std::move(*next.runner);
        tray.setRunner(activeRunner);
        animator.setSequence(activeRunner.sequence);
    });

    if (preferences.fpsFromCommandLine) {
        qCInfo(lcSpeed) << "fixed frame rate" << preferences.fixedFps << "fps (CPU load ignored)";
        animator.setFps(preferences.fixedFps);
    } else {
        // The backend computes the speed from CPU load (one computation for
        // every frontend); frames are animated here, with no IPC per frame.
        animator.setFps(aqtruncat::FpsStabilizer().current());
        QObject::connect(&backend, &BackendClient::runnerChanged, &animator, [&animator](int fps) {
            animator.setFps(fps);
            qCDebug(lcSpeed, "backend runner speed %2d fps", fps);
        });
    }
    // Closing this frontend never stops the backend: other clients may use it.
    backend.start();

    // Clean shutdown on SIGINT/SIGTERM.
    ::socketpair(AF_UNIX, SOCK_STREAM, 0, signalPipe);
    QSocketNotifier signalNotifier(signalPipe[0], QSocketNotifier::Read);
    QObject::connect(&signalNotifier, &QSocketNotifier::activated, &app, [] { requestApplicationQuit(); });
    std::signal(SIGINT, onUnixSignal);
    std::signal(SIGTERM, onUnixSignal);

    return app.exec();
}
