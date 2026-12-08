// Head-to-head, pace trend and preset tests (1.1.0). Included by logic_test.cpp to share its harness.
#include "h2h_logic.hpp"

TEST(h2h_line_round_trip)
{
    H2hPoint p{3, 7, H2hKind::race, 412, 1};
    CHECK(h2h_line(p) == "s3 r7 race 412 +1");
    auto q = parse_h2h_line("s3 r7 race 412 +1");
    CHECK(q && q->season == 3 && q->round == 7 && q->kind == H2hKind::race && q->teammate_id == 412 && q->winner == 1);
    auto r = parse_h2h_line(h2h_line(H2hPoint{0, 1, H2hKind::quali, 9, -1}));
    CHECK(r && r->kind == H2hKind::quali && r->winner == -1);
    CHECK(parse_h2h_line("s1 r2 quali 5 0") && parse_h2h_line("s1 r2 quali 5 0")->winner == 0);
}

TEST(h2h_bad_lines_skipped)
{
    CHECK(!parse_h2h_line(""));
    CHECK(!parse_h2h_line("garbage"));
    CHECK(!parse_h2h_line("s3 r7 race 412"));
    CHECK(!parse_h2h_line("s3 r7 race 412 +2"));
    CHECK(!parse_h2h_line("s3 r7 sprint 412 +1"));
    CHECK(!parse_h2h_line("x3 r7 race 412 +1"));
    H2hBook b;
    b.load("s1 r1 race 5 +1\nnonsense\ns1 r2 race 5 -1\n\ns1 r3 quali 5 +1");
    auto sc = b.score(1, 5);
    CHECK(sc.r_me == 1 && sc.r_tm == 1 && sc.q_me == 1 && sc.q_tm == 0);
    CHECK(b.skipped() == 1);
}

TEST(h2h_score_counts_per_teammate)
{
    H2hBook b;
    b.settle({1, 1, H2hKind::quali, 5, 1});
    b.settle({1, 1, H2hKind::race, 5, -1});
    b.settle({1, 2, H2hKind::quali, 8, -1}); // a new teammate
    b.settle({2, 1, H2hKind::quali, 5, 1});  // next season
    auto a = b.score(1, 5);
    CHECK(a.q_me == 1 && a.q_tm == 0 && a.r_me == 0 && a.r_tm == 1);
    auto n = b.score(1, 8);
    CHECK(n.q_me == 0 && n.q_tm == 1);
    auto s2 = b.score(2, 5);
    CHECK(s2.q_me == 1 && s2.r_me == 0);
}

TEST(h2h_settle_once)
{
    H2hBook b;
    CHECK(b.settle({1, 4, H2hKind::race, 5, 1}));
    CHECK(!b.settle({1, 4, H2hKind::race, 5, 1}));
    auto s = b.score(1, 5);
    CHECK(s.r_me == 1 && s.r_tm == 0);
}

TEST(h2h_later_race_replaces)
{
    H2hBook b;
    CHECK(b.settle({1, 7, H2hKind::race, 5, 1}));  // sprint
    CHECK(b.settle({1, 7, H2hKind::race, 5, -1})); // main race replaces it
    auto s = b.score(1, 5);
    CHECK(s.r_me == 0 && s.r_tm == 1);
    H2hBook loaded;
    loaded.load("s1 r7 race 5 +1\ns1 r7 race 5 -1\n"); // the file keeps both lines: the last one stands
    auto l = loaded.score(1, 5);
    CHECK(l.r_me == 0 && l.r_tm == 1);
}

TEST(quali_winner_rules)
{
    CHECK(quali_winner(3, 5) == 1);
    CHECK(quali_winner(6, 2) == -1);
    CHECK(quali_winner(0, 2) == 0);
    CHECK(quali_winner(4, -1) == 0);
}

TEST(race_winner_rules)
{
    CHECK(race_winner(3, 5, 3, 2) == -1);
    CHECK(race_winner(3, 1, 3, 2) == 1);
    CHECK(race_winner(3, 9, 4, 3) == 1);  // you finished, they retired
    CHECK(race_winner(7, 2, 3, 15) == -1);
    CHECK(race_winner(4, 2, 7, 3) == 0);  // both out
    CHECK(race_winner(5, 1, 6, 2) == 0);  // disqualified and not classified
}

TEST(h2h_header_text)
{
    CHECK(h2h_header({7, 3, 5, 5}) == "H2H  Q 7-3  R 5-5");
    CHECK(h2h_header({0, 0, 0, 0}) == "H2H  Q 0-0  R 0-0");
}

