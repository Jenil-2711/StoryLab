# 6. Real pixels from other frames

**Kind:** Improvement

## Why
In a reel with small text scrolling behind the watermark, a ghost of the handle was still visible. Under the solid letters there was nothing left to recover, so those pixels were guessed, and small text cannot be guessed.

## The idea
The watermark stands still but the picture behind it moves. What is hidden now can be seen a few frames earlier or later. This is called video temporal inpainting.

## What was built
- StoryLab follows how the picture moves, up to 16 frames back and ahead, and fetches each hidden pixel from a frame where it is uncovered.
- Every fetched pixel must fit: what is around it has to match, and several frames have to agree. If not, the earlier method is used.
- It never looks past a cut to another scene.
- The end card turned out to be useful before it is thrown away. It is the last frame, darkened, without the watermark in the corner. Brightened again, it shows what was hidden at the very end.

## What went wrong on the way
- Loose matching left torn bits where a car moved in front of a crowd. Strict matching brought the ghost back in blurry text. What worked was comparing each spot with how well the area around it matches.
- One wrong pixel could be copied from frame to frame. Copies now count for much less than originals.
- Pixels were fetched from the slide before a cut, which left black dashes.
- The first version of the new test failed because its picture changed by itself, so there was nothing real to find. The test was wrong, not the code.

## How it is checked
A test scrolls a detailed picture behind a watermark, cleans it, and compares it with the same picture without one. The error drops from about 8 to 1.

## What is still not perfect
If the picture stands still for as long as the watermark covers it, there is nothing to fetch. Where two things move differently in the same spot, small torn bits can remain.

## What was learned
Before inventing something that is missing, check whether you already have it somewhere else.
