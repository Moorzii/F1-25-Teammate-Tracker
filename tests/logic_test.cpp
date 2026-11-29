// Host tests for tracker_logic.hpp: clang++ on Linux, no Swofty or Windows headers.
#include "tracker_logic.hpp"

#include <cstdio>
#include <functional>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;
#define CHECK(expr)                                                                \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(expr)) {                                                             \
            ++g_failures;                                                          \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);           \
        }                                                                          \
    } while (0)

struct TestCase { const char *name; std::function<void()> fn; };
static std::vector<TestCase> &tests() { static std::vector<TestCase> t; return t; }
struct Reg { Reg(const char *n, std::function<void()> f) { tests().push_back({n, std::move(f)}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()

using namespace tt;

static CarView racer(uint32_t v)
{
    CarView c;
    c.vehicle = v;
    c.racer = true;
    return c;
}

static CarView boxed(uint32_t v, uint8_t box)
{
    CarView c = racer(v);
    c.has_garage = true;
    c.pit_box = box;
    return c;
}

// ---- Task 1: teammate pick ----

TEST(pick_by_pit_box)
{
    CarView me = boxed(0, 3);
    std::vector<CarView> cars{me, boxed(2, 3), boxed(5, 4)};
    Pick p = pick_teammate(me, cars);
    CHECK(p.vehicle && *p.vehicle == 2);
    CHECK(p.method == PickMethod::pit_box);
    CHECK(p.why == PickWhy::found);
}

TEST(pick_ignores_non_racer_and_self)
{
    CarView me = boxed(0, 3);
    CarView sc = boxed(20, 3);
    sc.racer = false;
    std::vector<CarView> cars{me, sc, boxed(5, 4)};
    Pick p = pick_teammate(me, cars);
    CHECK(!p.vehicle);
    CHECK(p.why == PickWhy::none_matched);
}

TEST(pick_several)
{
    CarView me = boxed(0, 3);
    std::vector<CarView> cars{me, boxed(1, 3), boxed(2, 3)};
    Pick p = pick_teammate(me, cars);
    CHECK(!p.vehicle);
    CHECK(p.why == PickWhy::several_matched);
}

TEST(pick_team_fallback)
{
    CarView me = racer(0);
    me.has_team = true;
    me.team_id = 7;
    CarView other = racer(9);
    other.has_team = true;
    other.team_id = 7;
    CarView stranger = racer(3);
    stranger.has_team = true;
    stranger.team_id = 2;
    std::vector<CarView> cars{me, stranger, other};
    Pick p = pick_teammate(me, cars);
    CHECK(p.vehicle && *p.vehicle == 9);
    CHECK(p.method == PickMethod::team_id);
}

TEST(pick_no_data)
{
    CarView me = racer(0);
    std::vector<CarView> cars{me, boxed(2, 3)};
    Pick p = pick_teammate(me, cars);
    CHECK(!p.vehicle);
    CHECK(p.why == PickWhy::no_player_data);
}

// ---- Task 2: card text ----

static CarView runner(uint32_t v, int pos, int gap_ms)
{
    CarView c = racer(v);
    c.position = pos;
    c.has_gap = true;
    c.gap_leader_ms = gap_ms;
    c.has_pit_lane = true;
    return c;
}

TEST(gap_behind)
{
    GapText g = gap_text(runner(0, 3, 10000), runner(1, 6, 13400), 5000);
    CHECK(g.figure == "+3.4");
    CHECK(g.label == "BEHIND YOU");
}

TEST(gap_ahead)
{
    GapText g = gap_text(runner(0, 6, 10000), runner(1, 4, 7900), 5000);
    CHECK(g.figure == "-2.1");
    CHECK(g.label == "AHEAD OF YOU");
}

TEST(gap_in_pits)
{
    CarView tm = runner(1, 6, 13400);
    tm.pit_status = 2;
    GapText g = gap_text(runner(0, 3, 10000), tm, 5000);
    CHECK(g.figure == "–");
    CHECK(g.label == "IN PITS");
    CarView me = runner(0, 3, 10000);
    me.pit_status = 1; // you're in the pits, your teammate isn't: no gap, and no "IN PITS" about them
    GapText mine = gap_text(me, runner(1, 6, 13400), 5000);
    CHECK(mine.figure == "–");
    CHECK(mine.label.empty());
}

TEST(gap_lapped)
{
    CarView me = runner(0, 3, 10000);
    me.has_progress = true;
    me.total_m = 26000;
    CarView tm = runner(1, 15, 0);
    tm.has_gap = false;
    tm.has_progress = true;
    tm.total_m = 20500;
    GapText g = gap_text(me, tm, 5000);
    CHECK(g.figure == "+1 LAP");
    CHECK(g.label == "BEHIND YOU");
    tm.total_m = 15500;
    CHECK(gap_text(me, tm, 5000).figure == "+2 LAPS");
    GapText a = gap_text(tm, me, 5000); // mirrored: the teammate is the one ahead
    CHECK(a.figure == "-2 LAPS");
    CHECK(a.label == "AHEAD OF YOU");
}

TEST(gap_unknown)
{
    GapText g = gap_text(racer(0), racer(1), 5000);
    CHECK(g.figure == "–");
    CHECK(g.label.empty());
}

TEST(status_out_and_finished)
{
    CarView c = racer(1);
    CHECK(status_of(c) == Status::on_track);
    for (uint8_t r : {4, 5, 6, 7}) {
        c.result_status = r;
        CHECK(status_of(c) == Status::out);
    }
    c.result_status = 3;
    CHECK(status_of(c) == Status::finished);
    c.result_status = 2;
    c.has_pit_lane = true;
    c.pit_status = 1;
    CHECK(status_of(c) == Status::pit_lane);
    c.pit_status = 2;
    CHECK(status_of(c) == Status::pit_box);
    c.result_status = 4;
    CHECK(status_of(c) == Status::out);
    CHECK(std::string(status_label(Status::pit_lane)) == "IN PIT LANE");
    CHECK(std::string(status_label(Status::pit_box)) == "IN BOX");
    CHECK(std::string(status_label(Status::on_track)) == "ON TRACK");
}

TEST(penalties)
{
    CarView c = racer(1);
    CHECK(penalty_text(c).empty());
    c.time_penalty_s = 5;
    CHECK(penalty_text(c) == "+5s");
    c.time_penalty_s = 0;
    c.drive_through = 1;
    CHECK(penalty_text(c) == "DT");
    c.time_penalty_s = 5;
    CHECK(penalty_text(c) == "+5s DT");
    c.drive_through = 0;
    c.time_penalty_s = 0;
    c.stop_go = 1;
    CHECK(penalty_text(c) == "SG");
}

TEST(split_name_latin1_and_reversed)
{
    NameParts a = split_name("Alex Hartmann", false);
    CHECK(a.first == "Alex");
    CHECK(a.surname == "HARTMANN");
    CHECK(split_name("Tomas L\xC3\xA9vy", false).surname == "L\xC3\x89VY");
    CHECK(split_name("Jan M\xC3\xBCllberg", false).surname == "M\xC3\x9CLLBERG");
    NameParts z = split_name("Lin Weiran", true);
    CHECK(z.first == "Weiran");
    CHECK(z.surname == "LIN");
    NameParts m = split_name("Kai", false);
    CHECK(m.first.empty());
    CHECK(m.surname == "KAI");
    NameParts e = split_name("", false);
    CHECK(e.first.empty() && e.surname.empty());
    CHECK(split_name("Piet van Dam", false).surname == "DAM");
    CHECK(split_name("Piet van Dam", false).first == "Piet van");
}

TEST(tyre_line_parts)
{
    CarView c = racer(1);
    CHECK(tyre_line(c).empty());
    c.tyre_letter = 'M';
    c.tyre_stint_laps = 14;
    c.worst_wear = 37.6f;
    CHECK(tyre_line(c) == "M · 14 LAPS · WEAR 38%");
    c.worst_wear = -1;
    CHECK(tyre_line(c) == "M · 14 LAPS");
    c.tyre_stint_laps = 1;
    CHECK(tyre_line(c) == "M · 1 LAP");
    CHECK(stops_text(1) == "1 STOP");
    CHECK(stops_text(2) == "2 STOPS");
    CHECK(stops_text(0) == "0 STOPS");
}

// ---- Task 3: pit entry learner, zone, warning gate ----

TEST(median_plain)
{
    PitEntryLearner l;
    for (float m : {4800.f, 4810.f, 4790.f, 2000.f, 4800.f})
        l.add(m);
    auto e = l.entry(5000);
    CHECK(e && std::fabs(*e - 4800.f) < 0.01f);
}

TEST(median_wraps_line)
{
    PitEntryLearner l;
    for (float m : {4990.f, 10.f, 5.f})
        l.add(m);
    auto e = l.entry(5000);
    CHECK(e && std::fabs(*e - 5.f) < 0.01f);
}

TEST(learner_keeps_last_five)
{
    PitEntryLearner l;
    CHECK(!l.entry(5000));
    for (float m : {100.f, 200.f, 4800.f, 4800.f, 4810.f, 4790.f, 4805.f})
        l.add(m);
    CHECK(l.samples() == 5);
    auto e = l.entry(5000);
    CHECK(e && *e > 4700.f);
    l.reset();
    CHECK(l.samples() == 0);
}

TEST(zone_before_entry)
{
    CHECK(in_danger_zone(3900, 4800.f, 5000));
    CHECK(!in_danger_zone(3700, 4800.f, 5000));
    CHECK(!in_danger_zone(4850, 4800.f, 5000));
}

TEST(zone_wraps_line)
{
    CHECK(in_danger_zone(4500, 300.f, 5000));
    CHECK(in_danger_zone(200, 300.f, 5000));
    CHECK(!in_danger_zone(400, 300.f, 5000));
}

TEST(zone_fallback)
{
    CHECK(in_danger_zone(4300, std::nullopt, 5000));
    CHECK(!in_danger_zone(4000, std::nullopt, 5000));
}

TEST(gate_fires_once)
{
    WarningGate g;
    CHECK(g.step(0, true, Status::pit_box, true, true));
    CHECK(!g.step(0.1, true, Status::pit_box, true, true));
    CHECK(!g.step(0.2, true, Status::pit_lane, true, true));
    CHECK(!g.step(1, true, Status::pit_box, true, false)); // left the zone
    CHECK(!g.step(5, true, Status::pit_box, true, true));  // jitter back in: inside the cooldown
    CHECK(!g.step(10, true, Status::pit_box, true, false));
    CHECK(g.step(30, true, Status::pit_box, true, true));  // the next approach
}

TEST(gate_hidden_hud_keeps_the_warning)
{
    WarningGate g;
    CHECK(!g.step(0, true, Status::pit_box, true, true, false)); // replay or flashback: HUD hidden
    CHECK(g.step(0.1, true, Status::pit_box, true, true, true)); // still fires once the HUD is back
}

TEST(gate_ignores_out_teammate)
{
    WarningGate g;
    CHECK(!g.step(0, true, Status::out, true, true));
    CHECK(!g.step(0, true, Status::finished, true, true));
    CHECK(!g.step(0, true, Status::on_track, true, true));
}

TEST(gate_disabled)
{
    WarningGate g;
    CHECK(!g.step(0, false, Status::pit_box, true, true));
    CHECK(!g.step(0, true, Status::pit_box, false, true));
}

// ---- Task 4: Tracker ----

static SessionView race_session(uint32_t gen = 1)
{
    SessionView s;
    s.live = true;
    s.type = 15;
    s.generation = gen;
    s.player = 0;
    s.track_length_m = 5000;
    return s;
}

static CarView full(uint32_t v, uint8_t box, float lap_m)
{
    CarView c = boxed(v, box);
    c.has_pit_lane = true;
    c.has_progress = true;
    c.lap_m = lap_m;
    c.total_m = lap_m;
    return c;
}

static bool has_line(const FrameOut &o, const std::string &line)
{
    for (auto &l : o.log)
        if (l == line)
            return true;
    return false;
}

TEST(not_race_no_card)
{
    Tracker t;
    SessionView s = race_session();
    s.type = 10;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200)};
    FrameOut o = t.step(0, s, cars, true);
    CHECK(!o.card);
    CHECK(!o.fire_toast);
}

TEST(retry_after_no_garage)
{
    Tracker t;
    std::vector<CarView> cars{racer(0), racer(4)};
    FrameOut a = t.step(10.0, race_session(), cars, true);
    CHECK(!a.card && !a.teammate);
    CHECK(has_line(a, "teammate: none (no_player_data)"));
    cars = {full(0, 3, 100), full(4, 3, 200)};
    FrameOut b = t.step(10.5, race_session(), cars, true);
    CHECK(!b.teammate); // no re-pick inside a second
    FrameOut c = t.step(11.0, race_session(), cars, true);
    CHECK(c.card && c.teammate && *c.teammate == 4);
    CHECK(has_line(c, "teammate: vehicle 4 shares pit box 3 with player 0 (pit_box)"));
    FrameOut d = t.step(12.5, race_session(), cars, true);
    CHECK(d.teammate && *d.teammate == 4);
    CHECK(d.log.empty());
}

TEST(pit_entry_sample_logged)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 4780)};
    t.step(0, race_session(), cars, true);
    cars[2].lap_m = 4790;
    cars[2].pit_status = 1;
    FrameOut o = t.step(0.1, race_session(), cars, true);
    CHECK(has_line(o, "pit entry sample 4790 m from vehicle 6, entry now 4790 m (1 samples)"));
    CHECK(t.entry_samples() == 1);
}

