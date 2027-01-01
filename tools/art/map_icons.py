"""Renders the icons of the map screen into one picture.

One picture for all of them lets the mod draw every icon on the map with a single call. It has two parts:

- Signs, 10 in a row, white on a transparent background; the mod tints them. The first 64 have the numbers of
  the game's own radar sprites, so the sign of a blip is found by its sprite. The signs after them belong to
  the index at the left of the map.
- Shapes, in a row below the signs: what a sign lies on, and marks without a sign. White with a black
  outline, so a tint colors the inside only.

The mission contacts have letters, taken from the font of the mod's headings. Everything else is drawn here from
code, so the icons are the mod's own.

Output: assets/ui/map/icons.png, four times as large as on the mod's 1920x1080 canvas. The mod scales it down
once for the player's screen, so the icons are sharp at every resolution. The sizes are also in MapIcons.cpp.

Requirements: Python 3, pycairo (or cairocffi), fonttools, Pillow.
    pip install pycairo fonttools pillow
    python tools/art/map_icons.py
"""

import math
import pathlib

from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
from PIL import Image

try:
    import cairo
except ImportError:  # cairocffi has the same interface
    import cairocffi as cairo

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "assets" / "ui" / "map" / "icons.png"
FONT = ROOT / "assets" / "fonts" / "SairaExtraCondensed" / "SairaExtraCondensed-Bold.ttf"

SCALE = 4
SIGN = 24  # a sign is laid out on a 24x24 grid
SIGNS_IN_ROW = 10
SIGN_ROWS = 8
SHAPE_WIDTH, SHAPE_HEIGHT = 40, 44


def polygon(c, *points):
    c.move_to(*points[0])
    for point in points[1:]:
        c.line_to(*point)
    c.close_path()


def rounded_polygon(c, radius, *points):
    """A polygon whose corners are rounded off, as far as its sides allow."""
    count = len(points)
    for i, (x, y) in enumerate(points):
        ends = []
        for x2, y2 in (points[i - 1], points[(i + 1) % count]):
            length = math.hypot(x2 - x, y2 - y)
            part = min(radius, length / 2) / length
            ends.append((x + (x2 - x) * part, y + (y2 - y) * part))
        (x1, y1), (x3, y3) = ends
        c.line_to(x1, y1) if i else c.move_to(x1, y1)
        c.curve_to(x1 + (x - x1) * 0.6, y1 + (y - y1) * 0.6, x3 + (x - x3) * 0.6, y3 + (y - y3) * 0.6, x3, y3)
    c.close_path()


def circle(c, x, y, radius):
    c.new_sub_path()
    c.arc(x, y, radius, 0, 2 * math.pi)
    c.close_path()


def box(c, x, y, width, height, radius=0.0):
    if radius <= 0:
        c.rectangle(x, y, width, height)
        return
    c.new_sub_path()
    c.arc(x + width - radius, y + radius, radius, -math.pi / 2, 0)
    c.arc(x + width - radius, y + height - radius, radius, 0, math.pi / 2)
    c.arc(x + radius, y + height - radius, radius, math.pi / 2, math.pi)
    c.arc(x + radius, y + radius, radius, math.pi, 1.5 * math.pi)
    c.close_path()


def stroke(c, width, *points):
    c.set_line_width(width)
    c.move_to(*points[0])
    for point in points[1:]:
        c.line_to(*point)
    c.stroke()


def hole(c, draw):
    """Runs draw() so that it cuts holes instead of adding shapes."""
    c.save()
    c.set_operator(cairo.OPERATOR_DEST_OUT)
    draw()
    c.restore()


# --- Letters ------------------------------------------------------------------------------------------------


class PathPen(BasePen):
    """Draws the outlines of a font into a cairo path."""

    def __init__(self, glyphs, c):
        super().__init__(glyphs)
        self.c = c

    def _moveTo(self, point):
        self.c.move_to(*point)

    def _lineTo(self, point):
        self.c.line_to(*point)

    def _curveToOne(self, a, b, end):
        self.c.curve_to(*a, *b, *end)

    def _closePath(self):
        self.c.close_path()


font = TTFont(FONT)


def letters(text, height=15.0, tracking=0.0):
    """Up to three letters in the middle of the sign, `height` high."""

    def draw(c):
        glyphs = font.getGlyphSet()
        names = [font.getBestCmap()[ord(letter)] for letter in text]
        scale = height / font["OS/2"].sCapHeight
        advance = [glyphs[name].width * scale + tracking for name in names]
        x = (SIGN - (sum(advance) - tracking)) / 2
        for name, step in zip(names, advance):
            c.save()
            c.translate(x, (SIGN + height) / 2)
            c.scale(scale, -scale)
            glyphs[name].draw(PathPen(glyphs, c))
            c.restore()
            x += step
        c.fill()

    return draw


