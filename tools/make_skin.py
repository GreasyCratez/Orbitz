#!/usr/bin/env python3
"""Orbitz skin: only the page's SPEC; the Lab set's shared kit (tools/lab_*.py) paints, bakes and writes everything.

    XY pad:                  |  X Pos        Doppler      Width        Wander
    X Pos across,            |  Y Pos        Distance     Air          Glide
    Y Pos up and down        |  Radius       Size         Shape        Mix
                             |  Speed        Follow       Reverse      Level

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import math

from PIL import ImageDraw

import lab_skin


def pad_art(im, colours):
    """The listener in the middle, seen from above, rings of distance, and one source on its way round."""
    d = ImageDraw.Draw(im, "RGBA")
    w, h = im.size
    cx, cy = w / 2, h / 2
    for k, a in ((1, 170), (2, 135), (3, 105), (4, 80)):            # a ring every quarter unit, same shape as the pad
        rx, ry = k * w / 9.4, k * h / 9.4
        d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], outline=colours[1] + (a,), width=4)
    for i in range(26):                                             # the source and the trail behind it
        ang = math.radians(-62 - i * 7.5)
        x, y = cx + 3 * w / 9.4 * math.cos(ang), cy + 3 * h / 9.4 * math.sin(ang)
        s = 20 * (1 - i / 26) + 3
        d.ellipse([x - s, y - s, x + s, y + s], fill=(colours[2] if i == 0 else colours[0]) + (int(225 * (1 - i / 27)),))
    for sx in (-1, 1):                                              # ears, then the head over them
        d.ellipse([cx + sx * 38 - 12, cy - 20, cx + sx * 38 + 12, cy + 20], fill=colours[0] + (190,))
    d.polygon([(cx - 13, cy - 33), (cx, cy - 56), (cx + 13, cy - 33)], fill=colours[0] + (190,))
    d.ellipse([cx - 38, cy - 38, cx + 38, cy + 38], fill=(15, 14, 14, 255), outline=colours[0] + (220,), width=6)


def icon(d, colours):
    """a body with a moon on a tilted orbit; the near side of the orbit passes in front"""
    a, b, c = colours

    def orbit(lo, hi):
        for i in range(lo, hi):
            q = math.radians(i)
            u, v = 178 * math.cos(q), 62 * math.sin(q)
            x, y = 240 + u * 0.92 + v * 0.38, 212 - u * 0.38 + v * 0.92
            d.ellipse([x - 10, y - 10, x + 10, y + 10], fill=b)

    orbit(180, 360)
    d.ellipse([240 - 82, 212 - 82, 240 + 82, 212 + 82], fill=a)
    orbit(0, 180)
    d.ellipse([385 - 38, 118 - 38, 385 + 38, 118 + 38], fill=c, outline=(20, 18, 18), width=10)


SPEC = {
    "name": "Orbitz",
    "type": "Mod",
    "colours": [(172, 146, 226), (84, 190, 182), (236, 180, 70)],
    "tagline": "doppler orbit",
    "columns": [["X Pos", "Y Pos", "Radius", "Speed"],
                ["Doppler", "Distance", "Size", "Follow"],
                ["Width", "Air", "Shape", "Reverse"]],
    "bipolar": {"X Pos", "Y Pos"},
    "tabs": ["Orbit", "Space", "Path"],
    "pad_title": "Orbit Center",
    "pad": {"x": "X Pos", "y": "Y Pos", "x_label": "Left - Right", "y_label": "Back - Front"},
    "pad_art": pad_art,
    "icon": icon,
}

if __name__ == "__main__":
    lab_skin.run(SPEC)
