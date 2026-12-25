#!/usr/bin/env python3
"""build_skins.py - Rift 2.0 touch UI ("VORTEX" theme) -> ../skins/

  F1 PERFORM  hand-made, everything live:
              * GRAIN FIELD: each lit dot is a grain playing right now, placed by pitch (rows, +24 st at
                the top) and pan (left..right)
              * TIME MAP: where in the last 4 s of audio the grains are reading from
              * active-grain ring, window shape, grain readouts and the Stretch / Reverse / Delay /
                Comp switches
              * the XY mixer (X = Macro 1, Y = Macro 2), meters, both envelopes, XY Strip
  F2 GRAINS (sub-tab TIME)   F3 FX   F4 MASTER   F5 MOD

Usage (after a native build so build/params.json exists):
    python3 skin/build_skins.py --sdk /path/to/mpc-plugin-builder-sdk
"""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import neonkit as nk  # noqa: E402

PAGES = [
    ("GRAINS", ["Grain Mix", "Density", "Density Sync", "Density Rand", "Grains", "Size", "Size Sync", "Size Rand",
                "Pitch", "Pitch Rand", "Scale", "Window", "Pan", "Pan Rand", "Reverse", "Offset"]),
    ("TIME", ["Stretch", "Speed", "Retrigger", "Offset Sync", "Grain Delay", "Delay Time", "Delay Sync", "Feedback",
              "FB Low Cut", "FB High Cut", "Grain Mix", "Input"]),
    ("FX", ["FX1 Type", "FX1 A", "FX1 B", "FX1 C", "FX1 D", "FX1 E", "FX1 Mix", "FX1 Level",
            "FX2 Type", "FX2 A", "FX2 B", "FX2 C", "FX2 D", "FX2 E", "FX2 Mix", "FX2 Level"]),
    ("MASTER", ["Comp", "Comp Thresh", "Comp Ratio", "Comp Attack", "Comp Release", "Comp Makeup", "Comp Mix", "Input",
                "Low Cut", "High Cut", "Dry/Wet", "Level", "Output"]),
    ("MOD", ["Macro 1", "Macro 2", "XY Strip", "Strip Path", "Env 1 Rate", "Env 1 Sync", "Env 1 Human", "Env 2 Rate",
             "Env 2 Sync", "Env 2 Human", "Preset", "Folder", "Output"]),
]
FN = {"GRAINS": (1, 0), "TIME": (1, 1), "FX": (2, 0), "MASTER": (3, 0), "MOD": (4, 0)}
DYNAMIC = {"Preset", "Folder"}
QLINKS = ["Macro 1", "Macro 2", "XY Strip", "Preset", "Density", "Size", "Pitch", "Grain Mix",
          "Speed", "Pitch Rand", "Pan Rand", "Window", "Feedback", "Strip Path", "Dry/Wet", "Output"]
THEME = {"kit": "mpc-red", "accent": "ff00e6ff", "background": "ff06050c", "text": "fff1ecff", "muted": "ffa99be0"}
COLS = [nk.CYAN, nk.PURPLE, nk.PINK, nk.GREEN]
SWITCHES = [("Stretch", "STRETCH", nk.CYAN), ("Reverse", "REVERSE", nk.PINK), ("Grain Delay", "DELAY", nk.PURPLE), ("Comp", "COMP", nk.GREEN)]
READOUTS = [("Grain Mix", "MIX"), ("Density", "DENSITY"), ("Size", "SIZE"), ("Pitch", "PITCH")]

ROWS, PAN_POS, TIME_COLS, TIME_STEPS, RING, WIN = 12, 20, 24, 8, 17, 12
FIELD = (14, 70, 470, 362)                        # x0 y0 x1 y1 of the grain field panel
PLOT_X, PLOT_Y, PLOT_W, PLOT_H = 58, 102, 400, 240
SIDE_X = 482
TMAP = (14, 372, 770, 572)
TM_X, TM_Y, TM_W, TM_H = 34, 400, 716, 140
DOT = 24