# --- Signs --------------------------------------------------------------------------------------------------


def plane(c):
    """An airplane from above, flying to the top right."""
    c.translate(12, 12)
    c.rotate(math.pi / 4)
    c.translate(-12, -12)
    rounded_polygon(c, 1.6, (12, 0.6), (13.7, 3.4), (13.7, 8.6), (22.4, 13.8), (22.4, 16.2), (13.7, 13.9), (13.3, 19),
                    (16, 21), (16, 22.8), (12, 21.7), (8, 22.8), (8, 21), (10.7, 19), (10.3, 13.9), (1.6, 16.2),
                    (1.6, 13.8), (10.3, 8.6), (10.3, 3.4))
    c.fill()


def runway(c):
    """A runway that leads away, with its middle line."""
    polygon(c, (8.6, 2.5), (15.4, 2.5), (21.5, 21.5), (2.5, 21.5))
    c.fill()
    hole(c, lambda: (polygon(c, (11.4, 5), (12.6, 5), (12.8, 8), (11.2, 8)), c.fill(),
                     polygon(c, (11.1, 10), (12.9, 10), (13.2, 14), (10.8, 14)), c.fill(),
                     polygon(c, (10.6, 16.2), (13.4, 16.2), (13.7, 21.6), (10.3, 21.6)), c.fill()))


def pistol(c):
    rounded_polygon(c, 0.9, (1.4, 5.6), (21.6, 5.6), (22.6, 6.8), (22.6, 11.6), (14.6, 11.6), (13.8, 14.8), (10, 14.8),
                    (8.1, 20.9), (2.2, 20.9), (4.4, 12.4), (1.4, 10.6))
    c.fill()

    def details():
        rounded_polygon(c, 0.6, (10.4, 11.6), (12.9, 11.6), (12.4, 13.3), (10, 13.3))
        c.fill()
        stroke(c, 0.9, (5.4, 8.4), (20.4, 8.4))

    hole(c, details)


def bullets(c):
    """Three bullets."""
    for x in (3.0, 9.4, 15.8):
        c.move_to(x, 10.5)
        c.curve_to(x, 5.5, x + 1.8, 3, x + 2.6, 2.2)
        c.curve_to(x + 3.4, 3, x + 5.2, 5.5, x + 5.2, 10.5)
        c.close_path()
        c.fill()
        box(c, x, 11.8, 5.2, 8.4)
        c.fill()
        box(c, x - 0.4, 20.6, 6, 1.6, 0.4)
        c.fill()


def scissors(c):
    for side in (-1, 1):
        c.save()
        c.translate(12, 12.6)
        c.scale(side, 1)
        polygon(c, (-7.6, -10.6), (-5, -10.2), (2.9, 3.6), (0.7, 5))
        c.fill()
        c.set_line_width(2.3)
        circle(c, 4.8, 6.2, 3.1)
        c.stroke()
        c.restore()


def boat(c):
    """A motor boat on a wave."""
    rounded_polygon(c, 0.8, (1.4, 11.6), (22.8, 11), (18.6, 17.4), (4.2, 17.4))
    c.fill()
    rounded_polygon(c, 0.7, (6, 5.2), (12.6, 5.2), (16.8, 10), (6, 10))
    c.fill()
    hole(c, lambda: (polygon(c, (8, 6.8), (11.8, 6.8), (13.4, 8.7), (8, 8.7)), c.fill()))
    c.set_line_width(1.9)
    c.move_to(1.6, 20.6)
    for i in range(4):
        x = 1.6 + i * 5.2
        c.curve_to(x + 1.6, 18.8, x + 3.4, 22.4, x + 5.2, 20.6)
    c.stroke()


def burger(c):
    c.move_to(2.4, 10)
    c.curve_to(2.4, 4.8, 7, 2.8, 12, 2.8)
    c.curve_to(17, 2.8, 21.6, 4.8, 21.6, 10)
    c.close_path()
    c.fill()
    hole(c, lambda: ([(circle(c, x, y, 0.75), c.fill()) for x, y in ((8, 6.6), (12, 5.2), (16, 6.6))]))
    box(c, 1.8, 11.8, 20.4, 3.6, 1.8)
    c.fill()
    rounded_polygon(c, 2.6, (2.6, 17.2), (21.4, 17.2), (21.4, 21.8), (2.6, 21.8))
    c.fill()


def pickaxe(c):
    c.set_line_width(2.9)
    c.move_to(5.4, 20.4)
    c.line_to(15.4, 8.8)
    c.stroke()
    c.move_to(5.2, 5.2)
    c.curve_to(11, 1.4, 17.4, 4, 19.4, 6.2)
    c.curve_to(21.8, 8.6, 23.4, 15, 19.6, 19.4)
    c.curve_to(20.2, 14.4, 18.4, 11.2, 16.2, 9.2)
    c.curve_to(13.8, 6.8, 10.4, 5, 5.2, 5.2)
    c.close_path()
    c.fill()


