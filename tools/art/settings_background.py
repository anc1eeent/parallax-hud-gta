"""Renders the silhouettes of the settings screen background.

The mod draws the green gradient itself and puts this picture over it, in the bottom-right corner:
flat shapes in the style of San Andreas' artwork backgrounds (a jet, a street lamp, low-rise blocks
with a billboard and a water tower, the road). Everything is drawn here from code; no game files are
used.

Output: assets/ui/settings-silhouettes.png, cropped to the shapes. Its right and bottom edges are
the screen's right and bottom edges; one pixel of the picture is one unit of the 1920x1080 canvas.

Requirements: Python 3, pycairo (or cairocffi), Pillow, NumPy.
    pip install pycairo pillow numpy
    python tools/art/settings_background.py
"""

import math
import pathlib

import numpy as np
from PIL import Image, ImageChops, ImageFilter

try:
    import cairo
except ImportError:  # cairocffi has the same interface
    import cairocffi as cairo

# Shapes are laid out on a 960x540 grid and rendered at twice that size.
W, H = 960, 540
SCALE = 2
OUT_W, OUT_H = W * SCALE, H * SCALE
GROUND = H - 62  # top of the road

# One shade of green per layer, from far (light, close to the background) to near (dark).
SKY = ((70, 104, 66), 0.55)
FAR = ((98, 135, 91), 0.50)
MID = ((64, 96, 60), 0.75)
NEAR = ((38, 60, 37), 0.92)

OUTPUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "ui" / "settings-silhouettes.png"


def new_layer():
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, OUT_W, OUT_H)
    context = cairo.Context(surface)
    context.scale(SCALE, SCALE)
    context.set_source_rgba(1, 1, 1, 1)
    return surface, context


def coverage(surface):
    """The layer's shapes as a grayscale mask."""
    surface.flush()
    image = Image.frombuffer("RGBA", (OUT_W, OUT_H), bytes(surface.get_data()), "raw", "BGRA", 0, 1)
    return image.split()[3]


def jet(c, x, y, length, angle):
    c.save()
    c.translate(x, y)
    c.rotate(math.radians(angle))
    s = length / 100
    # fuselage with a rounded nose and the tail fin
    c.move_to(-50 * s, 0)
    c.curve_to(-50 * s, -4 * s, -44 * s, -5 * s, -38 * s, -5 * s)
    c.line_to(36 * s, -5 * s)
    c.line_to(48 * s, -20 * s)
    c.line_to(55 * s, -20 * s)
    c.line_to(52 * s, -3 * s)
    c.line_to(50 * s, 2 * s)
    c.line_to(-40 * s, 4 * s)
    c.curve_to(-46 * s, 4 * s, -50 * s, 3 * s, -50 * s, 0)
    c.close_path()
    c.fill()
    for points in (
        [(-6, 1), (14, 1), (26, 14), (20, 14)],  # near wing
        [(-2, -3), (12, -3), (20, -11), (16, -11)],  # far wing
        [(40, -1), (50, -1), (56, 6), (52, 6)],  # tail plane
    ):
        c.move_to(points[0][0] * s, points[0][1] * s)
        for px, py in points[1:]:
            c.line_to(px * s, py * s)
        c.close_path()
        c.fill()
    c.rectangle(2 * s, 4 * s, 9 * s, 4 * s)  # engine
    c.fill()
    c.restore()


def water_tower(c, x, base, w, h):
    leg = h * 0.45
    tank = h - leg
    for lx in (x + 2, x + w - 4):
        c.rectangle(lx, base - leg, 2, leg)
    c.fill()
    c.set_line_width(1.2)
    c.move_to(x + 3, base)
    c.line_to(x + w - 3, base - leg)
    c.move_to(x + w - 3, base)
    c.line_to(x + 3, base - leg)
    c.stroke()
    c.rectangle(x, base - leg - tank * 0.8, w, tank * 0.8)
    c.move_to(x - 1, base - leg - tank * 0.8)
    c.line_to(x + w / 2, base - h)
    c.line_to(x + w + 1, base - leg - tank * 0.8)
    c.close_path()
    c.fill()


def billboard(c, x, base, w, h):
    post = h * 0.4
    for px in (x + w * 0.2, x + w * 0.75):
        c.rectangle(px, base - post, 3, post)
    c.fill()
    c.set_line_width(1.2)
    c.move_to(x + w * 0.2, base)
    c.line_to(x + w * 0.75 + 3, base - post)
    c.move_to(x + w * 0.75 + 3, base)
    c.line_to(x + w * 0.2, base - post)
    c.stroke()
    c.rectangle(x, base - h, w, h - post)  # panel
    c.rectangle(x - 4, base - post - 3, w + 8, 3)  # catwalk
    c.fill()


