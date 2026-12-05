# Teammate Tracker

A Swofty Launcher addon for F1 25. See where your teammate is in every race: position, gap to you, tyres and pit stops, in a card that looks like part of the game's HUD. Prefer a clean screen? Set it to pop up only when you ask your engineer for teammate status. It also warns you when your teammate's in the pits, so you don't double stack.

- Offline races in Career, My Team, Grand Prix and Instant Race.
- Works with any extra car seasons you have installed: the teammate and their name come from whatever the game has loaded.
- Read-only: it reads live race data and shows it. It doesn't change saves, settings or gameplay.
- Tested on the Steam copy of F1 25 (1.0.145). Needs Swofty Launcher 1.10.54 or newer.

## Where it shows

The card has its own row in the game's HUD customisation (OSD Customization in the pause menu), named **Teammate Tracker**: move it, resize it, change its opacity or switch it off there, like any other HUD widget. It uses the game's own font and your teammate's team badge, read from your game files.

If RivaTuner Statistics Server (MSI Afterburner) is running when the game starts, Swofty's overlay is off and the card won't show.

## Settings

- **Show the card**: *Always* (default), or *When you ask on the radio*: the card pops up for 10 seconds when your engineer answers a teammate status request, and in races it also stays up while your teammate is in the pits and pops up when they rejoin or you swap places.
- **Card style**: *Native* (default) matches the game's own HUD panels; *Broadcast* matches TV-style overlays, with a full-width band while your teammate pits.
- **Battle alerts** (on): a race notification when the gap to your teammate drops under a second (TEAMMATE 0.8s BEHIND / AHEAD), and when one of you passes the other on track. Quiet on lap 1, under a safety car and around pit stops.
- **Card position**: *HUD editor* (default) uses the spot you set in the game's HUD customisation; or pick *Beside the timing tower*, *Bottom left*, *Right side* or *Bottom centre*. Size, opacity and on/off still come from HUD customisation.
- **Career head-to-head** (on): in Driver Career and My Team, a season score against your teammate. Qualifying goes to whoever starts the main race ahead; the race to whoever finishes ahead (a finisher beats a retirement). Saved per career, reset each season. The header alternates with your championship points against your teammate's.
- **Double-stack warning** (on by default): a race notification when you're coming up to the pit entry while your teammate is in the pits.

## Changelog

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

Add `-DTT_TEST_BUILD` for a test build (radio line logging, 10 s state lines, F9 fake pit stop, practice and qualifying count). `tests/run.sh` runs the logic tests on any machine with clang.
