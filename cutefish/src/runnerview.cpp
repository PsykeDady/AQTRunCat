#include "runnerview.h"

#include "ui/bitmap.h"
#include "ui/label.h"
#include "ui/painter.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>

using namespace cutefish::ui;

namespace {

constexpr double RunnerHeight = 18;
constexpr double SidePadding = 6;
constexpr double Gap = 5;
constexpr double MetricGap = 10;
constexpr double CaptionGap = 4;
constexpr double IconSize = 16;
constexpr double CaptionAlpha = 0.65;

} // namespace

// "CPU 12%", or an icon in place of the caption.
class BarMetricView : public View
{
public:
    BarMetricView()
    {
        m_caption = addChild<Label>();
        m_value = addChild<Label>();
        m_value->setFontFeatures({{"tnum", 1}});
        for (Label *label : {m_caption, m_value}) {
            label->setVerticallyCentered(true);
            label->setElide(Label::Elide::None);
        }
    }

    void setMetric(const BarMetric &metric)
    {
        if (metric.caption != m_metric.caption || metric.icon != m_metric.icon)
            m_valueWidth = 0;
        if (metric.icon != m_metric.icon)
            m_icon = {};
        m_metric = metric;
        m_caption->setText(metric.icon.empty() ? metric.caption : std::string());
        m_value->setText(metric.text);
        setToolTip(metric.toolTip);
        requestLayout();
        requestPaint();
    }

    void setColor(Color color)
    {
        m_value->setColor(ColorRecipe(color));
        m_caption->setColor(ColorRecipe(color.withAlpha(color.a / 255.0 * CaptionAlpha)));
    }

    // Grows with the value, never shrinks: the bar stays still while "9%"
    // and "10%" alternate.
    double width()
    {
        m_valueWidth = std::max(m_valueWidth, std::ceil(m_value->sizeHint().width));
        return leading() + m_valueWidth;
    }

protected:
    void layout() override
    {
        const double height = localRect().height;
        m_caption->setGeometry({0, 0, std::ceil(m_caption->sizeHint().width), height});
        m_value->setGeometry({leading(), 0, std::max(0.0, localRect().width - leading()), height});
    }

    void paint(Painter &painter) override
    {
        if (m_metric.icon.empty())
            return;
        if (m_icon.isNull()) {
            const Bitmap bitmap = Bitmap::decode(m_metric.icon);
            if (bitmap.isNull())
                return;
            std::vector<uint32_t> pixels;
            for (int y = 0; y < bitmap.height(); ++y) {
                for (int x = 0; x < bitmap.width(); ++x)
                    pixels.push_back(bitmap.pixel(x, y));
            }
            m_icon = RasterImage(bitmap.width(), bitmap.height(), std::move(pixels), true);
        }
        painter.drawImage(m_icon.skImage(), {0, std::floor((localRect().height - IconSize) / 2), IconSize, IconSize});
    }

private:
    double leading() const
    {
        if (!m_metric.icon.empty())
            return IconSize + CaptionGap;
        return m_metric.caption.empty() ? 0 : std::ceil(m_caption->sizeHint().width) + CaptionGap;
    }

    BarMetric m_metric;
    Label *m_caption;
    Label *m_value;
    RasterImage m_icon;
    double m_valueWidth = 0;
};

RunnerView::RunnerView(StatusItem &item, int maxFps)
    : m_item(item)
    , m_maxFps(maxFps)
{
    m_timer.onTimeout = [this] {
        m_step = (m_step + 1) % m_runner.sequence.size();
        requestPaint(runnerRect());
    };
    barChanged();
}

void RunnerView::setContent(const BarContent &content)
{
    setToolTip(content.toolTip);
    while (m_metrics.size() > content.metrics.size()) {
        takeChild(m_metrics.back());
        m_metrics.pop_back();
    }
    while (m_metrics.size() < content.metrics.size()) {
        m_metrics.push_back(addChild<BarMetricView>());
        m_metrics.back()->setColor(m_item.foregroundColor());
    }
    for (size_t i = 0; i < m_metrics.size(); ++i)
        m_metrics[i]->setMetric(content.metrics[i]);
    updateWidth();
    requestLayout();
}

