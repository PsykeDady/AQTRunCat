#include "panel.h"

#include "base/event_loop.h"
#include "ui/application.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/popup_glass.h"
#include "ui/scroll_view.h"
#include "ui/status_item.h"
#include "ui/theme.h"
#include "ui/window.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace cutefish::ui;

namespace {

// The measures of the menu bar's own panels (Battery, Sound, Wi-Fi), which
// are not in the toolkit.
constexpr double PanelWidth = 320;
constexpr double PanelRadius = 16;
constexpr double PanelGap = 6; // below the bar
constexpr double HorizontalPadding = 16;
constexpr double ContentPadding = 12;
constexpr double RowInset = 6;
constexpr double HeaderHeight = 28;
constexpr double SectionSpacing = 8;
constexpr double LinkHeight = 36;
constexpr double TitleFontSize = 14;
constexpr int DemiBold = 600;
constexpr double SecondaryAlpha = 0.6;

constexpr double RowPadding = 5;
constexpr double NestedIndent = 12;
constexpr double ColumnGap = 12;
constexpr double BarHeight = 4;
constexpr double BarGap = 4;
constexpr double MaximumListHeight = 420;

ColorRecipe secondaryText()
{
    return withAlpha(ColorId::Text, SecondaryAlpha);
}

// A metric: its name, its value at the right, a thin bar below when it is a
// share of something.
class MetricRowView : public View
{
public:
    MetricRowView()
    {
        m_title = addChild<Label>();
        m_value = addChild<Label>();
        m_value->setFontFeatures({{"tnum", 1}});
        m_value->setColor(secondaryText());
        for (Label *label : {m_title, m_value})
            label->setElide(Label::Elide::Right);
    }

    void setRow(const MetricRow &row)
    {
        if (row == m_row)
            return;
        m_row = row;
        m_title->setText(row.title);
        m_title->setColor(row.nested ? secondaryText() : ColorRecipe(ColorId::Text));
        m_value->setText(row.value);
        requestLayout();
        requestPaint();
    }

    double heightForWidth(double) const override
    {
        return 2 * RowPadding + m_title->sizeHint().height + (m_row.fraction >= 0 ? BarGap + BarHeight : 0);
    }
    SizeF sizeHint() const override { return {PanelWidth, heightForWidth(PanelWidth)}; }

protected:
    void layout() override
    {
        const double left = this->left();
        const double width = localRect().width - left - HorizontalPadding;
        const SizeF title = m_title->sizeHint();
        const SizeF value = m_value->sizeHint();
        // The value first, up to most of the row: names can be long.
        const double valueWidth = std::min(std::ceil(value.width), std::floor(width * 0.7));
        m_value->setGeometry({left + width - valueWidth, RowPadding, valueWidth, value.height});
        m_title->setGeometry({left, RowPadding, std::max(0.0, width - valueWidth - ColumnGap), title.height});
    }

    void paint(Painter &painter) override
    {
        if (m_row.fraction < 0)
            return;
        const Theme &theme = Theme::current();
        const double left = this->left();
        const RectF track {left, localRect().height - RowPadding - BarHeight, localRect().width - left - HorizontalPadding,
                           BarHeight};
        painter.fillRoundedRect(track, BarHeight / 2, theme.text.withAlpha(0.12));
        if (m_row.fraction > 0) {
            const double filled = std::max(BarHeight, track.width * m_row.fraction);
            painter.fillRoundedRect({track.x, track.y, filled, BarHeight}, BarHeight / 2, theme.highlight);
        }
    }

private:
    double left() const { return HorizontalPadding + (m_row.nested ? NestedIndent : 0); }

    MetricRow m_row;
    Label *m_title;
    Label *m_value;
};

class MetricList : public View
{
public:
    void setRows(const std::vector<MetricRow> &rows)
    {
        while (m_rows.size() > rows.size()) {
            takeChild(m_rows.back());
            m_rows.pop_back();
        }
        while (m_rows.size() < rows.size())
            m_rows.push_back(addChild<MetricRowView>());
        for (size_t i = 0; i < rows.size(); ++i)
            m_rows[i]->setRow(rows[i]);
        requestLayout();
    }

    double heightForWidth(double width) const override
    {
        double height = 0;
        for (const MetricRowView *row : m_rows)
            height += row->heightForWidth(width);
        return height;
    }
    SizeF sizeHint() const override { return {PanelWidth, heightForWidth(PanelWidth)}; }

protected:
    void layout() override
    {
        double y = 0;
        for (MetricRowView *row : m_rows) {
            const double height = row->heightForWidth(localRect().width);
            row->setGeometry({0, y, localRect().width, height});
            y += height;
        }
    }

private:
    std::vector<MetricRowView *> m_rows;
};

// The line at the foot of a panel that opens something, lit under the
// pointer.
class LinkView : public View
{
public:
    explicit LinkView(std::string text)
    {
        m_label = addChild<Label>(std::move(text));
        m_label->setVerticallyCentered(true);
        setTracksHover(true);
    }

    std::function<void()> onClicked;

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double inset = HorizontalPadding - RowInset;
        m_label->setGeometry({inset, 0, localRect().width - 2 * inset, localRect().height});
    }
    void paint(Painter &painter) override
    {
        if (m_pressed || isHovered())
            painter.fillRoundedRect(localRect(), PanelRadius - RowInset, Theme::current().text.withAlpha(m_pressed ? 0.14 : 0.08));
    }
    void hoverChanged() override { requestPaint(); }
    void pointerPress(const PointerEvent &event) override
    {
        if (event.button != MouseButton::Left)
            return;
        m_pressed = true;
        requestPaint();
    }
    void pointerRelease(const PointerEvent &event) override
    {
        if (event.button != MouseButton::Left || !m_pressed)
            return;
        m_pressed = false;
        requestPaint();
        if (localRect().contains(event.position) && onClicked)
            onClicked();
    }

private:
    Label *m_label;
    bool m_pressed = false;
};

} // namespace

