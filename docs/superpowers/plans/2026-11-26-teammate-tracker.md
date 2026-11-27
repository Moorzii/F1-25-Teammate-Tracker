# Teammate Tracker Implementation Plan (part 1: logic, warning, logging build)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build everything in Teammate Tracker that doesn't depend on how the card is drawn: teammate detection, the card's text, pit-entry learning, the double-stack toast, and logging. Ship it as test build 1 (logs plus the toast, no card).

**Architecture:** The logic lives in `native/src/tracker_logic.hpp`. It is pure C++ over a plain `CarView` struct, with no Swofty or Windows headers, so it is unit-tested in the cloud with clang. `native/src/teammate_tracker.cpp` adapts `swofty::live` to `CarView` in `on_frame`, runs the logic, fires `swofty::hud::toast`, and logs. Drawing the card (overlay + `hud.slot`, or a `hud.element`) is **part 2**, planned once Swofty answers the OSD question.

**Tech Stack:** C++23, zig `c++ -target x86_64-windows-gnu -std=c++23` on Brad's PC, clang++ for host tests, Swofty SDK (`packages/sdk/include`): `live.hpp`, `hud.hpp`, `events.hpp`, `mixin.hpp`.

**Spec:** `docs/superpowers/specs/2026-11-26-teammate-tracker-design.md`

## Global Constraints

- Addon id `moorzii.teammate-tracker`, name `Teammate Tracker`, author `Moorzii`, licence MIT, category `utility`.
- `compat`: `{ "game": "f1_25", "launcher": ">=1.10.44", "platforms": ["steam"] }`. `requires` `swofty.core`. `experimental_features: ["telemetry"]` (part 2 adds `overlay` if needed).
- Game access only through the Swofty std library. This addon resolves no bindings and registers no mixins, and does no raw memory reads.
- No driver, team or season-pack names anywhere in code, data or docs. The name comes from `live::driver_name`.
- Log tag: `[teammate-tracker] v0.1.0-<tag>` on every line (test tag `tb1` for test build 1). Log once per change, never per frame. The exception is the 10 s state line in test builds.
- Toast copy: main line `TEAMMATE IN PIT LANE`, detail `<SURNAME> · IN THE BOX` or `<SURNAME> · IN THE PIT LANE`, 4 s. No advice text.
- Danger zone: `kZoneMetres = 1000.0f` before the learned entry. With no samples, `lap_m >= kFallbackFraction * track_length`, where `kFallbackFraction = 0.85f`. The learner keeps the last `kEntrySamples = 5`.
- Race sessions only: session `type` 15 to 17.
- Setting `pit_warning` (toggle, label "Double-stack warning", default true, `binds: native`).
- No commits or pushes unless Brad asks. Never force-push.

## Review Focus

1. **The garage bit isn't set on the first live frames of a race.** The pick must retry each second and never latch "no teammate" for the session (Task 4 test: `retry_after_no_garage`).
2. **A session restart, flashback or new race changes `session.generation`.** The teammate, name, learner and warning gate all reset (Task 4 test: `generation_resets_state`).
3. **The pit entry sits just after or before the start/finish line.** The median and zone must wrap (Task 3 tests: `median_wraps_line`, `zone_wraps_line`).
4. **The teammate retires, is disqualified or finishes.** Status reads OUT or FINISHED and the warning never fires (Task 2 test: `status_out_and_finished`; Task 3 test: `gate_ignores_out_teammate`).
5. **Names with accents or a reversed family name.** Surname uppercasing must keep UTF-8 intact (Task 2 test: `split_name_latin1_and_reversed`).

---

### Task 1: Project scaffold and teammate pick

**Files:**
- Create: `swofty.json`, `README.md` (short stub: what it does, Steam-tested, offline races, needs the overlay off-list note in part 2), `LICENSE` (MIT, Moorzii 2026), `ROADMAP.md` (launcher checked up to 1.10.53; OSD question open), `.gitignore` (`*.dll`, `*.o`, `build/`), `native/src/tracker_logic.hpp`, `tests/logic_test.cpp`, `tests/run.sh`
- Run `git init -b next` (no commit).

