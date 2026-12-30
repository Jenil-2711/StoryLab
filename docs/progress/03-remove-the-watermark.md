# 3. Remove the watermark

**Kind:** Feature

## Why
The logo and handle sit on top of the whole reel. Cutting the end card is not enough.

## What was found first
In all five sample reels the watermark behaves the same way:

- It starts at the upper right, moves to the lower left at about 9.4 seconds, then swaps sides about every 7.6 seconds with a quick fade.
- The logo pops up in the first half second. The handle slides in under it just after.
- Some reels also show the song name under the handle until the first swap. It can scroll.
- The logo sometimes turns pink for a moment.

## What was built
- **Finding it:** StoryLab knows what the logo looks like, so it slides a drawing of it down both sides to see where it fits. The handle is different for every creator, so its letters are found by looking for pixels that stay bright while the video changes. The handle appears on both sides, and the two must agree.
- **Removing it:** only the pixels of the lines and letters are filled in, not a whole box. The rest of the picture is kept.
- The video has to be saved again, because the picture changes. `--keep-watermark` skips this.

## What went wrong on the way
The first version filled each gap by blending from all sides. It looked fine on black, but made glowing blobs where the song name touched a bright edge. Now each pixel looks along eight lines and trusts the ones whose two ends look alike, so edges stay sharp.

## How it is checked
A test draws a moving picture with and without a pretend watermark, cleans it, and compares the two. Another check makes sure no watermark is imagined where there is none. On all five real reels, running StoryLab again on the cleaned copy found nothing left.

## What is still not perfect
On a busy picture, such as a crowd, a faint patch can be seen. Small text behind the handle can lose letters.

## What was learned
Looking at the result matters as much as the tests. The blobs passed every number and were obvious to the eye.