TEST(toast_fires_in_zone)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 3000), full(4, 3, 200), full(6, 5, 4790)};
    t.step(0, race_session(), cars, true);
    cars[2].lap_m = 4800;
    cars[2].pit_status = 1; // learns the entry at 4800
    t.step(0.1, race_session(), cars, true);
    cars[1].pit_status = 2; // the teammate is in the box
    cars[1].pit_stops = 1;
    cars[0].lap_m = 3900;
    FrameOut o = t.step(0.2, race_session(), cars, true);
    CHECK(o.fire_toast);
    CHECK(o.teammate_status == Status::pit_box);
    CHECK(has_line(o, "warning on: you at 3900 m, entry 4800 m, zone learned"));
    FrameOut again = t.step(0.3, race_session(), cars, true);
    CHECK(!again.fire_toast);
    FrameOut off = t.step(0.4, race_session(), cars, false);
    CHECK(!off.fire_toast);
}

TEST(toast_respects_setting)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 4500), full(4, 3, 200)};
    t.step(0, race_session(), cars, false);
    cars[1].pit_status = 2;
    FrameOut o = t.step(0.1, race_session(), cars, false);
    CHECK(!o.fire_toast);
}

TEST(generation_resets_state)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 4500), full(4, 3, 200), full(6, 5, 4790)};
    t.step(0, race_session(1), cars, true);
    cars[2].pit_status = 1;
    t.step(0.1, race_session(1), cars, true);
    CHECK(t.entry_samples() == 1);
    cars[2].pit_status = 0;
    cars[1].pit_status = 2;
    cars[0].lap_m = 4000; // 790 m before the learned entry
    CHECK(t.step(0.2, race_session(1), cars, true).fire_toast);
    cars[0].lap_m = 4500; // in the fallback zone once the entry is forgotten
    FrameOut o = t.step(0.3, race_session(2), cars, true);
    CHECK(t.entry_samples() == 0);
    CHECK(o.teammate && *o.teammate == 4);
    CHECK(o.fire_toast);
    CHECK(has_line(o, "warning on: you at 4500 m, entry – m, zone fallback"));
}