**Interfaces:**
- Produces, in namespace `tt`:
```cpp
struct CarView {
    uint32_t vehicle = 0;
    bool racer = false;
    bool has_garage = false;  uint8_t pit_box = 0;
    bool has_team = false;    uint16_t team_id = 0;
    int32_t position = 0;     // 1-based, 0 unknown
    uint8_t result_status = 2; // 2 running, 3 finished, 4 DNF, 5 DSQ, 6 NC, 7 retired
    bool has_pit_lane = false; uint8_t pit_status = 0; uint8_t pit_stops = 0;
    bool has_gap = false;     int32_t gap_leader_ms = 0;
    bool has_progress = false; float lap_m = 0, total_m = 0;
    char tyre_letter = 0;     int tyre_stint_laps = -1;   // -1 unknown
    float worst_wear = -1;    // percent, -1 unknown
    int grid = 0;             // 0 unknown
    float time_penalty_s = 0; uint8_t drive_through = 0, stop_go = 0;
};
enum class PickMethod { none, pit_box, team_id };
enum class PickWhy { found, no_player_data, none_matched, several_matched };
struct Pick { std::optional<uint32_t> vehicle; PickMethod method = PickMethod::none; PickWhy why = PickWhy::no_player_data; };
Pick pick_teammate(const CarView &player, std::span<const CarView> cars);
const char *name(PickMethod); const char *name(PickWhy);
```

- [ ] **Step 1: Write the failing tests** in `tests/logic_test.cpp`, using a tiny `CHECK(expr)` macro that counts failures and prints file:line. `main` returns non-zero on failure.
  - `pick_by_pit_box`: player box 3, cars {v2 box 3 racer, v5 box 4} → vehicle 2, method `pit_box`, why `found`.
  - `pick_ignores_non_racer_and_self`: the safety car (racer false) in the player's box, plus the player itself → `none_matched`.
  - `pick_several`: two other racers in the player's box → `several_matched`, no vehicle.
  - `pick_team_fallback`: player `has_garage` false, `has_team` true, team 7; car v9 team 7 → v9, `team_id`.
  - `pick_no_data`: player has neither → `no_player_data`.
- [ ] **Step 2:** `tests/run.sh` builds `clang++ -std=c++2b -Wall -Wextra -Werror -Inative/src tests/logic_test.cpp -o build/logic_test && build/logic_test`. Run it: expect a compile failure (no header yet).
- [ ] **Step 3:** Implement `pick_teammate` in `tracker_logic.hpp`. Use pit box when the player `has_garage`, otherwise team id when `has_team`. Match only `racer` cars other than the player that have the same field present.
- [ ] **Step 4:** Run `tests/run.sh`. Expect all pass.
- [ ] **Step 5:** Write `swofty.json` per Global Constraints: `operations.native: [{ "dll": "native/teammate_tracker.dll", "early": false }]`, `icon: "icon.png"`, `repository: "https://github.com/Moorzii/F1-25-Teammate-Tracker"`, the description copy from the spec, and the `pit_warning` option. Check it with `python3 -m json.tool swofty.json`.

### Task 2: Card text

**Files:** Modify: `native/src/tracker_logic.hpp`, `tests/logic_test.cpp`

**Interfaces:**
- Consumes: `CarView`.
- Produces:
```cpp
struct GapText { std::string figure, label; };
GapText gap_text(const CarView &me, const CarView &tm, float track_length_m);
enum class Status { on_track, pit_lane, pit_box, finished, out };
Status status_of(const CarView &c);
const char *status_label(Status);          // "ON TRACK" "IN PIT LANE" "IN BOX" "FINISHED" "OUT"
std::string penalty_text(const CarView &c); // "+5s", "DT", "SG", or ""
struct NameParts { std::string first, surname; }; // surname upper-cased
NameParts split_name(std::string_view full, bool reversed);
std::string tyre_line(const CarView &c);   // "M · 14 LAPS · WEAR 38%", parts left out when unknown
std::string stops_text(uint8_t stops);      // "1 STOP", "2 STOPS", "0 STOPS"
```

