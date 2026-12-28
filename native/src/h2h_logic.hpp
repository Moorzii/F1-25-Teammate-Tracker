// Teammate Tracker 1.1: the career head-to-head, the pace trend and the card position presets.
// Pure logic (no game, no SDK), tested on the host by tests/h2h_tests.inc.
#pragma once

#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "tracker_logic.hpp"

namespace tt {

// ---- Head-to-head ----

enum class H2hKind { quali, race };

// One settled point. winner: +1 you, -1 your teammate, 0 nobody (both out of the race).
struct H2hPoint {
    int season = 0;
    int round = 0;
    H2hKind kind = H2hKind::race;
    uint32_t teammate_id = 0;
    int winner = 0;
};

// "s3 r7 race 412 +1": one line per point in h2h/<career key>.txt.
inline std::string h2h_line(const H2hPoint &p)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "s%d r%d %s %u %s", p.season, p.round, p.kind == H2hKind::quali ? "quali" : "race",
                  p.teammate_id, p.winner > 0 ? "+1" : p.winner < 0 ? "-1" : "0");
    return buf;
}

namespace detail {
inline std::string_view next_word(std::string_view &s)
{
    size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string_view::npos) {
        s = {};
        return {};
    }
    size_t b = s.find_first_of(" \t\r", a);
    std::string_view w = s.substr(a, b == std::string_view::npos ? std::string_view::npos : b - a);
    s = b == std::string_view::npos ? std::string_view{} : s.substr(b);
    return w;
}

template <class T> inline bool to_num(std::string_view w, T &out)
{
    if (w.empty())
        return false;
    auto r = std::from_chars(w.data(), w.data() + w.size(), out);
    return r.ec == std::errc{} && r.ptr == w.data() + w.size();
}
} // namespace detail

inline std::optional<H2hPoint> parse_h2h_line(std::string_view line)
{
    using namespace detail;
    H2hPoint p;
    std::string_view s = next_word(line), r = next_word(line), k = next_word(line), t = next_word(line),
                     w = next_word(line);
    if (s.size() < 2 || s[0] != 's' || !to_num(s.substr(1), p.season))
        return std::nullopt;
    if (r.size() < 2 || r[0] != 'r' || !to_num(r.substr(1), p.round))
        return std::nullopt;
    if (k == "quali")
        p.kind = H2hKind::quali;
    else if (k == "race")
        p.kind = H2hKind::race;
    else
        return std::nullopt;
    if (!to_num(t, p.teammate_id))
        return std::nullopt;
    if (w == "+1")
        p.winner = 1;
    else if (w == "-1")
        p.winner = -1;
    else if (w == "0")
        p.winner = 0;
    else
        return std::nullopt;
    return p;
}

class H2hBook {
public:
    struct Score {
        int q_me = 0, q_tm = 0, r_me = 0, r_tm = 0;
    };

    // Reads a whole file; a later line for the same session replaces an earlier one. Bad lines are skipped.
    void load(std::string_view text)
    {
        points_.clear();
        skipped_ = 0;
        while (!text.empty()) {
            size_t nl = text.find('\n');
            std::string_view line = text.substr(0, nl);
            text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
            if (line.find_first_not_of(" \t\r") == std::string_view::npos)
                continue;
            if (auto p = parse_h2h_line(line))
                points_[key(*p)] = p->winner;
            else
                ++skipped_;
        }
    }

    // True when the point is new or changes the stored winner (then it should be saved and announced).
    bool settle(const H2hPoint &p)
    {
        auto [it, added] = points_.try_emplace(key(p), p.winner);
        if (added)
            return true;
        if (it->second == p.winner)
            return false;
        it->second = p.winner;
        return true;
    }

    Score score(int season, uint32_t teammate_id) const
    {
        Score s;
        for (const auto &[k, winner] : points_) {
            auto [ks, kr, kind, tm] = k;
            (void)kr;
            if (ks != season || tm != teammate_id)
                continue;
            int &me = kind == int(H2hKind::quali) ? s.q_me : s.r_me;
            int &them = kind == int(H2hKind::quali) ? s.q_tm : s.r_tm;
            if (winner > 0)
                ++me;
            else if (winner < 0)
                ++them;
        }
        return s;
    }

