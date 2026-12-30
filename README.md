# StoryLab

A desktop app for editing reels and short videos. Its first feature cleans saved Instagram Reels: it cuts off the end card (the Instagram logo and sound at the very end) and, soon, hides the handle watermark.

StoryLab is in its early stages. Today it is a command that removes the end card. The app window comes later.

## Why I made it

I save a lot of motivational and edit-style reels to show my little brother. Every download ends with the same end card and carries a watermark, which spoils them. I wanted a simple tool that fixes that, so I built one, and it is growing into a small video editor.

## Use it

```bash
./build/storylab clean reel.mp4
```

This finds the end card, cuts it off and saves `reel_clean.mp4` next to the original. The original is never changed. If there is no end card, StoryLab says so and does nothing.

| Command | What it does |
|---|---|
| `storylab clean reel.mp4` | Find and cut the end card |
| `storylab clean reel.mp4 --end 3.9` | Cut a chosen number of seconds instead |
| `storylab clean reel.mp4 -o new.mp4` | Choose the name of the new file |
| `storylab info reel.mp4` | Show length, size, frame rate and sound |

## Build

Needs a Mac or Linux computer with a C++17 compiler, CMake and ffmpeg (5.1 or newer). On a Mac:

```bash
xcode-select --install
brew install cmake ffmpeg
```

Then:

```bash
cmake -S . -B build
cmake --build build
./build/storylab --help
```

To run the tests:

```bash
ctest --test-dir build --output-on-failure --parallel 3
```

## Plan

- [x] Cut the end card automatically
- [ ] Hide the handle watermark
- [ ] Clean several reels in one go
- [ ] An app window with a one-press Quick Clean button
- [ ] A timeline: trim, split, reorder and join clips
- [ ] Text, music and fades
- [ ] Speed, filters and transitions
- [ ] An installer and version 1.0

## Honest limits

A simple editor for reels, not a professional studio. Hiding a watermark means filling in what was behind it, so it can leave a smudge on a busy picture.

## Personal use

For tidying reels you saved for yourself and your family. Please keep creators' credit when you share their work.

## Notes on the journey

The story of each change, with mistakes and what was learned, is in [`improvements/`](improvements/). Changes are listed in [`CHANGELOG.md`](CHANGELOG.md).
