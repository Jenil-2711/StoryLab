# Changelog

All notable changes are listed here, newest first. The longer story of each change, including bugs and what was learned, is in [`docs/progress/`](docs/progress/).

## [0.8.1] - 2027-01-02

### Changed
- The person on the welcome page looks real now: hair made of fine strands, glasses, and a hoodie that hangs in folds. They are also sharp instead of blurred.

## [0.8.0] - 2027-01-02

### Added
- Text on your videos: five styles to begin with, and your own words, font, size, colour, outline and fades. Drag it on the video to place it.
- Music from your own files, with its sound wave, volume and fades.
- Volume, mute and fades for every clip, and one slider that makes all reels quieter.
- Snap cuts to the beat: the end of a clip jumps to a beat of the music.
- A credit line for the creator of a reel.

### Fixed
- Where a watermark lay across the line between a black bar and the picture, the cleaned line was a little jagged. Now it is straight.

## [0.7.0] - 2027-01-02

### Added
- A welcome page: an editor's room at night, with a monitor that works. Drag through its clips, cut them with the scissors and add more. The clip that is shown lights the whole room.
- It is shown the first time, and later from the home screen.

Logging in with Google is not ready yet, and the page says so. StoryLab works fully without an account.

## [0.6.0] - 2027-01-02

### Added
- Projects: put clips from your reels on a timeline, and export them as one upright video of 1080 x 1920.
- Trim a clip by dragging its ends, split it at the white line, delete it, and drag clips to another place.
- Undo and redo for every edit.
- A clip with another shape is shown whole on a soft blurred background, or fills the picture.
- Projects are saved by themselves, and wait on the home screen.

### Changed
- The home screen has tabs for projects and reels.

## [0.5.0] - 2027-01-02

### Added
- Clean many reels at once: add several files or a whole folder and press Clean all. If one fails, the rest still go on, and a summary says how it went.
- Download all, which saves every clean reel in one folder and never replaces a file.
- Mark the watermark by hand: draw a box on the video, and say when it is used if it jumps.
- Blur and crop, as other ways to deal with a watermark.
- StoryLab remembers your choices and where you saved last.
- `storylab score` measures how well each reel was cleaned.

### Changed
- Cleaning is at least a third faster on the reels we tried, with exactly the same picture.
- The command takes several videos and folders, shows progress, and stops neatly with Control-C.

## [0.4.0] - 2027-01-01

### Added
- The app window. Drop in your reels, press Quick Clean, compare before and after, and download the result.
- A preview with play, pause and single frames, and a timeline you can drag.
- Progress with the time left, and a Cancel button that leaves nothing behind.
- StoryLab remembers the reels you added. Your originals stay where they are.

## [0.3.2] - 2026-12-30

### Fixed
- Wrong pieces were pasted in when the picture scrolled very fast.
- The watermark stayed visible if it swapped sides just before the end of a reel.
- The area under the logo lagged behind a moving picture while the logo popped up.

## [0.3.1] - 2026-12-30

### Changed
- What the watermark hides is now fetched from nearby frames where it can be seen, so moving text and busy pictures come back for real. Cleaning takes longer than before.

## [0.3.0] - 2026-12-30

### Added
- `storylab clean` also finds and removes the Instagram watermark: the logo, the handle and the song name.
- `--keep-watermark` only cuts the end card.

### Fixed
- The place where the watermark had been looked blurry.
- A faint ghost of the watermark could be seen on black areas with the screen brightness up.
- The handle could flash for one frame as it first appeared.

## [0.2.0] - 2026-12-30

### Added
- `storylab clean` finds the Instagram end card, cuts it off and saves a new copy.
- `--end` cuts a chosen number of seconds, and `-o` chooses the new file's name.
- `storylab info` shows the details of a video.
- Automatic tests, run on Mac and Linux by GitHub after every push.

### Changed
- The README describes the full plan: a small video editor that starts with cleaning reels.
- The version is printed with `storylab --version`.

## [0.1.0] - 2026-12-15

### Added
- Project skeleton: README, build setup, licence and a program that prints its version.
