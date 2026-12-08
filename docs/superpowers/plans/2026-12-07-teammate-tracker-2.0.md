# Teammate Tracker 2.0 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the always-on web-style card with a pop-up card drawn in the grammar of F1 25's own HUD (Native) or F1 Broadcast Overlay's one-driver card (Broadcast), so Swofty relists the addon.

**Architecture:** Pure logic (when the card shows and with which tag, what each style says, layout geometry, wipe timing) goes in a new header `native/src/popup_logic.hpp`, tested on the host with clang. Drawing stays in `native/src/card_draw.hpp`, rewritten for the new layouts and checked by the SDK syntax check plus stub-renderer previews. `teammate_tracker.cpp` wires triggers, settings and fonts.

**Tech Stack:** C++23, zig on Brad's PC, clang host tests (`tests/run.sh`), SDK syntax check (`tests/syntax.sh`, working copy only), stub renderer in `/home/claude/preview`.

**Spec:** `docs/superpowers/specs/2026-12-07-teammate-tracker-2.0-design.md`

## Global Constraints

- Hook the game only through Swofty bindings; guard every registration; check memory before reads. No new game reads are needed.
- Fonts come from the player's install only: `eaid://ui_package/art/fonts/formula1-tv-600_bold_web.font` (bold, id `tt_font`) and `eaid://ui_package/art/fonts/formula1_cyrgrk-display-reg-web.font` (regular, id `tt_reg`). Never the overlay's fonts or images. Missing font: the built-in font draws.
- No hard-coded driver or team names; names and logos from what the game has loaded.
- Log tag `v2.0.0-tb1` in test builds, `v2.0.0` in release.
- Show time per trigger: 8.0 s. Wipe in 0.25 s, out 0.20 s.
- Tag priority (high to low): double stack, battle (passed you / you passed / closing), pit lane, tyres (radio or key), teammate.
- Offline single player only; Steam build 1.0.145.

## Review Focus

1. A trigger arriving while a higher-priority tag shows must not replace it; once that ends, the card ends too (no queue).
2. Teammate in the pit lane for longer than 8 s: the IN PIT LANE card stays up for the whole stop (as 1.x did), then the rejoin moment follows.
3. Always mode: the card never wipes out; tags still swap for their 8 s.
4. Session change or teammate change mid-pop-up: the card resets, no stale tag carries into the next session.
5. Missing Display Regular font (other game builds): everything still draws in the bold or built-in font without overlap.

---

### Task 1: Pop-up state

**Files:**
- Create: `native/src/popup_logic.hpp` (namespace `tt`, includes `tracker_logic.hpp`)
- Test: `tests/popup_tests.inc`, included from `tests/logic_test.cpp` after `h2h_tests.inc`

**Interfaces:**
- Produces:
  - `enum class Tag { teammate, tyres, pit_lane, closing, passed_you, you_passed, double_stack };`
  - `int tag_rank(Tag)` (teammate 0, tyres 1, pit_lane 2, closing/passed_you/you_passed 3, double_stack 4)
  - `inline constexpr double kShowSeconds = 8.0, kWipeIn = 0.25, kWipeOut = 0.20;`
  - `struct CardShow { void fire(Tag, double now); void hold(Tag, bool on, double now); struct Out { bool on; Tag tag; float reveal; }; Out step(double now, bool always); void reset(); }`
    - `fire`: shows `tag` until `now + kShowSeconds` unless a higher-ranked tag is still showing.
    - `hold(tag, on, now)`: while `on`, the tag shows regardless of time (pit lane); when it goes off, the card stays `kShowSeconds` more with `Tag::teammate` (the rejoin moment).
    - `step`: `reveal` 0..1 from the wipe (0 hidden, 1 fully in), `on` false when fully out. In always mode `on` is always true and `reveal` 1, tag `teammate` when nothing fired.