def drumstick(c):
    c.save()
    c.translate(14.2, 9)
    c.rotate(math.pi / 4)
    c.move_to(-1.9, 9)
    c.curve_to(-8.6, 3.4, -7.6, -8, 0, -8)
    c.curve_to(7.6, -8, 8.6, 3.4, 1.9, 9)
    c.close_path()
    c.fill()
    box(c, -1.4, 8, 2.8, 6.4)
    c.fill()
    for x in (-1.7, 1.7):
        circle(c, x, 14.8, 2.1)
        c.fill()
    c.restore()
    hole(c, lambda: (c.set_line_width(1.4), c.new_sub_path(), c.arc(14.6, 8.6, 4.2, -1.3, 0.1), c.stroke()))


def coffee(c):
    """A cup of coffee with steam."""
    c.move_to(3, 9.8)
    c.line_to(17, 9.8)
    c.curve_to(17, 16, 15.4, 19.2, 10, 19.2)
    c.curve_to(4.6, 19.2, 3, 16, 3, 9.8)
    c.close_path()
    c.fill()
    c.set_line_width(2)
    c.new_sub_path()
    c.arc(17.2, 13, 2.9, -1.4, 1.7)
    c.stroke()
    box(c, 2.4, 20.4, 15.2, 1.9, 0.9)
    c.fill()
    c.set_line_width(1.7)
    for x in (7, 12.6):
        c.move_to(x, 8)
        c.curve_to(x - 1.8, 6.2, x + 1.8, 4.6, x, 2.4)
        c.stroke()


def skull(c):
    c.move_to(12, 1.8)
    c.curve_to(5.4, 1.8, 2.6, 6, 2.6, 10.6)
    c.curve_to(2.6, 13.6, 4, 15.6, 6.4, 16.8)
    c.line_to(6.8, 21.4)
    c.line_to(17.2, 21.4)
    c.line_to(17.6, 16.8)
    c.curve_to(20, 15.6, 21.4, 13.6, 21.4, 10.6)
    c.curve_to(21.4, 6, 18.6, 1.8, 12, 1.8)
    c.close_path()
    c.fill()

    def face():
        circle(c, 8, 11.2, 2.5)
        circle(c, 16, 11.2, 2.5)
        c.fill()
        polygon(c, (12, 13.6), (13.4, 16.4), (10.6, 16.4))
        c.fill()
        for x in (10.3, 13.7):
            stroke(c, 1, (x, 18.6), (x, 21.6))

    hole(c, face)


def flame(c):
    c.move_to(12.8, 1.6)
    c.curve_to(13.6, 6, 19.8, 8.6, 19.8, 15)
    c.curve_to(19.8, 19.6, 16.4, 22.4, 12, 22.4)
    c.curve_to(7.6, 22.4, 4.2, 19.6, 4.2, 15.2)
    c.curve_to(4.2, 12, 5.8, 10, 7.4, 8.2)
    c.curve_to(7.8, 9.8, 8.4, 10.8, 9.6, 11.4)
    c.curve_to(9, 7.4, 10.2, 4, 12.8, 1.6)
    c.close_path()
    c.fill()

    def inside():
        c.move_to(12.4, 12.6)
        c.curve_to(13.2, 15, 15.6, 15.8, 15.6, 18.2)
        c.curve_to(15.6, 20.2, 14, 21, 12, 21)
        c.curve_to(10, 21, 8.4, 20.2, 8.4, 18.2)
        c.curve_to(8.4, 16.4, 11.6, 15.6, 12.4, 12.6)
        c.close_path()
        c.fill()

    hole(c, inside)


def heart(c):
    c.move_to(12, 21.4)
    c.curve_to(5.6, 16.4, 1.8, 12.8, 1.8, 8.4)
    c.curve_to(1.8, 5, 4.4, 2.8, 7.2, 2.8)
    c.curve_to(9.2, 2.8, 11, 3.8, 12, 5.6)
    c.curve_to(13, 3.8, 14.8, 2.8, 16.8, 2.8)
    c.curve_to(19.6, 2.8, 22.2, 5, 22.2, 8.4)
    c.curve_to(22.2, 12.8, 18.4, 16.4, 12, 21.4)
    c.close_path()
    c.fill()


def cross(c):
    box(c, 8.7, 2.8, 6.6, 18.4, 1)
    box(c, 2.8, 8.7, 18.4, 6.6, 1)
    c.fill()


