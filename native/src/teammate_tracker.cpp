// Teammate Tracker: a Swofty Launcher addon for F1 25.
// Reads the live race state (swofty/live.hpp), finds your teammate, logs what the card will show and
// warns through the race HUD's own notification (swofty/hud.hpp) when you near the pit entry while
// your teammate is in the pits. It resolves no bindings, registers no mixins and reads no memory
// itself: every game value comes from the Swofty std library.
#include <swofty/career.hpp>
#include <swofty/db.hpp>
#include <swofty/events.hpp>
#include <swofty/game_assets.hpp>
#include <swofty/hud.hpp>
#include <swofty/hud_slot.hpp>
#include <swofty/lang.hpp>
#include <swofty/live.hpp>
#include <swofty/mixin.hpp>
#include <swofty/overlay.hpp>
#include <swofty/standings.hpp>
#include <swofty/storage.hpp>
// The voice line events need record.hpp, which the cloud syntax check leaves out (libc++ only); zig has it.
#if __has_include(<swofty/record.hpp>)
#include <swofty/systems/speech.hpp>
#define TT_HAVE_SPEECH 1
#endif

#include <algorithm>
#include <cstring>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "card_draw.hpp"
#include "popup_logic.hpp"
#include "h2h_logic.hpp"
#include "tracker_logic.hpp"

namespace live = swofty::live;
namespace hud = swofty::hud;
namespace hs = swofty::hud_slot;
namespace ov = swofty::overlay;
namespace ga = swofty::game_assets;
#ifdef TT_HAVE_SPEECH
namespace sp = swofty::speech;
#endif

SWOFTY_SETTING(bool, pit_warning, true);
SWOFTY_SETTING(std::string_view, card_mode, "popup"); // 2.0: "popup" or "always" ("radio", from 1.x, is "popup")
SWOFTY_SETTING(std::string_view, show_key, "off");   // 2.0: "off", "f5", "f6" or "f8": shows the TYRES card
SWOFTY_SETTING(std::string_view, card_style, "native"); // "native" or "broadcast"
SWOFTY_SETTING(bool, head_to_head, true);
SWOFTY_SETTING(bool, battle_alerts, true); // 1.3: a notification when you and your teammate are fighting
SWOFTY_SETTING(std::string_view, card_position, "editor"); // "editor" or a preset id

