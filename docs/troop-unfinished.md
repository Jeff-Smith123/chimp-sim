# The troop (NPC chimps): unfinished

ChatGPT wrote this on 28 December 2026 and stopped at its usage
limit, before a handover. The source is copied unchanged from its own project
copy (`build/Troop`). It starts from fd8858b. Only this note was added.
On this branch it is merged with the canopy work up to cce480a (swinging and
nests), and sharing a fig moved from F to R, because F builds a nest. The
results below are from before that merge.

## What is there

- Three chimps near the player: Sela (female), Pip (juvenile), Kito (male).
  Each has a temperament and its own trust and fear of every other chimp.
- They rest, roam, forage, eat, climb trunks to about 2.35 m, groom, play
  chase, display, back off and defend a friend.
- Player: B panel, C call, G groom, R share a fig, V display. On a controller
  R3, and LB with the D-pad. Relationships are saved in `Saved/Troop`.
- `PrimalTroop*.{h,cpp,inl}`, plus small hooks in Pawn, Pose, Ground and Menu.

## ChatGPT's own results (from its logs, not repeated)

| Run | Result |
| --- | --- |
| `-TroopReview`, seed 2054, final source, editor | 0 failures; 10 simulated minutes, 17 groomings, 4 play bouts |
| `-TroopReview`, seed 104, before the last movement edits | 0 failures |
| `-TroopInput -SkipTitle`, editor and Windows build | 0 failures (with the title menu open every key check fails) |
| `-TroopBench`, 1080p, median frame | 21.7 ms with the troop, 17.4 ms with `-Solo` |

The Windows build and both frame times are from 18:39, before the last edits
to PrimalTroop.cpp, PrimalTroop.h, the panel and the review at 18:43.

## Missing or open

- Calls are silent. The sounds were never saved.
- No fights: a threat ends in backing off or a friend stepping in.
- The troop stays on the ground and low trunks. It cannot follow along limbs,
  swing or build nests.
- Costs about 4.3 ms a frame, nearly all on the graphics card.
- The preview film (`-TroopReel`) was never made.