- [ ] **Step 1: Write the failing tests** in `tests/popup_tests.inc`:
  - `popup_fire_shows_for_eight_seconds`: fire(tyres, 10) → step(10.3).on && tag==tyres && reveal==1; step(17.9).on; step(18.21).on == false.
  - `popup_wipes_in_and_out`: fire at 0 → step(0.125).reveal ≈ 0.5; step(7.9).reveal ≈ 0.5 (out starts at 7.8); step(8.0).on false.
  - `popup_higher_rank_not_replaced`: fire(double_stack,0), fire(tyres,1) → tag double_stack; at 8.1 off.
  - `popup_higher_rank_replaces`: fire(tyres,0), fire(passed_you,1) → tag passed_you, still on at 8.9.
  - `popup_pit_hold_then_rejoin`: hold(pit_lane,true,0); step(30).tag pit_lane; hold(pit_lane,false,30); step(31).tag teammate; step(38.21).on false.
  - `popup_always_mode`: step(5,true) → on, reveal 1, tag teammate; fire(tyres,5); step(6,true).tag tyres; step(20,true).tag teammate.
  - `popup_reset_clears`: fire(passed_you,0); reset(); step(1).on false.
- [ ] **Step 2: Run** `bash tests/run.sh` → FAIL (popup_logic.hpp missing).
- [ ] **Step 3: Implement** `popup_logic.hpp` as above.
- [ ] **Step 4: Run** `bash tests/run.sh` → all pass.

### Task 2: What each style says

**Files:**
- Modify: `native/src/tracker_logic.hpp` (`CardModel`: add `int tyre_laps = -1, wear_pct = -1, stop_count = 0;` set in `build_card` from the data that already fills `laps`, `wear`, `stops`)
- Modify: `native/src/popup_logic.hpp`
- Test: `tests/popup_tests.inc`

**Interfaces:**
- Consumes: `Tag`, `CardModel`, `Status`/`ChipKind` as today.
- Produces:
  - `struct TagLook { std::string text; uint32_t rgba; uint32_t ink; };` and `TagLook tag_look(Tag)`: TEAMMATE yellow `0xFFC800FF`, TYRES yellow, IN PIT LANE yellow `0xFAD200FF` ink black, CLOSING yellow, PASSED YOU red `0xE11E28FF` ink white, YOU PASSED green `0x2EB84AFF` ink white, DOUBLE STACK red.
  - `struct Cell { std::string label, value; uint32_t rgba; };` and `std::vector<Cell> bc_cells(const CardModel&, Tag, int me_pos)`:
    - teammate/closing: `GAP:` gap figure (green `0x3CD25AFF` when the teammate is losing ground to you per `trend_up`... use `gap_colour(m)` below), `TYRE:` letter in compound colour, `LAPS:` tyre_laps (omitted when < 0).
    - tyres: compound word (SOFT/MEDIUM/HARD/INTER/WET, else the letter) as label and `N LAPS` value; `WEAR:` `N%` (omitted when < 0).
    - pit_lane: `STOP:` stop_count (+1 while in the lane), `ON:` compound word in its colour.
    - passed_you / you_passed: `GAP:` gap figure, `NOW:` `P<teammate position>`.
    - double_stack: `TEAMMATE:` `IN THE BOX`.
  - `struct NativeHead { bool band; std::string text, sub; uint32_t rgba, ink; };` and `NativeHead native_head(const CardModel&, Tag)`: teammate → plain "TEAMMATE", sub = `m.h2h` (header text, may be empty); tyres → plain "TYRES", sub "11 LAPS · WEAR 23%" (parts omitted when unknown); other tags → band with `tag_look`.
  - `std::string native_gap_cell(const CardModel&, Tag)`: "PIT" for pit_lane, else `m.gap_figure`.
- [ ] **Step 1: Failing tests**: `bc_cells_teammate` (three cells, labels GAP:/TYRE:/LAPS:), `bc_cells_tyres_without_wear` (wear -1 → one cell), `bc_cells_pit_counts_this_stop`, `native_head_band_for_events` (passed_you → band, text "PASSED YOU", ink white), `native_head_tyres_sub` ("11 LAPS · WEAR 23%"), `native_gap_cell_pit`.
- [ ] **Step 2: Run** → FAIL. **Step 3: Implement.** **Step 4: Run** → pass.

### Task 3: Layout and wipe geometry

**Files:** `native/src/popup_logic.hpp`, `tests/popup_tests.inc`