def spade(c):
    """The spade of a playing card."""
    c.move_to(12, 1.8)
    c.curve_to(13.8, 5.6, 21.6, 8.6, 21.6, 13.8)
    c.curve_to(21.6, 18.4, 16, 19.4, 13.2, 16.2)
    c.curve_to(13.4, 19, 14.2, 20.6, 16.4, 22.2)
    c.line_to(7.6, 22.2)
    c.curve_to(9.8, 20.6, 10.6, 19, 10.8, 16.2)
    c.curve_to(8, 19.4, 2.4, 18.4, 2.4, 13.8)
    c.curve_to(2.4, 8.6, 10.2, 5.6, 12, 1.8)
    c.close_path()
    c.fill()


def dice(c):
    box(c, 2.6, 2.6, 18.8, 18.8, 3.6)
    c.fill()
    hole(c, lambda: [(circle(c, x, y, 1.75), c.fill())
                     for x, y in ((7.4, 7.4), (16.6, 7.4), (12, 12), (7.4, 16.6), (16.6, 16.6))])


def wrench(c):
    c.set_line_width(4.6)
    c.move_to(5.4, 18.6)
    c.line_to(14.6, 9.4)
    c.stroke()
    circle(c, 16.4, 7.6, 5.9)
    c.fill()
    hole(c, lambda: (polygon(c, (15.6, 8.4), (17.8, 1.2), (23.6, 0.4), (22.8, 6.2)), c.fill(),
                     circle(c, 5.6, 18.4, 1.1), c.fill()))


def pizza(c):
    c.move_to(2, 6.4)
    c.curve_to(8.4, 1.6, 15.6, 1.6, 22, 6.4)
    c.line_to(20.6, 9.4)
    c.curve_to(15.2, 5.6, 8.8, 5.6, 3.4, 9.4)
    c.close_path()
    c.fill()
    c.move_to(4.4, 10.6)
    c.curve_to(9.2, 7.4, 14.8, 7.4, 19.6, 10.6)
    c.line_to(12, 22.6)
    c.close_path()
    c.fill()
    hole(c, lambda: [(circle(c, x, y, 1.6), c.fill()) for x, y in ((9.4, 11.4), (14.6, 12.4), (11.6, 16.8))])


def badge(c):
    """A police badge with a star."""
    c.move_to(12, 1.4)
    c.curve_to(14.4, 3.4, 17.6, 4.2, 21, 3.8)
    c.curve_to(21.8, 12, 19.6, 18.4, 12, 22.8)
    c.curve_to(4.4, 18.4, 2.2, 12, 3, 3.8)
    c.curve_to(6.4, 4.2, 9.6, 3.4, 12, 1.4)
    c.close_path()
    c.fill()
    hole(c, lambda: (star(c, 12, 11.6, 5.6), c.fill()))


def star(c, x, y, radius, inner=0.42):
    points = []
    for i in range(10):
        angle = -math.pi / 2 + i * math.pi / 5
        reach = radius * (inner if i % 2 else 1.0)
        points.append((x + math.cos(angle) * reach, y + math.sin(angle) * reach))
    polygon(c, *points)


def roof_and_walls(c):
    rounded_polygon(c, 1.0, (12, 1.8), (23, 11.6), (21.2, 13.6), (19.8, 12.4), (19.8, 21.6), (4.2, 21.6), (4.2, 12.4),
                    (2.8, 13.6), (1, 11.6))
    c.fill()


def house(c):
    roof_and_walls(c)
    hole(c, lambda: (box(c, 9.8, 14, 4.4, 8), c.fill()))


def house_for_sale(c):
    roof_and_walls(c)
    hole(c, lambda: (c.translate(12, 14.6), c.scale(0.78, 0.78), c.translate(-12, -12), letters("$", 12.5)(c)))


def house_locked(c):
    roof_and_walls(c)

    def lock():
        c.set_line_width(1.6)
        c.new_sub_path()
        c.arc(12, 12.6, 2.4, math.pi, 2 * math.pi)
        c.stroke()
        box(c, 8.2, 12.8, 7.6, 6, 0.8)
        c.fill()

    hole(c, lock)


def checkered_flag(c):
    box(c, 3, 2, 2.2, 20.4, 1)
    c.fill()
    for row in range(4):
        for column in range(5):
            if (row + column) % 2 == 0:
                box(c, 6.2 + column * 3.2, 3 + row * 3.2, 3.2, 3.2)
    c.fill()
    c.set_line_width(1)
    box(c, 6.7, 3.5, 15, 11.8)
    c.stroke()


def trophy(c):
    c.move_to(6.4, 2.6)
    c.line_to(17.6, 2.6)
    c.curve_to(17.8, 9.4, 16.4, 14, 12, 14.6)
    c.curve_to(7.6, 14, 6.2, 9.4, 6.4, 2.6)
    c.close_path()
    c.fill()
    c.set_line_width(1.8)
    for side in (-1, 1):
        c.move_to(12 + side * 5.4, 4.6)
        c.curve_to(12 + side * 10.6, 3.8, 12 + side * 10.2, 10.6, 12 + side * 4.6, 11)
        c.stroke()
    box(c, 10.8, 14, 2.4, 4.4)
    c.fill()
    box(c, 6.8, 18, 10.4, 3.6, 0.8)
    c.fill()


