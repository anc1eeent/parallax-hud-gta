"""Renders the pictures of the weapons for the HUD: one file for each, named after its number in the game.

Every weapon is drawn here from code, so the pictures are the mod's own. They show the real proportions of a weapon from
the side: dark metal with a soft light from above, engraved lines, a thin bright edge inside of a black outline. The edge
is cool at the top and has the warm brass of the mod's gold at the bottom.

A weapon has its own grid, about 1500 wide. Widths of lines are in units of the HUD (1920x1080), so that they look the
same on a pistol and on a rifle.

Output: assets/ui/hud/weapons/<number>.png, SCALE times as large as on the mod's 1920x1080 canvas. The mod scales them
down once for the player's screen. SCALE and MARGIN are also in WeaponIcons.cpp.

Requirements: Python 3, pycairo, numpy, Pillow.
    pip install pycairo numpy pillow
    python tools/art/weapon_icons.py
"""

import math
import pathlib

import cairo
import numpy as np
from PIL import Image, ImageFilter

OUTPUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "ui" / "hud" / "weapons"

SCALE = 3
FINE = 4  # drawn so many times larger, then scaled down
MARGIN = 4.0  # around a weapon, for its outline


def color(value):
    return tuple(((value >> shift) & 255) / 255 for shift in (16, 8, 0))


METAL = color(0x4A5152)
DARK = color(0x363C3E)
BLACK = color(0x22272A)
POLYMER = color(0x2B3032)
STEEL = color(0x687173)
BRIGHT = color(0x8C9698)
WALNUT = color(0x4F3322)
AMBER = color(0x5E3A22)
GRIP = color(0x4B332A)
MAPLE = color(0xA67C4A)
OLIVE = color(0x56603F)
MOSS = color(0x3D4630)
BRASS = color(0xB08A3A)
RED = color(0x9C3A32)
ORANGE = color(0xC2662C)
FLAME = color(0xF2A03C)
CLOTH = color(0xC9C6B8)
LEAF = color(0x4F7A3E)
GLASS = color(0x587A48)
LENS = color(0x47708C)
SKIN = color(0x85563A)
HOLE = color(0x0B0E0F)

COOL = np.array((0.80, 0.86, 0.87))
WARM = np.array((0.78, 0.62, 0.34))

# How bright a part is from its top to its bottom.
ROUND = "round"  # that from its left to its right: for what stands upright
TUBE = ((0.0, 0.95), (0.16, 1.75), (0.34, 1.20), (0.62, 0.78), (0.88, 0.52), (1.0, 0.70))
PLATE = ((0.0, 1.35), (0.25, 1.08), (0.7, 0.88), (1.0, 0.66))
FLAT = ((0.0, 1.0), (1.0, 0.9))
WOOD = ((0.0, 1.05), (0.18, 1.42), (0.45, 1.02), (1.0, 0.55))


# --- Shapes -------------------------------------------------------------------------------------------------


def polygon(*points, radius=0.0):
    """A polygon; its corners can be rounded off, as far as its sides allow."""

    def path(c):
        count = len(points)
        for i, (x, y) in enumerate(points):
            ends = []
            for x2, y2 in (points[i - 1], points[(i + 1) % count]):
                length = math.hypot(x2 - x, y2 - y)
                part = min(radius, length / 2) / max(length, 1e-6)
                ends.append((x + (x2 - x) * part, y + (y2 - y) * part))
            (x1, y1), (x3, y3) = ends
            c.line_to(x1, y1) if i else c.move_to(x1, y1)
            c.curve_to(x1 + (x - x1) * 0.6, y1 + (y - y1) * 0.6, x3 + (x - x3) * 0.6, y3 + (y - y3) * 0.6, x3, y3)
        c.close_path()

    return path


def box(left, top, right, bottom, radius=0.0):
    return polygon((left, top), (right, top), (right, bottom), (left, bottom), radius=radius)


def oval(x, y, across, down=None):
    def path(c):
        c.save()
        c.translate(x, y)
        c.scale(across, down or across)
        c.new_sub_path()
        c.arc(0, 0, 1, 0, 2 * math.pi)
        c.close_path()
        c.restore()

    return path


def curve(start, *parts, closed=True):
    """Starts at a point; a part is a point for a straight line, or six numbers for a curve."""

    def path(c):
        c.move_to(*start)
        for part in parts:
            c.line_to(*part) if len(part) == 2 else c.curve_to(*part)
        if closed:
            c.close_path()

    return path


def way(start, *parts):
    return curve(start, *parts, closed=False)


def cut(path, *holes):
    """A shape with holes."""

    def both(c):
        path(c)
        for hole in holes:
            hole(c)

    return both


class Drawing:
    """The parts of one weapon, from the back to the front."""

    def __init__(self):
        self.parts = []
        self.flipped = False
        self.tilt = 0.0  # radians, clockwise

    def part(self, tone, path, shade=PLATE, edge=0.5):
        self.parts.append(("part", tone, path, shade, edge))

    def tube(self, tone, path, edge=0.35):
        self.part(tone, path, TUBE, edge)

    def can(self, tone, path, edge=0.35):
        """A tube that stands upright."""
        self.part(tone, path, ROUND, edge)

    def wire(self, tone, width, path):
        """A bent bar, such as the guard of a trigger. Its width is in the weapon's own units."""
        self.parts.append(("wire", tone, path, width, 0))

    def groove(self, *paths, width=0.55, strength=1.0):
        for path in paths:
            self.parts.append(("groove", None, path, width, strength))

    def slot(self, *paths):
        for path in paths:
            self.parts.append(("slot", HOLE, path, None, 0))

    def paint(self, tone, inside, *paths, opacity=1.0):
        """Light and shade without an outline, only where it is inside of another shape."""
        for path in paths:
            self.parts.append(("paint", tone, path, inside, opacity))

    def pin(self, x, y, radius, tone=STEEL):
        self.part(tone, oval(x, y, radius), PLATE, 0.5)


# --- Weapons ------------------------------------------------------------------------------------------------


def m4(d):
    d.flipped = True
    # Stock
    d.tube(DARK, box(300, 134, 366, 204))
    d.part(POLYMER, polygon((128, 300), (196, 226), (266, 230), (270, 252), (214, 258), (146, 306), radius=8))
    d.part(POLYMER, polygon((14, 142), (26, 127), (326, 127), (332, 140), (332, 212), (268, 216), (196, 232), (134, 272),
                            (78, 348), (46, 370), (34, 350), radius=10))
    d.groove(way((34, 150), (326, 150)), strength=0.6)
    for x in range(58, 290, 52):
        d.slot(box(x, 170, x + 42, 179, 4), box(x, 187, x + 42, 196, 4))
    d.groove(way((52, 214), (58, 330)), way((60, 214), (262, 212)))
    # Barrel
    d.tube(STEEL, box(1176, 129, 1262, 171))
    d.tube(STEEL, box(1256, 136, 1306, 164))
    d.tube(STEEL, box(1298, 131, 1408, 168))
    d.tube(DARK, box(1400, 127, 1492, 172, 8))
    d.groove(way((1414, 128), (1414, 170)), way((1428, 128), (1428, 170)), way((1442, 128), (1442, 170)))
    d.slot(oval(1467, 142, 15, 5))
    # Front sight
    d.part(DARK, box(1122, 164, 1196, 192, 6))
    d.part(METAL, cut(polygon((1100, 176), (1100, 102), (1148, 32), (1164, 20), (1178, 30), (1180, 176), radius=8),
                      polygon((1120, 106), (1152, 58), (1156, 106), radius=5)))
    d.groove(way((1102, 126), (1178, 126)))
    # Handguard
    d.tube(METAL, polygon((738, 104), (786, 98), (786, 208), (742, 218), radius=8))
    d.tube(POLYMER, box(780, 90, 1092, 214, 14))
    for x in range(812, 1080, 29):
        d.groove(way((x, 97), (x, 146)), way((x, 158), (x, 208)), width=0.7)
    d.groove(way((784, 152), (1088, 152)), width=0.7)
    d.tube(METAL, box(1084, 100, 1104, 204, 6))
    # Grip, guard and magazine
    d.part(POLYMER, polygon((398, 244), (474, 244), (472, 306), (444, 334), (457, 356), (440, 380), (414, 404), (410, 442),
                            (310, 418), (312, 400), (356, 344), (396, 286), radius=10))
    for i in range(6):
        d.groove(way((388 - i * 12, 306 + i * 17), (436 - i * 8, 320 + i * 17)), strength=0.5)
    d.wire(METAL, 9, way((470, 250), (470, 296), (474, 310, 480, 312, 492, 312), (570, 312), (584, 310, 586, 300, 588, 284)))
    d.wire(STEEL, 8, way((524, 250), (508, 268, 506, 282, 518, 300)))
    d.part(STEEL, curve((590, 296), (710, 284), (712, 350, 726, 420, 746, 486), (742, 494), (642, 516), (636, 510),
                        (612, 440, 594, 372, 590, 296)))
    for x in (620, 650, 680):
        d.groove(way((x, 302), (x + 3, 372, x + 18, 440, x + 42, 500)), width=0.6)
    d.groove(way((634, 496), (742, 472)))
    # Receiver
    d.part(METAL, polygon((358, 196), (718, 196), (718, 288), (590, 308), (582, 262), (470, 256), (402, 252), (388, 236),
                          (358, 226), radius=8))
    d.part(METAL, polygon((356, 128), (386, 106), (742, 104), (742, 196), (716, 210), (360, 208), radius=7))
    d.part(METAL, cut(polygon((396, 110), (412, 60), (418, 24), (436, 12), (486, 14), (498, 24), (714, 36), (732, 50),
                              (738, 110), radius=8),
                      polygon((498, 82), (504, 60), (516, 52), (694, 58), (704, 68), (706, 82), radius=6)))
    d.groove(way((400, 92), (734, 92)), strength=0.8)
    d.pin(440, 40, 17, DARK)
    d.pin(440, 40, 6, BRIGHT)
    d.part(DARK, polygon((366, 100), (414, 98), (414, 122), (372, 126), radius=5))
    d.part(DARK, box(514, 118, 560, 158, 7))
    d.slot(box(558, 136, 706, 172, 6))
    d.part(BRIGHT, box(566, 142, 640, 162, 3), TUBE)
    d.part(METAL, box(560, 176, 708, 205, 5))
    d.groove(way((360, 166), (512, 166)), strength=0.7)
    d.groove(way((560, 210), (560, 250), (606, 250), (606, 290)))
    d.slot(box(566, 216, 584, 242, 6))
    d.pin(412, 200, 9)
    d.pin(452, 224, 11)
    d.pin(508, 234, 6)
    d.pin(700, 222, 8)