    size_t skipped() const { return skipped_; }
    size_t size() const { return points_.size(); }

private:
    using Key = std::tuple<int, int, int, uint32_t>;
    static Key key(const H2hPoint &p) { return {p.season, p.round, int(p.kind), p.teammate_id}; }
    std::map<Key, int> points_;
    size_t skipped_ = 0;
};

// Lower grid slot wins; 0 when either slot is unknown.
inline int quali_winner(int my_grid, int tm_grid)
{
    if (my_grid <= 0 || tm_grid <= 0 || my_grid == tm_grid)
        return 0;
    return my_grid < tm_grid ? 1 : -1;
}

// Classified (finished, status 3) beats not classified; both classified: the better position.
inline int race_winner(uint8_t my_status, int my_pos, uint8_t tm_status, int tm_pos)
{
    bool me = my_status == 3, tm = tm_status == 3;
    if (me && tm)
        return my_pos == tm_pos ? 0 : my_pos < tm_pos ? 1 : -1;
    if (me != tm)
        return me ? 1 : -1;
    return 0;
}

// "H2H  Q 7-3  R 5-5": the draw puts a dot in each double space.
inline std::string h2h_header(const H2hBook::Score &s)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "H2H  Q %d-%d  R %d-%d", s.q_me, s.q_tm, s.r_me, s.r_tm);
    return buf;
}

inline std::string h2h_toast(H2hKind kind, const H2hBook::Score &s, std::string_view surname)
{
    char buf[96];
    bool q = kind == H2hKind::quali;
    std::snprintf(buf, sizeof buf, "%s H2H: YOU %d-%d %.*s", q ? "QUALI" : "RACE", q ? s.q_me : s.r_me,
                  q ? s.q_tm : s.r_tm, int(surname.empty() ? 8 : surname.size()),
                  surname.empty() ? "TEAMMATE" : surname.data());
    return buf;
}

// What the watcher needs to know about the session, read by the game glue.
struct H2hContext {
    bool career = false;      // a Driver Career or My Team career is loaded
    int season = -1;          // the standings' season index, -1 unknown
    int round = 0;
    uint32_t generation = 0;  // live session generation: a restart is a new one
    bool race = false;        // a race session (types 15 to 17)
    uint32_t teammate_id = 0; // the teammate's driver id, 0 unknown
};

// Turns a race into points: qualifying from the starting grid (the first frame both grid slots are known), the
// race from the classification once neither car is still running. Each at most once per session generation.
// The season, round and teammate are fixed when a race session starts: the career can move on to the next
// round before the results are in. flush() settles a race the live data stopped showing (you skipped to the
// results, or retired and let the game finish it); a race left while both cars were running settles nothing.
class H2hWatcher {
public:
    std::vector<H2hPoint> step(const H2hContext &c, const CarView *me, const CarView *tm)
    {
        std::vector<H2hPoint> out;
        if (!c.career || !c.race || c.season < 0 || c.round < 1 || c.teammate_id == 0 || !me || !tm)
            return out;
        if (!armed_ || c.generation != generation_) {
            out = flush(); // a restart or a flashback: the old race first, if it was decided
            armed_ = true;
            generation_ = c.generation;
            season_ = c.season;
            round_ = c.round;
            teammate_ = c.teammate_id;
            quali_done_ = race_done_ = false;
        }
        me_ = *me;
        tm_ = *tm;
        have_cars_ = true;
        H2hPoint p{season_, round_, H2hKind::quali, teammate_, 0};
        if (!quali_done_ && me->grid > 0 && tm->grid > 0) {
            quali_done_ = true;
            p.winner = quali_winner(me->grid, tm->grid);
            out.push_back(p);
        }
        if (!race_done_ && me->result_status >= 3 && tm->result_status >= 3) {
            race_done_ = true;
            p.kind = H2hKind::race;
            p.winner = race_winner(me->result_status, me->position, tm->result_status, tm->position);
            out.push_back(p);
        }
        return out;
    }