def graduation_cap(c):
    polygon(c, (12, 3.6), (23.4, 9.2), (12, 14.8), (0.6, 9.2))
    c.fill()
    c.move_to(5.4, 13)
    c.line_to(12, 16.4)
    c.line_to(18.6, 13)
    c.line_to(18.6, 17.4)
    c.curve_to(15.6, 20.6, 8.4, 20.6, 5.4, 17.4)
    c.close_path()
    c.fill()
    stroke(c, 1.5, (21.4, 10.2), (21.4, 17.2))
    circle(c, 21.4, 18.2, 1.5)
    c.fill()


def needle(c):
    """The needle of a tattoo machine with a drop of ink."""
    c.save()
    c.translate(12, 12)
    c.rotate(math.pi / 4)
    box(c, -3.1, -12.6, 6.2, 4, 1)
    c.fill()
    box(c, -2.1, -7.6, 4.2, 8.6, 0.6)
    c.fill()
    polygon(c, (-2.9, 2), (2.9, 2), (0.8, 7), (0.5, 12.4), (-0.5, 12.4), (-0.8, 7))
    c.fill()
    c.restore()
    c.move_to(17.6, 13.6)
    c.curve_to(19.4, 16.2, 21, 17.4, 21, 19.4)
    c.curve_to(21, 21.4, 19.4, 22.6, 17.6, 22.6)
    c.curve_to(15.8, 22.6, 14.2, 21.4, 14.2, 19.4)
    c.curve_to(14.2, 17.4, 15.8, 16.2, 17.6, 13.6)
    c.close_path()
    c.fill()


def shirt(c):
    c.move_to(8, 2.6)
    c.curve_to(9.4, 5.2, 14.6, 5.2, 16, 2.6)
    c.line_to(18.2, 3.2)
    c.line_to(23, 8.2)
    c.line_to(19.6, 11.8)
    c.line_to(17.6, 10.4)
    c.line_to(17.6, 21.6)
    c.line_to(6.4, 21.6)
    c.line_to(6.4, 10.4)
    c.line_to(4.4, 11.8)
    c.line_to(1, 8.2)
    c.line_to(5.8, 3.2)
    c.close_path()
    c.fill()


def note(c):
    """A note of music."""
    polygon(c, (8.2, 4.6), (20.6, 1.8), (20.6, 6.6), (8.2, 9.4))
    c.fill()
    box(c, 8.2, 5, 2.2, 13.6)
    box(c, 18.4, 3, 2.2, 12.8)
    c.fill()
    for x, y in ((6.6, 18.6), (16.8, 15.8)):
        c.save()
        c.translate(x, y)
        c.rotate(-0.35)
        c.scale(1.25, 1)
        circle(c, 0, 0, 3)
        c.restore()
        c.fill()


def cocktail(c):
    polygon(c, (2, 4), (22, 4), (13.2, 14), (13.2, 19.6), (17.4, 21), (17.4, 22.4), (6.6, 22.4), (6.6, 21),
            (10.8, 19.6), (10.8, 14))
    c.fill()
    hole(c, lambda: (polygon(c, (6.2, 5.9), (17.8, 5.9), (16.1, 7.9), (7.9, 7.9)), c.fill()))
    stroke(c, 1.5, (14.2, 6.6), (17.4, 1.4))


def cutlery(c):
    """A fork and a knife."""
    for x in (4.4, 7.1, 9.8):
        stroke(c, 1.5, (x, 2.6), (x, 8.4))
    c.move_to(3.65, 7.6)
    c.line_to(10.55, 7.6)
    c.curve_to(10.55, 10.8, 9.6, 11.8, 8.4, 12.4)
    c.line_to(8.7, 21)
    c.curve_to(8.7, 22.6, 5.5, 22.6, 5.5, 21)
    c.line_to(5.8, 12.4)
    c.curve_to(4.6, 11.8, 3.65, 10.8, 3.65, 7.6)
    c.close_path()
    c.fill()
    c.move_to(18.6, 1.8)
    c.line_to(18.9, 21)
    c.curve_to(18.9, 22.6, 15.7, 22.6, 15.7, 21)
    c.line_to(15.9, 14.2)
    c.line_to(14, 14.2)
    c.curve_to(13.8, 8.4, 15.2, 3.6, 18.6, 1.8)
    c.close_path()
    c.fill()


def truck(c):
    box(c, 0.8, 4.6, 13.2, 11.6, 0.8)
    c.fill()
    rounded_polygon(c, 0.9, (15, 7.6), (19.6, 7.6), (23.2, 11.8), (23.2, 16.2), (15, 16.2))
    c.fill()
    hole(c, lambda: (polygon(c, (16.6, 9.2), (18.9, 9.2), (21.1, 11.9), (16.6, 11.9)), c.fill(),
                     [(circle(c, x, 17, 3.4), c.fill()) for x in (6.2, 18.6)]))
    for x in (6.2, 18.6):
        circle(c, x, 17, 2.4)
        c.fill()


