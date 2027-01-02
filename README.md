<h1 align="center">StoryLab</h1>

<p align="center">Saved a reel to show someone, but the end card and watermark spoil it?<br>One button gives you just the video. Then cut and join them into your own.</p>

<p align="center"><b>For Mac and Linux · Free and open source · Everything stays on your computer</b></p>

<p align="center">
<img src="https://img.shields.io/badge/version-0.8.1-6f9a63" alt="Version 0.8.1">
<img src="https://img.shields.io/badge/C%2B%2B-17-d9874a" alt="C++17">
<a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-c9a94f" alt="MIT license"></a>
</p>

<p align="center"><a href="#install">Install</a> · <a href="#use-it">Use it</a> · <a href="#how-it-works">How it works</a> · <a href="#whats-next">What's next</a> · <a href="#read-more">Read more</a></p>

## Why I made it

I save a lot of motivational and edit-style reels to show my little brother. Every download ends with the same end card and carries a watermark, which spoils them. I wanted a simple tool that fixes that, so I built one, and it is growing into a small video editor.

## Install

On a Mac, with [Homebrew](https://brew.sh):

```bash
xcode-select --install
brew install cmake ffmpeg qt
git clone https://github.com/Jenil-2711/StoryLab.git
cd StoryLab
cmake -S . -B build && cmake --build build
```

## Use it

```bash
open build/StoryLab.app
```

1. Drop a reel into the window.
2. Press **Quick Clean**.
3. Compare **Before** and **After**, then press **Download**.

**Many reels?** Drop them all in, or a whole folder. Press **Clean all**, then **Download all**.

**Did it miss a watermark?** Press **Mark it by hand** and draw a box around it. You can also blur it or crop it away.

Your original is never changed. Space plays and pauses, and the arrow keys move one frame at a time.

### Make a video

1. Press **New project**, and drag your reels onto the timeline.
2. Click a clip to choose it. Drag its white ends to trim it, or drag the clip to move it.
3. Scroll to a moment and press **Split** to cut there. **Delete** removes the chosen clip.
4. Behind **Text**, click a style and write your own words. Drag them on the video to place them.
5. Behind **Music**, add a song of your own. Clips can jump to its beat when you trim them.
6. Press **Export**.

Projects save themselves, and every step can be undone. Your reels are never changed.

### As a command

```bash
./build/storylab clean reel.mp4
```

The clean copy is saved as `reel_clean.mp4` next to the original. `storylab --help` shows everything.

| Command | What it does |
|---|---|
| `storylab clean reel.mp4` | Cut the end card and remove the watermark |
| `storylab clean "my reels"` | Clean every video in a folder |
| `storylab clean reel.mp4 --method blur` | Blur the watermark, or `crop` it away |
| `storylab clean reel.mp4 --keep-watermark` | Only cut the end card, which is faster and keeps full quality |
| `storylab clean reel.mp4 --end 3.9` | Cut a chosen number of seconds instead |
| `storylab clean reel.mp4 -o new.mp4` | Choose the name of the new file |
| `storylab score reel.mp4` | Measure how well it is cleaned |
| `storylab info reel.mp4` | Show length, size, frame rate and sound |

## How it works

1. **End card:** it finds the frozen last picture with the logo on top, and cuts exactly there.
2. **Watermark:** it finds the logo and handle, and follows them as they fade and swap sides.
3. **What was hidden:** the picture behind the watermark usually moves, so the hidden part can be seen a moment earlier or later. Those real pixels are put back.

**Where it is not perfect:** if nothing moves, two things move differently, or the picture scrolls very fast, thin lines are filled in from the picture beside them, and a faint trace can remain.

## What's next

Speed, filters and transitions. The whole plan is in the [roadmap](docs/progress/ROADMAP.md).

## Read more

| To build it | About the project |
|---|---|
| [Development](docs/DEVELOPMENT.md) | [Progress](docs/progress/): every change, bug and lesson |
| [Changelog](CHANGELOG.md) | [Roadmap](docs/progress/ROADMAP.md) |

## Personal use

StoryLab is for reels you saved for yourself and your family. Please keep creators' credit when you share their work.

Released under the [MIT license](LICENSE).