    // The race session is over (live data gone, another session, a restart): settle what the last frame decided.
    std::vector<H2hPoint> flush()
    {
        std::vector<H2hPoint> out;
        if (armed_ && have_cars_ && !race_done_) {
            uint8_t m = me_.result_status, t = tm_.result_status;
            int winner = 2; // undecided
            if (m >= 3 && t >= 3)
                winner = race_winner(m, me_.position, t, tm_.position);
            else if (m == 3 && t == 2)
                winner = 1; // you took the flag first
            else if (m >= 4 && t == 2)
                winner = -1; // you're out, they're still going
            if (winner != 2)
                out.push_back(H2hPoint{season_, round_, H2hKind::race, teammate_, winner});
        }
        armed_ = false;
        have_cars_ = false;
        race_done_ = true;
        return out;
    }

    void reset()
    {
        armed_ = have_cars_ = false;
        generation_ = 0;
        quali_done_ = race_done_ = false;
    }

private:
    bool armed_ = false, have_cars_ = false;
    uint32_t generation_ = 0;
    int season_ = 0, round_ = 0;
    uint32_t teammate_ = 0;
    bool quali_done_ = false, race_done_ = false;
    CarView me_, tm_;
};

// ---- Pace trend ----

// The teammate's pace against yours over the last three clean laps both of you completed. A lap is clean when
// neither car was in the pit lane during it, no safety car or virtual safety car was out, and it isn't lap 1.
class PaceTrend {
public:
    void step(const CarView &me, const CarView &tm, bool safety_car)
    {
        // First look after a reset (or a rewind): the laps already done were never watched, so none count.
        if (!seeded_ || me.laps_completed < me_done_ || tm.laps_completed < tm_done_) {
            seeded_ = true;
            me_done_ = me.laps_completed;
            tm_done_ = tm.laps_completed;
        }
        // Without pit lane data a pit lap can't be told from a clean one: every lap is dirty.
        if (!me.has_pit_lane || !tm.has_pit_lane)
            safety_car = true;
        // The lap each car is on is laps_completed + 1: mark it dirty for a pit visit or a safety car.
        if (me.pit_status != 0 || safety_car)
            lap(me.laps_completed + 1).dirty = true;
        if (tm.pit_status != 0 || safety_car)
            lap(tm.laps_completed + 1).dirty = true;
        if (me.laps_completed > me_done_) {
            me_done_ = me.laps_completed;
            lap(me_done_).me_ms = me.last_lap_ms;
        }
        if (tm.laps_completed > tm_done_) {
            tm_done_ = tm.laps_completed;
            lap(tm_done_).tm_ms = tm.last_lap_ms;
        }
        while (laps_.size() > 12)
            laps_.erase(laps_.begin());
    }

    // Seconds a lap, positive when the teammate is faster; nothing until three clean laps.
    std::optional<float> per_lap() const
    {
        float sum = 0;
        int n = 0;
        for (auto it = laps_.rbegin(); it != laps_.rend() && n < 3; ++it) {
            const Lap &l = it->second;
            if (it->first <= 1 || l.dirty || !l.me_ms || !l.tm_ms)
                continue;
            if (std::fabs(float(l.me_ms) - float(l.tm_ms)) > kOutlierMs) // a spin, a crash, a long lock-up
                continue;
            sum += (float(l.me_ms) - float(l.tm_ms)) / 1000.0f;
            ++n;
        }
        if (n < 3)
            return std::nullopt;
        return sum / 3.0f;
    }

    // Laps that would count, for the test builds' state line.
    int clean_laps() const
    {
        int n = 0;
        for (const auto &[num, l] : laps_)
            if (num > 1 && !l.dirty && l.me_ms && l.tm_ms &&
                std::fabs(float(l.me_ms) - float(l.tm_ms)) <= kOutlierMs)
                ++n;
        return n;
    }

    void reset()
    {
        laps_.clear();
        me_done_ = tm_done_ = 0;
        seeded_ = false;
    }

    static constexpr float kOutlierMs = 3000;

private:
    struct Lap {
        uint32_t me_ms = 0, tm_ms = 0;
        bool dirty = false;
    };
    Lap &lap(uint32_t n) { return laps_[n]; }
    std::map<uint32_t, Lap> laps_;
    uint32_t me_done_ = 0, tm_done_ = 0;
    bool seeded_ = false;
};

