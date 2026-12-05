// Teammate Tracker logic: pure C++, no Swofty or Windows headers, so it is unit-tested on the host.
// teammate_tracker.cpp adapts swofty::live to CarView and runs Tracker::step every frame.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tt {

// One car, as far as the live state gave it this frame. A has_* flag clear means "unknown".
struct CarView {
    uint32_t vehicle = 0;
    bool racer = false;
    bool has_garage = false;
    uint8_t pit_box = 0;
    bool has_team = false;
    uint16_t team_id = 0;
    int32_t position = 0;      // 1-based, 0 unknown
    uint8_t result_status = 2; // 2 running, 3 finished, 4 DNF, 5 DSQ, 6 NC, 7 retired
    bool has_pit_lane = false;
    uint8_t pit_status = 0;    // 0 on track, 1 pit lane, 2 pit box
    uint8_t pit_stops = 0;
    bool has_gap = false;
    int32_t gap_leader_ms = 0;
    bool has_progress = false;
    float lap_m = 0, total_m = 0;
    char tyre_letter = 0;      // 'S' 'M' 'H' 'I' 'W', 0 unknown
    int tyre_stint_laps = -1;  // -1 unknown
    uint32_t laps_completed = 0; // 1.1: for the pace trend
    uint32_t last_lap_ms = 0;    // 0 unknown
    float worst_wear = -1;     // percent, -1 unknown
    int grid = 0;              // 0 unknown
    float time_penalty_s = 0;
    uint8_t drive_through = 0, stop_go = 0;
    uint32_t best_lap_ms = 0;  // fastest valid lap this session, 0 none
};

// ---- Which car is the teammate ----

enum class PickMethod { none, pit_box, team_id };
enum class PickWhy { found, no_player_data, none_matched, several_matched };

struct Pick {
    std::optional<uint32_t> vehicle;
    PickMethod method = PickMethod::none;
    PickWhy why = PickWhy::no_player_data;
};

inline const char *name(PickMethod m)
{
    switch (m) {
    case PickMethod::pit_box: return "pit_box";
    case PickMethod::team_id: return "team_id";
    default: return "none";
    }
}

inline const char *name(PickWhy w)
{
    switch (w) {
    case PickWhy::found: return "found";
    case PickWhy::no_player_data: return "no_player_data";
    case PickWhy::none_matched: return "none_matched";
    default: return "several_matched";
    }
}

// Both cars of a team share a pit box (garage index = 2 x team slot + seat). The UDP team id is the
// fallback when the garage isn't read.
inline Pick pick_teammate(const CarView &player, std::span<const CarView> cars)
{
    Pick p;
    if (player.has_garage)
        p.method = PickMethod::pit_box;
    else if (player.has_team)
        p.method = PickMethod::team_id;
    else
        return p; // no_player_data

    int matches = 0;
    for (const CarView &c : cars) {
        if (!c.racer || c.vehicle == player.vehicle)
            continue;
        bool same = p.method == PickMethod::pit_box ? (c.has_garage && c.pit_box == player.pit_box)
                                                    : (c.has_team && c.team_id == player.team_id);
        if (same) {
            ++matches;
            p.vehicle = c.vehicle;
        }
    }
    if (matches == 1) {
        p.why = PickWhy::found;
    } else {
        p.vehicle.reset();
        p.why = matches == 0 ? PickWhy::none_matched : PickWhy::several_matched;
    }
    return p;
}

// ---- Card text ----

inline bool in_pits(const CarView &c) { return c.has_pit_lane && c.pit_status != 0; }

enum class Status { on_track, pit_lane, pit_box, finished, out };

inline Status status_of(const CarView &c)
{
    if (c.result_status >= 4 && c.result_status <= 7)
        return Status::out;
    if (c.result_status == 3)
        return Status::finished;
    if (c.has_pit_lane && c.pit_status == 1)
        return Status::pit_lane;
    if (c.has_pit_lane && c.pit_status == 2)
        return Status::pit_box;
    return Status::on_track;
}

struct GapText {
    std::string figure, label;
};

// The teammate's gap to you, from each car's gap to the leader. A lapped car's gap is invalid in the
// game, so whole laps come from the distance covered.
inline GapText gap_text(const CarView &me, const CarView &tm, float track_length_m)
{
    if (status_of(tm) == Status::out)
        return {"–", "OUT"};
    if (in_pits(tm))
        return {"–", "IN PITS"};
    if (in_pits(me))
        return {"–", ""}; // the game blanks your gap while you're in the pits

    bool tm_behind;
    if (me.position > 0 && tm.position > 0)
        tm_behind = tm.position > me.position;
    else if (me.has_progress && tm.has_progress)
        tm_behind = tm.total_m < me.total_m;
    else
        return {"–", ""};
    const char *label = tm_behind ? "BEHIND YOU" : "AHEAD OF YOU";

    if (me.has_progress && tm.has_progress && track_length_m > 0 && (!me.has_gap || !tm.has_gap)) {
        int laps = int(std::floor(std::fabs(me.total_m - tm.total_m) / track_length_m));
        if (laps >= 1) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%c%d LAP%s", tm_behind ? '+' : '-', laps, laps == 1 ? "" : "S");
            return {buf, label};
        }
    }
    if (!me.has_gap || !tm.has_gap)
        return {"–", ""};

    double s = (tm.gap_leader_ms - me.gap_leader_ms) / 1000.0;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%c%.1f", s >= 0 ? '+' : '-', std::fabs(s));
    return {buf, label};
}

