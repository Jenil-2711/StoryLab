"""Puts the pictures from room.py and clips.py into assets/welcome.

    python prepare.py <folder with the pictures> <assets/welcome>

The folder must hold screen.png, neon.png, soft.png, mask.png and the films.
"""

import sys

import numpy as np
from PIL import Image, ImageEnhance

source, target = sys.argv[1:3]


def load(name):
    """A picture with its see-through parts made black, and how solid it is."""
    image = np.asarray(Image.open(f"{source}/{name}.png").convert("RGBA"), np.float32) / 255
    return image[..., :3] * image[..., 3:], image[..., 3]


def save(values, name, quality):
    pixels = (np.clip(values, 0, 1) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(pixels).save(f"{target}/{name}.jpg", quality=quality, subsampling=0, optimize=True)


soft, solid = load("soft")
screen, _ = load("screen")
neon, _ = load("neon")
seen = np.asarray(Image.open(f"{source}/mask.png").convert("L"), np.float32) / 255

room = 1 - (1 - soft) * (1 - neon)
save(room, "room", 90)
save(screen * (1 - room), "light", 90)  # what white light from the screen adds
save(solid * (1 - seen), "cover", 92)  # where nothing behind the room can be seen

for film in ("peak", "sea", "street", "dune", "wood", "camp"):
    image = Image.open(f"{source}/{film}.png").convert("RGB").resize((640, 360), Image.LANCZOS)
    image = ImageEnhance.Color(ImageEnhance.Contrast(image).enhance(1.1)).enhance(1.28)
    y, x = np.mgrid[-1:1:360j, -1:1:640j]
    dark = 1 - 0.28 * np.clip((x * x + y * y) / 2, 0, 1)
    save(np.asarray(image, np.float32) / 255 * dark[..., None], film, 86)