def ak47(d):
    d.flipped = True
    # Barrel, gas tube and sights
    d.tube(STEEL, box(1100, 114, 1404, 121))
    d.tube(STEEL, box(1096, 89, 1446, 107))
    d.part(DARK, polygon((1410, 84), (1452, 84), (1462, 112), (1410, 112), radius=4), TUBE)
    d.part(METAL, cut(polygon((1368, 124), (1374, 40), (1386, 18), (1408, 18), (1416, 40), (1424, 124), radius=6),
                      polygon((1388, 38), (1402, 38), (1404, 72), (1388, 72), radius=4)))
    d.tube(DARK, box(1090, 42, 1206, 76, 4))
    d.part(METAL, polygon((1196, 40), (1226, 42), (1266, 84), (1266, 124), (1240, 124), (1214, 82), (1196, 78), radius=5))
    # Stock
    d.part(AMBER, polygon((452, 76), (400, 84), (120, 116), (106, 124), (94, 240), (104, 250), (128, 248), (388, 156),
                          (452, 150), radius=10), WOOD)
    d.part(DARK, polygon((92, 120), (108, 118), (98, 250), (82, 248), radius=5))
    d.groove(way((380, 96), (250, 124, 190, 132, 126, 136)), way((360, 120), (270, 150, 200, 168, 124, 180)), strength=0.35)
    # Magazine
    d.part(DARK, curve((692, 138), (802, 138), (806, 236, 842, 330, 902, 408), (898, 420), (812, 462), (802, 458),
                       (734, 366, 696, 262, 692, 138)), PLATE)
    for x in (722, 750, 778):
        d.groove(way((x, 150), (x + 6, 250, x + 42, 350, x + 98, 428)), width=0.6)
    d.groove(way((786, 436), (884, 388)))
    # Grip and guard
    d.part(WALNUT, polygon((468, 146), (562, 150), (556, 180), (522, 224), (508, 296), (494, 320), (442, 308), (444, 290),
                           (478, 204), radius=10))
    d.groove(way((484, 168), (480, 230, 462, 270, 458, 300)), strength=0.35)
    d.wire(METAL, 8, way((556, 148), (562, 186), (566, 200, 574, 202, 586, 202), (636, 202), (656, 200, 660, 190, 662, 148)))
    d.wire(STEEL, 7, way((584, 150), (600, 166, 604, 176, 598, 190)))
    d.part(METAL, polygon((646, 146), (676, 146), (672, 178), (658, 192), radius=4))
    # Receiver
    d.part(METAL, polygon((444, 86), (458, 64), (812, 62), (860, 66), (860, 147), (444, 152), radius=5))
    d.part(DARK, curve((454, 70), (466, 52, 480, 38, 502, 37), (832, 41), (832, 82), (470, 82)), TUBE)
    for x in (560, 610, 660):
        d.groove(way((x, 42), (x, 80)), strength=0.7)
    d.slot(box(700, 56, 822, 82, 4))
    d.part(BRIGHT, box(706, 60, 790, 76, 3), TUBE)
    d.part(STEEL, polygon((788, 62), (806, 62), (812, 88), (796, 88), radius=5))
    d.part(STEEL, polygon((530, 96), (546, 88), (600, 90), (688, 92), (692, 102), (600, 104), (548, 110), radius=5))
    d.slot(box(706, 112, 742, 128, 7))
    for x, y, size in ((480, 116, 15), (520, 132, 6), (580, 134, 6), (640, 126, 5), (668, 130, 6), (812, 92, 5), (838, 92, 5)):
        d.pin(x, y, size)
    # Rear sight and handguard
    d.part(METAL, polygon((824, 62), (838, 28), (912, 22), (934, 36), (936, 76), (862, 80), (860, 110), (826, 92), radius=6))
    d.part(DARK, polygon((812, 22), (900, 14), (906, 24), (818, 32), radius=3))
    d.part(AMBER, box(930, 32, 1094, 72, 10), WOOD)
    d.part(AMBER, polygon((858, 78), (1094, 76), (1094, 130), (920, 133), (898, 146), (866, 142), (858, 126), radius=8), WOOD)
    d.groove(way((930, 104), (946, 94), (1052, 94), (1064, 104), (1050, 114), (946, 114), (930, 104)), strength=0.6)
    d.part(METAL, box(1088, 32, 1108, 132, 4), TUBE)


def mp5(d):
    # Barrel and front sight
    d.tube(STEEL, box(24, 268, 130, 322, 8))
    d.groove(way((96, 270), (96, 320)), strength=0.7)
    d.tube(DARK, polygon((118, 258), (176, 252), (176, 326), (118, 318), radius=8))
    d.part(METAL, polygon((168, 226), (252, 226), (262, 250), (246, 334), (176, 330), radius=8))
    d.part(METAL, cut(curve((152, 236), (150, 160), (164, 136), (156, 90), (158, 50, 176, 28, 196, 28), (220, 28, 236, 52, 234, 92),
                            (224, 136), (240, 162), (240, 236)), oval(196, 82, 19, 32)))
    d.wire(STEEL, 8, way((196, 78), (196, 112)))
    d.pin(190, 190, 26, DARK)
    # Magazine
    d.part(DARK, curve((796, 400), (792, 560, 740, 740, 656, 898), (662, 908), (772, 958), (786, 952), (856, 800, 906, 620, 920, 430)),
           PLATE)
    d.groove(way((846, 430), (838, 590, 786, 760, 704, 918)), way((880, 440), (870, 610, 822, 790, 744, 938)), width=0.8)
    d.groove(way((672, 874), (796, 926)))
    # Stock
    d.part(POLYMER, curve((1380, 176), (1446, 160), (1470, 162, 1482, 178, 1482, 200), (1482, 462), (1472, 490, 1420, 498, 1412, 470),
                          (1396, 340), (1380, 330)))
    d.groove(way((1446, 176), (1450, 460)))
    # Grip with the guard
    d.part(POLYMER, cut(polygon((950, 322), (970, 304), (1304, 296), (1306, 340), (1264, 398), (1262, 446), (1300, 502),
                                (1340, 606), (1302, 654), (1246, 698), (1214, 690), (1192, 604), (1168, 534), (1150, 530),
                                (1108, 562), (1030, 574), (998, 548), (984, 482), (938, 452), (950, 404), radius=16),
                        polygon((1000, 458), (1082, 448), (1134, 452), (1142, 490), (1116, 526), (1042, 552), (1014, 534),
                                (1002, 494), radius=18)))
    d.wire(STEEL, 15, way((1080, 446), (1098, 480, 1098, 510, 1074, 536)))
    for i in range(7):
        d.groove(way((1206 + i * 7, 530 + i * 19), (1286 + i * 5, 516 + i * 17)), strength=0.5)
    d.groove(way((976, 420), (1250, 420)), strength=0.45)
    d.pin(960, 436, 13)
    d.pin(1156, 362, 27, DARK)
    d.part(BRIGHT, polygon((1148, 356), (1206, 302), (1216, 312), (1166, 372), radius=6))
    # Receiver
    d.tube(DARK, polygon((236, 152), (500, 146), (790, 130), (790, 202), (236, 208), radius=6))
    d.slot(polygon((556, 156), (700, 144), (718, 156), (716, 176), (556, 184), radius=8))
    d.part(METAL, polygon((778, 128), (1292, 114), (1300, 130), (1310, 300), (968, 308), (960, 402), (938, 436), (796, 418),
                          (796, 340), (822, 330), (812, 190), (778, 190), radius=8))
    d.groove(way((816, 188), (1302, 172)), way((820, 222), (1304, 212)), way((828, 288), (1306, 284)), width=0.7)
    d.slot(polygon((916, 238), (1030, 234), (1030, 262), (916, 266), radius=6))
    d.part(BRIGHT, box(930, 242, 968, 260, 4), TUBE)
    d.groove(way((842, 332), (850, 414)), way((880, 330), (884, 418)))
    d.pin(880, 384, 15, DARK)
    d.part(DARK, polygon((1288, 114), (1350, 118), (1366, 130), (1396, 180), (1398, 330), (1308, 340), (1306, 296), radius=10))
    d.groove(way((1310, 180), (1390, 200)), way((1310, 240), (1392, 250)))
    d.pin(1332, 308, 15)
    # Handguard, sights and the cocking handle
    d.part(POLYMER, polygon((264, 208), (812, 184), (832, 240), (838, 330), (820, 370), (242, 346), (232, 332), (262, 252),
                            radius=14), TUBE)
    d.groove(way((300, 318), (800, 340)), way((340, 246), (790, 232)), strength=0.5)
    d.pin(292, 240, 15)
    d.part(METAL, oval(524, 158, 36, 30))
    d.part(METAL, polygon((1150, 120), (1156, 74), (1204, 54), (1218, 74), (1246, 66), (1264, 90), (1264, 118), radius=12))
    d.groove(way((1216, 74), (1210, 116)))


def pistol(d):
    # Hammer, sights and the foot of the magazine
    d.part(METAL, polygon((1230, 124), (1296, 124), (1322, 108), (1336, 122), (1306, 150), (1266, 186), (1240, 190), radius=8))
    d.part(DARK, polygon((74, 84), (98, 62), (140, 84), radius=5))
    d.part(DARK, polygon((1108, 88), (1124, 56), (1150, 56), (1168, 88), radius=5))
    d.part(DARK, polygon((1044, 906), (1336, 866), (1340, 884), (1052, 924), radius=6))
    # Frame
    d.part(METAL, cut(polygon((314, 220), (1254, 226), (1290, 284), (1380, 292), (1400, 318), (1396, 344), (1326, 350), (1268, 366),
                              (1250, 412), (1262, 470), (1306, 560), (1412, 830), (1404, 864), (1076, 902), (1040, 786),
                              (986, 592), (950, 532), (900, 504), (722, 502), (672, 474), (646, 414), (642, 352), (602, 318),
                              (318, 316), radius=18),
                      polygon((664, 402), (676, 358), (714, 336), (818, 334), (850, 352), (850, 462), (820, 482), (716, 482),
                              (680, 456), radius=24)))
    d.part(STEEL, curve((820, 334), (856, 340), (872, 380, 872, 430, 852, 482), (816, 482), (842, 432, 842, 382, 820, 334)))
    d.groove(way((330, 268), (600, 272), (650, 300)), strength=0.6)
    # Slide
    d.part(STEEL, polygon((40, 184), (238, 186), (288, 214), (322, 226), (322, 304), (64, 306), (44, 286), radius=10), TUBE)
    d.part(METAL, polygon((36, 104), (58, 77), (848, 78), (1206, 80), (1230, 100), (1254, 190), (1256, 234), (322, 228),
                          (286, 214), (236, 188), (38, 188), radius=10),
           ((0.0, 1.5), (0.12, 1.75), (0.24, 1.1), (0.7, 0.92), (1.0, 0.62)))
    d.groove(way((52, 114), (940, 114)), strength=0.6)
    for x in range(956, 1146, 21):
        d.groove(way((x, 112), (x, 222)), width=0.75)
    d.slot(polygon((586, 212), (612, 208), (618, 226), (586, 226), radius=4))
    d.groove(way((420, 150), (560, 150)), way((420, 168), (530, 168)), strength=0.35)
    # Controls
    d.part(DARK, polygon((714, 262), (732, 240), (936, 236), (936, 276), (740, 290), radius=16))
    d.groove(way((836, 242), (842, 284)))
    d.part(DARK, polygon((1152, 240), (1240, 238), (1232, 262), (1204, 286), (1166, 276), radius=10))
    d.pin(936, 440, 22, DARK)
    # Grip
    d.part(GRIP, polygon((946, 290), (998, 262), (1082, 254), (1132, 270), (1192, 388), (1352, 790), (1346, 836), (1320, 860),
                         (1150, 890), (1126, 852), radius=16), ((0.0, 1.5), (0.3, 1.15), (1.0, 0.8)))
    for i in range(17):
        y = 300 + i * 34
        left = 952 + (y - 290) * 0.318
        d.groove(way((left + 12, y + 26), (min(left + 196, 1140 + (y - 270) * 0.40), y - 14)), strength=0.45)
    for x, y in ((1060, 330), (1236, 808)):
        d.pin(x, y, 23)
        d.groove(way((x - 14, y + 8), (x + 14, y - 8)))