TEST(h2h_toast_text)
{
    CHECK(h2h_toast(H2hKind::quali, {8, 3, 0, 0}, "LECLERC") == "QUALI H2H: YOU 8-3 LECLERC");
    CHECK(h2h_toast(H2hKind::race, {0, 0, 5, 6}, "LECLERC") == "RACE H2H: YOU 5-6 LECLERC");
    CHECK(h2h_toast(H2hKind::race, {0, 0, 1, 0}, "") == "RACE H2H: YOU 1-0 TEAMMATE");
}

static CarView h2h_car(uint32_t v, int grid, int pos, uint8_t status = 2)
{
    CarView c;
    c.vehicle = v;
    c.racer = true;
    c.grid = grid;
    c.position = pos;
    c.result_status = status;
    return c;
}

static H2hContext h2h_ctx(uint32_t gen = 1)
{
    H2hContext c;
    c.career = true;
    c.season = 2;
    c.round = 5;
    c.generation = gen;
    c.race = true;
    c.teammate_id = 41;
    return c;
}

TEST(watch_quali_point_on_grid)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 0, 3), tm = h2h_car(4, 0, 5);
    CHECK(w.step(h2h_ctx(), &me, &tm).empty()); // grid not read yet
    me.grid = 3;
    tm.grid = 5;
    auto pts = w.step(h2h_ctx(), &me, &tm);
    CHECK(pts.size() == 1 && pts[0].kind == H2hKind::quali && pts[0].winner == 1 && pts[0].round == 5 &&
          pts[0].season == 2 && pts[0].teammate_id == 41);
}

TEST(watch_race_point_at_finish)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 2);
    w.step(h2h_ctx(), &me, &tm);
    me.result_status = 3; // you take the flag, they're still on their last lap
    CHECK(w.step(h2h_ctx(), &me, &tm).empty());
    tm.result_status = 3;
    auto pts = w.step(h2h_ctx(), &me, &tm);
    CHECK(pts.size() == 1 && pts[0].kind == H2hKind::race && pts[0].winner == -1);
}

TEST(watch_race_point_when_one_retires)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 2);
    w.step(h2h_ctx(), &me, &tm);
    tm.result_status = 7; // retired mid-race: settled when you finish, not before
    CHECK(w.step(h2h_ctx(), &me, &tm).empty());
    me.result_status = 3;
    auto pts = w.step(h2h_ctx(), &me, &tm);
    CHECK(pts.size() == 1 && pts[0].winner == 1);
}

TEST(watch_nothing_mid_race)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 2);
    w.step(h2h_ctx(), &me, &tm);
    for (int i = 0; i < 5; i++)
        CHECK(w.step(h2h_ctx(), &me, &tm).empty());
}

TEST(watch_nothing_outside_career)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4, 3), tm = h2h_car(4, 5, 2, 3);
    H2hContext c = h2h_ctx();
    c.career = false;
    CHECK(w.step(c, &me, &tm).empty());
    c = h2h_ctx();
    c.race = false;
    CHECK(w.step(c, &me, &tm).empty());
    c = h2h_ctx();
    c.season = -1;
    CHECK(w.step(c, &me, &tm).empty());
    c = h2h_ctx();
    c.teammate_id = 0;
    CHECK(w.step(c, &me, &tm).empty());
    CHECK(w.step(h2h_ctx(), nullptr, &tm).empty());
}

TEST(watch_once_per_generation)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 1, 3), tm = h2h_car(4, 5, 2, 3);
    auto first = w.step(h2h_ctx(), &me, &tm);
    CHECK(first.size() == 2); // both points on the same frame (joined at the results)
    CHECK(w.step(h2h_ctx(), &me, &tm).empty());
}

TEST(watch_restart_rearms)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 2);
    CHECK(w.step(h2h_ctx(1), &me, &tm).size() == 1); // quali point
    auto again = w.step(h2h_ctx(2), &me, &tm);         // restarted race: armed again
    CHECK(again.size() == 1 && again[0].kind == H2hKind::quali);
}

// Drives two cars through laps: times in ms for you and your teammate on each lap.
static CarView lap_car(uint32_t v)
{
    CarView c = h2h_car(v, 3, 4);
    c.has_pit_lane = true;
    return c;
}

struct LapRun {
    CarView me = lap_car(0), tm = lap_car(4);
    PaceTrend trend;
    void lap(uint32_t me_ms, uint32_t tm_ms, bool me_pit = false, bool tm_pit = false, bool sc = false)
    {
        me.pit_status = me_pit ? 1 : 0;
        tm.pit_status = tm_pit ? 1 : 0;
        trend.step(me, tm, sc); // during the lap
        me.pit_status = tm.pit_status = 0;
        me.laps_completed++;
        tm.laps_completed++;
        me.last_lap_ms = me_ms;
        tm.last_lap_ms = tm_ms;
        trend.step(me, tm, false); // the line
    }
};