def money_bag(c):
    polygon(c, (7.8, 1.6), (10, 2.8), (12, 1.6), (14, 2.8), (16.2, 1.6), (14.8, 5.4), (9.2, 5.4))
    c.fill()
    box(c, 8.4, 6.3, 7.2, 1.7, 0.8)
    c.fill()
    c.move_to(9.2, 8.9)
    c.line_to(14.8, 8.9)
    c.curve_to(18.6, 11.4, 21.4, 14.6, 21.4, 18)
    c.curve_to(21.4, 21.4, 18.6, 22.6, 12, 22.6)
    c.curve_to(5.4, 22.6, 2.6, 21.4, 2.6, 18)
    c.curve_to(2.6, 14.6, 5.4, 11.4, 9.2, 8.9)
    c.close_path()
    c.fill()
    hole(c, lambda: (c.translate(12, 16), c.scale(0.7, 0.7), c.translate(-12, -12), letters("$", 11.5)(c)))


def dumbbell(c):
    box(c, 6, 10.4, 12, 3.2)
    c.fill()
    for side in (-1, 1):
        for x, half in ((6, 6.8), (9.4, 4.4)):
            box(c, 12 + side * x - 1.5, 12 - half, 3, half * 2, 0.9)
            c.fill()


def padlock(c):
    c.set_line_width(2.8)
    c.new_sub_path()
    c.arc(12, 8.4, 4.8, math.pi, 2 * math.pi)
    c.line_to(16.8, 11)
    c.move_to(7.2, 8.4)
    c.line_to(7.2, 11)
    c.stroke()
    box(c, 3.8, 10.4, 16.4, 11.8, 1.8)
    c.fill()
    hole(c, lambda: (circle(c, 12, 15.2, 1.9), c.fill(), box(c, 11.1, 15.6, 1.8, 3.8, 0.8), c.fill()))


def crown(c):
    """Territory of a gang."""
    rounded_polygon(c, 0.7, (1.6, 6), (7, 10.8), (12, 3), (17, 10.8), (22.4, 6), (20, 17.6), (4, 17.6))
    c.fill()
    box(c, 4, 18.8, 16, 2.6, 0.8)
    c.fill()


def spray_can(c):
    box(c, 4.4, 8.8, 9.6, 13.6, 1.6)
    c.fill()
    rounded_polygon(c, 0.8, (6, 4.6), (12.4, 4.6), (14, 7.8), (4.4, 7.8))
    c.fill()
    box(c, 7.4, 1.6, 3.6, 2.4, 0.6)
    c.fill()
    hole(c, lambda: (box(c, 4.4, 12.4, 9.6, 1.4), c.fill()))
    for x, y, r in ((14.4, 2.9, 0.95), (17.4, 1.8, 1.05), (17.6, 4.4, 1.05), (20.8, 1.4, 1.2), (21, 4, 1.2),
                    (20.6, 6.8, 1.2)):
        circle(c, x, y, r)
    c.fill()


def arrow(c):
    """The arrow of the player."""
    rounded_polygon(c, 0.8, (12, 1.6), (20.8, 21.8), (12, 17), (3.2, 21.8))
    c.fill()


def book(c):
    """An open book."""
    polygon(c, (2.2, 3.4), (11, 6.8), (11, 21.8), (2.2, 18.4))
    polygon(c, (21.8, 3.4), (13, 6.8), (13, 21.8), (21.8, 18.4))
    c.fill()


def car(c):
    """A car from the front."""
    rounded_polygon(c, 1.4, (6.4, 4), (17.6, 4), (20.2, 10.4), (22.2, 12), (22.2, 18.4), (1.8, 18.4), (1.8, 12),
                    (3.8, 10.4))
    c.fill()
    box(c, 2.6, 17, 4.4, 4.2, 1)
    box(c, 17, 17, 4.4, 4.2, 1)
    c.fill()

    def details():
        rounded_polygon(c, 0.7, (7.6, 5.9), (16.4, 5.9), (17.9, 10.2), (6.1, 10.2))
        c.fill()
        for x in (5.4, 18.6):
            circle(c, x, 14, 1.5)
            c.fill()
        box(c, 9, 13.2, 6, 1.7, 0.6)
        c.fill()

    hole(c, details)


def chevron(c):
    stroke(c, 2.6, (9, 5), (16, 12), (9, 19))


def back_chevron(c):
    stroke(c, 2.6, (15, 5), (8, 12), (15, 19))


