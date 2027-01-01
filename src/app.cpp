#include "app.hpp"

#include "report.hpp"
#include "version.hpp"

#include <algorithm>
#include <array>

// Sizes at 100% scale.
constexpr float TITLE_HEIGHT = 40.0f;
constexpr float STATUS_HEIGHT = 28.0f;
constexpr float HEALTH_HEIGHT = 60.0f;
constexpr float BUTTON_WIDTH = 120.0f;
constexpr float BUTTON_HEIGHT = 32.0f;
constexpr float GAP = 14.0f;
constexpr float CARD_PADDING = 14.0f;
constexpr float CARD_TITLE_HEIGHT = 30.0f;
constexpr float CARD_TITLE_SIZE = 17.0f;
constexpr float ROW_HEIGHT = 25.0f;
constexpr float GAUGE_HEIGHT = 6.0f;
constexpr float GAUGE_ROOM = 12.0f; // below a row that has one
constexpr float LABEL_WIDTH = 110.0f;
constexpr float DOT_RADIUS = 5.0f;
constexpr float TWO_COLUMNS_FROM = 760.0f;

constexpr const char* APP_TITLE = "チョッパー"; // "chopper"

constexpr MadoColor GOOD = { 0x6B, 0xD6, 0x8A, 255 };
constexpr MadoColor WARNING = { 0xFF, 0xB6, 0x27, 255 };

// One per section, from dev-standards themes/matsuri.md.
static constexpr MadoColor SECTION_COLORS[PC_SECTION_COUNT] = {
    { 0xFF, 0x5A, 0x3C, 255 }, { 0xFF, 0xB6, 0x27, 255 }, { 0xFF, 0xE1, 0x4D, 255 },
    { 0x6B, 0xD6, 0x8A, 255 }, { 0x35, 0xC9, 0xC9, 255 }, { 0x5B, 0x8D, 0xEF, 255 },
    { 0xB5, 0x7B, 0xFF, 255 }, { 0xFF, 0x5A, 0x3C, 255 },
};

static void title_row(App& app, MadoRect rect, bool maximized);
static void health_row(App& app, MadoRect rect);
static void cards(App& app, MadoRect rect);
static float place_cards(const PcInfo& info, float width,
                         std::array<MadoRect, PC_SECTION_COUNT>& places);
static float card_height(const PcSection& section);
static void card(const PcSection& section, MadoRect rect, MadoColor color);
static void item_row(const PcItem& item, MadoRect& rect, MadoColor color);

void app_frame(App& app, int width, int height, bool maximized)
{
    MadoRect rect = { 0.0f, 0.0f, (float)width, (float)height };
    title_row(app, mado_cut_top(rect, mado_px(TITLE_HEIGHT)), maximized);
    mado_status_bar(mado_cut_bottom(rect, mado_px(STATUS_HEIGHT)), app.status, APP_VERSION);
    health_row(app, mado_cut_top(rect, mado_px(HEALTH_HEIGHT)));
    cards(app, rect);
}

static void title_row(App& app, MadoRect rect, bool maximized)
{
    app.title = mado_title_bar(rect, APP_TITLE, maximized);
    app.drag_area = rect;
    float buttons = rect.width - app.title.maximize_button.x + app.title.maximize_button.width;
    mado_cut_right(app.drag_area, buttons);
}

static void health_row(App& app, MadoRect rect)
{
    const MadoTheme& theme = mado_theme();
    mado_fill_rect(rect, theme.window);
    mado_cut_left(rect, mado_px(GAP));
    mado_cut_right(rect, mado_px(GAP));

    MadoRect button = mado_cut_right(rect, mado_px(BUTTON_WIDTH));
    button.y += (button.height - mado_px(BUTTON_HEIGHT)) * 0.5f;
    button.height = mado_px(BUTTON_HEIGHT);
    app.copy_report = mado_button("Copy report", button, MadoButton::PRIMARY);
    mado_tooltip("Copies everything below as text, without serial numbers");

    MadoRect dot = mado_cut_left(rect, mado_px(DOT_RADIUS * 4.0f));
    mado_fill_circle(dot.x + mado_px(DOT_RADIUS), dot.y + dot.height * 0.5f, mado_px(DOT_RADIUS),
                     app.info.problems.empty() ? GOOD : WARNING);
    mado_label(report_health(app.info), rect, false);
}