void RunnerView::setFps(int fps)
{
    m_fps = fps;
    updateTimer();
}

void RunnerView::setRunner(const Runner &runner)
{
    m_runner = runner;
    m_step = 0;
    m_framesScale = 0;
    updateWidth();
    updateTimer();
    requestLayout();
    requestPaint();
}

void RunnerView::barChanged()
{
    for (BarMetricView *metric : m_metrics)
        metric->setColor(m_item.foregroundColor());
    if (m_runner.monochrome)
        m_framesScale = 0;
    updateWidth();
    requestLayout();
    requestPaint();
}

void RunnerView::pointerPress(const PointerEvent &event)
{
    if (event.button == MouseButton::Left && onPressed)
        onPressed();
    else if (event.button == MouseButton::Right && onMenuRequested)
        onMenuRequested();
}

double RunnerView::runnerWidth() const
{
    return std::ceil(RunnerHeight * m_runner.aspect);
}

RectF RunnerView::runnerRect() const
{
    return {SidePadding, std::floor((localRect().height - RunnerHeight) / 2), runnerWidth(), RunnerHeight};
}

void RunnerView::updateWidth()
{
    double width = 2 * SidePadding + runnerWidth();
    for (size_t i = 0; i < m_metrics.size(); ++i)
        width += (i == 0 ? Gap : MetricGap) + m_metrics[i]->width();
    if (width != m_item.width())
        m_item.setWidth(width);
}

void RunnerView::updateTimer()
{
    const int fps = m_maxFps > 0 ? std::min(m_fps, m_maxFps) : m_fps;
    const int interval = fps > 0 && m_runner.sequence.size() > 1 ? std::max(16, int(std::lround(1000.0 / fps))) : 0;
    if (interval == m_interval)
        return;
    m_interval = interval;
    if (interval == 0)
        m_timer.stop();
    else
        m_timer.start(std::chrono::milliseconds(interval));
}

void RunnerView::layout()
{
    double x = SidePadding + runnerWidth() + Gap;
    for (BarMetricView *metric : m_metrics) {
        const double width = metric->width();
        metric->setGeometry({x, 0, width, localRect().height});
        x += width + MetricGap;
    }
}

void RunnerView::loadFrames(double scale)
{
    m_framesScale = scale;
    m_frames.clear();
    const cutefish::base::Size size(int(std::lround(runnerWidth() * scale)), int(std::lround(RunnerHeight * scale)));
    const Color color = m_item.foregroundColor();
    for (const std::string &path : m_runner.frames) {
        const Bitmap bitmap = Bitmap::decodeFile(path, size, Bitmap::Scaling::Stretch);
        if (bitmap.isNull()) {
            std::fprintf(stderr, "aqtruncat-cutefish: cannot read %s\n", path.c_str());
            m_frames.emplace_back();
            continue;
        }
        std::vector<uint32_t> pixels;
        pixels.reserve(size_t(bitmap.width()) * size_t(bitmap.height()));
        for (int y = 0; y < bitmap.height(); ++y) {
            for (int x = 0; x < bitmap.width(); ++x) {
                uint32_t pixel = bitmap.pixel(x, y);
                if (m_runner.monochrome) {
                    // The bar's colour, through the frame's coverage.
                    const uint32_t alpha = (pixel >> 24) * color.a / 255;
                    pixel = alpha << 24 | (color.r * alpha / 255) << 16 | (color.g * alpha / 255) << 8
                        | (color.b * alpha / 255);
                }
                pixels.push_back(pixel);
            }
        }
        m_frames.emplace_back(bitmap.width(), bitmap.height(), std::move(pixels), true);
    }
}

void RunnerView::paint(Painter &painter)
{
    if (m_runner.sequence.empty())
        return;
    if (painter.scale() != m_framesScale)
        loadFrames(painter.scale());
    const RasterImage &frame = m_frames[size_t(m_runner.sequence[m_step])];
    if (!frame.isNull())
        painter.drawImage(frame.skImage(), runnerRect());
}
