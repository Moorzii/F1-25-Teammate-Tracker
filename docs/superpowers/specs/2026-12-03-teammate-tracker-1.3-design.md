# Teammate Tracker 1.3.0 design: battle alerts (short)

**Why:** a visible, useful update for the launcher list: a heads-up when you and your teammate are fighting on track.

**Goals**
- Gap closes under 1.0 s (either way): one notification, `TEAMMATE 0.8s BEHIND` / `TEAMMATE 0.8s AHEAD`, detail the surname. Re-arms only after the gap opens past 2.0 s; at most one every 60 s.
- Places swapped on track: `TEAMMATE PASSED YOU` / `YOU PASSED YOUR TEAMMATE`, detail `<SURNAME> - NOW P<n>` (their place). Not when either car was in the pit lane in the last 10 s (a pit shuffle). At most one every 20 s.
- Quiet on lap 1, under a safety car or virtual safety car, while either car is in the pit lane, and outside races.
- New setting **Battle alerts** (toggle, on).

**Non-goals:** no card changes, no sound, no alerts for other cars. F2 tyre colours: no change (unknown types already use the game's own icon); checked in the next F2 session.

**Approach:** one pure `BattleAlert` state machine fed each frame (gap from the two gap-to-leader times, positions, laps, pit and safety car state), host-tested; the glue toasts what it returns through the existing `hud::toast` path. Only sensible way: the data is already read.

**Left to the builder:** exact toast seconds (4 s, like the pit toast).
