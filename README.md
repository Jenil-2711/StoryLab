# StoryLab

A small video tool that cleans downloaded Instagram Reels: it removes the 2-second end card (the Instagram logo and sound at the very end) and, later, the handle watermark.

## Why I made it

I save a lot of motivational and edit-style reels to show my little brother. Every download ends with the same fixed end card and carries a watermark, which spoils them. I wanted a simple tool that fixes that, so I built one.

## Plan

- [ ] Cut the end card (about 2 seconds) from the end of a reel
- [ ] Remove or hide the handle watermark
- [ ] Command line first, then a small window to drop files into
- [ ] Clean several reels in one go

## Honest limits

Good enough for reels, not a studio editor. A fixed watermark can be hidden well; one that moves around the frame needs more work, and that is on the plan.

## Build

Needs a C++17 compiler, CMake and ffmpeg.

```bash
cmake -S . -B build
cmake --build build
./build/storylab
```

## Personal use

For tidying reels you saved for yourself and your family. Please keep creators' credit when you share their work.

## Notes on the journey

The story of each change, with mistakes and what was learned, is in [`improvements/`](improvements/). Changes are listed in [`CHANGELOG.md`](CHANGELOG.md).