TEST(trend_needs_three_laps)
{
    LapRun r;
    r.lap(90000, 90000); // lap 1: never counts
    r.lap(90000, 89700);
    r.lap(90000, 89700);
    CHECK(!r.trend.per_lap());
    r.lap(90000, 89700);
    CHECK(r.trend.per_lap() && std::fabs(*r.trend.per_lap() - 0.3f) < 1e-4f);
}

TEST(trend_average)
{
    LapRun r;
    r.lap(90000, 90000);
    r.lap(90000, 90500); // teammate 0.5 slower
    r.lap(90000, 89800); // 0.2 faster
    r.lap(90000, 89700); // 0.3 faster
    r.lap(90000, 89600); // 0.4 faster: the last three are 0.2, 0.3, 0.4
    CHECK(r.trend.per_lap() && std::fabs(*r.trend.per_lap() - 0.3f) < 1e-4f);
}

TEST(trend_skips_pit_lap)
{
    LapRun r;
    r.lap(90000, 90000);
    r.lap(90000, 89700);
    r.lap(90000, 112000, false, true); // the teammate's in-lap
    r.lap(90000, 89700);
    CHECK(!r.trend.per_lap()); // only two clean laps
    r.lap(90000, 89700);
    CHECK(r.trend.per_lap() && std::fabs(*r.trend.per_lap() - 0.3f) < 1e-4f);
}

TEST(trend_skips_safety_car_lap)
{
    LapRun r;
    r.lap(90000, 90000);
    r.lap(90000, 89700);
    r.lap(120000, 110000, false, false, true);
    r.lap(90000, 89700);
    CHECK(!r.trend.per_lap());
}

TEST(trend_skips_lap_one)
{
    LapRun r;
    r.lap(95000, 80000); // a huge lap-1 difference
    r.lap(90000, 89900);
    r.lap(90000, 89900);
    r.lap(90000, 89900);
    CHECK(r.trend.per_lap() && std::fabs(*r.trend.per_lap() - 0.1f) < 1e-4f);
}

TEST(trend_no_lap_times)
{
    LapRun r;
    for (int i = 0; i < 6; i++)
        r.lap(0, 0);
    CHECK(!r.trend.per_lap());
}

TEST(trend_label_four_cases)
{
    CHECK(trend_label(true, 0.3f) == "BEHIND - CLOSING 0.3/LAP");
    CHECK(trend_label(true, -0.26f) == "BEHIND - DROPPING 0.3/LAP");
    CHECK(trend_label(false, -0.3f) == "AHEAD - YOU GAIN 0.3/LAP");
    CHECK(trend_label(false, 0.42f) == "AHEAD - PULLING AWAY 0.4/LAP");
    CHECK(gap_growing(true, -0.3f) && !gap_growing(true, 0.3f));
    CHECK(gap_growing(false, 0.3f) && !gap_growing(false, -0.3f));
}

TEST(trend_label_small_none)
{
    CHECK(!trend_label(true, 0.09f));
    CHECK(!trend_label(false, -0.05f));
}

static bool near_box(const Box &b, float x, float y, float w, float h)
{
    return std::fabs(b.x - x) < 0.05f && std::fabs(b.y - y) < 0.05f && std::fabs(b.w - w) < 0.05f &&
           std::fabs(b.h - h) < 0.05f;
}

TEST(preset_parse)
{
    CHECK(parse_preset("editor") == Preset::editor);
    CHECK(parse_preset("beside_tower") == Preset::beside_tower);
    CHECK(parse_preset("bottom_left") == Preset::bottom_left);
    CHECK(parse_preset("right_side") == Preset::right_side);
    CHECK(parse_preset("bottom_centre") == Preset::bottom_centre);
    CHECK(parse_preset("") == Preset::editor);
    CHECK(parse_preset("Right side") == Preset::editor);
}

TEST(preset_editor_none)
{
    CHECK(!preset_rect(Preset::editor, 1920, 1080, 1));
}

TEST(preset_rects)
{
    auto b = preset_rect(Preset::beside_tower, 1920, 1080, 1);
    // 2.0: the slot is 0.236 x 0.117 of the screen (453 x 126 at 1080p, the Native card with an event band)
    CHECK(b && near_box(*b, 355.2f, 507.6f, 453.12f, 126.36f));
    auto l = preset_rect(Preset::bottom_left, 1920, 1080, 1);
    CHECK(l && near_box(*l, 38.4f, 864, 453.12f, 126.36f));
    auto r = preset_rect(Preset::right_side, 1920, 1080, 1);
    CHECK(r && near_box(*r, 1440, 432, 453.12f, 126.36f));
    auto c = preset_rect(Preset::bottom_centre, 1920, 1080, 1);
    CHECK(c && near_box(*c, 733.44f, 864, 453.12f, 126.36f));
}

