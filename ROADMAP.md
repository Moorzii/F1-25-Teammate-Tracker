# Teammate Tracker roadmap

## Status

- Part 1 (logic, double-stack warning, logging build): done. Race test 2 showed the warning firing once, 1 km before the pit entry.
- Part 2 (the card): done and race-tested (tb4 + nearly solid panel). Drawn the same way as Swofty's own Race Engineer Popup (a hud.slot plus the overlay); Swofty confirmed this counts as the OSD system (27 Nov).

## Launcher updates checked

- **27 Nov: up to 1.10.56.** 1.10.54 keeps add-on HUD editor rows (our card's) when another addon replaces the HUD layout file: raise compat.launcher to >=1.10.54 at release.
- **26 Nov: up to 1.10.53.** Nothing since 1.10.44 changes live data or overlays (1.10.52 fixed blank overlay text on Linux/Steam Deck).

## Findings

- The game ships one UI font weight for this family: `formula1-tv-600_bold_web.font` (140 KB) holds three subsets of the same bold font, "Win 0" (ASCII, 26 KB at offset 723), "Win 1" (TrueType at 27399) and "Win 2" (CFF at 45203), split by character range. No regular weight exists under any formula1/-tv/-display/-wide name tried (tb9 probe, 28 Nov). We load Win 0 only, yet accented names render fine (LEÓN checked on the card and in the toast, 29 Nov): the overlay must cover them.
- Teammates share a pit box: the game's garage index is 2 x the team's garage slot + the seat, and the box is garage / 2 (`live::Car::pit_box`, `SWOFTY_LIVE_HAVE_GARAGE`).
- The game exposes no pit entry position; the addon learns it from where cars enter the pit lane.
- The UDP team id only arrives when the player has the game's UDP telemetry output on.
- Project Halo draws its own broadcast cards (your pit stop): the card keeps a TEAMMATE tab and defaults to the left, under the timing tower, clear of Halo, the stock timing panel and the Race Engineer Popup.
- In practice and qualifying the game has no gaps, so the card shows the teammate's best lap instead.

## Next up

- **Race test (26 Nov, 25% race): all worked.** Card, warning and logging fine with Brad's usual addons.
- **2.1.0 (28 Dec 2026):** three new pop-ups: PACE (every five laps, from `PaceTrend`), REJOINED (the end of a stop; not when the teammate finishes or retires in the pit lane) and TEAMMATE OUT (`OutWatch`). Released without a race test at Brad's call: logic tested on the host, cards checked in rendered previews. To confirm from a player's or Brad's log: the `pace:` and `teammate out` lines, and that `result_status` changes to 4-7 at the moment of a retirement. The release DLL was cross-built in the cloud with zig 0.17.1 from pip (`python3 -m ziglang c++`, same flags as BUILD_RELEASE.bat); rebuilding 2.0.1 that way matched the PC's DLL except for 12 build-stamp bytes.
- **2.0.1 (11 Dec 2026):** player report (King Devlin): DOUBLE STACK fired on the way to the pit entry while staying out. The game gives no pit-request flag, so the early warning is now BOX OCCUPIED (amber) and DOUBLE STACK (`DoubleStack`, red) fires only when both cars are in the pit lane. Test-built and checked 11 Dec (F9 on track and in the pit lane). Swofty data and the game moved to D: (`D:\Swofty`, `D:\SteamLibrary`); the .bat files use D:\Swofty when it exists.
- **2.0.0 (8 Dec 2026):** Swofty delisted 1.3.1 on 7 Dec for UI quality (a generic web-style card). Rebuilt as a pop-up card in the grammar of F1 25's own HUD (Native: one more timing-tower block, event bands as YELLOW FLAG) and F1 Broadcast Overlay's one-driver Race Story card (Broadcast). Findings: the game ships exactly two usable fonts, `formula1-tv-600_bold_web.font` (TV Bold) and `formula1_cyrgrk-display-reg-web.font` (Display Regular, the one Swofty's core uses); 39 other likely names don't exist. F1 Broadcast Overlay carries its own F1 fonts, logos and photos, which we don't use. `live::driver_identity` is empty when added drivers share the UDP id's low byte (season packs), so one-word display names ("OCON") get no first name then; the card centres the surname. Race-tested both styles 7 Dec (every trigger fired; F9 covers the pit path).
- **1.3.1 (5 Dec 2026):** player report (King Devlin): wear came and went. The Native tyre row drops whole parts that don't fit, and the pace trend took the room, so wear only showed when the trend didn't. Fix: `fit_tyre_row` shortens the trend to its figure before giving up a tyre part. Race-tested 3 Dec (laps, wear and stops all fit next to the trend).
- **1.3.0 (3 Dec 2026):** battle alerts (closing under 1 s, passes), race-tested in an Instant Race against Alonso.
- **1.2.0 (1 Dec 2026):** race recap at the flag (shows through the post-race cutscene: F1 25 has no cool-down lap, it simulates the rest and cuts to the celebration), championship points battle in the career header (teammate = the other standings row on the player's team). Tested in an F2 career and Instant Races.
- **1.1.0 (29 Nov 2026):** career head-to-head (Q from the race grid, R from the classification, h2h_<career key>.txt in addon storage, latest race of a round stands), pace trend (last 3 clean laps), card position presets. Race-tested in a career (rounds 2-3) and a 25% Instant Race.
- **1.0.1 (28 Nov 2026):** card styles after Swofty recommended overlays look native to the game: Native (default, the stock lap panel) and Broadcast (matches Swofty's F1 Broadcast Overlay). Default spot moved right of timing towers; new icon drawn as the Native card.
- **Released 1.0.0 (27 Nov 2026):** GitHub release v1.0.0, Swofty Addon Browser (approved, live) and OverTake. Old release-prep list, done: GitHub repo and first commit, a proper icon (placeholder in now), zip, release notes, OverTake and Addon Browser descriptions, preview images from the test screenshots.
- **OSD rule: cleared (27 Nov).** Swofty (via the Swofty Manager bot, asked by Swofty) confirmed a hud.slot drawn with swofty/overlay.hpp counts: it's the standard library's own on-screen path, same as Race Engineer Popup. The rule only rules out overlays with their own Present/D3D hook or their own UI library. No hud.element needed.

## Show the card on radio request (player request, 26 Nov): done, race-tested 27 Nov (tb7)

Found (tb5 log): the request itself is not a voice line; the engineer answers "They're Nth" (stem eng_concat_pos_NN, N = the teammate's position every time), sometimes followed by eng_time_laprival_* ("their best lap"). The card pops when an engineer eng_concat_pos_NN line matches the teammate's position (one place either way).

A player asked whether the card can show only when you ask the engineer for teammate status, instead of always.

- **How:** Swofty's speech events (`swofty/systems/speech.hpp`, `speech.line`) report every radio line with speaker and subtitle stem. When the engineer answers the teammate-status request, show the card for about 10 s. Same approach as swofty.race-engineer-popup. Steam only (speech events fire on Steam), which matches our compat.
- **Step 1, logging build:** log every engineer line's stem in practice while Brad asks for teammate status a few times, to find the exact stems. Don't guess them.
- **Step 2, setting:** "Show card: Always / On radio request", default Always.
- **Also in radio mode (proposal):** pop the card automatically when the teammate pits, rejoins, or you swap places. The double-stack warning stays on in both modes.

## Done in 1.2.1 (1 Dec 2026): the game's own tyre icon (player request)

A player running Pirelli Rainbow Tyres asked for the card's tyre to match its colours. Plan (generic, no addon-specific code):
- Draw the game's own small tyre icon for the teammate's fitted tyre: `live::tyre_icon_texture(vehicle)` (Live table v5, launcher 1.9.80+, in the vendored SDK) gives the reference; load it through `live::images()` and `ov::load_image_rgba` like the team badge; reload when the reference changes (a pit stop).
- It follows any addon that restyles tyres (archive redirects and overlays), so Rainbow Tyres' C-number colours and icons come through; launcher 1.10.82/1.10.84 fixed restyled tyres in the core.
- Fall back to the current coloured roundel when no icon is available (older core, no GameDB, unverified tyre).
- Test: one race with Pirelli Rainbow Tyres, one without; both styles, and the recap/trend layouts still fit.

## Ideas for later

- A qualifying card comparing your best lap with your teammate's.
- Head-to-head: check the sprint weekend log (session types) and skip sprints outright if they're distinguishable.