// The gap label while the trend is clear (0.1 s a lap or more). tm_behind: the teammate is behind you.
inline std::optional<std::string> trend_label(bool tm_behind, float per_lap)
{
    if (std::fabs(per_lap) < 0.1f)
        return std::nullopt;
    const char *words = tm_behind ? (per_lap > 0 ? "BEHIND - CLOSING" : "BEHIND - DROPPING")
                                  : (per_lap > 0 ? "AHEAD - PULLING AWAY" : "AHEAD - YOU GAIN");
    char buf[48];
    std::snprintf(buf, sizeof buf, "%s %.1f/LAP", words, std::fabs(per_lap));
    return std::string(buf);
}

// The gap between you is growing (an up triangle) or shrinking (down).
inline bool gap_growing(bool tm_behind, float per_lap) { return tm_behind ? per_lap < 0 : per_lap > 0; }

// ---- Card position presets ----

enum class Preset { editor, beside_tower, bottom_left, right_side, bottom_centre };

inline Preset parse_preset(std::string_view v)
{
    if (v == "beside_tower")
        return Preset::beside_tower;
    if (v == "bottom_left")
        return Preset::bottom_left;
    if (v == "right_side")
        return Preset::right_side;
    if (v == "bottom_centre")
        return Preset::bottom_centre;
    return Preset::editor;
}

// 2.0: the card slot's size as a share of the screen: 453 x 126 at 1080p, the Native card with an event band.
inline constexpr float kSlotW = 0.236f, kSlotH = 0.117f;

// The preset's box in pixels: the slot's size (kSlotW x kSlotH of the screen) times the HUD editor's scale, from the
// preset's top-left corner, kept on screen. Nothing for the HUD editor's own placement.
inline std::optional<Box> preset_rect(Preset p, float fb_w, float fb_h, float scale)
{
    float fx, fy;
    switch (p) {
    case Preset::beside_tower: fx = 0.185f, fy = 0.47f; break;
    case Preset::bottom_left: fx = 0.02f, fy = 0.80f; break;
    case Preset::right_side: fx = 0.75f, fy = 0.40f; break;
    case Preset::bottom_centre: fx = 0.382f, fy = 0.80f; break;
    default: return std::nullopt;
    }
    if (!(scale > 0))
        scale = 1;
    Box b{fx * fb_w, fy * fb_h, kSlotW * fb_w * scale, kSlotH * fb_h * scale};
    b.x = std::fmax(0.0f, std::fmin(b.x, fb_w - b.w));
    b.y = std::fmax(0.0f, std::fmin(b.y, fb_h - b.h));
    return b;
}

// ---- Onto the card ----

// The score into the header, and the pace trend in place of a plain gap label ("BEHIND YOU" / "AHEAD OF YOU");
// never over IN PITS, a lapped gap, a best lap or OUT.
inline void apply_extras(CardModel &m, std::optional<std::string> h2h, std::optional<float> per_lap)
{
    if (h2h)
        m.h2h = *h2h;
    if (per_lap) { // 2.1: kept for the PACE card, whatever the gap label says
        m.has_pace = true;
        m.per_lap = *per_lap;
    }
    bool behind = m.gap_label == "BEHIND YOU", ahead = m.gap_label == "AHEAD OF YOU";
    if (!per_lap || !(behind || ahead))
        return;
    if (auto label = trend_label(behind, *per_lap)) {
        m.gap_label = *label;
        m.has_trend = true;
        m.trend_up = gap_growing(behind, *per_lap);
    }
}

// ---- 1.2: championship points battle ----

inline constexpr uint32_t kNoTeam = 0xFFFFFFFFu; // the standings' "no team"

// One drivers' championship row, as much of it as the points battle needs.
struct StandingRow {
    uint32_t team = kNoTeam;
    int points = 0;
    bool player = false;
};

struct PointsPair {
    int me = 0, tm = 0;
};

