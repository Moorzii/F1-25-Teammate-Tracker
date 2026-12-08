# Teammate Tracker 2.0: pop-up card redesign

Date: 7 Dec 2026. Approved by Brad in chat (styles from the mockups, pop-up behaviour, trigger list).

## Why

Swofty delisted Teammate Tracker from the Addon Browser (7 Dec) under its UI quality guidelines: the card read as a
generic web card (flat dark rectangle, divider lines, boxy dashboard type, header/footer layout) rather than part of
F1 25 or an F1 broadcast. Swofty named the benchmarks: **F1 Broadcast Overlay** (`swofty.f1-broadcast-overlay`) for
broadcast-style graphics, or **F1 25's own HUD** for a subtle in-game look. Relisting needs the redesign, new store
screenshots, an update, and a ping.

## Goals

- Each style looks like it was drawn by the thing it imitates: Broadcast by F1 Broadcast Overlay's designer, Native by
  the game's HUD team.
- The card appears when it has something to say, then leaves, like the game's and the overlay's own banners.
- One main row. No header strip of micro-caps cells, no footer row, no dividers beyond the one the reference uses.

## Non-goals

- New race data. Everything shown already exists in 1.3.1.
- Copying the overlay's files, fonts or art. We match its look from screenshots only.
- Changing the double-stack warning logic, the H2H book, the points battle or the recap logic.

## Anti-goals

- A second rejection. Anything that reads as "our own design flourish" (letter-spaced caps, dot separators, gradients,
  rounded web corners) is out.
- Crowding: if something doesn't fit at the reference's size, it goes, not shrinks.

## Approaches considered

1. **Restyle the existing card** (new colours and type, same layout). Cheapest, but the layout itself was the complaint.
2. **Rebuild each style from its reference, always on.** Fixes the look, but an always-on card still has to carry every
   stat and drifts back to crowding.
3. **Rebuild from the references as a pop-up (chosen).** The card shows for about 8 s when an event fires, which is how
   both references behave, and each appearance only has to show what that event is about.

## Behaviour

Setting `card_mode`: **Pop-up** (new default) / **Always**. Existing radio-request users map to Pop-up.

Triggers (each shows the card for about 8 s; a new trigger restarts the timer and replaces the tag):

| Trigger | Tag | Right side |
|---|---|---|
| Radio request to the engineer (existing detection) | TYRES | tyre roundel, laps on tyre, wear % |
| Show-card key (new choice setting: Off / F5 / F6 / F8, default Off) | TYRES | same as above |
| Teammate enters the pit lane | IN PIT LANE (yellow) | STOP n |
| Teammate rejoins | TEAMMATE | new tyre, gap |
| Battle: gap closes under 1 s | CLOSING (team colour) | gap |
| Battle: a pass either way | PASSED YOU (red) / YOU PASSED (green) | gap |
| Double-stack warning | DOUBLE STACK (red) | pit-entry distance |
| Chequered flag | race recap, as today, restyled | |

Battle alerts and the double-stack warning stop using game toasts while the card is on, so the player never gets both.
Always mode keeps the card up with the TEAMMATE tag and the gap; triggers still swap the tag for their 8 s.

Motion: the card wipes in from the left over about 0.25 s and out over 0.2 s (`swofty/ease.hpp`). No pop, no fade-only.

## Look

Both styles: the game's own F1 bold font (the only weight the game ships), sizes in proportion to screen height, team
logos from the game as today, positions from the existing `card_position` presets.

**Broadcast** (modelled on F1 Broadcast Overlay's own one-driver card, its "Race Story" graphic, studied from the
installed addon's previews and slot sizes on 7 Dec): one panel about 0.245 x 0.057 of the screen, square, near-black
(about #1C1D24) with a thin lighter outline and faint diagonal stripes on its right half (drawn, not an image). Left:
the position in large white; first name small above the surname in heavy team colour; the team name in small caps with
the game's team logo. Right: the tag as a small heavy label in its colour (TEAMMATE / TYRES yellow, IN PIT LANE yellow,
PASSED YOU red, YOU PASSED green, DOUBLE STACK red), and under it one line of label-and-value cells ("GAP: +3.4
TYRE: M LAPS: 11"), values large, coloured where the colour means something (gap green or red, tyre in its compound
colour). Mockup: B2_states.png.

We do not use the overlay's fonts, logos, driver photos or images: it ships its own copies of F1 and team assets, which
this addon won't build on. Text uses the game's F1 font; logos come from the game as today.

**Native** (one more block of the stock timing tower, in the game's own event grammar, from stock HUD captures on
7 Dec): the tower's width and columns (name cell, lighter gap cell). On top a header the full card width: normally the
tower header's navy (#121620) with "TEAMMATE" and, right-aligned in grey, the H2H or points text (alternating as today);
in the TYRES pop-up "TYRES" with "11 LAPS · WEAR 23%". For an event the header becomes a solid band in heavy capitals,
as the game does for YELLOW FLAG and OVERTAKE BACKMARKER: IN PIT LANE yellow on black, PASSED YOU / DOUBLE STACK red,
YOU PASSED green. Under it one tower row (#19212E): position, team bar, the game's logo, surname, and in the gap cell
(#415465) the tyre roundel and the gap, or "PIT" while in the pit lane, as the game writes it. Mockup: N2_states.png.

Dropped from the always-visible card: laps on tyre, wear, stops and the "/LAP" trend figure. Wear and laps return in
the TYRES pop-up; stops in the pit pop-up; the trend lives in the gap's arrow colour.

## Left to the builder

Exact pixel sizes against 1080p captures, the trend arrow's threshold (reuse `PaceTrend`), the recap's restyle in each
language, and the order of tags when two triggers land in the same frame (warning beats battle beats pit beats request).

## Release

Version 2.0.0. New store screenshots: real in-game captures only, no captions or rendered previews; new icon drawn from
the new Native card. Before submitting, show Swofty Manager the test-build screenshots in launcher-creator-chat to
confirm the direction, then submit and ask for the relist.