TEST(preset_scaled_clamped)
{
    auto r = preset_rect(Preset::right_side, 1920, 1080, 2);
    CHECK(r && r->w > 906.2f && r->w < 906.3f && r->x + r->w <= 1920.01f && r->x >= 0);
    auto c = preset_rect(Preset::bottom_centre, 1920, 1080, 2);
    CHECK(c && c->y + c->h <= 1080.01f);
}

TEST(native_header_cell_edges_wide)
{
    auto three = native_header_cells(true, true);
    CHECK(three.size() == 4 && three[1] == 150 && three[2] == 214 && three[3] == kCardW);
    auto two = native_header_cells(false, true);
    CHECK(two.size() == 3 && two[1] == 190 && two[2] == kCardW);
    CHECK(native_header_cells(true, false)[1] == 108); // 1.0 layout without a score
}

TEST(card_extras_score_and_trend)
{
    CardModel m = sample_card();
    m.gap_figure = "+3.4";
    m.gap_label = "BEHIND YOU";
    apply_extras(m, std::string("H2H  Q 1-0  R 0-0"), 0.3f);
    CHECK(m.h2h == "H2H  Q 1-0  R 0-0");
    CHECK(m.has_trend && m.gap_label == "BEHIND - CLOSING 0.3/LAP" && !m.trend_up);
    CardModel a = sample_card();
    a.gap_label = "AHEAD OF YOU";
    apply_extras(a, std::nullopt, 0.2f);
    CHECK(a.h2h.empty() && a.has_trend && a.gap_label == "AHEAD - PULLING AWAY 0.2/LAP" && a.trend_up);
}

TEST(card_extras_trend_only_on_a_plain_gap)
{
    for (const char *label : {"", "IN PITS", "BEST LAP", "OUT"}) {
        CardModel m = sample_card();
        m.gap_label = label;
        apply_extras(m, std::nullopt, 0.5f);
        CHECK(!m.has_trend && m.gap_label == label);
    }
    CardModel small = sample_card();
    small.gap_label = "BEHIND YOU";
    apply_extras(small, std::nullopt, 0.05f);
    CHECK(!small.has_trend && small.gap_label == "BEHIND YOU");
    apply_extras(small, std::nullopt, std::nullopt);
    CHECK(!small.has_trend);
}

TEST(split_segments)
{
    auto a = split_on("H2H  Q 7-3  R 5-5", "  ");
    CHECK(a.size() == 3 && a[0] == "H2H" && a[1] == "Q 7-3" && a[2] == "R 5-5");
    auto b = split_on("BEHIND - CLOSING 0.3/LAP", " - ");
    CHECK(b.size() == 2 && b[1] == "CLOSING 0.3/LAP");
    CHECK(split_on("TEAMMATE", "  ").size() == 1);
}

TEST(fit_parts_drops_whole_items)
{
    auto width = [](std::string_view t) { return float(t.size()); }; // one unit a character
    std::vector<std::string> parts{"14 LAPS", "WEAR 38%", "1 STOP"};
    CHECK(fit_parts(parts, "  -  ", 100, width) == "14 LAPS  -  WEAR 38%  -  1 STOP");
    CHECK(fit_parts(parts, "  -  ", 20, width) == "14 LAPS  -  WEAR 38%"); // 20 chars exactly
    CHECK(fit_parts(parts, "  -  ", 10, width) == "14 LAPS");
    CHECK(fit_parts(parts, "  -  ", 3, width) == "");
    CHECK(fit_parts({"", "WEAR 4%"}, "  -  ", 50, width) == "WEAR 4%");
}

TEST(short_trend_text)
{
    CHECK(short_trend("BEHIND - CLOSING 0.3/LAP") == "CLOSING 0.3/LAP");
    CHECK(short_trend("AHEAD - PULLING AWAY 0.4/LAP") == "PULLING AWAY 0.4/LAP");
    CHECK(short_trend("BEHIND YOU") == "BEHIND YOU");
}

TEST(trend_figure_drops_the_word)
{
    CHECK(trend_figure("DROPPING 2.5/LAP") == "2.5/LAP");
    CHECK(trend_figure("PULLING AWAY 0.4/LAP") == "0.4/LAP");
    CHECK(trend_figure("2.5/LAP") == "2.5/LAP");
}