inline const char *status_label(Status s)
{
    switch (s) {
    case Status::pit_lane: return "IN PIT LANE";
    case Status::pit_box: return "IN BOX";
    case Status::finished: return "FINISHED";
    case Status::out: return "OUT";
    default: return "ON TRACK";
    }
}

inline std::string penalty_text(const CarView &c)
{
    std::string out;
    auto add = [&](const std::string &part) {
        if (!out.empty())
            out += ' ';
        out += part;
    };
    if (c.time_penalty_s > 0)
        add("+" + std::to_string(int(std::lround(c.time_penalty_s))) + "s");
    if (c.drive_through)
        add("DT");
    if (c.stop_go)
        add("SG");
    return out;
}

// ASCII a-z and the Latin-1 lower-case letters (UTF-8 C3 A0..C3 BE, except C3 B7 '÷'); every other
// byte is left as it is, so other scripts stay intact.
inline std::string upper_latin1(std::string_view s)
{
    std::string out(s);
    for (size_t i = 0; i < out.size(); i++) {
        unsigned char b = (unsigned char)out[i];
        if (b >= 'a' && b <= 'z') {
            out[i] = char(b - 0x20);
        } else if (b == 0xC3 && i + 1 < out.size()) {
            unsigned char n = (unsigned char)out[i + 1];
            if (n >= 0xA0 && n <= 0xBE && n != 0xB7)
                out[i + 1] = char(n - 0x20);
            i++;
        }
    }
    return out;
}

struct NameParts {
    std::string first, surname; // surname upper-cased
};

// The last word is the surname; with reversed (family name first) the first word is.
inline NameParts split_name(std::string_view full, bool reversed)
{
    while (!full.empty() && full.front() == ' ')
        full.remove_prefix(1);
    while (!full.empty() && full.back() == ' ')
        full.remove_suffix(1);
    if (full.empty())
        return {};
    if (reversed) {
        size_t sp = full.find(' ');
        if (sp == std::string_view::npos)
            return {"", upper_latin1(full)};
        return {std::string(full.substr(sp + 1)), upper_latin1(full.substr(0, sp))};
    }
    size_t sp = full.rfind(' ');
    if (sp == std::string_view::npos)
        return {"", upper_latin1(full)};
    return {std::string(full.substr(0, sp)), upper_latin1(full.substr(sp + 1))};
}

inline std::string tyre_line(const CarView &c)
{
    std::string out;
    auto add = [&](const std::string &part) {
        if (!out.empty())
            out += " · ";
        out += part;
    };
    if (c.tyre_letter)
        add(std::string(1, c.tyre_letter));
    if (c.tyre_stint_laps >= 0)
        add(std::to_string(c.tyre_stint_laps) + (c.tyre_stint_laps == 1 ? " LAP" : " LAPS"));
    if (c.worst_wear >= 0)
        add("WEAR " + std::to_string(int(std::lround(c.worst_wear))) + "%");
    return out;
}

inline std::string stops_text(uint8_t stops)
{
    return std::to_string(stops) + (stops == 1 ? " STOP" : " STOPS");
}

// ---- Pit entry, danger zone, warning ----

inline constexpr float kZoneMetres = 1000.0f;
inline constexpr float kFallbackFraction = 0.85f;
inline constexpr size_t kEntrySamples = 5;

inline float circular_distance(float a, float b, float length)
{
    float d = std::fabs(a - b);
    return std::fmin(d, length - d);
}

// The game doesn't say where the pit entry is, so it's learned from where cars enter the pit lane:
// the circular medoid of the last kEntrySamples entries, so an entry next to the line doesn't split.
class PitEntryLearner {
public:
    void reset() { samples_.clear(); }

    void add(float lap_m)
    {
        samples_.push_back(lap_m);
        if (samples_.size() > kEntrySamples)
            samples_.erase(samples_.begin());
    }

    std::optional<float> entry(float track_length_m) const
    {
        if (samples_.empty() || track_length_m <= 0)
            return std::nullopt;
        float best = samples_.back();
        float best_sum = -1;
        for (size_t i = samples_.size(); i-- > 0;) { // newest first: a tie keeps the newer sample
            float sum = 0;
            for (float o : samples_)
                sum += circular_distance(samples_[i], o, track_length_m);
            if (best_sum < 0 || sum < best_sum) {
                best_sum = sum;
                best = samples_[i];
            }
        }
        return best;
    }