TEST(pit_status_change_logged)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200)};
    t.step(0, race_session(), cars, true);
    cars[1].pit_status = 2;
    cars[1].pit_stops = 1;
    FrameOut o = t.step(0.1, race_session(), cars, true);
    CHECK(has_line(o, "teammate pit status 0 -> 2, stops 1"));
}

TEST(no_player_no_card)
{
    Tracker t;
    SessionView s = race_session();
    s.player = -1;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200)};
    FrameOut o = t.step(0, s, cars, true);
    CHECK(!o.card && !o.fire_toast);
}

// ---- Review fixes ----

TEST(no_track_length_no_learning)
{
    Tracker t;
    SessionView s = race_session();
    s.track_length_m = 0;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 4790)};
    t.step(0, s, cars, true);
    cars[2].pit_status = 1;
    FrameOut o = t.step(0.1, s, cars, true);
    CHECK(t.entry_samples() == 0);
    for (auto &l : o.log)
        CHECK(l.find("pit entry sample") == std::string::npos);
}

TEST(samples_only_from_running_cars)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 4790)};
    t.step(0, race_session(), cars, true);
    cars[2].pit_status = 1;
    cars[2].result_status = 7; // retiring
    t.step(0.1, race_session(), cars, true);
    CHECK(t.entry_samples() == 0);
}