def street_lamp(c, x, base, h, reach):
    c.move_to(x - 2.5, base)
    c.line_to(x - 1.5, base - h + 20)
    c.line_to(x + 1.5, base - h + 20)
    c.line_to(x + 2.5, base)
    c.close_path()
    c.fill()
    c.set_line_width(3)
    c.move_to(x, base - h + 22)
    c.curve_to(x, base - h - 4, x - reach * 0.3, base - h, x - reach, base - h + 2)
    c.stroke()
    c.move_to(x - reach + 6, base - h)
    c.curve_to(x - reach, base - h - 2, x - reach - 16, base - h + 1, x - reach - 18, base - h + 6)
    c.line_to(x - reach + 6, base - h + 6)
    c.close_path()
    c.fill()
    c.rectangle(x - 5, base - 10, 10, 10)
    c.fill()


def sky_layer():
    surface, c = new_layer()
    jet(c, 790, 262, 120, 10)
    return coverage(surface)


def far_layer():
    surface, c = new_layer()
    x = 470
    for w, h in [(60, 92), (34, 130), (70, 108), (28, 150), (56, 120), (80, 100), (40, 170), (64, 112), (50, 140), (70, 96)]:
        c.rectangle(x, GROUND - h, w, h)
        x += w
    c.fill()
    return coverage(surface)


def mid_layer():
    surface, c = new_layer()
    # a long low block with a billboard, a taller one with a water tower, and one at the edge
    c.rectangle(640, GROUND - 96, 170, 96)
    c.rectangle(810, GROUND - 150, 100, 150)
    c.rectangle(910, GROUND - 120, 50, 120)
    c.fill()
    for x, y, w, h in [(660, 104, 22, 8), (770, 102, 16, 6), (850, 158, 18, 8)]:  # roof boxes
        c.rectangle(x, GROUND - y, w, h)
    c.fill()
    billboard(c, 690, GROUND - 96, 96, 62)
    water_tower(c, 872, GROUND - 150, 26, 58)
    c.rectangle(830, GROUND - 176, 2, 26)  # mast
    c.fill()
    return coverage(surface)


def near_layer():
    surface, c = new_layer()
    c.rectangle(0, GROUND, W, H - GROUND)  # road
    c.fill()
    street_lamp(c, 700, GROUND, 200, 52)
    mask = coverage(surface)
    # the road fades in from the left, so it doesn't cut across the whole screen
    fade = np.clip((np.arange(OUT_W) - 300 * SCALE) / (260 * SCALE), 0, 1)
    fade = Image.fromarray((np.tile(fade, (OUT_H, 1)) * 255).astype(np.uint8))
    return ImageChops.multiply(mask, fade)


def tinted(mask, shade, blur):
    color, opacity = shade
    if blur:
        mask = mask.filter(ImageFilter.GaussianBlur(blur * SCALE))
    layer = Image.new("RGBA", (OUT_W, OUT_H), color + (0,))
    layer.putalpha(mask.point(lambda v: int(v * opacity)))
    return layer


def main():
    picture = Image.new("RGBA", (OUT_W, OUT_H), NEAR[0] + (0,))
    for mask, shade, blur in [
        (sky_layer(), SKY, 0.4),
        (far_layer(), FAR, 0.8),
        (mid_layer(), MID, 0.4),
        (near_layer(), NEAR, 0.4),
    ]:
        picture = Image.alpha_composite(picture, tinted(mask, shade, blur))

    # Fully transparent pixels keep a green color instead of black, so the smooth texture sampling
    # at the shapes' edges blends toward green, not toward a dark fringe.
    pixels = np.array(picture)
    empty = pixels[..., 3] == 0
    pixels[empty, :3] = MID[0]
    picture = Image.fromarray(pixels)

    left, top, right, bottom = picture.getbbox(alpha_only=True)
    if right != OUT_W or bottom != OUT_H:
        raise SystemExit("the shapes must reach the right and bottom edges")
    picture = picture.crop((left, top, right, bottom))

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    picture.save(OUTPUT, optimize=True)
    print(f"{OUTPUT}: {picture.width}x{picture.height}")


if __name__ == "__main__":
    main()
