# Teammate Tracker

A Swofty Launcher addon for F1 25. See where your teammate is in every race: position, gap to you, tyres and pit stops, in a broadcast-style card. Prefer a clean screen? Set it to pop up only when you ask your engineer for teammate status. It also warns you when your teammate's in the pits, so you don't double stack.

- Offline races in Career, My Team, Grand Prix and Instant Race.
- Works with any extra car seasons you have installed: the teammate and their name come from whatever the game has loaded.
- Read-only: it reads live race data and shows it. It doesn't change saves, settings or gameplay.
- Tested on the Steam copy of F1 25 (1.0.145). Needs Swofty Launcher 1.10.54 or newer.

## Where it shows

The card has its own row in the game's HUD customisation (OSD Customization in the pause menu), named **Teammate Tracker**: move it, resize it, change its opacity or switch it off there, like any other HUD widget. It uses the game's own broadcast font and your teammate's team badge, read from your game files.

If RivaTuner Statistics Server (MSI Afterburner) is running when the game starts, Swofty's overlay is off and the card won't show.

## Settings

- **Show the card**: *Always* (default), or *When you ask on the radio*: the card pops up for 10 seconds when your engineer answers a teammate status request, and in races it also stays up while your teammate is in the pits and pops up when they rejoin or you swap places.
- **Double-stack warning** (on by default): a race notification when you're coming up to the pit entry while your teammate is in the pits.

## Changelog

- **1.0.0**: first release. The teammate card (position, gap or best lap, grid slot, tyres, wear, stops, status) in its own HUD customisation slot; "Show the card: Always / When you ask on the radio"; the double-stack warning.

## Building

Copy the Swofty SDK headers (`packages/sdk/include` from https://github.com/Swofty-Developments/swoftylauncher) into `native/include`, then:

```
zig c++ -target x86_64-windows-gnu -std=c++23 -O2 -Wall -Wextra -Inative/include -shared -s -o native/teammate_tracker.dll native/src/teammate_tracker.cpp
```

Add `-DTT_TEST_BUILD` for a test build (radio line logging, 10 s state lines, F9 fake pit stop, practice and qualifying count). `tests/run.sh` runs the logic tests on any machine with clang.