TEST(samples_skip_red_flag)
{
    Tracker t;
    SessionView s = race_session();
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 4790)};
    t.step(0, s, cars, true);
    s.red_flag = true;
    cars[2].pit_status = 1;
    t.step(0.1, s, cars, true);
    CHECK(t.entry_samples() == 0);
}

TEST(samples_skip_mass_entry)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 1000), full(7, 6, 2000), full(8, 7, 3000)};
    t.step(0, race_session(), cars, true);
    for (int i = 2; i < 5; i++)
        cars[i].pit_status = 1;
    t.step(0.1, race_session(), cars, true);
    CHECK(t.entry_samples() == 0);
}

TEST(samples_skip_teleport)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 1000)};
    t.step(0, race_session(), cars, true);
    cars[2].lap_m = 4800; // jumped 3800 m in one frame
    cars[2].pit_status = 1;
    t.step(0.1, race_session(), cars, true);
    CHECK(t.entry_samples() == 0);
}

TEST(sample_wraps_into_lap)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 4990)};
    t.step(0, race_session(), cars, true);
    cars[2].lap_m = 5010; // past the line, before the game wraps lap_m
    cars[2].pit_status = 1;
    FrameOut o = t.step(0.1, race_session(), cars, true);
    CHECK(t.entry_samples() == 1);
    CHECK(has_line(o, "pit entry sample 10 m from vehicle 6, entry now 10 m (1 samples)"));
}

TEST(track_change_resets_without_generation)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(6, 5, 4790)};
    t.step(0, race_session(), cars, true);
    cars[2].pit_status = 1;
    t.step(0.1, race_session(), cars, true);
    CHECK(t.entry_samples() == 1);
    SessionView s = race_session(); // same generation, another track
    s.track_length_m = 4300;
    t.step(0.2, s, cars, true);
    CHECK(t.entry_samples() == 0);
}

