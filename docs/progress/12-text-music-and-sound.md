# 12. Text, music and sound

**Kind:** Feature

## Why
Clips that are cut and joined are a start. Words and music make them into something of your own.

## What was built
- **Text.** Pick a style, write, and drag it to its place on the video. It likes the middle, and shows a line when it is there.
- **Music.** Songs come from your own files. StoryLab has none of its own, because most music belongs to someone.
- **Sound.** Every clip has a volume, a mute and fades. One slider makes all reels quieter at once.
- **Snap cuts to the beat.** StoryLab listens for the moments where the music suddenly gets louder. When a clip is trimmed near one, its end jumps there.

The look was agreed from a preview before it was built.

## Choices
- **One picture for each text.** StoryLab draws it once, and both the preview and the export use it. So they cannot look different, whatever font is chosen.
- **The music is added at the very end.** The clips are made first, and then everything is mixed once. Loud moments are held back a little instead of crackling.
- **Texts keep their time** when clips before them get shorter. They do not move along with a clip.
- **One drag is one step back,** also for sliders and for words typed in one go.

## Also fixed
In one reel, the letters of the song name lay exactly across the line between the black bar and the picture. Filling them in mixed black and picture, and left a jagged line. Now the bars are found first, and each side is repaired by itself.

## What went wrong on the way
- A test for the jagged line failed although the line was straight. ffmpeg had drawn a different colour gradient each time it was asked.
- In small windows, the corners for changing the size covered a small text completely. The frame is now never smaller than its corners.

## How it is checked
A pretend mouse adds a title, types, drags it over the video, makes it bigger, moves it in time, adds a song and trims a clip, which must land on the beat. Then the project is exported, and a picture from the finished video is compared with the preview.

## Limits
- A sound can be made quieter, but not louder than it was.
- In the preview, music can start up to about a tenth of a second late. In the exported video it is exact.

## What was learned
If two things must look the same, make them from the same picture.
