# Teammate Tracker 1.1.0 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a career season head-to-head score, a pace trend and card position presets to Teammate Tracker.

**Architecture:** All new rules are pure, host-tested C++ in a new header `native/src/h2h_logic.hpp` (scoring, store, pace trend, presets) next to `tracker_logic.hpp`. `teammate_tracker.cpp` feeds it from Swofty's career, standings, storage and live data, and `card_draw.hpp` draws the results. Same build and test flow as 1.0.

**Tech Stack:** C++23, zig (x86_64-windows-gnu), Swofty SDK v1.10.44 (career, standings, storage, live, hud, overlay), clang host tests (`tests/run.sh`), SDK syntax check (`tests/syntax.sh`).

**Spec:** `docs/superpowers/specs/2026-11-29-teammate-tracker-1.1-design.md`

## Global Constraints

- Bindings and SDK calls only; guard every registration; check memory before every read.
- Offline single player; no pack-specific code; names from the game.
- Every log line carries the version tag: `v1.1.0-tbN` in test builds, `v1.1.0` in release.
- Head-to-head only with a career loaded (Driver Career or My Team) and a standings season.
- Toast text is plain ASCII (no middle dot). Card text is ASCII; the middle dot and arrows are drawn shapes.
- The card stays races-only. The double-stack warning stays races-only.
- `compat.launcher` stays `>=1.10.54`.
- Commit and push only when Brad asks.

## Review Focus

1. A race restarted or quit mid-way must settle nothing; reloading a finished round must not count twice.
2. A sprint weekend: the sprint result must not stand as the round's race point (replace rule, Task 1).
3. A teammate swap mid-season: a separate score; the returning driver gets the old one back.
4. Lap-time data missing, or a lap with a pit stop or safety car: no trend, never a wrong one.
5. Storage unavailable or a damaged line: the addon keeps working; at most that line is lost.

Each has a test in the owning task.

---

### Task 1: Head-to-head store and scoring

**Files:** Create `native/src/h2h_logic.hpp`; Test `tests/h2h_test.cpp` (added to `tests/run.sh`).

**Interfaces:**
- Produces:
  - `enum class H2hKind { quali, race };`
  - `struct H2hPoint { int season; int round; H2hKind kind; uint32_t teammate_id; int winner; };` (winner: +1 you, -1 teammate, 0 nobody)
  - `std::string h2h_line(const H2hPoint&)` → `"s3 r7 race 412 +1"`; `std::optional<H2hPoint> parse_h2h_line(std::string_view)`
  - `class H2hBook { void load(std::string_view file_text); bool settle(const H2hPoint&); struct Score { int q_me, q_tm, r_me, r_tm; }; Score score(int season, uint32_t teammate_id) const; }`
    `settle` returns true when the point is new or changes the stored winner for (season, round, kind, teammate); a later point for the same key replaces the earlier one (sprint then main race: the main race stands).
  - `int quali_winner(int my_grid, int tm_grid)` (lower slot wins; 0 when either ≤ 0)
  - `int race_winner(uint8_t my_status, int my_pos, uint8_t tm_status, int tm_pos)` (classified = status 3; both classified → better position; one classified → it wins; neither → 0)
  - `std::string h2h_header(const H2hBook::Score&)` → `"H2H  Q 7-3  R 5-5"` (the draw replaces the double space between groups with a drawn dot)
  - `std::string h2h_toast(H2hKind, const H2hBook::Score&, std::string_view surname)` → `"QUALI H2H: YOU 8-3 LECLERC"`

- [ ] Step 1: tests `h2h_line_round_trip`, `h2h_bad_lines_skipped` (garbage, missing fields, winner 2 → nullopt), `h2h_score_counts_per_teammate`, `h2h_settle_once` (same point twice → second returns false, score unchanged), `h2h_later_race_replaces` (round 7 race +1 then race -1 → score R 0-1), `quali_winner_rules`, `race_winner_rules` (both finished 3/5 vs 3/2 → -1; 3 vs 4 → +1; 4 vs 7 → 0), `h2h_header_text`, `h2h_toast_text`.
- [ ] Step 2: run `sh tests/run.sh` — Expected: compile errors (header missing).
- [ ] Step 3: implement in `h2h_logic.hpp`.
- [ ] Step 4: run `sh tests/run.sh` — Expected: all pass.