- [ ] **Step 1: Write the failing tests:**
  - `gap_behind`: me gap 10000, tm gap 13400, tm position > mine → `{"+3.4","BEHIND YOU"}`.
  - `gap_ahead`: tm 7900, me 10000 → `{"-2.1","AHEAD OF YOU"}`.
  - `gap_in_pits`: either `pit_status != 0` → `{"–","IN PITS"}`.
  - `gap_lapped`: `has_gap` false for the teammate, track 5000, me `total_m` 26000, tm 20500 → `{"+1 LAP","BEHIND YOU"}`. Two laps down → `"+2 LAPS"`. Mirrored for ahead → `"-1 LAP"`, `"AHEAD OF YOU"`.
  - `gap_unknown`: no gaps and no progress → `{"–",""}`.
  - `status_out_and_finished`: result 4, 5, 6 or 7 → `out`. 3 → `finished`. Pit status 1 → `pit_lane`, 2 → `pit_box`. Out wins over pit status.
  - `penalties`: 5 s → `"+5s"`. Drive-through 1 → `"DT"`. Both → `"+5s DT"`.
  - `split_name_latin1_and_reversed`: `"Lewis Hamilton"` → {"Lewis","HAMILTON"}. `"Sergio Pérez"` → surname `"PÉREZ"` (bytes C3 89). `"Nico Hülkenberg"` → `"HÜLKENBERG"`. `"Zhou Guanyu"` reversed → {"Guanyu","ZHOU"}. A single word `"Max"` → {"","MAX"}. Empty → {"",""}.
  - `tyre_line_parts`: all known → `"M · 14 LAPS · WEAR 38%"` (wear rounded). Unknown wear → `"M · 14 LAPS"`. 1 lap → `"1 LAP"`. Nothing known → `""`.
- [ ] **Step 2:** Run `tests/run.sh`. Expect a compile failure.
- [ ] **Step 3:** Implement the functions.
  - The gap uses one decimal and the direction from position; it falls back to `total_m` when positions are 0.
  - For the lapped case, laps = `floor(|me.total_m - tm.total_m| / track_length)`. It is used only when that is ≥ 1 and either gap is invalid.
  - Upper-casing: ASCII a–z, plus UTF-8 `C3 A0`–`C3 BE` except `C3 B7` (subtract 0x20 from the second byte). Leave every other byte alone.
- [ ] **Step 4:** Run `tests/run.sh`. Expect all pass.

### Task 3: Pit entry learner, danger zone and warning gate

**Files:** Modify: `native/src/tracker_logic.hpp`, `tests/logic_test.cpp`

**Interfaces:**
- Produces:
```cpp
inline constexpr float kZoneMetres = 1000.0f, kFallbackFraction = 0.85f;
inline constexpr size_t kEntrySamples = 5;
class PitEntryLearner {
public:
    void reset();
    void add(float lap_m);                                   // keeps the last kEntrySamples
    std::optional<float> entry(float track_length_m) const;  // circular medoid, empty with no samples
    size_t samples() const;
};
bool in_danger_zone(float my_lap_m, std::optional<float> entry, float track_length_m);
struct WarningGate {
    bool fired = false;
    // true exactly once per approach: on the first step where every condition holds
    bool step(bool enabled, Status teammate, bool me_on_track, bool in_zone);
};
```

- [ ] **Step 1: Write the failing tests:**
  - `median_plain`: samples 4800, 4810, 4790, 2000 on a 5000 m track → entry 4800.
  - `median_wraps_line`: samples 4990, 10, 5 on a 5000 m track → entry 5 (the medoid around the lap, not 10 or 4990 by plain sort).
  - `learner_keeps_last_five`: add 7 samples; `samples() == 5`; the oldest two are ignored.
  - `zone_before_entry`: entry 4800 on a 5000 m track. `lap_m` 3900 → true. 3700 → false. 4850 → false (past the entry).
  - `zone_wraps_line`: entry 300 on a 5000 m track. `lap_m` 4500 → true. 200 → true. 400 → false.
  - `zone_fallback`: no entry. 4300 of 5000 → true. 4000 → false.
  - `gate_fires_once`: in zone and teammate `pit_box` → true, then false on the next steps. Leave the zone, then re-enter with the teammate still in the box → true again.
  - `gate_ignores_out_teammate`: teammate `out` → never fires.
  - `gate_disabled`: enabled false → false. Me off track (in the lane) → false.