TEST(tyre_row_keeps_wear_by_shortening_trend)
{
    auto w = [](std::string_view t) { return float(t.size()); };
    std::vector<std::string> parts{"11 LAPS", "WEAR 23%"};
    // Plenty of room: everything whole.
    auto a = fit_tyre_row(parts, " - ", "DROPPING 2.5/LAP", 60, 2, w, w);
    CHECK(a.trend == "DROPPING 2.5/LAP" && a.parts == "11 LAPS - WEAR 23%");
    // Tight (King Devlin's card): the word goes, the wear stays.
    auto b = fit_tyre_row(parts, " - ", "DROPPING 2.5/LAP", 30, 2, w, w);
    CHECK(b.trend == "2.5/LAP" && b.parts == "11 LAPS - WEAR 23%");
    // Too tight even then: short trend, laps only.
    auto c = fit_tyre_row(parts, " - ", "DROPPING 2.5/LAP", 20, 2, w, w);
    CHECK(c.trend == "2.5/LAP" && c.parts == "11 LAPS");
    // No trend: no pad taken.
    auto d = fit_tyre_row(parts, " - ", "", 18, 2, w, w);
    CHECK(d.trend.empty() && d.parts == "11 LAPS - WEAR 23%");
    // Nothing would be gained by shortening: the full trend stays.
    auto e = fit_tyre_row({"11 LAPS", "", ""}, " - ", "DROPPING 2.5/LAP", 30, 2, w, w);
    CHECK(e.trend == "DROPPING 2.5/LAP" && e.parts == "11 LAPS");
}

// ---- Review fixes ----

TEST(watch_round_fixed_for_the_race)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 2);
    w.step(h2h_ctx(), &me, &tm); // round 5
    me.result_status = tm.result_status = 3;
    H2hContext moved = h2h_ctx();
    moved.round = 6; // the career moved on before the results
    moved.season = 3;
    auto pts = w.step(moved, &me, &tm);
    CHECK(pts.size() == 1 && pts[0].round == 5 && pts[0].season == 2);
}

TEST(watch_needs_a_round)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4, 3), tm = h2h_car(4, 5, 2, 3);
    H2hContext c = h2h_ctx();
    c.round = 0;
    CHECK(w.step(c, &me, &tm).empty());
}

TEST(watch_flush_after_your_flag)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 6);
    w.step(h2h_ctx(), &me, &tm);
    me.result_status = 3; // you finish and skip to the results; he's still on his last lap
    w.step(h2h_ctx(), &me, &tm);
    auto pts = w.flush();
    CHECK(pts.size() == 1 && pts[0].kind == H2hKind::race && pts[0].winner == 1 && pts[0].round == 5);
    CHECK(w.flush().empty());
}

TEST(watch_flush_after_you_retire)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 6);
    w.step(h2h_ctx(), &me, &tm);
    me.result_status = 7; // you retire and the game finishes the race
    w.step(h2h_ctx(), &me, &tm);
    auto pts = w.flush();
    CHECK(pts.size() == 1 && pts[0].winner == -1);
}

TEST(watch_flush_mid_race_nothing)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4), tm = h2h_car(4, 5, 6);
    w.step(h2h_ctx(), &me, &tm);
    CHECK(w.flush().empty()); // quit or restart mid-race: no race point
}

TEST(watch_restart_flushes_the_old_race)
{
    H2hWatcher w;
    CarView me = h2h_car(0, 3, 4, 3), tm = h2h_car(4, 5, 6);
    w.step(h2h_ctx(1), &me, &tm); // you've finished, he hasn't
    auto pts = w.step(h2h_ctx(2), &me, &tm);
    bool had_race = false;
    for (auto &p : pts)
        had_race |= p.kind == H2hKind::race && p.winner == 1;
    CHECK(had_race);
}

TEST(trend_ignores_the_lap_before_a_reset)
{
    LapRun r;
    for (int i = 0; i < 5; i++)
        r.lap(90000, 90000);
    r.trend.reset();
    r.tm.last_lap_ms = 110000; // the last completed lap was a pit lap the new trend never saw
    r.trend.step(r.me, r.tm, false);
    r.lap(90000, 89800);
    r.lap(90000, 89800);
    CHECK(!r.trend.per_lap());
    r.lap(90000, 89800);
    CHECK(r.trend.per_lap() && std::fabs(*r.trend.per_lap() - 0.2f) < 1e-4f);
}

TEST(trend_skips_big_difference)
{
    LapRun r;
    r.lap(90000, 90000);
    r.lap(90000, 89700);
    r.lap(90000, 99000); // a spin: 9 s
    r.lap(90000, 89700);
    CHECK(!r.trend.per_lap());
}

