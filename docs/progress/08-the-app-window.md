# 8. The app window

**Kind:** Feature

## Why
Typing a command is fine for building, but not for using StoryLab every day. It should be: drop in a reel, press one button, download the result.

## What was built
- **Home:** a big card to add reels, and the reels added before as cards.
- **Editor:** reels on the left, the video in the middle, Quick Clean on the right and a timeline at the bottom. The white line stands still and the strip moves under it.
- **Quick Clean** works in the background with progress, time left and Cancel. Before and After switch at the same moment in the reel.
- The window uses the same engine as the command. The engine only had to learn to report progress and to stop.

The look was agreed from a preview before it was finished. It is inspired by the VN editor, with StoryLab's own logo, icons and colours.

## Choices
- Only buttons that work are shown. Text, music and effects get theirs when they are built.
- Originals stay where they are. StoryLab keeps only its own clean copies, and removing a reel never touches the original.
- Download refuses to write over the original, even if asked.

## What went wrong on the way
- An app opened from Finder cannot find ffmpeg, because it does not know where Homebrew puts things. StoryLab now looks there itself, and says so if ffmpeg is missing.
- After cleaning, the video jumped back to the start, because the new video was not ready yet when it was told where to go. It now waits until the video is ready.
- On Linux, Qt crashed when a video with sound was played without speakers. StoryLab now leaves the sound off then.
- On a Mac, video does not play on the pretend screen that tests use. There the tests open a real window.

## How it is checked
Tests press the real buttons: clean, cancel, before, after and download. They check that the picture changes while paused, that before and after stay at the same moment, that cancelling leaves no files, that reels are remembered, and that the original is unchanged.

## What was learned
Keeping the engine separate from the command paid off. The window needed almost no changes to it.
