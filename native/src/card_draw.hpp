// Draws the 2.0 pop-up card with swofty/overlay.hpp. Two styles:
//   Native    - one more block of the game's own timing tower: a navy header (or, for an event, a solid band in
//               heavy capitals, as the game's YELLOW FLAG) over one tower row with the gap cell.
//   Broadcast - a one-driver card in the grammar of F1 Broadcast Overlay's Race Story graphic: position, name and
//               logo on the left; a coloured tag over label-and-value cells on the right.
// Text uses the game's own fonts (Formula1 TV Bold and Formula1 Display Regular) read from the player's install;
// logos are the game's own textures. Nothing is copied from other addons.
#pragma once

#include <swofty/overlay.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "h2h_logic.hpp"
#include "popup_logic.hpp"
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
    std::string_view reg;           // 2.0: the game's Formula1 Display Regular, empty to use `font`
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

inline std::string_view reg_font(const DrawRes &res) { return res.reg.empty() ? res.font : res.reg; }

inline std::string no_p(const std::string &pos) { return pos.rfind("P", 0) == 0 ? pos.substr(1) : pos; }

// The game's logo for the team, size x size design units with its top-left at (x, y); returns the width used.
inline float logo(ov::Paint *p, const Frame &F, const DrawRes &res, float x, float y, float size)
{
    if (!res.badge)
        return 0;
    ov::image(p, "tt_badge", F.X(x), F.Y(y), size * F.s, size * F.s);
    return size;
}

// ---- Native ----

inline constexpr uint32_t kNatHeadBg = 0x121620F0u, kNatRowBg = 0x19212EF0u, kNatGapBg = 0x415465DCu,
                          kNatSub = 0xA5ACBAFFu, kNatPos = 0xCDD2DAFFu;

// The header: plain (navy, regular weight, grey sub text on the right) or a band in heavy capitals.
inline void native_header(ov::Paint *p, const Frame &F, const DrawRes &res, const NativeHead &h)
{
    using namespace ov::align;
    const float s = F.s, W = kNatW, HH = h.band ? kNatBand : kNatHead;
    if (h.band) {
        ov::rect(p, F.X(0), F.Y(0), W * s, HH * s, h.rgba);
        ov::TextStyle t = style(res.font, 27 * s, h.ink, center | middle);
        fit(p, t, h.text, (W - 24) * s);
        ov::text(p, F.X(W / 2), F.Y(HH / 2 + 1), t, h.text);
        return;
    }
    ov::rect(p, F.X(0), F.Y(0), W * s, HH * s, kNatHeadBg);
    ov::TextStyle t = style(reg_font(res), 21 * s, kWhite, left | middle);
    ov::text(p, F.X(16), F.Y(HH / 2), t, h.text);
    if (h.sub.empty())
        return;
    float used = text_w(p, t, h.text) / s;
    ov::TextStyle sub = style(reg_font(res), 19 * s, kNatSub, right | middle);
    float room = (W - 14 - 16 - used - 16) * s, need = dotted(p, 0, 0, sub, h.sub, " · ", false);
    if (need > room && room > 0)
        sub.size *= room / need;
    dotted(p, F.X(W - 14), F.Y(HH / 2), sub, h.sub, " · ");
}

// One tower row with its top at design y `ry`: position, team bar, logo, name, and the gap cell.
inline void native_row(ov::Paint *p, const Frame &F, const DrawRes &res, float ry, std::string_view pos,
                       std::string_view name, bool logo_on, std::string_view gap, char tyre_letter, bool tyre_on)
{
    using namespace ov::align;
    const float s = F.s, W = kNatW, R = kNatRow, GC = kNatGapCell, cy = ry + R / 2;
    const std::string_view reg = reg_font(res);
    ov::rect(p, F.X(0), F.Y(ry), (W - GC) * s, R * s, kNatRowBg);
    ov::rect(p, F.X(W - GC), F.Y(ry), GC * s, R * s, kNatGapBg);
    ov::TextStyle ps = style(reg, 20 * s, kNatPos, center | middle);
    fit(p, ps, pos, 30 * s);
    ov::text(p, F.X(18), F.Y(cy), ps, pos);
    ov::rect(p, F.X(34), F.Y(ry + 9), 2 * s, (R - 18) * s, res.team_colour | 0xFFu);
    float nx = 44;
    if (logo_on && res.badge)
        nx += logo(p, F, res, 44, ry + 8, 22) + 8;
    ov::TextStyle ns = style(reg, 21 * s, kWhite, left | middle);
    fit(p, ns, name, (W - GC - nx - 8) * s);
    ov::text(p, F.X(nx), F.Y(cy + 1), ns, name);
    if (tyre_on)
        tyre(p, res.font, F.X(W - GC + 18), F.Y(cy), 11 * s, s, tyre_letter, res.tyre_icon, res.tyre_look,
             res.game_tyre);
    ov::TextStyle gs = style(reg, 21 * s, kWhite, right | middle);
    fit(p, gs, gap, (GC - (tyre_on ? 44 : 16)) * s);
    ov::text(p, F.X(W - 8), F.Y(cy + 1), gs, gap);
}

