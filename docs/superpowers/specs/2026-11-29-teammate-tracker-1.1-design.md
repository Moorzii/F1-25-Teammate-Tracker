# Teammate Tracker 1.1.0 design: head-to-head, pace trend, position presets

## Why

1.0.x shows where your teammate is right now. 1.1.0 adds the two things a career player keeps asking about their teammate: "am I beating him this season?" and "is he catching me?". Position presets make the card quick to place without going into HUD customisation.

## Goals

- **Season head-to-head (career only):** a qualifying and race score against your current teammate, kept per career and per season, shown in the card's header and announced with a toast when a point is settled.
- **Pace trend:** whether your teammate is catching you or dropping back, in seconds a lap over the last 3 clean laps, shown in the gap label.
- **Position presets:** a launcher setting that puts the card in one of a few good spots.

## Non-goals

- No head-to-head outside Driver Career and My Team (Grand Prix, Instant Race and the rest show TEAMMATE as now).
- No sprint qualifying or sprint race points.
- No history screen, charts or per-round breakdown: just the running score.
- The card stays races-only. Nothing new is shown in practice or qualifying.

## Anti-goals

- A score that counts a session twice (restart, flashback, revisiting results) or counts a session that wasn't finished.
- A score that carries across careers or seasons.
- Anything that changes AI behaviour, strategy or results (other addons own those).
- A preset that silently fights the HUD editor: Custom (HUD editor) stays the default.

## Constraints

Every rule from the 1.0 design still holds: bindings and SDK calls only, every call guarded, memory checked before reads, offline single player, no pack-specific code, names from the game, version tag in every log line, BUILD_TEST/BUILD_RELEASE flow, commit and push only when Brad asks. Launcher floor stays at 1.10.54 (career state and standings shipped in 1.10.0 and 1.10.36). The game's font is plain ASCII: arrows and dots are drawn as shapes, never typed.

## Approaches considered

- **Qualifying point from the starting grid (chosen).** When the main race starts, whoever lines up ahead takes the qualifying point. Works for every qualifying format and for skipped or simulated qualifying, and the addon never needs to run in qualifying. Cost: a grid penalty can swap the point.
- **Qualifying point from the qualifying sessions.** The true pre-penalty order, but it needs following Q1 to Q3 and gets nothing when qualifying is skipped. Rejected: more work, less reliable.
- **Race point from the career standings (points per round).** Rejected: both drivers on 0 points can't be told apart, and it says nothing about qualifying. The standings are used only for the season and round.

Brad picked career-only scoring, the grid approach, and asked me to choose the presets.

## Head-to-head

**Where it counts:** only while a career is loaded (`career::state`, Driver Career or My Team) and the standings give a season (`standings::season`: year, season index, round). Keyed by the career key (`SwoftyCareerState::key`, e.g. `dc-00090000`), the season index and the teammate's identity.

**Who the teammate is:** the driver id the game uses for the teammate's car (from live identity data), with the name stored alongside for the toast. A different driver in the seat starts a separate score; a driver who comes back gets their old score back.

**Qualifying point:** at the main race's start (the first time both cars have a grid slot in a race session of a round), the lower grid slot wins. Settled once per round.

**Race point:** at the end of the main race, from the final classification. The classified car that finished ahead wins. One classified and one not (DNF, DSQ): the classified one wins. Neither classified: no point. Settled once per round.

**Main race only:** a weekend's sprint race doesn't count. The design treats the last race session of a round as the main race. How to tell sprint from main race (session type 15 vs 16/17 in sprint weekends, or the round's session list) is a builder check against the live data. Log it on the first sprint weekend tested.

**Counted once:** a settled point is stored with (career key, season index, round, kind). A restart, a flashback or reloading the round can't count it again. A race abandoned before the end (quit to menu, restart) settles nothing.

**Storage:** one small text file per career in the addon's storage folder (`h2h/<career key>.txt`), one line per settled point, so a damaged line costs one point, not the season. Written with `storage::append`, read once per career load. Never touches game saves.

**Display:** in a career race, the header's first cell reads `H2H  Q 7–3 · R 5–5` (you first) instead of TEAMMATE. Native: first header cell (it widens as needed and the grid cell narrows). Broadcast: left of the header. Before the first point of the season: `H2H  Q 0–0 · R 0–0`. The middle dot is drawn as a small circle.

**Toast:** when a point is settled: `QUALI H2H: YOU 8–3 LECLERC` or `RACE H2H: YOU 5–6 LECLERC`. Uses the existing toast path. Stays plain ASCII (the toast font lacks the middle dot; 1.0 found this).

## Pace trend

**Measure:** for each lap both you and your teammate complete, the difference in that lap's time. Skip a lap when either car pitted on it, when a safety car or virtual safety car was out at any point in it, or when it's lap 1. Average the last 3 kept laps. Shown only once there are 3, and only when the average is at least 0.1 s a lap.

**Display:** replaces the gap label.
- Teammate behind and faster: `BEHIND · CLOSING 0.3/LAP`
- Teammate behind and slower: `BEHIND · DROPPING 0.3/LAP`
- Teammate ahead and slower (you're faster): `AHEAD · YOU GAIN 0.3/LAP`
- Teammate ahead and faster: `AHEAD · PULLING AWAY 0.3/LAP`
Under 0.1 s, or fewer than 3 laps: the label as it is now. While either car is in the pits: as now (no trend). A small drawn triangle before the words points up when the gap between you is growing and down when it's shrinking.

**Data:** `live::last_lap_ms` per car (`SWOFTY_LIVE_HAVE_LAP_TIMES`), the lap count from progress, the pit status we already read, and the safety car state from the session (`SHAVE_SAFETY_CAR`). If lap times aren't available the trend simply never appears, and the needed-bits log says so.

## Position presets

**Setting:** "Card position", a choice, default **HUD editor**. When a preset is picked, the card draws at the preset's rectangle instead of the HUD editor's spot, keeping the editor's size, opacity and on/off. While HUD customisation is open, the card draws at the editor's box as now, so editing stays honest.

**Presets (my picks; all clear of the stock HUD, Swofty's Broadcast Overlay tower and the Race Engineer Popup):**
- **HUD editor** (default): where you put it in HUD customisation.
- **Beside the timing tower:** left, middle height, just right of a 20-row tower (x 0.185, y 0.47).
- **Bottom left:** under the tower, above the bottom edge (x 0.02, y 0.80).
- **Right side:** right edge, below the minimap (x 0.83, y 0.40).
- **Bottom centre:** above the bottom edge, centred (x 0.425, y 0.82).
Rectangles use the slot's size (0.15 x 0.09 of the screen) and the editor's scale. Exact numbers are checked on Brad's screen in the test build.

## Left to the builder

- The live field that tells the main race from a sprint race, and the identity field to use as the teammate's driver id.
- The precise end-of-race signal (final classification present for both cars, or the session's results state).
- Header text fitting in both styles at small scales.
- Unit tests for scoring, counting once, storage parsing, trend maths and preset rectangles, in the existing host test suite.
