# 13. A real person at the desk

**Kind:** Improvement

## Why
The person on the welcome page was a dark, blurred shape with a fuzzy ball for hair. In a room with this much detail, that stood out.

## What changed
- **Hair:** about 92,000 fine strands. They start on the head, fall away from the crown, and gather in loose locks of different sizes. A few go their own way.
- **Glasses**, which can just be seen past the headphones.
- **A black hoodie** with a hood that hangs down in folds.
- **Sharp instead of blurred.** The app draws the monitor itself, so the camera is free to focus on the person.

They are still built in 3D by the script in `scripts/welcome`. No part of the picture is a photo.

## What went wrong on the way
- The first new hair was made of thick locks, all alike. It looked generated. Real hair differs from strand to strand, so now almost everything does: length, thickness, and how well it stays with its neighbours.
- The folds of the hood broke into sharp pieces, and every test took three minutes. Both had one cause: the points of the cloth were moved one by one, and after each one Blender worked out the whole surface again. Now all directions are read first. A test takes half a minute.

## What was learned
When something is slow and wrong at the same time, look for one cause.
