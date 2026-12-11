// 2.0 pop-up card tests. Included by logic_test.cpp to share its harness.
#include "popup_logic.hpp"

static bool near_f(float a, float b) { return a > b - 0.02f && a < b + 0.02f; }

TEST(show_fire_shows_for_eight_seconds)
{
    CardShow c;
    c.fire(Tag::tyres, 10);
    auto a = c.step(10.3, false);
    CHECK(a.on && a.tag == Tag::tyres && near_f(a.reveal, 1));
    CHECK(c.step(17.9, false).on);
    CHECK(!c.step(18.21, false).on);
}

TEST(show_wipes_in_and_out)
{
    CardShow c;
    c.fire(Tag::tyres, 0);
    CHECK(near_f(c.step(0.125, false).reveal, 0.5f));
    CHECK(near_f(c.step(7.9, false).reveal, 0.5f));
    CHECK(!c.step(8.0, false).on);
}

TEST(show_higher_rank_not_replaced)
{
    CardShow c;
    c.fire(Tag::double_stack, 0);
    c.fire(Tag::tyres, 1);
    CHECK(c.step(2, false).tag == Tag::double_stack);
    CHECK(!c.step(8.1, false).on);
}

TEST(show_higher_rank_replaces)
{
    CardShow c;
    c.fire(Tag::tyres, 0);
    c.fire(Tag::passed_you, 1);
    auto a = c.step(1.5, false);
    CHECK(a.tag == Tag::passed_you && near_f(a.reveal, 1));
    CHECK(c.step(8.9, false).on);
}

TEST(show_pit_hold_then_rejoin)
{
    CardShow c;
    c.hold(Tag::pit_lane, true, 0);
    CHECK(c.step(30, false).tag == Tag::pit_lane && c.step(30, false).on);
    c.hold(Tag::pit_lane, false, 30);
    auto a = c.step(31, false);
    CHECK(a.on && a.tag == Tag::teammate);
    CHECK(!c.step(38.21, false).on);
}

TEST(show_hold_off_without_hold_does_nothing)
{
    CardShow c;
    c.hold(Tag::pit_lane, false, 5);
    CHECK(!c.step(6, false).on);
}

TEST(show_always_mode)
{
    CardShow c;
    auto a = c.step(5, true);
    CHECK(a.on && near_f(a.reveal, 1) && a.tag == Tag::teammate);
    c.fire(Tag::tyres, 5);
    CHECK(c.step(6, true).tag == Tag::tyres);
    auto b = c.step(20, true);
    CHECK(b.on && b.tag == Tag::teammate && near_f(b.reveal, 1));
}

TEST(show_reset_clears)
{
    CardShow c;
    c.fire(Tag::passed_you, 0);
    c.hold(Tag::pit_lane, true, 0);
    c.reset();
    CHECK(!c.step(1, false).on);
}

static CardModel card_for_cells()
{
    CardModel m;
    m.pos = "P10";
    m.surname = "HADJAR";
    m.gap_figure = "+3.4";
    m.tyre = 'M';
    m.tyre_laps = 11;
    m.wear_pct = 23;
    m.stop_count = 0;
    m.h2h = "H2H  Q 7-3  R 5-5";
    return m;
}

TEST(bc_cells_teammate)
{
    auto c = bc_cells(card_for_cells(), Tag::teammate);
    CHECK(c.size() == 3);
    CHECK(c[0].label == "GAP:" && c[0].value == "+3.4");
    CHECK(c[1].label == "TYRE:" && c[1].value == "M" && c[1].rgba == compound_rgba('M'));
    CHECK(c[2].label == "LAPS:" && c[2].value == "11");
}

TEST(bc_cells_tyres_without_wear)
{
    CardModel m = card_for_cells();
    auto c = bc_cells(m, Tag::tyres);
    CHECK(c.size() == 2 && c[0].label == "MEDIUM" && c[0].value == "11 LAPS" && c[1].value == "23%");
    m.wear_pct = -1;
    m.tyre_laps = 1;
    c = bc_cells(m, Tag::tyres);
    CHECK(c.size() == 1 && c[0].value == "1 LAP");
}

TEST(bc_cells_pit_counts_this_stop)
{
    CardModel m = card_for_cells();
    m.tyre = 'S';
    auto c = bc_cells(m, Tag::pit_lane);
    CHECK(c.size() == 2 && c[0].label == "STOP:" && c[0].value == "1");
    CHECK(c[1].label == "ON:" && c[1].value == "SOFTS" && c[1].rgba == compound_rgba('S'));
}

TEST(bc_cells_pass_shows_new_position)
{
    auto c = bc_cells(card_for_cells(), Tag::passed_you);
    CHECK(c.size() == 2 && c[1].label == "NOW:" && c[1].value == "P10");
}

TEST(native_head_band_for_events)
{
    auto h = native_head(card_for_cells(), Tag::passed_you);
    CHECK(h.band && h.text == "PASSED YOU" && h.ink == 0xFFFFFFFFu);
    auto p = native_head(card_for_cells(), Tag::pit_lane);
    CHECK(p.band && p.text == "IN PIT LANE" && p.ink != 0xFFFFFFFFu);
    auto t = native_head(card_for_cells(), Tag::teammate);
    CHECK(!t.band && t.text == "TEAMMATE" && t.sub == "H2H  Q 7-3  R 5-5");
}

