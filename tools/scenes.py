#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""The window's scenes, drawn here and packed for the firmware.

    python3 tools/scenes.py              writes app/data/scenes.h, and every scene on one sheet: app/build/scenes.png

A scene is the picture in the home screen's window: a sky, the cycle's disc, a place, a carpet, a light (a fire or
a lantern) and the clappers. Everything is drawn in sixteen palette slots, so the three intensities (Light, Main,
Full) are three palettes of the same picture: colour is heat. This script is the only place a scene is drawn. The
firmware gets, for each scene, the picture without its actors (packed by rows), and the actors as small sprites:
the light at each intensity, its glow, and a clapper in two poses.

Every tape has its scene:
  Samri: the mountain, tents and a fire. Khaliji: the sea, a dhow, the beach and a lantern.
  Khobeiti: the khabt, the wide low plain between the Hijaz hills and the Red Sea, at night, rain on the way.
  Dosari: a wadi of southern Najd, home of the Dawasir: palms, a mud fort, a long cliff.
  Gulf rumba: a corniche at night in the cassette years.
  Sawt Arabi: the courtyard of an old sea town's house, where the evening's gathering sits.
  Sawt Shami: the Sham itself: a snow-capped mountain, a stone hill town, olive
    terraces, a water wheel. Its clappers wear the Levant's dress.
  Dag Alzeer: the mountains of Al-Baha: Dhi Ain's stone village on its hill of white
    marble, a watchtower banded with quartz, junipers in the mist, and the two zir drums. Its men stand for the ardah, swords raised.
  Adani: Aden's harbour under the crater's mountain, Sira's rock and fort. Its clappers wear Aden's dress.