TEST(repick_when_box_no_longer_shared)
{
    Tracker t;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200), full(5, 4, 300)};
    FrameOut a = t.step(0, race_session(), cars, true);
    CHECK(a.teammate && *a.teammate == 4);
    cars[1].pit_box = 9; // vehicle 4 is now some other car
    cars[2].pit_box = 3;
    FrameOut b = t.step(0.1, race_session(), cars, true);
    CHECK(b.teammate && *b.teammate == 5);
}

TEST(hidden_hud_no_toast)
{
    Tracker t;
    SessionView s = race_session();
    std::vector<CarView> cars{full(0, 3, 4500), full(4, 3, 200)};
    t.step(0, s, cars, true);
    cars[1].pit_status = 2;
    s.hud_visible = false;
    CHECK(!t.step(0.1, s, cars, true).fire_toast);
    s.hud_visible = true;
    CHECK(t.step(0.2, s, cars, true).fire_toast);
}

// ---- From test race 1 ----

TEST(gap_out_teammate)
{
    CarView tm = runner(1, 18, 0);
    tm.result_status = 7;
    tm.pit_status = 1; // a retired car the game parks in the pit lane
    GapText g = gap_text(runner(0, 6, 10000), tm, 5000);
    CHECK(g.figure == "–");
    CHECK(g.label == "OUT");
}

TEST(no_pick_while_hud_hidden)
{
    Tracker t;
    SessionView s = race_session();
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200)};
    FrameOut a = t.step(0, s, cars, true);
    CHECK(a.teammate && *a.teammate == 4);
    s.hud_visible = false; // the results screen: the game reshuffles the car table
    cars[1].pit_box = 9;
    FrameOut b = t.step(0.1, s, cars, true);
    CHECK(b.teammate && *b.teammate == 4); // kept, no re-pick
    CHECK(b.log.empty());
}

// ---- Part 2: card model and effects ----

static CarView card_tm()
{
    CarView tm = runner(1, 6, 13400);
    tm.grid = 9;
    tm.tyre_letter = 'M';
    tm.tyre_stint_laps = 14;
    tm.worst_wear = 37.6f;
    tm.pit_stops = 1;
    return tm;
}

TEST(card_fields)
{
    CardFx fx;
    CardModel m = build_card(runner(0, 3, 10000), card_tm(), 5000, {"Alex", "HARTMANN"}, 0, fx);
    CHECK(m.pos == "P6");
    CHECK(m.grid == "GRID P9");
    CHECK(m.tyre == 'M');
    CHECK(m.laps == "14 LAPS");
    CHECK(m.wear == "WEAR 38%");
    CHECK(m.stops == "1 STOP");
    CHECK(m.status == "ON TRACK");
    CHECK(m.chip == ChipKind::green);
    CHECK(m.gap_figure == "+3.4");
    CHECK(m.gap_label == "BEHIND YOU");
    CHECK(m.surname == "HARTMANN" && m.first == "Alex");
    CarView tm = card_tm();
    tm.grid = 0;
    CHECK(build_card(runner(0, 3, 10000), tm, 5000, {}, 0, fx).grid.empty());
}

TEST(card_pit_and_out)
{
    CardFx fx;
    CarView tm = card_tm();
    tm.pit_status = 2;
    CardModel m = build_card(runner(0, 3, 10000), tm, 5000, {}, 0, fx);
    CHECK(m.status == "IN BOX");
    CHECK(m.chip == ChipKind::amber);
    tm.result_status = 7;
    CHECK(build_card(runner(0, 3, 10000), tm, 5000, {}, 1, fx).chip == ChipKind::grey);
    tm.result_status = 3;
    m = build_card(runner(0, 3, 10000), tm, 5000, {}, 2, fx);
    CHECK(m.status == "FINISHED");
    CHECK(m.chip == ChipKind::grey);
}

TEST(fx_swap_flash)
{
    CardFx fx;
    CarView me = runner(0, 3, 10000);
    CarView tm = card_tm(); // P6, behind
    CHECK(!build_card(me, tm, 5000, {}, 0, fx).flash_position);
    tm.position = 2; // passes you
    CHECK(build_card(me, tm, 5000, {}, 1, fx).flash_position);
    CHECK(build_card(me, tm, 5000, {}, 3.5, fx).flash_position);
    CHECK(!build_card(me, tm, 5000, {}, 4.5, fx).flash_position);
}

TEST(fx_tyres_after_stop)
{
    CardFx fx;
    CarView tm = card_tm();
    tm.pit_status = 2;
    build_card(runner(0, 3, 10000), tm, 5000, {}, 0, fx);
    tm.pit_status = 0;
    CHECK(build_card(runner(0, 3, 10000), tm, 5000, {}, 1, fx).highlight_tyres);
    CHECK(build_card(runner(0, 3, 10000), tm, 5000, {}, 5.5, fx).highlight_tyres);
    CHECK(!build_card(runner(0, 3, 10000), tm, 5000, {}, 6.5, fx).highlight_tyres);
}