// Your points and your teammate's: the teammate is the other driver on the player's team.
inline std::optional<PointsPair> points_pair(const std::vector<StandingRow> &rows)
{
    const StandingRow *me = nullptr;
    for (const auto &r : rows)
        if (r.player)
            me = &r;
    if (!me || me->team == kNoTeam)
        return std::nullopt;
    for (const auto &r : rows)
        if (&r != me && !r.player && r.team == me->team)
            return PointsPair{me->points, r.points};
    return std::nullopt;
}

inline std::string points_header(PointsPair p)
{
    char buf[40];
    std::snprintf(buf, sizeof buf, "PTS  %d-%d", p.me, p.tm);
    return buf;
}

// The header swaps every 5 s between the head-to-head and the points; one of them empty: the other.
inline const std::string &header_pick(const std::string &h2h, const std::string &pts, double now_s)
{
    if (h2h.empty())
        return pts;
    if (pts.empty())
        return h2h;
    return std::fmod(now_s, 10.0) < 5.0 ? h2h : pts;
}

// ---- 1.2: race recap ----

// "P5", or DNF (retired, not classified) / DSQ.
inline std::string finish_text(uint8_t status, int pos)
{
    if (status == 5)
        return "DSQ";
    if (status == 4 || status == 6 || status == 7)
        return "DNF";
    return "P" + std::to_string(pos);
}

// The recap shows for 10 s from the first frame both cars are done, once per session generation.
class RecapGate {
public:
    static constexpr double kSeconds = 10;

    bool step(double now, uint32_t generation, bool both_done)
    {
        if (generation != generation_) {
            generation_ = generation;
            done_ = false;
        }
        if (done_ || !both_done)
            return false;
        done_ = true;
        until_ = now + kSeconds;
        return true;
    }

    bool showing(double now) const { return now < until_; }

private:
    uint32_t generation_ = 0;
    bool done_ = false;
    double until_ = -1;
};

// The card follows the game's race HUD; the recap alone also stays through a cutscene (the celebration after the
// flag), never over a menu, the pause menu, a replay or photo mode.
inline constexpr uint8_t kHudCutscene = 2; // SWOFTY_LIVE_HUD_CUTSCENE

inline bool hud_ok_for(bool hud_visible, uint8_t hidden_by, bool recap)
{
    return hud_visible || (recap && hidden_by == kHudCutscene);
}

// ---- 1.2.1: the game's own tyre icon ----

// Which tyre icon to load: the game's icon for the teammate's fitted tyre (live::tyre_icon_texture), which follows
// any addon that restyles the tyres. Shown only while the loaded icon is the fitted tyre's; otherwise the card
// draws its coloured roundel.
class TyreIcon {
public:
    // The reference to load now, if any: a new one, or one that didn't load yet. Nothing when the current one is
    // already loaded. No reference at all: no icon, the roundel.
    std::optional<std::string> to_load(const std::optional<std::string> &ref)
    {
        if (!ref || ref->empty()) {
            current_.clear();
            showing_ = false;
            return std::nullopt;
        }
        if (*ref != current_) {
            current_ = *ref;
            showing_ = false;
        }
        if (showing_)
            return std::nullopt;
        return current_;
    }

    void loaded(const std::string &ref, bool ok)
    {
        current_ = ref;
        showing_ = ok;
    }

    bool showing() const { return showing_; }
    const std::string &current() const { return current_; }

    void reset()
    {
        current_.clear();
        showing_ = false;
    }

private:
    std::string current_;
    bool showing_ = false;
};

// When the game's icon can't be read (an addon renamed it in memory, which the launcher's image reader can't see),
// Pirelli's own names for the extra compounds still give the roundel its letters and colour. Soft, medium and hard
// are left to the game's icon, which loads for them.
struct TyreLook {
    std::string text;
    uint32_t rgba;
};

inline std::optional<TyreLook> look_from_icon(std::string_view ref)
{
    size_t dot = ref.rfind('.');
    std::string name(dot == std::string_view::npos ? ref : ref.substr(dot + 1));
    for (char &c : name)
        c = char(std::tolower((unsigned char)c));
    if (name == "hypersoft")
        return TyreLook{"HS", 0xF266B3FFu};
    if (name == "ultrasoft")
        return TyreLook{"US", 0x9B4FD6FFu};
    if (name == "supersoft")
        return TyreLook{"SS", 0xE8202AFFu};
    if (name == "superhard")
        return TyreLook{"SH", 0xF28C28FFu};
    return std::nullopt;
}