def pin(c):
    """The pin of a destination."""
    c.move_to(12, 22.6)
    c.curve_to(8.4, 17.4, 4.6, 14, 4.6, 9)
    c.curve_to(4.6, 4.6, 8, 1.6, 12, 1.6)
    c.curve_to(16, 1.6, 19.4, 4.6, 19.4, 9)
    c.curve_to(19.4, 14, 15.6, 17.4, 12, 22.6)
    c.close_path()
    c.fill()
    hole(c, lambda: (circle(c, 12, 9, 2.9), c.fill()))


def fuel_pump(c):
    """A fuel pump with its hose."""
    box(c, 5.2, 2.6, 9.2, 16.6, 1.6)
    c.fill()
    box(c, 3.6, 18.8, 12, 2.4, 1.0)
    c.fill()
    hole(c, lambda: (box(c, 7.2, 5.2, 5.2, 4.8, 1.0), c.fill()))
    c.set_line_width(1.8)
    c.move_to(14, 12)
    c.line_to(16.9, 12)
    c.line_to(16.9, 17)
    c.line_to(20.2, 17)
    c.line_to(20.2, 8.1)
    c.line_to(16.6, 4.9)
    c.stroke()


def basketball(c):
    """A basketball with its seams."""
    circle(c, 12, 12, 10.5)
    c.fill()

    def seams():
        c.set_line_width(1.3)
        stroke(c, 1.3, (12, 1.5), (12, 22.5))
        stroke(c, 1.3, (1.5, 12), (22.5, 12))
        c.new_sub_path()
        c.arc(-6, 12, 17, -0.6, 0.6)
        c.stroke()
        c.new_sub_path()
        c.arc(30, 12, 17, math.pi - 0.6, math.pi + 0.6)
        c.stroke()

    hole(c, seams)


def train(c):
    """The front of a train."""
    rounded_polygon(c, 2.2, (6, 2.4), (18, 2.4), (20.4, 6), (20.4, 17), (3.6, 17), (3.6, 6))
    c.fill()
    box(c, 2.6, 16.6, 18.8, 2.2, 1)
    c.fill()
    hole(c, lambda: (box(c, 6.2, 5.4, 4.6, 4.2, 0.8), c.fill(), box(c, 13.2, 5.4, 4.6, 4.2, 0.8), c.fill()))
    for x in (7, 17):
        circle(c, x, 20.8, 1.9)
        c.fill()


def clapperboard(c):
    """A clapperboard with its stripes."""
    box(c, 2.6, 9.6, 18.8, 12, 1.4)
    c.fill()
    box(c, 2.6, 4.2, 18.8, 4.8, 0.9)
    c.fill()

    def stripes():
        for x in (5.6, 11.4, 17.2):
            polygon(c, (x, 9), (x + 2.2, 9), (x + 4.6, 4.2), (x + 2.4, 4.2))
            c.fill()

    hole(c, stripes)


def donut(c):
    """A ring with a hole and sprinkles."""
    circle(c, 12, 12, 10.2)
    c.fill()

    def inside():
        circle(c, 12, 12, 3.8)
        c.fill()
        c.set_line_width(1.5)
        for x, y in ((8.5, 7.4), (15.6, 8.0), (7.8, 14.6), (16.2, 15.6), (11.9, 17.9)):
            stroke(c, 1.5, (x - 0.8, y - 0.8), (x + 0.8, y + 0.8))

    hole(c, inside)


def military_star(c):
    """A star in a roundel, as on military vehicles."""
    circle(c, 12, 12, 10.5)
    c.fill()
    hole(c, lambda: (star(c, 12, 12.4, 7), c.fill()))


# By the numbers of the game's radar sprites. The ones that never lie on the map as places have no sign: the
# white square, the player, the cursor, the north and the waypoint.
SIGNS = {
    5: plane,
    6: pistol,
    7: scissors,
    8: letters("BS"),
    9: boat,
    10: burger,
    11: pickaxe,
    12: letters("CA"),
    13: letters("CV"),
    14: drumstick,
    15: letters("CJ"),
    16: letters("CR"),
    17: coffee,
    18: bullets,
    19: skull,
    20: flame,
    21: heart,
    22: cross,
    23: letters("LS"),
    24: letters("MD", tracking=0.4),
    25: spade,
    26: letters("MC", tracking=0.4),
    27: wrench,
    28: letters("OG"),
    29: pizza,
    30: badge,
    31: house_for_sale,
    32: house_locked,
    33: checkered_flag,
    34: letters("RY"),
    35: house,
    36: graduation_cap,
    37: letters("?", 17),
    38: letters("SW"),
    39: needle,
    40: letters("TT"),
    42: letters("MT", tracking=0.4),
    43: letters("TR"),
    44: dice,
    45: shirt,
    46: letters("WZ"),
    47: letters("ZE"),
    48: note,
    49: cocktail,
    50: cutlery,
    51: truck,
    52: money_bag,
    53: trophy,
    54: dumbbell,
    55: padlock,
    57: runway,
    58: crown,
    59: crown,
    60: crown,
    61: crown,
    62: crown,
    63: spray_can,
    64: arrow,
    65: book,
    66: car,
    67: chevron,
    68: pin,
    69: back_chevron,
    70: fuel_pump,
    71: letters("24/7", 11, tracking=0.2),
    72: basketball,
    73: train,
    74: clapperboard,
    75: donut,
    76: military_star,
}


