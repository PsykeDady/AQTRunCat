#pragma once

#include "backend.h"
#include "content.h"

#include "base/timer.h"
#include "ui/raster_image.h"
#include "ui/status_item.h"
#include "ui/view.h"

#include <functional>
#include <string>
#include <vector>

class BarMetricView;

// What the bar item draws: the animated runner and, with the Metrics Bar on,
// the chosen metrics next to it.
// Frames are decoded and coloured once per scale and bar colour; a step of
// the animation repaints the runner's rect only.
class RunnerView : public cutefish::ui::View
{
public:
    // maxFps: 0 for the backend's speed, unlimited.
    RunnerView(cutefish::ui::StatusItem &item, int maxFps);

    void setContent(const BarContent &content);
    void setFps(int fps);
    void setRunner(const Runner &runner);
    // The bar's colour or height changed.
    void barChanged();

    std::function<void()> onPressed;
    std::function<void()> onMenuRequested;

    bool acceptsPointer() const override { return true; }

protected:
    void pointerPress(const cutefish::ui::PointerEvent &event) override;
    void layout() override;
    void paint(cutefish::ui::Painter &painter) override;

private:
    double runnerWidth() const;
    cutefish::ui::RectF runnerRect() const;
    void updateWidth();
    void updateTimer();
    void loadFrames(double scale);

    cutefish::ui::StatusItem &m_item;
    const int m_maxFps;
    std::vector<BarMetricView *> m_metrics;
    cutefish::base::Timer m_timer;
    Runner m_runner;
    std::vector<cutefish::ui::RasterImage> m_frames;
    double m_framesScale = 0; // 0: to be loaded
    size_t m_step = 0;
    int m_fps = 0;
    int m_interval = 0;
};
