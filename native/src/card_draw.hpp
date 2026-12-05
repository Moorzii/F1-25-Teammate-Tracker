// Draws the teammate card with swofty/overlay.hpp from a CardModel and a CardLayout (tracker_logic.hpp).
// Two styles, both 300 x 104 design units:
//   Native    - the stock HUD's lap panel: a see-through navy rounded panel, a lighter header split into
//               cells, and a team-colour glow along the bottom.
//   Broadcast - square grey panels in the style of broadcast overlays: a position column, the surname in
//               the team colour, and a full-width band while the teammate pits.
// Text uses the game's own font when it loaded. No game artwork is copied: the badge is the game's own
// texture, read at runtime.
#pragma once

#include <swofty/overlay.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "h2h_logic.hpp"
#include "tracker_logic.hpp"

namespace tt {

namespace ov = swofty::overlay;

struct DrawRes {
    std::string_view font;          // the game's font id, empty for the built-in font
    bool badge = false;             // the "tt_badge" image is loaded
    bool tyre_icon = false;         // 1.2.1: the "tt_tyre" image is the teammate's fitted tyre
    int tyre_look = 0;              // 1.2.1: otherwise a look_code from the icon's compound name, 0 none
    uint64_t game_tyre = 0;         // 1.2.2: first choice, pack_game_tyre of the game's colour and letters
    uint32_t team_colour = 0x8A8A96FFu;
    CardStyle style = CardStyle::native;
};

inline constexpr uint32_t kGold = 0xFFD12EFFu, kWhite = 0xFFFFFFFFu, kInk = 0x15151EFFu,
                          kAmber = 0xF5A623FFu, kGreyText = 0x8E92A4FFu;

inline ov::TextStyle style(std::string_view font, float size, uint32_t rgba, uint32_t align, float tracking = 0)
{
    ov::TextStyle t;
    t.size = size;
    t.rgba = rgba;
    t.align = align;
    t.font = font;
    t.tracking = tracking;
    return t;
}

inline float text_w(ov::Paint *p, const ov::TextStyle &t, std::string_view text)
{
    float w = 0, h = 0;
    ov::measure(p, t, text, &w, &h);
    return w;
}

// Shrinks the text size until it fits the room ("P18" in a wide font, a long surname).
inline void fit(ov::Paint *p, ov::TextStyle &t, std::string_view text, float room)
{
    float w = text_w(p, t, text);
    if (w > room && w > 0)
        t.size *= room / w;
}

inline uint32_t clear(uint32_t rgba) { return rgba & 0xFFFFFF00u; }

// The tyre: the game's own icon for the fitted tyre when it loaded ("tt_tyre", so a restyled tyre shows its own
// look), otherwise a dark disc with a compound-coloured ring and the compound letter.
inline void tyre(ov::Paint *p, std::string_view font, float cx, float cy, float r, float s, char letter,
                 bool game_icon = false, int look = 0, uint64_t game_tyre = 0)
{
    if (auto g = unpack_game_tyre(game_tyre); g && !g->text.empty()) { // 1.2.2: the game's own colour and letters
        ov::circle(p, cx, cy, r, kInk);
        ov::circle_outline(p, cx, cy, r, 2.2f * s, g->rgba);
        ov::TextStyle t = style(font, (g->text.size() > 1 ? 8.0f : 10.0f) * s, kWhite,
                                ov::align::center | ov::align::middle);
        fit(p, t, g->text, (r * 2 - 5 * s));
        ov::text(p, cx, cy, t, g->text);
        return;
    }
    if (game_icon) {
        float side = r * 2.3f;
        ov::image(p, "tt_tyre", cx - side / 2, cy - side / 2, side, side);
        return;
    }
    if (auto l = look_from_code(look)) { // a compound the game's icon couldn't be read for: its Pirelli name
        ov::circle(p, cx, cy, r, kInk);
        ov::circle_outline(p, cx, cy, r, 2.2f * s, l->rgba);
        ov::TextStyle t = style(font, 8 * s, kWhite, ov::align::center | ov::align::middle);
        fit(p, t, l->text, (r * 2 - 5 * s)); // two letters inside the ring
        ov::text(p, cx, cy, t, l->text);
        return;
    }
    ov::circle(p, cx, cy, r, kInk);
    ov::circle_outline(p, cx, cy, r, 2.5f * s, tyre_colour(letter));
    if (letter)
        ov::text(p, cx, cy, style(font, 10 * s, kWhite, ov::align::center | ov::align::middle),
                 std::string(1, letter));
}

// "3 LAPS · WEAR 4%" (the game's font has a middle dot; only the notification font lacks one).
inline std::string tyre_text(const CardModel &m)
{
    std::string line = m.laps;
    if (!m.wear.empty())
        line += (line.empty() ? "" : "  ·  ") + m.wear;
    return line;
}

// Text clipped to [x, right): drawn only when there is room at all.
inline void clipped_text(ov::Paint *p, float x, float right, float y, float h, const ov::TextStyle &t,
                         std::string_view text)
{
    if (right <= x || text.empty())
        return;
    ov::push_clip(p, x, y - h / 2, right - x, h);
    ov::text(p, x, y, t, text);
    ov::pop_clip(p);
}

// The badge (or nothing), then returns where the name starts.
inline float badge(ov::Paint *p, const CardLayout &L, const DrawRes &res, float x, float cy, float size,
                    float gap)
{
    if (!res.badge)
        return x;
    ov::image(p, "tt_badge", L.X(x), L.Y(cy - size / 2), size * L.s, size * L.s);
    return x + size + gap;
}


// Text whose parts (split on `sep`) are joined by a small drawn dot: the game's font has no middle dot.
// Returns the width in pixels; draws only when `draw` is set. The style's alignment places the whole run.
inline float dotted(ov::Paint *p, float x, float y, ov::TextStyle t, std::string_view text, std::string_view sep,
                    bool draw = true)
{
    using namespace ov::align;
    auto parts = split_on(text, sep);
    const float gap = t.size * 0.55f, r = t.size * 0.13f;
    std::vector<float> w;
    float total = 0;
    for (const auto &part : parts) {
        w.push_back(text_w(p, t, part));
        total += w.back();
    }
    total += gap * 2 * float(parts.size() - 1);
    if (!draw)
        return total;
    uint32_t h = t.align & 3u;
    float cx = h == center ? x - total / 2 : h == right ? x - total : x;
    t.align = left | (t.align & ~3u);
    for (size_t i = 0; i < parts.size(); ++i) {
        ov::text(p, cx, y, t, parts[i]);
        cx += w[i];
        if (i + 1 < parts.size()) {
            ov::circle(p, cx + gap, y, r, t.rgba);
            cx += gap * 2;
        }
    }
    return total;
}

// A small solid triangle pointing up or down, centred on (cx, cy).
inline void triangle(ov::Paint *p, float cx, float cy, float size, bool up, uint32_t rgba)
{
    float h = size * 0.8f, d = up ? -1.0f : 1.0f;
    float xy[6] = {cx - size / 2, cy - d * h / 2, cx + size / 2, cy - d * h / 2, cx, cy + d * h / 2};
    ov::polygon(p, xy, 3, rgba);
}

// The trend's triangle colour: green while it goes your way, amber while it goes your teammate's.
inline uint32_t trend_colour(const CardModel &m)
{
    bool tm_behind = m.gap_label.rfind("BEHIND", 0) == 0;
    bool good = tm_behind ? m.trend_up : !m.trend_up;
    return good ? 0x5FD07AFFu : 0xF5A623FFu;
}

// ---- Native: the stock HUD lap panel ----

inline constexpr uint32_t kNavPanel = 0x141830DCu, kNavOutline = 0xC8CDE166u, kNavHeader = 0x787E9659u,
                          kNavDivider = 0x0A0C1A99u, kNavText = 0xE4E6EEFFu, kNavLabel = 0xAEB3C6FFu;

inline void draw_native(ov::Paint *p, const CardLayout &L, const CardModel &m, const DrawRes &res)
{
    using namespace ov::align;
    const float s = L.s, W = kCardW, H = kCardH, R = 6;
    const std::string_view bold = res.font, reg = res.font;

    // Panel and its thin light outline.
    ov::rect_rounded(p, L.X(0), L.Y(0), W * s, H * s, R * s, kNavPanel);

    // Header band, rounded at the top only: the panel shape clipped to the band.
    const float hh = 20;
    ov::push_clip(p, L.X(0), L.Y(0), W * s, hh * s);
    ov::rect_rounded(p, L.X(0), L.Y(0), W * s, H * s, R * s, kNavHeader);
    ov::pop_clip(p);

    // Header cells: TEAMMATE | GRID P4 | status, or TEAMMATE | status without a grid slot.
    const auto cells = native_header_cells(!m.grid.empty(), !m.h2h.empty());
    const float hy = L.Y(hh / 2);
    for (size_t i = 1; i + 1 < cells.size(); ++i)
        ov::rect(p, L.X(cells[i]), L.Y(0), 1 * s, hh * s, kNavDivider);
    ov::rect(p, L.X(0), L.Y(hh), W * s, 1 * s, kNavDivider);
    ov::TextStyle cell = style(reg, 9.5f * s, kNavText, center | middle, 1.1f * s);
    if (m.h2h.empty()) {
        ov::text(p, L.X((cells[0] + cells[1]) / 2), hy, cell, "TEAMMATE");
    } else {
        ov::TextStyle sc = cell;
        float room = (cells[1] - cells[0] - 10) * s, w = dotted(p, 0, 0, sc, m.h2h, "  ", false);
        if (w > room && w > 0)
            sc.size *= room / w, sc.tracking *= room / w;
        dotted(p, L.X((cells[0] + cells[1]) / 2), hy, sc, m.h2h, "  ");
    }
    if (cells.size() == 4)
        ov::text(p, L.X((cells[1] + cells[2]) / 2), hy, cell, m.grid);
    const float c_last = cells[cells.size() - 2];
    ov::TextStyle st = cell;
    st.rgba = m.chip == ChipKind::amber ? kAmber : m.chip == ChipKind::grey ? kGreyText : kNavText;
    fit(p, st, m.status, (W - c_last - 10) * s);
    ov::text(p, L.X((c_last + W) / 2), hy, st, m.status);

    // Team-colour glow along the bottom, under the text.
    uint32_t team = res.team_colour | 0xFFu;
    ov::gradient(p, L.X(0), L.Y(70), W * s, (H - 70) * s, clear(team), (team & 0xFFFFFF00u) | 0x8Cu, false,
                 R * s);

    // Row 1: position, team bar, badge, name; the gap figure on the right.
    const float r1 = 43;
    ov::TextStyle pos = style(bold, 22 * s, m.flash_position ? kGold : kWhite, left | middle);
    fit(p, pos, m.pos, 38 * s);
    ov::text(p, L.X(12), L.Y(r1), pos, m.pos);
    ov::rect(p, L.X(54), L.Y(r1 - 11), 3 * s, 22 * s, team);
    float name_x = badge(p, L, res, 63, r1, 22, 7);

    ov::TextStyle fig = style(reg, 17 * s, kWhite, right | middle);
    float fig_w = text_w(p, fig, m.gap_figure);
    float name_right = W - 12 - fig_w / s - 10;
    ov::text(p, L.X(W - 12), L.Y(r1), fig, m.gap_figure);

    if (m.first.empty()) {
        ov::TextStyle sur = style(reg, 19 * s, kWhite, left | middle);
        fit(p, sur, m.surname, (name_right - name_x) * s); // shrink a long name rather than cut it
        clipped_text(p, L.X(name_x), L.X(name_right), L.Y(r1), 26 * s, sur, m.surname);
    } else {
        clipped_text(p, L.X(name_x), L.X(name_right), L.Y(r1 - 9), 14 * s,
                     style(reg, 10 * s, kNavLabel, left | middle, 0.5f * s), m.first);
        ov::TextStyle sur = style(reg, 18 * s, kWhite, left | middle);
        fit(p, sur, m.surname, (name_right - name_x) * s);
        clipped_text(p, L.X(name_x), L.X(name_right), L.Y(r1 + 5), 22 * s, sur, m.surname);
    }

    // Row 2: tyre, laps, wear, stops, any penalty; the gap label on the right.
    const float r2 = 80;
    tyre(p, bold, L.X(20), L.Y(r2), 8.5f * s, s, m.tyre, res.tyre_icon, res.tyre_look, res.game_tyre);
    ov::TextStyle label = style(reg, 9.5f * s, kNavLabel, right | middle, 1 * s);
    float edge = W - 12;
    ov::TextStyle small = style(reg, 10.5f * s, m.highlight_tyres ? kGold : kWhite, left | middle);
    float x = 35;
    std::string line;
    if (m.has_trend) {
        // 1.3.1: the trend gives up its word before the tyre row gives up the wear.
        TyreRow row = fit_tyre_row({m.laps, m.wear, m.stops}, " · ", short_trend(m.gap_label), (edge - x) * s,
                                   24 * s, [&](std::string_view t) { return text_w(p, label, t); },
                                   [&](std::string_view t) { return text_w(p, small, t); });
        float w = dotted(p, L.X(edge), L.Y(r2), label, row.trend, " - ");
        triangle(p, L.X(edge) - w - 7 * s, L.Y(r2), 7 * s, m.trend_up, trend_colour(m));
        edge -= w / s + 12 + 12;
        line = row.parts;
    } else {
        if (!m.gap_label.empty()) {
            ov::text(p, L.X(edge), L.Y(r2), label, m.gap_label);
            edge -= text_w(p, label, m.gap_label) / s + 12;
        }
        line = fit_parts({m.laps, m.wear, m.stops}, " · ", (edge - x) * s,
                         [&](std::string_view t) { return text_w(p, small, t); });
    }
    clipped_text(p, L.X(x), L.X(edge), L.Y(r2), 16 * s, small, line);
    if (!m.penalty.empty()) {
        float after = x + text_w(p, small, line) / s + 10;
        ov::TextStyle pen = style(reg, 10.5f * s, kAmber, left | middle);
        clipped_text(p, L.X(after), L.X(edge), L.Y(r2), 16 * s, pen, m.penalty);
    }

    ov::rect_rounded_outline(p, L.X(0), L.Y(0), W * s, H * s, R * s, 1 * s, kNavOutline);
}

// ---- Broadcast: square grey panels, as broadcast overlays draw them ----

inline constexpr uint32_t kBcPanel = 0x302E38F0u, kBcHeader = 0x1F1D24F0u, kBcPosCol = 0x151418F0u,
                          kBcStrip = 0x26242CF0u, kBcDivider = 0xDCDCE647u, kBcLabel = 0xA9A7B3FFu,
                          kBcGreen = 0x7EE08FFFu, kBcRed = 0xD00604FFu, kBcBandInk = 0x151418FFu;

inline void draw_broadcast(ov::Paint *p, const CardLayout &L, const CardModel &m, const DrawRes &res)
{
    using namespace ov::align;
    const float s = L.s, W = kCardW;
    const std::string_view bold = res.font, reg = res.font;
    const auto band = status_band(m);

    // Header: TEAMMATE on the left; the status on the right, or the grid slot while a band says the status.
    ov::rect(p, L.X(0), L.Y(0), W * s, 18 * s, kBcHeader);
    if (m.h2h.empty())
        ov::text(p, L.X(10), L.Y(9), style(bold, 9.5f * s, kBcLabel, left | middle, 1.4f * s), "TEAMMATE");
    else
        dotted(p, L.X(10), L.Y(9), style(bold, 9.5f * s, kWhite, left | middle, 1.2f * s), m.h2h, "  ");
    if (band) {
        if (!m.grid.empty())
            ov::text(p, L.X(W - 10), L.Y(9), style(bold, 9.5f * s, kBcLabel, right | middle, 1.2f * s), m.grid);
    } else {
        uint32_t c = m.chip == ChipKind::grey ? kBcLabel : kBcGreen;
        ov::text(p, L.X(W - 10), L.Y(9), style(bold, 9.5f * s, c, right | middle, 1.2f * s), m.status);
    }

    // Name row: the position column, badge, first name and the surname in the team colour.
    ov::rect(p, L.X(0), L.Y(18), W * s, 62 * s, kBcPanel);
    ov::rect(p, L.X(0), L.Y(18), 40 * s, 32 * s, kBcPosCol);
    std::string num = pos_number(m.pos);
    ov::TextStyle pos = style(bold, 20 * s, m.flash_position ? kBcRed : kWhite, center | middle);
    fit(p, pos, num, 34 * s);
    ov::text(p, L.X(20), L.Y(34), pos, num);
    float x = badge(p, L, res, 48, 34, 22, 8);
    ov::push_clip(p, L.X(x), L.Y(18), (W - 8 - x) * s, 32 * s);
    ov::TextStyle sur = style(bold, 16 * s, name_colour(res.team_colour), left | middle, 0.4f * s);
    ov::TextStyle first = style(reg, 13 * s, kWhite, left | middle);
    float room = (W - 8 - x) * s, sur_w = text_w(p, sur, m.surname);
    float first_w = m.first.empty() ? 0 : text_w(p, first, m.first) + 6 * s;
    if (first_w > 0 && first_w + sur_w <= room) { // the first name only when both fit
        ov::text(p, L.X(x), L.Y(34), first, m.first);
        x += first_w / s;
        room -= first_w;
    }
    fit(p, sur, m.surname, room); // a long surname shrinks rather than gets cut
    ov::text(p, L.X(x), L.Y(34), sur, m.surname);
    ov::pop_clip(p);
    ov::rect(p, L.X(0), L.Y(50), W * s, 1 * s, kBcDivider);

    // Gap row, or the band.
    const float gy = 65.5f;
    if (band) {
        ov::rect(p, L.X(0), L.Y(51), W * s, 29 * s, band->rgba);
        uint32_t ink = band->rgba == kBandYellow ? kBcBandInk : kWhite;
        ov::text(p, L.X(W / 2), L.Y(gy), style(bold, 14 * s, ink, center | middle, 1.6f * s), band->text);
    } else {
        ov::TextStyle fig = style(bold, 16 * s, kWhite, left | middle);
        ov::text(p, L.X(12), L.Y(gy), fig, m.gap_figure);
        float lx = L.X(12) + text_w(p, fig, m.gap_figure) + 8 * s;
        ov::TextStyle lab = style(bold, 9.5f * s, kBcLabel, left | middle, 1.1f * s);
        if (m.has_trend) {
            triangle(p, lx + 4 * s, L.Y(gy), 7 * s, m.trend_up, trend_colour(m));
            lx += 12 * s;
            // The short form ("PULLING AWAY 1.3/LAP"): the gap's sign already says ahead or behind.
            std::string text = short_trend(m.gap_label);
            lab.tracking = 0.5f * s;
            float room = L.X(m.grid.rfind("GRID ", 0) == 0 ? 206 : W - 10) - lx, w = text_w(p, lab, text);
            if (w > room && w > 0)
                lab.size *= room / w, lab.tracking *= room / w;
            ov::text(p, lx, L.Y(gy), lab, text);
        } else if (!m.gap_label.empty()) {
            ov::text(p, lx, L.Y(gy), lab, m.gap_label);
        }
        if (m.grid.rfind("GRID ", 0) == 0) {
            ov::rect(p, L.X(214), L.Y(57), 1 * s, 17 * s, kBcDivider);
            std::string slot = m.grid.substr(5);
            ov::TextStyle val = style(bold, 14 * s, kWhite, right | middle);
            ov::text(p, L.X(W - 12), L.Y(gy), val, slot);
            ov::text(p, L.X(W - 12) - text_w(p, val, slot) - 6 * s, L.Y(gy),
                     style(bold, 9.5f * s, kBcLabel, right | middle, 1.1f * s), "GRID");
        }
    }

    // Bottom strip: the tyre, laps and wear; stops and any penalty on the right.
    ov::rect(p, L.X(0), L.Y(80), W * s, 24 * s, kBcStrip);
    const float sy = L.Y(92);
    tyre(p, bold, L.X(15), sy, 8.5f * s, s, m.tyre, res.tyre_icon, res.tyre_look, res.game_tyre);
    float edge = W - 10;
    ov::TextStyle small = style(reg, 10.5f * s, kWhite, right | middle);
    ov::text(p, L.X(edge), sy, small, m.stops);
    edge -= text_w(p, small, m.stops) / s + 10;
    if (!m.penalty.empty()) {
        ov::TextStyle pen = small;
        pen.rgba = kAmber;
        ov::text(p, L.X(edge), sy, pen, m.penalty);
        edge -= text_w(p, pen, m.penalty) / s + 10;
    }
    clipped_text(p, L.X(31), L.X(edge), sy, 18 * s,
                 style(reg, 10.5f * s, m.highlight_tyres ? kGold : kWhite, left | middle), tyre_text(m));
}


// ---- 1.2: the race recap ----

// One recap row: name, finishing place, best lap.
struct RecapRow {
    std::string_view name, pos, best;
};

inline void recap_native(ov::Paint *p, const CardLayout &L, const Recap &r, const DrawRes &res)
{
    using namespace ov::align;
    const float s = L.s, W = kCardW, H = kCardH, R = 6, hh = 20;
    const std::string_view font = res.font;
    ov::rect_rounded(p, L.X(0), L.Y(0), W * s, H * s, R * s, kNavPanel);
    ov::push_clip(p, L.X(0), L.Y(0), W * s, hh * s);
    ov::rect_rounded(p, L.X(0), L.Y(0), W * s, H * s, R * s, kNavHeader);
    ov::pop_clip(p);
    ov::rect(p, L.X(0), L.Y(hh), W * s, 1 * s, kNavDivider);
    ov::TextStyle cell = style(font, 9.5f * s, kNavText, center | middle, 1.1f * s);
    if (r.score.empty()) {
        ov::text(p, L.X(W / 2), L.Y(hh / 2), cell, "RACE RESULT");
    } else {
        ov::rect(p, L.X(176), L.Y(0), 1 * s, hh * s, kNavDivider);
        ov::text(p, L.X(88), L.Y(hh / 2), cell, "RACE RESULT");
        dotted(p, L.X(238), L.Y(hh / 2), cell, r.score, "  ");
    }
    uint32_t team = res.team_colour | 0xFFu;
    ov::gradient(p, L.X(0), L.Y(70), W * s, (H - 70) * s, clear(team), (team & 0xFFFFFF00u) | 0x8Cu, false, R * s);
    const RecapRow rows[2] = {{"YOU", r.me_pos, r.me_best}, {r.tm_name, r.tm_pos, r.tm_best}};
    for (int i = 0; i < 2; ++i) {
        float y = L.Y(i == 0 ? 42 : 78);
        ov::TextStyle name = style(font, 13 * s, i == 0 ? kNavLabel : kWhite, left | middle, 0.4f * s);
        fit(p, name, rows[i].name, 96 * s);
        ov::text(p, L.X(12), y, name, rows[i].name);
        ov::TextStyle pos = style(font, 20 * s, kWhite, left | middle);
        fit(p, pos, rows[i].pos, 56 * s);
        ov::text(p, L.X(114), y, pos, rows[i].pos);
        ov::TextStyle best = style(font, 14 * s, kWhite, right | middle);
        ov::text(p, L.X(W - 12), y, best, rows[i].best);
        float bw = text_w(p, best, rows[i].best);
        ov::text(p, L.X(W - 12) - bw - 6 * s, y, style(font, 8.5f * s, kNavLabel, right | middle, 1 * s), "BEST");
    }
    ov::rect_rounded_outline(p, L.X(0), L.Y(0), W * s, H * s, R * s, 1 * s, kNavOutline);
}

inline void recap_broadcast(ov::Paint *p, const CardLayout &L, const Recap &r, const DrawRes &res)
{
    using namespace ov::align;
    const float s = L.s, W = kCardW;
    const std::string_view font = res.font;
    ov::rect(p, L.X(0), L.Y(0), W * s, 18 * s, kBcHeader);
    ov::text(p, L.X(10), L.Y(9), style(font, 9.5f * s, kBcLabel, left | middle, 1.4f * s), "RACE RESULT");
    if (!r.score.empty())
        dotted(p, L.X(W - 10), L.Y(9), style(font, 9.5f * s, kWhite, right | middle, 1.2f * s), r.score, "  ");
    const RecapRow rows[2] = {{"YOU", r.me_pos, r.me_best}, {r.tm_name, r.tm_pos, r.tm_best}};
    for (int i = 0; i < 2; ++i) {
        float top = i == 0 ? 18 : 61, mid = top + 21.5f;
        ov::rect(p, L.X(0), L.Y(top), W * s, 43 * s, i == 0 ? kBcPanel : kBcStrip);
        ov::rect(p, L.X(0), L.Y(top), 46 * s, 43 * s, kBcPosCol);
        std::string pos(rows[i].pos.rfind("P", 0) == 0 ? rows[i].pos.substr(1) : rows[i].pos);
        ov::TextStyle ps = style(font, 18 * s, kWhite, center | middle);
        fit(p, ps, pos, 40 * s);
        ov::text(p, L.X(23), L.Y(mid), ps, pos);
        uint32_t c = i == 0 ? kWhite : name_colour(res.team_colour);
        ov::TextStyle name = style(font, 15 * s, c, left | middle, 0.4f * s);
        fit(p, name, rows[i].name, 130 * s);
        ov::text(p, L.X(56), L.Y(mid), name, rows[i].name);
        ov::TextStyle best = style(font, 14 * s, kWhite, right | middle);
        ov::text(p, L.X(W - 10), L.Y(mid), best, rows[i].best);
        float bw = text_w(p, best, rows[i].best);
        ov::text(p, L.X(W - 10) - bw - 6 * s, L.Y(mid), style(font, 8.5f * s, kBcLabel, right | middle, 1 * s),
                 "BEST");
    }
    ov::rect(p, L.X(0), L.Y(61), W * s, 1 * s, kBcDivider);
}

inline void draw_card(ov::Paint *p, const CardLayout &L, const CardModel &m, const DrawRes &res, float opacity)
{
    ov::push_opacity(p, opacity);
    if (m.recap) {
        if (res.style == CardStyle::broadcast)
            recap_broadcast(p, L, *m.recap, res);
        else
            recap_native(p, L, *m.recap, res);
    } else if (res.style == CardStyle::broadcast)
        draw_broadcast(p, L, m, res);
    else
        draw_native(p, L, m, res);
    ov::pop_opacity(p);
}

} // namespace tt