**Interfaces:**
- Produces:
  - Design sizes: `kNatW = 453, kNatHead = 36, kNatBand = 50, kNatRow = 38, kNatGapCell = 151`; `kBcW = 470, kBcH = 62`.
  - `struct Frame { float x, y, s; float X(float) const; float Y(float) const; };`
  - `Frame fit_frame(float x, float y, float w, float h, float dw, float dh)`: uniform scale into the slot box, anchored top-left (cards grow down from the slot, they don't centre).
  - `float native_height(bool band)` = (band ? 50 : 36) + 38.
- [ ] Tests: `fit_frame_scales_to_width`, `fit_frame_keeps_aspect`, `native_height_band`. Run red, implement, run green.

### Task 4: Drawing

**Files:** Modify `native/src/card_draw.hpp` (replace `draw_native`, `draw_broadcast`, `recap_native`, `recap_broadcast`, `draw_card`; keep `tyre`, `badge`, `style`, `text_w`, `fit`, `triangle`). `DrawRes` gains `std::string_view reg_font;`.

**Interfaces:**
- Consumes: Tasks 1-3.
- Produces: `void draw_card(ov::Paint*, float x, float y, float w, float h, const CardModel&, const DrawRes&, Tag, float reveal, float opacity)`.
- Native: header full width (plain: `#121620`, text regular 21 white, sub regular 19 grey `#A5ACBA` right-aligned; band: colour, bold 27 ink centred), row `#19212E` with position (regular 20 `#CDD2DA`), 3-unit team bar, badge, surname (regular 21 white), gap cell `#415465` with tyre roundel and gap (regular 21). Panels at alpha 0xF0.
- Broadcast: panel `#1C1D24F0`, 1-unit outline `#3E404C`, faint stripes on the right half (alpha 0x09, every 26 units, 10 wide), position bold 30 white, first name regular 12, surname bold 24 team colour (`name_colour`), third line: badge + header text (h2h/points) in regular 10, tag label bold 11 in `tag_look` colour centred over the cells, cells label regular 10 white and value bold 17.
- Wipe: `push_clip` to the card's left `reveal` fraction when the core has clip (else opacity × reveal).
- Recap: Native = band "RACE RECAP" (grey `#2A3140`) + two rows (you / teammate: finish, best lap); Broadcast = Race Story panel with tag "RACE RECAP", cells `YOU:` finish, `TEAMMATE:` finish, plus score on the third line.
- [ ] **Step 1:** Update the preview stub (`/home/claude/preview/stub`) for `push_clip`/`pop_clip` and `reg_font`; write `preview/gen2.cpp` rendering each tag in both styles plus the recap to PNGs.
- [ ] **Step 2:** Implement; `bash tests/syntax.sh` → ok; render previews and compare with `N2_states.png` / `B2_states.png`.

### Task 5: Wiring, settings, release bits

**Files:** `native/src/teammate_tracker.cpp`, `swofty.json`, `README.md`, `ROADMAP.md`

- `card_mode`: values `popup` (default) / `always`; `radio` reads as `popup`.
- New `show_key` choice: `off` (default) / `f5` / `f6` / `f8` → VK 0x74/0x75/0x77; key press in `paint` sets an atomic, the frame thread fires `Tag::tyres`.
- Radio answer → `fire(tyres)`; teammate pit lane (chip amber) → `hold(pit_lane, ...)`; battle alert → `fire(passed_you | you_passed | closing)`; double-stack warning (`out.fire_toast`) → `fire(double_stack)`. Game toasts for battle and warning only when the card slot is hidden (atomic set in `paint`).
- Reset `CardShow` where the teammate or session changes (where `g.popup = {}` is today); delete `CardPopup`.
- Load `tt_reg`; remove `probe_fonts`; version strings to `v2.0.0-tb1` / `v2.0.0`.
- Default slot rect in `hud/slots.json`: native under a 5-row tower `[0.026, 0.345, 0.236, 0.082]`.
- [ ] Run `bash tests/run.sh` and `bash tests/syntax.sh` → pass. Ship the test build to the PC, md5 check.

### Task 6: Final review

- [ ] Whole-branch review against the spec and the Review Focus list; fix Critical/Important with a failing test first.
