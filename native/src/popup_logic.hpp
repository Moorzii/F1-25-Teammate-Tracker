// 2.0: the pop-up card. When it shows, with which tag, what each style says, and its geometry. Pure, host-tested.
#pragma once
#include "tracker_logic.hpp"
#include <algorithm>
#include <limits>

namespace tt {

// What the card is about right now. The tag names the event; the card's contents follow from it.
enum class Tag {
    teammate, tyres, pit_lane, closing, passed_you, you_passed, box_occupied, double_stack,
    pace, rejoined, teammate_out // 2.1
};

inline int tag_rank(Tag t)
{
    switch (t) {
    case Tag::teammate:
    case Tag::pace: return 0; // never over a card you asked for
    case Tag::tyres: return 1;
    case Tag::pit_lane:
    case Tag::rejoined: return 2;
    case Tag::teammate_out:
    case Tag::closing:
    case Tag::passed_you:
    case Tag::you_passed: return 3;
    case Tag::box_occupied: return 4;
    case Tag::double_stack: return 5;
    }
    return 0;
}

inline constexpr double kShowSeconds = 8.0, kWipeIn = 0.25, kWipeOut = 0.20;

// fire() shows a tag for kShowSeconds unless a higher-ranked one is still up; hold() keeps a tag up for as long
// as a condition lasts (the pit lane) and leaves the card up kShowSeconds more as TEAMMATE when it ends.
struct CardShow {
    struct Out {
        bool on = false;
        Tag tag = Tag::teammate;
        float reveal = 0; // 0 hidden .. 1 fully in, from the wipe
    };

    void fire(Tag t, double now)
    {
        if (active_rank(now) > tag_rank(t))
            return;
        if (!shown(now))
            since_ = now;
        fired_ = t;
        until_ = now + kShowSeconds;
    }

    // back_out: the hold ended with the teammate back on track; false when they finished or retired in there.
    void hold(Tag t, bool on, double now, bool back_out = true)
    {
        if (on) {
            if (!holding_ && !shown(now))
                since_ = now;
            holding_ = true;
            held_ = t;
        } else if (holding_) {
            holding_ = false;
            if (back_out)
                fire(Tag::rejoined, now); // 2.1: the stop's end says where they came out
            else if (!(now < until_)) {
                fired_ = held_;
                until_ = now + kWipeOut;
            }
        }
    }

    Out step(double now, bool always) const
    {
        Out o;
        int fr = now < until_ ? tag_rank(fired_) : -1, hr = holding_ ? tag_rank(held_) : -1;
        if (fr >= 0 || hr >= 0)
            o.tag = fr >= hr ? fired_ : held_;
        if (always) {
            o.on = true;
            o.reveal = 1;
            return o;
        }
        double end = holding_ ? std::numeric_limits<double>::infinity() : until_;
        if (!(now < end))
            return o;
        o.on = true;
        double in = (now - since_) / kWipeIn, out = (end - now) / kWipeOut;
        o.reveal = float(std::clamp(std::min(in, out), 0.0, 1.0));
        return o;
    }

    void reset() { *this = CardShow{}; }

  private:
    bool shown(double now) const { return holding_ || now < until_; }
    int active_rank(double now) const
    {
        return std::max(now < until_ ? tag_rank(fired_) : -1, holding_ ? tag_rank(held_) : -1);
    }