    size_t samples() const { return samples_.size(); }

private:
    std::vector<float> samples_;
};

// The kZoneMetres of track before the entry, wrapping at the line. Before any car has pitted, the
// last part of the lap.
inline bool in_danger_zone(float my_lap_m, std::optional<float> entry, float track_length_m)
{
    if (track_length_m <= 0)
        return false;
    if (!entry)
        return my_lap_m >= kFallbackFraction * track_length_m;
    float d = std::fmod(*entry - my_lap_m + track_length_m, track_length_m);
    if (d < 0)
        d += track_length_m;
    return d <= kZoneMetres;
}

// Fires once per approach: the first step where every condition holds and the race HUD shows (a
// replay or flashback doesn't use the warning up). It re-arms when you leave the zone or the teammate
// leaves the pits, and never fires twice within kRefireSeconds, so a car hovering at the zone's edge
// doesn't repeat it.
inline constexpr double kRefireSeconds = 20.0;

struct WarningGate {
    bool fired = false;
    bool ever = false;
    double last_fire_s = 0;

    bool step(double now_s, bool enabled, Status teammate, bool me_on_track, bool in_zone, bool hud_visible = true)
    {
        bool teammate_in = teammate == Status::pit_lane || teammate == Status::pit_box;
        if (!in_zone || !teammate_in) {
            fired = false;
            return false;
        }
        if (!enabled || !me_on_track || !hud_visible || fired)
            return false;
        if (ever && now_s - last_fire_s < kRefireSeconds)
            return false;
        fired = true;
        ever = true;
        last_fire_s = now_s;
        return true;
    }
};

// ---- The per-frame tracker ----

struct SessionView {
    bool live = false;
    uint32_t type = 0;         // 15..17 race
    uint32_t generation = 0;   // bumps when the player's car or the car set changes
    int32_t player = -1;       // vehicle id, -1 none
    float track_length_m = 0;
    bool red_flag = false;     // no pit entry samples while it's out
    bool any_session = false;  // test builds: practice and qualifying count too
    bool hud_visible = true;   // false in menus, replays, flashbacks, pause
};

inline bool is_race(uint32_t type) { return type >= 15 && type <= 17; }

struct FrameOut {
    bool card = false; // a teammate exists in a race session
    std::optional<uint32_t> teammate;
    bool fire_toast = false;
    Status teammate_status = Status::on_track;
    std::vector<std::string> log; // lines to log this frame, without the tag
};

class Tracker {
public:
    FrameOut step(double now_s, const SessionView &s, std::span<const CarView> cars, bool enabled)
    {
        FrameOut out;
        if (!s.live || !(is_race(s.type) || (s.any_session && s.type >= 1 && s.type <= 17)))
            return out;
        if (!started_ || s.generation != generation_ || s.type != type_ ||
            std::fabs(s.track_length_m - track_length_) > 1.0f)
            reset(s);

        const CarView *me = find(cars, s.player);
        if (!me)
            return out;

        learn_entries(cars, s, out);

        // While the race HUD is hidden (grid cinematics, replays, the results) the car table can be
        // reshuffled: keep the teammate and don't pick.
        if (!s.hud_visible) {
            const CarView *kept = teammate_ ? find(cars, int32_t(*teammate_)) : nullptr;
            if (!kept)
                return out;
            out.card = true;
            out.teammate = teammate_;
            out.teammate_status = status_of(*kept);
            return out;
        }
        if (teammate_) {
            const CarView *tm = find(cars, int32_t(*teammate_));
            bool moved = tm && me->has_garage && tm->has_garage && tm->pit_box != me->pit_box;
            if (!tm || moved) {
                out.log.push_back("teammate: vehicle " + std::to_string(*teammate_) +
                                  (moved ? " no longer shares the pit box, picking again" : " is gone, picking again"));
                teammate_.reset();
                picked_once_ = false;
                tm_seen_ = false;
            }
        }
        if (!teammate_ && (!picked_once_ || now_s - last_pick_s_ >= 1.0)) {
            picked_once_ = true;
            last_pick_s_ = now_s;
            Pick p = pick_teammate(*me, cars);
            teammate_ = p.vehicle;
            tm_seen_ = false;
            log_pick(p, *me, cars, out);
        }
        if (!teammate_)
            return out;
        const CarView *tm = find(cars, int32_t(*teammate_));
        out.card = true;
        out.teammate = teammate_;
        out.teammate_status = status_of(*tm);

        if (tm->has_pit_lane && tm_seen_ && tm->pit_status != tm_prev_pit_)
            out.log.push_back("teammate pit status " + std::to_string(tm_prev_pit_) + " -> " +
                              std::to_string(tm->pit_status) + ", stops " + std::to_string(tm->pit_stops));
        if (tm->has_pit_lane) {
            tm_seen_ = true;
            tm_prev_pit_ = tm->pit_status;
        }

        bool me_on_track = status_of(*me) == Status::on_track;
        auto entry = learner_.entry(s.track_length_m);
        bool zone = me->has_progress && in_danger_zone(me->lap_m, entry, s.track_length_m);
        bool was_fired = gate_.fired;
        if (gate_.step(now_s, enabled, out.teammate_status, me_on_track, zone, s.hud_visible)) {
            out.fire_toast = true;
            char buf[128];
            if (entry)
                std::snprintf(buf, sizeof buf, "warning on: you at %.0f m, entry %.0f m, zone learned", me->lap_m, *entry);
            else
                std::snprintf(buf, sizeof buf, "warning on: you at %.0f m, entry – m, zone fallback", me->lap_m);
            out.log.push_back(buf);
        } else if (was_fired && !gate_.fired) {
            out.log.push_back("warning off");
        }
        return out;
    }

