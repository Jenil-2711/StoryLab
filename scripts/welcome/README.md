# The room on the welcome page

The room was built and lit with [Blender](https://www.blender.org), from the scripts in this folder. Nothing in it is a photo or someone else's work. You only need them to change the room, not to build StoryLab.

```bash
pip install bpy==5.1.2 numpy pillow
python clips.py "$PWD/out" peak sea street dune wood camp
for light in screen neon soft; do python room.py out="$PWD/out/$light.png" w=1920 spp=170 group=$light; done
python room.py out="$PWD/out/mask.png" w=1920 spp=48 group=mask
python prepare.py out ../../assets/welcome
```

This takes about 20 minutes. Each light is painted by itself, as if the screen were white. The app then gives the screen the colour of the clip it shows, and the whole room follows.
