// Teammate Tracker: a Swofty Launcher addon for F1 25.
// Reads the live race state (swofty/live.hpp), finds your teammate, logs what the card will show and
// warns through the race HUD's own notification (swofty/hud.hpp) when you near the pit entry while
// your teammate is in the pits. It resolves no bindings, registers no mixins and reads no memory
// itself: every game value comes from the Swofty std library.
#include <swofty/events.hpp>
#include <swofty/game_assets.hpp>
#include <swofty/hud.hpp>
#include <swofty/hud_slot.hpp>
#include <swofty/lang.hpp>
#include <swofty/live.hpp>
#include <swofty/mixin.hpp>
#include <swofty/overlay.hpp>
// The voice line events need record.hpp, which the cloud syntax check leaves out (libc++ only); zig has it.
#if __has_include(<swofty/record.hpp>)
#include <swofty/systems/speech.hpp>
#define TT_HAVE_SPEECH 1
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "card_draw.hpp"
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
SWOFTY_SETTING(std::string_view, card_mode, "always"); // "always" or "radio"
SWOFTY_SETTING(std::string_view, card_style, "native"); // "native" or "broadcast"

namespace {

// BUILD_TEST.bat defines TT_TEST_BUILD: the tag names the test build and the 10 s state lines are on.
#ifdef TT_TEST_BUILD
constexpr const char *kVersion = "v1.0.1-tb11";
constexpr bool kStateLines = true;
#else
constexpr const char *kVersion = "v1.0.1";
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
constexpr uint32_t kNeutral = 0x8A8A96FFu;

// The card's own row in the game's HUD customisation; the same id, rect and anchor as hud/slots.json.
constexpr hs::Slot kCardSlot{"card", "Teammate Tracker", 0.185f, 0.47f, 0.15f, 0.09f, hs::Anchor::left};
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
    uint64_t logged_needed[2] = {~0ull, ~0ull}; // player, teammate: the needed bits last logged
    int live_state = -1;                        // -1 not logged yet, 0 off, 1 on
    tt::CardFx fx;
    tt::CardPopup popup;
    double force_until = 0;                     // test builds: F9's fake pit stop
    uint32_t udp_colour = 0;                    // the teammate's livery colour from UDP, 0 none
};

// What paint needs, handed over from the frame thread under a mutex.
struct PaintView {
    double stamp = 0; // steady seconds when the frame thread made it
    bool have = false;
    bool hud_visible = true;
    tt::CardModel model;
    uint32_t udp_colour = 0;
};