    size_t entry_samples() const { return learner_.samples(); }

private:
    static const CarView *find(std::span<const CarView> cars, int32_t vehicle)
    {
        if (vehicle < 0)
            return nullptr;
        for (const CarView &c : cars)
            if (c.vehicle == uint32_t(vehicle))
                return &c;
        return nullptr;
    }

    void reset(const SessionView &s)
    {
        started_ = true;
        generation_ = s.generation;
        type_ = s.type;
        track_length_ = s.track_length_m;
        learner_.reset();
        gate_ = {};
        teammate_.reset();
        picked_once_ = false;
        last_pick_s_ = 0;
        last_pick_line_.clear();
        tm_seen_ = false;
        tm_prev_pit_ = 0;
        for (auto &p : prev_pit_)
            p = -1;
        for (auto &l : prev_lap_)
            l = -1;
    }

    // A car going from on track to the pit lane marks the entry. Not while a red flag is out, not for a
    // car that isn't running, not when 3 or more cars enter at once, and not when a car jumped more
    // than kMaxStepMetres since the last frame (a flashback or a car the game moved).
    static constexpr float kMaxStepMetres = 150.0f;
    static constexpr int kMassEntry = 3;

    void learn_entries(std::span<const CarView> cars, const SessionView &s, FrameOut &out)
    {
        float L = s.track_length_m;
        std::vector<const CarView *> entering;
        for (const CarView &c : cars) {
            if (c.vehicle >= kMaxCars)
                continue;
            int prev = prev_pit_[c.vehicle];
            float prev_lap = prev_lap_[c.vehicle];
            int now = c.has_pit_lane ? c.pit_status : -1;
            if (L > 0 && !s.red_flag && c.racer && c.result_status == 2 && prev == 0 && now == 1 && c.has_progress &&
                prev_lap >= 0 && circular_distance(std::fmod(c.lap_m, L), std::fmod(prev_lap, L), L) <= kMaxStepMetres)
                entering.push_back(&c);
            prev_pit_[c.vehicle] = now;
            prev_lap_[c.vehicle] = c.has_progress ? c.lap_m : -1;
        }
        if (entering.size() >= size_t(kMassEntry)) {
            out.log.push_back("pit entry: " + std::to_string(entering.size()) + " cars entered at once, not learned");
            return;
        }
        for (const CarView *c : entering) {
            float at = std::fmod(c->lap_m, L);
            if (at < 0)
                at += L;
            learner_.add(at);
            char buf[128];
            std::snprintf(buf, sizeof buf, "pit entry sample %.0f m from vehicle %u, entry now %.0f m (%u samples)", at,
                          c->vehicle, learner_.entry(L).value_or(at), unsigned(learner_.samples()));
            out.log.push_back(buf);
        }
    }

    void log_pick(const Pick &p, const CarView &me, std::span<const CarView> cars, FrameOut &out)
    {
        std::string line;
        if (p.vehicle) {
            const CarView *tm = find(cars, int32_t(*p.vehicle));
            if (p.method == PickMethod::pit_box)
                line = "teammate: vehicle " + std::to_string(*p.vehicle) + " shares pit box " +
                       std::to_string(tm->pit_box) + " with player " + std::to_string(me.vehicle) + " (pit_box)";
            else
                line = "teammate: vehicle " + std::to_string(*p.vehicle) + " shares team " +
                       std::to_string(tm->team_id) + " with player " + std::to_string(me.vehicle) + " (team_id)";
        } else {
            line = std::string("teammate: none (") + name(p.why) + ")";
        }
        if (line != last_pick_line_) {
            last_pick_line_ = line;
            out.log.push_back(line);
        }
    }