def silenced(d):
    d.tube(BLACK, box(-640, 82, 60, 216, 16))
    d.groove(way((-596, 86), (-596, 212)), way((-572, 86), (-572, 212)), way((8, 86), (8, 212)))
    d.groove(way((-520, 118), (-60, 118)), strength=0.35)
    pistol(d)


def deagle(d):
    d.part(METAL, polygon((846, 84), (900, 78), (926, 62), (940, 76), (912, 110), (872, 142), radius=8))
    d.part(DARK, polygon((30, 40), (48, 14), (92, 38), radius=5))
    d.part(DARK, polygon((752, 54), (764, 26), (806, 26), (820, 54), radius=5))
    # Frame
    d.part(METAL, cut(polygon((392, 204), (880, 208), (912, 246), (984, 256), (994, 280), (984, 304), (904, 318), (892, 372),
                              (906, 440), (962, 640), (950, 672), (690, 700), (652, 604), (622, 478), (584, 444), (446, 440),
                              (410, 404), (404, 300), (384, 262), radius=18),
                      polygon((434, 312), (452, 288), (560, 286), (590, 304), (590, 398), (566, 418), (458, 418), (436, 394),
                              radius=20)))
    d.part(STEEL, curve((566, 286), (600, 294), (610, 336, 608, 372, 592, 418), (560, 418), (584, 372, 582, 330, 566, 286)))
    # Barrel and slide
    d.tube(STEEL, polygon((8, 208), (424, 208), (424, 262), (44, 264), (10, 242), radius=8))
    d.part(BRIGHT, polygon((0, 62), (38, 34), (424, 28), (470, 48), (838, 48), (866, 70), (882, 190), (882, 216), (2, 216),
                           radius=10), ((0.0, 1.35), (0.14, 1.5), (0.26, 1.05), (0.7, 0.86), (1.0, 0.55)))
    d.groove(way((14, 88), (432, 88)), way((446, 46), (456, 206)))
    d.groove(way((470, 176), (868, 176)), strength=0.6)
    d.slot(polygon((482, 66), (640, 66), (648, 128), (486, 128), radius=8))
    d.tube(BRIGHT, box(496, 76, 610, 118, 4))
    for x in range(706, 846, 22):
        d.groove(way((x, 84), (x + 8, 166)), width=0.75)
    d.part(DARK, polygon((700, 220), (806, 216), (820, 240), (760, 254), (704, 248), radius=10))
    d.pin(462, 236, 12)
    # Grip
    d.part(POLYMER, polygon((646, 292), (700, 268), (852, 270), (872, 320), (880, 436), (936, 640), (914, 658), (704, 678),
                            (664, 570), radius=18), ((0.0, 1.5), (0.3, 1.15), (1.0, 0.8)))
    for i in range(9):
        y = 320 + i * 38
        d.groove(way((664 + i * 7, y + 12), (862 + i * 7, y - 8)), strength=0.55)
    d.pin(776, 470, 24, METAL)


# Shotguns


def shotgun(d):
    d.part(AMBER, curve((1060, 84), (1110, 90), (1180, 112, 1260, 100, 1492, 128), (1492, 312), (1474, 316), (1330, 258, 1240, 212,
                         1180, 212), (1130, 214, 1096, 204, 1074, 180)), WOOD)
    d.groove(way((1150, 128), (1260, 140, 1360, 150, 1470, 164)), way((1220, 190), (1320, 210, 1400, 244, 1472, 272)), strength=0.35)
    d.part(BLACK, polygon((1486, 124), (1510, 126), (1508, 322), (1484, 316), radius=5))
    d.tube(STEEL, box(34, 114, 830, 150, 8))
    d.tube(BRIGHT, box(0, 68, 830, 104, 4))
    d.pin(20, 60, 9, BRASS)
    d.part(METAL, box(22, 108, 64, 156, 8), TUBE)
    d.part(METAL, box(246, 62, 284, 158, 7), TUBE)
    d.part(AMBER, polygon((384, 100), (704, 100), (704, 172), (414, 172), (384, 150), radius=16), WOOD)
    for x in range(430, 690, 26):
        d.groove(way((x, 106), (x, 166)), width=0.7)
    d.wire(METAL, 9, way((930, 184), (944, 224), (952, 238, 966, 242, 984, 242), (1040, 242), (1064, 240, 1070, 222, 1072, 186)))
    d.wire(STEEL, 8, way((1000, 186), (1014, 202, 1016, 216, 1006, 232)))
    d.part(METAL, polygon((800, 58), (1000, 56), (1066, 82), (1092, 130), (1084, 178), (1030, 188), (800, 188), radius=12))
    d.slot(box(850, 80, 974, 122, 10))
    d.tube(BRIGHT, box(858, 86, 940, 114, 4))
    d.groove(way((808, 142), (1078, 142)), strength=0.5)
    d.pin(866, 166, 8)
    d.pin(980, 166, 8)


def sawnoff(d):
    d.part(AMBER, curve((724, 70), (800, 78, 910, 160, 992, 300), (1006, 332, 968, 364, 934, 350), (880, 276, 826, 206, 734, 186)),
           WOOD)
    d.groove(way((790, 120), (860, 170, 910, 232, 950, 306)), way((770, 158), (830, 196, 880, 256, 920, 318)), strength=0.4)
    d.part(BRASS, polygon((930, 356), (996, 318), (1008, 336), (944, 372), radius=6))
    d.tube(DARK, box(0, 98, 560, 142, 5))
    d.tube(STEEL, box(0, 56, 560, 108, 5))
    d.groove(way((26, 60), (26, 138)))
    d.pin(18, 50, 8, BRASS)
    d.part(AMBER, polygon((232, 112), (556, 108), (556, 180), (300, 168), (246, 138), radius=14), WOOD)
    for i in range(6):
        d.groove(way((380 + i * 24, 126), (360 + i * 24, 166)), strength=0.6)
    d.wire(METAL, 8, way((580, 180), (588, 226), (592, 240, 604, 244, 620, 244), (690, 244), (712, 242, 718, 226, 720, 184)))
    d.wire(STEEL, 7, way((628, 184), (640, 200, 642, 212, 634, 226)))
    d.wire(STEEL, 7, way((670, 184), (682, 200, 684, 212, 676, 226)))
    d.part(DARK, polygon((686, 60), (716, 12), (752, 10), (748, 28), (732, 36), (740, 72), radius=6))
    d.part(BRIGHT, polygon((540, 50), (696, 48), (746, 74), (746, 178), (712, 190), (556, 188), (540, 170), radius=14))
    d.groove(way((566, 78), (630, 70, 700, 80, 716, 110), (722, 150, 660, 166, 570, 160)), strength=0.6)
    d.groove(way((590, 104), (640, 96, 680, 104, 684, 122), (676, 142, 630, 142, 592, 136)), strength=0.5)
    d.pin(560, 168, 9)
    d.part(METAL, polygon((560, 50), (620, 34), (640, 40), (600, 54), radius=5))


def spas12(d):
    d.wire(METAL, 20, way((1020, 76), (1446, 64)))
    d.part(METAL, cut(polygon((1424, 40), (1470, 40), (1486, 60), (1496, 262), (1480, 280), (1438, 276), (1424, 250), radius=14),
                      polygon((1446, 92), (1466, 92), (1474, 234), (1450, 236), radius=8)))
    d.tube(STEEL, box(44, 138, 760, 176, 8))
    d.tube(STEEL, box(0, 94, 720, 128, 5))
    d.part(METAL, box(30, 88, 74, 182, 8), TUBE)
    d.part(DARK, polygon((54, 96), (62, 54), (82, 54), (92, 96), radius=5))
    d.tube(POLYMER, box(168, 58, 690, 104, 10))
    for x in range(196, 660, 58):
        d.slot(box(x, 72, x + 36, 86, 6))
    d.part(POLYMER, polygon((226, 126), (606, 126), (606, 212), (262, 212), (226, 186), radius=16), TUBE)
    for x in range(268, 590, 28):
        d.groove(way((x, 134), (x, 204)), width=0.8)
    d.part(POLYMER, polygon((984, 196), (1078, 192), (1100, 260), (1136, 362), (1122, 376), (1046, 388), (1030, 372), radius=14))
    for i in range(6):
        d.groove(way((1024 + i * 8, 250 + i * 20), (1086 + i * 7, 242 + i * 20)), strength=0.5)
    d.wire(METAL, 9, way((850, 204), (858, 250), (864, 264, 878, 268, 896, 268), (980, 268), (1000, 266, 1006, 252, 1010, 230)))
    d.wire(STEEL, 8, way((930, 206), (946, 222, 948, 238, 938, 254)))
    d.part(METAL, polygon((664, 54), (1020, 52), (1066, 84), (1078, 130), (1070, 204), (1020, 212), (664, 212), radius=12))
    d.slot(box(720, 76, 870, 122, 8))
    d.tube(BRIGHT, box(730, 84, 826, 112, 4))
    d.groove(way((674, 146), (1066, 146)), strength=0.6)
    d.groove(way((900, 66), (900, 140)), way((930, 66), (930, 140)), strength=0.5)
    d.pin(716, 180, 9)
    d.pin(906, 184, 9)
    d.pin(1016, 176, 13)


# Submachine guns


