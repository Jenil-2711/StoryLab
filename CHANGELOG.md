# Changelog

All notable changes are listed here. The longer story of each change, including bugs and what was learned, is in [`improvements/`](improvements/).

## [Unreleased]

### Added
- `storylab clean` also finds and removes the Instagram watermark: the logo, the handle and the song name.
- `--keep-watermark` only cuts the end card.
- `storylab clean` finds the Instagram end card, cuts it off and saves a new copy.
- `--end` cuts a chosen number of seconds, and `-o` chooses the new file's name.
- `storylab info` shows the details of a video.
- Automatic tests, run on Mac and Linux by GitHub after every push.
- Project skeleton: README, build setup, licence and a program that prints its version.

### Changed
- What the watermark hides is now fetched from nearby frames where it can be seen, so moving text and busy pictures come back for real. Cleaning takes longer than before.
- Removing the watermark now brings back the real picture behind it where it can, instead of blurring the whole area.
- The README now describes the full plan: a small video editor that starts with cleaning reels.
- The version is now printed with `storylab --version`.

### Fixed
- A faint ghost of the watermark could be seen on black areas with the screen brightness up.
- The handle could flash for one frame as it first appeared.
- A coloured glow where a scrolling song name touched the edge of the picture.
- Wrong pieces were pasted in when the picture scrolled very fast.
- The watermark stayed visible if it swapped sides just before the end of a reel.
- The area under the logo lagged behind a moving picture while the logo popped up.
