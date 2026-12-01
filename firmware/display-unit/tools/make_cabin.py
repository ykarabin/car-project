#!/usr/bin/env python3
"""Cabin picture of the "Світло" page from the three design layers (design/assets/cabin-*.webp).

Writes main/assets/cabin.c and cabin.h: the cabin as opaque RGB565 on the card colour, and per pixel the
strip glow (A8), its position u along the strips (u / 4, 0..250) and the footwell glow (A8). The page tints
the glows with the light colours whenever the choice changes. Needs ffmpeg.

usage: tools/make_cabin.py
"""
import math
import os
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "design", "assets")
OUT = os.path.join(ROOT, "main", "assets")

W, H = 420, 286                      # the card picture: 336 x 229 design units
CROP = (70, 72, 1396, 952)           # the car inside the 1536 x 1024 layers
CARD = (0x14, 0x16, 0x1A)
DASH_SHARE = 1000 * 31 // (31 + 32)  # half the dash (31 of 63 LEDs) against one door (32), per mille
THRESHOLD = 4
# the wheel and the seat backs stand above the footwell glow, in source pixels: the rim between two ellipses
# (cx, cy, rx, ry) with a soft shadow below, the lower spoke, the seat outlines
RIM_OUT = (585, 410, 143, 141)
RIM_IN = (585, 410, 119, 118)
SHADOW = 0.1  # of the outer radii
FEATHER = 3.0  # source pixels over which the glow fades in at an edge
SEAT_SPILL = 7.0  # the glow runs this far onto a seat edge, as in the lit render: better than a dark seam
SPOKE = (((561, 470), (574, 470), (577, 540), (566, 540)), ((604, 470), (617, 470), (614, 540), (603, 540)),
         ((565, 531), (615, 531), (610, 547), (570, 547)))
SEATS = (((338, 740), (348, 707), (358, 694), (368, 680), (378, 666), (389, 653), (399, 646), (410, 643), (430, 642),
          (580, 643), (591, 647), (602, 653), (612, 661), (622, 675), (632, 693), (642, 713), (647, 730), (654, 750),
          (670, 1024), (324, 1024)),
         ((886, 750), (892, 730), (896, 720), (904, 704), (914, 686), (922, 672), (932, 659), (945, 651), (960, 646),
          (976, 643), (1120, 643), (1141, 647), (1156, 654), (1168, 663), (1178, 677), (1186, 694), (1194, 712),
          (1200, 730), (1204, 750), (1222, 1024), (870, 1024)))


def rgba(name):
    x, y, w, h = CROP
    cmd = ["ffmpeg", "-v", "error", "-i", os.path.join(SRC, name),
           "-vf", f"crop={w}:{h}:{x}:{y},scale={W}:{H}:flags=lanczos",
           "-f", "rawvideo", "-pix_fmt", "rgba", "-"]
    data = subprocess.run(cmd, check=True, capture_output=True).stdout
    assert len(data) == W * H * 4, name
    return data


def strip_u(px, py):
    """u in per mille for a pixel of the picture, from its position in the source layers"""
    x, y, w, h = CROP
    sx = x + (px + 0.5) * w / W
    sy = y + (py + 0.5) * h / H
    if sy < 345:
        return min(1.0, abs(sx - 768) / 352) * DASH_SHARE
    return DASH_SHARE + max(0.0, min(1.0, (sy - 400) / 390)) * (1000 - DASH_SHARE)


def inside(poly, x, y):
    hit = False
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            hit = not hit
    return hit


def outside(poly, x, y):
    """signed distance to the outline, negative inside"""
    d = float("inf")
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        dx, dy = x1 - x0, y1 - y0
        t = max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
        d = min(d, math.hypot(x - x0 - t * dx, y - y0 - t * dy))
    return -d if inside(poly, x, y) else d


def fade(d):
    return min(1.0, max(0.0, d / FEATHER))