def micro_uzi(d):
    d.part(DARK, cut(polygon((812, 24), (862, 6), (892, 24), (904, 62), (910, 290), (898, 312), (840, 322), (820, 262), radius=18),
                     polygon((834, 66), (868, 58), (876, 186), (836, 194), radius=10)))
    d.tube(STEEL, box(34, 136, 182, 194, 8))
    for x in range(112, 170, 13):
        d.groove(way((x, 138), (x, 192)), width=0.7)
    d.part(METAL, polygon((180, 82), (186, 44), (204, 40), (232, 58), (238, 82), radius=7))
    d.part(METAL, box(306, 48, 372, 84, 14))
    d.part(METAL, polygon((588, 82), (604, 58), (700, 38), (712, 44), (712, 82), radius=7))
    d.part(STEEL, polygon((520, 540), (646, 540), (648, 626), (522, 620), radius=6))
    d.groove(way((526, 604), (644, 608)))
    d.part(POLYMER, curve((500, 256), (748, 256), (696, 296, 678, 322, 690, 400), (710, 470, 718, 520, 716, 560), (704, 572),
                          (512, 566), (502, 552)))
    for i in range(8):
        d.groove(way((528, 330 + i * 27), (668, 330 + i * 27)), strength=0.55)
    d.wire(METAL, 13, way((350, 260), (354, 334), (360, 354, 380, 358, 404, 360), (460, 360), (486, 356, 498, 346, 504, 330)))
    d.wire(STEEL, 12, way((452, 262), (466, 290, 462, 314, 446, 332)))
    d.part(DARK, polygon((168, 200), (828, 200), (828, 258), (790, 266), (176, 268), (168, 258), radius=6))
    d.part(METAL, polygon((174, 74), (824, 74), (830, 82), (830, 206), (174, 206), radius=7))
    d.slot(polygon((420, 96), (560, 96), (560, 146), (420, 146), radius=6))
    d.tube(BRIGHT, box(430, 104, 530, 138, 4))
    d.groove(way((184, 176), (822, 176)), strength=0.6)
    d.groove(way((610, 98), (790, 98)), way((610, 116), (740, 116)), strength=0.35)
    d.pin(232, 232, 12)
    d.pin(760, 230, 12)
    d.pin(786, 150, 10)


def tec9(d):
    d.tube(DARK, box(0, 126, 340, 168))
    d.part(STEEL, cut(box(20, 94, 340, 200, 12), *(oval(x, y, 15) for x in range(62, 310, 50) for y in (122, 172))), TUBE)
    d.part(METAL, polygon((26, 98), (34, 62), (50, 62), (66, 98), radius=5))
    d.part(STEEL, polygon((412, 300), (510, 300), (510, 640), (498, 650), (420, 646), (412, 636), radius=6))
    d.groove(way((440, 340), (440, 620)), way((482, 340), (482, 620)), width=0.7)
    d.part(POLYMER, polygon((660, 232), (784, 232), (796, 290), (838, 440), (826, 458), (724, 470), (710, 456), radius=16))
    for i in range(7):
        d.groove(way((702 + i * 5, 300 + i * 21), (784 + i * 6, 290 + i * 21)), strength=0.55)
    d.wire(METAL, 10, way((520, 250), (524, 312), (530, 330, 544, 334, 566, 334), (640, 334), (668, 330, 676, 316, 682, 290)))
    d.wire(STEEL, 9, way((604, 250), (618, 272, 618, 292, 604, 312)))
    d.part(POLYMER, polygon((326, 186), (806, 186), (800, 244), (764, 254), (524, 254), (524, 334), (398, 334), (396, 254),
                            (340, 252), radius=10))
    d.tube(METAL, box(300, 68, 838, 200, 16))
    d.part(DARK, box(826, 76, 872, 192, 12), TUBE)
    d.slot(box(420, 96, 654, 120, 8))
    d.part(BRIGHT, box(470, 88, 502, 126, 6))
    d.slot(box(560, 138, 690, 172, 8))
    d.groove(way((326, 222), (790, 222)), strength=0.5)
    d.part(METAL, polygon((760, 72), (768, 42), (796, 42), (806, 72), radius=5))
    d.pin(560, 226, 9)
    d.pin(740, 226, 9)


# Rifles


def country_rifle(d):
    d.part(AMBER, curve((480, 100), (900, 98), (970, 108), (1010, 150, 1060, 112, 1130, 114), (1560, 142), (1566, 330), (1540, 338),
                         (1320, 268, 1200, 246, 1150, 244), (1096, 244, 1070, 186, 1024, 180), (700, 176), (500, 158), (470, 130)),
           WOOD)
    d.groove(way((1130, 146), (1260, 160, 1400, 176, 1544, 190)), way((1210, 220), (1330, 236, 1440, 272, 1540, 300)), strength=0.35)
    d.groove(way((500, 126), (880, 130)), strength=0.35)
    d.part(BLACK, polygon((1558, 138), (1582, 140), (1584, 340), (1556, 336), radius=5))
    d.tube(STEEL, polygon((0, 84), (720, 76), (720, 112), (0, 108), radius=3))
    d.part(METAL, polygon((14, 86), (24, 54), (40, 54), (56, 86), radius=5))
    d.part(METAL, polygon((590, 80), (604, 54), (660, 60), (676, 80), radius=5))
    d.part(METAL, box(560, 74, 590, 168, 5), TUBE)
    d.wire(METAL, 8, way((884, 178), (894, 216), (900, 230, 914, 234, 932, 234), (1004, 234), (1024, 232, 1030, 216, 1036, 186)))
    d.wire(STEEL, 7, way((962, 180), (976, 196, 976, 210, 966, 222)))
    d.tube(METAL, polygon((700, 66), (960, 66), (990, 80), (994, 110), (700, 114), radius=7))
    d.slot(box(770, 74, 900, 92, 6))
    d.tube(BRIGHT, box(890, 74, 1044, 98, 8))
    d.wire(BRIGHT, 13, way((984, 92), (1000, 110), (1014, 148)))
    d.pin(1018, 158, 17, BRIGHT)
    d.pin(730, 136, 8)
    d.pin(900, 146, 8)


def sniper_rifle(d):
    d.wire(DARK, 15, way((560, 190), (360, 262)))
    d.wire(METAL, 15, way((590, 196), (400, 290)))
    d.part(DARK, polygon((330, 250), (372, 246), (380, 268), (340, 276), radius=7))
    d.part(DARK, polygon((370, 278), (412, 274), (420, 298), (380, 304), radius=7))
    d.part(OLIVE, cut(polygon((500, 128), (1060, 122), (1120, 132), (1180, 124), (1640, 126), (1654, 140), (1660, 350), (1610, 362),
                              (1450, 302), (1346, 294), (1312, 356), (1220, 362), (1180, 262), (1110, 228), (760, 224), (516, 196),
                              radius=18),
                      polygon((1196, 178), (1330, 174), (1356, 204), (1310, 244), (1232, 244), radius=20)))
    d.part(BLACK, polygon((1648, 126), (1676, 128), (1680, 360), (1652, 356), radius=6))
    d.part(MOSS, polygon((1380, 112), (1600, 112), (1612, 124), (1604, 150), (1390, 150), (1372, 128), radius=10))
    d.groove(way((540, 166), (1040, 170)), strength=0.5)
    for x in range(620, 800, 44):
        d.slot(box(x, 184, x + 28, 196, 5))
    d.part(DARK, polygon((860, 216), (970, 216), (966, 292), (868, 292), radius=6))
    d.groove(way((880, 236), (880, 280)), way((950, 236), (950, 280)), strength=0.6)
    d.wire(METAL, 9, way((1006, 224), (1012, 268), (1018, 282, 1032, 286, 1048, 286), (1120, 286), (1146, 284, 1154, 268, 1160, 246)))
    d.wire(STEEL, 8, way((1084, 226), (1098, 242, 1098, 256, 1088, 270)))
    d.tube(STEEL, box(90, 110, 740, 138, 4))
    d.tube(DARK, box(0, 102, 116, 146, 7))
    for x in (30, 54, 78):
        d.slot(box(x, 112, x + 11, 136, 4))
    d.tube(METAL, polygon((700, 98), (1070, 98), (1096, 112), (1096, 140), (700, 142), radius=7))
    d.tube(BRIGHT, box(1060, 102, 1130, 124, 6))
    d.wire(BRIGHT, 13, way((1046, 118), (1062, 136), (1078, 172)))
    d.pin(1082, 182, 16, DARK)
    d.part(METAL, box(752, 54, 796, 106, 5))
    d.part(METAL, box(940, 54, 984, 106, 5))
    d.part(DARK, polygon((664, 24), (1040, 24), (1040, 60), (664, 60)), TUBE)
    d.part(DARK, polygon((540, 4), (640, 10), (690, 24), (690, 60), (640, 76), (540, 82), radius=7), TUBE)
    d.part(LENS, polygon((534, 8), (548, 6), (548, 80), (534, 78), radius=4))
    d.part(DARK, polygon((1020, 24), (1076, 8), (1140, 8), (1140, 78), (1076, 78), (1020, 60), radius=7), TUBE)
    d.groove(way((1092, 10), (1092, 76)), way((1106, 10), (1106, 76)))
    d.part(METAL, box(838, -14, 894, 30, 7))
    d.groove(way((852, -10), (852, 12)), way((866, -10), (866, 12)), way((880, -10), (880, 12)), width=0.5)


# Heavy weapons


def rocket_launcher(d):
    d.part(POLYMER, polygon((884, 150), (954, 150), (976, 286), (966, 298), (904, 302), radius=12))
    d.part(AMBER, polygon((690, 136), (772, 136), (806, 300), (794, 314), (720, 320), (706, 306), radius=14), WOOD)
    d.wire(METAL, 9, way((588, 136), (594, 190), (600, 206, 614, 210, 632, 210), (710, 210)))
    d.wire(STEEL, 8, way((660, 140), (674, 158, 674, 176, 662, 192)))
    d.part(STEEL, polygon((1416, 84), (1596, 30), (1608, 38), (1608, 182), (1596, 190), (1416, 136), radius=5), TUBE)
    d.groove(way((1580, 38), (1580, 184)))
    d.tube(METAL, box(480, 80, 1440, 140, 6))
    d.part(AMBER, polygon((824, 60), (1128, 60), (1146, 76), (1146, 144), (1128, 160), (824, 160), (808, 144), (808, 76), radius=14),
           WOOD)
    d.groove(way((850, 62), (850, 158)), way((1100, 62), (1100, 158)), width=0.8)
    d.groove(way((880, 96), (1070, 92)), way((880, 126), (1070, 128)), strength=0.35)
    d.part(METAL, polygon((560, 84), (570, 14), (590, 14), (604, 84), radius=5))
    d.part(DARK, polygon((680, 82), (690, 20), (700, 12), (780, 12), (792, 24), (792, 82), radius=8))
    d.pin(736, 46, 17, LENS)
    d.tube(STEEL, box(360, 90, 500, 130, 4))
    d.part(OLIVE, curve((30, 110), (150, 32), (184, 18, 226, 20, 262, 36), (384, 84), (384, 136), (262, 184), (226, 200, 184, 202, 150, 188)),
           TUBE)
    d.part(BRASS, curve((0, 110), (62, 82), (62, 138)), TUBE)
    d.groove(way((176, 26), (176, 194)), way((280, 46), (280, 174)), width=0.8)


