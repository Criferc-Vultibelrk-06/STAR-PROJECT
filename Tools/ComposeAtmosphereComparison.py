"""Compose matched before/after frames from CaptureAtmosphereViews.ps1 into labelled JPEG pairs.

    python Tools/ComposeAtmosphereComparison.py Saved/AtmosphereViews/Before Saved/AtmosphereViews/After \
        Docs/Images/AtmosphericVisuals 01_basin_ground 04_below_cloud_base ...

Every output is <name>.jpg: left = first folder, right = second folder, same size, no grading.
A name of the form a+b puts frame a of the first folder next to frame b of the second folder
(used for preset and shadow pairs that come from the same run). Needs Pillow.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

WIDTH = 960  # each half; frames are 1280x720 and are downscaled with Lanczos


def label(img, text):
    d = ImageDraw.Draw(img)
    d.rectangle((0, 0, 8 + 7 * len(text), 20), fill=(0, 0, 0))
    d.text((5, 4), text, fill=(255, 255, 255))


def main():
    left_dir, right_dir, out_dir = (Path(p) for p in sys.argv[1:4])
    names = sys.argv[4:]
    out_dir.mkdir(parents=True, exist_ok=True)
    left_tag, right_tag = left_dir.name, right_dir.name
    for name in names:
        a, b = (name.split("+") + [name])[:2]
        l = Image.open(left_dir / f"{a}.png").convert("RGB")
        r = Image.open(right_dir / f"{b}.png").convert("RGB")
        h = round(l.height * WIDTH / l.width)
        l, r = l.resize((WIDTH, h), Image.LANCZOS), r.resize((WIDTH, h), Image.LANCZOS)
        label(l, f"{left_tag}: {a}")
        label(r, f"{right_tag}: {b}")
        pair = Image.new("RGB", (2 * WIDTH + 4, h), (0, 0, 0))
        pair.paste(l, (0, 0))
        pair.paste(r, (WIDTH + 4, 0))
        target = out_dir / f"{b if '+' in name else a}.jpg"
        pair.save(target, quality=86, optimize=True)
        print(target)


if __name__ == "__main__":
    main()