TEST(fx_reset_on_new_teammate)
{
    CardFx fx;
    CarView me = runner(0, 3, 10000);
    CarView tm = card_tm();
    build_card(me, tm, 5000, {}, 0, fx);
    CarView other = card_tm();
    other.vehicle = 7;
    other.position = 1; // ahead of you, but it's a new teammate: no swap flash
    CHECK(!build_card(me, other, 5000, {}, 1, fx).flash_position);
}

TEST(sample_card_fields)
{
    CardModel m = sample_card();
    CHECK(m.surname == "DRIVER");
    CHECK(m.pos == "P6");
    CHECK(m.status == "ON TRACK");
    CHECK(m.tyre == 'M');
}

TEST(practice_counts_in_test_builds)
{
    Tracker t;
    SessionView s = race_session();
    s.type = 3;
    std::vector<CarView> cars{full(0, 3, 100), full(4, 3, 200)};
    CHECK(!t.step(0, s, cars, true).card);
    s.any_session = true;
    CHECK(t.step(0.1, s, cars, true).card);
}

TEST(tyre_colours)
{
    CHECK(tyre_colour('S') == 0xE10600FFu);
    CHECK(tyre_colour('M') == 0xFFD12EFFu);
    CHECK(tyre_colour('H') == 0xF0F0F0FFu);
    CHECK(tyre_colour('I') == 0x43B02AFFu);
    CHECK(tyre_colour('W') == 0x0067ADFFu);
    CHECK(tyre_colour(0) == 0x8A8A96FFu);
}

TEST(opacity_scales_alpha)
{
    CHECK(with_opacity(0xFFFFFF80u, 0.5f) == 0xFFFFFF40u);
    CHECK(with_opacity(0x11223344u, 1.0f) == 0x11223344u);
    CHECK(with_opacity(0x112233FFu, 0.0f) == 0x11223300u);
}

TEST(dominant_colour_red)
{
    std::vector<uint8_t> px(16 * 16 * 4);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            uint8_t *p = &px[(y * 16 + x) * 4];
            bool rim = x == 0 || y == 0 || x == 15 || y == 15;
            p[0] = rim ? 255 : 220; p[1] = rim ? 255 : 20; p[2] = rim ? 255 : 30; p[3] = 255;
        }
    auto c = dominant_colour(px.data(), 16, 16);
    CHECK(c.has_value());
    CHECK(c && ((*c >> 24) & 0xff) > 180 && ((*c >> 16) & 0xff) < 80 && (*c & 0xff) == 0xff);
}

TEST(dominant_colour_none)
{
    std::vector<uint8_t> clear(8 * 8 * 4, 0);
    CHECK(!dominant_colour(clear.data(), 8, 8));
    std::vector<uint8_t> grey(8 * 8 * 4);
    for (size_t i = 0; i < grey.size(); i += 4) { grey[i] = grey[i + 1] = grey[i + 2] = 128; grey[i + 3] = 255; }
    CHECK(!dominant_colour(grey.data(), 8, 8));
}

TEST(layout_fits_box)
{
    CardLayout a = layout_card(100, 50, 300, 104);
    CHECK(std::fabs(a.s - 1.0f) < 1e-4f);
    CHECK(std::fabs(a.panel.x - 100) < 1e-3f && std::fabs(a.panel.y - 68) < 1e-3f);
    CHECK(std::fabs(a.panel.y + a.panel.h - 154) < 1e-3f);
    CardLayout b = layout_card(0, 0, 600, 104); // wider than the card: centred
    CHECK(std::fabs(b.s - 1.0f) < 1e-4f);
    CHECK(std::fabs(b.panel.x - 150) < 1e-3f);
    CardLayout c = layout_card(0, 0, 30, 10.4f);
    CHECK(std::fabs(c.s - 0.1f) < 1e-4f);
    CHECK(c.panel.x >= 0 && c.panel.y + c.panel.h <= 10.4f + 1e-3f);
    CHECK(a.header.y == 50 && a.header.h > 0);
}

TEST(toast_detail_has_no_middle_dot)
{
    CHECK(toast_detail("LECLERC", Status::pit_box, false) == "LECLERC - IN THE BOX");
    CHECK(toast_detail("", Status::pit_lane, false) == "YOUR TEAMMATE - IN THE PIT LANE");
    CHECK(toast_detail("LECLERC", Status::pit_box, true) == "LECLERC - TEST");
}

TEST(card_visible_rules)
{
    CHECK(!card_visible(false, false, true, true));
    CHECK(card_visible(true, true, false, false));
    CHECK(!card_visible(true, false, false, true));
    CHECK(!card_visible(true, false, true, false));
    CHECK(card_visible(true, false, true, true));
}

// ---- Part 2 review: font validation ----