class PanelView : public View
{
public:
    PanelView()
    {
        m_title = addChild<Label>("AQTRunCat");
        m_title->setFontSize(TitleFontSize);
        m_title->setWeight(DemiBold);
        m_title->setVerticallyCentered(true);
        m_message = addChild<Label>("The AQTRunCat backend is not running.");
        m_message->setColor(secondaryText());
        m_message->setWrap(true);
        m_scroll = addChild<ScrollView>();
        m_list = m_scroll->setContent<MetricList>();
    }

    LinkView *addLink(std::string text)
    {
        m_links.push_back(addChild<LinkView>(std::move(text)));
        return m_links.back();
    }

    std::function<void()> onEscape;

    void setRows(const std::vector<MetricRow> &rows, bool connected)
    {
        m_list->setRows(rows);
        m_scroll->setVisible(connected);
        m_message->setVisible(!connected);
        requestLayout();
    }

    double contentHeight() const { return footerTop() + 1 + RowInset + double(m_links.size()) * LinkHeight + RowInset; }

    bool acceptsPointer() const override { return true; }
    bool acceptsFocus() const override { return true; }

protected:
    void layout() override
    {
        const double width = localRect().width;
        m_title->setGeometry({HorizontalPadding, ContentPadding, width - 2 * HorizontalPadding, HeaderHeight});
        const double top = bodyTop();
        m_scroll->setGeometry({0, top, width, bodyHeight()});
        m_message->setGeometry({HorizontalPadding, top, width - 2 * HorizontalPadding, bodyHeight()});
        double y = footerTop() + 1 + RowInset;
        for (LinkView *link : m_links) {
            link->setGeometry({RowInset, y, width - 2 * RowInset, LinkHeight});
            y += LinkHeight;
        }
    }

    void paint(Painter &painter) override
    {
        const Theme &theme = Theme::current();
        if (!m_glass.update(*window()))
            painter.fillRoundedRect(localRect(), PanelRadius, theme.secondBackground);
        painter.drawHorizontalLine(HorizontalPadding, footerTop(), localRect().width - 2 * HorizontalPadding,
                                   theme.text.withAlpha(0.12));
    }

    bool keyPress(const KeyEvent &event) override
    {
        if (event.key != key::Escape || event.modifiers != NoModifier || !onEscape)
            return false;
        onEscape();
        return true;
    }

private:
    double bodyTop() const { return ContentPadding + HeaderHeight; }
    double bodyHeight() const
    {
        if (m_message->isVisible())
            return std::ceil(m_message->heightForWidth(PanelWidth - 2 * HorizontalPadding));
        return std::min(MaximumListHeight, std::ceil(m_list->heightForWidth(PanelWidth)));
    }
    double footerTop() const { return bodyTop() + bodyHeight() + SectionSpacing; }

    Label *m_title;
    Label *m_message;
    ScrollView *m_scroll;
    MetricList *m_list;
    std::vector<LinkView *> m_links;
    PopupGlass m_glass;
};

Panel::Panel(StatusItem &item, Backend &backend)
    : m_item(item)
    , m_backend(backend)
{
}

Panel::~Panel() = default;

void Panel::toggle()
{
    if (m_window)
        close();
    else
        open();
}

void Panel::open()
{
    m_window = std::make_unique<Window>(&m_item.window(), m_item.popupPlacement(PanelGap));
    auto view = std::make_unique<PanelView>();
    m_view = view.get();
    m_view->onEscape = [this] { close(); };
    if (onDashboard) {
        m_view->addLink("Dashboard")->onClicked = [this] {
            close();
            onDashboard();
        };
    }
    m_view->addLink("AQTRunCat Settings…")->onClicked = [this] {
        close();
        m_backend.openSettings();
    };
    m_view->setRows(m_backend.rows(), m_backend.connected());
    m_window->setContentView(std::move(view));
    PopupGlass::prepare(*m_window);
    applySize();
    m_window->onCloseRequested = [this] { close(); };
    m_view->setFocus(FocusReason::Other);
    m_window->show();
}

void Panel::close()
{
    if (!m_window)
        return;
    m_view = nullptr;
    // May be called from one of the window's own handlers: it goes after that.
    std::shared_ptr<Window> window(std::move(m_window));
    window->hide();
    Application::instance()->loop().post([window] {});
}

void Panel::applySize()
{
    const SizeF size {PanelWidth, m_view->contentHeight()};
    m_window->resize(size);
    m_window->setBackgroundBlur({0, 0, size.width, size.height}, PanelRadius);
}

void Panel::refresh()
{
    if (!m_window)
        return;
    const double before = m_view->contentHeight();
    m_view->setRows(m_backend.rows(), m_backend.connected());
    if (m_view->contentHeight() != before) {
        applySize();
        m_window->setPopupPlacement(m_item.popupPlacement(PanelGap));
    }
}

void Panel::showMenu()
{
    close();
    m_menu.clear();
    if (onDashboard)
        m_menu.addItem("Dashboard", onDashboard);
    m_menu.addItem("AQTRunCat Settings…", [this] { m_backend.openSettings(); });
    if (onQuit) {
        m_menu.addSeparator();
        m_menu.addItem("Hide from Menu Bar", [this] { m_backend.disableItem(); });
        m_menu.addItem("Quit AQTRunCat", onQuit);
    }
    m_menu.popupAt(&m_item.window(), {0, m_item.height()});
}
