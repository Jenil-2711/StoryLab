# 7. Measuring instead of guessing

**Kind:** Improvement

## What happened
In a reel that scrolls very fast for one second, patches, torn edges and wrong bits of colour were easy to see where the watermark had been. Looking at sample frames had missed it.

## Why
During fast scrolling every frame shows different text, so there is no matching frame to copy from. StoryLab accepted poor matches anyway and pasted in wrong pieces.

## A way to measure
A real watermark was stamped onto reels where the true picture underneath is known. After cleaning, every frame can be compared with the truth, and the share of clearly wrong pixels is counted.

The first version of this measurement was itself wrong. It also counted the corner without a watermark, where normal video compression looked like mistakes.

## What was built
- A copied pixel is only used if it matches well. Otherwise the area is filled in smoothly.
- The logo and handle are placed exactly, even if one side is only used for the last few frames.
- The area under the logo is fetched properly while the logo pops up.

## Ideas that were tried and dropped
- Searching much further for fast movement: no difference.
- Making small areas follow the whole picture: slightly worse.
- Comparing colour everywhere: worse. Only big colour differences are rejected now.

## Results
Clearly wrong pixels in the car edit went from 7.7% to 7.0%. One GitHub reel test stayed about the same (2.5% and 2.6%), and the other, which has the late swap, is now 1.9%.

## What is still not perfect
During very fast scrolling the hidden part is filled in softly, because the real picture is not in any other frame.

## What was learned
Three ideas that sounded right did not help. Without measuring, they would have stayed in.