def open_floor(px, py):
    """share of the pixel not hidden by the wheel or a seat, 2 x 2 samples"""
    x, y, w, h = CROP
    seen = 0
    for j in range(2):
        for i in range(2):
            seen += visible(x + (px + (i + 0.5) / 2) * w / W, y + (py + (j + 0.5) / 2) * h / H)
    return seen / 4


def ellipse(e, x, y):
    cx, cy, rx, ry = e
    return (((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2) ** 0.5


def visible(sx, sy):
    """how much of the footwell glow shows at a source pixel, 0..1"""
    k = min(fade(outside(s, sx, sy) + SEAT_SPILL) for s in SEATS)
    k = min(k, min(fade(outside(s, sx, sy)) for s in SPOKE))
    rim_in = (1 - ellipse(RIM_IN, sx, sy)) * RIM_IN[3]
    shadow = min(1.0, max(0.0, (ellipse(RIM_OUT, sx, sy) - 1) / SHADOW))
    return k * max(fade(rim_in), shadow)


def glow(data, i):
    r, g, b, a = data[i:i + 4]
    return a * (r + g + b) // 765


def c_array(name, data):
    rows = [",".join(f"0x{v:02x}" for v in data[i:i + 24]) for i in range(0, len(data), 24)]
    return (f"const LV_ATTRIBUTE_LARGE_CONST uint8_t {name}[{len(data)}] __attribute__((aligned(4))) = {{\n  "
            + ",\n  ".join(rows) + "\n};\n\n")


def main():
    base, strips, feet = rgba("cabin-top.webp"), rgba("cabin-strips.webp"), rgba("cabin-feet.webp")
    rgb565, s_a8, s_u, f_a8 = bytearray(), bytearray(W * H), bytearray(W * H), bytearray(W * H)
    for p in range(W * H):
        i = p * 4
        a = base[i + 3]
        r, g, b = [(base[i + c] * a + CARD[c] * (255 - a)) // 255 for c in range(3)]
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        rgb565 += bytes((v & 0xFF, v >> 8))
        k = glow(strips, i)
        if k > THRESHOLD:
            s_a8[p] = k
            s_u[p] = int(round(strip_u(p % W, p // W) / 4))
        k = glow(feet, i)
        if k > THRESHOLD:
            k = int(k * open_floor(p % W, p // W))
        if k > THRESHOLD:
            f_a8[p] = k
    with open(os.path.join(OUT, "cabin.c"), "w") as f:
        f.write("/* generated by tools/make_cabin.py */\n#include \"cabin.h\"\n\n")
        f.write(c_array("cabin_map", rgb565).replace("const LV_ATTRIBUTE_LARGE_CONST uint8_t cabin_map",
                                                      "static const LV_ATTRIBUTE_LARGE_CONST uint8_t cabin_map"))
        f.write("const lv_image_dsc_t img_cabin = {\n"
                "  .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, "
                f".w = {W}, .h = {H}, .stride = {W * 2}}},\n"
                "  .data_size = sizeof(cabin_map),\n  .data = cabin_map,\n};\n\n")
        f.write(c_array("cabin_strips_a8", s_a8))
        f.write(c_array("cabin_strips_u", s_u))
        f.write(c_array("cabin_feet_a8", f_a8))
    with open(os.path.join(OUT, "cabin.h"), "w") as f:
        f.write("/* generated by tools/make_cabin.py */\n#pragma once\n#include \"lvgl.h\"\n\n"
                f"#define CABIN_W {W}U\n#define CABIN_H {H}U\n\n"
                "LV_IMAGE_DECLARE(img_cabin);   /* RGB565 on the card colour */\n"
                "extern const uint8_t cabin_strips_a8[CABIN_W * CABIN_H];   /* strip glow */\n"
                "extern const uint8_t cabin_strips_u[CABIN_W * CABIN_H];    /* u / 4 along the strips */\n"
                "extern const uint8_t cabin_feet_a8[CABIN_W * CABIN_H];     /* footwell glow */\n")
    print(f"cabin {W}x{H}: {len(rgb565) // 1024} KB picture, 3 x {W * H // 1024} KB masks")


if __name__ == "__main__":
    main()