// A small code for passing the look between threads: 0 none, 1 HS, 2 US, 3 SS, 4 SH.
inline int look_code(const TyreLook &l)
{
    return l.text == "HS" ? 1 : l.text == "US" ? 2 : l.text == "SS" ? 3 : l.text == "SH" ? 4 : 0;
}

inline std::optional<TyreLook> look_from_code(int code)
{
    static const char *names[] = {"", "HyperSoft", "UltraSoft", "SuperSoft", "SuperHard"};
    if (code < 1 || code > 4)
        return std::nullopt;
    return look_from_icon(names[code]);
}

// ---- 1.2.2: the game's own tyre colour and letters ----

// The game database stores colours as signed 32-bit ARGB; the card draws RGBA. No alpha given: opaque.
inline uint32_t rgba_from_argb(int64_t argb)
{
    uint32_t v = uint32_t(argb);
    uint32_t a = v >> 24;
    return (v << 8) | (a ? a : 0xFFu);
}

// The letters the card shows for a tyre type, from its name in the game's tyre table.
inline std::string tyre_letters(std::string_view name)
{
    std::string n(name);
    for (char &c : n)
        c = char(std::tolower((unsigned char)c));
    static const std::pair<const char *, const char *> known[] = {
        {"hypersoft", "HS"}, {"ultrasoft", "US"}, {"supersoft", "SS"}, {"superhard", "SH"}, {"soft", "S"},
        {"medium", "M"},     {"hard", "H"},       {"intermediate", "I"}, {"inter", "I"},    {"wet", "W"}};
    for (auto [k, v] : known)
        if (n == k)
            return v;
    std::string out(name.substr(0, 2));
    for (char &c : out)
        c = char(std::toupper((unsigned char)c));
    return out;
}

// The fitted tyre as the game itself shows it: colour and letters.
struct GameTyre {
    uint32_t rgba = 0;
    std::string text;
};

// Packed into one 64-bit value for the paint thread: rgba, two letters, a "set" bit. 0 means none.
inline uint64_t pack_game_tyre(const GameTyre &t)
{
    uint64_t a = t.text.size() > 0 ? uint8_t(t.text[0]) : 0, b = t.text.size() > 1 ? uint8_t(t.text[1]) : 0;
    return (uint64_t(t.rgba) << 32) | (a << 16) | (b << 8) | 1u;
}

inline std::optional<GameTyre> unpack_game_tyre(uint64_t v)
{
    if (!(v & 1u))
        return std::nullopt;
    GameTyre t;
    t.rgba = uint32_t(v >> 32);
    if (char a = char((v >> 16) & 0xFF))
        t.text += a;
    if (char b = char((v >> 8) & 0xFF))
        t.text += b;
    return t;
}

// A colour the game stores as text: "#RRGGBB", "RRGGBB", "0xAARRGGBB", or a signed ARGB number.
inline std::optional<uint32_t> colour_from_text(std::string_view t)
{
    if (t.empty())
        return std::nullopt;
    bool hex = false;
    if (t[0] == '#')
        t.remove_prefix(1), hex = true;
    else if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X'))
        t.remove_prefix(2), hex = true;
    else if (t.size() == 6 && t.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos)
        hex = true;
    if (hex) {
        if (t.size() != 6 && t.size() != 8)
            return std::nullopt;
        uint64_t v = 0;
        auto r = std::from_chars(t.data(), t.data() + t.size(), v, 16);
        if (r.ec != std::errc{} || r.ptr != t.data() + t.size())
            return std::nullopt;
        return t.size() == 6 ? uint32_t((v << 8) | 0xFF) : rgba_from_argb(int64_t(v));
    }
    int64_t v = 0;
    auto r = std::from_chars(t.data(), t.data() + t.size(), v);
    if (r.ec != std::errc{} || r.ptr != t.data() + t.size())
        return std::nullopt;
    return rgba_from_argb(v);
}

