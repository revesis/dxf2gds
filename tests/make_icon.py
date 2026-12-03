#!/usr/bin/env python3
"""Draws the application icon (src/app.ico) - graphite field, amber arrow, teal
layout pad. Pure PIL, no external assets."""
import os

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "app.ico")

BG = (20, 24, 26, 255)
EDGE = (231, 163, 62, 255)
TEAL = (79, 179, 169, 255)
AMBER = (231, 163, 62, 255)


def draw(size):
    S = 4  # supersample
    n = size * S
    im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    m = int(n * 0.045)
    r = int(n * 0.18)
    d.rounded_rectangle([m, m, n - m, n - m], radius=r, fill=BG, outline=EDGE, width=max(1, int(n * 0.02)))

    # layout "pad" (a partial ring of the mask), lower left
    cx, cy, rad = int(n * 0.36), int(n * 0.62), int(n * 0.17)
    d.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], outline=TEAL, width=max(2, int(n * 0.055)))
    d.rectangle([cx - rad, cy - rad, cx, cy + rad], fill=BG)
    d.rectangle([cx - rad, cy, cx + rad, cy + rad], fill=BG)
    d.line([cx - rad, cy, cx + rad, cy], fill=TEAL, width=max(1, int(n * 0.03)))
    d.line([cx, cy - rad, cx, cy], fill=TEAL, width=max(1, int(n * 0.03)))

    # arrow to the right
    ay = int(n * 0.40)
    x0, x1 = int(n * 0.52), int(n * 0.80)
    d.line([x0, ay, x1 - int(n * 0.05), ay], fill=AMBER, width=max(2, int(n * 0.075)))
    d.polygon([(x1, ay), (x1 - int(n * 0.13), ay - int(n * 0.10)),
               (x1 - int(n * 0.13), ay + int(n * 0.10))], fill=AMBER)

    return im.resize((size, size), Image.LANCZOS)


def main():
    sizes = [16, 24, 32, 48, 64, 128, 256]
    imgs = [draw(s) for s in sizes]
    imgs[-1].save(OUT, format="ICO", sizes=[(s, s) for s in sizes],
                  append_images=imgs[:-1])
    print("wrote", OUT, os.path.getsize(OUT), "bytes")


if __name__ == "__main__":
    main()