def perform(P):
    c = [nk.value("preset", P("Preset"), 230, 8, 540, 30, 26, nk.WHITE, "left verticallyCentred"),
         nk.value("folder", P("Folder"), 230, 38, 540, 22, 17, nk.CYAN, "left verticallyCentred")]
    for r in range(ROWS):                          # row 0 = lowest pitch, drawn at the bottom
        y = PLOT_Y + PLOT_H - (r + 1) * PLOT_H / ROWS + (PLOT_H / ROWS - DOT) / 2
        boxes = [(int(PLOT_X + (k + 0.5) * PLOT_W / PAN_POS - DOT / 2), int(y), DOT, DOT) for k in range(PAN_POS)]
        c += nk.marker_strip("row %d" % r, "dot%d.png" % (r % 4), P("Vis Row %d" % (r + 1)), PAN_POS + 1, boxes)
    c += nk.film_strip("ring", "ring", P("Vis Grains"), RING, SIDE_X + 12, 104, 120, 120)
    c += nk.film_strip("win", "win", P("Vis Window"), WIN, SIDE_X + 146, 112, 128, 76)
    c.append(nk.value("win v", P("Window"), SIDE_X + 146, 190, 128, 26, 18, nk.PINK))
    for k, (name, cap) in enumerate(READOUTS):
        x, y = SIDE_X + 12 + (k % 2) * 140, 232 + (k // 2) * 62
        c.append(nk.text("rd cap %d" % k, cap, x, y, 130, 20, 14, COLS[k]))
        c.append(nk.value("rd %d" % k, P(name), x, y + 20, 130, 34, 24, nk.WHITE, "left verticallyCentred"))
    for k, (name, cap, col) in enumerate(SWITCHES):
        x = TMAP[0] + 12 + k * 186
        c.append(nk.toggle("sw %d" % k, P(name), "sw%d_on.png" % k, "sw%d_off.png" % k, x, 584, 176, 40))
    for k in range(TIME_COLS):
        cw = TM_W / TIME_COLS
        c += nk.film_strip("tm %d" % k, "tm", P("Vis Time %d" % (k + 1)), TIME_STEPS, int(TM_X + k * cw + 2), TM_Y, int(cw - 4), TM_H)
    c += nk.xy_block(P, COLS, hint="Q1 X   Q2 Y   Q3 XY STRIP   Q4 PRESET   Q5 DENSITY   Q6 SIZE   Q7 PITCH")
    return c


def make_images(out):
    from PIL import Image

    def warp(x, y):                                # a vortex pulling the grid into the XY pad
        cx, cy = 995, 275
        dx, dy = x - cx, y - cy
        r = math.hypot(dx, dy) + 1e-6
        pull = 120 * math.exp(-r / 260)
        a = math.atan2(dy, dx) + 0.9 * math.exp(-r / 300)
        rr = max(0.0, r - pull)
        return (cx + rr * math.cos(a), cy + rr * math.sin(a))
    bg = nk.background(warp, [nk.PURPLE, nk.CYAN, nk.PINK], seed=21, step=30)
    nk.logo(bg, (18, -4), "RIFT", 54, (nk.CYAN, nk.PINK))
    nk.split_text(bg, (1262, 14), "ECHOSCAPE  2.0", 16, nk.CYAN, anchor="ra")
    nk.panel(bg, FIELD, nk.CYAN, title="GRAIN FIELD", title_size=18)
    nk.split_text(bg, (FIELD[2] - 14, FIELD[1] + 8), "PITCH x PAN", 13, (150, 200, 230), anchor="ra", split=0)
    d = nk.Blend(bg)
    for r in range(ROWS + 1):
        y = PLOT_Y + r * PLOT_H / ROWS
        d.line((PLOT_X, y, PLOT_X + PLOT_W, y), fill=(80, 70, 140, 90))
    for k in range(PAN_POS + 1):
        x = PLOT_X + k * PLOT_W / PAN_POS
        d.line((x, PLOT_Y, x, PLOT_Y + PLOT_H), fill=(80, 70, 140, 50 if k % 5 else 120))
    for lab, t in [("+24", 0.0), ("+12", 0.25), ("0", 0.5), ("-12", 0.75), ("-24", 1.0)]:
        nk.split_text(bg, (PLOT_X - 8, int(PLOT_Y + t * PLOT_H)), lab, 12, (170, 160, 220), anchor="rm", split=0)
    nk.split_text(bg, (PLOT_X, PLOT_Y + PLOT_H + 6), "L", 13, nk.CYAN, anchor="lt", split=0)
    nk.split_text(bg, (PLOT_X + PLOT_W // 2, PLOT_Y + PLOT_H + 6), "C", 13, nk.CYAN, anchor="mt", split=0)
    nk.split_text(bg, (PLOT_X + PLOT_W, PLOT_Y + PLOT_H + 6), "R", 13, nk.CYAN, anchor="rt", split=0)
    nk.panel(bg, (SIDE_X - 6, FIELD[1], 770, FIELD[3]), nk.PURPLE)
    nk.split_text(bg, (SIDE_X + 72, 94), "ACTIVE GRAINS", 12, nk.CYAN, anchor="mm", split=0)
    nk.split_text(bg, (SIDE_X + 210, 100), "WINDOW", 12, nk.PINK, anchor="mm", split=0)
    nk.panel(bg, TMAP, nk.PINK, title="TIME MAP   (WHERE GRAINS READ FROM)", title_size=16)
    for lab, sec in [("NOW", 0.0), ("0.25s", 0.25), ("1s", 1.0), ("2s", 2.0), ("4s", 4.0)]:
        t = math.sqrt(sec / 4.0)
        nk.split_text(bg, (int(TM_X + t * TM_W), TM_Y + TM_H + 10), lab, 12, (220, 170, 220), anchor="mt", split=0)
    nk.xy_block_images(out, bg, COLS)
    nk.save(bg, out, "bg_perform.png")

    pages = nk.background(warp, [nk.PURPLE, nk.CYAN], seed=22, step=40, glitch=8, darken=190)
    nk.logo(pages, (1150, -6), "RIFT", 36, (nk.CYAN, nk.PINK))
    nk.save(pages, out, "bg_pages.png")

    from PIL import ImageDraw
    for k, col in enumerate([nk.CYAN, nk.PURPLE, nk.PINK, nk.GREEN]):
        im = Image.new("RGBA", (DOT, DOT), (0, 0, 0, 0))
        dd = ImageDraw.Draw(im)
        dd.ellipse((5, 5, DOT - 5, DOT - 5), fill=col + (255,))
        dd.ellipse((9, 9, DOT - 9, DOT - 9), fill=nk.WHITE + (255,))
        nk.save(nk.glow(im, 4, 1.2), out, "dot%d.png" % k)
    nk.ring_frames(out, "ring", RING, 120, [nk.PURPLE, nk.CYAN, nk.GREEN], width=9)
    for k in range(WIN):                           # grain window: from a hard gate (0%) to a full raised cosine (100%)
        f = max(0.005, k / (WIN - 1)) * 0.5
        ys = []
        for i in range(96):
            x = i / 95
            e = min(1.0, x / f) if x < 0.5 else min(1.0, (1 - x) / f)
            e = 0.5 - 0.5 * math.cos(math.pi * e)
            ys.append(e * 1.8 - 0.9)
        nk.save(nk.curve_frame(128, 76, ys, nk.PINK), out, "win%02d.png" % k)
    nk.bar_frames(out, "tm", TIME_STEPS, int(TM_W / TIME_COLS - 4), TM_H, [nk.PURPLE, nk.PINK, nk.CYAN, nk.WHITE], segs=14, gap=3)
    for k, (name, cap, col) in enumerate(SWITCHES):
        nk.pill(out, "sw%d_on.png" % k, 176, 40, col, cap, True, 17)
        nk.pill(out, "sw%d_off.png" % k, 176, 40, col, cap, False, 17)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdk", required=True, help="path to the MPC plugin builder SDK")
    ap.add_argument("--basic", action="store_true", help="generated pages only (fallback if the MPC rejects PERFORM)")
    ap.add_argument("--out", default=None)
    ap.add_argument("--preview", default=None, help="also write a PNG preview of PERFORM here")
    a = ap.parse_args()
    custom = [dict(name="PERFORM", key=0, sub=0, build=perform, qlinks=QLINKS)]
    dest = nk.build(PROJECT, a.sdk, PAGES, FN, custom, THEME, make_images, DYNAMIC, out=a.out, basic=a.basic)
    if a.preview and not a.basic:
        nk.preview(dest, "PERFORM", a.preview)


if __name__ == "__main__":
    main()
