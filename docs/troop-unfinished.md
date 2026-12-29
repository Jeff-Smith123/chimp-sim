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
- They rest, roam, forage, eat, climb, groom, play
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
- The preview film (`-TroopReel`) was never made.

## In the trees (29 December 2026)

The troop climbs, walks limbs, leaps and comes down with the player's own
movement (`PrimalTroopTrees.cpp`). A map of the limbs, made at the start in
about 0.75 s, says where to walk over, leap or climb, and each chimp plans its
own way. They follow the player up and down, feed, rest, groom and nest up
there, and step past each other on stout limbs. They don't swing by the arms
on purpose; they only hang to pass somebody on a thin limb. Nests happen only
where the forest has a place for one within 16 m of the player.

| Run | Result |
| --- | --- |
| `-TroopTrees -Part=1`, ten climbs | 29 of 30 up in 23 s on average, 30 of 30 down within 60 s, no falls |
| `-Part=2`, behind a running player | 10 m behind on average, over 25 m 2% of the time |
| `-Part=3`, ten quiet minutes, three seeds by a nest and two other places | 0 failures; nobody goes nowhere for longer than 11 s |
| `-TroopReview`, seeds 104 and 2054, and `-TroopInput` | 0 failures |
| ReviewCharacters and `tests/motion/run.py` | 0 failures |
| Bodies more than 6 cm inside each other on limbs, five `-TroopTrees` runs and one `-TroopReview` | 2,369 frames, 7,879 before; 23 cm at most |
| `-TroopBench -TroopCanopy=0 -Uncapped -Roam -For=24`, 1080p, editor build, median | place 6: 16.84 ms with the troop, 16.63 with `-Solo`; place 2: 16.22 and 15.92 |
| The same with `-Ground` instead of `-Roam`, `-From=5 -For=15` | 16.4 ms with the troop, 14.25 with `-Solo` |

`-TroopCanopy=1..3` films one of them; `-Until=17` waits for a nest, `-Down`
puts the player on the ground.