TEST(trend_needs_pit_lane_data)
{
    LapRun r;
    r.me.has_pit_lane = r.tm.has_pit_lane = false;
    for (int i = 0; i < 6; i++)
        r.lap(90000, 89700);
    CHECK(!r.trend.per_lap());
}

TEST(split_empty_separator)
{
    auto a = split_on("ABC", "");
    CHECK(a.size() == 1 && a[0] == "ABC");
}

TEST(trend_counts_clean_laps)
{
    LapRun r;
    CHECK(r.trend.clean_laps() == 0);
    r.lap(90000, 90000);
    r.lap(90000, 89700);
    r.lap(90000, 89700, false, true);
    CHECK(r.trend.clean_laps() == 1);
}

// ---- 1.2.0: points battle and race recap ----

TEST(points_pair_found)
{
    std::vector<StandingRow> rows{{3, 80, false}, {5, 48, true}, {7, 40, false}, {5, 31, false}};
    auto p = points_pair(rows);
    CHECK(p && p->me == 48 && p->tm == 31);
}

TEST(points_pair_no_player)
{
    std::vector<StandingRow> rows{{3, 80, false}, {5, 31, false}};
    CHECK(!points_pair(rows));
    CHECK(!points_pair({}));
}

TEST(points_pair_no_teammate)
{
    std::vector<StandingRow> rows{{3, 80, false}, {5, 48, true}};
    CHECK(!points_pair(rows));
    std::vector<StandingRow> none{{kNoTeam, 10, true}, {kNoTeam, 5, false}}; // no team: never a match
    CHECK(!points_pair(none));
}

TEST(points_header_text)
{
    CHECK(points_header({48, 31}) == "PTS  48-31");
}

TEST(header_alternates)
{
    std::string h = "H2H  Q 1-0  R 0-0", p = "PTS  10-8";
    CHECK(header_pick(h, p, 0.0) == h);
    CHECK(header_pick(h, p, 4.9) == h);
    CHECK(header_pick(h, p, 5.1) == p);
    CHECK(header_pick(h, p, 12.0) == h);
    CHECK(header_pick(h, p, 17.0) == p);
}

TEST(header_one_empty)
{
    std::string h = "H2H  Q 1-0  R 0-0", e;
    CHECK(header_pick(h, e, 7.0) == h);
    CHECK(header_pick(e, h, 1.0) == h);
    CHECK(header_pick(e, e, 1.0).empty());
}

TEST(finish_text_cases)
{
    CHECK(finish_text(3, 5) == "P5");
    CHECK(finish_text(4, 2) == "DNF");
    CHECK(finish_text(7, 2) == "DNF");
    CHECK(finish_text(6, 2) == "DNF");
    CHECK(finish_text(5, 1) == "DSQ");
    CHECK(finish_text(2, 9) == "P9"); // still running: their place as it stands
}

TEST(recap_starts_once)
{
    RecapGate r;
    CHECK(!r.step(0, 1, false));
    CHECK(r.step(1, 1, true));
    CHECK(r.showing(1.5));
    CHECK(!r.step(30, 1, true)); // results screen frames: not again
    CHECK(!r.showing(30));
}

TEST(recap_lasts_ten_seconds)
{
    RecapGate r;
    r.step(100, 1, true);
    CHECK(r.showing(109.9));
    CHECK(!r.showing(110.1));
}

TEST(recap_restart_rearms)
{
    RecapGate r;
    r.step(100, 1, true);
    CHECK(r.step(200, 2, true));
    CHECK(r.showing(205));
}

TEST(recap_shows_through_cutscenes)
{
    CHECK(hud_ok_for(true, 0, false));
    CHECK(!hud_ok_for(false, kHudCutscene, false)); // the normal card hides in a cutscene
    CHECK(hud_ok_for(false, kHudCutscene, true));   // the recap stays through the celebration
    CHECK(!hud_ok_for(false, kHudCutscene | 1, true)); // a menu as well: hidden
    CHECK(!hud_ok_for(false, 8, true));             // paused or photo mode: hidden
}

// ---- 1.2.1: the game's own tyre icon ----

TEST(tyre_icon_loads_a_new_reference)
{
    TyreIcon t;
    CHECK(!t.showing());
    auto want = t.to_load(std::string("#overrides.tyre_allocation.key_icons.Soft"));
    CHECK(want && *want == "#overrides.tyre_allocation.key_icons.Soft");
    t.loaded(*want, true);
    CHECK(t.showing());
    CHECK(!t.to_load(std::string("#overrides.tyre_allocation.key_icons.Soft"))); // already shown
}