TEST(native_head_tyres_sub)
{
    CardModel m = card_for_cells();
    CHECK(native_head(m, Tag::tyres).sub == "11 LAPS · WEAR 23%");
    m.wear_pct = -1;
    CHECK(native_head(m, Tag::tyres).sub == "11 LAPS");
}

TEST(native_gap_cell_pit)
{
    CHECK(native_gap_cell(card_for_cells(), Tag::pit_lane) == "PIT");
    CHECK(native_gap_cell(card_for_cells(), Tag::teammate) == "+3.4");
}

TEST(build_card_fills_numbers)
{
    CarView me, tm;
    me.vehicle = 0; me.position = 5;
    tm.vehicle = 1; tm.position = 7; tm.tyre_letter = 'H'; tm.tyre_stint_laps = 4; tm.worst_wear = 12.6f; tm.pit_stops = 1;
    CardFx fx;
    CardModel m = build_card(me, tm, 5000, NameParts{"Isack", "HADJAR"}, 0, fx);
    CHECK(m.tyre_laps == 4 && m.wear_pct == 13 && m.stop_count == 1);
}

TEST(fit_frame_scales_to_width)
{
    Frame f = fit_frame(100, 50, 906, 400, kBcW, kBcH); // twice the design width, plenty of height
    CHECK(near_f(f.s, 906.0f / kBcW) && near_f(f.x, 100) && near_f(f.y, 50));
    CHECK(near_f(f.X(10), 100 + 10 * f.s) && near_f(f.Y(10), 50 + 10 * f.s));
}

TEST(fit_frame_keeps_aspect)
{
    Frame f = fit_frame(0, 0, 2000, 62, kBcW, kBcH); // short box: height decides
    CHECK(near_f(f.s, 1));
}

TEST(native_height_band)
{
    CHECK(near_f(native_height(false), kNatHead + kNatRow));
    CHECK(near_f(native_height(true), kNatBand + kNatRow));
}

TEST(battle_tags)
{
    CHECK(tag_for_battle("YOU PASSED YOUR TEAMMATE") == Tag::you_passed);
    CHECK(tag_for_battle("TEAMMATE PASSED YOU") == Tag::passed_you);
    CHECK(tag_for_battle("TEAMMATE 0.8s BEHIND") == Tag::closing);
}

TEST(show_key_codes)
{
    CHECK(show_key_vk("off") == 0 && show_key_vk("") == 0 && show_key_vk("F6") == 0);
    CHECK(show_key_vk("f5") == 0x74 && show_key_vk("f6") == 0x75 && show_key_vk("f8") == 0x77);
}

TEST(sample_card_has_numbers)
{
    CardModel m = sample_card();
    CHECK(m.tyre_laps == 14 && m.wear_pct == 38 && m.stop_count == 1);
    CHECK(bc_cells(m, Tag::teammate).size() == 3);
}

TEST(gap_level_shows_plus_minus)
{
    // just after a pass the gap rounds to nothing: the game's own tower writes "+/-"
    CHECK(gap_text(runner(0, 7, 10000), runner(1, 6, 9980), 5000).figure == "+/-");
    CHECK(gap_text(runner(0, 6, 10000), runner(1, 7, 10040), 5000).figure == "+/-");
    CHECK(gap_text(runner(0, 6, 10000), runner(1, 7, 10050), 5000).figure == "+0.1");
}

TEST(first_name_from_identity)
{
    NameParts n = split_name("Latifi", false); // a one-word display name
    fill_first(n, "Nicholas");
    CHECK(n.first == "Nicholas" && n.surname == "LATIFI");
    NameParts m = split_name("Max Verstappen", false);
    fill_first(m, "Maximilian");
    CHECK(m.first == "Max"); // a first name from the display name stays
    NameParts k = split_name("Latifi", false);
    fill_first(k, "latifi"); // the identity's first name is the surname again: nothing to add
    CHECK(k.first.empty());
}

// 2.0.1: the early warning is BOX OCCUPIED; DOUBLE STACK only once both cars are in the pit lane.
TEST(box_occupied_look_and_rank)
{
    CHECK(tag_look(Tag::box_occupied).text == "BOX OCCUPIED");
    CHECK(tag_rank(Tag::box_occupied) > tag_rank(Tag::passed_you));
    CHECK(tag_rank(Tag::double_stack) > tag_rank(Tag::box_occupied));
    auto c = bc_cells(card_for_cells(), Tag::box_occupied);
    CHECK(c.size() == 1 && c[0].label == "TEAMMATE:" && c[0].value == "IN THE BOX");
    auto d = bc_cells(card_for_cells(), Tag::double_stack);
    CHECK(d.size() == 1 && d[0].label == "BOTH CARS:" && d[0].value == "IN THE PIT LANE");
    CHECK(native_head(card_for_cells(), Tag::box_occupied).band);
}

TEST(double_stack_when_both_in_the_lane)
{
    DoubleStack d;
    CHECK(!d.step(false, true)); // teammate in, you out on track: no double stack
    CHECK(d.step(true, true));   // you come in while they're still in: fires once
    CHECK(!d.step(true, true));
    CHECK(!d.step(false, false));
    CHECK(!d.step(true, false)); // you alone in the lane
    CHECK(d.step(true, true));   // they come in while you're in: fires
    d.reset();
    CHECK(d.step(true, true));
}
