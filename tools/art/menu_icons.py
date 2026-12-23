"""Renders the icons of the pause menu.

White shapes on a transparent background; the mod tints them when it draws them. Every icon has two
versions: outlined for the items in the list, and filled ("-filled") for the selected one. Everything is
drawn here from code, so the icons are the mod's own.

Output: assets/ui/icons/*.png, 72x72 pixels. The mod draws them 32 units large on its 1920x1080 canvas, so
they stay sharp up to 4K.

Requirements: Python 3, pycairo (or cairocffi).
    pip install pycairo
    python tools/art/menu_icons.py
"""

import math
import pathlib
import struct
import zlib

try:
    import cairo
except ImportError:  # cairocffi has the same interface
    import cairocffi as cairo

GRID = 24  # icons are laid out on a 24x24 grid
SIZE = 72
STROKE = 1.7

OUTPUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "ui" / "icons"


def polygon(c, points):
    c.move_to(*points[0])
    for point in points[1:]:
        c.line_to(*point)
    c.close_path()


def line(c, x1, y1, x2, y2):
    c.move_to(x1, y1)
    c.line_to(x2, y2)


def circle(c, x, y, radius):
    c.new_sub_path()
    c.arc(x, y, radius, 0, 2 * math.pi)


def erase(c, draw):
    """Runs draw() so that it cuts holes instead of adding shapes."""
    c.save()
    c.set_operator(cairo.OPERATOR_DEST_OUT)
    draw()
    c.restore()


def map_icon(c, filled):
    """A folded map."""
    polygon(c, [(3, 6), (9, 3.8), (15, 6), (21, 3.8), (21, 18), (15, 20.2), (9, 18), (3, 20.2)])
    if filled:
        c.fill_preserve()
    c.stroke()

    def folds():
        line(c, 9, 3.8, 9, 18)
        line(c, 15, 6, 15, 20.2)
        c.stroke()

    if filled:
        erase(c, folds)
    else:
        folds()


def game_icon(c, filled):
    """A floppy disk: the page is about saved games."""
    polygon(c, [(4, 4), (16.5, 4), (20, 7.5), (20, 20), (4, 20)])
    if filled:
        c.fill_preserve()
    c.stroke()

    def details():
        c.move_to(8, 4)
        c.line_to(8, 8.5)
        c.line_to(14, 8.5)
        c.line_to(14, 4)
        c.move_to(7.5, 20)
        c.line_to(7.5, 13)
        c.line_to(16.5, 13)
        c.line_to(16.5, 20)
        c.stroke()

    if filled:
        erase(c, details)
    else:
        details()


def brief_icon(c, filled):
    """A sheet of paper with a few lines of text."""
    polygon(c, [(5, 3), (19, 3), (19, 21), (5, 21)])
    if filled:
        c.fill_preserve()
    c.stroke()

    def text():
        line(c, 8.5, 8, 15.5, 8)
        line(c, 8.5, 12, 15.5, 12)
        line(c, 8.5, 16, 12.5, 16)
        c.stroke()

    if filled:
        erase(c, text)
    else:
        text()


def stats_icon(c, filled):
    """A bar chart."""
    for x, top in ((3.5, 13), (10, 8), (16.5, 3.5)):
        c.rectangle(x, top, 4, 20.5 - top)
        if filled:
            c.fill_preserve()
        c.stroke()


def settings_icon(c, filled):
    """Three sliders."""
    knob = 2.4
    for y, x in ((5.5, 15.5), (12, 8), (18.5, 14)):
        line(c, 3, y, x - knob, y)
        line(c, x + knob, y, 21, y)
        c.stroke()
        circle(c, x, y, knob)
        if filled:
            c.fill_preserve()
        c.stroke()


def quit_icon(c, filled):
    """A door with an arrow leading out of it."""
    polygon(c, [(4, 3.5), (13, 3.5), (13, 20.5), (4, 20.5)])
    if filled:
        c.fill_preserve()
    c.stroke()

    def arrow():
        line(c, 9, 12, 21, 12)
        c.move_to(17.5, 8.5)
        c.line_to(21, 12)
        c.line_to(17.5, 15.5)

    # A gap around the arrow separates it from the door.
    c.set_line_width(STROKE * 3)
    erase(c, lambda: (arrow(), c.stroke()))
    c.set_line_width(STROKE)
    arrow()
    c.stroke()


ICONS = {
    "map": map_icon,
    "game": game_icon,
    "brief": brief_icon,
    "stats": stats_icon,
    "settings": settings_icon,
    "quit": quit_icon,
}


def render(draw, filled, path):
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, SIZE, SIZE)
    c = cairo.Context(surface)
    c.scale(SIZE / GRID, SIZE / GRID)
    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_width(STROKE)
    c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    draw(c, filled)

    # Transparent pixels are white too, not black: when the icon is scaled, its edges blend with the pixels
    # around them, and black ones would leave a dark outline.
    surface.flush()
    pixels = bytearray(surface.get_data())
    white = bytearray()
    for i in range(0, len(pixels), 4):
        white += bytes((255, 255, 255, pixels[i + 3]))
    write_png(path, white)


def write_png(path, rgba):
    """Writes the pixels with straight alpha; cairo's own PNG writer would store black under transparency."""

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    rows = b"".join(b"\0" + bytes(rgba[y * SIZE * 4 : (y + 1) * SIZE * 4]) for y in range(SIZE))
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows, 9))
        + chunk(b"IEND", b"")
    )


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, draw in ICONS.items():
        render(draw, False, OUTPUT / f"{name}.png")
        render(draw, True, OUTPUT / f"{name}-filled.png")
    print(f"{len(ICONS) * 2} icons in {OUTPUT}")


if __name__ == "__main__":
    main()