TEST(tyre_icon_retries_until_loaded)
{
    TyreIcon t;
    std::string ref = "#x.Medium";
    CHECK(t.to_load(ref));
    t.loaded(ref, false); // LATE: not captured yet
    CHECK(!t.showing());
    CHECK(t.to_load(ref)); // asked again next time
}

TEST(tyre_icon_follows_a_tyre_change)
{
    TyreIcon t;
    t.loaded("#x.Soft", true);
    auto w = t.to_load(std::string("#x.Hard")); // a pit stop
    CHECK(w && *w == "#x.Hard");
    CHECK(!t.showing()); // the old icon is no longer the fitted tyre
    t.loaded("#x.Hard", true);
    CHECK(t.showing());
}

TEST(tyre_icon_none_falls_back)
{
    TyreIcon t;
    t.loaded("#x.Soft", true);
    CHECK(!t.to_load(std::nullopt));
    CHECK(!t.showing()); // no icon reference: the coloured roundel
    t.reset();
    CHECK(!t.showing());
}

TEST(tyre_look_from_icon_name)
{
    auto hs = look_from_icon("#overrides.tyre_allocation.key_icons.HyperSoft");
    CHECK(hs && hs->text == "HS" && hs->rgba == 0xF266B3FFu);
    auto us = look_from_icon("#overrides.tyre_allocation.key_icons.UltraSoft");
    CHECK(us && us->text == "US" && us->rgba == 0x9B4FD6FFu);
    auto ss = look_from_icon("#x.supersoft");
    CHECK(ss && ss->text == "SS" && ss->rgba == 0xE8202AFFu);
    auto sh = look_from_icon("#x.SuperHard");
    CHECK(sh && sh->text == "SH" && sh->rgba == 0xF28C28FFu);
    CHECK(!look_from_icon("#overrides.tyre_allocation.key_icons.Soft")); // the game's own icon covers these
    CHECK(!look_from_icon("#x.Medium"));
    CHECK(!look_from_icon(""));
    CHECK(look_code(*hs) == 1 && look_from_code(look_code(*us))->text == "US" && !look_from_code(0));
}

// ---- 1.2.2: the game's own tyre colour and letters ----

TEST(argb_from_the_game)
{
    CHECK(rgba_from_argb(int64_t(int32_t(0xFFE8002Du))) == 0xE8002DFFu); // signed ARGB, as the database stores it
    CHECK(rgba_from_argb(0xFFF2C400ll) == 0xF2C400FFu);
    CHECK(rgba_from_argb(0x00FFFFFFll) == 0xFFFFFFFFu); // no alpha given: opaque
}

TEST(tyre_letters_from_the_name)
{
    CHECK(tyre_letters("HyperSoft") == "HS");
    CHECK(tyre_letters("UltraSoft") == "US");
    CHECK(tyre_letters("SuperSoft") == "SS");
    CHECK(tyre_letters("Soft") == "S");
    CHECK(tyre_letters("medium") == "M");
    CHECK(tyre_letters("Hard") == "H");
    CHECK(tyre_letters("SuperHard") == "SH");
    CHECK(tyre_letters("Inter") == "I");
    CHECK(tyre_letters("Intermediate") == "I");
    CHECK(tyre_letters("Wet") == "W");
    CHECK(tyre_letters("C3") == "C3");  // anything else: its first two characters, upper case
    CHECK(tyre_letters("x") == "X");
    CHECK(tyre_letters("").empty());
}

TEST(game_tyre_packs_between_threads)
{
    GameTyre t{0xF2C400FFu, "S"};
    auto back = unpack_game_tyre(pack_game_tyre(t));
    CHECK(back && back->rgba == 0xF2C400FFu && back->text == "S");
    auto two = unpack_game_tyre(pack_game_tyre({0x9B4FD6FFu, "US"}));
    CHECK(two && two->text == "US" && two->rgba == 0x9B4FD6FFu);
    CHECK(!unpack_game_tyre(0));
}

TEST(colour_read_from_text)
{
    CHECK(colour_from_text("#F2C400") == 0xF2C400FFu);
    CHECK(colour_from_text("F2C400") == 0xF2C400FFu);
    CHECK(colour_from_text("0xFFF2C400") == 0xF2C400FFu); // ARGB
    CHECK(colour_from_text("-868352") == rgba_from_argb(-868352));
    CHECK(!colour_from_text("yellow"));
    CHECK(!colour_from_text(""));
}