    static constexpr uint32_t kMaxCars = 32;
    bool started_ = false;
    uint32_t generation_ = 0;
    uint32_t type_ = 0;
    float track_length_ = 0;
    PitEntryLearner learner_;
    WarningGate gate_;
    std::optional<uint32_t> teammate_;
    bool picked_once_ = false;
    double last_pick_s_ = 0;
    std::string last_pick_line_;
    bool tm_seen_ = false;
    uint8_t tm_prev_pit_ = 0;
    int prev_pit_[kMaxCars] = {};
    float prev_lap_[kMaxCars] = {};
};

// ---- The card ----

enum class ChipKind { green, amber, grey };

// 1.2: the race recap shown for 10 s at the flag.
struct Recap {
    std::string me_pos, tm_pos;   // "P5", "DNF", "DSQ"
    std::string me_best, tm_best; // "1:31.204", or "-" without one
    std::string tm_name;          // the teammate's surname
    std::string score;            // "H2H  R 5-5" in a career, empty elsewhere
};

struct CardModel {
    std::string pos, first, surname, gap_figure, gap_label, grid, laps, wear, stops, status, penalty;
    char tyre = 0;
    ChipKind chip = ChipKind::green;
    bool flash_position = false;  // you and your teammate just swapped places
    bool highlight_tyres = false; // fresh tyres just after a stop
    std::string h2h;              // 1.1: "H2H  Q 7-3  R 5-5" in a career, empty elsewhere
    bool has_trend = false;       // 1.1: gap_label holds the pace trend
    bool trend_up = false;        // the gap between you is growing
    std::optional<Recap> recap;   // 1.2: set while the race recap shows
};

// Short-lived card cues, kept between frames.
struct CardFx {
    std::optional<uint32_t> teammate;
    int order = 0; // +1 the teammate is behind you, -1 ahead, 0 unknown
    double flash_until = 0, tyres_until = 0;
    Status last = Status::on_track;
};

inline constexpr double kSwapFlashSeconds = 3.0, kTyreHighlightSeconds = 5.0;

// "1:21.710", or "59.005" under a minute; empty for no lap.
inline std::string lap_time_text(uint32_t ms)
{
    if (ms == 0)
        return {};
    char buf[32];
    uint32_t m = ms / 60000, sec = (ms / 1000) % 60, frac = ms % 1000;
    if (m)
        std::snprintf(buf, sizeof buf, "%u:%02u.%03u", m, sec, frac);
    else
        std::snprintf(buf, sizeof buf, "%u.%03u", sec, frac);
    return buf;
}

inline CardModel build_card(const CarView &me, const CarView &tm, float track_length_m, const NameParts &name,
                            double now_s, CardFx &fx)
{
    CardModel m;
    Status st = status_of(tm);
    int order = (me.position > 0 && tm.position > 0) ? (tm.position > me.position ? 1 : -1) : 0;
    if (fx.teammate != tm.vehicle) {
        fx = {};
        fx.teammate = tm.vehicle;
        fx.order = order;
        fx.last = st;
    }
    if (order != 0 && fx.order != 0 && order != fx.order)
        fx.flash_until = now_s + kSwapFlashSeconds;
    if (order != 0)
        fx.order = order;
    bool was_in = fx.last == Status::pit_lane || fx.last == Status::pit_box;
    if (was_in && st == Status::on_track)
        fx.tyres_until = now_s + kTyreHighlightSeconds;
    fx.last = st;

    m.pos = tm.position > 0 ? "P" + std::to_string(tm.position) : "P–";
    m.first = name.first;
    m.surname = name.surname;
    GapText g = gap_text(me, tm, track_length_m);
    if (g.label == "IN PITS") // the status chip already says it
        g = {"–", ""};
    if (g.figure == "–" && g.label.empty() && tm.best_lap_ms) // practice, qualifying or a stop: the best lap
        g = {lap_time_text(tm.best_lap_ms), "BEST LAP"};
    m.gap_figure = g.figure;
    m.gap_label = g.label;
    if (tm.grid > 0)
        m.grid = "GRID P" + std::to_string(tm.grid);
    m.tyre = tm.tyre_letter;
    if (tm.tyre_stint_laps >= 0)
        m.laps = std::to_string(tm.tyre_stint_laps) + (tm.tyre_stint_laps == 1 ? " LAP" : " LAPS");
    if (tm.worst_wear >= 0)
        m.wear = "WEAR " + std::to_string(int(std::lround(tm.worst_wear))) + "%";
    m.stops = stops_text(tm.pit_stops);
    m.status = status_label(st);
    m.chip = (st == Status::pit_lane || st == Status::pit_box) ? ChipKind::amber
             : (st == Status::out || st == Status::finished) ? ChipKind::grey
                                                             : ChipKind::green;
    m.penalty = penalty_text(tm);
    m.flash_position = now_s < fx.flash_until;
    m.highlight_tyres = now_s < fx.tyres_until;
    return m;
}