inline void draw_native(ov::Paint *p, const Frame &F, const CardModel &m, const DrawRes &res, Tag tag)
{
    NativeHead h = native_head(m, tag);
    native_header(p, F, res, h);
    native_row(p, F, res, h.band ? kNatBand : kNatHead, no_p(m.pos), m.surname, true, native_gap_cell(m, tag),
               m.tyre, true);
}

// The recap: RACE RESULT (and the head-to-head score in a career) over your row and your teammate's.
inline void recap_native(ov::Paint *p, const Frame &F, const Recap &r, const DrawRes &res)
{
    NativeHead h;
    h.text = "RACE RESULT";
    h.sub = r.score;
    native_header(p, F, res, h);
    native_row(p, F, res, kNatHead, no_p(r.me_pos), "YOU", false, r.me_best, 0, false);
    native_row(p, F, res, kNatHead + kNatRow, no_p(r.tm_pos), r.tm_name, true, r.tm_best, 0, false);
}

// ---- Broadcast ----

inline constexpr uint32_t kBcBg = 0x1C1D24F0u, kBcLine = 0x3E404CFFu, kBcStripe = 0xFFFFFF09u;

// The Race Story panel: position and name on the left, the tag and its cells on the right.
inline void bc_panel(ov::Paint *p, const Frame &F, const DrawRes &res, std::string_view pos, std::string_view first,
                     std::string_view surname, std::string_view line3, const TagLook &tag,
                     const std::vector<Cell> &cells)
{
    using namespace ov::align;
    const float s = F.s, W = kBcW, H = kBcH;
    const std::string_view bold = res.font, reg = reg_font(res);
    ov::rect(p, F.X(0), F.Y(0), W * s, H * s, kBcBg);
    ov::push_clip(p, F.X(0), F.Y(0), W * s, H * s); // faint diagonal stripes on the right half
    for (float k = W * 0.45f; k < W; k += 26) {
        float xy[8] = {F.X(k), F.Y(H), F.X(k + 10), F.Y(H), F.X(k + 10 + H), F.Y(0), F.X(k + H), F.Y(0)};
        ov::polygon(p, xy, 4, kBcStripe);
    }
    ov::pop_clip(p);
    ov::rect_outline(p, F.X(0), F.Y(0), W * s, H * s, 1 * s, kBcLine);

    ov::TextStyle ps = style(bold, 30 * s, kWhite, center | middle);
    fit(p, ps, pos, 42 * s); // room for "14" or "DNF"
    ov::text(p, F.X(29), F.Y(H / 2 + 1), ps, pos);
    // Name block: first name small above the surname, the logo straight after the surname at its size (as the
    // overlay's "Carlos SAINZ" banners), and the head-to-head under it. Without a first name the block centres.
    const float nx = 58, name_room = W - 235 - nx, logo_size = 20;
    bool has_first = !first.empty(), has_l3 = !line3.empty();
    float sy = has_first ? 31 : has_l3 ? 25 : H / 2 + 1, l3y = has_first ? 51 : 46;
    if (has_first)
        ov::text(p, F.X(nx), F.Y(12), style(reg, 12 * s, kWhite, left | middle), first);
    ov::TextStyle sn = style(bold, 24 * s, name_colour(res.team_colour), left | middle);
    fit(p, sn, surname, (name_room - (res.badge ? logo_size + 6 : 0)) * s);
    ov::text(p, F.X(nx - 1), F.Y(sy), sn, surname);
    if (res.badge)
        logo(p, F, res, nx - 1 + text_w(p, sn, surname) / s + 6, sy - logo_size / 2, logo_size);
    if (has_l3) {
        ov::TextStyle l3 = style(reg, 10 * s, kWhite, left | middle);
        float room = name_room * s, need = dotted(p, 0, 0, l3, line3, "  ", false);
        if (need > room && room > 0)
            l3.size *= room / need;
        dotted(p, F.X(nx), F.Y(l3y), l3, line3, "  ");
    }

    const float rx = W - 117, room = 220;
    ov::text(p, F.X(rx), F.Y(17), style(bold, 11 * s, tag.rgba, center | middle), tag.text);
    ov::TextStyle lab = style(reg, 10 * s, kWhite, left | middle), val = style(bold, 17 * s, kWhite, left | middle);
    auto total = [&] {
        float t = 0;
        for (const Cell &c : cells)
            t += text_w(p, lab, c.label) + 5 * s + text_w(p, val, c.value) + 14 * s;
        return cells.empty() ? 0.0f : t - 14 * s;
    };
    float tw = total();
    if (tw > room * s && tw > 0) {
        float k = room * s / tw;
        lab.size *= k;
        val.size *= k;
        tw = total();
    }
    float cx = F.X(rx) - tw / 2;
    for (const Cell &c : cells) {
        ov::text(p, cx, F.Y(40), lab, c.label);
        cx += text_w(p, lab, c.label) + 5 * s;
        val.rgba = c.rgba;
        ov::text(p, cx, F.Y(39), val, c.value);
        cx += text_w(p, val, c.value) + 14 * s;
    }
}