def heat_seeker(d):
    d.part(DARK, polygon((420, 280), (500, 280), (500, 392), (488, 402), (432, 402), (420, 392), radius=8), ROUND)
    d.part(POLYMER, polygon((580, 290), (664, 286), (700, 430), (688, 444), (616, 450), (604, 438), radius=14))
    for i in range(5):
        d.groove(way((610 + i * 5, 330 + i * 20), (668 + i * 5, 324 + i * 20)), strength=0.5)
    d.wire(METAL, 9, way((506, 296), (512, 340), (518, 354, 530, 358, 546, 358), (600, 358)))
    d.wire(STEEL, 8, way((556, 298), (568, 314, 568, 328, 558, 342)))
    d.part(METAL, polygon((350, 184), (680, 184), (680, 292), (664, 304), (410, 304), (368, 264), radius=14))
    d.slot(box(410, 214, 500, 250, 8))
    d.pin(620, 262, 12)
    d.tube(OLIVE, box(40, 48, 1560, 194, 8))
    for left, right in ((0, 96), (1504, 1600)):
        d.part(MOSS, box(left, 32, right, 210, 14), TUBE)
        d.groove(way((left + 48, 36), (left + 48, 206)))
    for x in (720, 1180):
        d.part(MOSS, box(x, 42, x + 44, 200, 5), TUBE)
    d.part(BRASS, box(820, 104, 1100, 116, 2), FLAT)
    d.groove(way((820, 138), (1020, 138)), way((820, 152), (960, 152)), strength=0.5)
    d.part(METAL, polygon((272, 60), (280, -20), (300, -36), (560, -36), (604, 10), (612, 60), radius=14))
    d.slot(polygon((300, -14), (348, -14), (348, 36), (300, 36), radius=7))
    d.part(LENS, polygon((306, -8), (322, -8), (322, 30), (306, 30), radius=5))
    d.groove(way((380, -10), (560, -10)), way((380, 14), (580, 14)), strength=0.6)


def flamethrower(d):
    d.part(FLAME, curve((54, 84), (20, 70, -30, 92, -70, 62), (-52, 96, -96, 104, -130, 112), (-90, 122, -50, 126, -64, 156),
                        (-20, 132, 20, 148, 54, 134)), FLAT, 0.0)
    d.part(color(0xFBE08A), curve((54, 96), (24, 92, -4, 98, -40, 104), (-10, 116, 20, 124, 54, 122)), FLAT, 0.0)
    d.part(POLYMER, polygon((1010, 190), (1100, 186), (1150, 356), (1136, 370), (1066, 378), (1052, 364), radius=14))
    for i in range(6):
        d.groove(way((1044 + i * 6, 236 + i * 21), (1106 + i * 6, 228 + i * 21)), strength=0.5)
    d.wire(METAL, 9, way((1000, 196), (1006, 246), (980, 262, 950, 262, 930, 246), (924, 196)))
    d.wire(STEEL, 8, way((966, 196), (978, 212, 978, 226, 968, 240)))
    d.tube(RED, box(420, 206, 900, 336, 54))
    d.groove(way((500, 210), (500, 332)), way((824, 210), (824, 332)), width=0.9)
    d.groove(way((540, 292), (790, 292)), strength=0.4)
    d.part(DARK, box(470, 180, 512, 226, 6))
    d.part(DARK, box(800, 180, 842, 226, 6))
    d.wire(BLACK, 22, way((896, 276), (950, 290, 990, 320, 1010, 300), (1030, 270, 1000, 220, 1000, 190)))
    d.tube(STEEL, box(150, 88, 700, 124, 4))
    d.wire(BRIGHT, 11, way((170, 148), (420, 148), (470, 160), (486, 186)))
    d.tube(DARK, box(44, 70, 190, 146, 10))
    for x in (74, 104, 134):
        d.slot(box(x, 86, x + 14, 130, 6))
    d.part(METAL, polygon((620, 62), (1120, 60), (1184, 92), (1196, 180), (1160, 202), (620, 200), radius=14))
    d.groove(way((640, 130), (1180, 130)), strength=0.6)
    for x in range(660, 860, 34):
        d.slot(box(x, 82, x + 20, 112, 5))
    d.pin(1010, 98, 20, BRIGHT)
    d.groove(way((1010, 98), (1020, 86)))
    d.part(POLYMER, cut(polygon((690, 66), (720, 4), (740, -6), (960, -6), (980, 4), (1010, 64), radius=14),
                        polygon((744, 56), (760, 24), (940, 24), (956, 56), radius=8)))
    d.part(POLYMER, polygon((1176, 92), (1330, 100), (1344, 114), (1350, 250), (1336, 262), (1300, 256), (1270, 190), (1186, 176),
                            radius=12))


def minigun(d):
    d.part(OLIVE, polygon((780, 226), (1046, 226), (1046, 424), (1034, 436), (792, 436), (780, 424), radius=8))
    d.groove(way((800, 268), (1026, 268)), way((800, 396), (1026, 396)))
    d.groove(way((840, 300), (980, 300)), way((840, 320), (930, 320)), strength=0.5)
    d.pin(1008, 334, 15)
    for i, y in enumerate((40, 72, 104, 136, 168)):
        d.tube(BRIGHT if i == 1 else STEEL, box(0, y, 720, y + 30, 4))
    for left, right in ((36, 78), (330, 372), (630, 690)):
        d.part(METAL, box(left, 28, right, 210, 9), TUBE)
    d.tube(METAL, polygon((680, 8), (1046, 8), (1130, 52), (1130, 190), (1046, 236), (680, 236), radius=18))
    for x in range(720, 900, 30):
        d.groove(way((x, 14), (x, 230)), width=0.8)
    d.part(DARK, polygon((916, 60), (1060, 60), (1090, 84), (1090, 160), (1060, 184), (916, 184), radius=10))
    d.pin(1000, 122, 34, METAL)
    d.pin(1000, 122, 12, BRIGHT)
    d.part(BRASS, box(930, 200, 1020, 214, 2), FLAT)
    d.wire(POLYMER, 32, way((764, 6), (780, -50), (790, -66, 800, -68, 816, -68), (960, -68), (976, -68, 986, -64, 992, -50), (1006, 6)))
    d.part(POLYMER, cut(polygon((1112, 40), (1290, 40), (1330, 74), (1336, 220), (1314, 244), (1112, 210), radius=18),
                        polygon((1166, 86), (1270, 86), (1286, 104), (1286, 188), (1166, 172), radius=13)))
    d.part(RED, box(1180, 24, 1226, 46, 6))


# Hands and things to hit with


def fist(d):
    light, pale, half, dark = color(0xA9704C), color(0xC9956E), color(0x66402C), color(0x402419)
    hand = curve((620, 132), (560, 134, 500, 134, 462, 122), (424, 108, 398, 84, 366, 62), (330, 36, 280, 22, 232, 28),
                 (194, 32, 164, 48, 158, 76), (124, 72, 86, 82, 68, 106), (46, 132, 46, 160, 62, 180), (30, 196, 24, 240, 46, 262),
                 (32, 280, 36, 318, 64, 332), (62, 360, 80, 388, 112, 392), (160, 402, 220, 402, 272, 394), (350, 384, 420, 352, 478, 338),
                 (520, 330, 570, 330, 620, 334))
    d.part(SKIN, hand, ((0.0, 1.12), (0.6, 1.0), (1.0, 0.86)), 0.0)
    # The underside, and the side of the fingers that turns away.
    d.paint(half, hand, curve((60, 372), (150, 388, 270, 366, 350, 336), (430, 304, 530, 296, 620, 300), (620, 420), (60, 420)))
    d.paint(dark, hand, curve((90, 392), (190, 396, 290, 376, 380, 346), (460, 322, 540, 318, 620, 320), (620, 420), (100, 420)))
    for top, bottom in ((96, 182), (184, 264), (266, 334), (336, 394)):
        d.paint(half, hand, curve((20, top), (78, top + 4), (62, top + 26, 62, bottom - 20, 84, bottom), (20, bottom)))
    # Every finger is bright above and dark below; then the gaps between them.
    for x, top, bottom in ((74, 92, 178), (58, 190, 260), (64, 270, 330), (88, 340, 386)):
        high = bottom - top
        d.paint(light, hand, curve((x, top + high * 0.36), (x + 24, top + 2, 150, top - 2, 218, top + high * 0.3),
                                   (160, top + high * 0.3, x + 50, top + high * 0.34, x, top + high * 0.36)))
        d.paint(half, hand, curve((x - 20, bottom - high * 0.24), (x + 40, bottom - high * 0.14, 180, bottom - high * 0.26, 262, bottom - high * 0.1),
                                  (190, bottom + 4, x + 40, bottom + 8, x - 20, bottom + 8)))
    for left, y, right, end in ((44, 182, 236, 166), (30, 262, 232, 250), (48, 332, 238, 322)):
        d.paint(dark, hand, curve((left, y - 8), (left + 50, y - 1, right - 60, end + 3, right, end - 4),
                                  (right - 50, end + 15, left + 60, y + 14, left, y + 9)))
    # The knuckles: light on them, shade behind them, and the sinews that run to the wrist.
    for x, y, size in ((234, 120, 1.0), (230, 206, 1.05), (234, 286, 0.95), (244, 352, 0.72)):
        d.paint(half, hand, curve((x + 6, y - 34 * size), (x + 44 * size, y - 26 * size, x + 46 * size, y + 26 * size, x + 2, y + 36 * size),
                                  (x + 26 * size, y + 18 * size, x + 26 * size, y - 16 * size, x + 6, y - 34 * size)))
        d.paint(pale, hand, curve((x - 20 * size, y - 20 * size), (x + 2, y - 30 * size, x + 18 * size, y - 16 * size, x + 16 * size, y),
                                  (x + 4, y - 10 * size, x - 10 * size, y - 12 * size, x - 20 * size, y - 20 * size)), opacity=0.85)
    for start, middle, end in (((272, 168), (360, 182), (452, 196)), ((268, 250), (360, 244), (456, 232)), ((276, 322), (350, 300), (440, 270))):
        d.paint(half, hand, curve(start, (start[0] + 40, start[1] - 10, middle[0], middle[1] - 9, *end),
                                  (middle[0], middle[1] + 7, start[0] + 40, start[1] + 9, *start)))
    d.paint(light, hand, curve((290, 200), (350, 196, 420, 204, 476, 214), (420, 222, 340, 222, 290, 218)),
            curve((300, 132), (360, 140, 430, 156, 486, 164), (430, 172, 360, 160, 300, 150)), opacity=0.7)
    # The thumb rests on the first finger.
    thumb = curve((470, 120), (424, 108, 398, 84, 366, 62), (330, 36, 280, 22, 232, 28), (194, 32, 164, 48, 158, 76),
                  (168, 94, 210, 96, 250, 92), (310, 90, 370, 112, 430, 150))
    d.paint(dark, hand, curve((150, 76), (176, 106, 226, 108, 262, 104), (320, 102, 370, 126, 440, 160), (400, 112), (300, 80), (200, 80)))
    d.paint(SKIN, hand, thumb)
    d.paint(half, thumb, curve((158, 76), (210, 86, 280, 74, 330, 82), (380, 92, 420, 122, 450, 146), (400, 170), (150, 110)))
    d.paint(light, thumb, curve((190, 48), (240, 34, 300, 36, 344, 60), (390, 88, 420, 112, 460, 126), (400, 110, 360, 84, 318, 66),
                                (276, 52, 230, 54, 190, 48)))
    d.paint(pale, thumb, curve((172, 66), (176, 50, 196, 42, 220, 42), (232, 50, 226, 64, 208, 70), (192, 76, 176, 76, 172, 66)))
    d.paint(half, thumb, curve((286, 34), (300, 48, 300, 62, 292, 74), (290, 60, 288, 48, 280, 34)),
            curve((304, 38), (318, 52, 318, 66, 310, 78), (308, 64, 306, 52, 298, 38)))
    # A watch
    strap = polygon((520, 124), (560, 126), (560, 340), (520, 338), radius=6)
    d.paint(dark, hand, polygon((508, 120), (572, 120), (572, 344), (508, 344)), opacity=0.55)
    d.part(BRASS, strap, TUBE)
    for y in range(146, 330, 22):
        d.groove(way((522, y), (558, y)), strength=0.7)
    d.part(BRASS, oval(540, 232, 42, 45))
    d.part(CLOTH, oval(540, 232, 29, 32))
    d.groove(way((540, 232), (540, 211)), way((540, 232), (555, 238)), width=0.5)