// What the HUD editor preview shows.
inline CardModel sample_card()
{
    CardModel m;
    m.pos = "P6";
    m.first = "Teammate";
    m.surname = "DRIVER";
    m.gap_figure = "+3.4";
    m.gap_label = "BEHIND YOU";
    m.grid = "GRID P9";
    m.tyre = 'M';
    m.laps = "14 LAPS";
    m.wear = "WEAR 38%";
    m.stops = "1 STOP";
    m.status = "ON TRACK";
    return m;
}

// ---- Colours and layout ----

inline uint32_t tyre_colour(char letter)
{
    switch (letter) {
    case 'S': return 0xE10600FFu;
    case 'M': return 0xFFD12EFFu;
    case 'H': return 0xF0F0F0FFu;
    case 'I': return 0x43B02AFFu;
    case 'W': return 0x0067ADFFu;
    default: return 0x8A8A96FFu;
    }
}

inline uint32_t with_opacity(uint32_t rgba, float opacity)
{
    float o = opacity < 0 ? 0 : opacity > 1 ? 1 : opacity;
    uint32_t a = uint32_t(std::lround((rgba & 0xffu) * o));
    return (rgba & 0xffffff00u) | a;
}

// The mean colour of a badge's opaque, saturated pixels (RRGGBBFF); none when it has too few.
inline std::optional<uint32_t> dominant_colour(const uint8_t *rgba, uint32_t w, uint32_t h)
{
    if (!rgba || w == 0 || h == 0)
        return std::nullopt;
    double r = 0, g = 0, b = 0;
    size_t n = 0, total = size_t(w) * h;
    for (size_t i = 0; i < total; i++) {
        const uint8_t *p = rgba + i * 4;
        if (p[3] < 200)
            continue;
        int mx = std::max({p[0], p[1], p[2]}), mn = std::min({p[0], p[1], p[2]});
        if (mx < 60 || mx - mn < 60) // too dark or too grey to carry the team colour
            continue;
        r += p[0];
        g += p[1];
        b += p[2];
        n++;
    }
    if (n < total / 20 || n == 0)
        return std::nullopt;
    auto c = [&](double v) { return uint32_t(std::lround(v / double(n))) & 0xffu; };
    return (c(r) << 24) | (c(g) << 16) | (c(b) << 8) | 0xffu;
}

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
};

struct CardLayout {
    float s = 1; // pixels per design unit
    Box header, panel, stripe, pos, badge, name, gap, grid, strip;
    float tyre_cx = 0, tyre_cy = 0, tyre_r = 0;
    float x0 = 0, y0 = 0; // the card's top-left corner: X and Y turn design units into pixels
    float X(float dx) const { return x0 + dx * s; }
    float Y(float dy) const { return y0 + dy * s; }
};

inline constexpr float kCardW = 300.0f, kCardH = 104.0f;

// The 300 x 104 design scaled uniformly into the slot box and centred in it. A header row (the
// TEAMMATE tab on the left, the status chip on the right) sits on top of the panel.
inline CardLayout layout_card(float x, float y, float w, float h)
{
    CardLayout L;
    L.s = std::fmin(w / kCardW, h / kCardH);
    float x0 = x + (w - kCardW * L.s) / 2, y0 = y + (h - kCardH * L.s) / 2;
    auto box = [&](float bx, float by, float bw, float bh) {
        return Box{x0 + bx * L.s, y0 + by * L.s, bw * L.s, bh * L.s};
    };
    L.x0 = x0;
    L.y0 = y0;
    L.header = box(0, 0, 300, 18);
    L.panel = box(0, 18, 300, 86);
    L.stripe = box(0, 18, 5, 86);
    L.pos = box(13, 26, 46, 30);
    L.badge = box(67, 29, 24, 24);
    L.name = box(99, 24, 191, 34);
    L.gap = box(13, 60, 190, 20);
    L.grid = box(203, 60, 87, 20);
    L.strip = box(5, 84, 295, 20);
    L.tyre_cx = x0 + 17 * L.s;
    L.tyre_cy = y0 + 94 * L.s;
    L.tyre_r = 7 * L.s;
    return L;
}

// ---- Card styles (1.0.1): Native copies the stock HUD's lap panel, Broadcast matches broadcast overlays ----

enum class CardStyle { native, broadcast };

inline CardStyle parse_style(std::string_view v)
{
    return v == "broadcast" ? CardStyle::broadcast : CardStyle::native;
}

// The surname in the team colour on a grey panel; a colour too dark to read there turns white.
inline uint32_t name_colour(uint32_t rgba)
{
    float r = float((rgba >> 24) & 0xff), g = float((rgba >> 16) & 0xff), b = float((rgba >> 8) & 0xff);
    if (0.299f * r + 0.587f * g + 0.114f * b < 70.0f)
        return 0xFFFFFFFFu;
    return rgba | 0xFFu;
}

