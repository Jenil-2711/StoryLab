# 4. A cleaner clean

**Kind:** Improvement

## Why
The first watermark removal worked, but the result looked blurry where the watermark had been. It covered the whole area with a guess, including the gaps between letters where the real picture was still visible.

## What was found
The watermark is not just white letters. Measured on real reels, it is:

- white paint that is partly see-through: 85% solid for the logo, 70% for the circle inside it, and nearly 100% for the handle
- a soft shadow around it that darkens the picture by about 5%

The old version copied that shadow into its guess, which left grey smudges on white areas.

## What was built
- StoryLab measures how solid every pixel of the watermark is and works backwards to the real picture. Only the solid centre of each line is still guessed, and that is a few pixels wide.
- It measures how strong the watermark is in every frame, so fades are followed exactly and frames without a watermark are not touched.
- While the logo pops up at the start, the picture from just before is carried forward.

## What went wrong on the way
- Working backwards left coloured outlines, because video compression mixes the letters with the picture at their edges. Those pixels are now trusted less.
- A song name that scrolled slowly was mistaken for one that stands still, and stayed readable. It now has to look the same early and late.
- Borrowing the handle's shape from the other side left thin lines, because it sat half a pixel off. Each side now uses its own shape when it can.

## What is still not perfect
On a very busy picture, such as a crowd or small moving text, a faint trace can remain. A scrolling song name is still filled in by guessing.

## What was learned
Understand how something was made before trying to undo it.
