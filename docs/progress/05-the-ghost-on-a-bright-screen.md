# 5. The ghost on a bright screen

**Kind:** Bug fix

## What happened
A cleaned reel looked perfect on a dim screen. With the brightness turned up, the logo and handle could still be seen faintly on the black areas.

## Why
Working backwards to the real picture always leaves a little noise. On black it was only a few steps brighter than the background: invisible on a dim screen, clear on a bright one.

## The fix
Where the picture around the watermark is plain, such as black bars or a flat colour, there is no detail to bring back. Those areas now get the plain colour of the picture around them.

Checking every frame, not just a few, also found a single frame where the handle flashed as it first appeared. A bright edge below it had confused the search for its position. The search now looks at the upright strokes of the letters instead.

## How it is checked
A new test cleans a watermark off pure black and counts every pixel that is even slightly brighter than black. It fails if there is on average one or more per frame.

## What was learned
Test the way people really watch, and turn the brightness up. A few good-looking frames are not proof that all of them are good.