# --- Shapes -------------------------------------------------------------------------------------------------

OUTLINE = 1.5  # around a shape


def outlined(path, width=OUTLINE):
    """The shape inside `path` in white, with a black outline around it."""

    def draw(c):
        c.set_source_rgba(0, 0, 0, 1)
        path(c)
        c.set_line_width(width * 2)
        c.stroke()
        c.set_source_rgba(1, 1, 1, 1)
        path(c)
        c.fill()

    return draw


# The first four end in a tip, which touches the place at (20, 40).


def square(c):
    """For shops and other places: a rounded square with a small pointer."""
    left, top, right, bottom, r = 6.4, 5.6, 33.6, 32.4, 6.2
    c.new_sub_path()
    c.arc(right - r, top + r, r, -math.pi / 2, 0)
    c.arc(right - r, bottom - r, r, 0, math.pi / 2)
    c.line_to(24.6, bottom)
    c.line_to(20, 38)
    c.line_to(15.4, bottom)
    c.arc(left + r, bottom - r, r, math.pi / 2, math.pi)
    c.arc(left + r, top + r, r, math.pi, 1.5 * math.pi)
    c.close_path()


def octagon(c):
    """For missions: like a road sign that ends in a tip."""
    rounded_polygon(c, 1.2, (12.4, 4.4), (27.6, 4.4), (35, 11.8), (35, 25.4), (20, 38), (5, 25.4), (5, 11.8))


def hexagon(c):
    """For property."""
    rounded_polygon(c, 2.2, (13.4, 4.8), (26.6, 4.8), (34.4, 11), (34.4, 27), (20, 38), (5.6, 27), (5.6, 11))


def crest(c):
    """For things to do: a square that ends in a tip."""
    rounded_polygon(c, 1.8, (8.6, 5.2), (31.4, 5.2), (33.8, 7.6), (33.8, 29.6), (20, 38), (6.2, 29.6), (6.2, 7.6))


# The others lie on the place with their middle, at (20, 22).


def small_square(c):
    """A place from afar."""
    box(c, 15.4, 17.4, 9.2, 9.2, 2.3)


def diamond(c):
    """What a mission asks to go to."""
    rounded_polygon(c, 1.6, (20, 10.4), (31.6, 22), (20, 33.6), (8.4, 22))


SHAPES = [outlined(square), outlined(octagon), outlined(hexagon), outlined(crest), outlined(small_square, 1.4),
          outlined(diamond, 1.8)]


# --- The picture --------------------------------------------------------------------------------------------


def context(surface, x, y, width, height):
    """Draws in units of the canvas, with (0, 0) at the corner of a cell and nothing outside of it."""
    c = cairo.Context(surface)
    c.scale(SCALE, SCALE)
    c.translate(x, y)
    c.rectangle(0, 0, width, height)
    c.clip()
    c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    return c


def straight(surface):
    """The pixels of a cairo surface with colors that aren't multiplied by the opacity."""
    surface.flush()
    size = (surface.get_width(), surface.get_height())
    image = Image.frombuffer("RGBa", size, bytes(surface.get_data()), "raw", "BGRa", surface.get_stride(), 1)
    return image.convert("RGBA")


def main():
    width = SIGN * SIGNS_IN_ROW
    top = SIGN * SIGN_ROWS  # of the shapes
    size = (width * SCALE, (top + SHAPE_HEIGHT) * SCALE)

    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, *size)
    for number, draw in SIGNS.items():
        c = context(surface, number % SIGNS_IN_ROW * SIGN, number // SIGNS_IN_ROW * SIGN, SIGN, SIGN)
        c.set_source_rgba(1, 1, 1, 1)
        draw(c)
    # Transparent pixels are white too: the edges of a sign blend with the pixels around them.
    white = Image.new("L", size, 255)
    picture = Image.merge("RGBA", (white, white, white, straight(surface).split()[3]))

    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, *size)
    for number, draw in enumerate(SHAPES):
        draw(context(surface, number * SHAPE_WIDTH, top, SHAPE_WIDTH, SHAPE_HEIGHT))
    area = (0, top * SCALE, *size)
    picture.paste(straight(surface).crop(area), area)

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    picture.save(OUTPUT)
    print(f"{len(SIGNS)} signs and {len(SHAPES)} shapes in {OUTPUT}, {size[0]}x{size[1]}")


if __name__ == "__main__":
    main()