compose() draws a whole window directly, without the packing. The tests compare the firmware's screen with it
(tools/scene_check.py), so the packing and the firmware's unpacking are checked against the drawing itself.
"""
import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "app" / "data" / "scenes.h"

W, Y0, Y1 = 240, 24, 132                 # the window: every row of the screen from 24 up to 132
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
# the palette's slots
INK, PAPER, CARD_A, CARD_B, ACCENT, AMBER, SKIN, CARPET, SKY_TOP, SKY_MID, SKY_LOW, GLOW, DISC, RIM, FAR, NEAR = range(16)
CLEAR = 255                               # nothing drawn (a sprite's empty pixels)
HEAD_SLOT = FAR                           # in a clapper's sprite: the part whose colour changes from clapper to clapper
HEATS = ("cool", "warm", "hot")           # Light, Main, Full
COMMON = {INK: "#1a1814", PAPER: "#efe9dd", AMBER: "#ffb43a", SKIN: "#c48a5c"}

SCENES = [
    dict(id="samri", tape=0, light="fire", stars=True, glows=(NEAR, FAR),
         fixed={CARD_A: "#2b2f77", CARD_B: "#f0b323", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#0b1030", SKY_MID: "#17225c", SKY_LOW: "#2c4590", GLOW: "#6f93d8",
                        DISC: "#dfe6f5", RIM: "#8a9bd0", FAR: "#1c2757", NEAR: "#101736"},
               "warm": {SKY_TOP: "#16123f", SKY_MID: "#3a1f6b", SKY_LOW: "#8b3277", GLOW: "#f28c3a",
                        DISC: "#f6c443", RIM: "#b5531f", FAR: "#3b2459", NEAR: "#1e1638"},
               "hot": {SKY_TOP: "#3b0f3f", SKY_MID: "#8c1c4f", SKY_LOW: "#e4472b", GLOW: "#ffd447",
                       DISC: "#fff2b0", RIM: "#f07a1e", FAR: "#6b1d3d", NEAR: "#36102e"}}),
    dict(id="khaliji", tape=7, light="lamp", stars=False, glows=(NEAR, FAR, SKIN),
         fixed={CARD_A: "#5a2d82", CARD_B: "#f2793a", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#141a4a", SKY_MID: "#3a3a8a", SKY_LOW: "#7f6fb5", GLOW: "#f0b8a0",
                        DISC: "#fbe3c0", RIM: "#d98a78", FAR: "#56509a", NEAR: "#22265e"},
               "warm": {SKY_TOP: "#2a1a5e", SKY_MID: "#7b2d7f", SKY_LOW: "#e4572b", GLOW: "#ffc247",
                        DISC: "#ffd75a", RIM: "#e4472b", FAR: "#b0456b", NEAR: "#3b1f5c"},
               "hot": {SKY_TOP: "#5a1450", SKY_MID: "#c22a3e", SKY_LOW: "#f5832a", GLOW: "#ffe36a",
                       DISC: "#fff6c8", RIM: "#ff9a2a", FAR: "#d4543c", NEAR: "#5a1a48"}}),
    dict(id="khobeiti", tape=1, light="lamp", stars=True, glows=(NEAR, FAR),
         fixed={CARD_A: "#1b8a8f", CARD_B: "#f2a093", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#06202a", SKY_MID: "#0e3d4a", SKY_LOW: "#1b6f78", GLOW: "#7fd0c8", DISC: "#e8f4ee", RIM: "#8fc0b8", FAR: "#14464f", NEAR: "#0a2a33"},
               "warm": {SKY_TOP: "#0c2a3a", SKY_MID: "#1b5a66", SKY_LOW: "#2f9a98", GLOW: "#f2a093", DISC: "#fbe3c0", RIM: "#f26b5e", FAR: "#1f5d63", NEAR: "#103840"},
               "hot": {SKY_TOP: "#3a2a55", SKY_MID: "#a2466e", SKY_LOW: "#f26b5e", GLOW: "#ffd9a0", DISC: "#fff4d0", RIM: "#ff9a6a", FAR: "#7a3a5a", NEAR: "#3a2040"}}),
    dict(id="dosari", tape=2, light="fire", stars=False, glows=(NEAR, FAR),
         fixed={CARD_A: "#5d5b25", CARD_B: "#d8b46a", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#10140c", SKY_MID: "#2a3018", SKY_LOW: "#5d5b25", GLOW: "#d8b46a", DISC: "#f1e6c0", RIM: "#b9a25a", FAR: "#3a3a1c", NEAR: "#1c1e10"},
               "warm": {SKY_TOP: "#2a1e10", SKY_MID: "#6a4a1c", SKY_LOW: "#b8862c", GLOW: "#f6d27a", DISC: "#fbe9a8", RIM: "#d8862a", FAR: "#5a4420", NEAR: "#2a2010"},
               "hot": {SKY_TOP: "#4a1c10", SKY_MID: "#a8441c", SKY_LOW: "#e88a2a", GLOW: "#ffe08a", DISC: "#fff4c0", RIM: "#ff9a2a", FAR: "#7a3a18", NEAR: "#3a1a0e"}}),
    dict(id="rumba", tape=3, light="lamp", stars=True, glows=(NEAR,),
         fixed={CARD_A: "#d33f8c", CARD_B: "#2cc5c0", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#0a0a2a", SKY_MID: "#1a1a5a", SKY_LOW: "#3a2a8a", GLOW: "#2cc5c0", DISC: "#d8f5f0", RIM: "#2cc5c0", FAR: "#1c2a6a", NEAR: "#101040"},
               "warm": {SKY_TOP: "#1a0a3a", SKY_MID: "#5a1a7a", SKY_LOW: "#d33f8c", GLOW: "#ff9ac0", DISC: "#ffd8e8", RIM: "#d33f8c", FAR: "#3a1a6a", NEAR: "#1a0a3a"},
               "hot": {SKY_TOP: "#3a0a4a", SKY_MID: "#a01a7a", SKY_LOW: "#ff4f8c", GLOW: "#ffd24a", DISC: "#fff0b0", RIM: "#ff7a3a", FAR: "#6a1a6a", NEAR: "#2a0a3a"}}),
    dict(id="sawt_arabi", tape=4, light="fire", stars=True, glows=(NEAR,),
         fixed={CARD_A: "#1c3568", CARD_B: "#d9a62a", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#050818", SKY_MID: "#0b1030", SKY_LOW: "#1c3568", GLOW: "#5a78b8", DISC: "#e6ecf8", RIM: "#8fa3d0", FAR: "#16264f", NEAR: "#0a1230"},
               "warm": {SKY_TOP: "#0b0e2a", SKY_MID: "#1c2a5e", SKY_LOW: "#5a4a7a", GLOW: "#d9a62a", DISC: "#f7dc8a", RIM: "#c8862a", FAR: "#2a3466", NEAR: "#121a3c"},
               "hot": {SKY_TOP: "#2a1238", SKY_MID: "#6a2a52", SKY_LOW: "#c8662a", GLOW: "#ffd76a", DISC: "#fff2b8", RIM: "#f0902a", FAR: "#5a2a4a", NEAR: "#2a1230"}}),
    dict(id="sawt_shami", tape=5, light="lamp", stars=False, glows=(NEAR,), dress="shami",
         fixed={CARD_A: "#3f8fc8", CARD_B: "#e8c76a", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#10204a", SKY_MID: "#2a4a8a", SKY_LOW: "#3f8fc8", GLOW: "#bfe0f0", DISC: "#f4f8ff", RIM: "#a8cbe8", FAR: "#2a5a94", NEAR: "#16305e"},
               "warm": {SKY_TOP: "#1a2a5e", SKY_MID: "#4a6aa8", SKY_LOW: "#8fb0d8", GLOW: "#e8c76a", DISC: "#fbe8a8", RIM: "#e0a84a", FAR: "#3a5a8a", NEAR: "#1c3058"},
               "hot": {SKY_TOP: "#3a2a5e", SKY_MID: "#a85a7a", SKY_LOW: "#f0a05a", GLOW: "#ffe48a", DISC: "#fff6c8", RIM: "#ff9a4a", FAR: "#7a4a6a", NEAR: "#2e2448"}}),
    dict(id="adani", tape=6, light="fire", stars=False, glows=(NEAR, SKIN), dress="adani",
         fixed={CARD_A: "#a8452e", CARD_B: "#6fc7a8", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#0e1a2a", SKY_MID: "#1b3a4a", SKY_LOW: "#2e8b6e", GLOW: "#6fc7a8", DISC: "#e8f6ee", RIM: "#8fd0b8", FAR: "#2a3a48", NEAR: "#14222e"},
               "warm": {SKY_TOP: "#1b2a3a", SKY_MID: "#5a3a4a", SKY_LOW: "#a8452e", GLOW: "#f2b46a", DISC: "#fbe2a0", RIM: "#d8662a", FAR: "#6a3428", NEAR: "#2e1a1e"},
               "hot": {SKY_TOP: "#3a1a2a", SKY_MID: "#8a2a2a", SKY_LOW: "#e4572b", GLOW: "#ffd76a", DISC: "#fff2b8", RIM: "#ff8a2a", FAR: "#8a2e22", NEAR: "#3a1418"}}),
    dict(id="dag_alzeer", tape=8, light="fire", stars=False, glows=(NEAR,), dress="ardah",
         fixed={CARD_A: "#2f5a3c", CARD_B: "#b9cfa6", ACCENT: "#e4472b", CARPET: "#8c2218"},
         heat={"cool": {SKY_TOP: "#101c2c", SKY_MID: "#2a4452", SKY_LOW: "#5f7f86", GLOW: "#b8ccc6", DISC: "#eef3ea", RIM: "#a9c2b4", FAR: "#3a5560", NEAR: "#1a2a2c"},
               "warm": {SKY_TOP: "#1a2440", SKY_MID: "#5a4a6a", SKY_LOW: "#c07a5a", GLOW: "#f0c490", DISC: "#fbe6b4", RIM: "#d98a4a", FAR: "#5a4a5c", NEAR: "#241f2c"},
               "hot": {SKY_TOP: "#3a1a3a", SKY_MID: "#8a2f42", SKY_LOW: "#e0633a", GLOW: "#ffd27a", DISC: "#fff2bc", RIM: "#ff8f34", FAR: "#743244", NEAR: "#331a2a"}}),
]

STARS = [(14, 31), (37, 47), (58, 34), (22, 66), (48, 74), (181, 33), (203, 50), (226, 38), (212, 70), (232, 60), (170, 78)]
LIGHT_X, LIGHT_BASE = 118, 123            # where the fire or the lantern stands
SEAT_BASE = 123
SEATS_L, SEATS_R = [60, 42, 24, 6], [164, 182, 200, 218]       # the clappers' places, nearest the light first
# KNOB3's five steps: nobody, one clapper, a row, two rows, two rows with doubles
SEATED = [(0, 0), (1, 0), (4, 0), (4, 4), (4, 4)]
PHASES = 4                                # the fire's flicker

# How the clappers are dressed: a seated figure facing right, 16 x 20, and what its letters are painted with. H is
# the one part that changes from clapper to clapper, in the colours of "turn". A scene names its dress; Gulf is the
# default. The arms (ARMS) are a white sleeve and a hand in every dress.
DRESS = {
    # the Gulf: a head cloth under its black cord, and a white thobe. The cloths are white and red, turn about
    "gulf": dict(turn=[PAPER, ACCENT, PAPER, ACCENT], paint={"A": INK, "S": SKIN, "T": PAPER}, fig=[
        ".....HHHH.......", "....HHHHHH......", "....AAAAAAA.....", "....HHHSSSS.....", "....HHHSSSS.....",
        "...HHHHHSSS.....", "...HHHHHTT......", "...HHHTTTTT.....", "..HHTTTTTTT.....", "..HTTTTTTTT.....",
        "..TTTTTTTTT.....", "..TTTTTTTTT.....", "..TTTTTTTTTT....", ".TTTTTTTTTTT....", ".TTTTTTTTTTTT...",
        "TTTTTTTTTTTTTT..", "TTTTTTTTTTTTTTT.", "TTTTTTTTTTTTTTT.", "TTTTTTTTTTTTTTT.", ".TTTTTTTTTTTTT.."]),
    # Aden: a wound head cloth with no cord, a shirt, and the futa, the wrapped skirt with its woven bands
    "adani": dict(turn=[PAPER, CARD_B, PAPER, CARD_B], paint={"I": INK, "S": SKIN, "T": PAPER, "F": CARD_B, "G": CARD_A}, fig=[
        "......HHHH......", ".....HHHHHH.....", "....HHHHHHH.....", "....HHSSSSS.....", ".....ISSSSS.....",
        "......SSSSS.....", "......TSST......", "....TTTTTTT.....", "...TTTTTTTT.....", "..TTTTTTTTT.....",
        "..TTTTTTTTT.....", "..TTTTTTTTT.....", "..FFFFFFFFFF....", ".FFGFFFGFFFG....", ".FFGFFFGFFFGF...",
        "GGGGGGGGGGGGGG..", "FFFGFFFGFFFGFFF.", "FFFGFFFGFFFGFFF.", "GGGGGGGGGGGGGGG.", ".FFGFFFGFFFGFF.."]),
    # the Levant: a red tarboush with its tassel, a waistcoat over a white shirt, a sash, and the baggy sherwal.
    # The waistcoats are black and dark red, turn about
    "shami": dict(turn=[INK, CARPET, INK, CARPET], paint={"R": ACCENT, "I": INK, "S": SKIN, "T": PAPER, "B": CARD_B, "W": CARD_A}, fig=[
        "......RRRRR.....", ".....IRRRRR.....", ".....IRRRRR.....", "......ISSSS.....", "......ISSSS.....",
        ".......SSSS.....", "......TTTT......", "....TTHHHHT.....", "...TTHHHHHT.....", "..TTTHHHHHT.....",
        "..TTTHHHHHT.....", "..TTHHHHHHT.....", "..BBBBBBBBBB....", ".WWWWWWWWWWW....", ".WWWWWWWWWWWW...",
        "WWWWWWWWWWWWWW..", "WWWWWWWWWWWWWWW.", "WWWWWWWWWWWWWWW.", "WWWWWWWWWWWWWWW.", ".WWWWWWWWWWWWW.."]),
    # Al-Baha's ardah: the men stand, in a white thobe, a white head cloth
    # under its black cord, a black strap over the shoulder and a brown leather belt, a curved sword raised. Drawn by ardah()
    "ardah": dict(turn=[PAPER, PAPER, PAPER, PAPER], paint={"I": INK, "S": SKIN, "T": PAPER, "L": CARPET, "B": CARD_B, "Y": AMBER}, fig=None),
}
ARMS = {
    "clap": [(9, 10, "T"), (9, 11, "T"), (10, 10, "T"), (10, 11, "T"), (9, 12, "S"), (10, 12, "S"), (9, 13, "S"),
             (10, 13, "S"), (8, 13, "S")],
    "open": [(8, 10, "T"), (7, 11, "T"), (6, 12, "S"), (5, 12, "S"), (5, 13, "S"),
             (11, 10, "T"), (12, 11, "T"), (13, 12, "S"), (13, 13, "S"), (14, 12, "S")],
}
LAMP = [
    "....BBB....", "...B...B...", "...B...B...", "..IIIIIII..", "...IIIII...", "..IGGGGGI..", ".IGGCCCGGI.",
    ".IGGCCCGGI.", ".IGGCCCGGI.", ".IGGCCCGGI.", "..IGGGGGI..", "...IIIII...", "..BBBBBBB..", ".BBBBBBBBB.",
    ".IIIIIIIII.",
]
DALLAH = [
    ".....B.....", "....BBB....", "...BBBBB...", "....BBB....", "BB..BBB....", ".BBBBBBB.B.", "..BBBBBB..B",
    "...BBBB...B", "..BBBBBB.B.", ".BBBBBBBB..", ".BBBBBBBB..", "..BBBBBB...", ".BBBBBBBB..",
]
def ardah(pose):
    """one man of the ardah, facing right, 16 x 46: on the stroke ("clap") his sword stands and his knee is up, between
    strokes ("open") the sword leans forward and both feet are down. An ink line round him keeps white off white"""
    g = [["."] * 16 for _ in range(46)]
    up = pose == "clap"

    def box(x0, y0, x1, y1, c):
        for y in range(y0, y1):
            for x in range(x0, x1):
                g[y][x] = c
    d = 0 if up else 1                                     # he rises on the stroke
    box(4, 14 + d, 8, 15 + d, "H")                         # the head cloth, its cord, the face, the cloth down his back
    box(3, 15 + d, 9, 16 + d, "H")
    box(3, 16 + d, 9, 17 + d, "I")
    box(2, 17 + d, 5, 24 + d, "H")
    box(5, 17 + d, 9, 21 + d, "S")
    g[18 + d][7] = "I"                                     # his eye
    box(5, 21 + d, 8, 22 + d, "S")
    box(3, 22 + d, 10, 31, "T")                            # the thobe
    box(1, 20 + d, 4, 27 + d, "H")
    for i in range(8):                                     # the strap, from the shoulder to the belt
        g[min(30, 22 + d + i)][8 - i // 2] = "I"
    box(2, 30, 11, 32, "L")                                # the belt, and the sheath that hangs from it
    g[30][8] = "Y"
    for x, y in ((11, 31), (12, 32), (12, 33)):
        g[y][x] = "L"
    if up:
        box(3, 32, 8, 43, "T")
        box(8, 32, 11, 34, "T")
        box(8, 34, 12, 37, "T")                            # the raised knee
        box(9, 37, 12, 40, "T")
        box(9, 40, 13, 41, "I")
        box(3, 43, 8, 45, "I")
        hy = 20
    else:
        box(2, 32, 10, 43, "T")
        box(10, 38, 11, 43, "T")
        box(2, 43, 5, 45, "I")
        box(7, 43, 11, 45, "I")
        hy = 24
    for x, y in ((10, 25), (10, 24), (11, 23), (11, 22)) if up else ((10, 27), (10, 26), (11, 26)):       # the sleeve
        g[y][x] = "T"
    g[hy][11] = g[hy][12] = g[hy + 1][11] = g[hy + 1][12] = "S"
    g[hy - 1][11] = g[hy - 1][12] = g[hy - 1][13] = "Y"    # the hilt; the blade bows forward, and comes to a point
    for i in range(17):
        x = 12 + (3 < i < 14)
        g[hy - 2 - i][x] = "T"
        if 2 < i < 11:
            g[hy - 2 - i][x - 1] = "T"
    edge = [(x, y) for y in range(46) for x in range(16) if g[y][x] == "." and any(
        0 <= x + dx < 16 and 0 <= y + dy < 46 and g[y + dy][x + dx] != "." for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
    for x, y in edge:
        g[y][x] = "I"
    return ["".join(r) for r in g]


HULL = ["IIII........................IIIII", ".IIIIIIIIIIIIIIIIIIIIIIIIIIIIIII.", "..IIIIIIIIIIIIIIIIIIIIIIIIIIII...",
        "...IIIIIIIIIIIIIIIIIIIIIIIII.....", "....IIIIIIIIIIIIIIIIIIIIII......."]


class Buf:
    """The screen as palette slots, in screen coordinates. Only the window's rows are kept."""

    def __init__(self, fill=CLEAR):
        self.ix = [[fill] * W for _ in range(240)]

    def px(self, x, y, c):
        if 0 <= x < W and 0 <= y < 240:
            self.ix[y][x] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(240, y1)):
            for x in range(max(0, x0), min(W, x1)):
                self.ix[y][x] = c

    def disc(self, cx, cy, r, c):
        for y in range(cy - r, cy + r + 1):
            for x in range(cx - r, cx + r + 1):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r * 0.6:
                    self.px(x, y, c)

    def grad(self, y0, y1, stops):
        """a vertical gradient through the stops [(t, slot), ...], dithered with the 4 x 4 ordered pattern"""
        for y in range(y0, y1):
            t = (y - y0) / max(1, (y1 - y0 - 1))
            for k in range(len(stops) - 1):
                if stops[k][0] <= t <= stops[k + 1][0]:
                    f = (t - stops[k][0]) / max(1e-6, stops[k + 1][0] - stops[k][0])
                    a, b = stops[k][1], stops[k + 1][1]
                    break
            for x in range(W):
                self.ix[y][x] = b if f > BAYER[y % 4][x % 4] / 16.0 + 1 / 32 else a

    def sprite(self, x, y, rows, cmap, flip=False):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row[::-1] if flip else row):
                if ch in cmap:
                    self.px(x + i, y + j, cmap[ch])

    # ---- the picture's parts -------------------------------------------------
    def sky(self):
        self.grad(24, 101, [(0, SKY_TOP), (0.42, SKY_MID), (0.82, SKY_LOW), (1.0, GLOW)])

    def dial(self, cx, cy):
        """the cycle's disc at rest: its dotted ring, its rim, and three slits of sky through its lower half.
        The beats and the claps are marked on it by the rhythm engine, when there is one."""
        under = [row[:] for row in self.ix]
        r = 26
        for i in range(0, 96, 2):
            ang = 2 * math.pi * i / 96
            self.px(round(cx + 32 * math.cos(ang)), round(cy + 32 * math.sin(ang)), SKY_LOW)
        self.disc(cx, cy, r, RIM)
        self.disc(cx, cy, r - 3, DISC)
        for ya, yb in ((cy + 7, cy + 8), (cy + 12, cy + 14), (cy + 18, cy + 21)):
            for y in range(ya, yb):
                for x in range(cx - r, cx + r + 1):
                    if (x - cx) ** 2 + (y - cy) ** 2 <= (r - 3) ** 2 + (r - 3) * 0.6:
                        self.ix[y][x] = under[y][x]

    def land_samri(self):
        """a flat-topped ridge in layers, dunes before it, a tent line on the left and a small tent far right"""
        ridge = [(0, 93), (14, 93), (26, 81), (58, 81), (68, 88), (92, 88), (104, 75), (112, 75), (118, 72), (150, 72),
                 (158, 79), (170, 79), (178, 86), (196, 86), (206, 78), (228, 78), (236, 84), (240, 84)]

        def height(x):
            for (xa, ya), (xb, yb) in zip(ridge, ridge[1:]):
                if xa <= x <= xb:
                    return round(ya + (yb - ya) * (x - xa) / max(1, xb - xa))
            return 93
        for x in range(W):
            top = height(x)
            self.rect(x, top, x + 1, 132, FAR)
            for band in (5, 11):                       # strata: thin broken lines below each crest
                if (x + band) % 3 and top + band < 100:
                    self.px(x, top + band, NEAR)
            near = 106 - round(2 * math.sin(x / 47.0 + 2.1) + 1.5 * math.sin(x / 19.0))
            self.rect(x, near, x + 1, 132, NEAR)
        base = 100
        pts = [(8, base), (16, 91), (28, 94), (40, 89), (52, 94), (62, 91), (70, base)]
        for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
            for x in range(xa, xb + 1):
                yt = round(ya + (yb - ya) * (x - xa) / max(1, xb - xa))
                self.rect(x, yt, x + 1, base + 2, INK)
        self.rect(14, 96, 66, 97, ACCENT)
        self.rect(14, 98, 66, 99, PAPER)
        for i in range(6):
            self.px(8 - i, base - 1 + i // 2, INK)
            self.px(70 + i, base - 1 + i // 2, INK)
        for i in range(9):
            self.rect(196 + i, 96 - min(i, 8 - i), 197 + i, 99, INK)

    def land_khaliji(self):
        """the sea with the disc's light on it, a dhow, and the beach"""
        self.rect(0, 101, W, 119, NEAR)
        for y in range(101, 109):                      # the water nearest the horizon, lighter
            f = (y - 101) / 7
            for x in range(W):
                self.ix[y][x] = NEAR if f > BAYER[y % 4][x % 4] / 16.0 + 1 / 32 else FAR
        for j, y in enumerate(range(102, 117, 2)):
            w = 24 - j * 2
            for x in range(120 - w, 120 + w):
                if (x * 3 + j * 5) % 7 < 3:
                    self.px(x, y, GLOW if j < 3 else DISC)
        hx, hy = 24, 99
        self.sprite(hx, hy, HULL, {"I": INK})
        for mx, top, sail_w in ((hx + 13, 64, 13), (hx + 24, 72, 9)):
            hgt = hy - top
            for j in range(hgt):
                wj = 1 + (sail_w * j) // hgt
                self.rect(mx - wj, top + j, mx, top + j + 1, PAPER)
            self.rect(mx, top - 2, mx + 1, hy + 1, INK)
        for x in range(W):
            shore = 111 + round(1.6 * math.sin(x / 21.0) + 1.2 * math.sin(x / 9.0 + 1.0))
            self.rect(x, shore, x + 1, 119, SKIN)
            if (x // 2) % 3:
                self.px(x, shore - 1, PAPER)          # foam
            if (x * 7 + shore) % 11 == 0:
                self.px(x, shore + 3, CARPET)         # a few pebbles
        self.rect(0, 118, W, 119, INK)

    def carpet(self):
        y = 119
        self.rect(0, y, W, y + 1, INK)
        self.rect(0, y + 1, W, y + 2, ACCENT)
        for x in range(0, W, 4):
            self.rect(x, y + 2, x + 2, y + 3, CARD_B)
            self.rect(x + 2, y + 2, x + 4, y + 3, INK)
        self.rect(0, y + 3, W, y + 4, ACCENT)
        self.rect(0, y + 4, W, y + 9, CARPET)
        for x in range(3, W, 10):
            for j, half in enumerate((0, 1, 2, 1, 0)):
                self.rect(x + 2 - half, y + 4 + j, x + 3 + half, y + 5 + j, CARD_B if (x // 10) % 2 else ACCENT)
            self.px(x + 2, y + 6, INK)
            self.px(x + 7, y + 6, INK)
        self.rect(0, y + 9, W, y + 10, ACCENT)
        for x in range(2, W, 4):
            self.rect(x, y + 10, x + 2, y + 11, CARD_B)
            self.rect(x + 2, y + 10, x + 4, y + 11, INK)
        self.rect(0, y + 11, W, y + 12, ACCENT)
        self.rect(0, y + 12, W, y + 13, INK)

    # ---- the actors ----------------------------------------------------------
    def fire(self, cx, base, level, phase):
        """embers (0), a flame (1), a blaze (2), with the coffee pot beside it"""
        self.rect(cx - 6, base - 2, cx + 7, base, INK)
        self.rect(cx - 5, base - 3, cx + 6, base - 2, INK)
        for i, x in enumerate(range(cx - 5, cx + 6, 2)):
            self.px(x, base - 2, ACCENT if i % 2 else AMBER)
        h = (0, 10, 16)[level] + (phase % 2 if level else 0)
        if h:
            for j in range(h):                         # j = 0 at the tip
                t = (j + 1) / h
                sway = round(1.5 * math.sin(j * 0.9 + phase * 2.1)) if j < h - 3 else 0
                for half, col in ((round(5 * t ** 0.7), ACCENT), (round(3.4 * t ** 1.1), AMBER), (round(1.6 * t ** 1.8), PAPER)):
                    if half > 0 or col == ACCENT:
                        self.rect(cx + sway - half, base - 3 - h + j, cx + sway + half + 1, base - 2 - h + j, col)
            if level == 2:
                for dx, dy in ((-7, -19), (6, -22), (-3, -25), (9, -15)):
                    self.px(cx + dx, base + dy, AMBER)
        else:
            self.rect(cx - 2, base - 4, cx + 3, base - 3, ACCENT)
            self.px(cx, base - 5, AMBER)
        self.sprite(cx + 10, base - 13, DALLAH, {"B": CARD_B})

    def lamp(self, cx, base, level, phase):
        """the lantern: low (0), lit (1), blazing (2), with the coffee pot beside it"""
        glass, core = (CARPET, AMBER, PAPER)[level], (AMBER, PAPER, PAPER)[level]
        self.sprite(cx - 5, base - 15, LAMP, {"B": CARD_B, "I": INK, "G": glass, "C": core})
        if level == 2:
            for dx, dy in ((-9, -9), (9, -9), (-8, -15), (8, -15), (0, -19)):
                self.px(cx + dx, base + dy, PAPER)
        self.sprite(cx + 10, base - 13, DALLAH, {"B": CARD_B})

    def clapper(self, x, base, facing_right, pose, head, dress="gulf"):
        fig = DRESS[dress]["fig"] or ardah(pose)
        cmap = {"H": head, "S": SKIN, "T": PAPER, **DRESS[dress]["paint"]}
        y = base - len(fig)
        self.sprite(x, y, fig, cmap, flip=not facing_right)
        if not DRESS[dress]["fig"]:                        # who holds a sword does not clap
            return
        for dy, dx, ch in ARMS[pose]:
            self.px(x + dx if facing_right else x + 15 - dx, y + dy, cmap[ch])
        self.rect(x + 1, base, x + 15, base + 1, INK)             # the shade under the figure
        if pose == "clap":                             # the spark where the hands meet
            sx, sy = (x + 16 if facing_right else x - 1), y + 8
            for d in (-2, -1, 0, 1, 2):
                self.px(sx + d, sy, AMBER)
                self.px(sx, sy + d, AMBER)
            self.px(sx, sy, PAPER)


# ---- the other places ---------------------------------------------------------------
B = Buf


def under(self, pts, bottom, c):
    """fill from a line through pts down to bottom"""
    for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
        for x in range(xa, xb + (1 if xb == pts[-1][0] else 0)):
            y = round(ya + (yb - ya) * (x - xa) / max(1, xb - xa))
            self.rect(x, y, x + 1, bottom, c)


def blend(self, y0, y1, a, b):
    """rows y0..y1 dithered from slot a to slot b"""
    for y in range(y0, y1):
        f = (y - y0 + 0.5) / (y1 - y0)
        for x in range(W):
            self.ix[y][x] = b if f > BAYER[y % 4][x % 4] / 16.0 + 1 / 32 else a


FRONDS = [[(1, -1), (2, -2), (3, -3), (4, -3), (5, -3), (6, -2), (7, -1), (8, 1)],
          [(1, -2), (2, -4), (3, -5), (4, -6), (5, -6), (6, -5)],
          [(1, 0), (2, 0), (3, 1), (4, 2), (5, 4), (6, 6)],
          [(0, -1), (0, -3), (1, -5), (1, -7)]]


def palm(self, x, base, h, c=INK, lean=0, dates=False):
    for j in range(h):
        xx = x + round(lean * j / h)
        self.rect(xx, base - j - 1, xx + 2, base - j, c)
    tx, ty = x + lean, base - h
    for f in FRONDS:
        for dx, dy in f:
            self.px(tx + 1 + dx, ty + dy, c)
            self.px(tx - dx, ty + dy, c)
            self.px(tx + 1 + dx, ty + dy + 1, c)
            self.px(tx - dx, ty + dy + 1, c)
    self.rect(tx - 1, ty - 1, tx + 3, ty + 1, c)
    if dates:
        for dx, dy in ((-1, 2), (2, 2), (0, 3)):
            self.px(tx + dx, ty + dy, ACCENT)


def acacia(self, x, base, h, w, c=INK):
    self.rect(x, base - h, x + 2, base, c)
    self.px(x - 1, base - h + 2, c)
    self.px(x + 2, base - h + 3, c)
    for j, f in enumerate((0.5, 0.85, 1.0, 0.9, 0.55)):
        half = round(w * f / 2)
        self.rect(x + 1 - half, base - h - 4 + j, x + 1 + half, base - h - 3 + j, c)


def sparkle(self, cx, y0, y1, c1, c2):
    for j, y in enumerate(range(y0, y1, 2)):
        w = 22 - j * 3
        for x in range(cx - w, cx + w):
            if (x * 3 + j * 5) % 7 < 3:
                self.px(x, y, c1 if j < 2 else c2)


for f in (under, blend, palm, acacia, sparkle):
    setattr(B, f.__name__, f)

LYRE = ["IBBBBBBBBBBBI", ".B.P.P.P.P.B.", ".B.P.P.P.P.B.", ".B.P.P.P.P.B.", "..B.P.P.P.B..", "..B.P.P.P.B..", "..B..PPP..B..", "...B.PPP.B...",
        "...BBBBBBB...", "..BBBBBBBBB..", "..BBBIIIBBB..", "..BBBBBBBBB..", "...BBBBBBB..."]
MIRWAS = ["PPPPP", "BABAB", "BBBBB", "BABAB", "PPPPP"]


def land_khobeiti(self):
    """the khabt: the wide low plain between the Hijaz hills and the Red Sea, at night, rain on the way"""
    self.under([(0, 93), (16, 87), (28, 91), (44, 83), (58, 90), (76, 86), (96, 94), (124, 92), (150, 95), (170, 88),
                (186, 92), (204, 84), (222, 90), (240, 87)], 101, FAR)
    for x in range(0, W, 3):                               # a line of sea light under the hills
        self.px(x, 100, GLOW)
    self.rect(0, 101, W, 119, NEAR)
    self.blend(101, 105, FAR, NEAR)
    for x in range(W):                                     # the wadi's pale bed, winding
        y = 111 + round(2.2 * math.sin(x / 26.0 + 0.6))
        if (x // 3) % 4:
            self.px(x, y, SKIN)
        if (x // 5) % 3 == 0:
            self.px(x, y + 4, FAR)
    for cx, cy, r in ((196, 37, 7), (208, 34, 9), (221, 38, 7), (231, 41, 5)):     # the cloud
        self.disc(cx, cy, r, FAR)
    self.rect(190, 40, 237, 45, FAR)
    for k in range(9):                                     # its rain, slanting
        for i in range(0, 34, 3):
            self.px(194 + k * 5 - i // 2, 47 + i, GLOW)
    self.acacia(28, 105, 12, 26)
    self.acacia(74, 104, 8, 16)
    self.acacia(204, 105, 13, 28)
    self.acacia(232, 104, 7, 14)
    self.sprite(143, 105, LYRE, {"B": CARD_B, "P": PAPER, "I": INK})  # a simsimiyya left on the sand


def land_dosari(self):
    """a wadi of southern Najd: palms, a mud fort with white-edged battlements, a long cliff behind"""
    self.under([(0, 88), (38, 88), (46, 81), (118, 81), (126, 87), (166, 87), (174, 93), (240, 93)], 101, FAR)
    for x in range(W):
        if x % 3:
            self.px(x, 96 if x > 170 else (90 if 44 < x < 122 else 93), NEAR)
    self.rect(0, 101, W, 119, NEAR)
    self.blend(101, 104, FAR, NEAR)
    for x0, top, x1 in ((166, 74, 181), (181, 83, 221), (221, 77, 236)):          # the fort: two towers and a wall
        self.rect(x0, top, x1, 105, SKIN)
        for x in range(x0, x1, 4):                         # stepped battlements, limed white
            self.rect(x, top - 3, x + 2, top, SKIN)
            self.px(x, top - 4, PAPER)
            self.px(x + 1, top - 4, PAPER)
        for x in range(x0, x1, 2):
            self.px(x, top + 2, PAPER)
    for x, y in ((172, 82), (227, 85), (190, 90), (210, 90)):                    # triangular vents
        self.px(x, y, INK)
        self.rect(x - 1, y + 1, x + 2, y + 2, INK)
    self.rect(198, 94, 205, 105, INK)
    self.rect(199, 95, 204, 105, CARD_B)
    self.px(201, 100, INK)
    for x, h, lean in ((12, 30, 1), (28, 24, -2), (46, 33, 2), (64, 22, -1), (84, 27, 2), (148, 19, -2)):
        self.palm(x, 106, h, INK, lean, dates=True)
    for x in range(0, W, 2):                               # the irrigated strip under the palms
        if x < 100 and (x // 2) % 3:
            self.px(x, 108, FAR)


def land_rumba(self):
    """a Gulf corniche at night in the 1980s: the bay, the town's lit windows, a striped water tower, a lamp-lit promenade"""
    self.rect(0, 97, W, 104, FAR)
    self.sparkle(120, 98, 104, GLOW, DISC)
    for i, (x, top, w) in enumerate(((2, 80, 14), (18, 71, 11), (31, 84, 16), (49, 76, 10), (61, 66, 13), (76, 85, 14),
                                     (150, 86, 12), (160, 74, 11), (172, 83, 12), (212, 78, 12), (225, 68, 13))):
        self.rect(x, top, x + w, 97, NEAR)
        for yy in range(top + 2, 96, 3):
            for xx in range(x + 2, x + w - 1, 3):
                if (xx * 7 + yy * 13 + i * 5) % 5 < 2:
                    self.px(xx, yy, AMBER if (xx + yy) % 3 else PAPER)
    self.px(67, 64, ACCENT)                                # a mast light on the tallest
    self.rect(196, 72, 200, 97, PAPER)                     # the water tower: a striped mushroom
    for j, wd in enumerate((8, 16, 22, 24, 24, 20, 12, 6)):
        for x in range(198 - wd // 2, 198 + wd // 2):
            self.px(x, 62 + j, CARD_B if (x // 2) % 2 else PAPER)
    self.rect(0, 104, W, 105, PAPER)                       # the sea wall's rail
    for x in range(3, W, 8):
        self.rect(x, 102, x + 1, 104, PAPER)
    self.rect(0, 105, W, 108, INK)                         # the road
    for x in range(4, W, 12):
        self.rect(x, 106, x + 5, 107, AMBER)
    self.rect(0, 108, W, 119, NEAR)                        # the lawn where families sit
    car = ["...AAAAAAAAAA.......", "..APPPPAPPPPAA......", ".AAAAAAAAAAAAAAAAAA.", "RAAAAAAAAAAAAAAAAAAY", "AAAAAAAAAAAAAAAAAAAA",
           ".AIIAAAAAAAAAAAIIA..", "..II..........II...."]
    self.sprite(78, 99, car, {"A": CARD_A, "P": PAPER, "I": INK, "R": ACCENT, "Y": AMBER})
    for x in (52, 152, 236):                               # street lamps
        self.rect(x, 82, x + 1, 108, INK)
        self.rect(x - 4, 82, x + 1, 83, INK)
        self.rect(x - 5, 83, x - 2, 85, AMBER)
        self.px(x - 4, 85, PAPER)
    self.palm(14, 109, 30, INK, 1)
    self.palm(184, 109, 24, INK, -1)


def arch(self, x, apex, w, bottom, c):
    for j, f in enumerate((0.15, 0.4, 0.6, 0.78, 0.9, 1.0)):
        half = max(1, round(w * f / 2))
        self.rect(x - half, apex + j, x + half, apex + j + 1, c)
    self.rect(x - w // 2, apex + 6, x + w // 2, bottom, c)


B.arch = arch


def windtower(self, x, top, w, base, body, slot):
    self.rect(x, top, x + w, base, body)
    self.rect(x - 1, top, x + w + 1, top + 1, PAPER)
    self.rect(x - 1, top + 1, x + w + 1, top + 2, body)
    for sx in range(x + 2, x + w - 1, 4):
        self.rect(sx, top + 4, sx + 2, top + 16, slot)
    for yy in (top + 6, top + 12):                         # the poles that stick out of it
        self.px(x - 1, yy, INK)
        self.px(x - 2, yy, INK)
        self.px(x + w, yy, INK)
        self.px(x + w + 1, yy, INK)


B.windtower = windtower


def land_sawt_arabi(self):
    """the courtyard of an old sea town's house, where a samra sits: a wind tower, an arcade, a carved door"""
    self.windtower(16, 58, 22, 86, FAR, NEAR)
    self.rect(0, 84, W, 105, FAR)
    for x in range(0, W, 6):                               # the roof's edge
        self.rect(x, 82, x + 3, 84, FAR)
    self.rect(0, 86, W, 87, PAPER)
    for cx in (86, 114, 142, 170, 198, 226):               # the arcade
        self.arch(cx, 90, 20, 105, NEAR)
        self.rect(cx - 14, 96, cx - 12, 105, PAPER)
        if cx < 226:
            self.px(cx, 93, AMBER)                         # a small lamp hung in each arch
            self.px(cx, 94, AMBER)
    self.rect(46, 89, 64, 105, INK)                        # the door, studded
    self.rect(48, 91, 62, 105, CARD_B)
    self.rect(54, 91, 56, 105, INK)
    for yy in range(93, 104, 3):
        for xx in (50, 52, 58, 60):
            self.px(xx, yy, INK)
    self.palm(6, 86, 20, INK, 1)
    self.rect(0, 105, W, 119, NEAR)
    for y in range(107, 119, 4):                           # the yard's paving
        for x in range((y // 4) % 2 * 6, W, 12):
            self.px(x, y, FAR)
            self.px(x + 1, y, FAR)
    self.sprite(146, 113, MIRWAS, {"P": PAPER, "B": CARD_B, "A": ACCENT})          # two mirwas drums, set down
    self.sprite(153, 112, MIRWAS, {"P": PAPER, "B": CARD_B, "A": ACCENT})


def dhow_at_anchor(self, x, y, mast):
    self.sprite(x, y, ["II........III", ".IIIIIIIIIII.", "..IIIIIIII..."], {"I": INK})
    self.rect(x + 6, y - mast, x + 7, y + 1, INK)
    for i in range(mast - 2):                              # the long yard, lowered aslant
        self.px(x + 1 + i, y - 2 - (i * 2) // 3, INK)


B.dhow_at_anchor = dhow_at_anchor


def cypress(self, x, base, h, c=INK):
    for j in range(h):                                     # a tall dark spindle
        half = 0 if j < 2 else (1 if j < h * 0.35 or j > h - 3 else 2)
        self.rect(x - half, base - h + j, x + half + 1, base - h + j + 1, c)
    self.rect(x, base, x + 1, base + 2, c)


B.cypress = cypress


def stone_house(self, x, top, w, h, wall, lit):
    self.rect(x, top, x + w, top + h, wall)
    for j in range(3):                                     # a red tiled roof
        self.rect(x - 1 + j * 2, top - 1 - j, x + w + 1 - j * 2, top - j, ACCENT)
    for wx in range(x + 2, x + w - 2, 5):                  # arched windows
        self.px(wx + 1, top + 2, INK)
        self.rect(wx, top + 3, wx + 3, top + 6, AMBER if lit and (wx + top) % 2 else INK)


B.stone_house = stone_house


def land_sawt_shami(self):
    """the land the rhythm is named for, the Sham: a snow-capped mountain, a stone hill town with red tiled roofs
    and cypresses, olive terraces, and a water wheel on the river"""
    ridge = [(0, 82), (28, 76), (60, 80), (96, 73), (130, 77), (160, 68), (184, 58), (200, 54), (214, 59), (228, 66), (240, 70)]
    self.under(ridge, 104, FAR)
    for (xa, ya), (xb, yb) in zip(ridge, ridge[1:]):       # snow on the high peak
        for x in range(xa, xb):
            y = round(ya + (yb - ya) * (x - xa) / max(1, xb - xa))
            if y < 66:
                self.rect(x, y, x + 1, y + max(1, (66 - y) // 2), PAPER)
    for y, x0, x1 in ((86, 96, 170), (92, 110, 196), (98, 120, 170)):             # olive terraces on the slope
        for x in range(x0, x1):
            if x % 4 != 3:
                self.px(x, y, NEAR)
        for x in range(x0 + 5, x1 - 4, 13):
            self.rect(x - 1, y - 3, x + 3, y - 1, INK)
            self.rect(x, y - 4, x + 2, y - 3, INK)
            self.px(x, y - 1, INK)
    for x, top, w, h, wall in ((2, 92, 16, 12, SKIN), (14, 84, 14, 12, PAPER), (30, 90, 18, 14, PAPER), (26, 78, 13, 10, SKIN),
                               (50, 86, 15, 18, SKIN), (42, 74, 12, 10, PAPER), (68, 92, 17, 12, PAPER), (64, 82, 12, 9, SKIN)):
        self.stone_house(x, top, w, h, wall, True)
    for x, h in ((10, 20), (38, 24), (60, 18), (88, 22), (98, 15)):
        self.cypress(x, 104, h)
    self.rect(150, 101, W, 105, FAR)                       # the river, and its light
    for x in range(152, W, 3):
        if (x // 3) % 3:
            self.px(x, 102 + (x // 3) % 2, GLOW)
    for cx in (166, 180):                                  # the stone channel the wheel feeds
        self.rect(cx - 8, 86, cx + 8, 101, SKIN)
        self.arch(cx, 90, 10, 101, NEAR)
    self.rect(156, 85, 190, 87, PAPER)
    cx, cy, r = 208, 87, 15                                # the water wheel
    for i in range(96):
        ang = 2 * math.pi * i / 96
        self.px(round(cx + r * math.cos(ang)), round(cy + r * math.sin(ang)), INK)
        self.px(round(cx + (r - 1) * math.cos(ang)), round(cy + (r - 1) * math.sin(ang)), INK)
    for k in range(8):
        ang = 2 * math.pi * k / 8 + 0.2
        for t in range(r):
            self.px(round(cx + t * math.cos(ang)), round(cy + t * math.sin(ang)), INK)
        self.rect(round(cx + (r + 1) * math.cos(ang)) - 1, round(cy + (r + 1) * math.sin(ang)) - 1,
                  round(cx + (r + 1) * math.cos(ang)) + 1, round(cy + (r + 1) * math.sin(ang)) + 1, PAPER)
    self.rect(cx - 1, cy - 1, cx + 2, cy + 2, CARD_B)
    self.rect(0, 105, W, 119, NEAR)                        # a stone terrace and its low wall
    self.rect(0, 104, W, 105, PAPER)
    for y in range(108, 119, 4):
        for x in range((y // 4) % 2 * 8, W, 16):
            self.rect(x, y, x + 1, y + 2, FAR)
        for x in range(0, W, 2):
            if (x // 2 + y) % 5 == 0:
                self.px(x, y - 1, FAR)


def land_adani(self):
    """Aden: the crater's jagged mountain over the town, Sira's rock and fort, a steamer in the harbour"""
    self.rect(0, 99, W, 110, NEAR)
    self.blend(99, 104, FAR, NEAR)
    self.sparkle(132, 100, 108, GLOW, CARD_B)
    self.under([(0, 76), (8, 66), (16, 71), (26, 55), (34, 62), (44, 49), (54, 58), (62, 47), (72, 60), (84, 53), (94, 66),
                (106, 62), (118, 78), (130, 74), (146, 90), (160, 99)], 99, FAR)
    for x0, y0, n in ((26, 58, 16), (44, 52, 20), (62, 50, 22), (84, 56, 18), (106, 65, 12), (12, 70, 10)):   # gullies
        for i in range(n):
            if i % 4 != 3:
                self.px(x0 + i // 2, y0 + i * 2, NEAR)
    for i, x in enumerate(range(8, 132, 9)):               # the town at the mountain's foot
        h = 5 + (i * 3) % 4
        self.rect(x, 99 - h, x + 7, 99, PAPER if i % 3 else SKIN)
        self.px(x + 2, 99 - h + 2, INK)
        self.px(x + 4, 99 - h + 2, INK)
    self.under([(186, 99), (192, 90), (200, 85), (210, 84), (218, 88), (226, 93), (232, 99)], 99, FAR)        # Sira
    self.rect(200, 79, 214, 85, SKIN)
    for x in range(200, 214, 3):
        self.rect(x, 77, x + 2, 79, SKIN)
    self.px(206, 82, INK)
    ship = ["...........RRR...............", "...........III...............", "...........RRR...............", "...........RRR...............",
            "....I...PPPPPPPPP.......I....", "....I...PIPIPIPIP.......I....", "..I.I..PPPPPPPPPPP......I.I..", "IIIIIIIIIIIIIIIIIIIIIIIIIIIII",
            ".IIIIIIIIIIIIIIIIIIIIIIIIIII.", "..IIIIIIIIIIIIIIIIIIIIIIIII..", "...AAAAAAAAAAAAAAAAAAAAAAA..."]
    self.sprite(150, 92, ship, {"I": INK, "P": PAPER, "R": CARD_B, "A": ACCENT})
    for i, (dx, dy) in enumerate(((0, 0), (-2, -2), (-4, -3), (-7, -5), (-10, -6), (-14, -8), (-18, -8), (-23, -9))):   # its smoke
        self.rect(161 + dx, 89 + dy, 163 + dx + i // 3, 90 + dy, PAPER)
    self.rect(0, 110, W, 119, SKIN)                        # the quay
    self.rect(0, 110, W, 111, PAPER)
    for x in range(10, W, 30):                             # bollards
        self.rect(x, 108, x + 3, 111, INK)
    for x in range(0, W, 7):
        if (x // 7) % 3:
            self.px(x, 115, CARPET)


def juniper(self, x, base, h, c=INK):
    """an arar: a ragged cone on a short trunk"""
    self.rect(x, base - 3, x + 1, base, c)
    for j in range(h - 2):
        half = 1 + (j * 4) // h + ((j * 7 + x) % 3 == 0)
        self.rect(x - half, base - h + j, x + half + 1, base - h + j + 1, c)


B.juniper = juniper


def slate_house(self, x, top, w, h):
    """a house of dark slate: flat roof on juniper beams, small windows framed in white quartz"""
    self.rect(x, top, x + w, top + h, NEAR)
    self.rect(x, top, x + w, top + 1, SKIN)
    for bx in range(x + 1, x + w, 3):                      # the beams' ends
        self.px(bx, top + 1, INK)
    for k, wx in enumerate(range(x + 2, x + w - 2, 5)):
        self.px(wx, top + 3, PAPER)
        self.px(wx + 1, top + 3, PAPER)
        self.rect(wx, top + 4, wx + 2, top + 6, AMBER if (wx + top) % 3 else INK)
    self.rect(x + w, top + 1, x + w + 1, top + h, INK)     # its shadowed side


B.slate_house = slate_house


def zir(self, x, base, w, h, c):
    """the big barrel drum, standing: its skin, its body, the cords that hold the skin"""
    for j in range(h):
        inset = 1 if j < 2 or j > h - 3 else 0
        self.rect(x + inset, base - h + j, x + w - inset, base - h + j + 1, c)
    self.rect(x, base - h, x + w, base - h + 1, INK)
    self.rect(x + 1, base - h - 2, x + w - 1, base - h, PAPER)
    self.rect(x, base - h + 1, x + w, base - h + 2, CARD_B)
    for k in range(0, w - 1, 3):                           # the cords, laced up and down
        for j in range(3, h - 3):
            self.px(x + k + (j % 6 if j % 6 < 3 else 6 - j % 6) % 3, base - h + j, CARD_B if j % 2 else INK)
    self.rect(x + 1, base - 2, x + w - 1, base - 1, INK)


B.zir = zir


def land_dag_alzeer(self):
    """the Sarawat mountains in Al-Baha: ranges in the mist, Dhi Ain on its white marble, a watchtower"""
    self.under([(0, 66), (18, 58), (34, 64), (56, 54), (78, 66), (100, 74), (128, 82), (150, 72), (168, 62), (186, 68), (204, 56),
                (222, 64), (240, 58)], 101, FAR)
    for y in range(80, 90):                                # mist lying between the ranges
        k = 5 - abs(y - 85)
        for x in range(W):
            if BAYER[y % 4][(x + (y // 2)) % 4] < k * 2:
                self.px(x, y, SKY_LOW)
    self.under([(96, 101), (112, 95), (130, 91), (152, 94), (170, 88), (196, 90), (216, 84), (240, 86)], 106, NEAR)
    hill = [(0, 74), (8, 68), (18, 64), (30, 60), (62, 60), (72, 66), (80, 74), (88, 83), (98, 94)]
    self.under(hill, 95, PAPER)                           # the marble, cracked and shaded
    for i, (x0, y0, n) in enumerate(((6, 76, 9), (20, 78, 12), (33, 80, 12), (48, 79, 13), (60, 78, 14), (72, 75, 14), (82, 82, 8), (14, 84, 8),
                                     (40, 86, 7), (66, 87, 6))):
        for j in range(n):
            self.px(x0 + (j + i) // 3 + (j * i) % 2, y0 + j, SKIN if j % 3 else FAR)
    for x, top, w, h in ((24, 46, 14, 16), (40, 42, 12, 20), (54, 48, 13, 14), (12, 56, 13, 12), (30, 54, 15, 12), (47, 56, 14, 11),
                         (63, 59, 12, 11), (20, 65, 13, 10), (37, 66, 13, 9), (54, 67, 14, 9), (3, 66, 12, 9)):
        self.slate_house(x, top, w, h)
    self.under([(196, 92), (208, 88), (224, 87), (240, 90)], 106, FAR)
    for j in range(38):                                    # the watchtower: narrower as it rises, quartz under its crown
        half = 7 + j // 12
        self.rect(212 - half, 52 + j, 212 + half, 53 + j, SKIN)
        if j % 3 == 1:
            for x in range(212 - half + (j % 2) * 2, 212 + half, 4):
                self.px(x, 52 + j, NEAR)
        self.px(212 + half - 1, 52 + j, NEAR)
    for x in range(205, 219, 4):
        self.rect(x, 49, x + 2, 52, SKIN)
    self.rect(205, 55, 219, 57, PAPER)
    for x in range(206, 216, 4):                           # a line of white triangles
        self.px(x + 1, 58, PAPER)
        self.rect(x, 59, x + 3, 60, PAPER)
    for y in (65, 74):
        self.rect(211, y, 213, y + 4, INK)
    self.rect(209, 84, 215, 90, INK)
    for y, x0, x1 in ((93, 178, 206), (97, 164, 240), (101, 150, 240)):           # terraces held by dry stone
        for x in range(x0, x1):
            if x % 5 != 4:
                self.px(x, y, SKIN)
    self.rect(0, 95, 104, 119, NEAR)
    self.rect(0, 106, W, 119, NEAR)
    for x, base, h in ((104, 107, 13), (158, 106, 15), (170, 104, 11), (188, 106, 17), (230, 106, 16), (238, 104, 11), (112, 105, 9)):
        self.juniper(x, base, h)
    for x in range(2, 96, 7):                              # Dhi Ain's grove at the hill's foot, fed by its spring
        y = 95 - (x * 5) % 4
        for dx, dy in ((0, 0), (-1, -1), (-2, -2), (-3, -2), (1, -1), (2, -2), (3, -2), (0, -1), (0, -2), (0, -3), (-1, -3), (1, -4)):
            self.px(x + dx, y + dy, CARD_A)
        self.rect(x, y, x + 1, 97, CARD_A)
    for x in range(0, 150):
        if (x // 4) % 3:
            self.px(x, 111 + (x // 9) % 2, GLOW)
    self.zir(83, 118, 13, 17, CARPET)                      # the two zirs, and the sticks laid on the big one
    self.zir(98, 118, 10, 12, ACCENT)
    for i in range(9):
        self.px(82 + i, 98 + i // 5, AMBER)
        self.px(97 - i, 97 + i // 4, AMBER)


for f in (land_dag_alzeer, land_khobeiti, land_dosari, land_rumba, land_sawt_arabi, land_sawt_shami, land_adani):
    setattr(B, f.__name__, f)


def glow_amount(light, level, x, y):
    """how strongly the light falls on a pixel: 0, or the number of the 16 dither steps it wins (the pixel turns
    amber where the pattern's value there is lower)"""
    cx, base = LIGHT_X, LIGHT_BASE
    if light == "fire":
        r, gy = (7, 13, 21)[level], base - 5
        d, k, e = math.hypot((x - cx) * 0.85, (y - gy) * 1.2), 0.8, 1.5
    else:
        r, gy = (6, 14, 23)[level], base - 9
        d, k, e = math.hypot((x - cx) * 0.9, (y - gy) * 1.1), 0.85, 1.4
    if d > r or not Y0 <= y < 119:
        return 0
    p = k * (1 - d / r) ** e
    return sum(1 for b in range(16) if p > b / 16.0 + 1 / 32)


def glow_box(light, level):
    r = (7, 13, 21)[level] if light == "fire" else (6, 14, 23)[level]
    gy = LIGHT_BASE - (5 if light == "fire" else 9)
    pad = 4 if light == "fire" else 3
    return LIGHT_X - r - pad, max(Y0, gy - r), LIGHT_X + r + pad + 1, min(119, gy + r + 1)     # x0, y0, x1, y1


def background(scene):
    b = Buf(INK)
    b.sky()
    if scene["stars"]:
        for x, y in STARS:
            b.px(x, y, PAPER)
    b.dial(120, 62)
    getattr(b, "land_" + scene["id"])()
    b.carpet()
    return b


def compose(scene, heat, claps, phase):
    """one whole window, drawn directly: rows Y0..Y1 of palette slots"""
    b = background(scene)
    for y in range(Y0, 119):
        for x in range(W):
            if b.ix[y][x] in scene["glows"] and BAYER[y % 4][x % 4] < glow_amount(scene["light"], heat, x, y):
                b.ix[y][x] = AMBER
    getattr(b, scene["light"])(LIGHT_X, LIGHT_BASE, heat, phase)
    left, right = SEATED[claps]
    dress = scene.get("dress", "gulf")
    turn = DRESS[dress]["turn"]
    for i in range(left):
        b.clapper(SEATS_L[i], SEAT_BASE, True, "clap", turn[i], dress)
    for i in range(right):
        b.clapper(SEATS_R[i], SEAT_BASE, False, "clap" if claps == 4 and i % 2 == 0 else "open", turn[(i + 1) % 4], dress)
    return b.ix[Y0:Y1]


def rgb(hexcolour):
    return int(hexcolour[1:3], 16), int(hexcolour[3:5], 16), int(hexcolour[5:7], 16)


def palette(scene, heat):
    p = dict(COMMON)
    p.update(scene["fixed"])
    p.update(scene["heat"][HEATS[heat]])
    return [rgb(p[i]) for i in range(16)]


def rgb565(c):
    return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | (c[2] >> 3)


# ---- packing -----------------------------------------------------------------
def pack_rows(rows):
    """each row as runs of four-pixel cells: a count and the cell's two bytes, or 0 and the row's 120 bytes as they are.
    A dithered sky is one run a row; a flat hill a few."""
    data, offsets = bytearray(), []
    for row in rows:
        offsets.append(len(data))
        cells = [row[i] << 12 | row[i + 1] << 8 | row[i + 2] << 4 | row[i + 3] for i in range(0, W, 4)]
        runs, i = bytearray(), 0
        while i < len(cells):
            n = 1
            while i + n < len(cells) and cells[i + n] == cells[i]:
                n += 1
            runs += bytes([n, cells[i] >> 8, cells[i] & 255])
            i += n
        if len(runs) < 1 + W // 2:
            data += runs
        else:
            data += bytes([0]) + bytes(c >> s & 255 for c in cells for s in (8, 0))
    offsets.append(len(data))
    return bytes(data), offsets


def unpack_rows(data, offsets):
    rows = []
    for y in range(len(offsets) - 1):
        p, row = offsets[y], []
        while len(row) < W:
            n = data[p]
            if n == 0:
                cells, p = [data[p + 1 + 2 * i] << 8 | data[p + 2 + 2 * i] for i in range(W // 4)], p + 1 + W // 2
            else:
                cells, p = [data[p + 1] << 8 | data[p + 2]] * n, p + 3
            for c in cells:
                row += [c >> 12, c >> 8 & 15, c >> 4 & 15, c & 15]
        rows.append(row)
    return rows


def crop(buf):
    """the drawn part of a scratch buffer: x, y, w, h and its rows, two pixels a byte, 15 where nothing is drawn"""
    ys = [y for y in range(240) if any(c != CLEAR for c in buf.ix[y])]
    xs = [x for x in range(W) if any(buf.ix[y][x] != CLEAR for y in ys)]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    data = bytearray()
    for y in range(y0, y1):
        row = [15 if c == CLEAR else c for c in buf.ix[y][x0:x1]]
        assert all(c != 15 or buf.ix[y][x0 + i] == CLEAR for i, c in enumerate(row)), "slot 15 inside a sprite"
        row += [15] * (len(row) % 2)
        data += bytes(row[i] << 4 | row[i + 1] for i in range(0, len(row), 2))
    return x0, y0, x1 - x0, y1 - y0, bytes(data)


def c_bytes(name, data):
    lines = ["    " + ", ".join(str(v) for v in data[i:i + 24]) + "," for i in range(0, len(data), 24)]
    return f"static const uint8_t {name}[{len(data)}] = {{\n" + "\n".join(lines) + "\n};\n"


def build():
    for s in SCENES:                                   # the packing gives back exactly what was drawn
        rows = background(s).ix[Y0:Y1]
        assert unpack_rows(*pack_rows(rows)) == rows, s["id"]
    out = ["/* Generated by tools/scenes.py. Do not edit: change the drawing there and rebuild. */", "#pragma once",
           "#include <stdint.h>", "",
           "/* The window's scenes (app/ui/scene.c draws them). A picture is 240 x 108 palette slots, packed by rows as",
           " * runs of four-pixel cells; the three intensities are three palettes of the same picture. */",
           f"#define SC_N {len(SCENES)}u", "#define SC_NONE 255u", f"#define SC_ROWS {Y1 - Y0}u",
           f"#define SC_AMBER {AMBER}u", f"#define SC_HEAD {HEAD_SLOT}u", f"#define SC_PHASES {PHASES}u",
           f"#define SC_SEAT_BASE {SEAT_BASE}", ""]
    of_tape = [255] * (1 + max(s["tape"] for s in SCENES))
    for i, s in enumerate(SCENES):
        of_tape[s["tape"]] = i
    out.append(f"#define SC_NTAPE {len(of_tape)}u\nstatic const uint8_t SC_OF_TAPE[SC_NTAPE] = {{" + ", ".join(map(str, of_tape)) + "};   /* a tape's scene, or SC_NONE */")
    out.append("static const uint8_t SC_LIGHT[SC_N] = {" + ", ".join("0" if s["light"] == "fire" else "1" for s in SCENES) + "};   /* 0 a fire, 1 a lantern */")
    out.append("static const uint16_t SC_GLOWS[SC_N] = {" + ", ".join(hex(sum(1 << g for g in s["glows"])) for s in SCENES) + "};   /* the slots the light falls on */")
    out.append("static const uint16_t SC_PAL[SC_N][3][16] = {")
    for s in SCENES:
        out.append("    {" + ",\n     ".join("{" + ", ".join("0x%04X" % rgb565(c) for c in palette(s, h)) + "}" for h in range(3)) + "},   /* " + s["id"] + ": Light, Main, Full */")
    out.append("};")
    bg, starts, row_tables, total = bytearray(), [], [], 0
    for s in SCENES:
        data, offsets = pack_rows(background(s).ix[Y0:Y1])
        starts.append(len(bg))
        row_tables.append(offsets)
        bg += data
    out.append("static const uint32_t SC_BG_AT[SC_N] = {" + ", ".join(map(str, starts)) + "};")
    out.append("static const uint16_t SC_BG_ROW[SC_N][SC_ROWS + 1u] = {")
    for offsets in row_tables:
        out.append("    {" + ", ".join(map(str, offsets)) + "},")
    out.append("};")
    out.append(c_bytes("SC_BG", bg))
    # the glow: for each light and intensity a box of dither steps, two pixels a byte
    glow, boxes = bytearray(), []
    for light in ("fire", "lamp"):
        for level in range(3):
            x0, y0, x1, y1 = glow_box(light, level)
            boxes.append((x0, y0, x1 - x0, y1 - y0, len(glow)))
            for y in range(y0, y1):
                row = [glow_amount(light, level, x, y) for x in range(x0, x1)]
                assert max(row) < 16
                row += [0] * (len(row) % 2)
                glow += bytes(row[i] << 4 | row[i + 1] for i in range(0, len(row), 2))
    out.append("typedef struct { int16_t x, y; uint8_t w, h; uint16_t at; } sc_box_t;   /* a box on the screen and its data */")
    out.append("static const sc_box_t SC_GLOW[2][3] = {")
    for k in range(2):
        out.append("    {" + ", ".join("{%d, %d, %d, %d, %d}" % b for b in boxes[k * 3:k * 3 + 3]) + "},")
    out.append("};")
    out.append(c_bytes("SC_GLOW_DATA", glow))
    # the sprites: the light at each intensity (the fire in each phase of its flicker), and a clapper in two poses
    spr, fire, lamp, clap = bytearray(), [], [], []
    for level in range(3):
        for phase in range(PHASES):
            b = Buf()
            b.fire(LIGHT_X, LIGHT_BASE, level, phase)
            x, y, w, h, data = crop(b)
            fire.append((x, y, w, h, len(spr)))
            spr += data
        b = Buf()
        b.lamp(LIGHT_X, LIGHT_BASE, level, 0)
        x, y, w, h, data = crop(b)
        lamp.append((x, y, w, h, len(spr)))
        spr += data
    dresses = []                                       # the dresses the scenes wear, in the order they first appear
    for s in SCENES:
        if s.get("dress", "gulf") not in dresses:
            dresses.append(s.get("dress", "gulf"))
    for dress in dresses:
        assert HEAD_SLOT not in DRESS[dress]["paint"].values() and 15 not in DRESS[dress]["paint"].values(), dress
        for pose in ("clap", "open"):
            b = Buf()
            b.clapper(100, 100, True, pose, HEAD_SLOT, dress)
            x, y, w, h, data = crop(b)
            clap.append((x - 100, y - 100, w, h, len(spr)))      # from the clapper's left edge and its base
            spr += data
    out.append("static const sc_box_t SC_FIRE[3][SC_PHASES] = {")
    for level in range(3):
        out.append("    {" + ", ".join("{%d, %d, %d, %d, %d}" % b for b in fire[level * PHASES:(level + 1) * PHASES]) + "},")
    out.append("};")
    out.append("static const sc_box_t SC_LAMP[3] = {" + ", ".join("{%d, %d, %d, %d, %d}" % b for b in lamp) + "};")
    out.append(f"#define SC_NDRESS {len(dresses)}u   /* " + ", ".join(dresses) + " */")
    out.append("static const uint8_t SC_DRESS[SC_N] = {" + ", ".join(str(dresses.index(s.get("dress", "gulf"))) for s in SCENES) + "};   /* how each scene's clappers are dressed */")
    out.append("static const sc_box_t SC_CLAP[SC_NDRESS][2] = {   /* clapping, hands apart: x and y from the figure's left edge and base, facing right */")
    for k in range(len(dresses)):
        out.append("    {" + ", ".join("{%d, %d, %d, %d, %d}" % b for b in clap[2 * k:2 * k + 2]) + "},")
    out.append("};")
    out.append(c_bytes("SC_SPR", spr))
    out.append("static const int16_t SC_SEAT_L[4] = {" + ", ".join(map(str, SEATS_L)) + "}, SC_SEAT_R[4] = {" + ", ".join(map(str, SEATS_R)) + "};")
    out.append("static const uint8_t SC_SEATED[5][2] = {" + ", ".join("{%d, %d}" % s for s in SEATED) + "};   /* KNOB3's steps: clappers on the left, on the right */")
    out.append("static const uint8_t SC_TURN[SC_NDRESS][4] = {" + ", ".join("{" + ", ".join(map(str, DRESS[d]["turn"])) + "}" for d in dresses)
               + "};   /* the colour of slot SC_HEAD, from clapper to clapper */")
    size = len(bg) + len(glow) + len(spr) + sum(2 * len(t) for t in row_tables) + len(SCENES) * 96
    out.append(f"#define SC_DATA_BYTES {size}u")
    text = "\n".join(out) + "\n"
    if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
        OUT.write_text(text, encoding="utf-8")
    print(f"scenes: {len(SCENES)} scenes, {size} bytes of 51200 ({100 * size // 51200} %): pictures {len(bg)}, glow {len(glow)}, sprites {len(spr)}")
    return size


def sheet(path):
    """every scene at each intensity and each step of the claps, at twice size, for review"""
    from PIL import Image
    k, gap = 2, 10
    im = Image.new("RGB", (5 * (W * k + gap) + gap, len(SCENES) * 3 * ((Y1 - Y0) * k + gap) + gap), (26, 24, 20))
    for si, s in enumerate(SCENES):
        for heat in range(3):
            pal = palette(s, heat)
            for claps in range(5):
                rows = compose(s, heat, claps, 0)
                tile = Image.new("RGB", (W, Y1 - Y0))
                tile.putdata([pal[c] for row in rows for c in row])
                im.paste(tile.resize((W * k, (Y1 - Y0) * k), Image.NEAREST),
                         (gap + claps * (W * k + gap), gap + (si * 3 + heat) * ((Y1 - Y0) * k + gap)))
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        with Image.open(path) as old:
            if old.size == im.size and old.convert("RGB").tobytes() == im.tobytes():
                return
    except OSError:
        pass
    im.save(path)


if __name__ == "__main__":
    build()
    if "--no-sheet" not in sys.argv:
        (ROOT / "app" / "build").mkdir(exist_ok=True)
        sheet(ROOT / "app" / "build" / "scenes.png")