def knuckles(d):
    d.part(BRASS, cut(polygon((34, 150), (566, 150), (536, 276), (452, 330), (148, 330), (64, 276), radius=46),
                      polygon((150, 224), (450, 224), (416, 280), (184, 280), radius=24)))
    for x, y in ((84, 118), (228, 92), (372, 92), (516, 118)):
        d.part(BRASS, cut(oval(x, y, 84), oval(x, y, 50)))
    d.groove(way((112, 262), (160, 308), (440, 308), (488, 262)), strength=0.5)


def golf_club(d):
    d.tilt = -0.20
    d.tube(BRIGHT, box(130, 194, 1050, 210, 3))
    d.tube(POLYMER, polygon((1030, 188), (1390, 180), (1400, 190), (1400, 216), (1390, 224), (1030, 216), radius=7))
    for x in range(1060, 1380, 24):
        d.groove(way((x, 190), (x + 10, 214)), strength=0.6)
    d.part(BRIGHT, curve((116, 186), (160, 190), (158, 216), (132, 262), (98, 320, 50, 346, 10, 336), (-8, 326, -6, 300, 12, 288),
                         (66, 262, 98, 226, 116, 186)))
    for i in range(4):
        d.groove(way((26 + i * 15, 314 - i * 15), (70 + i * 13, 318 - i * 20)), strength=0.7)


def nightstick(d):
    d.tube(POLYMER, box(822, -72, 866, 76, 10))
    d.part(POLYMER, box(800, -104, 888, -60, 18), TUBE)
    for y in (-36, -14, 8):
        d.groove(way((824, y), (864, y)), strength=0.7)
    d.tube(POLYMER, box(0, 60, 1180, 114, 24))
    d.part(POLYMER, box(1152, 52, 1204, 122, 14), TUBE)
    for x in range(920, 1140, 20):
        d.groove(way((x, 64), (x, 110)), width=0.7)
    d.groove(way((60, 84), (760, 84)), strength=0.3)


def knife(d):
    d.part(BRIGHT, curve((566, 74), (300, 68), (170, 70, 70, 108, 8, 178), (130, 190), (566, 186)))
    d.part(CLOTH, curve((8, 178), (90, 150, 180, 142, 300, 142), (566, 142), (566, 186), (130, 190)), PLATE, 0.3)
    d.groove(way((190, 104), (540, 98)), width=0.9)
    for x in range(430, 550, 17):
        d.groove(way((x, 71), (x + 5, 84)), width=0.6)
    d.part(METAL, polygon((556, 36), (592, 34), (602, 44), (606, 212), (596, 226), (564, 224), radius=10))
    d.part(POLYMER, curve((598, 84), (880, 70), (936, 70, 958, 96, 958, 130), (958, 168, 932, 190, 890, 188), (820, 168, 740, 204,
                           664, 186), (600, 182)), TUBE)
    for x in range(640, 900, 22):
        d.groove(way((x, 86), (x - 6, 176)), strength=0.5)
    d.part(METAL, curve((900, 72), (944, 72, 962, 98, 962, 130), (962, 168, 938, 192, 900, 190)), TUBE)
    d.pin(932, 130, 10, HOLE)


def bat(d):
    d.part(MAPLE, curve((34, 54), (8, 62, 0, 92, 0, 122), (0, 152, 8, 182, 34, 190), (420, 192, 700, 162, 980, 142), (1250, 140),
                        (1250, 104), (980, 102), (700, 82, 420, 52, 34, 54)), WOOD)
    d.groove(way((40, 90), (260, 84, 480, 96, 700, 106)), way((30, 150), (200, 158, 420, 148, 620, 138)), strength=0.3)
    d.groove(oval(330, 120, 96, 30), strength=0.55)
    d.groove(way((270, 120), (390, 120)), strength=0.5)
    d.part(POLYMER, polygon((930, 100), (1236, 102), (1236, 142), (930, 146), radius=4), TUBE)
    for x in range(950, 1230, 26):
        d.groove(way((x, 104), (x + 16, 142)), width=0.7)
    d.part(MAPLE, box(1230, 84, 1272, 160, 14), WOOD)


def shovel(d):
    d.part(MAPLE, box(440, 96, 1140, 130, 4), WOOD)
    d.groove(way((600, 110), (1060, 112)), strength=0.35)
    d.part(METAL, curve((480, 78), (420, 72), (396, 40), (220, 24, 70, 58, 0, 112), (70, 168, 220, 200, 396, 184), (420, 152), (480, 148)))
    d.part(STEEL, curve((560, 92), (420, 84), (330, 84, 240, 98, 190, 112), (240, 128, 330, 140, 420, 140), (560, 134)), TUBE)
    d.groove(way((60, 112), (140, 112)), strength=0.5)
    d.pin(520, 113, 9)
    d.part(POLYMER, cut(polygon((1116, 88), (1180, 42), (1260, 34), (1284, 50), (1288, 176), (1262, 194), (1180, 184), (1116, 138),
                                radius=16),
                        polygon((1172, 104), (1204, 78), (1246, 74), (1248, 154), (1204, 150), (1172, 124), radius=10)))


def pool_cue(d):
    d.part(MAPLE, polygon((40, 96), (772, 86), (772, 126), (40, 112)), WOOD)
    d.part(CLOTH, polygon((14, 96), (52, 96), (52, 113), (14, 112), radius=2), TUBE)
    d.part(LENS, polygon((0, 97), (16, 95), (16, 113), (0, 111), radius=3))
    d.part(WALNUT, polygon((780, 86), (1484, 72), (1494, 80), (1494, 132), (1484, 140), (780, 126), radius=4), WOOD)
    for shift in (0, 1):
        d.part(MAPLE, polygon((800, 92 + shift * 18), (1020, 97 + shift * 14), (800, 102 + shift * 18)), FLAT, 0.0)
    d.part(POLYMER, polygon((1050, 81), (1310, 76), (1310, 136), (1050, 131)), TUBE)
    for x in range(1064, 1306, 18):
        d.groove(way((x, 84), (x, 130)), width=0.5, strength=0.7)
    d.part(BRASS, box(766, 84, 794, 128, 3), TUBE)
    d.part(BRASS, box(1470, 70, 1482, 141, 3), TUBE)


def katana(d):
    d.tilt = 0.05
    d.part(BRIGHT, curve((1030, 112), (700, 126, 320, 104, 0, 20), (52, 64), (330, 148, 700, 172, 1030, 160)))
    d.part(CLOTH, curve((30, 46), (330, 138, 700, 158, 1030, 144), (1030, 160), (700, 172, 330, 148, 52, 64)), FLAT, 0.0)
    d.groove(way((160, 84), (420, 128, 760, 138, 1010, 124)), strength=0.45)
    d.part(BRASS, box(1016, 106, 1050, 164, 4))
    d.part(METAL, polygon((1046, 64), (1066, 62), (1072, 72), (1074, 206), (1064, 214), (1048, 212), radius=8))
    d.part(POLYMER, polygon((1072, 108), (1440, 84), (1450, 92), (1454, 138), (1444, 146), (1074, 164), radius=6), TUBE)
    for i in range(8):
        x, y = 1092 + i * 43, 134 - i * 2.8
        d.part(RED, polygon((x, y), (x + 17, y - 14), (x + 34, y - 1), (x + 17, y + 13)), FLAT, 0.2)
    d.part(BRASS, polygon((1434, 80), (1462, 80), (1468, 90), (1470, 142), (1462, 150), (1438, 150), radius=6), TUBE)


def chainsaw(d):
    d.part(POLYMER, cut(polygon((1036, 116), (1290, 112), (1368, 176), (1384, 300), (1350, 356), (1050, 366), radius=36),
                        polygon((1110, 186), (1262, 180), (1314, 218), (1314, 286), (1110, 300), radius=24)))
    d.wire(STEEL, 14, way((1180, 182), (1196, 206), (1186, 230)))
    for x in range(40, 620, 46):
        for y, side in ((190, -1), (310, 1)):
            d.part(BRIGHT, polygon((x, y), (x + 6, y + side * 20), (x + 26, y + side * 12), (x + 30, y), radius=2), FLAT, 0.3)
    d.part(DARK, box(0, 184, 700, 316, 64), PLATE)
    d.part(STEEL, box(20, 202, 700, 298, 46))
    d.slot(box(470, 238, 590, 262, 12))
    d.groove(way((90, 250), (400, 250)), strength=0.4)
    d.wire(POLYMER, 30, way((676, 120), (684, 24), (690, 6, 700, 2, 716, 2), (900, 2), (918, 2, 926, 10, 932, 26), (956, 110)))
    d.part(ORANGE, polygon((610, 112), (700, 84), (980, 84), (1062, 124), (1086, 200), (1084, 340), (1046, 374), (640, 374), (606, 340),
                           radius=22))
    for x in range(700, 900, 30):
        d.slot(box(x, 110, x + 16, 160, 6))
    d.pin(880, 264, 78, DARK)
    d.pin(880, 264, 48, METAL)
    d.pin(880, 264, 16, BRIGHT)
    d.groove(way((626, 330), (780, 330)), way((980, 330), (1070, 330)), strength=0.6)
    d.pin(690, 280, 24, POLYMER)
    d.pin(1030, 170, 15, RED)
    d.part(METAL, polygon((590, 150), (640, 146), (640, 200), (596, 204), radius=7))


