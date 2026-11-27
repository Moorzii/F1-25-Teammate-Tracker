# Teammate Tracker Implementation Plan (part 2: the card)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Draw the broadcast-style teammate card in its own HUD customisation slot, with faster test aids.

**Architecture:**
- The pure logic stays in `native/src/tracker_logic.hpp` and is unit-tested on the host: the card model, card effects, colour helpers and layout.
- `native/src/card_draw.hpp` turns a `CardModel` plus a layout into overlay calls. It is not host-tested (it needs `swofty/overlay.hpp`) but is syntax-checked.
- `teammate_tracker.cpp` owns the slot, the assets thread (the game font and the team badge), the paint callback and the F9 test key.

**Tech Stack:** as in part 1, plus `swofty/overlay.hpp` (v2 text styles, v4 images from memory, v5 fonts), `swofty/hud_slot.hpp` and `swofty/game_assets.hpp`.

**Spec:** `docs/superpowers/specs/2026-11-26-teammate-tracker-design.md` (the "Part 2 update" section takes precedence over the earlier look section where they differ).

## Global Constraints

- Part 1's constraints still apply.
- `experimental_features: ["telemetry", "overlay"]`, `operations.hud: ["hud/slots.json"]`.
- One slot, id `card`, editor name `Teammate Tracker`, default rect `[0.76, 0.30, 0.22, 0.10]`, anchor `right`.
- Card design space 300 x 112 units, scaled uniformly into the slot box.
- Colours: panel `0x15151EE6`, strip `0x22222CE6`, gold `0xFFD12EFF`, label grey `0xB8B8C4FF`, chip green `0x2F8F4EFF`, chip amber `0xF29D0CFF`, chip grey `0x5A5A66FF`, neutral stripe `0x8A8A96FF`. Tyres: S `0xE10600FF`, M `0xFFD12EFF`, H `0xF0F0F0FF`, I `0x43B02AFF`, W `0x0067ADFF`.
- No game files ship; the font and badge are read at runtime from the player's install.
- Test builds only: practice and qualifying count, and F9 forces a 10 s fake teammate pit moment.

## Review Focus

1. **The slot is off, or the HUD is hidden:** draw nothing (`card_visible` test).
2. **The editor is open with no session:** draw the sample card (`sample_card_fields` test).
3. **A teammate swap within a race** (a re-pick): the effects reset, with no stale flash (`fx_reset_on_new_teammate` test).
4. **A tiny or very wide slot box:** the layout keeps its aspect and stays inside the box (`layout_fits_box` test).
5. **A badge that is all transparent or grey:** no colour, so the neutral stripe is used (`dominant_colour_none` test).

---

### Task 1: Card model and effects (pure)

**Files:** `native/src/tracker_logic.hpp`, `tests/logic_test.cpp`

**Interfaces (produces):**
```cpp
enum class ChipKind { green, amber, grey };
struct CardModel {
    std::string pos, first, surname, gap_figure, gap_label, grid, laps, wear, stops, status, penalty;
    char tyre = 0; ChipKind chip = ChipKind::green;
    bool flash_position = false, highlight_tyres = false;
};
struct CardFx { std::optional<uint32_t> teammate; int order = 0; double flash_until = 0, tyres_until = 0; Status last = Status::on_track; };
CardModel build_card(const CarView &me, const CarView &tm, float track_length_m, const NameParts &name, double now_s, CardFx &fx);
CardModel sample_card();
```

- [ ] Tests:
  - `card_fields`: P6 / grid 9 / M 14 laps wear 37.6 / 1 stop / on track gives `pos=="P6"`, `grid=="GRID P9"`, `laps=="14 LAPS"`, `wear=="WEAR 38%"`, `stops=="1 STOP"`, `status=="ON TRACK"`, chip green, gap figure `"+3.4"` and label `"BEHIND YOU"`. With grid unknown, `grid==""`.
  - `card_pit_and_out`: pit box gives `status=="IN BOX"` and amber. Out gives `"OUT"` and grey. Finished gives grey.
  - `fx_swap_flash`: the teammate goes from behind to ahead → `flash_position` for 3 s, then off.
  - `fx_tyres_after_stop`: status pit → on track → `highlight_tyres` for 5 s.
  - `fx_reset_on_new_teammate`: a different vehicle id resets `fx`, with no flash on the first frame.
  - `sample_card_fields`: `surname=="DRIVER"`, `pos=="P6"`, `status=="ON TRACK"`.
- [ ] RED, then implement, then GREEN.

### Task 2: Test-build sessions (pure)

