"""Renders the mouse of the Controls tab and the small mouse icons for key caps.

White shapes on a transparent background; the mod tints them when it draws them. Everything is drawn here from
code, so the pictures are the mod's own.

Output, in assets/ui/input:
- mouse.png, mouse-body.png and mouse-side.png, 300x500 pixels: the outline of the mouse, its inside, and its side,
  which shows below the top, as on the keys of the keyboard.
- mouse-<button>.png, the same size: one picture per button to lay over it. The two main buttons have a side too:
  mouse-<button>-side.png.
- icon-<button>.png, 72x72 pixels: a small mouse with one button marked.

Requirements: Python 3, pycairo (or cairocffi), Pillow.
    pip install pycairo pillow
    python tools/art/input_icons.py
"""

import math
import pathlib

from PIL import Image

try:
    import cairo
except ImportError:  # cairocffi has the same interface
    import cairocffi as cairo

OUTPUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "ui" / "input"

BUTTONS = ("left", "right", "middle", "wheel-up", "wheel-down", "back", "forward")

W, H = 300, 500


def save(surface, name):
    surface.flush()
    width, height = surface.get_width(), surface.get_height()
    image = Image.frombuffer("RGBA", (width, height), bytes(surface.get_data()), "raw", "BGRA", surface.get_stride(), 1)
    # Only the coverage matters: the mod multiplies white by the tint.
    white = Image.new("L", (width, height), 255)
    Image.merge("RGBA", (white, white, white, image.split()[3])).save(OUTPUT / f"{name}.png")


def context(width, height, scale=1.0):
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, width, height)
    c = cairo.Context(surface)
    c.scale(scale, scale)
    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    return surface, c


def rounded(c, x, y, width, height, r):
    c.new_sub_path()
    c.arc(x + width - r, y + r, r, -math.pi / 2, 0)
    c.arc(x + width - r, y + height - r, r, 0, math.pi / 2)
    c.arc(x + r, y + height - r, r, math.pi / 2, math.pi)
    c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi)
    c.close_path()


def outline(c, inset=0.0):
    """The mouse seen from above: broad shoulders, a slight waist, a round back."""
    l, r, t, b = 18 + inset, W - 18 - inset, 10 + inset, H - 10 - inset
    mid = W / 2
    c.move_to(mid, t)
    c.curve_to(mid + 78, t, r - 4, t + 34, r - 2, t + 120)
    c.curve_to(r - 1, t + 180, r - 12, t + 205, r - 8, t + 262)
    c.curve_to(r + 6, t + 372, r - 34, b, mid, b)
    c.curve_to(l + 34, b, l - 6, t + 372, l + 8, t + 262)
    c.curve_to(l + 12, t + 205, l + 1, t + 180, l + 2, t + 120)
    c.curve_to(l + 4, t + 34, mid - 78, t, mid, t)
    c.close_path()


BUTTON_BOTTOM = 214
SIDE = 20  # how much of a side shows


def wheel_slot(c, inset=0.0):
    rounded(c, W / 2 - 27 + inset, 66 + inset, 54 - 2 * inset, 104 - 2 * inset, 27 - inset)


def mouse_body():
    surface, c = context(W, H)
    outline(c)
    c.set_line_width(6)
    c.stroke()
    # The seam between the buttons and the palm rest, and the one between the buttons.
    c.save()
    outline(c, 3)
    c.clip()
    c.set_line_width(4)
    c.move_to(0, BUTTON_BOTTOM + 10)
    c.curve_to(W * 0.3, BUTTON_BOTTOM - 10, W * 0.7, BUTTON_BOTTOM - 10, W, BUTTON_BOTTOM + 10)
    c.stroke()
    c.move_to(W / 2, 0)
    c.line_to(W / 2, 66)
    c.move_to(W / 2, 170)
    c.line_to(W / 2, BUTTON_BOTTOM - 5)
    c.stroke()
    c.restore()
    wheel_slot(c)
    c.set_line_width(5)
    c.stroke()
    # Side buttons.
    for y in (236, 296):
        rounded(c, 26, y, 20, 52, 9)
    c.set_line_width(4)
    c.stroke()
    save(surface, "mouse")