    Tag fired_ = Tag::teammate, held_ = Tag::pit_lane;
    double until_ = -1, since_ = 0;
    bool holding_ = false;
};

// ---- What each style says ----

inline constexpr uint32_t kTagYellow = 0xFFC800FFu, kBandYellow2 = 0xFAD200FFu, kTagRed = 0xE11E28FFu,
                          kTagGreen = 0x2EB84AFFu, kInkWhite = 0xFFFFFFFFu, kInkBlack = 0x0F0F14FFu,
                          kGoodGreen = 0x3CD25AFFu, kBadAmber = 0xF5A623FFu, kOutGrey = 0x5A6270FFu,
                          kOutText = 0xB4BAC6FFu;

struct TagLook {
    std::string text;
    uint32_t rgba, ink; // the tag's colour, and the text colour on a band of it
};

inline TagLook tag_look(Tag t)
{
    switch (t) {
    case Tag::teammate: return {"TEAMMATE", kTagYellow, kInkBlack};
    case Tag::tyres: return {"TYRES", kTagYellow, kInkBlack};
    case Tag::pit_lane: return {"IN PIT LANE", kBandYellow2, kInkBlack};
    case Tag::closing: return {"CLOSING", kTagYellow, kInkBlack};
    case Tag::passed_you: return {"PASSED YOU", kTagRed, kInkWhite};
    case Tag::you_passed: return {"YOU PASSED", kTagGreen, kInkWhite};
    case Tag::box_occupied: return {"BOX OCCUPIED", kBadAmber, kInkBlack};
    case Tag::pace: return {"PACE", kTagYellow, kInkBlack};
    case Tag::rejoined: return {"REJOINED", kTagYellow, kInkBlack};
    case Tag::teammate_out: return {"TEAMMATE OUT", kOutGrey, kInkWhite};
    case Tag::double_stack: return {"DOUBLE STACK", kTagRed, kInkWhite};
    }
    return {"TEAMMATE", kTagYellow, kInkBlack};
}

// Broadcast writes the tag as text on a dark panel, where the TEAMMATE OUT band's grey would be unreadable.
inline TagLook bc_tag_look(Tag t)
{
    TagLook l = tag_look(t);
    if (t == Tag::teammate_out)
        l.rgba = kOutText;
    return l;
}

// The compound's colour (the tyre letter as the card shows it), white when unknown.
inline uint32_t compound_rgba(char letter)
{
    switch (letter) {
    case 'S': return 0xE8202AFFu;
    case 'M': return 0xF2C400FFu;
    case 'H': return 0xF0F0F0FFu;
    case 'I': return 0x3BB54AFFu;
    case 'W': return 0x2F7FE0FFu;
    }
    return kInkWhite;
}

inline std::string compound_word(char letter, bool plural = false)
{
    const char *w = letter == 'S' ? "SOFT" : letter == 'M' ? "MEDIUM" : letter == 'H' ? "HARD"
                  : letter == 'I' ? "INTER" : letter == 'W' ? "WET" : nullptr;
    if (!w)
        return letter ? std::string(1, letter) : std::string("-");
    return std::string(w) + (plural ? "S" : "");
}

inline std::string laps_text(int laps) { return std::to_string(laps) + (laps == 1 ? " LAP" : " LAPS"); }

// The gap's colour while a trend is known: green while it goes your way, amber while it goes your teammate's.
inline uint32_t gap_rgba(const CardModel &m)
{
    if (!m.has_trend)
        return kInkWhite;
    bool tm_behind = m.gap_label.rfind("BEHIND", 0) == 0;
    return (tm_behind ? m.trend_up : !m.trend_up) ? kGoodGreen : kBadAmber;
}

// 2.1: the pace trend in words, from your side. per_lap is positive when the teammate is faster.
inline std::string pace_text(float per_lap)
{
    if (std::fabs(per_lap) < 0.05f)
        return "LEVEL";
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1fs/LAP %s", std::fabs(per_lap), per_lap < 0 ? "FASTER" : "SLOWER");
    return buf;
}

// Broadcast: the label-and-value cells under the tag, as the overlay's "STARTED: 8TH  NOW: 2ND".
struct Cell {
    std::string label, value;
    uint32_t rgba = kInkWhite;
};

inline std::vector<Cell> bc_cells(const CardModel &m, Tag t)
{
    std::vector<Cell> c;
    switch (t) {
    case Tag::teammate:
    case Tag::closing:
        c.push_back({"GAP:", m.gap_figure, gap_rgba(m)});
        if (m.tyre)
            c.push_back({"TYRE:", std::string(1, m.tyre), compound_rgba(m.tyre)});
        if (m.tyre_laps >= 0)
            c.push_back({"LAPS:", std::to_string(m.tyre_laps)});
        break;
    case Tag::tyres:
        if (m.tyre_laps >= 0)
            c.push_back({compound_word(m.tyre), laps_text(m.tyre_laps)});
        else if (m.tyre)
            c.push_back({"TYRE:", compound_word(m.tyre), compound_rgba(m.tyre)});
        if (m.wear_pct >= 0)
            c.push_back({"WEAR:", std::to_string(m.wear_pct) + "%"});
        break;
    case Tag::pit_lane:
        c.push_back({"STOP:", std::to_string(m.stop_count + 1)});
        if (m.tyre)
            c.push_back({"ON:", compound_word(m.tyre, true), compound_rgba(m.tyre)});
        break;
    case Tag::passed_you:
    case Tag::you_passed:
        c.push_back({"GAP:", m.gap_figure, t == Tag::passed_you ? kTagRed : kGoodGreen});
        c.push_back({"NOW:", m.pos});
        break;
    case Tag::pace: // one cell: the words are long for this space
        if (!m.has_pace || std::fabs(m.per_lap) < 0.05f)
            c.push_back({"YOU TWO:", "LEVEL"});
        else {
            char buf[24];
            std::snprintf(buf, sizeof buf, "%.1fs/LAP", std::fabs(m.per_lap));
            c.push_back({m.per_lap < 0 ? "FASTER BY:" : "SLOWER BY:", buf, m.per_lap < 0 ? kGoodGreen : kBadAmber});
        }
        break;
    case Tag::rejoined:
        c.push_back({"GAP:", m.gap_figure, gap_rgba(m)});
        if (m.tyre)
            c.push_back({"TYRE:", std::string(1, m.tyre), compound_rgba(m.tyre)});
        break;
    case Tag::teammate_out:
        c.push_back({"RETIRED:", "LAP " + std::to_string(m.lap_now)});
        break;
    case Tag::box_occupied: // heading for the pit entry while the teammate is in the pits
        c.push_back({"TEAMMATE:", "IN THE BOX", kBadAmber});
        break;
    case Tag::double_stack: // both cars in the pit lane
        c.push_back({"BOTH CARS:", "IN THE PIT LANE", kTagRed});
        break;
    }
    return c;
}

// Native: the header above the tower row. Plain (navy, regular weight) for the teammate and tyres; for an event a
// solid band in heavy capitals, as the game's YELLOW FLAG and OVERTAKE BACKMARKER.
struct NativeHead {
    bool band = false;
    std::string text, sub;
    uint32_t rgba = 0, ink = kInkWhite;
};

inline NativeHead native_head(const CardModel &m, Tag t)
{
    NativeHead h;
    if (t == Tag::teammate) {
        h.text = "TEAMMATE";
        h.sub = m.h2h;
        return h;
    }
    if (t == Tag::tyres) {
        h.text = "TYRES";
        if (m.tyre_laps >= 0)
            h.sub = laps_text(m.tyre_laps);
        if (m.wear_pct >= 0)
            h.sub += (h.sub.empty() ? "" : " · ") + std::string("WEAR ") + std::to_string(m.wear_pct) + "%";
        return h;
    }
    if (t == Tag::pace) {
        h.text = "PACE";
        if (m.has_pace)
            h.sub = std::fabs(m.per_lap) < 0.05f ? "LEVEL ON PACE" : "YOU " + pace_text(m.per_lap);
        return h;
    }
    if (t == Tag::rejoined) {
        h.text = "REJOINED";
        if (m.stop_count > 0)
            h.sub = "STOP " + std::to_string(m.stop_count);
        return h;
    }
    TagLook l = tag_look(t);
    h.band = true;
    h.text = l.text;
    h.rgba = l.rgba;
    h.ink = l.ink;
    return h;
}

inline std::string native_gap_cell(const CardModel &m, Tag t)
{
    return t == Tag::pit_lane ? "PIT" : t == Tag::teammate_out ? "DNF" : m.gap_figure;
}

// The battle alert's title (BattleAlert, 1.3) as a tag. "YOU PASSED YOUR TEAMMATE" also contains "PASSED YOU".
inline Tag tag_for_battle(std::string_view title)
{
    if (title.rfind("YOU PASSED", 0) == 0)
        return Tag::you_passed;
    if (title.find("PASSED YOU") != std::string_view::npos)
        return Tag::passed_you;
    return Tag::closing;
}

// The show-card key setting as a Windows virtual-key code, 0 for off (or anything unknown).
inline uint32_t show_key_vk(std::string_view v)
{
    return v == "f5" ? 0x74u : v == "f6" ? 0x75u : v == "f8" ? 0x77u : 0u;
}

// 2.0.1: DOUBLE STACK fires once each time both cars are in the pit lane together, whoever came in second.
struct DoubleStack {
    bool step(bool me_in_lane, bool tm_in_lane)
    {
        bool both = me_in_lane && tm_in_lane, fire = both && !was_;
        was_ = both;
        return fire;
    }
    void reset() { was_ = false; }