inline void draw_broadcast(ov::Paint *p, const Frame &F, const CardModel &m, const DrawRes &res, Tag tag)
{
    bc_panel(p, F, res, no_p(m.pos), m.first, m.surname, m.h2h, bc_tag_look(tag), bc_cells(m, tag));
}

inline void recap_broadcast(ov::Paint *p, const Frame &F, const Recap &r, const CardModel &m, const DrawRes &res)
{
    std::vector<Cell> cells{{"YOU:", r.me_pos}, {"BEST:", r.tm_best}};
    bc_panel(p, F, res, no_p(r.tm_pos), m.first, r.tm_name, r.score, TagLook{"RACE RESULT", kWhite, kInkBlack},
             cells);
}

// ---- The card ----

// The card's design size in this style (the slot box is fitted to it).
inline void design_size(const CardModel &m, CardStyle st, Tag tag, float &dw, float &dh)
{
    if (st == CardStyle::broadcast) {
        dw = kBcW;
        dh = kBcH;
        return;
    }
    dw = kNatW;
    dh = m.recap ? kNatHead + 2 * kNatRow : native_height(native_head(m, tag).band);
}

// Draws the card into the slot box: fitted at the box's top-left, wiped in from the left by `reveal`.
inline void draw_card(ov::Paint *p, float x, float y, float w, float h, const CardModel &m, const DrawRes &res,
                      Tag tag, float reveal, float opacity)
{
    if (reveal <= 0)
        return;
    float dw = 0, dh = 0;
    design_size(m, res.style, tag, dw, dh);
    // Fit on the larger Native height so the card keeps one scale whatever its header.
    float fit_h = res.style == CardStyle::broadcast ? kBcH : kNatBand + 2 * kNatRow;
    Frame F = fit_frame(x, y, w, h, dw, fit_h);
    ov::push_opacity(p, opacity);
    ov::push_clip(p, F.X(0), F.Y(0), dw * F.s * reveal, dh * F.s);
    if (m.recap) {
        if (res.style == CardStyle::broadcast)
            recap_broadcast(p, F, *m.recap, m, res);
        else
            recap_native(p, F, *m.recap, res);
    } else if (res.style == CardStyle::broadcast)
        draw_broadcast(p, F, m, res, tag);
    else
        draw_native(p, F, m, res, tag);
    ov::pop_clip(p);
    ov::pop_opacity(p);
}

} // namespace tt