def flowers(d):
    for x, y in ((960, 70), (1000, 130), (1010, 190), (960, 250)):
        d.wire(LEAF, 13, way((560, 160), (x, y)))
    d.part(CLOTH, polygon((300, 30), (700, 118), (880, 130), (880, 190), (700, 202), (300, 300), (340, 160), radius=12))
    d.groove(way((330, 60), (760, 150)), way((340, 160), (780, 160)), way((330, 270), (760, 172)), strength=0.45)
    for x, y, angle in ((210, 20, -0.5), (70, 230, 0.6), (250, 310, 0.3), (330, 40, -0.9)):
        d.part(LEAF, oval(x, y, 56, 26), PLATE, 0.3)
    roses = ((120, 90, RED), (240, 60, color(0xC58A9C)), (100, 200, color(0xD0AC55)), (230, 260, RED), (330, 180, color(0xC58A9C)),
             (214, 160, CLOTH))
    for x, y, tone in roses:
        d.part(tone, oval(x, y, 74, 70), PLATE, 0.4)
        d.part(tone, oval(x - 6, y - 4, 50, 46), PLATE, 0.5)
        d.part(tone, oval(x - 4, y - 2, 26, 24), PLATE, 0.5)
        d.groove(way((x - 62, y + 8), (x - 40, y + 46, x + 20, y + 58, x + 52, y + 26)), strength=0.45)
    d.part(RED, polygon((744, 116), (800, 122), (800, 198), (744, 204), radius=7), TUBE)


def cane(d):
    d.tilt = -0.12
    d.part(WALNUT, polygon((30, 108), (1190, 92), (1190, 134), (30, 126)), WOOD)
    d.groove(way((120, 114), (1060, 108)), strength=0.35)
    d.part(POLYMER, box(0, 100, 62, 134, 8), TUBE)
    d.part(BRASS, box(60, 102, 82, 132, 2), TUBE)
    d.part(BRASS, curve((1130, 138), (1130, 88), (1146, 10, 1230, -36, 1320, -12), (1392, 10, 1404, 84, 1352, 96), (1310, 100, 1320, 52,
                         1274, 46), (1224, 44, 1198, 84, 1196, 138)))
    d.groove(way((1146, 118), (1180, 116)), way((1146, 102), (1184, 98)))


# Thrown and placed


def grenade(d):
    d.part(OLIVE, oval(190, 320, 138, 160), ROUND)
    for y in (220, 290, 360, 430):
        reach = 134 * math.sqrt(max(1 - ((y - 320) / 160) ** 2, 0))
        d.groove(way((190 - reach, y), (190 - reach * 0.4, y + 9, 190 + reach * 0.4, y + 9, 190 + reach, y)), width=0.9)
    for shift in (-66, 0, 66):
        d.groove(way((190 + shift * 0.6, 172), (190 + shift * 1.3, 260, 190 + shift * 1.3, 380, 190 + shift * 0.6, 468)), width=0.9)
    d.can(STEEL, box(138, 112, 242, 178, 7))
    d.part(METAL, polygon((126, 62), (240, 58), (252, 72), (250, 116), (128, 120), radius=8))
    d.part(BRIGHT, curve((130, 40), (262, 36), (340, 66, 368, 170, 360, 300), (334, 306), (332, 196, 306, 104, 240, 80), (130, 78)))
    d.wire(BRASS, 15, oval(74, 98, 48))
    d.pin(130, 92, 12, BRASS)


def tear_gas(d):
    d.can(STEEL, box(60, 136, 270, 520, 20))
    d.part(CLOTH, box(60, 226, 270, 300), ROUND, 0.0)
    d.part(LENS, box(60, 330, 270, 364), ROUND, 0.0)
    d.groove(way((62, 166), (268, 166)), way((62, 492), (268, 492)), width=0.8)
    d.groove(way((96, 252), (220, 252)), way((96, 272), (190, 272)), strength=0.6)
    d.can(METAL, box(110, 74, 220, 142, 8))
    d.part(BRIGHT, curve((106, 44), (240, 40), (310, 64, 334, 150, 328, 270), (304, 274), (302, 180, 280, 96, 222, 80), (106, 80)))
    d.wire(BRASS, 14, oval(56, 82, 44))


def molotov(d):
    d.part(FLAME, curve((150, 150), (70, 110, 100, 40, 130, -30), (150, -10, 160, 10, 162, 30), (190, -20, 180, -70, 160, -110),
                        (260, -50, 290, 60, 226, 150)), FLAT, 0.0)
    d.part(color(0xFBE08A), curve((168, 150), (130, 110, 150, 70, 172, 40), (186, 66, 196, 60, 204, 40), (230, 90, 228, 120, 212, 150)),
           FLAT, 0.0)
    d.part(CLOTH, polygon((150, 130), (236, 126), (244, 236), (224, 264), (196, 240), (168, 262), (146, 232), radius=7))
    d.groove(way((176, 146), (172, 236)), way((208, 144), (214, 230)), strength=0.5)
    d.can(GLASS, curve((158, 200), (230, 200), (232, 292), (236, 330, 300, 344, 300, 410), (300, 620), (298, 640, 288, 650, 268, 650),
                       (120, 650), (100, 650, 90, 640, 88, 620), (88, 410), (88, 344, 152, 330, 156, 292)))
    d.part(AMBER, box(96, 430, 292, 640, 14), ROUND, 0.0)
    d.part(CLOTH, box(90, 460, 298, 580), ROUND, 0.0)
    d.part(RED, box(90, 484, 298, 520), ROUND, 0.0)
    d.groove(way((130, 546), (256, 546)), way((150, 562), (236, 562)), strength=0.6)
    d.part(BRASS, box(150, 196, 238, 222, 6), ROUND)


def satchel(d):
    for x in (20, 220, 420):
        d.part(color(0xA89A76), box(x, 90, x + 184, 420, 12))
        d.groove(way((x + 24, 120), (x + 160, 120)), way((x + 24, 392), (x + 160, 392)), strength=0.5)
    d.part(DARK, box(8, 150, 616, 196, 4))
    d.part(DARK, box(8, 326, 616, 372, 4))
    d.wire(RED, 11, way((240, 190), (150, 110, 230, 20, 300, 90), (312, 110, 306, 130, 300, 170)))
    d.wire(LENS, 11, way((400, 190), (470, 120, 420, 10, 350, 70), (336, 90, 336, 130, 336, 170)))
    d.part(METAL, box(190, 168, 446, 360, 14))
    d.part(GLASS, box(286, 196, 420, 258, 6), FLAT, 0.2)
    d.groove(way((306, 216), (306, 240)), way((340, 216), (340, 240)), way((374, 216), (374, 240)), width=0.9)
    d.pin(236, 226, 20, RED)
    for x in range(222, 430, 46):
        d.part(DARK, box(x, 286, x + 32, 326, 6))


def detonator(d):
    d.can(STEEL, box(94, -210, 110, 80, 4))
    d.pin(102, -214, 15, RED)
    d.part(METAL, polygon((40, 60), (270, 60), (292, 84), (276, 480), (250, 512), (62, 512), (36, 480), (22, 84), radius=18))
    d.part(DARK, polygon((62, 90), (250, 90), (246, 220), (66, 220), radius=10))
    d.pin(156, 156, 44, DARK)
    d.pin(156, 154, 34, RED)
    d.part(RED, polygon((66, 84), (246, 84), (240, 62), (72, 62), radius=6))
    d.pin(86, 252, 11, GLASS)
    for y in (290, 340, 390):
        for x in (78, 138, 198):
            d.part(DARK, box(x, y, x + 42, y + 32, 7))
    d.groove(way((80, 454), (230, 454)), way((80, 470), (230, 470)), strength=0.6)


# Tools


def spray_can(d):
    for x, y, size in ((-22, 40, 15), (-66, 10, 20), (-74, 66, 17), (-120, 36, 24)):
        d.part(LEAF, oval(x, y, size), FLAT, 0.3)
    d.can(LEAF, box(40, 180, 270, 560, 20))
    d.part(CLOTH, polygon((40, 290), (270, 250), (270, 410), (40, 450)), ROUND, 0.0)
    d.can(BRIGHT, polygon((40, 196), (88, 116), (222, 116), (270, 196), radius=8))
    d.groove(way((42, 196), (268, 196)), way((42, 536), (268, 536)), width=0.8)
    d.can(CLOTH, box(98, 20, 212, 124, 14))
    d.pin(112, 56, 12, HOLE)


def extinguisher(d):
    d.wire(POLYMER, 30, way((220, 90), (90, 60, 40, 170, 60, 330)))
    d.part(POLYMER, polygon((36, 310), (90, 306), (110, 470), (16, 476), radius=12), ROUND)
    d.can(RED, box(150, 150, 400, 620, 56))
    d.part(CLOTH, box(150, 290, 400, 450), ROUND, 0.0)
    d.part(RED, polygon((230, 410), (250, 340), (276, 320), (290, 350), (318, 370), (312, 412)), FLAT, 0.0)
    d.groove(way((152, 210), (398, 210)), way((152, 590), (398, 590)), width=0.8)
    d.can(METAL, box(226, 74, 326, 160, 10))
    d.part(STEEL, polygon((230, 70), (250, 22), (440, -22), (452, 0), (290, 58), (290, 90), radius=8))
    d.part(STEEL, polygon((270, 96), (460, 60), (470, 84), (300, 124), radius=8))
    d.pin(240, 118, 25, CLOTH)
    d.wire(BRASS, 9, oval(354, 100, 26))


def camera(d):
    d.part(METAL, polygon((210, 84), (240, 18), (256, 8), (424, 8), (440, 18), (470, 84), radius=12))
    d.part(BLACK, box(20, 70, 660, 440, 30))
    d.part(STEEL, polygon((20, 100), (50, 70), (630, 70), (660, 100), (660, 156), (20, 156), radius=18))
    d.part(POLYMER, box(20, 166, 150, 420, 14), TUBE)
    d.pin(340, 280, 146, METAL)
    for radius in (126, 112):
        d.groove(oval(340, 280, radius), width=0.8)
    d.pin(340, 280, 98, DARK)
    d.pin(340, 280, 66, LENS)
    d.part(color(0x24384A), oval(340, 280, 42), PLATE, 0.0)
    d.part(CLOTH, oval(316, 254, 17, 12), FLAT, 0.0)
    d.part(CLOTH, box(490, 92, 600, 136, 7))
    d.groove(way((520, 94), (520, 134)), way((546, 94), (546, 134)), way((572, 94), (572, 134)), strength=0.5)
    d.part(METAL, box(66, 46, 146, 76, 7))
    d.pin(600, 200, 17, RED)