static void cards(App& app, MadoRect rect)
{
    mado_fill_rect(rect, mado_theme().viewer);
    mado_draw_shippo(rect);

    std::array<MadoRect, PC_SECTION_COUNT> places;
    float content = place_cards(app.info, rect.width, places);
    MadoRect view;
    mado_scroll_begin("cards", rect, 0.0, content, app.scroll, view);
    if (view.width < rect.width)
    {
        place_cards(app.info, view.width, places); // the scrollbar took some room
    }
    for (int i = 0; i < PC_SECTION_COUNT; i++)
    {
        MadoRect place = places[(size_t)i];
        place.x += view.x;
        place.y += view.y - (float)app.scroll.y;
        mado_push_id(i);
        card(app.info.sections[(size_t)i], place, SECTION_COLORS[i]);
        mado_pop_id();
    }
    mado_scroll_end();
}

// Puts each card in the shorter column. Returns the height of it all.
static float place_cards(const PcInfo& info, float width,
                         std::array<MadoRect, PC_SECTION_COUNT>& places)
{
    float gap = mado_px(GAP);
    int columns = width >= mado_px(TWO_COLUMNS_FROM) ? 2 : 1;
    float card_width = (width - gap * (float)(columns + 1)) / (float)columns;
    float bottoms[2] = { gap, gap };
    for (int i = 0; i < PC_SECTION_COUNT; i++)
    {
        int column = columns == 2 && bottoms[1] < bottoms[0] ? 1 : 0;
        float height = card_height(info.sections[(size_t)i]);
        places[(size_t)i] = { gap + (float)column * (card_width + gap), bottoms[column],
                              card_width, height };
        bottoms[column] += height + gap;
    }
    return std::max(bottoms[0], bottoms[1]);
}

static float card_height(const PcSection& section)
{
    float height = mado_px(CARD_PADDING) * 2.0f + mado_px(CARD_TITLE_HEIGHT);
    for (const PcItem& item : section.items)
    {
        height += mado_px(ROW_HEIGHT) + (item.gauge >= 0.0f ? mado_px(GAUGE_ROOM) : 0.0f);
    }
    return height;
}

static void card(const PcSection& section, MadoRect rect, MadoColor color)
{
    const MadoTheme& theme = mado_theme();
    mado_fill_round_rect(rect, mado_px(theme.rounding), theme.panel);
    mado_draw_round_rect(rect, mado_px(theme.rounding), mado_px(1.0f), theme.border);

    rect = mado_inset(rect, mado_px(CARD_PADDING));
    mado_draw_text(section.title, mado_cut_top(rect, mado_px(CARD_TITLE_HEIGHT)), MadoFont::UI,
                   mado_px(CARD_TITLE_SIZE), MadoAlign::LEFT, color);
    for (int i = 0; i < (int)section.items.size(); i++)
    {
        mado_push_id(i);
        item_row(section.items[(size_t)i], rect, color);
        mado_pop_id();
    }
}

static void item_row(const PcItem& item, MadoRect& rect, MadoColor color)
{
    MadoRect row = mado_cut_top(rect, mado_px(ROW_HEIGHT));
    mado_area("item", row, 0);
    mado_tooltip(item.source.c_str());
    mado_label(item.label, mado_cut_left(row, mado_px(LABEL_WIDTH)), true);
    mado_label(item.value, row, !item.available);
    if (item.gauge < 0.0f)
    {
        return;
    }

    MadoRect bar = mado_cut_top(rect, mado_px(GAUGE_ROOM));
    bar.height = mado_px(GAUGE_HEIGHT);
    mado_fill_round_rect(bar, bar.height * 0.5f, mado_theme().frame);
    bar.width = std::max(bar.height, bar.width * item.gauge);
    mado_fill_round_rect(bar, bar.height * 0.5f, color);
}
