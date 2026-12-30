# 2. Cut the end card

**Kind:** Feature

## Why
Every saved reel ends with the Instagram logo and sound. This is the first thing StoryLab should fix.

## What was found first
Five real reels were measured before writing any code. The end card was expected to last 2 seconds. It lasts about 3.9 seconds (116 or 117 frames), so a fixed 2-second cut would have left half of it behind.

The end card is the last frame of the reel, frozen and darkened, with the logo and handle on top. The logo fades from white to pink and back to white.

## What was built
- The code is split in two: an engine that does the video work, and the command that uses it. The app window will use the same engine.
- The end card is found by checking two things: the picture around the middle is frozen for the last 3 to 5 seconds, and the logo spot turns colourful and then white again. A reel that just ends on a still picture passes only the first check, so it is left alone.
- The video is copied, not saved again, so no quality is lost. Some videos store their frames out of order and cannot be copied exactly. Those are saved again at high quality.

## How it is checked
The tests draw small clips with a pretend end card: tall, wide, dark and silent ones. They also check reels with no end card, awkward file names, and that no file is ever overwritten.

On the five real reels, the cut landed on the same frame that was measured separately.

## What was learned
Measure before building. The first plan was wrong about the length, and looking at real reels showed it in minutes.