// The colour the game draws each of its own tyre types in (tyres.visual_compounds stat ids, which the live data's
// tyre_visual names). Addons and car packs point tyres at these types, so the type says the colour: the 2018 range
// for 0 to 6, inter and wet, and the modern soft, medium and hard. Other types: no guess.
inline std::optional<uint32_t> colour_for_type(uint32_t type)
{
    switch (type) {
    case 0: return 0xF266B3FFu;  // HyperSoft
    case 1: return 0x9B4FD6FFu;  // UltraSoft
    case 2: return 0xE8202AFFu;  // SuperSoft
    case 3: return 0xF2C400FFu;  // Soft (2018)
    case 4: return 0xF0F0F0FFu;  // Medium (2018)
    case 5: return 0x5BC8F5FFu;  // Hard (2018)
    case 6: return 0xF28C28FFu;  // SuperHard
    case 7: return 0x3BB54AFFu;  // Intermediate
    case 8: return 0x2F7FE0FFu;  // Wet
    case 16: return 0xE8202AFFu; // Soft
    case 17: return 0xF2C400FFu; // Medium
    case 18: return 0xF0F0F0FFu; // Hard
    default: return std::nullopt;
    }
}

// ---- 1.3: battle alerts ----

struct BattleInput {
    bool race = false;
    int laps_done = 0;        // your completed laps: quiet on lap 1
    bool have_gap = true;
    double gap_s = 0;         // teammate's gap to the leader minus yours: positive, they're behind you
    int me_pos = 0, tm_pos = 0;
    bool me_in_pits = false, tm_in_pits = false;
    bool safety_car = false;  // safety car or virtual safety car
};

struct BattleToast {
    std::string title;        // "TEAMMATE 0.8s BEHIND", "TEAMMATE PASSED YOU", ...
    int tm_pos = 0;           // the teammate's place, for the detail line
};

// One notification when the gap closes under 1.0 s (re-armed once it opens past 2.0 s, at most one a minute),
// and one when you swap places on track (not a pit shuffle, at most one every 20 s). Quiet on lap 1, under a
// safety car, while either car is in the pit lane, and outside races.
class BattleAlert {
public:
    static constexpr double kClose = 1.0, kRearm = 2.0, kCloseCooldown = 60, kSwapCooldown = 20, kPitShuffle = 10;

    std::optional<BattleToast> step(double now, const BattleInput &in)
    {
        if (in.me_in_pits || in.tm_in_pits)
            last_pit_ = now;
        std::optional<BattleToast> out;
        bool quiet = !in.race || in.laps_done < 1 || in.safety_car || in.me_in_pits || in.tm_in_pits;

        // Places: track the order every frame, alert only on a clean swap.
        if (in.me_pos > 0 && in.tm_pos > 0 && in.me_pos != in.tm_pos) {
            int order = in.me_pos < in.tm_pos ? 1 : -1; // 1: you're ahead
            if (order_ != 0 && order != order_ && !quiet && now - last_pit_ >= kPitShuffle &&
                now - last_swap_ >= kSwapCooldown) {
                last_swap_ = now;
                out = BattleToast{order > 0 ? "YOU PASSED YOUR TEAMMATE" : "TEAMMATE PASSED YOU", in.tm_pos};
            }
            order_ = order;
        }
        if (out || quiet || !in.have_gap)
            return out;

        // Closing in.
        double gap = std::fabs(in.gap_s);
        if (gap > kRearm)
            armed_ = true;
        if (armed_ && gap < kClose && now - last_close_ >= kCloseCooldown) {
            armed_ = false;
            last_close_ = now;
            char buf[48];
            std::snprintf(buf, sizeof buf, "TEAMMATE %.1fs %s", gap, in.gap_s >= 0 ? "BEHIND" : "AHEAD");
            out = BattleToast{buf, in.tm_pos};
        }
        return out;
    }

    void reset() { *this = BattleAlert{}; }

private:
    bool armed_ = true;
    int order_ = 0;
    double last_close_ = -1e9, last_swap_ = -1e9, last_pit_ = -1e9;
};

} // namespace tt