### Task 2: Settling points from the race

**Files:** Modify `native/src/h2h_logic.hpp`; Test `tests/h2h_test.cpp`.

**Interfaces:**
- Consumes: Task 1 (`quali_winner`, `race_winner`, `H2hKind`); `tt::CarView` (grid, result_status, position, racer).
- Produces: `class H2hWatcher { std::vector<H2hPoint> step(const H2hContext&, const CarView *me, const CarView *tm); void reset(); }` with `struct H2hContext { bool career; int season; int round; uint32_t generation; bool race; uint32_t teammate_id; };`
  - Quali point: the first frame in a race session where both cars have grid > 0. Once per (generation).
  - Race point: the first frame where both cars' result_status is not 2 (running) and at least one is 3 or 4–7. Once per (generation).
  - Nothing when `!career`, `!race`, season < 0 or teammate_id == 0.
  - A new generation (restart) re-arms both; the book's replace rule makes a re-run harmless.

- [ ] Step 1: tests `watch_quali_point_on_grid`, `watch_race_point_at_finish`, `watch_nothing_mid_race` (both running → empty), `watch_nothing_outside_career`, `watch_once_per_generation`, `watch_restart_rearms`.
- [ ] Step 2: run — Expected: FAIL (missing H2hWatcher).
- [ ] Step 3: implement.
- [ ] Step 4: run — Expected: PASS.

### Task 3: Pace trend

**Files:** Modify `native/src/h2h_logic.hpp`, `native/src/tracker_logic.hpp` (CarView gains `uint32_t laps_completed = 0; uint32_t last_lap_ms = 0;`); Test `tests/h2h_test.cpp`.

**Interfaces:**
- Produces:
  - `class PaceTrend { void step(const CarView &me, const CarView &tm, bool safety_car); std::optional<float> per_lap() const; void reset(); }` — per_lap > 0 means the teammate is faster (s/lap). A lap is kept when both cars completed it with last_lap_ms > 0, neither had pit_status ≠ 0 during it, no safety car (full or virtual) during it, and it isn't lap 1. Average of the last 3 kept laps; nullopt with fewer than 3.
  - `std::optional<std::string> trend_label(bool tm_behind, float per_lap)` → nullopt when |per_lap| < 0.1; else `"BEHIND - CLOSING 0.3/LAP"`, `"BEHIND - DROPPING 0.3/LAP"`, `"AHEAD - YOU GAIN 0.3/LAP"`, `"AHEAD - PULLING AWAY 0.3/LAP"` (the draw swaps " - " for a drawn dot).
  - `bool gap_growing(bool tm_behind, float per_lap)` for the drawn triangle.

- [ ] Step 1: tests `trend_needs_three_laps`, `trend_average`, `trend_skips_pit_lap`, `trend_skips_safety_car_lap`, `trend_skips_lap_one`, `trend_no_lap_times`, `trend_label_four_cases`, `trend_label_small_none`.
- [ ] Step 2: run — Expected: FAIL.
- [ ] Step 3: implement.
- [ ] Step 4: run — Expected: PASS.

### Task 4: Position presets

**Files:** Modify `native/src/h2h_logic.hpp`; Test `tests/h2h_test.cpp`.

**Interfaces:**
- Produces: `enum class Preset { editor, beside_tower, bottom_left, right_side, bottom_centre }; Preset parse_preset(std::string_view);` (values `editor`, `beside_tower`, `bottom_left`, `right_side`, `bottom_centre`; unknown → editor)
  `std::optional<Box> preset_rect(Preset, float fb_w, float fb_h, float scale)` — nullopt for editor; else top-left (x, y) = beside_tower (0.185, 0.47), bottom_left (0.02, 0.80), right_side (0.83, 0.40), bottom_centre (0.425, 0.82), size (0.15, 0.09) × scale, all as screen fractions × framebuffer size; the box is clamped inside the screen.

