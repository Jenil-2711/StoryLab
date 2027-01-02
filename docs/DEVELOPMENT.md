# Development

How to build StoryLab, where things are, and how it is tested.

## Build and run

A Mac or Linux computer with a C++17 compiler, CMake 3.16 or later, and ffmpeg 5.1 or later. The app window also needs Qt 6 with Multimedia; without it, only the command is built.

```bash
cmake -S . -B build
cmake --build build
./build/storylab --help
open build/StoryLab.app        # on a Mac; on Linux: ./build/storylab_app
```

## Test

```bash
ctest --test-dir build --output-on-failure --parallel 3
```

The tests draw small clips with ffmpeg while they run, so no real reels are needed. GitHub runs them on Linux after every push, with a checker that finds memory mistakes. On a Mac, run them yourself before pushing, or start them by hand from the Actions tab.

## Measure

```bash
./build/storylab score "my reels"
```

This cleans each reel for a moment and measures it: how clearly the watermark still shows, flicker, changes to the rest of the picture, sound, time and memory. Run it before and after changing how cleaning works.

## Project layout

```
CMakeLists.txt
src/
  main.cpp              the command: reads what you typed and shows the result
  engine/               all the video work, used by the command and the window
    clean.cpp           runs the cleaning from start to finish and saves the new file
    end_card.cpp        finds the end card
    watermark.cpp       finds the watermark and takes it off each frame
    marks.cpp           works with boxes drawn by hand, and does the blurring and cropping
    healer.cpp          brings back hidden pixels from nearby frames
    fill.cpp            fills gaps in a picture from what is around them
    score.cpp           measures how well a reel was cleaned
    parallel.h          shares work between the processor's cores
    export.cpp          makes one video out of clips, texts and music
    save.cpp            gives a file its real name only when it is complete
    frames.cpp          reads a video as plain pictures
    video_info.cpp      reads length, size, frame rate and sound
    process.cpp         runs ffmpeg
  app/                  the app window
    main_window.cpp     switches between the screens, adds and removes reels
    welcome_page.cpp    the very first screen, with the ways to begin
    room.cpp            the room at night on that screen, and its working monitor
    home_page.cpp       the home screen, with your projects and reels as cards
    editor_page.cpp     the screen for one reel, with Quick Clean and Download
    project_page.cpp    the screen for making a video out of clips
    project.cpp         the clips of a project, undo and redo, and saving
    clip_timeline.cpp   texts, clips and music in rows, to trim, move and split
    text_art.cpp        draws the texts, for the preview and for the export
    sounds.cpp          sound waves, and finding the beat
    dial.cpp            a slider with a name and a value
    stage.cpp           shows a project and plays from one clip to the next
    exporter.cpp        exports in the background
    player.cpp          plays the original and the clean reel
    timeline.cpp        the strip of pictures of one reel
    library.cpp         remembers your reels and your choices
    queue.cpp           the reels waiting to be cleaned, one after another
    cleaner.cpp         cleans in the background, so the window never freezes
    pictures.cpp        small pictures from a video
    theme.cpp           colours, icons and the style of every control
assets/                 pictures that are built into the app
scripts/welcome/        makes the room on the welcome page; only needed to change it
tests/                  the automatic tests, for the engine and for the window
docs/
  DEVELOPMENT.md        this page
  progress/             the story of every change, and the roadmap
```

## Rules the code follows

- The original file is never changed, and an existing file is never replaced.
- A new file gets its real name only when it is complete, so a failure never leaves half a video.
- If only the end is cut, the video is copied instead of saved again whenever that is exact, so no quality is lost.
- Reels are never added to the repository. `.gitignore` leaves videos out.
