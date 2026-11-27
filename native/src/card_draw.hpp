// Draws the teammate card with swofty/overlay.hpp from a CardModel and a CardLayout (tracker_logic.hpp).
// Broadcast style: a navy panel, a team-colour stripe and TEAMMATE tab, a white position box, the game's
// own font when it loaded. No game artwork is copied: the badge is the game's own texture, read at runtime.
#pragma once

#include <swofty/overlay.hpp>

#include <string>
#include <string_view>

#include "tracker_logic.hpp"

namespace tt {

namespace ov = swofty::overlay;

struct DrawRes {
    std::string_view font;          // a font id loaded with load_font_memory, empty for the built-in font
    bool badge = false;             // the "tt_badge" image is loaded
    uint32_t team_colour = 0x8A8A96FFu;
};

inline constexpr uint32_t kPanel = 0x15151EF7u, kStrip = 0x22222CF7u, kGold = 0xFFD12EFFu, kLabel = 0xB8B8C4FFu,
                          kWhite = 0xFFFFFFFFu, kInk = 0x15151EFFu, kChipGreen = 0x2F8F4EFFu,
                          kChipAmber = 0xF29D0CFFu, kChipGrey = 0x5A5A66FFu;

// Dark text on a light team colour (a white or yellow livery), white otherwise.
inline uint32_t ink_on(uint32_t rgba)
{
    float r = float((rgba >> 24) & 0xff), g = float((rgba >> 16) & 0xff), b = float((rgba >> 8) & 0xff);
    return (0.299f * r + 0.587f * g + 0.114f * b) > 160.0f ? kInk : kWhite;
}

inline ov::TextStyle style(const DrawRes &res, float size, uint32_t rgba, uint32_t align)
{
    ov::TextStyle t;
    t.size = size;
    t.rgba = rgba;
    t.align = align;
    t.font = res.font;
    return t;
}

inline float text_w(ov::Paint *p, const ov::TextStyle &t, std::string_view text)
{
    float w = 0, h = 0;
    ov::measure(p, t, text, &w, &h);
    return w;
}

// A label tab: a rectangle with its right end slanted (slant > 0) or its left end slanted (slant < 0).
inline void tab_shape(ov::Paint *p, float x, float y, float w, float h, float slant, uint32_t rgba)
{
    float a = slant > 0 ? slant : 0, b = slant < 0 ? -slant : 0;
    const float pts[] = {x + b, y, x + w, y, x + w - a, y + h, x, y + h};
    ov::polygon(p, pts, 4, rgba); // convex: works on overlay v2 and up
}

inline void draw_card(ov::Paint *p, const CardLayout &L, const CardModel &m, const DrawRes &res, float opacity)
{
    const float s = L.s;
    using namespace ov::align;
    ov::push_opacity(p, opacity);

    // Header row: the TEAMMATE tab on the left, the status chip on the right, both sized to their text.
    float hy = L.header.y + L.header.h / 2;
    ov::TextStyle tab = style(res, 10 * s, ink_on(res.team_colour), left | middle);
    tab.tracking = 1.2f * s;
    float tab_w = text_w(p, tab, "TEAMMATE") + 22 * s;
    tab_shape(p, L.header.x, L.header.y, tab_w, L.header.h, 8 * s, res.team_colour);
    ov::text(p, L.header.x + 9 * s, hy, tab, "TEAMMATE");

    ov::TextStyle chip = style(res, 10 * s, m.chip == ChipKind::amber ? kInk : kWhite, left | middle);
    chip.tracking = 1 * s;
    float chip_w = text_w(p, chip, m.status) + 24 * s;
    float chip_x = L.header.x + L.header.w - chip_w;
    uint32_t chip_bg = m.chip == ChipKind::amber ? kChipAmber : m.chip == ChipKind::grey ? kChipGrey : kChipGreen;
    tab_shape(p, chip_x, L.header.y, chip_w, L.header.h, -8 * s, chip_bg);
    ov::text(p, chip_x + 14 * s, hy, chip, m.status);

    // The panel and the team stripe.
    ov::rect(p, L.panel.x, L.panel.y, L.panel.w, L.panel.h, kPanel);
    ov::rect(p, L.stripe.x, L.stripe.y, L.stripe.w, L.stripe.h, res.team_colour);

    // Position box: gold for a moment after you swap places.
    ov::rect(p, L.pos.x, L.pos.y, L.pos.w, L.pos.h, m.flash_position ? kGold : kWhite);
    ov::TextStyle pos = style(res, 20 * s, kInk, center | middle);
    float pw = text_w(p, pos, m.pos), room = L.pos.w - 8 * s; // "P18" in a wide font: shrink to fit
    if (pw > room && pw > 0)
        pos.size *= room / pw;
    ov::text(p, L.pos.x + L.pos.w / 2, L.pos.y + L.pos.h / 2, pos, m.pos);

    // Badge, then the name, clipped to the panel.
    float name_x = L.name.x;
    if (res.badge)
        ov::image(p, "tt_badge", L.badge.x, L.badge.y, L.badge.w, L.badge.h);
    else
        name_x = L.badge.x;
    ov::push_clip(p, name_x, L.name.y, L.name.x + L.name.w - name_x, L.name.h);
    if (m.first.empty()) {
        ov::text(p, name_x, L.name.y + L.name.h / 2, style(res, 22 * s, kWhite, left | middle), m.surname);
    } else {
        ov::text(p, name_x, L.name.y + 1 * s, style(res, 11 * s, kLabel, left | top), m.first);
        ov::text(p, name_x, L.name.y + 14 * s, style(res, 19 * s, kWhite, left | top), m.surname);
    }
    ov::pop_clip(p);

    // Gap row: the gold figure and its label; the grid slot on the right.
    float gy = L.gap.y + L.gap.h / 2;
    ov::TextStyle fig = style(res, 17 * s, kGold, left | middle);
    ov::text(p, L.gap.x, gy, fig, m.gap_figure);
    ov::TextStyle label = style(res, 10 * s, kLabel, left | middle);
    label.tracking = 1 * s;
    if (!m.gap_label.empty())
        ov::text(p, L.gap.x + text_w(p, fig, m.gap_figure) + 7 * s, gy, label, m.gap_label);
    if (m.grid.rfind("GRID ", 0) == 0) {
        std::string slot = m.grid.substr(5);
        ov::TextStyle val = style(res, 14 * s, kWhite, right | middle);
        float right_x = L.grid.x + L.grid.w;
        ov::text(p, right_x, gy, val, slot);
        ov::TextStyle grid_label = label;
        grid_label.align = right | middle;
        ov::text(p, right_x - text_w(p, val, slot) - 5 * s, gy, grid_label, "GRID");
    }

    // Bottom strip: the tyre roundel, laps and wear; stops and any penalty on the right.
    ov::rect(p, L.strip.x, L.strip.y, L.strip.w, L.strip.h, kStrip);
    float sy = L.strip.y + L.strip.h / 2;
    ov::circle(p, L.tyre_cx, L.tyre_cy, L.tyre_r, kInk);
    ov::circle_outline(p, L.tyre_cx, L.tyre_cy, L.tyre_r, 2.5f * s, tyre_colour(m.tyre));
    if (m.tyre)
        ov::text(p, L.tyre_cx, L.tyre_cy, style(res, 9 * s, kWhite, center | middle), std::string(1, m.tyre));

    float right_x = L.strip.x + L.strip.w - 8 * s;
    ov::TextStyle small = style(res, 10.5f * s, kWhite, right | middle);
    ov::text(p, right_x, sy, small, m.stops);
    right_x -= text_w(p, small, m.stops) + 10 * s;
    if (!m.penalty.empty()) {
        ov::TextStyle pen = small;
        pen.rgba = kChipAmber;
        ov::text(p, right_x, sy, pen, m.penalty);
        right_x -= text_w(p, pen, m.penalty) + 10 * s;
    }

    std::string line = m.laps;
    if (!m.wear.empty())
        line += (line.empty() ? "" : "  ·  ") + m.wear;
    float line_x = L.tyre_cx + L.tyre_r + 7 * s;
    if (right_x > line_x) {
        ov::push_clip(p, line_x, L.strip.y, right_x - line_x, L.strip.h);
        ov::text(p, line_x, sy, style(res, 10.5f * s, m.highlight_tyres ? kGold : kWhite, left | middle), line);
        ov::pop_clip(p);
    }

    ov::pop_opacity(p);
}

} // namespace tt