namespace {

// BUILD_TEST.bat defines TT_TEST_BUILD: the tag names the test build and the 10 s state lines are on.
#ifdef TT_TEST_BUILD
constexpr const char *kVersion = "v2.1.0-tb1";
constexpr bool kStateLines = true;
#else
constexpr const char *kVersion = "v2.1.0";
constexpr bool kStateLines = false;
#endif
#ifdef TT_TEST_BUILD
constexpr bool kTestBuild = true;
#else
constexpr bool kTestBuild = false;
#endif
constexpr double kStateEvery = 10.0; // seconds between state lines (test builds)
constexpr double kForceSeconds = 10.0; // F9 in test builds: a fake teammate pit stop this long
constexpr uint32_t kVkF9 = 0x78;
constexpr uint32_t kVkF10 = 0x79; // 2.1 test builds: fire TEAMMATE OUT
constexpr uint32_t kNeutral = 0x8A8A96FFu;

// The card's own row in the game's HUD customisation; the same id, rect and anchor as hud/slots.json.
static_assert(tt::kHudCutscene == SWOFTY_LIVE_HUD_CUTSCENE, "the recap's cutscene bit");
// 2.0: under the game's timing tower (five rows), sized for the Native card with an event band.
constexpr hs::Slot kCardSlot{"card", "Teammate Tracker", 0.026f, 0.345f, tt::kSlotW, tt::kSlotH, hs::Anchor::top_left};
constexpr double kNameRetry = 1.0;   // seconds between name reads while the game has none yet

void tlog(const char *fmt, ...)
{
    char body[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    swofty::log("[teammate-tracker] %s %s", kVersion, body);
}

struct State {
    tt::Tracker tracker;
    double clock = 0;
    double next_state_line = 0;
    std::optional<uint32_t> named_vehicle;
    uint32_t named_generation = 0;
    double next_name_try = 0;
    bool have_name = false;
    tt::NameParts name;
    double next_first_try = 0; // 2.0: a one-word name waits for the driver record's first name
    int first_tries = 0;
    bool first_logged = false;
    uint64_t logged_needed[2] = {~0ull, ~0ull}; // player, teammate: the needed bits last logged
    int live_state = -1;                        // -1 not logged yet, 0 off, 1 on
    tt::CardFx fx;
    tt::CardShow show; // 2.0: the pop-up card
    tt::DoubleStack dstack; // 2.0.1: both cars in the pit lane
    tt::PacePrompt pace;    // 2.1: the PACE card every five laps
    tt::OutWatch outw;      // 2.1: TEAMMATE OUT when they retire
    double force_until = 0;                     // test builds: F9's fake pit stop
    uint32_t udp_colour = 0;                    // the teammate's livery colour from UDP, 0 none
    // 1.1: the career head-to-head and the pace trend
    bool career_loaded = false;
    std::string career_key;                     // e.g. "dc-00090000"; the score file is h2h_<key>.txt
    double next_career_check = 0;
    tt::H2hBook book;
    bool store_failed_logged = false;
    tt::H2hWatcher h2h;
    tt::PaceTrend trend;
    tt::BattleAlert battle; // 1.3
    uint32_t trend_generation = 0;
    uint32_t trend_teammate = ~0u;
    int round_logged = -1;
    // 1.2: the points battle and the race recap
    double next_points_read = 0;
    std::optional<tt::PointsPair> points;
    bool points_logged = false;
    tt::RecapGate recap;
    uint32_t round_logged_generation = 0;
};

// What paint needs, handed over from the frame thread under a mutex.
struct PaintView {
    double stamp = 0; // steady seconds when the frame thread made it
    bool have = false;
    bool hud_visible = true;
    uint8_t hidden_by = 0; // 1.2: SWOFTY_LIVE_HUD_* bits while the HUD is hidden
    tt::CardModel model;
    uint32_t udp_colour = 0;
    tt::Tag tag = tt::Tag::teammate; // 2.0: what the card is about, and how far it has wiped in
    float reveal = 1;
};

std::mutex g_view_mu;
PaintView g_view;
std::atomic<bool> g_f9{false};
std::atomic<bool> g_f10{false};
std::atomic<int> g_radio_said{0}; // the N of the engineer's last "They're Nth", 0 none
std::atomic<uint64_t> g_badge_want{~0ull}; // generation << 32 | teammate vehicle: whose badge to load
std::atomic<bool> g_font_ok{false}; // "tt_font": the game's Formula1 TV Bold
std::atomic<bool> g_reg_ok{false};  // 2.0: "tt_reg": the game's Formula1 Display Regular
std::atomic<bool> g_show_key{false};     // 2.0: the show-card key was pressed
std::atomic<bool> g_slot_visible{true};  // 2.0: the card slot is on in the HUD editor (else notifications speak)
std::atomic<bool> g_badge_ok{false};
std::atomic<bool> g_tyre_ok{false}; // 1.2.1: "tt_tyre" holds the game's icon for the teammate's fitted tyre
std::atomic<int> g_tyre_look{0};    // 1.2.1: else a tt::look_code from the icon's compound name
std::atomic<uint64_t> g_game_tyre{0}; // 1.2.2: first choice, tt::pack_game_tyre of the game's own colour/letters
std::atomic<uint32_t> g_badge_colour{0};

double steady_seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void publish(const PaintView &v)
{
    std::lock_guard<std::mutex> lock(g_view_mu);
    g_view = v;
}

State g;

// One live car as the logic's CarView. A field is filled only when its have bit is set.
tt::CarView view_of(const live::Car &c)
{
    tt::CarView v;
    v.vehicle = c.vehicle;
    v.racer = live::is_racer(c);
    if (live::has(c, SWOFTY_LIVE_HAVE_GARAGE)) {
        v.has_garage = true;
        v.pit_box = c.pit_box;
    }
    if (live::has(c, SWOFTY_LIVE_HAVE_CLASS)) {
        v.position = c.position;
        v.result_status = c.result_status;
    }
    if (live::has(c, SWOFTY_LIVE_HAVE_PIT_LANE)) {
        v.has_pit_lane = true;
        v.pit_status = c.pit_status;
        v.pit_stops = c.pit_stops;
    }
    if (auto gap = live::gap_leader_ms(c)) {
        v.has_gap = true;
        v.gap_leader_ms = *gap;
    }
    if (live::has(c, SWOFTY_LIVE_HAVE_PROGRESS)) {
        v.has_progress = true;
        v.lap_m = c.lap_m;
        v.total_m = c.total_m;
    }
    if (live::has(c, SWOFTY_LIVE_HAVE_TYRE))
        v.tyre_letter = c.tyre_letter;
    if (live::has(c, SWOFTY_LIVE_HAVE_PENALTIES)) {
        v.time_penalty_s = c.time_penalty_s;
        v.drive_through = c.drive_through;
        v.stop_go = c.stop_go;
    }
    if (auto d = live::car_detail(c.vehicle)) {
        if (live::has(*d, SWOFTY_LIVE_HAVE_IDENTITY)) {
            v.has_team = true;
            v.team_id = d->team_id;
        }
        if (live::has(*d, SWOFTY_LIVE_HAVE_TYRE_AGE))
            v.tyre_stint_laps = d->tyre_stint_laps;
        if (live::has(*d, SWOFTY_LIVE_HAVE_TYRE_WEAR))
            v.worst_wear = *std::max_element(std::begin(d->tyre_wear), std::end(d->tyre_wear));
        if (auto grid = live::grid_position(*d))
            v.grid = *grid;
        if (auto best = live::best_lap_ms(*d))
            v.best_lap_ms = *best;
        if (live::has(*d, SWOFTY_LIVE_HAVE_LAP_TIMES)) {
            v.laps_completed = d->laps_completed;
            v.last_lap_ms = d->last_lap_ms;
        }
    }
    return v;
}

uint64_t have_of(uint32_t vehicle)
{
    uint64_t have = 0;
    if (auto c = live::car(vehicle))
        have |= c->have;
    if (auto d = live::car_detail(vehicle))
        have |= d->have;
    return have;
}

constexpr struct { uint64_t bit; const char *name; } kNeeded[] = {
    {SWOFTY_LIVE_HAVE_GARAGE, "garage"},       {SWOFTY_LIVE_HAVE_CLASS, "classification"},
    {SWOFTY_LIVE_HAVE_PIT_LANE, "pit lane"}, // the gap is left out: the game blanks it in the pits and when lapped
    {SWOFTY_LIVE_HAVE_PROGRESS, "progress"},    {SWOFTY_LIVE_HAVE_TYRE, "tyre"},
    {SWOFTY_LIVE_HAVE_TYRE_AGE, "tyre age"},    {SWOFTY_LIVE_HAVE_TYRE_WEAR, "tyre wear"},
    {SWOFTY_LIVE_HAVE_GRID, "grid"},            {SWOFTY_LIVE_HAVE_PENALTIES, "penalties"},
    {SWOFTY_LIVE_HAVE_LAP_TIMES, "lap times"},  {SWOFTY_LIVE_HAVE_IDENTITY, "identity"},
};

// Whenever the set of values the card needs changes for the player or the teammate: what is read now.
// Tyre wear and age arrive a little after the first frames, so this logs again once they do.
void log_needed_bits(int slot, const char *who, uint32_t vehicle)
{
    uint64_t mask = 0;
    for (auto &n : kNeeded)
        mask |= n.bit;
    uint64_t needed = have_of(vehicle) & mask;
    if (needed == g.logged_needed[slot])
        return;
    g.logged_needed[slot] = needed;
    std::string missing;
    for (auto &n : kNeeded)
        if (!(needed & n.bit)) {
            if (!missing.empty())
                missing += ", ";
            missing += n.name;
        }
    if (missing.empty())
        tlog("%s (vehicle %u): every value the card needs is read", who, vehicle);
    else
        tlog("%s (vehicle %u): not read yet: %s", who, vehicle, missing.c_str());
}

// The game's own name for the car; the UDP identity, when there is one, says whether the family name
// comes first. Only trusted when its family name is the first word of the game's name.
bool read_name(uint32_t vehicle)
{
    auto full = live::driver_name(vehicle);
    if (!full || full->empty())
        return false;
    bool reversed = false;
    std::string identity_first;
    if (auto d = live::car_detail(vehicle))
        if (auto who = live::driver_identity(*d)) {
            identity_first = who->first_name;
            if (who->name_reversed && !who->last_name.empty()) {
                std::string first_word = full->substr(0, full->find(' '));
                reversed = tt::upper_latin1(first_word) == tt::upper_latin1(who->last_name);
            }
        }
    g.name = tt::split_name(*full, reversed);
    tt::fill_first(g.name, identity_first); // 2.0: one-word display names ("Latifi")
    tlog("teammate name: %s%s", full->c_str(), reversed ? " (family name first)" : "");
    return true;
}

void log_state_line(const tt::CarView &me, const tt::CarView &tm, float track_length_m)
{
    tt::GapText gap = tt::gap_text(me, tm, track_length_m);
    std::string pen = tt::penalty_text(tm);
    uint64_t have = have_of(tm.vehicle);
    tlog("state: %s P%d gap %s %s | %s | %s | %s | grid P%d %s | have garage=%d grid=%d wear=%d age=%d pitlane=%d",
         g.name.surname.c_str(), tm.position, gap.figure.c_str(), gap.label.c_str(), tt::tyre_line(tm).c_str(),
         tt::stops_text(tm.pit_stops).c_str(), tt::status_label(tt::status_of(tm)), tm.grid, pen.c_str(),
         int(!!(have & SWOFTY_LIVE_HAVE_GARAGE)), int(!!(have & SWOFTY_LIVE_HAVE_GRID)),
         int(!!(have & SWOFTY_LIVE_HAVE_TYRE_WEAR)), int(!!(have & SWOFTY_LIVE_HAVE_TYRE_AGE)),
         int(!!(have & SWOFTY_LIVE_HAVE_PIT_LANE)));
}

// The score file for a career, in the addon's own storage folder.
std::string h2h_file(const std::string &key) { return "h2h_" + key + ".txt"; }

// A career key as a file name: letters, digits, '-' and '_' only.
bool safe_key(const std::string &k)
{
    if (k.empty() || k.size() > 31)
        return false;
    for (char c : k)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    return true;
}

// Once a second on the frame thread: which career (if any) is loaded; a new one loads its score file.
void refresh_career()
{
    if (g.clock < g.next_career_check)
        return;
    g.next_career_check = g.clock + 1.0;
    swofty::career::State st{};
    if (swofty::career::state(&st) != swofty::career::Result::ok)
        return; // a failed read changes nothing: keep the loaded score
    bool loaded = st.loaded && (st.mode == SWOFTY_CAREER_MY_TEAM || st.mode == SWOFTY_CAREER_DRIVER);
    std::string key = loaded ? std::string(st.key, strnlen(st.key, sizeof st.key)) : std::string();
    if (loaded == g.career_loaded && key == g.career_key)
        return;
    g.career_loaded = loaded;
    g.career_key = key;
    g.book = {};
    g.store_failed_logged = false;
    if (!loaded) {
        tlog("head-to-head: no career loaded");
        return;
    }
    if (!safe_key(key)) {
        tlog("head-to-head: career key '%s' can't name a file, no head-to-head", key.c_str());
        g.career_loaded = false;
        return;
    }
    std::string text;
    auto r = swofty::storage::read(h2h_file(key), text);
    if (r == swofty::storage::Result::ok) {
        g.book.load(text);
        tlog("head-to-head: career %s, %zu point(s) read, %zu bad line(s) skipped", key.c_str(), g.book.size(),
             g.book.skipped());
    } else {
        tlog("head-to-head: career %s, no saved score yet (%s)", key.c_str(), swofty::storage::name(r));
    }
}

// Saves, logs and announces settled head-to-head points.
void settle_points(const std::vector<tt::H2hPoint> &points)
{
    for (const tt::H2hPoint &pt : points) {
        bool changed = g.book.settle(pt);
        std::string line = tt::h2h_line(pt);
        tlog("head-to-head: %s%s", line.c_str(), changed ? "" : " (already counted)");
        if (!changed || g.career_key.empty())
            continue;
        auto r = swofty::storage::append(h2h_file(g.career_key), line + "\n");
        if (r != swofty::storage::Result::ok && !g.store_failed_logged) {
            g.store_failed_logged = true;
            tlog("head-to-head: saving failed (%s), the score is kept for this session only", swofty::storage::name(r));
        }
        std::string detail = tt::h2h_toast(pt.kind, g.book.score(pt.season, pt.teammate_id), g.name.surname);
        hud::Result hr = hud::toast("HEAD TO HEAD", detail, 5);
        tlog("toast \"%s\": %s", detail.c_str(), hud::name(hr));
    }
}

void frame_inner(PaintView &view);

void frame(double dt, void *)
{
    g.clock += dt > 0 ? dt : 0;
    PaintView view;
    frame_inner(view);
    view.stamp = steady_seconds();
    publish(view);
}

void frame_inner(PaintView &view)
{
    bool f9 = kTestBuild && g_f9.exchange(false);
    bool f10 = kTestBuild && g_f10.exchange(false);
    auto session = live::available() ? live::session() : std::nullopt;
    int on = session ? 1 : 0;
    if (on != g.live_state) {
        g.live_state = on;
        tlog("live race data %s", on ? "on" : "off");
    }
    if (!session) {
        settle_points(g.h2h.flush()); // the race data went away: settle a race that was decided
        return;
    }

    tt::SessionView s;
    s.live = true;
    s.type = live::has(*session, SWOFTY_LIVE_SHAVE_TYPE) ? session->type : 0;
    if (!tt::is_race(s.type))
        settle_points(g.h2h.flush());
    s.any_session = kTestBuild;
    if (!tt::is_race(s.type) && !(s.any_session && s.type >= 1 && s.type <= 17))
        return;
    s.generation = session->generation;
    s.player = session->player;
    s.track_length_m = live::has(*session, SWOFTY_LIVE_SHAVE_TRACK_LENGTH) ? session->track_length_m : 0;
    s.red_flag = live::has(*session, SWOFTY_LIVE_SHAVE_RED_FLAG) && session->red_flag != 0;
    s.hud_visible = live::hud_visible(*session).value_or(true);
    view.hud_visible = s.hud_visible;
    view.hidden_by = live::hud_hidden_by(*session);

    std::vector<tt::CarView> cars;
    cars.reserve(live::max_cars);
    for (uint32_t v = 0; v < live::max_cars; v++)
        if (auto c = live::car(v))
            cars.push_back(view_of(*c));

    tt::FrameOut out = g.tracker.step(g.clock, s, cars, pit_warning);
    for (const std::string &line : out.log)
        tlog("%s", line.c_str());
    if (!out.teammate) {
        if (f9)
            tlog("F9 test: no teammate found yet, ignored");
        return;
    }

    uint32_t tm_id = *out.teammate;
    g_badge_want = (uint64_t(s.generation) << 32) | tm_id;
    if (g.named_vehicle != out.teammate || g.named_generation != s.generation) {
        g.named_vehicle = out.teammate;
        g.named_generation = s.generation;
        g.have_name = false;
        g.name = {};
        g.next_name_try = 0;
        g.next_first_try = 0;
        g.first_tries = 0;
        g.first_logged = false;
        g.logged_needed[0] = g.logged_needed[1] = ~0ull;
        g.udp_colour = 0;
        g.fx = {};
        g.show.reset();
    }
    if (g.udp_colour == 0)
        if (auto d = live::car_detail(tm_id))
            if (auto c = live::team_colour(*d))
                g.udp_colour = (*c << 8) | 0xffu;
    if (!g.have_name && g.clock >= g.next_name_try) {
        g.next_name_try = g.clock + kNameRetry;
        g.have_name = read_name(tm_id);
    }
    // 2.0: the driver record often arrives after the name; a one-word name ("LATIFI") takes its first name
    // from the record once it does (tried once a second, for up to a minute).
    if (g.have_name && g.name.first.empty() && g.first_tries < 60 && g.clock >= g.next_first_try) {
        g.next_first_try = g.clock + kNameRetry;
        ++g.first_tries;
        if (auto d = live::car_detail(tm_id))
            if (auto who = live::driver_identity(*d)) {
                tt::fill_first(g.name, who->first_name);
                g.first_tries = 60; // the record is in: whatever it says stands
                g.first_logged = true;
                tlog("teammate first name: %s", g.name.first.empty() ? "none in the driver record" : g.name.first.c_str());
            }
        if (g.first_tries == 60 && g.name.first.empty() && !g.first_logged) {
            g.first_logged = true;
            tlog("teammate first name: none (no single driver record for this car, as with added drivers sharing an id)");
        }
    }
    log_needed_bits(0, "player", uint32_t(s.player));
    log_needed_bits(1, "teammate", tm_id);

    // F9 in a test build: pretend the teammate is in the box for kForceSeconds and fire the warning.
    if (f9 && g.clock < g.force_until) {
        f9 = false; // already showing a test stop: one at a time
    }
    if (f9) {
        g.force_until = g.clock + kForceSeconds;
        g.show.fire(tt::Tag::box_occupied, g.clock);
        if (!g_slot_visible) {
            std::string detail = tt::toast_detail(g.name.surname, tt::Status::pit_box, true);
            hud::Result r = hud::toast("TEAMMATE IN PIT LANE", detail, 4);
            tlog("F9 test: fake teammate pit stop for %.0f s, toast %s", kForceSeconds, hud::name(r));
        } else
            tlog("F9 test: fake teammate pit stop for %.0f s, BOX OCCUPIED card", kForceSeconds);
    }

    if (out.fire_toast) { // the early warning: the card says BOX OCCUPIED, or the game's notification when it's hidden
        g.show.fire(tt::Tag::box_occupied, g.clock);
        if (!g_slot_visible) {
            std::string detail = tt::toast_detail(g.name.surname, out.teammate_status, false);
            hud::Result r = hud::toast("TEAMMATE IN PIT LANE", detail, 4);
            tlog("toast \"%s\": %s", detail.c_str(), hud::name(r));
        } else
            tlog("double-stack warning: BOX OCCUPIED card");
    }

    const tt::CarView *me = nullptr, *tm = nullptr;
    for (const tt::CarView &c : cars) {
        if (int32_t(c.vehicle) == s.player)
            me = &c;
        if (c.vehicle == tm_id)
            tm = &c;
    }
    if (!me || !tm)
        return;
    tt::CarView shown = *tm;
    if (g.clock < g.force_until) {
        shown.has_pit_lane = true;
        shown.pit_status = 2;
    }
    view.model = tt::build_card(*me, shown, s.track_length_m, g.name, g.clock, g.fx);

    // 2.0.1: DOUBLE STACK once both cars are in the pit lane together (the F9 test stop counts).
    if (g.dstack.step(me->pit_status != 0, shown.has_pit_lane && shown.pit_status != 0) && pit_warning &&
        (tt::is_race(s.type) || kTestBuild)) {
        g.show.fire(tt::Tag::double_stack, g.clock);
        if (!g_slot_visible) {
            hud::Result r = hud::toast("DOUBLE STACK", g.name.surname.c_str(), 4);
            tlog("double stack: both cars in the pit lane, toast %s", hud::name(r));
        } else
            tlog("double stack: both cars in the pit lane, DOUBLE STACK card");
    }

    // 1.1: the pace trend, and in a career the head-to-head.
    if (g.trend_generation != s.generation || g.trend_teammate != tm_id) {
        g.trend_generation = s.generation;
        g.trend_teammate = tm_id;
        g.trend.reset();
        g.battle.reset();
        g.dstack.reset();
        g.pace.reset();
        g.outw.reset();
    }
    auto sc = live::safety_car(*session);
    g.trend.step(*me, *tm, sc != live::SafetyCar::none); // unknown counts as a safety car: no trend without the data

    // 1.3: battle alerts.
    if (battle_alerts) {
        tt::BattleInput bi;
        bi.race = tt::is_race(s.type);
        bi.laps_done = int(me->laps_completed);
        bi.have_gap = me->has_gap && tm->has_gap;
        bi.gap_s = (double(tm->gap_leader_ms) - double(me->gap_leader_ms)) / 1000.0;
        bi.me_pos = me->position;
        bi.tm_pos = tm->position;
        bi.me_in_pits = me->pit_status != 0;
        bi.tm_in_pits = tm->pit_status != 0;
        bi.safety_car = sc == live::SafetyCar::safety_car || sc == live::SafetyCar::virtual_safety_car;
        if (auto bt = g.battle.step(g.clock, bi)) {
            g.show.fire(tt::tag_for_battle(bt->title), g.clock);
            char detail[64];
            if (bt->title.find("PASSED") != std::string::npos)
                std::snprintf(detail, sizeof detail, "%s - NOW P%d", g.name.surname.c_str(), bt->tm_pos);
            else
                std::snprintf(detail, sizeof detail, "%s", g.name.surname.c_str());
            if (!g_slot_visible) {
                hud::Result hr = hud::toast(bt->title.c_str(), detail, 4);
                tlog("battle alert \"%s\" (%s): %s", bt->title.c_str(), detail, hud::name(hr));
            } else
                tlog("battle alert \"%s\" (%s): card", bt->title.c_str(), detail);
        }
    }
    std::optional<std::string> score;
    std::string recap_score; // "H2H  R 5-5" for the recap, career only
    refresh_career();
    if (head_to_head && g.career_loaded) {
        auto season = swofty::standings::season();
        uint32_t tm_driver = 0;
        if (auto d = live::car_detail(tm_id))
            if (live::has(*d, SWOFTY_LIVE_HAVE_IDENTITY) && d->driver_id != 255)
                tm_driver = d->driver_id;
        tt::H2hContext ctx;
        ctx.career = true;
        ctx.season = season ? season->season_index : -1;
        ctx.round = season ? season->round : 0;
        ctx.generation = s.generation;
        ctx.race = tt::is_race(s.type);
        ctx.teammate_id = tm_driver;
        if (g.round_logged_generation != s.generation || g.round_logged != ctx.round) {
            g.round_logged_generation = s.generation;
            g.round_logged = ctx.round;
            tlog("head-to-head: session type %u, season %d (year %d), round %d of %d, teammate driver id %u", s.type,
                 ctx.season, season ? season->year : 0, ctx.round, season ? season->rounds : 0, tm_driver);
        }
        settle_points(g.h2h.step(ctx, me, tm));
        if (ctx.season >= 0 && tm_driver) {
            auto sc_now = g.book.score(ctx.season, tm_driver);
            score = tt::h2h_header(sc_now);
            char r[32];
            std::snprintf(r, sizeof r, "H2H  R %d-%d", sc_now.r_me, sc_now.r_tm);
            recap_score = r;
        }
        // 1.2: the championship points, read once a second from the core's snapshot.
        if (g.clock >= g.next_points_read) {
            g.next_points_read = g.clock + 1.0;
            std::vector<tt::StandingRow> rows;
            for (const auto &row : swofty::standings::drivers())
                rows.push_back({row.team == swofty::standings::none ? tt::kNoTeam : row.team, int(row.points),
                                swofty::standings::is_player(row)});
            auto pts = tt::points_pair(rows);
            if (pts.has_value() != g.points.has_value() || !g.points_logged) {
                g.points_logged = true;
                if (pts)
                    tlog("points battle: you %d, teammate %d (%zu drivers in the standings)", pts->me, pts->tm,
                         rows.size());
                else
                    tlog("points battle: not in the standings yet (%zu drivers)", rows.size());
            }
            g.points = pts;
        }
    }
    if (!(head_to_head && g.career_loaded))
        g.points.reset(); // out of a career (or switched off): no points from an earlier career
    std::string pts_text = g.points ? tt::points_header(*g.points) : std::string();
    std::optional<std::string> header;
    if (score || !pts_text.empty())
        header = tt::header_pick(score ? *score : std::string(), pts_text, g.clock);
    tt::apply_extras(view.model, header, g.trend.per_lap());

    // 2.1: PACE every five of your laps once the trend is known, and TEAMMATE OUT when they retire.
    // Only while you're racing: after your flag the game simulates the rest of the field.
    if ((tt::is_race(s.type) || kTestBuild) && me->result_status == 2) {
        if (g.pace.step(int(me->laps_completed), view.model.has_pace)) {
            g.show.fire(tt::Tag::pace, g.clock);
            tlog("pace: you %s over the last 3 clean laps, PACE card", tt::pace_text(view.model.per_lap).c_str());
        }
        if (g.outw.step(tm->result_status) || f10) {
            g.show.fire(tt::Tag::teammate_out, g.clock);
            tlog("%steammate out on lap %d (result status %d), TEAMMATE OUT card", f10 ? "F10 test: " : "",
                 view.model.lap_now, int(tm->result_status));
        }
    }

    // 1.2: the race recap, 10 s from the moment both of you are done.
    if (tt::is_race(s.type) && g.recap.step(g.clock, s.generation, me->result_status >= 3 && tm->result_status >= 3))
        tlog("recap: you %s, teammate %s", tt::finish_text(me->result_status, me->position).c_str(),
             tt::finish_text(tm->result_status, tm->position).c_str());
    bool recap_on = tt::is_race(s.type) && g.recap.showing(g.clock);
    if (recap_on) {
        tt::Recap r;
        r.me_pos = tt::finish_text(me->result_status, me->position);
        r.tm_pos = tt::finish_text(tm->result_status, tm->position);
        r.me_best = me->best_lap_ms ? tt::lap_time_text(me->best_lap_ms) : "-";
        r.tm_best = tm->best_lap_ms ? tt::lap_time_text(tm->best_lap_ms) : "-";
        r.tm_name = g.name.surname.empty() ? "TEAMMATE" : g.name.surname;
        r.score = recap_score;
        view.model.recap = r;
    }
    bool always = std::string_view(card_mode) == "always";
    if (int said = g_radio_said.exchange(0)) {
        if (tt::answer_matches(said, tm->position)) {
            g.show.fire(tt::Tag::tyres, g.clock);
            tlog("radio: teammate status answered (P%d), TYRES card", said);
        }
    }
    if (g_show_key.exchange(false)) {
        g.show.fire(tt::Tag::tyres, g.clock);
        tlog("show-card key: TYRES card");
    }
    g.show.hold(tt::Tag::pit_lane, view.model.chip == tt::ChipKind::amber, g.clock,
                view.model.chip == tt::ChipKind::green);
    auto pop = g.show.step(g.clock, always);
    view.tag = pop.tag;
    view.reveal = recap_on ? 1.0f : pop.reveal;
    view.have = out.card && (recap_on || pop.on);
    view.udp_colour = g.udp_colour;

    if (kStateLines && g.clock >= g.next_state_line) {
        g.next_state_line = g.clock + kStateEvery;
        log_state_line(*me, *tm, s.track_length_m);
        auto pl = g.trend.per_lap();
        tlog("trend: %d clean lap(s), laps done you %u / teammate %u, last %u / %u ms, safety car %d, %s%.2f s/lap",
             g.trend.clean_laps(), me->laps_completed, tm->laps_completed, me->last_lap_ms, tm->last_lap_ms,
             int(live::safety_car(*session)), pl ? "" : "none yet ", pl ? *pl : 0.0f);
    }
}


// ---- Drawing ----

void paint(SwoftyPaint *p, void *)
{
    static bool named = false;
    if (!named)
        named = hs::declare(kCardSlot) == hs::Result::ok;
    if (kTestBuild && ov::v3() && ov::input(p).key_pressed(kVkF9))
        g_f9 = true;
    if (kTestBuild && ov::v3() && ov::input(p).key_pressed(kVkF10))
        g_f10 = true;
    if (uint32_t vk = tt::show_key_vk(show_key); vk && ov::v3() && ov::input(p).key_pressed(vk))
        g_show_key = true;

    float w = 0, h = 0;
    ov::size(p, &w, &h);
    hs::Placement at;
    hs::get(kCardSlot, w, h, at);
    g_slot_visible = at.visible;

    PaintView view;
    {
        std::lock_guard<std::mutex> lock(g_view_mu);
        view = g_view;
    }
    if (steady_seconds() - view.stamp > 0.5) // the frame thread stopped (a load screen): no stale card
        view.have = false;
    bool hud_ok = tt::hud_ok_for(view.hud_visible, view.hidden_by, view.model.recap.has_value());
    if (!tt::card_visible(at.visible, at.editor_open, hud_ok, view.have))
        return;
    bool sample = at.editor_open && !view.have;
    const tt::CardModel model = sample ? tt::sample_card() : view.model;
    tt::Tag tag = sample ? tt::Tag::teammate : view.tag;
    float reveal = at.editor_open ? 1.0f : view.reveal; // while editing, the card shows whole

    tt::DrawRes res;
    res.font = g_font_ok ? std::string_view("tt_font") : std::string_view();
    res.reg = g_reg_ok ? std::string_view("tt_reg") : std::string_view();
    res.style = tt::parse_style(card_style);
    res.badge = g_badge_ok;
    res.tyre_icon = g_tyre_ok;
    res.tyre_look = g_tyre_look;
    res.game_tyre = g_game_tyre;
    res.team_colour = view.udp_colour ? view.udp_colour : g_badge_colour ? g_badge_colour.load() : kNeutral;
    float x = at.x, y = at.y, bw = at.w, bh = at.h;
    if (!at.editor_open) // while editing, the card stays on the editor's box
        if (auto b = tt::preset_rect(tt::parse_preset(card_position), w, h, at.scale)) {
            x = b->x;
            y = b->y;
            bw = b->w;
            bh = b->h;
        }
    tt::draw_card(p, x, y, bw, bh, model, res, tag, reveal, at.opacity);
}

// ---- Assets: the game's own font and the teammate's badge, read from the player's install ----

bool try_font(const char *uri, const char *id)
{
    std::string bytes;
    ga::Result r = ga::read(uri, bytes);
    if (r != ga::Result::ok) {
        tlog("font %s: %s", uri, ga::name(r));
        return false;
    }
    // The .font resource may wrap the font file: only a validated font header is handed to the loader.
    auto font = tt::find_sfnt(bytes);
    if (!font) {
        tlog("font %s: %zu bytes, no valid font inside", uri, bytes.size());
        return false;
    }
    ov::Result lr = ov::load_font_memory(id, bytes.data() + font->first, font->second);
    if (lr == ov::Result::ok) {
        tlog("font %s: loaded as %s (%zu bytes at offset %zu)", uri, id, font->second, font->first);
        return true;
    }
    tlog("font %s: the overlay refused it (%s)", uri, ov::name(lr));
    return false;
}

// One attempt; true when the badge is loaded or can never load, false to try again later.
bool load_badge(uint32_t vehicle, bool last_try)
{
    auto ref = live::team_badge_texture(vehicle);
    const SwoftyLiveImages *images = live::images();
    if (!ref || !images || !images->image) {
        if (last_try)
            tlog("badge for vehicle %u: no texture (%s)", vehicle, ref ? "no image service" : "no reference");
        return false;
    }
    std::vector<uint8_t> px(64 * 64 * 4);
    uint32_t bw = 0, bh = 0;
    uint64_t rev = 0;
    int r = images->image(ref->c_str(), px.data(), uint32_t(px.size()), &bw, &bh, &rev);
    if (r == SWOFTY_ASSET_OK && bw && bh) {
        bool ok = ov::load_image_rgba("tt_badge", bw, bh, px.data()) == ov::Result::ok;
        auto colour = tt::dominant_colour(px.data(), bw, bh);
        g_badge_colour = colour.value_or(0);
        g_badge_ok = ok;
        tlog("badge for vehicle %u: %s %ux%u, colour %s", vehicle, ref->c_str(), bw, bh, colour ? "found" : "none");
        return true;
    }
    if (r == SWOFTY_ASSET_INVALID) {
        tlog("badge for vehicle %u: %s refused", vehicle, ref->c_str());
        return true;
    }
    if (last_try)
        tlog("badge for vehicle %u: %s still not available, giving up", vehicle, ref->c_str());
    return false; // LATE or UNAVAILABLE: a rendered badge appears once the core has captured it
}

// The game's own icon for the teammate's fitted tyre (follows any addon that restyles tyres). Once a second.
void refresh_tyre_icon(tt::TyreIcon &icon, uint32_t vehicle)
{
    static std::string logged; // "<reference> <status>": each change once
    auto ref = live::tyre_icon_texture(vehicle);
    auto set_look = [&] {
        auto look = icon.showing() || icon.current().empty() ? std::nullopt : tt::look_from_icon(icon.current());
        g_tyre_look = look ? tt::look_code(*look) : 0;
    };
    auto want = icon.to_load(ref);
    if (!want) {
        g_tyre_ok = icon.showing();
        set_look();
        if (!ref && logged != "none") {
            logged = "none";
            tlog("tyre icon for vehicle %u: no reference, using the roundel", vehicle);
        }
        return;
    }
    const SwoftyLiveImages *images = live::images();
    int r = SWOFTY_ASSET_UNAVAILABLE;
    bool ok = false;
    if (images && images->image) {
        std::vector<uint8_t> px(64 * 64 * 4);
        uint32_t w = 0, h = 0;
        uint64_t rev = 0;
        r = images->image(want->c_str(), px.data(), uint32_t(px.size()), &w, &h, &rev);
        ok = r == SWOFTY_ASSET_OK && w && h && ov::load_image_rgba("tt_tyre", w, h, px.data()) == ov::Result::ok;
    }
    icon.loaded(*want, ok);
    g_tyre_ok = ok;
    set_look();
    std::string key = *want + " " + std::to_string(r) + (ok ? " ok" : "");
    if (key != logged) {
        logged = key;
        tlog("tyre icon for vehicle %u: %s %s", vehicle, want->c_str(),
             ok ? "loaded"
                : r == SWOFTY_ASSET_LATE ? "not ready yet"
                : g_tyre_look ? "not readable, using its compound name"
                              : "not readable, using the roundel");
    }
}

// A colour field of the game's tyre table, however it is stored (number or text). Fills `how` for the log.
std::optional<uint32_t> read_colour(const std::string &key, std::string &how)
{
    swofty::db::Value v{};
    auto r = swofty::db::get(key, &v);
    if (r != swofty::db::Result::ok) {
        how = std::string("result ") + swofty::db::name(r);
        return std::nullopt;
    }
    how = "tag " + std::to_string(int(v.tag));
    if (v.tag == SWOFTY_DB_STRING || (v.s && v.tag != SWOFTY_DB_INT)) {
        how += std::string(" text '") + (v.s ? v.s : "") + "'";
        return v.s ? tt::colour_from_text(v.s) : std::nullopt;
    }
    if (v.tag == SWOFTY_DB_FLOAT)
        return std::nullopt;
    how += " number " + std::to_string(v.i);
    return tt::rgba_from_argb(v.i);
}

// The row's colour under the first field name that answers; `how` says which and what came back.
std::optional<uint32_t> row_colour(const std::string &row, std::string &how)
{
    static constexpr const char *kFields[] = {"colour", "color", "ui_colour", "tyre_colour", "display_colour"};
    std::string tried;
    for (const char *f : kFields) {
        std::string h;
        if (auto c = read_colour(row + "." + f, h)) {
            how = std::string(f) + ": " + h;
            return c;
        }
        tried += std::string(tried.empty() ? "" : ", ") + f + " " + h;
    }
    how = tried;
    return std::nullopt;
}

// The fitted tyre's row in the game's tyre table (tyres.visual_compounds, keyed by the live tyre_visual id): its
// colour and name, so the card draws the tyre the way the game does, whatever addon restyles it. Once a second.
void refresh_game_tyre(uint32_t vehicle)
{
    static std::string logged;
    auto car = live::car(vehicle);
    if (!car || !live::has(*car, SWOFTY_LIVE_HAVE_TYRE) || !swofty::db::available()) {
        g_game_tyre = 0;
        return;
    }
    uint32_t visual = car->tyre_visual;
    int64_t count = 0;
    if (swofty::db::int_at("tyres.visual_compounds._VisualCompound_instancecount_", &count) != swofty::db::Result::ok ||
        count < 1 || count > 256) {
        g_game_tyre = 0;
        return;
    }
    for (int64_t i = 0; i < count; ++i) {
        std::string row = "tyres.visual_compounds.VisualCompound_" + std::to_string(i);
        int64_t id = -1;
        if (swofty::db::int_at(row + ".stat_id", &id) != swofty::db::Result::ok || id != int64_t(visual))
            continue;
        const char *name = nullptr;
        std::string how;
        auto colour = row_colour(row, how);
        if (!colour) { // the game's colour field isn't readable by addons: the type's own colour
            colour = tt::colour_for_type(visual);
            how = colour ? "by type" : "unknown type";
        }
        bool have_colour = colour.has_value();
        std::string texture;
        if (swofty::db::string_at(row + ".texture_name", &name) == swofty::db::Result::ok && name)
            texture = name;
        tt::GameTyre t;
        t.text = tt::tyre_letters(texture);
        if (have_colour)
            t.rgba = *colour;
        g_game_tyre = have_colour && !t.text.empty() ? tt::pack_game_tyre(t) : 0;
        char colour_text[16];
        std::snprintf(colour_text, sizeof colour_text, have_colour ? "#%06X" : "missing", t.rgba >> 8);
        std::string key = std::to_string(visual) + " " + texture + " " + colour_text;
        if (logged != key) {
            logged = key;
            tlog("game tyre for vehicle %u: type %u (row %lld) '%s' colour %s (%s) -> %s", vehicle, visual,
                 (long long)i, texture.c_str(), colour_text, how.c_str(), g_game_tyre ? t.text.c_str() : "not used");
        }
        return;
    }
    g_game_tyre = 0;
    if (logged != "none " + std::to_string(visual)) {
        logged = "none " + std::to_string(visual);
        tlog("game tyre for vehicle %u: type %u not in the tyre table", vehicle, visual);
    }
}

// Test builds: every tyre type in the game's table with its colour, whenever the table changes.
void log_tyre_table()
{
    static std::string last;
    int64_t count = 0;
    if (!swofty::db::available() ||
        swofty::db::int_at("tyres.visual_compounds._VisualCompound_instancecount_", &count) != swofty::db::Result::ok)
        return;
    std::string line;
    for (int64_t i = 0; i < count && i < 256; ++i) {
        std::string row = "tyres.visual_compounds.VisualCompound_" + std::to_string(i);
        int64_t id = -1;
        if (swofty::db::int_at(row + ".stat_id", &id) != swofty::db::Result::ok)
            continue;
        const char *name = nullptr;
        std::string texture = swofty::db::string_at(row + ".texture_name", &name) == swofty::db::Result::ok && name ? name : "?";
        std::string how;
        auto colour = row_colour(row, how);
        bool from_db = colour.has_value();
        if (!colour)
            colour = tt::colour_for_type(uint32_t(id));
        char c[24] = "no colour";
        if (colour)
            std::snprintf(c, sizeof c, "#%06X%s", *colour >> 8, from_db ? " (game)" : "");
        line += " " + std::to_string(id) + "=" + texture + " " + c + ";";
    }
    if (line != last) {
        last = line;
        tlog("tyre table:%s", line.empty() ? " none found" : line.c_str());
    }
}

void assets_thread()
{
    using clock = std::chrono::steady_clock;
    bool font_tried = false;
    uint64_t badge_key = ~0ull;
    tt::TyreIcon tyre_icon;
    clock::time_point next_tyre{};
    bool badge_done = true;
    clock::time_point badge_since{}, next_try{};
    for (;;) {
        if (!font_tried && ga::available() && ov::available()) {
            font_tried = true;
            if (!ov::v5())
                tlog("font: this launcher's overlay has no font loading (v5); using the built-in font");
            else {
                g_font_ok = try_font("eaid://ui_package/art/fonts/formula1-tv-600_bold_web.font", "tt_font");
                g_reg_ok = try_font("eaid://ui_package/art/fonts/formula1_cyrgrk-display-reg-web.font", "tt_reg");
            }
        }
        uint64_t want = g_badge_want;
        if (want != badge_key) { // a new teammate or a new session: forget the old badge
            badge_key = want;
            badge_done = want == ~0ull;
            g_badge_ok = false;
            g_badge_colour = 0;
            tyre_icon.reset();
            g_tyre_ok = false;
            g_tyre_look = 0;
            g_game_tyre = 0;
            badge_since = next_try = clock::now();
        }
        if (!badge_done && clock::now() >= next_try && live::available() && ov::v4()) {
            bool last = clock::now() - badge_since > std::chrono::seconds(60);
            badge_done = load_badge(uint32_t(want & 0xffffffffu), last) || last;
            next_try = clock::now() + std::chrono::milliseconds(1500);
        }
        if (want != ~0ull && clock::now() >= next_tyre && live::available() && ov::v4()) {
            next_tyre = clock::now() + std::chrono::seconds(1);
            refresh_tyre_icon(tyre_icon, uint32_t(want & 0xffffffffu));
            refresh_game_tyre(uint32_t(want & 0xffffffffu));
            if (kTestBuild)
                log_tyre_table();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
}


#ifdef TT_HAVE_SPEECH
// ---- Radio line logging (test builds): find which lines ask for and answer "teammate status" ----

std::atomic<uint32_t> g_radio_lines{0};

void on_radio_line(const sp::events::Line &l)
{
    if (!sp::radio(l))
        return;
    if (sp::engineer(l))
        if (auto n = tt::radio_position(sp::stem(l)))
            g_radio_said = *n;
    if (!kTestBuild)
        return;
    std::string text = swofty::lang::subtitle(sp::stem(l)).value_or("");
    PaintView view;
    {
        std::lock_guard<std::mutex> lock(g_view_mu);
        view = g_view;
    }
    g_radio_lines++;
    tlog("radio: %.*s line %u stem \"%.*s\" text \"%s\" | teammate card %s, %s", int(sp::speaker(l).size()),
         sp::speaker(l).data(), l.id, int(sp::stem(l).size()), sp::stem(l).data(), text.c_str(),
         view.have ? view.model.pos.c_str() : "none", view.have ? view.model.status.c_str() : "-");
}
#endif

} // namespace

SWOFTY_ON_LOAD
{
    tlog("loaded (race HUD notifications %s, double-stack warning %s, card style %s, card %s, show-card key %.*s)",
         hud::available() ? "on" : "off", pit_warning ? "on" : "off",
         tt::parse_style(card_style) == tt::CardStyle::broadcast ? "broadcast" : "native",
         std::string_view(card_mode) == "always" ? "always" : "pop-up", int(std::string_view(show_key).size()),
         std::string_view(show_key).data());
    swofty::events::Result r = swofty::events::on_frame(frame);
    if (r != swofty::events::Result::ok)
        tlog("frame callback not registered (%d)", int(r));
    if (!ov::available()) {
        tlog("overlay not available: the card won't draw (is the experimental feature 'overlay' on?)");
    } else {
        ov::Result pr = ov::on_paint(paint);
        tlog("card paint callback %s, hud slot %s%s", ov::name(pr), hs::available() ? "on" : "off",
             kTestBuild ? ", F9 and F10 test keys on, practice and qualifying count" : "");
    }
    std::thread(assets_thread).detach();
#ifdef TT_HAVE_SPEECH
    if (sp::live()) {
        swofty::events::on<sp::events::Line>().after(
            [](const sp::events::Line &l, const auto &) { on_radio_line(l); });
        tlog("radio: listening for teammate status answers (card mode %.*s)%s", int(std::string_view(card_mode).size()),
             std::string_view(card_mode).data(), kTestBuild ? ", logging every radio line" : "");
    } else {
        tlog("radio: this core doesn't fire voice line events, so the radio card mode can't work: the card stays on");
    }
#endif
}

SWOFTY_ADDON()