- [ ] Step 1: tests `preset_parse`, `preset_editor_none`, `preset_rects` (1920×1080, scale 1: beside_tower = {355.2, 507.6, 288, 97.2}), `preset_scaled_clamped` (right_side at scale 2 stays on screen).
- [ ] Step 2–4: RED, implement, GREEN.

### Task 5: Drawing

**Files:** Modify `native/src/card_draw.hpp`, `native/src/tracker_logic.hpp` (CardModel gains `std::string h2h; bool trend_up = false; bool has_trend = false;`).

**Interfaces:**
- Consumes: `h2h_header`, `trend_label`, `gap_growing`.
- Produces: `draw_card` unchanged signature. Native: first header cell shows `m.h2h` when set (cells from `native_header_cells` widened: new `native_header_cells(bool has_grid, bool wide_first)` → {0,150,214,300} with grid, {0,190,300} without). Broadcast: header left shows `m.h2h` when set. Gap label replaced by the trend text with a drawn triangle when `has_trend`. Text segments split on the double space / " - " get a drawn 2-unit dot between them.

- [ ] Step 1: test `native_header_cell_edges_wide` (the new cell edges).
- [ ] Step 2–4: RED, implement, GREEN; render both styles with the stub renderer (`/home/claude/preview`) for: career with score, career with trend closing, non-career; check no overlaps at the longest strings ("AHEAD - PULLING AWAY 0.3/LAP", "H2H  Q 12-10  R 11-11").

### Task 6: Game glue

**Files:** Modify `native/src/teammate_tracker.cpp`, `swofty.json`, `README.md`, `tests/syntax.sh` (includes the new header).

- Settings: `SWOFTY_SETTING(bool, head_to_head, true)`, `SWOFTY_SETTING(std::string_view, card_position, "editor")`; manifest options "Head-to-head (career)" toggle and "Card position" choice with the five values and labels "HUD editor", "Beside the timing tower", "Bottom left", "Right side", "Bottom centre".
- Career: `career::state` each second on the frame thread → loaded, mode, key; on a key change load `h2h/<key>.txt` with `storage::read` into a fresh `H2hBook` (log lines loaded / skipped).
- Season: `standings::season()` → season_index, round.
- Teammate id: `CarDetail::driver_id` (identity bit); 0 when missing.
- Each frame in a race: `H2hWatcher::step` → for each point: `book.settle`, then `storage::append` the line, log it, toast `h2h_toast`. Storage failure: log once, keep the score in memory.
- Pace: `PaceTrend::step` with `live::safety_car(session)` ∈ {safety_car, virtual_safety_car}; reset on generation change and teammate change.
- Card: `model.h2h = h2h_header(score)` when career and setting on; trend into the model.
- Paint: `preset_rect(parse_preset(card_position), …, placement.scale)` overrides the box unless the HUD editor is open.
- Log the session type and round at each race start, and every settled point, so the sprint weekend rule can be checked (Review Focus 2).
- Version tag `v1.1.0-tb1`; `swofty.json` 1.1.0.

- [ ] Step 1: `sh tests/syntax.sh` — Expected: `syntax ok (test and release builds)`.
- [ ] Step 2: sync to the PC (tar → `C:\F1ModDev\_to_delete` → extract into `C:\F1ModDev\TeammateTracker` → md5 check).

### Task 7: Brad's game tests

- [ ] A career race weekend (short race): header shows `H2H Q 0-0 R 0-0` at the start, a qualifying toast at the race start, a race toast at the flag; restart once mid-race and check nothing double counts.
- [ ] Pace trend appears after about 4 laps and its direction matches the gap.
- [ ] A Grand Prix race: header says TEAMMATE, no toasts.
- [ ] Each position preset in the launcher; HUD customisation still shows the editor's box.
- [ ] A sprint weekend when one comes up: check the log for the sprint's session type.
- [ ] Then the release checklist (zip, GitHub, Addon Browser, OverTake) when Brad asks.
