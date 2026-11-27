# Teammate Tracker: design

Date: 2026-11-26 · Author: Moorzii (Brad), with Claude · Status: approved 2026-11-26 (drawing route pending Swofty's answer on the OSD rule)

## Intent and the why

Teammate Tracker (`moorzii.teammate-tracker`, working title Teammate Card) is a Swofty Launcher addon for F1 25 (Steam build 1.0.145). During a race it shows a small panel about your teammate: where they are, how far from you, what tyres they're on and whether they're in the pits. It also flashes a "TEAMMATE IN PIT LANE" banner when you're heading for the pit entry while your teammate is already in the pits.

Why: the game's own teammate info is poor. A real forum complaint: "In race request for teammate information rarely says what position they are in." My Team players also complain about "unwanted double stacks" (both cars pitting on the same lap). This is Moorzii's second published addon after Instant Race and goes out on the Swofty Addon Browser and OverTake.

Success: you can glance at your teammate's race at any moment without opening a menu or asking the engineer, and you get a warning in time to stay out when your teammate is already in the box.

## Goals

- An always-on, compact card in races showing the teammate's position, gap to you, grid slot, tyre compound, laps on the set, worst-tyre wear, stops and pit status.
- A separate double-stack warning banner.
- Works in Career, My Team, Grand Prix and Instant Race races, and with season packs installed, with no pack-specific code.
- Placement, size, opacity and on/off handled by the game's own HUD customisation menu.
- Read-only: reads live data and draws an overlay. Nothing else.

## Non-goals (v1)

- Qualifying and practice (no gaps there; a best-lap comparison card is a possible v1.1).
- Predicting the teammate's pit lap. AI strategy is not exposed; the addon only reacts once they're actually in the pits.
- Anything about other drivers (that's TV Timing Tower's job), AI behaviour or strategy, race control, tyre-deg analysis across the field.
- Saving anything between sessions.

## Anti-goals (a failure even if it works)

- Replacing or claiming any stock HUD element, or stopping another HUD addon from composing (Swofty refuses to launch when two addons claim the same element).
- Any hard-coded driver or team names, or any season-pack-specific code, names or release notes.
- Promising or implying "your teammate is about to pit".
- Touching online play, anti-cheat, saves, gameplay or the game's settings files.
- A cluttered panel that fights the game's HUD for attention.

## Constraints

- Native C++ DLL built with zig (`c++ -target x86_64-windows-gnu -std=c++23`), the same toolchain and `.bat` test loop as Instant Race.
- Game access only through the Swofty std library and launcher bindings. No pattern scanning, hard-coded addresses or RVAs. This addon resolves no bindings and registers no mixins itself: everything comes from `swofty/live.hpp`, `swofty/overlay.hpp`, `swofty/hud_slot.hpp` and settings. If it ever does register a mixin, guard it with `api->resolve(name) != 0`; any raw memory read goes through `swofty::mem::readable` first.
- Experimental features `telemetry` (the live state) and `overlay` must be listed in `swofty.json`.
- `compat.launcher` `>=1.10.44` (Brad's current launcher; HUD slots arrived in 1.10.21, the live table with grid/tyre wear/age before that). Upstream is at 1.10.53 and nothing since 1.10.44 changes live data or overlays.
- Upstream notes that the full live API on Steam 1.0.145 is statically proven, but its broad runtime check (their T154) is still pending. So the first test build logs before it draws (see Test plan).
- The overlay does not draw while RivaTuner Statistics Server (MSI Afterburner) is running; the core logs `[overlay] off:`. Mention in the README.
- Must stay clean for the Swofty Addon Browser and OverTake.

## Approaches considered

1. **`hud.slot` + overlay drawing (chosen).** A `hud.slot` record gives the card its own row in the game's HUD customisation menu: the player moves, resizes, sets opacity and switches it off like a stock widget, and the game saves that per session layout. The addon reads the placement with `swofty/hud_slot.hpp` and draws the card itself with `swofty/overlay.hpp`. No stock element is replaced, so it composes with TV Timing Tower and any other HUD addon. Trade-off: our own text and boxes rather than the game's HUD fonts and styling.
2. **A composed `hud.element` in the game's HUD.** It would look fully stock, but it must hang off an existing stock scene, scene targets take no sprites, and it's the path where addons collide over elements. Rejected: too much conflict risk for a panel meant to sit beside everything.
3. **Pure overlay with its own drag-to-move.** Rebuilds what HUD customisation already gives for free, and the placement wouldn't live with the game's own. Rejected.

Brad handed the "how" to Claude; approach 1 is Claude's call.

## Design

### Which car is "your teammate"

The game assigns each car a garage index of `2 × the team's garage slot + the car's seat`, and puts the car in pit box `garage / 2`. Both cars of a team share a pit box. The live state exposes this as `SwoftyLiveCar.pit_box` (bit `SWOFTY_LIVE_HAVE_GARAGE`; `swofty/systems/pitlane.hpp`).

- The player is `live::player()` (session `player`; -1 means none, for example split screen: no card).
- The teammate is the one other racer (`is_racer`, not the safety car) whose `pit_box` equals the player's.
- Exactly one match → that's the teammate. Zero or several → no card, log once why.
- Re-identify when `session.generation` changes, and retry every second until found (pit lane assignment may land after the first live frames).
- Fallback, only if the garage bit is clear for the player: the UDP `team_id` (bit `HAVE_IDENTITY`, needs the game's UDP telemetry output switched on). If neither is available, no card and one log line naming the missing bit.

This uses no team or driver names, so it holds for whatever entrants the game has loaded, season packs included.

The teammate's name comes from `live::driver_name(vehicle)`, the name the game itself shows (read once per generation, not every frame). It is shown as the game gives it, without changing case, so accented names stay intact.

### When the card shows

Drawn only when all of these hold:

- the overlay and live state are available;
- the session is a race (`type` 15 to 17);
- `live::hud_visible(session)` is true (hidden in menus, track intro, grid walk, cutscenes, replays, photo mode, pause);
- the player has the slot switched on in HUD customisation (`Placement.visible`);
- a teammate is identified.

While the HUD editor is open (`Placement.editor_open`), it draws a static preview card with sample text so the player can see what they're placing, whatever the session.

If the player retires and the spectator HUD comes up, the card keeps showing their teammate.

### What the card shows

```
┌ TEAMMATE · Lewis Hamilton ───────┐
│ P6   3.4s behind you   from P9   │
│ M · 14 laps · worst tyre 38%     │
│ 1 stop · IN PIT LANE    +5s pen  │
└──────────────────────────────────┘
```

Line 1, position and gap:
- `P<position>` of the teammate.
- Gap to you = teammate `gap_leader_ms` − your `gap_leader_ms`, shown as `3.4s behind you` / `2.1s ahead of you` (direction from the two positions).
- `–` while either car is in the pit lane or box, or either gap is invalid.
- When one car is a lap or more down, `+1 LAP` / `1 LAP ahead` (from the cars' `total_m` and the track length; the game marks a lapped car's gap invalid).
- `from P<grid>` from `car_detail.grid_position`; left out if the bit is clear.

Line 2, tyres:
- `tyre_letter` (S/M/H/I/W), `tyre_stint_laps` laps since the set was fitted, and the highest of the four `tyre_wear` values as "worst tyre". Any part whose bit is clear is left out.

Line 3, status:
- Stops (`pit_stops`), then one status: `on track`, `IN PIT LANE` (`pit_status` 1), `IN BOX` (`pit_status` 2), `FINISHED` (`result_status` 3), or `OUT` (DNF, DSQ, NC, retired). The card stays up with `OUT` after a retirement.
- A small penalty tag when present: `+Ns pen` from `time_penalty_s`, `DT` or `SG` for an unserved drive-through or stop-go.

Cues, not pop-ups:
- While the teammate is in the pits, the status line is amber.
- For about 5 s after they leave the pit lane, the tyre line is highlighted, so the new compound is noticed.
- When you and your teammate swap positions, the position line flashes once (about 3 s).

### The look: broadcast style

Brad wants it to look like a live F1 TV broadcast graphic. The reference is the 2025 broadcast package: dark navy panels, a team-colour stripe, white bold condensed capitals, a gold gap figure, and slanted accent tabs. This is a style to echo, not artwork to copy.

- **Panels:** near-black navy (`#15151e`) with a darker bottom strip, square corners, and a 6 px team-colour stripe on the left. Use overlay v5 `polygon_concave` for slanted tabs.
- **Type:** ship an open-licence condensed sans, Titillium Web (SIL OFL), loaded with `overlay::load_font` from `fonts/`, with its licence file in the zip. Surname in heavy capitals, first name small and light, labels in small tracked capitals, and the gap figure large in gold (`#ffd12e`). If the core's overlay is older than v5, fall back to the built-in font.
- **Card layout (mockup agreed in chat):**
  - Top row: a white position box (`P6`), a small `TEAMMATE` label, then the first name and SURNAME.
  - Middle row: the gap figure (`+3.4`) with `BEHIND YOU` or `AHEAD`, and `GRID P9` on the right.
  - Bottom strip: a tyre roundel coloured by compound, laps on the set, `WEAR 38%`, stops, and a status chip (green `ON TRACK`, amber `IN PIT LANE` or `IN BOX`, grey `OUT` or `FINISHED`).
- **Name split:** the last word of the game's name is the surname, uppercased (ASCII plus Latin-1). When the UDP identity is available and says the name is reversed (family name first), use that order instead.
- **Team colour:** the UDP `team_colour` when the game sends it. Otherwise the main colour of the team badge texture (`live::team_badge_texture` read through `live::images()`). Otherwise a neutral grey. Never a hard-coded table of team colours.
- **Tyre roundel:** drawn as a coloured ring with the letter: S red, M yellow, H white, I green, W blue. The game's own compound icon (`live::tyre_icon_texture`) may be used instead if it reads reliably. This is a test-build call.
- **Banner:** a slanted red tab, then a navy panel with `TEAMMATE IN PIT LANE` in heavy capitals and an amber underline. The subline names the teammate and `IN PIT LANE` or `IN BOX`. No advice text.
- **Never:** the F1 logo, the official F1 fonts, sponsor marks (TAG Heuer and the like), or any FOM broadcast artwork. Descriptions say "broadcast-style", never "official".
- The colours are fixed design values. HDR conversion is the core's job.

### Rule change: Swofty's OSD rule (added 2026-11-26)

Swofty's new Addon Browser rules say in-game overlays should use the OSD system: their HUD element system, drawn by the game's own HUD. Brad has asked Swofty whether a `hud.slot` drawn with the overlay counts.

- **The warning becomes a native race HUD notification**, either way: `swofty::hud::toast("TEAMMATE IN PIT LANE", "<name> · in the box", 4)`, shown once each time you enter the danger zone while the teammate is in the pits. This replaces the separate `pit_warning` slot and banner described below.
- **The card's drawing route waits for the answer.** If yes, the card is drawn as above. If no, it becomes a `hud.element` dial record with `stock: keep`, with f1_25, f1_26 and f2 variants, values written as leaves through `swofty/hud_leaves.hpp`, PNG panel sprites and the game's OSD fonts. The card logic, logging and test build 1 are the same either way.
- **Other new rules:** bindings only (this addon hooks nothing), reasonably tested (see the test plan), an icon, and a unique id.
- **Name:** Teammate Tracker, `moorzii.teammate-tracker`. Addon Browser description: "See where your teammate is in every race: position, gap to you, tyres and pit stops, in a broadcast-style panel. It also warns you when they're in the pits, so you don't double stack."

### The double-stack banner (superseded by the toast above; zone logic still applies)

A separate banner, `TEAMMATE IN PIT LANE`, larger than the card and in its own HUD slot so it can be placed apart from the card.

It shows while all of these hold:
- the "Double-stack warning" setting is on;
- the teammate's `pit_status` is 1 or 2;
- you are running and on track (`pit_status` 0);
- you are inside the danger zone before the pit entry.

The game doesn't expose where the pit entry is, so the addon learns it during the race:
- Every time any racer's `pit_status` goes from 0 to 1, record that car's `lap_m`. The pit entry is the median of the samples so far this session (keep the last 5).
- The danger zone is the 1000 m of track before the learned entry, measured forwards from your `lap_m` and wrapping at the line.
- Until any car has pitted this session, the zone is the last 15% of the lap.

It clears when the teammate leaves the pit lane, when you pass the entry (you are past the zone), or when you enter the pit lane yourself.

The banner never says the teammate is about to pit.

### Placement and HUD customisation

Two `hud.slot` records in `hud/slots.json`:

| id | editor name | default rect `[x, y, w, h]` | anchor |
|---|---|---|---|
| `card` | Teammate Tracker | `[0.76, 0.30, 0.22, 0.10]` | `right` |
| `pit_warning` | Teammate Pit Warning | `[0.35, 0.16, 0.30, 0.06]` | `top` |

The defaults are a starting guess, tuned in the first in-game test. The game keeps one placement per session layout (race, qualifying, practice, Time Trial, elimination). In v1 only the race layout draws anything outside the editor.

The card scales with the slot: font size follows the box height, and the player's opacity multiplies every colour's alpha.

### Settings

One option in `swofty.json`, shown on the launcher's Addons page and in the game's ADDON SETTINGS:

| id | type | label | default |
|---|---|---|---|
| `pit_warning` | toggle | Double-stack warning | on |

Nothing else is saved. Placement belongs to the game's HUD customisation; the pit entry is relearned each race.

### Logging

Every line is tagged `[teammate-tracker] v<version>-<test tag>` so a log shows which build ran. Log once per session or on change, never per frame:

- loaded, with the live and overlay availability and the HUD slot read result;
- the live groups/bits missing for the player or teammate (garage, grid, tyre wear, tyre age, pit lane);
- teammate found: both vehicle ids, the shared pit box, the method (pit box or UDP team id) and the teammate's name; or why none was found;
- each teammate pit status change, and each pit-entry sample with the current learned entry;
- each banner on and off, with your `lap_m`, the entry and the zone in use.

Test builds also log a compact state line every 10 s (position, gap, tyre, wear, stops, status) to check the card against the game's own screens.

### Threading

Live calls copy the core's per-frame snapshot and work on any thread; `hud_slot::get` is a guarded memory read on the paint thread. Identification, the name read and the pit-entry learning run in `on_frame` (flow thread). Paint reads a small, already-formatted view model handed over without blocking (for example a mutex held only for the copy, or a double buffer). Paint does no lookups and no allocation-heavy work.

### Files and repo

- New GitHub repo `Moorzii/F1-25-Teammate-Tracker`, `next` and `main` branches as with Instant Race. Brad creates the repo; commits and pushes only when Brad asks; never force-push.
- Layout: `swofty.json`, `README.md`, `ROADMAP.md`, `LICENSE` (MIT), `icon.png`, `hud/slots.json`, `native/src/teammate_tracker.cpp`, plus pure logic (gap text, teammate pick, pit-entry learner, banner zone) in a small header that compiles without Windows headers so it can be unit-tested in the cloud.
- `swofty.json`: `kind: ["native"]`, `compat: { "game": "f1_25", "launcher": ">=1.10.44" }`, `requires swofty.core`, `experimental_features: ["telemetry", "overlay"]`, `operations: { "hud": ["hud/slots.json"], "native": [{ "dll": "native/teammate_tracker.dll" }] }`, the `pit_warning` option, `category: "utility"`.
- PC folder `C:\F1ModDev\TeammateTracker` with `BUILD_TEST.bat` and `BUILD_RELEASE.bat` copied from Instant Race's pattern and pointed at this addon. Installed to `%LOCALAPPDATA%\Swofty\addons\moorzii.teammate-tracker\`. Because the slots file is a HUD operation, the release install copies `hud/slots.json` too, and the launcher rebuilds the profile when the addon is enabled.

### Test plan

In the cloud:
- Unit-test the pure logic with clang and `swofty/fake_live.hpp`: teammate pick (normal pair, solo team, three cars on a box, garage bit missing, UDP fallback), gap text (ahead, behind, pits, lapped, leader), pit-entry learner (median, wrap at the line), banner zone (before entry, past entry, no samples yet).

On Brad's PC, by `.bat`:
1. **Logging build:** no drawing. A short Grand Prix race. Confirm from `loader.log` that the teammate is found by pit box, every bit the card needs is set, and the 10 s state lines match the game's own timing screens and pit status.
2. **Drawing build:** card and banner. Place both in HUD customisation, check the preview, race, pit and watch the banner while the teammate stops. Check it hides in replays, pause and the results.
3. **Coverage:** one race each in Career, My Team, Instant Race, and one with extra car seasons installed; one with TV Timing Tower enabled to confirm both compose.

Release follows the Instant Race checklist: version bump in `swofty.json` and log strings, README changelog, `BUILD_RELEASE.bat`, zip (`README.md`, `swofty.json`, `LICENSE`, `icon.png`, `hud/slots.json`, `fonts/` with the font and its OFL licence, `native/teammate_tracker.dll`), release notes, descriptions for OverTake and the Addon Browser with neutral wording ("works with any extra car seasons you have installed"). Preview images under 5 MB.

## Calls made by Claude (check these)

- **EA App copy:** tested and supported on Steam only. On EA, the card works without whatever the core doesn't read there: no name in the header without driver names, and no card plus one log line without garage data. The README says it's tested on Steam.
- **Swofty multiplayer (shared sessions):** no special handling. The addon only reads data and draws, and touches nothing online. It isn't tested or advertised for multiplayer; the README says offline races.
- **Names outside the built-in font** (beyond Latin-1) draw as `?`. Accepted for v1; no font file ships.
- **Pit-entry median** is taken around the lap (circular), so a pit entry close to the start/finish line doesn't break the median.
- **First test install** is a full install (`swofty.json`, `hud/slots.json`, DLL), then the addon is enabled in the launcher so it rebuilds the profile. Later test builds only swap the DLL, as with Instant Race.
- **Spec location:** this file lives in the new repo's `docs/superpowers/specs/`. It is not committed until Brad asks.

## What's left to the builder

- Exact colours, padding, font sizes and the default slot rects (tune in test 2).
- The amber, highlight and flash timings within the ranges above.
- The 1000 m zone and 15% fallback, as named constants that are easy to tune after testing.
- How the view model is handed to the paint thread.
- Code structure and test fixtures.

## Part 2 update (2026-11-26, after test races 1 and 2)

- **Test results:** test race 2 showed the double-stack warning working: it fired once at 4579 m with the pit entry learned at 5574 m, then cleared. Part 1 is done.
- **Drawing route confirmed by precedent:** Swofty's own Race Engineer Popup (`swofty.race-engineer-popup`) is a `hud.slot` ("Team Radio" row in the HUD editor) drawn with the overlay, using font and logo atlases built from the player's own game files. The card follows the same route; Brad's question to Swofty stands, as a check before publishing.
- **Font:** the game's own broadcast font, read at runtime with `swofty/game_assets.hpp` (`eaid://ui_package/art/fonts/formula1-tv-600_bold_web.font` and its siblings) and loaded with `overlay::load_font_memory`. Nothing ships in the zip. If it doesn't load, use the overlay's built-in font. This replaces Titillium Web.
- **Team badge and colour:** the badge comes from `live::team_badge_texture` via `live::images()`, loaded with `overlay::load_image_rgba`. The stripe colour is the UDP `team_colour` when present, otherwise the badge's dominant colour, otherwise neutral grey.
- **Project Halo:** many players run Halo, which draws its own broadcast cards (for example your pit stop card). Ours must read as clearly separate: a `TEAMMATE` header tab, and a default slot on the right side, not top centre.
- **Faster testing:** test builds (`TT_TEST_BUILD`) also run in practice and qualifying, and F9 forces a fake "teammate in pit lane" moment: the toast plus the card's pit state for 10 s. The HUD editor preview shows the card with sample values. Release builds stay race-only, with no hotkey.
- **One slot:** the card's `hud.slot` only. The warning is the game's toast, so the second `pit_warning` slot is dropped.