static void put32(std::string &b, size_t at, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        b[at + i] = char((v >> (24 - 8 * i)) & 0xff);
}
static void put16(std::string &b, size_t at, uint16_t v)
{
    b[at] = char(v >> 8);
    b[at + 1] = char(v & 0xff);
}

// A minimal TrueType header: 6 tables (cmap head hhea hmtx maxp glyf/loca or CFF), each 16 bytes long.
static std::string make_font(bool cff)
{
    const char *tags_tt[] = {"cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp"};
    const char *tags_cff[] = {"CFF ", "cmap", "head", "hhea", "hmtx", "maxp"};
    const char *const *tags = cff ? tags_cff : tags_tt;
    uint16_t n = cff ? 6 : 7;
    size_t dir = 12 + 16 * n;
    std::string b(dir + 16 * n, '\0');
    put32(b, 0, cff ? 0x4F54544Fu : 0x00010000u);
    put16(b, 4, n);
    uint16_t sr = 16;
    while (sr * 2 <= n * 16)
        sr *= 2;
    put16(b, 6, sr);
    for (uint16_t i = 0; i < n; i++) {
        b.replace(12 + 16 * i, 4, tags[i], 4);
        put32(b, 12 + 16 * i + 8, uint32_t(dir + 16 * i));
        put32(b, 12 + 16 * i + 12, 16);
    }
    return b;
}

TEST(sfnt_whole_font)
{
    std::string f = make_font(false);
    auto r = find_sfnt(f);
    CHECK(r && r->first == 0 && r->second == f.size());
    auto c = find_sfnt(make_font(true));
    CHECK(c && c->first == 0);
}

TEST(sfnt_after_wrapper_with_decoy)
{
    std::string wrapper(40, '\x7f');
    wrapper.replace(8, 4, std::string("\x00\x01\x00\x00", 4)); // a decoy match: garbage table count
    std::string f = make_font(false);
    std::string all = wrapper + f + std::string(20, '\x11');
    auto r = find_sfnt(all);
    CHECK(r && r->first == 40 && r->second == f.size());
}

TEST(sfnt_rejects_out_of_range_tables)
{
    std::string f = make_font(false);
    put32(f, 12 + 8, 0x7fffffff); // first table's offset far past the end
    CHECK(!find_sfnt(f));
    std::string g = make_font(false);
    put16(g, 4, 900); // absurd table count
    CHECK(!find_sfnt(g));
    std::string h = make_font(false);
    h.replace(12 + 16 * 6, 4, "zzzz", 4); // no maxp
    CHECK(!find_sfnt(h));
    CHECK(!find_sfnt(std::string(64, '\0')));
}

// ---- Test build 3 feedback ----

TEST(lap_time_format)
{
    CHECK(lap_time_text(81710) == "1:21.710");
    CHECK(lap_time_text(59005) == "59.005");
    CHECK(lap_time_text(0).empty());
}

TEST(card_best_lap_when_no_gap)
{
    CardFx fx;
    CarView me = racer(0);
    CarView tm = racer(1); // practice: no gaps
    tm.position = 18;
    tm.best_lap_ms = 81710;
    CardModel m = build_card(me, tm, 5000, {}, 0, fx);
    CHECK(m.gap_figure == "1:21.710");
    CHECK(m.gap_label == "BEST LAP");
    tm.best_lap_ms = 0;
    CardModel n = build_card(me, tm, 5000, {}, 1, fx);
    CHECK(n.gap_figure == "–");
    CHECK(n.gap_label.empty());
}

TEST(card_pits_no_duplicate_label)
{
    CardFx fx;
    CarView tm = card_tm();
    tm.pit_status = 2; // the chip says IN BOX; the gap row doesn't repeat it
    tm.best_lap_ms = 81710;
    CardModel m = build_card(runner(0, 3, 10000), tm, 5000, {}, 0, fx);
    CHECK(m.gap_label != "IN PITS");
    CHECK(m.gap_figure == "1:21.710");
}

// ---- Radio request mode ----

TEST(radio_position_parse)
{
    CHECK(radio_position("eng_concat_pos_08") == 8);
    CHECK(radio_position("eng_concat_pos_01") == 1);
    CHECK(radio_position("eng_concat_pos_20") == 20);
    CHECK(!radio_position("eng_concat_pos_"));
    CHECK(!radio_position("eng_time_laprival_02"));
    CHECK(!radio_position("eng_radiocheck_02"));
}

TEST(radio_answer_matches_teammate)
{
    CHECK(is_teammate_answer("eng_concat_pos_08", 8));
    CHECK(is_teammate_answer("eng_concat_pos_07", 8)); // they moved up while the line played
    CHECK(!is_teammate_answer("eng_concat_pos_03", 8)); // about another car
    CHECK(!is_teammate_answer("eng_concat_pos_08", 0)); // no teammate position
    CHECK(!is_teammate_answer("eng_dry_20_new_01", 8));
}