inline constexpr uint32_t kBandYellow = 0xF2C400FFu, kBandGrey = 0x5A5866FFu;

struct Band {
    std::string text;
    uint32_t rgba;
};

// Broadcast style: a full-width band in place of the gap row while the teammate pits or after they retire.
inline std::optional<Band> status_band(const CardModel &m)
{
    if (m.chip == ChipKind::amber)
        return Band{m.status == "IN BOX" ? "IN THE BOX" : "IN THE PIT LANE", kBandYellow};
    if (m.chip == ChipKind::grey && m.status == "OUT")
        return Band{"OUT", kBandGrey};
    return std::nullopt;
}

// Native style header: cell edges in design units. Three cells with a grid slot, two without one.
inline std::vector<float> native_header_cells(bool has_grid, bool wide_first = false)
{
    if (wide_first) // the head-to-head score needs the room
        return has_grid ? std::vector<float>{0, 150, 214, kCardW} : std::vector<float>{0, 190, kCardW};
    if (has_grid)
        return {0, 108, 198, kCardW};
    return {0, kCardW / 2, kCardW};
}

// Joins the non-empty parts with `sep`, stopping before the first part that would overflow `room`: a part is
// shown whole or not at all ("14 LAPS · WEAR 38%" rather than "14 LAPS · WE").
template <class Width>
inline std::string fit_parts(const std::vector<std::string> &parts, std::string_view sep, float room, Width width)
{
    std::string out;
    for (const auto &part : parts) {
        if (part.empty())
            continue;
        std::string next = out.empty() ? part : out + std::string(sep) + part;
        if (width(next) > room)
            break;
        out = std::move(next);
    }
    return out;
}

// "BEHIND - CLOSING 0.3/LAP" -> "CLOSING 0.3/LAP" where the gap's sign already says ahead or behind.
inline std::string short_trend(std::string_view label)
{
    size_t i = label.find(" - ");
    return std::string(i == std::string_view::npos ? label : label.substr(i + 3));
}

// "DROPPING 2.5/LAP" -> "2.5/LAP": the arrow and its colour already say which way the gap is going.
inline std::string trend_figure(std::string_view label)
{
    size_t i = label.rfind(' ');
    return std::string(i == std::string_view::npos ? label : label.substr(i + 1));
}

// The Native card's tyre row: tyre parts on the left, the trend on the right. When the full trend would
// push a tyre part off (wear, usually), the trend loses its word first. `pad` is the room the trend's
// arrow and gaps take; `tw` measures the trend text, `pw` the tyre parts.
struct TyreRow {
    std::string trend, parts;
};

template <class TrendW, class PartW>
inline TyreRow fit_tyre_row(const std::vector<std::string> &parts, std::string_view sep, const std::string &trend,
                            float room, float pad, TrendW tw, PartW pw)
{
    auto with = [&](const std::string &t) {
        float left = room - (t.empty() ? 0.0f : tw(t) + pad);
        return TyreRow{t, fit_parts(parts, sep, left, pw)};
    };
    std::string all;
    for (const auto &part : parts)
        if (!part.empty())
            all += all.empty() ? part : std::string(sep) + part;
    TyreRow full = with(trend);
    if (full.parts == all || trend.empty())
        return full;
    return with(trend_figure(trend));
}

// "H2H  Q 7-3  R 5-5" split on "  " -> {"H2H", "Q 7-3", "R 5-5"}: the draw puts a dot between the parts.
inline std::vector<std::string> split_on(std::string_view text, std::string_view sep)
{
    std::vector<std::string> out;
    if (sep.empty())
        return {std::string(text)};
    for (;;) {
        size_t i = text.find(sep);
        out.emplace_back(text.substr(0, i));
        if (i == std::string_view::npos)
            return out;
        text = text.substr(i + sep.size());
    }
}

// "P6" -> "6" for a position column that has no room for the P.
inline std::string pos_number(const std::string &pos)
{
    return pos.size() > 1 && pos[0] == 'P' ? pos.substr(1) : pos;
}

// The race notification's second line. The game's notification font has no middle dot.
inline std::string toast_detail(const std::string &surname, Status st, bool test)
{
    std::string who = surname.empty() ? std::string("YOUR TEAMMATE") : surname;
    if (test)
        return who + " - TEST";
    return who + (st == Status::pit_box ? " - IN THE BOX" : " - IN THE PIT LANE");
}

inline bool card_visible(bool slot_visible, bool editor_open, bool hud_visible, bool have_card)
{
    if (!slot_visible)
        return false;
    if (editor_open)
        return true;
    return hud_visible && have_card;
}

// ---- Font validation ----

