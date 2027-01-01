#pragma once

#include "base/event_loop.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// A metric next to the runner.
struct BarMetric {
    std::string caption; // "CPU"
    std::string text;    // "12%"
    std::string icon;    // a PNG file's bytes, in place of the caption
    std::string toolTip;

    bool operator==(const BarMetric &) const = default;
};

// What the bar item shows besides the runner. The tray application decides
// it, from the Metrics Bar settings, exactly as it does for its own tray
// icons, and sends it as a line of JSON for every change:
//   {"toolTip": "…", "metrics": [{"caption", "text", "icon" (base64), "toolTip"}]}
struct BarContent {
    std::string toolTip;
    std::vector<BarMetric> metrics;

    static std::optional<BarContent> parse(std::string_view line);
};

// Reads those lines from the standard input.
class ContentReader
{
public:
    explicit ContentReader(cutefish::base::EventLoop &loop);
    ~ContentReader();

    std::function<void(const BarContent &content)> onContent;
    // The tray application is gone.
    std::function<void()> onClosed;

private:
    void read();

    cutefish::base::EventLoop &m_loop;
    int m_watch = 0;
    std::string m_buffer;
};