TEST(popup_always_mode)
{
    CardPopup p;
    CHECK(p.shown(0, false, sample_card()));
}

TEST(popup_radio_mode_hidden_until_asked)
{
    CardPopup p;
    CardModel m = sample_card();
    CHECK(!p.shown(0, true, m));
    p.asked(5);
    CHECK(p.shown(5, true, m));
    CHECK(p.shown(14.5, true, m));
    CHECK(!p.shown(15.5, true, m)); // 10 s after the answer
}

TEST(popup_radio_mode_key_moments)
{
    CardPopup p;
    CardModel m = sample_card();
    CHECK(!p.shown(0, true, m));
    m.chip = ChipKind::amber; // the teammate goes into the pits
    CHECK(p.shown(1, true, m));
    CHECK(p.shown(8.5, true, m));
    CHECK(p.shown(30, true, m)); // stays up while they're in the pits
    m.chip = ChipKind::green; // back out: 8 s more
    CHECK(p.shown(31, true, m));
    CHECK(p.shown(38.5, true, m));
    CHECK(!p.shown(39.5, true, m));
    m.flash_position = true; // you swap places
    CHECK(p.shown(50, true, m));
    m.flash_position = false;
    CHECK(p.shown(57.5, true, m));
    CHECK(!p.shown(58.5, true, m));
}

TEST(popup_out_or_finished_no_pop)
{
    CardPopup p;
    CardModel m = sample_card();
    p.shown(0, true, m);
    m.chip = ChipKind::grey; // retired: the warning is moot, no pop
    m.status = "OUT";
    CHECK(!p.shown(1, true, m));
}

TEST(popup_practice_only_on_request)
{
    CardPopup p;
    CardModel m = sample_card();
    CHECK(!p.shown(0, true, m, false));
    m.chip = ChipKind::amber; // in the garage in practice: not a reason to show it
    CHECK(!p.shown(1, true, m, false));
    m.chip = ChipKind::green; // leaves the garage: no pop either
    CHECK(!p.shown(2, true, m, false));
    p.asked(3);
    CHECK(p.shown(3, true, m, false));
    CHECK(!p.shown(13.5, true, m, false));
}

TEST(style_parse)
{
    CHECK(parse_style("native") == CardStyle::native);
    CHECK(parse_style("broadcast") == CardStyle::broadcast);
    CHECK(parse_style("") == CardStyle::native); // unknown or missing: the default
    CHECK(parse_style("Broadcast") == CardStyle::native);
}

TEST(broadcast_name_colour)
{
    CHECK(name_colour(0xE8002DFFu) == 0xE8002DFFu); // a bright red stays
    CHECK(name_colour(0x00A19C80u) == 0x00A19CFFu); // made opaque
    CHECK(name_colour(0x1B1F3AFFu) == 0xFFFFFFFFu); // too dark on the grey panel: white
    CHECK(name_colour(0x000000FFu) == 0xFFFFFFFFu);
}

TEST(broadcast_status_band)
{
    CardModel m = sample_card();
    CHECK(!status_band(m)); // on track: the gap row
    m.chip = ChipKind::amber;
    m.status = "IN BOX";
    auto b = status_band(m);
    CHECK(b && b->text == "IN THE BOX" && b->rgba == kBandYellow);
    m.status = "IN PIT LANE";
    b = status_band(m);
    CHECK(b && b->text == "IN THE PIT LANE");
    m.chip = ChipKind::grey;
    m.status = "OUT";
    b = status_band(m);
    CHECK(b && b->text == "OUT" && b->rgba == kBandGrey);
    m.status = "FINISHED"; // the final gap still matters
    CHECK(!status_band(m));
}

TEST(position_number)
{
    CHECK(pos_number("P6") == "6");
    CHECK(pos_number("P18") == "18");
    CHECK(pos_number("–") == "–");
    CHECK(pos_number("") == "");
}

TEST(layout_origin)
{
    CardLayout a = layout_card(0, 0, 600, 104); // centred: the card starts 150 in
    CHECK(a.x0 == 150 && a.y0 == 0 && a.s == 1);
    CHECK(a.X(10) == 160 && a.Y(20) == 20);
}

TEST(native_header_cell_edges)
{
    auto three = native_header_cells(true); // TEAMMATE | GRID P4 | status
    CHECK(three.size() == 4 && three[0] == 0 && three[3] == kCardW);
    CHECK(three[1] < three[2]);
    auto two = native_header_cells(false); // practice, no grid: no empty box
    CHECK(two.size() == 3 && two[1] == kCardW / 2 && two[2] == kCardW);
}

#include "h2h_tests.inc"

int main()
{
    for (auto &t : tests()) {
        int before = g_failures;
        t.fn();
        std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf("%d tests, %d checks, %d failures\n", int(tests().size()), g_checks, g_failures);
    return g_failures ? 1 : 0;
}
