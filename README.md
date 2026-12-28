# Teammate Tracker

A Swofty Launcher addon for F1 25. A card that pops up when something happens with your teammate: they pit, you're battling, one of you passes the other, you're heading for a double stack, or you ask your engineer about them. It's drawn in the game's own style: as one more block of the timing tower, or as a TV broadcast graphic. At the flag it shows both your results.

- Offline races in Career, My Team, Grand Prix and Instant Race.
- Works with any extra car seasons you have installed: the teammate and their name come from whatever the game has loaded.
- Read-only: it reads live race data and shows it. It doesn't change saves, settings or gameplay.
- Tested on the Steam copy of F1 25 (1.0.145). Needs Swofty Launcher 1.10.54 or newer.

## Where it shows

The card has its own row in the game's HUD customisation (OSD Customization in the pause menu), named **Teammate Tracker**: move it, resize it, change its opacity or switch it off there, like any other HUD widget. By default it sits under the game's timing tower. It uses the game's own fonts (Formula1 Display and Formula1 TV) and your teammate's team badge, read from your game files.

If you switch the card off in HUD customisation, battle alerts and the double-stack warning come as the game's race notifications instead.

If RivaTuner Statistics Server (MSI Afterburner) is running when the game starts, Swofty's overlay is off and the card won't show.

## What pops up

The card wipes in for about 8 seconds, then out. Each time it says what it's about:

- **TYRES**: when your engineer answers a teammate status request, or you press the show-card key. Their compound, laps on it and wear.
- **IN PIT LANE**: for the whole of your teammate's stop, then **REJOINED** when they're back out: where they came out, the gap and their new tyres.
- **CLOSING**, **PASSED YOU**, **YOU PASSED**: battle alerts, when the gap drops under a second and when one of you passes the other. Quiet on lap 1, under a safety car and around pit stops.
- **PACE**: every five of your laps, once three clean laps are in: the gap and who's faster, such as *YOU 0.4s/LAP FASTER*.
- **TEAMMATE OUT**: when your teammate retires, with the lap.
- **BOX OCCUPIED**: when you're coming up to the pit entry while your teammate is in the pits, in case you were about to box.
- **DOUBLE STACK**: when you're both in the pit lane together.
- **RACE RESULT**: at the flag, both finishing places and best laps (and the head-to-head score in a career).

A more urgent card isn't interrupted by a less urgent one: a double stack beats BOX OCCUPIED, which beats a battle or TEAMMATE OUT, which beats the pit lane, which beats a tyre request, which beats PACE.

## Settings

- **Show the card**: *Pop-up* (default) as above, or *Always*: the card stays on screen and changes for each event.
- **Show-card key**: *Off* (default), *F5*, *F6* or *F8*: pops up the TYRES card whenever you want.
- **Card style**: *Native* (default): one more block of the game's timing tower, with a coloured band for each event, as the game's own YELLOW FLAG. *Broadcast*: a TV-style one-driver card, at home next to broadcast overlays.
- **Battle alerts** (on): the CLOSING, PASSED YOU and YOU PASSED cards.
- **Double-stack warning** (on): the BOX OCCUPIED and DOUBLE STACK cards.
- **Card position**: *HUD editor* (default) uses the spot you set in the game's HUD customisation; or pick *Beside the timing tower*, *Bottom left*, *Right side* or *Bottom centre*. Size, opacity and on/off still come from HUD customisation.
- **Career head-to-head** (on): in Driver Career and My Team, a season score against your teammate. Qualifying goes to whoever starts the main race ahead; the race to whoever finishes ahead (a finisher beats a retirement). Saved per career, reset each season. The card shows it alternately with your championship points against your teammate's.

## Changelog

- **2.1.0**: three new pop-ups. PACE every five laps (the pace trend is back: who's faster over the last three clean laps), REJOINED after your teammate's stop (where they came out, the gap and their tyres), and TEAMMATE OUT when they retire.
- **2.0.1**: the early warning on the way to the pit entry now says BOX OCCUPIED (your teammate is in the pits, whether or not you stop); DOUBLE STACK shows only when you're both in the pit lane.
- **2.0.0**: a new card. It pops up when something happens (your teammate pits, battles, passes, a double stack, a radio request or the new show-card key) and wipes away again, instead of staying on screen; *Always* keeps it up. Both styles are redrawn in the game's own grammar: Native as one more block of the timing tower with a coloured band for each event, Broadcast as a TV-style one-driver card. Battle alerts and the double-stack warning are on the card (game notifications only when the card is switched off). The card uses the game's Formula1 Display font as well as Formula1 TV. A level gap reads +/-, as on the game's tower.
- **1.3.1**: tyre wear stays on the card while the pace trend is showing (the trend shortens to its figure, such as 2.5/LAP, when the row is tight).
- **1.3.0**: battle alerts: a race notification when you and your teammate are within a second of each other, and when one of you passes the other.
- **1.2.2**: the tyre takes the colour of the game's own tyre type, so tyre addons' Soft, Medium and Hard match the HUD too.
- **1.2.1**: the card's tyre is the game's own tyre icon, so it matches addons that restyle the tyres (such as Pirelli Rainbow Tyres); the coloured roundel stays as a fallback.
- **1.2.0**: a race recap at the flag (both finishing places, best laps and the head-to-head), and your championship points against your teammate's in the card's header in career.
- **1.1.0**: career head-to-head score on the card with a toast for each point, a pace trend (is your teammate closing or dropping back), and card position presets.
- **1.0.1**: two card styles, Native (new default, looks like the game's own HUD) and Broadcast. The default spot moved right, clear of timing towers on the left.
- **1.0.0**: first release. The teammate card (position, gap or best lap, grid slot, tyres, wear, stops, status) in its own HUD customisation slot; "Show the card: Always / When you ask on the radio"; the double-stack warning.

## Building

Copy the Swofty SDK headers (`packages/sdk/include` from https://github.com/Swofty-Developments/swoftylauncher) into `native/include`, then:

```
zig c++ -target x86_64-windows-gnu -std=c++23 -O2 -Wall -Wextra -Inative/include -shared -s -o native/teammate_tracker.dll native/src/teammate_tracker.cpp
```

Add `-DTT_TEST_BUILD` for a test build (radio line logging, 10 s state lines, F9 fake pit stop, F10 TEAMMATE OUT, practice and qualifying count). `tests/run.sh` runs the logic tests on any machine with clang.