def mouse_fill():
    """The inside of the mouse, and its side: what shows below the top, as on the keys of the keyboard."""
    surface, c = context(W, H)
    outline(c)
    c.fill()
    save(surface, "mouse-body")

    surface, c = context(W, H)
    outline(c)
    c.fill()
    c.set_operator(cairo.OPERATOR_DEST_OUT)
    c.translate(0, -SIDE)
    outline(c)
    c.fill()
    c.rectangle(0, 0, W, H * 0.6)
    c.fill()
    save(surface, "mouse-side")


def button_area(c, name, bottom):
    """The path of a main button down to `bottom`, clipped to its half of the mouse."""
    left = 0 if name == "left" else W / 2
    c.rectangle(left, 0, W / 2, H)
    c.clip()
    c.move_to(0, 0)
    c.line_to(W, 0)
    c.line_to(W, bottom + 10)
    c.curve_to(W * 0.7, bottom - 10, W * 0.3, bottom - 10, 0, bottom + 10)
    c.close_path()


def mouse_button_side(name):
    """The side of a main button, along the seam at its bottom."""
    surface, c = context(W, H)
    outline(c)
    c.clip()
    button_area(c, name, BUTTON_BOTTOM)
    c.fill()
    c.set_operator(cairo.OPERATOR_DEST_OUT)
    button_area(c, name, BUTTON_BOTTOM - SIDE)
    c.fill()
    wheel_slot(c)
    c.fill()
    save(surface, f"mouse-{name}-side")


def mouse_button(name):
    surface, c = context(W, H)
    if name in ("left", "right"):
        outline(c)
        c.clip()
        button_area(c, name, BUTTON_BOTTOM)
        c.fill()
        c.set_operator(cairo.OPERATOR_DEST_OUT)
        wheel_slot(c)
        c.fill()
    elif name == "middle":
        rounded(c, W / 2 - 15, 105, 30, 26, 7)
        c.fill()
    elif name in ("wheel-up", "wheel-down"):
        # An arrow at the top or the bottom of the wheel.
        y, d = (96, -1) if name == "wheel-up" else (140, 1)
        c.move_to(W / 2 - 12, y)
        c.line_to(W / 2, y + d * 14)
        c.line_to(W / 2 + 12, y)
        c.close_path()
        c.fill_preserve()
        c.set_line_width(4)
        c.stroke()
    else:
        rounded(c, 30, 300 if name == "back" else 240, 12, 44, 6)
        c.fill()
    save(surface, f"mouse-{name}")


def icon(name):
    """Laid out on a 24x24 grid."""
    surface, c = context(72, 72, 3.0)
    x, w = 5.6, 12.8
    c.set_line_width(1.5)

    def body():
        rounded(c, x, 2, w, 20, 6.2)

    if name in ("left", "right"):
        c.save()
        body()
        c.clip()
        c.rectangle(x if name == "left" else 12, 2, w / 2, 8.6)
        c.fill()
        c.restore()
    body()
    c.stroke()
    if name in ("left", "right"):
        c.move_to(x, 10.6)
        c.line_to(x + w, 10.6)
        c.move_to(12, 2)
        c.line_to(12, 10.6)
        c.stroke()
    elif name == "middle":
        rounded(c, 10, 5, 4, 7, 2)
        c.fill()
    elif name in ("wheel-up", "wheel-down"):
        rounded(c, 10.9, 9.2, 2.2, 5.6, 1.1)
        c.fill()
        y, d = (7.6, -1) if name == "wheel-up" else (16.4, 1)
        c.move_to(9.2, y)
        c.line_to(12, y + d * 2.9)
        c.line_to(14.8, y)
        c.close_path()
        c.fill()
    else:
        c.set_line_width(1.2)
        c.move_to(12, 2)
        c.line_to(12, 8.5)
        c.stroke()
        rounded(c, x - 2.4, 12.6 if name == "back" else 7.2, 3.6, 4.6, 1.2)
        c.fill()
    save(surface, f"icon-{name}")


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    mouse_body()
    mouse_fill()
    for name in BUTTONS:
        mouse_button(name)
        icon(name)
    for name in ("left", "right"):
        mouse_button_side(name)


if __name__ == "__main__":
    main()
