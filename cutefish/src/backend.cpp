#include "backend.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace dbus = cutefish::base::dbus;
using cutefish::base::json::Value;

namespace {

constexpr auto ServiceName = "io.github.psykedady.AQTRunCat";
constexpr auto ObjectPath = "/io/github/psykedady/AQTRunCat";
constexpr auto InterfaceName = "io.github.psykedady.AQTRunCat1";
constexpr auto SettingsName = "io.github.psykedady.AQTRunCat.Settings";
constexpr auto SettingsPath = "/io/github/psykedady/AQTRunCat/Settings";
constexpr int ApiVersion = 1;
constexpr auto RetryInterval = std::chrono::seconds(5);

std::string stateOf(const Value &metric)
{
    return metric["state"].toString();
}

MetricRow rowOf(const Value &metric, bool nested)
{
    MetricRow row;
    row.title = metric["title"].toString();
    const std::string state = stateOf(metric);
    if (state == "ok") {
        row.value = metric["formattedValue"].toString();
        row.fraction = metric["normalized"].isNumber() ? std::clamp(metric["normalized"].toDouble(), 0.0, 1.0) : -1;
    } else {
        row.value = state == "pending" ? "…" : state == "error" ? "Error" : "–";
    }
    row.nested = nested;
    return row;
}

} // namespace

Backend::Backend(dbus::Connection *bus)
    : m_proxy(bus, ServiceName, ObjectPath, InterfaceName)
{
    m_retry.setSingleShot(true);
    m_retry.onTimeout = [this] { requestState(); };
}

void Backend::start()
{
    m_metricsMatch = m_proxy.onSignal("MetricsChanged", [this](const dbus::Message &message) { metricsChanged(message); });
    m_runnerMatch = m_proxy.onSignal("RunnerChanged", [this](const dbus::Message &message) {
        const auto runner = Value::parse(message.argument<std::string>().value_or(""));
        if (m_connected && runner)
            applyRunner(*runner);
    });
    m_settingsMatch = m_proxy.onSignal("SettingsChanged", [this](const dbus::Message &message) {
        auto settings = Value::parse(message.argument<std::string>().value_or(""));
        if (!m_connected || !settings)
            return;
        m_settings = std::move(*settings);
        onMetrics();
    });
    m_watch = m_proxy.connection()->watchName(ServiceName, [this](const std::string &owner) {
        if (owner.empty())
            lost();
        else
            requestState();
    });
    requestState();
}

void Backend::requestState()
{
    if (m_requesting)
        return;
    m_requesting = true;
    m_retry.stop();
    m_stateCall = m_proxy.callAsync("GetState", [this](const dbus::Reply &reply) {
        m_requesting = false;
        const auto state = Value::parse(reply.value<std::string>().value_or(""));
        if (!state) {
            std::fprintf(stderr, "aqtruncat-cutefish: no state from the backend: %s\n", reply.error().message.c_str());
            lost();
            return;
        }
        if ((*state)["api"].toInt() != ApiVersion) {
            std::fprintf(stderr, "aqtruncat-cutefish: the backend has another API version\n");
            lost();
            return;
        }
        applyState(*state);
    });
}

void Backend::applyState(const Value &state)
{
    m_connected = true;
    m_generation = uint64_t(state["generation"].toInt());
    m_runnerId.clear(); // takes the catalog again: a new backend may have other files
    m_metrics = state["metrics"].toArray();
    m_settings = state["settings"];
    onMetrics();
    applyRunner(state["runner"]);
}

void Backend::applyRunner(const Value &runner)
{
    onFps(int(runner["fps"].toInt()));
    const std::string id = runner["runnerId"].toString();
    if (id != m_runnerId) {
        m_runnerId = id;
        requestRunners();
    }
}

