# Teammate Tracker 1.2.0 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Career points battle in the header and a 10 s race recap at the flag.
**Architecture:** pure logic in `native/src/h2h_logic.hpp` (host-tested in `tests/h2h_tests.inc`), drawing in `card_draw.hpp`, glue in `teammate_tracker.cpp`.
**Tech Stack:** as 1.1 (C++23, zig, Swofty SDK v1.10.44, clang host tests).
**Spec:** `docs/superpowers/specs/2026-12-01-teammate-tracker-1.2-design.md`

## Global Constraints
- As 1.1. Version tag `v1.2.0-tbN` / `v1.2.0`. Commit and push only when Brad asks.

## Review Focus
1. No standings yet (first race of a season) or the player's row missing: no PTS, H2H shows as before.
2. Two other rows on the player's team (a mid-season swap leaves the old teammate in the table): use the one whose points are highest? No — the game lists each driver once; take the first other row with the team and log the count when it isn't exactly one.
3. Recap must end after 10 s and not reappear on the results screen frames; a restart re-arms it.

### Task 1: Points and header alternation
- Produces: `struct PointsPair { int me, tm; }; std::optional<PointsPair> points_pair(const std::vector<SwoftyStandingsRow>&)` (player row by `flags & SWOFTY_STANDINGS_PLAYER`, teammate = first other row with the same `team`, team != none); `std::string points_header(PointsPair)` → `"PTS  48-31"`; `const std::string &header_pick(const std::string &h2h, const std::string &pts, double now_s)` → h2h for [0,5) s of each 10 s, pts for [5,10); either empty → the other.
- [ ] Tests `points_pair_found`, `points_pair_no_player`, `points_pair_no_teammate`, `points_header_text`, `header_alternates`, `header_one_empty`. RED, implement, GREEN.

### Task 2: Recap model
- Produces: `struct Recap { std::string me_pos, tm_pos, me_best, tm_best, tm_name, score; }; std::string finish_text(uint8_t status, int pos)` (`P5`, `DNF`, `DSQ`); `class RecapGate { bool step(double now, uint32_t generation, bool both_done); bool showing(double now) const; }` (starts once per generation when both_done first becomes true, lasts 10 s).
- [ ] Tests `finish_text_cases`, `recap_starts_once`, `recap_lasts_ten_seconds`, `recap_restart_rearms`. RED, implement, GREEN.

### Task 3: Draw the recap and the PTS header
- CardModel gains `std::optional<Recap> recap`. Both styles: recap layout per the spec; PTS uses the same dotted header path as H2H.
- [ ] Render both styles with the stub renderer (normal, PTS header, recap in career, recap outside career with a DNF) and check for overlaps.

### Task 4: Glue
- Each frame: `standings::drivers()` once a second into the PointsPair; header text = `header_pick(h2h, pts, clock)`. Recap: `RecapGate::step` with both result_status ≥ 3 or a flush; while showing, the card is forced visible (radio mode too) and `model.recap` is set. Version `v1.2.0-tb1`, `swofty.json` 1.2.0.
- [ ] `sh tests/syntax.sh`; sync to the PC; Brad tests a short career race (PTS header, recap at the flag) and an Instant Race (recap without H2H).
