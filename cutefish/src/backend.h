#pragma once

#include "base/dbus.h"
#include "base/json.h"
#include "base/timer.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The runner to play, from GetRunners.
struct Runner {
    std::string id;
    bool monochrome = true;
    double aspect = 1;
    std::vector<std::string> frames; // file paths
    std::vector<int> sequence;       // indices in frames, never empty
};

// A line of the popup.
struct MetricRow {
    std::string title;
    std::string value;
    double fraction = -1; // 0 to 1; negative: no bar
    bool nested = false;  // part of the row above, such as a GPU's memory

    bool operator==(const MetricRow &) const = default;
};

// The parts of the aqtruncatd D-Bus API (docs/backend-dbus-api-cli.md) the
// bar item shows: metrics, runner and its speed. All calls are asynchronous; the
// first one starts the backend through D-Bus activation.
class Backend
{
public:
    explicit Backend(cutefish::base::dbus::Connection *bus);

    void start();

    // 0: stand still.
    std::function<void(int fps)> onFps;
    std::function<void(const Runner &runner)> onRunner;
    // rows() changed.
    std::function<void()> onMetrics;

    bool connected() const { return m_connected; }
    std::vector<MetricRow> rows() const;

    // Opens or raises the shared AQTRunCat Settings window.
    void openSettings() const;
    // Turns the bar item off for good: the setting the Settings window shows.
    void disableItem() const;

private:
    using Json = cutefish::base::json::Value;

    void requestState();
    void requestRunners();
    void applyState(const Json &state);
    void applyRunner(const Json &runner);
    bool applyDelta(const Json &changes);
    const Json *metric(const std::string &id) const;
    void metricsChanged(const cutefish::base::dbus::Message &message);
    void lost();

    cutefish::base::dbus::Proxy m_proxy;
    cutefish::base::dbus::NameWatch m_watch;
    cutefish::base::dbus::Match m_metricsMatch;
    cutefish::base::dbus::Match m_runnerMatch;
    cutefish::base::dbus::Match m_settingsMatch;
    cutefish::base::dbus::PendingCall m_stateCall;
    cutefish::base::dbus::PendingCall m_runnersCall;
    cutefish::base::Timer m_retry;
    bool m_connected = false;
    bool m_requesting = false;
    uint64_t m_generation = 0;
    std::string m_runnerId;
    Json::Array m_metrics; // in the API's order
    Json m_settings;
};
