# 9. Finishing the cleaner

**Kind:** Feature

## Why
StoryLab cleaned one reel at a time, and there was nothing to do when it missed a watermark. This finishes the cleaner before work on the timeline begins.

## What was built
- **Many at once.** Add several reels or a folder and press Clean all. They wait in a queue. If one fails, the rest go on, and a summary says what happened.
- **Marking by hand.** Draw a box around the watermark. If it jumps, draw a box for each place and say when it is used.
- **Blur and crop,** for when bringing back the picture does not look right.
- **Scoring.** `storylab score` measures every reel in the same way.
- **Speed.** The same picture, in less time.

## Results
Scores for five real reels. "Watermark" is how clearly it shows, from 0 to 100.

| Reel | Watermark before | After | Sound |
|---|---|---|---|
| 1 | 86 | 0 | same |
| 2 | 78 | 1 | same |
| 3 | 86 | 0 | same |
| 4 | 98 | 0 | same |
| 5 | 96 | 0 | same |

Time on the same four-core computer: reel 2 went from 22 to 14 seconds, and reel 3 from 99 to 55. The videos before and after this change were compared, and every pixel is the same.

## What went wrong on the way
- **The first speed-up changed the picture a little.** It ruled out places using one that was never really tried. Comparing the finished videos exactly showed it at once.
- **Boxes drawn by hand gave a smear at first.** The box touched a title in the reel, which stands still just like a watermark. Now anything that sticks out of the box is left alone. Wrong pixels went from 10.6% to 3.4%, where the automatic way has 2.6%.
- **A quick drag made the box too small,** because the place where the mouse was let go was ignored.
- **Blur could crash on a Mac.** It used something that had already been thrown away. Linux got away with it, the Mac did not. GitHub now runs the tests with a memory checker, which finds this at once.

## Limits
- If the video stands still as well, the shape of a marked watermark cannot be found, so the whole box is filled in. Draw it as close as possible.
- Crop needs at least a third of the picture to be left.

## What was learned
Making something faster is only safe if you can prove that the result is still the same.