- [ ] **Step 2:** Run `tests/run.sh`. Expect a compile failure.
- [ ] **Step 3:** Implement.
  - **Medoid:** the sample minimising the sum of circular distances `min(|a-b|, L-|a-b|)`; a tie keeps the newer sample.
  - **Zone:** distance ahead `d = fmod(entry - lap_m + L, L)`, in zone when `d <= kZoneMetres`. With no entry, use the fallback.
  - **Gate:** `fired` resets when not in the zone or the teammate isn't in `pit_lane` or `pit_box`.
- [ ] **Step 4:** Run `tests/run.sh`. Expect all pass.

### Task 4: Race tracker state (the per-frame brain)

**Files:** Modify: `native/src/tracker_logic.hpp`, `tests/logic_test.cpp`

**Interfaces:**
- Consumes: everything above.
- Produces:
```cpp
struct SessionView { bool live = false; uint32_t type = 0; uint32_t generation = 0; int32_t player = -1; float track_length_m = 0; };
struct FrameOut {
    bool card = false;                 // a teammate exists in a race session
    std::optional<uint32_t> teammate;
    bool fire_toast = false; Status teammate_status = Status::on_track;
    std::vector<std::string> log;      // lines to log this frame, without the tag
};
class Tracker {
public:
    // now_s: monotonic seconds; cars: every car this frame; enabled: the pit_warning setting
    FrameOut step(double now_s, const SessionView &s, std::span<const CarView> cars, bool enabled);
};
```

- [ ] **Step 1: Write the failing tests:**
  - `not_race_no_card`: type 10 → `card` false, no toast.
  - `retry_after_no_garage`: the first step has no garage bits → no teammate, one log line `teammate: none (no_player_data)`. The same state 0.5 s later → no new log line and no re-pick. 1.0 s after the first → re-pick. Once the bits appear, the teammate is found and the log reads `teammate: vehicle 4 shares pit box 3 with player 0 (pit_box)`.
  - `pit_entry_sample_logged`: a car's `pit_status` going 0→1 adds a learner sample and logs `pit entry sample 4790 m from vehicle 6, entry now 4790 m (1 samples)`.
  - `toast_fires_in_zone`: teammate in box, me at 3900 of 5000 with the entry learned at 4800 → `fire_toast` true once. The log reads `warning on: you at 3900 m, entry 4800 m, zone learned`.
  - `generation_resets_state`: after a generation bump the learner is empty, the teammate is re-picked and the gate is reset (a toast can fire again).
  - `pit_status_change_logged`: teammate 0→2 logs `teammate pit status 0 -> 2, stops 1`.
- [ ] **Step 2:** Run `tests/run.sh`. Expect a compile failure.
- [ ] **Step 3:** Implement `Tracker`.
  - It remembers the previous `pit_status` of every vehicle, the last pick time, the generation and the teammate's previous status.
  - It only picks when there is no teammate yet and `now_s - last_pick >= 1.0`, or the generation changed.
  - It logs a pick result only when it differs from the last one logged.
- [ ] **Step 4:** Run `tests/run.sh`. Expect all pass.

### Task 5: The addon (test build 1: logs and toast)

**Files:**
- Create: `native/src/teammate_tracker.cpp`, `tests/syntax.sh`

**Interfaces:**
- Consumes: `tt::Tracker`, `tt::CarView`, `tt::split_name`, `tt::status_of`, `tt::gap_text`, `tt::tyre_line`.
- Produces: `native/teammate_tracker.dll` (on the PC).

- [ ] **Step 1:** Write `teammate_tracker.cpp`.
  - `SWOFTY_SETTING(bool, pit_warning, true)`.
  - `SWOFTY_ON_LOAD`: log `loaded (live %s, hud %s)` with `live::available()` and `hud::available()`, then `events::on_frame(frame)`.
  - `SWOFTY_ADDON()`.
  - `kVersion = "v0.1.0-tb1"`; every log goes through one helper that adds the tag.