std::mutex g_view_mu;
PaintView g_view;
std::atomic<bool> g_f9{false};
std::atomic<int> g_radio_said{0}; // the N of the engineer's last "They're Nth", 0 none
std::atomic<uint64_t> g_badge_want{~0ull}; // generation << 32 | teammate vehicle: whose badge to load
std::atomic<bool> g_font_ok{false}; // "tt_font": the game's bold font (it ships no other weight)
std::atomic<bool> g_badge_ok{false};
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
    if (auto d = live::car_detail(vehicle))
        if (auto who = live::driver_identity(*d); who && who->name_reversed && !who->last_name.empty()) {
            std::string first_word = full->substr(0, full->find(' '));
            reversed = tt::upper_latin1(first_word) == tt::upper_latin1(who->last_name);
        }
    g.name = tt::split_name(*full, reversed);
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
    auto session = live::available() ? live::session() : std::nullopt;
    int on = session ? 1 : 0;
    if (on != g.live_state) {
        g.live_state = on;
        tlog("live race data %s", on ? "on" : "off");
    }
    if (!session)
        return;

    tt::SessionView s;
    s.live = true;
    s.type = live::has(*session, SWOFTY_LIVE_SHAVE_TYPE) ? session->type : 0;
    s.any_session = kTestBuild;
    if (!tt::is_race(s.type) && !(s.any_session && s.type >= 1 && s.type <= 17))
        return;
    s.generation = session->generation;
    s.player = session->player;
    s.track_length_m = live::has(*session, SWOFTY_LIVE_SHAVE_TRACK_LENGTH) ? session->track_length_m : 0;
    s.red_flag = live::has(*session, SWOFTY_LIVE_SHAVE_RED_FLAG) && session->red_flag != 0;
    s.hud_visible = live::hud_visible(*session).value_or(true);
    view.hud_visible = s.hud_visible;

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
        g.logged_needed[0] = g.logged_needed[1] = ~0ull;
        g.udp_colour = 0;
        g.fx = {};
        g.popup = {};
    }
    if (g.udp_colour == 0)
        if (auto d = live::car_detail(tm_id))
            if (auto c = live::team_colour(*d))
                g.udp_colour = (*c << 8) | 0xffu;
    if (!g.have_name && g.clock >= g.next_name_try) {
        g.next_name_try = g.clock + kNameRetry;
        g.have_name = read_name(tm_id);
    }
    log_needed_bits(0, "player", uint32_t(s.player));
    log_needed_bits(1, "teammate", tm_id);

    // F9 in a test build: pretend the teammate is in the box for kForceSeconds and fire the warning.
    if (f9 && g.clock < g.force_until) {
        f9 = false; // already showing a test stop: one at a time
    }
    if (f9) {
        g.force_until = g.clock + kForceSeconds;
        std::string detail = tt::toast_detail(g.name.surname, tt::Status::pit_box, true);
        hud::Result r = hud::toast("TEAMMATE IN PIT LANE", detail, 4);
        tlog("F9 test: fake teammate pit stop for %.0f s, toast %s", kForceSeconds, hud::name(r));
    }

    if (out.fire_toast) {
        std::string detail = tt::toast_detail(g.name.surname, out.teammate_status, false);
        hud::Result r = hud::toast("TEAMMATE IN PIT LANE", detail, 4);
        tlog("toast \"%s\": %s", detail.c_str(), hud::name(r));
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
    bool radio_only = std::string_view(card_mode) == "radio";
    if (int said = g_radio_said.exchange(0)) {
        if (tt::answer_matches(said, tm->position)) {
            g.popup.asked(g.clock);
            tlog("radio: teammate status answered (P%d)%s", said, radio_only ? ", card shown" : "");
        }
    }
    view.have = out.card && g.popup.shown(g.clock, radio_only, view.model, tt::is_race(s.type));
    view.udp_colour = g.udp_colour;

    if (kStateLines && g.clock >= g.next_state_line) {
        g.next_state_line = g.clock + kStateEvery;
        log_state_line(*me, *tm, s.track_length_m);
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

    float w = 0, h = 0;
    ov::size(p, &w, &h);
    hs::Placement at;
    hs::get(kCardSlot, w, h, at);

    PaintView view;
    {
        std::lock_guard<std::mutex> lock(g_view_mu);
        view = g_view;
    }
    if (steady_seconds() - view.stamp > 0.5) // the frame thread stopped (a load screen): no stale card
        view.have = false;
    if (!tt::card_visible(at.visible, at.editor_open, view.hud_visible, view.have))
        return;
    const tt::CardModel model = (at.editor_open && !view.have) ? tt::sample_card() : view.model;

    tt::DrawRes res;
    res.font = g_font_ok ? std::string_view("tt_font") : std::string_view();
    res.style = tt::parse_style(card_style);
    res.badge = g_badge_ok;
    res.team_colour = view.udp_colour ? view.udp_colour : g_badge_colour ? g_badge_colour.load() : kNeutral;
    tt::draw_card(p, tt::layout_card(at.x, at.y, at.w, at.h), model, res, at.opacity);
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

void assets_thread()
{
    using clock = std::chrono::steady_clock;
    bool font_tried = false;
    uint64_t badge_key = ~0ull;
    bool badge_done = true;
    clock::time_point badge_since{}, next_try{};
    for (;;) {
        if (!font_tried && ga::available() && ov::available()) {
            font_tried = true;
            if (!ov::v5())
                tlog("font: this launcher's overlay has no font loading (v5); using the built-in font");
            else {
                g_font_ok = try_font("eaid://ui_package/art/fonts/formula1-tv-600_bold_web.font", "tt_font");
            }
        }
        uint64_t want = g_badge_want;
        if (want != badge_key) { // a new teammate or a new session: forget the old badge
            badge_key = want;
            badge_done = want == ~0ull;
            g_badge_ok = false;
            g_badge_colour = 0;
            badge_since = next_try = clock::now();
        }
        if (!badge_done && clock::now() >= next_try && live::available() && ov::v4()) {
            bool last = clock::now() - badge_since > std::chrono::seconds(60);
            badge_done = load_badge(uint32_t(want & 0xffffffffu), last) || last;
            next_try = clock::now() + std::chrono::milliseconds(1500);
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
    tlog("loaded (race HUD notifications %s, double-stack warning %s, card style %s)",
         hud::available() ? "on" : "off", pit_warning ? "on" : "off",
         tt::parse_style(card_style) == tt::CardStyle::broadcast ? "broadcast" : "native");
    swofty::events::Result r = swofty::events::on_frame(frame);
    if (r != swofty::events::Result::ok)
        tlog("frame callback not registered (%d)", int(r));
    if (!ov::available()) {
        tlog("overlay not available: the card won't draw (is the experimental feature 'overlay' on?)");
    } else {
        ov::Result pr = ov::on_paint(paint);
        tlog("card paint callback %s, hud slot %s%s", ov::name(pr), hs::available() ? "on" : "off",
             kTestBuild ? ", F9 test key on, practice and qualifying count" : "");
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
