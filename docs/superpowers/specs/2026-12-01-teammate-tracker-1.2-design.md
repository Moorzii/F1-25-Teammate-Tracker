# Teammate Tracker 1.2.0 design: points battle and race recap (short)

**Why:** a worthwhile update that bumps the addon back up the launcher list. Both features deepen the career side and give a screenshot-worthy moment at the flag.

**Goals**
- **Points battle (career only):** the header alternates every 5 s between `H2H  Q 7-3  R 5-5` and `PTS  48-31` (you first). Governed by the existing *Career head-to-head* setting.
- **Race recap (every mode):** when both cars are classified, the card shows a recap for 10 s, then returns to normal. Shows in radio mode too.

**Non-goals:** no constructors' standings, no per-round chart, no recap after practice or qualifying, no new settings.

**Anti-goals:** a recap that never leaves, or that covers the double-stack warning's moments mid-race; points matched to the wrong driver.

**Approaches:** the teammate's points come from `standings::drivers()` (core snapshot, cheap, any thread). Chosen: find the player's row (`is_player`) and take the other row with the same `team`. Rejected: matching the live `driver_id` to the row's `driver`, which needs two id spaces to agree. Brad approved the design as sketched.

**Recap layout** (300 x 104, both styles drawn in their own look):
```
RACE RESULT                     H2H · R 5-5   (blank outside a career)
YOU  P5          1:31.204 best
LEÓN P9          1:31.880 best
```
Positions come from the final classification; a non-classified car shows `DNF` (status 4, 6, 7) or `DSQ` (5). Best laps from the live best lap; a missing one shows `–`. The recap starts on the first frame both cars have result_status ≥ 3 (or at a flush, as for the race point) and lasts 10 s, once per session generation.

**Constraints:** all 1.0/1.1 rules (bindings and SDK only, guarded calls, offline single player, names from the game, version tag in logs, ASCII text with drawn dots, commit only when asked).

**Left to the builder:** where the 5 s alternation clock lives; the exact drawing in each style.