void Backend::requestRunners()
{
    m_runnersCall = m_proxy.callAsync("GetRunners", [this](const dbus::Reply &reply) {
        const auto catalog = Value::parse(reply.value<std::string>().value_or(""));
        if (!catalog)
            return;
        const std::string selected = (*catalog)["selected"].toString();
        for (const Value &entry : (*catalog)["runners"].toArray()) {
            if (entry["id"].toString() != selected || !entry["valid"].toBool())
                continue;
            Runner runner;
            runner.id = selected;
            runner.monochrome = entry["monochrome"].toBool(true);
            const double width = entry["frameWidth"].toDouble();
            const double height = entry["frameHeight"].toDouble();
            if (width > 0 && height > 0)
                runner.aspect = width / height;
            for (const Value &frame : entry["frames"].toArray())
                runner.frames.push_back(frame.toString());
            const int count = int(runner.frames.size());
            if (count == 0)
                return;
            for (const Value &index : entry["sequence"].toArray()) {
                const auto frame = index.toInt(-1);
                if (frame >= 0 && frame < count)
                    runner.sequence.push_back(int(frame));
            }
            if (runner.sequence.empty()) {
                for (int i = 0; i < count; ++i)
                    runner.sequence.push_back(i);
            }
            onRunner(runner);
            return;
        }
    });
}

const Value *Backend::metric(const std::string &id) const
{
    const auto found = std::find_if(m_metrics.begin(), m_metrics.end(),
                                    [&id](const Value &metric) { return metric["id"].toString() == id; });
    return found == m_metrics.end() ? nullptr : &*found;
}

// False when the delta does not fit what is known here.
bool Backend::applyDelta(const Value &changes)
{
    if (!changes["order"].isArray())
        return false;
    const Value::Array &changed = changes["metrics"].toArray();
    Value::Array metrics;
    for (const Value &entry : changes["order"].toArray()) {
        const std::string id = entry.toString();
        const auto found = std::find_if(changed.begin(), changed.end(),
                                        [&id](const Value &metric) { return metric["id"].toString() == id; });
        const Value *known = found != changed.end() ? &*found : metric(id);
        if (!known)
            return false;
        metrics.push_back(*known);
    }
    m_metrics = std::move(metrics);
    return true;
}

// The same choices as the other frontends (logic.js metricRows): metrics the
// user hid, disabled ones and built-in ones this computer lacks are left out.
std::vector<MetricRow> Backend::rows() const
{
    std::vector<MetricRow> rows;
    const auto shown = [this](const char *key) { return m_settings[key].toBool(true); };
    for (const Value &entry : m_metrics) {
        const std::string id = entry["id"].toString();
        const bool builtIn = entry["category"].toString() == "builtin";
        if (!entry["enabled"].toBool(true) || (builtIn && id.rfind("gpu:", 0) != 0 && stateOf(entry) == "unavailable"))
            continue;
        if ((id == "cpu.temperature" && !shown("showCpuTemperature")) || (id == "fps" && !shown("showFps")))
            continue;

        MetricRow row = rowOf(entry, !entry["data"]["groupId"].toString().empty());
        std::vector<MetricRow> items;
        for (const Value &item : entry["items"].toArray()) {
            const std::string itemId = item["id"].toString();
            if (stateOf(item) == "unavailable"
                || (builtIn && itemId == "memory" && !shown("showGpuMemory"))
                || (builtIn && itemId == "temperature" && !shown("showGpuTemperature")))
                continue;
            items.push_back(rowOf(item, true));
        }
        if (builtIn && id.rfind("gpu:", 0) == 0 && items.empty())
            continue;
        if (!items.empty() || entry["kind"].toString() == "group") {
            row.value.clear();
            row.fraction = -1;
        }
        rows.push_back(std::move(row));
        rows.insert(rows.end(), items.begin(), items.end());
    }
    return rows;
}

void Backend::openSettings() const
{
    dbus::Proxy(m_proxy.connection(), SettingsName, SettingsPath, SettingsName).send("Show");
}

void Backend::disableItem() const
{
    m_proxy.send("SetSetting", std::string("cutefishBarEnabled"), std::string("false"));
}

void Backend::metricsChanged(const dbus::Message &message)
{
    uint64_t generation = 0;
    std::string text;
    if (!m_connected || m_requesting || !message.read(generation, text) || generation == m_generation)
        return;
    const auto changes = generation == m_generation + 1 ? Value::parse(text) : std::nullopt;
    if (!changes || !applyDelta(*changes)) {
        requestState();
        return;
    }
    m_generation = generation;
    onMetrics();
}

void Backend::lost()
{
    m_connected = false;
    onFps(0);
    onMetrics();
    m_retry.start(RetryInterval);
}