- [ ] **Step 2:** `frame(double, void*)`.
  - Return early when `!live::available()`.
  - Build the `SessionView` from `live::session()`.
  - Build a `CarView` for each vehicle `0..max_cars-1` where `live::car(v)` has a value. Map each field only when its `HAVE_*` bit is set:
    - `pit_box`/`garage` from `HAVE_GARAGE`; `team_id` from `HAVE_IDENTITY` via `car_detail`; gaps from `HAVE_GAP_LEADER` and `!= no_gap`; `position` and `result_status` from `HAVE_CLASS`; `pit_status` from `HAVE_PIT_LANE`; `lap_m`/`total_m` from `HAVE_PROGRESS`; `tyre_letter` from `HAVE_TYRE`; stint laps from `HAVE_TYRE_AGE` (`tyre_stint_laps`); `worst_wear` from the max of `tyre_wear` under `HAVE_TYRE_WEAR`; `grid` from `HAVE_GRID`; penalties from `HAVE_PENALTIES`.
  - Call `tracker.step(now, s, cars, pit_warning)`. Log each line in `out.log`.
  - On `fire_toast`: `hud::toast("TEAMMATE IN PIT LANE", surname + " · IN THE BOX" or " · IN THE PIT LANE", 4)`, and log the toast's `hud::Result`.
- [ ] **Step 3:** Name and state lines.
  - When the teammate is first found or the generation changes, read `live::driver_name(teammate)` once, `split_name(name, false)`, and log `teammate name: <full>`.
  - Every 10 s while `card` is true, log a state line: `state: P<pos> gap <figure> <label> | <tyre_line> | <stops> | <status> | grid P<grid> <penalty> | have garage=%d grid=%d wear=%d age=%d pitlane=%d`.
  - Once per session, log any of those bits that are clear for the player or the teammate.
- [ ] **Step 4:** Write `tests/syntax.sh`. It runs `clang++ -std=c++2b -fsyntax-only -Wall -Wextra` on `teammate_tracker.cpp` against a copy of `packages/sdk/include` without `record.hpp`, plus a `windows.h` stub with `HMODULE`, `FARPROC`, `GetModuleHandleW/A` and `GetProcAddress`. Run it: expect no errors. Run `tests/run.sh`: all pass.

### Task 6: PC build scripts and test build 1 hand-off

**Files:**
- Create: `BUILD_TEST.bat`, `BUILD_RELEASE.bat`, `INSTALL_FIRST.bat`. They are modelled on `C:\F1ModDev\InstantRace\BUILD_TEST.bat` and `BUILD_RELEASE.bat`, read from the PC through the device link.

- [ ] **Step 1:** Ask for access to `C:\F1ModDev`. Stage Instant Race's two `.bat` files and read them. Copy their zig line and include paths exactly.
- [ ] **Step 2:** Write the three scripts.
  - `BUILD_TEST.bat` builds `native\src\teammate_tracker.cpp` into `native\teammate_tracker_test.dll` and copies it to `%LOCALAPPDATA%\Swofty\addons\moorzii.teammate-tracker\native\teammate_tracker.dll`.
  - `INSTALL_FIRST.bat` creates that addon folder and copies `swofty.json`, `README.md`, `LICENSE` and the DLL.
  - `BUILD_RELEASE.bat` builds and installs like `INSTALL_FIRST.bat`.
  - Each echoes the version tag, and pauses on failure with `BUILD FAILED`.
- [ ] **Step 3:** Copy the repo files to `C:\F1ModDev\TeammateTracker\` with `device_commit_files`. Check each file's md5 on the device afterwards.
- [ ] **Step 4:** Tell Brad exactly what to run and test. (`INSTALL_FIRST.bat`, enable Teammate Tracker in the launcher, a 25% Grand Prix race on Steam, pit once, watch the teammate pit), and which lines to send: `[teammate-tracker]` from `swofty\loader.log`. Then read the log and confirm each Review Focus item from the lines.

### Part 2 (separate plan, after Swofty answers)

The card drawing, `icon.png`, the font, and the README and store copy. This needs Swofty's answer on the OSD rule, so it isn't planned here.