- [ ] `SessionView::any_session` (bool, default false). The Tracker accepts types 1 to 17 when it is set.
- [ ] Tests:
  - `practice_counts_in_test_builds`: type 3 with `any_session` gives a card.
  - Type 3 without it gives no card.
- [ ] RED, then GREEN.

### Task 3: Colours and layout (pure)

**Interfaces:**
```cpp
uint32_t tyre_colour(char letter);                // 0x8A8A96FF for unknown
uint32_t with_opacity(uint32_t rgba, float opacity);
std::optional<uint32_t> dominant_colour(const uint8_t *rgba, uint32_t w, uint32_t h); // RRGGBBFF
struct Box { float x, y, w, h; };
struct CardLayout { float s; Box panel, stripe, tab, pos, name, gap, grid, strip, tyre, badge; };
CardLayout layout_card(float x, float y, float w, float h);
bool card_visible(bool slot_visible, bool editor_open, bool hud_visible, bool have_card);
```

- [ ] Tests:
  - `tyre_colours`: the five letters and unknown.
  - `opacity_scales_alpha`: `with_opacity(0xFFFFFF80, 0.5)` is `0xFFFFFF40`.
  - `dominant_colour_red`: a mostly red badge with a white rim gives a red-ish result (r > 180, g < 80).
  - `dominant_colour_none`: all transparent, or all grey, gives nullopt.
  - `layout_fits_box`: the box 300x112 gives s 1. The box 600x112 gives s 1, with the panel inside the box and centred on the right edge. The box 30x11.2 gives s 0.1.
  - `card_visible`: the slot off gives false. The editor open gives true. The HUD hidden gives false. No card gives false.
- [ ] RED, then implement, then GREEN.
- **Design-space rects** (x, y, w, h):
  - panel (0, 14, 300, 98); stripe (0, 14, 6, 98); tab (0, 0, 92, 16)
  - pos (14, 24, 44, 30); badge (66, 26, 24, 24); name (98, 22, 196, 34)
  - gap (14, 58, 180, 26); grid (196, 58, 96, 26); strip (6, 86, 294, 26)
  - tyre roundel centre (24, 99), radius 9

### Task 4: Drawing and the addon

**Files:**
- Create: `native/src/card_draw.hpp`, `hud/slots.json`
- Modify: `native/src/teammate_tracker.cpp`, `swofty.json`, `INSTALL_FIRST.bat`, `BUILD_RELEASE.bat`, `README.md`, `ROADMAP.md`

- [ ] `card_draw.hpp`: `void draw_card(Paint*, const CardLayout&, const CardModel&, const DrawRes&, float opacity, double now_s)`, where `DrawRes { std::string_view font; bool badge; uint32_t team_colour; }`.
  - Draw the panel, team stripe, `TEAMMATE` tab with its slanted end (`polygon_concave`), white position box (flashing gold while `flash_position`), the badge image `tt_badge`, the first name small and the surname heavy, the gold gap figure with its label, the grid, the bottom strip with the tyre roundel and laps/wear/stops (gold while `highlight_tyres`), and the status chip, right aligned.
- [ ] `teammate_tracker.cpp`:
  - The paint callback draws the card when `card_visible(...)`, or the sample card in the editor.
  - It hands frame data to paint under a mutex (the model is copied).
  - The assets thread:
    - Load the game font from the first URI that `load_font_memory` accepts: `formula1-tv-600_bold_web.font`, then `formula1-tv-400_regular_web.font`. Log each result.
    - Load the badge again on a new teammate: `live::team_badge_texture`, then `live::images()->image`, then `load_image_rgba("tt_badge")`, plus `dominant_colour`.
  - F9 (test builds): read it from `overlay::input(paint).key_pressed(VK_F9)`, flip an atomic, and have the frame thread force a 10 s fake teammate pit state and the toast.
  - `any_session` is on in test builds.
- [ ] `hud/slots.json` per Global Constraints.
- [ ] `swofty.json`: add `overlay` and `operations.hud`.
- [ ] The `.bat` files copy `hud\slots.json`.
- [ ] Run `tests/syntax.sh` (both flavours): ok. Run `tests/run.sh`: all pass.

### Task 5: PC sync and hand-off

- [ ] Pack the files and extract them to `C:\F1ModDev\TeammateTracker`; check the md5s.
- [ ] Brad runs `INSTALL_FIRST.bat` again (the new hud file and manifest), and turns the addon off and on in the launcher so the profile rebuilds.
- [ ] Brad checks: the HUD customisation preview, then a practice session with F9.
- [ ] Read the logs and confirm.