def goggles(lens):
    def draw(d):
        d.wire(POLYMER, 40, way((60, 196), (180, 40, 560, 40, 680, 196)))
        d.part(METAL, polygon((70, 130), (670, 130), (700, 180), (690, 292), (600, 352), (470, 336), (370, 280), (270, 336), (140, 352),
                              (50, 292), (40, 180), radius=46))
        d.groove(way((110, 158), (630, 158)), strength=0.6)
        for x in (220, 520):
            d.pin(x, 236, 106, DARK)
            d.groove(oval(x, 236, 90), width=0.8)
            d.pin(x, 236, 74, lens)
            d.part(CLOTH, oval(x - 26, 206, 19, 12), FLAT, 0.0)
        d.part(DARK, box(340, 96, 400, 200, 12))
        d.pin(370, 148, 15, BRIGHT)

    return draw


def parachute(d):
    d.wire(POLYMER, 26, way((180, 70), (186, 10), (304, 10), (310, 70)))
    d.part(OLIVE, polygon((90, 50), (400, 50), (446, 110), (456, 440), (410, 510), (80, 510), (34, 440), (44, 110), radius=46))
    d.part(MOSS, polygon((92, 240), (398, 240), (404, 440), (380, 466), (110, 466), (86, 440), radius=22))
    d.groove(way((104, 274), (386, 274)))
    for x in (124, 330):
        d.part(DARK, box(x, 54, x + 36, 250, 5))
        d.part(BRASS, box(x - 8, 148, x + 44, 188, 6))
        d.slot(box(x + 4, 158, x + 32, 178, 4))
    d.groove(way((60, 130), (74, 420)), way((430, 130), (416, 420)), strength=0.5)
    d.wire(RED, 16, polygon((196, 330), (294, 330), (282, 400), (208, 400), radius=16))


def gift(d):
    d.part(RED, box(40, 170, 480, 470, 12))
    d.part(RED, box(16, 110, 504, 200, 12))
    d.part(BRASS, box(224, 110, 296, 470, 2), ROUND)
    d.groove(way((42, 212), (478, 212)), strength=0.5)
    for side in (-1, 1):
        d.part(BRASS, cut(curve((260, 112), (260 + side * 40, 10, 260 + side * 190, -30, 260 + side * 196, 50),
                                (260 + side * 190, 110, 260 + side * 90, 112, 260, 112)),
                          curve((260 + side * 50, 92), (260 + side * 80, 36, 260 + side * 150, 14, 260 + side * 156, 52),
                                (260 + side * 150, 86, 260 + side * 100, 90, 260 + side * 50, 92))))
    d.pin(260, 104, 26, BRASS)


# --- From the parts to a picture ----------------------------------------------------------------------------


def pen_on(surface):
    c = cairo.Context(surface)
    c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)  # see cut()
    return c


def trace(c, drawing):
    """The whole weapon in one color."""
    for kind, _, path, extra, _ in drawing.parts:
        c.new_path()
        path(c)
        if kind == "wire":
            c.set_line_width(extra)
            c.stroke()
        elif kind == "part":
            c.fill()


def extents(drawing):
    surface = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    c = pen_on(surface)
    c.rotate(drawing.tilt)
    trace(c, drawing)
    return surface.ink_extents()


def light(c, tone, shade, strokes):
    left, top, right, bottom = c.stroke_extents() if strokes else c.fill_extents()
    if shade is ROUND:
        gradient = cairo.LinearGradient(left, 0, max(right, left + 0.1), 0)
        shade = TUBE
    else:
        gradient = cairo.LinearGradient(0, top, 0, max(bottom, top + 0.1))
    for place, strength in shade:
        gradient.add_color_stop_rgb(place, *(min(part * strength, 1) for part in tone))
    return gradient


def paint(c, drawing, unit):
    """`unit` is one unit of the HUD in the weapon's own units."""
    for kind, tone, path, extra, strength in drawing.parts:
        c.new_path()
        if kind == "paint":
            c.save()
            extra(c)
            c.clip()
            path(c)
            c.set_source_rgba(*tone, strength)
            c.fill()
            c.restore()
            continue
        path(c)
        if kind == "groove":
            c.set_line_width(extra * unit)
            c.set_source_rgba(0.02, 0.03, 0.035, 0.85 * strength)
            c.stroke()
            # The lower lip of an engraved line catches the light.
            c.save()
            c.translate(0.38 * unit, 0.45 * unit)
            path(c)
            c.restore()
            c.set_line_width(extra * 0.7 * unit)
            c.set_source_rgba(0.78, 0.85, 0.87, 0.26 * strength)
            c.stroke()
            continue
        if kind == "wire":
            c.set_line_width(extra + 0.7 * unit)
            c.set_source_rgba(0.02, 0.03, 0.035, 0.9)
            c.stroke_preserve()
            c.set_line_width(extra)
            c.set_source(light(c, tone, TUBE, True))
            c.stroke()
            continue
        c.set_line_width(0.8 * unit)
        c.set_source_rgba(0.02, 0.03, 0.035, 0.9)
        c.stroke_preserve()
        if kind == "slot":
            c.set_source_rgb(*tone)
            c.fill()
            continue
        c.set_source(light(c, tone, extra, False))
        c.fill_preserve()
        # A bright inner edge at the top of the part, a dark one at its bottom.
        c.save()
        c.clip()
        for shift, source in ((0.42, (0.86, 0.92, 0.94, strength)), (-0.42, (0.0, 0.01, 0.02, strength * 0.8))):
            c.save()
            c.translate(0, shift * unit)
            path(c)
            c.restore()
            c.set_line_width(0.85 * unit)
            c.set_source_rgba(*source)
            c.stroke()
        c.restore()


def spread(mask, radius):
    """A mask that is `radius` pixels larger on every side, with round corners."""
    for i in range(round(radius)):
        mask = mask.filter(ImageFilter.MaxFilter(3)) if i % 3 != 2 else Image.fromarray(np.maximum.reduce(
            [np.roll(np.asarray(mask), step, axis) for step in (-1, 0, 1) for axis in (0, 1)]))
    return mask


def channels(surface):
    data = np.ndarray((surface.get_height(), surface.get_stride() // 4, 4), np.uint8, surface.get_data())
    return data[:, : surface.get_width()].astype(np.float32) / 255


def render(draw, length, scale=1.0):
    """One weapon as an RGBA picture, `length` units of the HUD long. `scale` is the number of pixels for a unit."""
    drawing = Drawing()
    draw(drawing)
    x, y, across, down = extents(drawing)
    fit = length / across
    fine = scale * FINE
    width, height = (math.ceil((side * fit + 2 * MARGIN) * scale) for side in (across, down))

    def canvas():
        surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, width * FINE, height * FINE)
        c = pen_on(surface)
        c.scale(fine, fine)
        if drawing.flipped:
            c.translate(width / scale, 0)
            c.scale(-1, 1)
        c.translate(MARGIN, MARGIN)
        c.scale(fit, fit)
        c.translate(-x, -y)
        c.rotate(drawing.tilt)
        return surface, c

    shape, c = canvas()
    c.set_source_rgb(1, 1, 1)
    trace(c, drawing)
    shape = channels(shape)[..., 3]
    picture, c = canvas()
    paint(c, drawing, 1 / fit)
    picture = channels(picture)
    body = np.where(picture[..., 3:4] > 0, picture[..., 2::-1] / np.maximum(picture[..., 3:4], 1e-3), 0)

    # The bright edge of the whole weapon: cool where it looks up, warm where it looks down.
    mask = Image.fromarray((shape * 255).astype(np.uint8))
    inside = 1 - np.asarray(spread(Image.fromarray(((1 - shape) * 255).astype(np.uint8)), 0.62 * fine), np.float32) / 255
    rim = np.clip(shape - inside, 0, 1)
    slope = np.gradient(np.asarray(mask.filter(ImageFilter.GaussianBlur(0.9 * fine)), np.float32) / 255, axis=0)
    upwards = np.clip(slope * fine * 2.2 + 0.5, 0, 1)
    edge = COOL * upwards[..., None] + WARM * (1 - upwards[..., None])
    strength = (rim * (0.34 + 0.40 * upwards))[..., None]
    body = body * (1 - strength) + edge * strength

    # The black outline and a soft shadow.
    line = np.asarray(spread(mask, 0.9 * fine).filter(ImageFilter.GaussianBlur(0.22 * fine)), np.float32) / 255
    shadow = np.asarray(spread(mask, 1.2 * fine).filter(ImageFilter.GaussianBlur(1.1 * fine)), np.float32) / 255
    back = np.maximum(line * 0.94, shadow * 0.42)
    alpha = shape + back * (1 - shape)
    plain = body * shape[..., None]  # black behind it
    result = np.concatenate([plain / np.maximum(alpha, 1e-3)[..., None], alpha[..., None]], axis=2)
    result = Image.fromarray((np.clip(result, 0, 1) * 255).astype(np.uint8), "RGBA")
    # Scaled with the colors multiplied by alpha, so that the edges stay clean.
    return result.convert("RGBa").resize((width, height), Image.LANCZOS).convert("RGBA")


# The numbers are the game's own (eWeaponType); the gifts share one picture. With each is its length on the HUD.
WEAPONS = {
    0: (fist, 62), 1: (knuckles, 64), 2: (golf_club, 138), 3: (nightstick, 118), 4: (knife, 100), 5: (bat, 134),
    6: (shovel, 136), 7: (pool_cue, 156), 8: (katana, 152), 9: (chainsaw, 140), 10: (gift, 50), 14: (flowers, 104),
    15: (cane, 130), 16: (grenade, 38), 17: (tear_gas, 34), 18: (molotov, 20), 22: (pistol, 78), 23: (silenced, 116),
    24: (deagle, 84), 25: (shotgun, 154), 26: (sawnoff, 108), 27: (spas12, 150), 28: (micro_uzi, 84), 29: (mp5, 112),
    30: (ak47, 156), 31: (m4, 154), 32: (tec9, 88), 33: (country_rifle, 160), 34: (sniper_rifle, 168),
    35: (rocket_launcher, 164), 36: (heat_seeker, 158), 37: (flamethrower, 150), 38: (minigun, 142), 39: (satchel, 62),
    40: (detonator, 23), 41: (spray_can, 38), 42: (extinguisher, 46), 43: (camera, 66), 44: (goggles(color(0x5FA35A)), 72),
    45: (goggles(color(0xB0473E)), 72), 46: (parachute, 46),
}


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for number, (draw, length) in WEAPONS.items():
        render(draw, length, SCALE).save(OUTPUT / f"{number}.png", optimize=True)
    print(f"{len(WEAPONS)} weapons in {OUTPUT}")


if __name__ == "__main__":
    main()