  private:
    bool was_ = false;
};

// 2.1: the PACE card every five of your laps, once the trend is known.
struct PacePrompt {
    bool step(int laps_done, bool has_pace)
    {
        if (laps_done <= 0 || laps_done % 5 != 0 || laps_done == last_)
            return false;
        last_ = laps_done; // one look per lap count, known pace or not
        return has_pace;
    }
    void reset() { last_ = -1; }

  private:
    int last_ = -1;
};

// 2.1: TEAMMATE OUT once, when the teammate goes from running to retired (DNF, DSQ, NC or retired). A car
// already out when first seen announces nothing.
struct OutWatch {
    bool step(uint8_t result_status)
    {
        bool out = result_status >= 4 && result_status <= 7;
        bool fire = out && seen_ && !was_out_;
        seen_ = true;
        was_out_ = out;
        return fire;
    }
    void reset() { seen_ = was_out_ = false; }

  private:
    bool seen_ = false, was_out_ = false;
};

// ---- Geometry (design units are 1080p pixels) ----

inline constexpr float kNatW = 453, kNatHead = 36, kNatBand = 50, kNatRow = 38, kNatGapCell = 151;
inline constexpr float kBcW = 470, kBcH = 62;

inline float native_height(bool band) { return (band ? kNatBand : kNatHead) + kNatRow; }

struct Frame {
    float x = 0, y = 0, s = 1;
    float X(float d) const { return x + d * s; }
    float Y(float d) const { return y + d * s; }
};

// A dw x dh design scaled uniformly into the slot box, anchored at its top-left: the card grows down from the slot.
inline Frame fit_frame(float x, float y, float w, float h, float dw, float dh)
{
    return Frame{x, y, std::max(0.01f, std::min(w / dw, h / dh))};
}

} // namespace tt