TEST(colour_by_game_tyre_type)
{
    CHECK(colour_for_type(0) == 0xF266B3FFu);  // 2018 HyperSoft, pink
    CHECK(colour_for_type(1) == 0x9B4FD6FFu);  // UltraSoft, purple
    CHECK(colour_for_type(2) == 0xE8202AFFu);  // SuperSoft, red
    CHECK(colour_for_type(3) == 0xF2C400FFu);  // 2018 Soft, yellow
    CHECK(colour_for_type(4) == 0xF0F0F0FFu);  // 2018 Medium, white
    CHECK(colour_for_type(5) == 0x5BC8F5FFu);  // 2018 Hard, ice blue
    CHECK(colour_for_type(6) == 0xF28C28FFu);  // SuperHard, orange
    CHECK(colour_for_type(7) == 0x3BB54AFFu);  // Inter
    CHECK(colour_for_type(8) == 0x2F7FE0FFu);  // Wet
    CHECK(colour_for_type(16) == 0xE8202AFFu); // modern Soft, red
    CHECK(colour_for_type(17) == 0xF2C400FFu); // modern Medium, yellow
    CHECK(colour_for_type(18) == 0xF0F0F0FFu); // modern Hard, white
    CHECK(!colour_for_type(12));               // a type we don't know: no guess
}

// ---- 1.3.0: battle alerts ----

static BattleInput battle(double gap_s, int me_pos = 5, int tm_pos = 6, int lap = 5)
{
    BattleInput b;
    b.race = true;
    b.laps_done = lap;
    b.gap_s = gap_s;
    b.me_pos = me_pos;
    b.tm_pos = tm_pos;
    return b;
}

TEST(battle_closing_fires_once)
{
    BattleAlert a;
    CHECK(!a.step(0, battle(2.5)));
    auto f = a.step(1, battle(0.8)); // teammate 0.8 s behind you
    CHECK(f && f->title == "TEAMMATE 0.8s BEHIND");
    CHECK(!a.step(2, battle(0.6)));  // still close: no repeat
    CHECK(!a.step(3, battle(1.5)));  // not far enough apart to re-arm
    CHECK(!a.step(4, battle(0.9)));
}

TEST(battle_rearms_after_two_seconds_and_a_minute)
{
    BattleAlert a;
    a.step(0, battle(2.5));
    CHECK(a.step(1, battle(0.8)));
    a.step(10, battle(2.4));         // gap opened: re-armed
    CHECK(!a.step(20, battle(0.7))); // but within 60 s of the last one
    a.step(70, battle(2.4));
    auto f = a.step(80, battle(-0.7)); // teammate 0.7 s ahead now
    CHECK(f && f->title == "TEAMMATE 0.7s AHEAD");
}

TEST(battle_swap_on_track)
{
    BattleAlert a;
    a.step(0, battle(0.4, 5, 6));
    auto f = a.step(1, battle(-0.3, 6, 5));
    CHECK(f && f->title == "TEAMMATE PASSED YOU" && f->tm_pos == 5);
    auto g = a.step(30, battle(0.2, 5, 6));
    CHECK(g && g->title == "YOU PASSED YOUR TEAMMATE" && g->tm_pos == 6);
    CHECK(!a.step(35, battle(-0.2, 6, 5))); // within 20 s of the last swap alert
}

TEST(battle_no_swap_for_a_pit_shuffle)
{
    BattleAlert a;
    a.step(0, battle(5, 5, 6));
    BattleInput pit = battle(5, 5, 6);
    pit.tm_in_pits = true;
    a.step(1, pit);
    CHECK(!a.step(5, battle(-20, 7, 6))); // you passed them while they were stopping... no, they rejoined ahead: shuffle
    CHECK(!a.step(20, battle(-20, 7, 6)));
}

TEST(battle_quiet_when_it_should_be)
{
    BattleAlert a;
    a.step(0, battle(3));
    BattleInput b = battle(0.5, 5, 6, 0); // lap 1
    CHECK(!a.step(1, b));
    b = battle(0.5);
    b.safety_car = true;
    CHECK(!a.step(2, b));
    b = battle(0.5);
    b.me_in_pits = true;
    CHECK(!a.step(3, b));
    b = battle(0.5);
    b.race = false;
    CHECK(!a.step(4, b));
    b = battle(0.5);
    b.have_gap = false;
    CHECK(!a.step(5, b));
    CHECK(a.step(6, battle(0.5))); // and fires once all is normal again
}

TEST(battle_reset)
{
    BattleAlert a;
    a.step(0, battle(2.5));
    CHECK(a.step(1, battle(0.8)));
    a.reset();
    a.step(100, battle(2.5));
    CHECK(a.step(101, battle(0.8)));
}
