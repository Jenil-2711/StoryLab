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

The tests draw small clips with ffmpeg while they run, so no real reels are needed. GitHub runs them on Linux after every push. On a Mac, run them yourself before pushing, or start them by hand from the Actions tab.

## Project layout

```
CMakeLists.txt
src/
  main.cpp              the command: reads what you typed and shows the result
  engine/               all the video work, used by the command and the window
    clean.cpp           runs the cleaning from start to finish and saves the new file
    end_card.cpp        finds the end card
    watermark.cpp       finds the watermark and takes it off each frame
    healer.cpp          brings back hidden pixels from nearby frames
    frames.cpp          reads a video as plain pictures
    video_info.cpp      reads length, size, frame rate and sound
    process.cpp         runs ffmpeg
  app/                  the app window
    main_window.cpp     switches between the two screens, adds and removes reels
    home_page.cpp       the first screen, with your reels as cards
    editor_page.cpp     the working screen, with Quick Clean and Download
    player.cpp          plays the original and the clean reel
    timeline.cpp        the strip of pictures you can drag
    library.cpp         remembers your reels
    cleaner.cpp         cleans in the background, so the window never freezes
    pictures.cpp        small pictures from a video
    theme.cpp           colours, icons and the style of every control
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
