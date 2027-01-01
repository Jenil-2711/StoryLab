# 10. The timeline

**Kind:** Feature

## Why
The cleaner was complete. This is where StoryLab becomes an editor: take the best parts of several reels, and make one video.

## What was built
- **Projects.** A project only says which pieces of which reels it uses, so it is a tiny file and the reels are never changed. It is saved after every edit.
- **The timeline.** The white line stands still and the clips move under it. Trim, split, delete and move, all with undo. Dragging an end is one step back, however long it took.
- **The preview** shows what the finished video will look like, and plays across all clips.
- **Export** makes an upright video of 1080 x 1920 with 30 pictures a second. Clips with another shape are shown whole on a soft blurred background, or fill the picture.

The look was agreed from a preview before it was built.

## Choices
- Every edit is rounded to a whole frame, so what you see is exactly what is exported.
- Each clip is first saved in the same form, and then they are joined. This takes little memory however many clips there are. The sound is compressed only once, at the end, because compressed pieces leave tiny gaps.
- A reel that is used in a project cannot be removed by accident.
- If a reel is cleaned later, its projects use the clean copy by themselves.

## What went wrong on the way
- **The picture stood still at every cut,** for about 0.14 seconds. Two things helped. The next clip now starts running a moment early, silent and out of sight. And the exact time of every picture is used as the clock, because the player itself only says where it is ten times a second. Now it is 0.04 to 0.08 seconds, where one picture normally takes 0.03.
- **The blurred background was blocky in the preview,** though not in the exported video. It gets a real blur now.

## How it is checked
One test joins clips of different colours, shapes and speeds, and looks at the colour of every single frame: each cut must be at exactly the right one. Another uses a pretend mouse to trim, move, split and undo, closes the app, opens it again, plays the project and exports it.

## What was learned
Measure the thing people see. The first measurement looked at the line, not at the picture, and pointed to the wrong cause.