// Finds a TrueType/OpenType font inside a resource's bytes (the game's .font may wrap one) and checks
// it before anything parses it: a sane table count, every table inside the bytes, and the tables a
// font needs. Returns the font's offset and length, or none. stb_truetype trusts these fields, so a
// wrong match here could crash the game.
inline std::optional<std::pair<size_t, size_t>> find_sfnt(std::string_view b)
{
    auto u16 = [&](size_t at) { return uint32_t((unsigned char)b[at]) << 8 | (unsigned char)b[at + 1]; };
    auto u32 = [&](size_t at) { return u16(at) << 16 | u16(at + 2); };
    auto check = [&](size_t start) -> std::optional<std::pair<size_t, size_t>> {
        if (start + 12 > b.size())
            return std::nullopt;
        uint32_t version = u32(start);
        if (version != 0x00010000u && version != 0x4F54544Fu && version != 0x74727565u)
            return std::nullopt;
        uint32_t n = u16(start + 4);
        if (n < 1 || n > 64)
            return std::nullopt;
        uint32_t sr = 16;
        while (sr * 2 <= n * 16)
            sr *= 2;
        if (u16(start + 6) != sr)
            return std::nullopt;
        uint64_t dir_end = 12 + 16ull * n;
        if (start + dir_end > b.size())
            return std::nullopt;
        uint64_t avail = b.size() - start, end = dir_end;
        bool cmap = false, head = false, hhea = false, hmtx = false, maxp = false, glyf = false, loca = false, cff = false;
        for (uint32_t i = 0; i < n; i++) {
            size_t rec = start + 12 + 16 * i;
            std::string_view tag = b.substr(rec, 4);
            uint64_t off = u32(rec + 8), len = u32(rec + 12);
            if (off < dir_end || off + len > avail)
                return std::nullopt;
            end = std::max(end, off + len);
            cmap |= tag == "cmap"; head |= tag == "head"; hhea |= tag == "hhea"; hmtx |= tag == "hmtx";
            maxp |= tag == "maxp"; glyf |= tag == "glyf"; loca |= tag == "loca"; cff |= tag == "CFF ";
        }
        if (!(cmap && head && hhea && hmtx && maxp && ((glyf && loca) || cff)))
            return std::nullopt;
        return std::make_pair(start, size_t(end));
    };
    if (auto r = check(0))
        return r;
    static const std::string_view kMagic[] = {std::string_view("\x00\x01\x00\x00", 4), "OTTO", "true"};
    for (std::string_view magic : kMagic)
        for (size_t at = b.find(magic, 1); at != std::string_view::npos; at = b.find(magic, at + 1))
            if (auto r = check(at))
                return r;
    return std::nullopt;
}

// ---- Radio request mode ----

// The engineer's teammate-status answer is "They're Nth": stem eng_concat_pos_NN. Its number.
inline std::optional<int> radio_position(std::string_view stem)
{
    constexpr std::string_view kPrefix = "eng_concat_pos_";
    if (stem.substr(0, kPrefix.size()) != kPrefix)
        return std::nullopt;
    int n = 0, digits = 0;
    for (char c : stem.substr(kPrefix.size())) {
        if (c < '0' || c > '9')
            break;
        n = n * 10 + (c - '0');
        digits++;
    }
    if (digits == 0 || n < 1)
        return std::nullopt;
    return n;
}

inline bool answer_matches(int said, int teammate_position)
{
    return said > 0 && teammate_position > 0 && std::abs(said - teammate_position) <= 1;
}

// The same line can answer other questions; it's about the teammate when the number is their position
// (one place either way, for a pass while the line plays).
inline bool is_teammate_answer(std::string_view stem, int teammate_position)
{
    auto n = radio_position(stem);
    return n && answer_matches(*n, teammate_position);
}

inline constexpr double kAskSeconds = 10.0, kMomentSeconds = 8.0;

// When the card shows in "when you ask on the radio" mode: for kAskSeconds after the engineer answers a
// teammate-status request; in races also all the time the teammate is in the pits, and for kMomentSeconds
// after they rejoin or you swap places (in practice and qualifying cars sit in the garage, so only the
// radio request shows it there). In "always" mode it always shows.
struct CardPopup {
    double until = -1;
    bool init = false, last_in = false, last_flash = false;

    void asked(double now_s) { until = std::max(until, now_s + kAskSeconds); }

    bool shown(double now_s, bool radio_only, const CardModel &m, bool race = true)
    {
        bool in = race && m.chip == ChipKind::amber;
        if (init && race) {
            if (last_in && !in && m.chip == ChipKind::green)
                until = std::max(until, now_s + kMomentSeconds);
            if (m.flash_position && !last_flash)
                until = std::max(until, now_s + kMomentSeconds);
        }
        init = true;
        last_in = in;
        last_flash = m.flash_position;
        if (!radio_only)
            return true;
        return in || now_s < until;
    }
};

} // namespace tt
