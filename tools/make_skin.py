#!/usr/bin/env python3
"""Stringz skin: writes Plugin Skins (TUI.json, Q-Links.json, PNGs) and screen previews.

PEDAL page: 3D Stringz pedal on oiled butcher-block desk + charcoal/cream-gold control deck (4 vertical Q-Link columns).
BENT page:  REV GC-145 circuit board (2 vertical Q-Link columns).
"""
import argparse
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import face_geom as G  # noqa: E402

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_GEO = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
CHASSIS = os.path.join(HERE, "chassis")

PARAMS = ["Level", "Dry", "Effect", "Ctrl 1", "Ctrl 2", "Voice", "Engage", "Tone", "Ensemble", "Attack", "Space", "Spread", "Hold",
          "Rosin", "Drift", "Clock", "Ghost", "Starve", "Flutter", "Voicing", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
VOICES = ["Symphonic", "Poly 80s", "PCM", "Floppy", "Ensemble", "Analog Str", "Orch Freeze", "Synth Freeze", "Vox Freeze"]
KEY_TEXT = ["SYMPHONIC", "POLY 80S", "PCM", "FLOPPY", "ENSEMBLE", "ANALOG STR", "ORCH FREEZE", "SYNTH FREEZE", "VOX FREEZE"]
CHOICES = {"Voice": VOICES, "Voicing": ["Stock", "Aged", "Glass"]}
BOOLS = ["Engage", "Hold", "Bend"]


def H(name):
    return "Parameter %d" % P[name]


W, HT = 1280, 628
SS = 4
DECK_HI, DECK_LO = (38, 35, 39), (16, 15, 18)
LINE = (218, 194, 138)
TEXT = (242, 240, 234)
SOFT = (182, 168, 136)
ACCENT = (228, 164, 54)
RED = (255, 74, 32)
IVORY = (232, 228, 214)
MARGIN = 26
GAP = 22
QPAD = 6
VOICE_W = 250
VAL_H = 28
FACE_S = 72
DECK_S = 80
STOMP_S = 84
LED_SIZE = 34


def _load_json(name):
    with open(os.path.join(CHASSIS, name), encoding="utf-8") as f:
        return json.load(f)


ANCH = _load_json("anchors.json")
DECK = _load_json("deck.json")


def _pedal_right():
    a = np.asarray(Image.open(os.path.join(CHASSIS, "pedal.png")).convert("RGBA"))[..., 3]
    return int(np.nonzero((a > 200).any(axis=0))[0].max()) + 1


PX = _pedal_right() + GAP
PY = MARGIN
PW = W - MARGIN - PX
PH = HT - 2 * MARGIN
SIDE_W = (PW - 2 * 10 - 3 * 8 - VOICE_W) // 3
COL_W = [SIDE_W, VOICE_W, SIDE_W, SIDE_W]
COL_X = [PX + 10, PX + 18 + SIDE_W, PX + 26 + SIDE_W + VOICE_W, PX + 34 + 2 * SIDE_W + VOICE_W]
ROW0 = PY + 50
ROW_H = (PH - 50 - 10) // 4
TITLES = ["PEDAL", "VOICE", "OURS: BOW", "OURS: MORE"]
NAMES = {"Dry": "DRY VOL", "Effect": "EFFECT VOL", "Ctrl 1": "CTRL 1", "Ctrl 2": "CTRL 2", "Voice": "VOICE",
         "Level": "LEVEL", "Tone": "TONE", "Ensemble": "ENSEMBLE", "Attack": "ATTACK",
         "Space": "SPACE", "Spread": "SPREAD", "Hold": "FREEZE HOLD"}


def font(path, size):
    return ImageFont.truetype(path, size)


def vfont(size, wght):
    f = ImageFont.truetype(FONT_GEO, int(round(size)))
    f.set_variation_by_axes([wght])
    return f


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def downsample(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def to_img(rgb, alpha):
    a = np.dstack([np.clip(rgb, 0, 255), np.clip(alpha, 0, 1) * 255.0]).astype(np.uint8)
    return Image.fromarray(a, "RGBA")


def chassis(name):
    return Image.open(os.path.join(CHASSIS, name)).convert("RGBA")


def face_origin(name):
    c = ANCH["knobs"][name]["c"]
    return int(round(c[0])) - FACE_S // 2, int(round(c[1])) - FACE_S // 2


def face_pointer_strip(name, frames=127, sweep=300.0, dark=False):
    a_ = ANCH["knobs"][name]
    c = np.array(a_["c"])
    ex, ey = np.array(a_["ex"]) - c, np.array(a_["ey"]) - c
    ox, oy = face_origin(name)
    S = FACE_S
    col = (52, 50, 48) if dark else (250, 251, 248)
    strip = Image.new("RGBA", (S, S * frames), (0, 0, 0, 0))

    def px(rho, ang):
        v = c + ex * (rho * math.sin(ang)) + ey * (rho * math.cos(ang))
        return ((v[0] - ox) * SS, (v[1] - oy) * SS)

    wd = (2.6 if dark else 3.2) * SS
    for fi in range(frames):
        ang = math.radians(-sweep / 2 + sweep * fi / (frames - 1))
        im = Image.new("RGBA", (S * SS, S * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        p0, p1 = px(0.30, ang), px(0.90, ang)
        d.line([p0, p1], fill=rgba(col), width=int(wd))
        for q in (p0, p1):
            d.ellipse([q[0] - wd / 2, q[1] - wd / 2, q[0] + wd / 2, q[1] + wd / 2], fill=rgba(col))
        strip.paste(downsample(im, S, S), (0, fi * S))
    return strip


def pip_box():
    s = max(10.0, ANCH["pip_px"])
    xs, ys = [p[0] for p in ANCH["pips"]], [p[1] for p in ANCH["pips"]]
    l, t = int(min(xs) - s * 0.8), int(min(ys) - s * 0.8)
    return l, t, int(math.ceil(max(xs) + s * 0.8)) - l, int(math.ceil(max(ys) + s * 0.8)) - t


def pip_strip():
    l, t, w, h = pip_box()
    strip = Image.new("RGBA", (w, h * 9), (0, 0, 0, 0))
    for k, (x, y) in enumerate(ANCH["pips"]):
        im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        cx, cy = (x - l) * SS, (y - t) * SS
        r = 4.6 * SS
        d.polygon([(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)], fill=rgba(ACCENT))
        r2 = 2.1 * SS
        d.polygon([(cx, cy - r2), (cx + r2, cy), (cx, cy + r2), (cx - r2, cy)], fill=(255, 244, 200, 255))
        strip.paste(downsample(im, w, h), (0, k * h))
    return strip


def led_strip(size):
    n = size * SS
    c = n / 2.0
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) + 0.5
    r = np.hypot(x - c, y - c)
    R = n * 0.22
    g = np.clip(1.0 - r / (n * 0.5), 0, 1) ** 1.6
    glow = np.empty((n, n, 3), np.float32)
    glow[...] = (255, 96, 40)
    lit = to_img(glow, g * 0.75)
    k = np.clip(1.0 - (r / R) ** 2, 0, 1)[..., None]
    core = np.array(RED, np.float32) * (1 - k) + np.array((255, 214, 150), np.float32) * k
    lit.alpha_composite(to_img(core, R - r + 0.5))
    strip = Image.new("RGBA", (size, size * 2), (0, 0, 0, 0))
    strip.paste(downsample(lit, size, size), (0, size))
    return strip


def deck_knob_strip(kind, size, frames, sweep):
    meta = DECK["deck_knob_" + kind]
    base = downsample(chassis("deck_knob_%s.png" % kind), size, size)
    k = size / meta["res"]
    R, cy, sq, cx = meta["r"] * k * 0.80, meta["cy"] * k, meta["squash"], size / 2.0
    col = (52, 50, 48) if kind == "white" else (250, 251, 248)
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    wd = 3.0 * SS
    for fi in range(frames):
        ang = math.radians(-sweep / 2 + sweep * fi / (frames - 1))
        m = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(m)
        pts = [((cx + R * r * math.sin(ang)) * SS, (cy - R * r * math.cos(ang) * sq) * SS) for r in (0.28, 0.90)]
        d.line(pts, fill=rgba(col), width=int(wd))
        for q in pts:
            d.ellipse([q[0] - wd / 2, q[1] - wd / 2, q[0] + wd / 2, q[1] + wd / 2], fill=rgba(col))
        fr = base.copy()
        fr.alpha_composite(downsample(m, size, size))
        strip.paste(fr, (0, fi * size))
    return strip


def stomp_img(down):
    return downsample(chassis("deck_stomp_down.png" if down else "deck_stomp.png"), STOMP_S, STOMP_S)


def hold_btn_img(on, w, h):
    """Tactile illuminated Freeze Hold latch button sized to match a knob cell."""
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([4 * SS, 8 * SS, (w - 4) * SS, (h - 6) * SS], radius=12 * SS, fill=(0, 0, 0, 210))
    bg = (176, 114, 28) if on else (48, 44, 52)
    bd = ACCENT if on else (130, 120, 108)
    d.rounded_rectangle([6 * SS, 10 * SS, (w - 6) * SS, (h - 10) * SS], radius=10 * SS, fill=rgba(bg), outline=rgba(bd), width=int(2.0 * SS))
    # Status dot
    dc = (255, 240, 190) if on else (96, 90, 88)
    d.ellipse([(w / 2 - 5) * SS, 20 * SS, (w / 2 + 5) * SS, 30 * SS], fill=rgba(dc))
    d.text((w * SS / 2, (h - 24) * SS), "HOLD" if on else "LIVE", font=vfont(16 * SS, 800), fill=rgba(TEXT), anchor="mm")
    return downsample(im, w, h)


def key_img(k, on, w, h):
    S = SS
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    drop = 2 if on else 0
    d.rounded_rectangle([0, 3 * S, w * S - 1, h * S - 1], radius=9 * S, fill=(0, 0, 0, 200))
    face = (255, 250, 236) if on else IVORY
    d.rounded_rectangle([S, (1 + drop) * S, (w - 1) * S, (h - 5 + drop) * S], radius=8 * S, fill=rgba(mix(face, (148, 140, 124), 0.35)))
    d.rounded_rectangle([2 * S, (2 + drop) * S, (w - 2) * S, (h - 9 + drop) * S], radius=7 * S, fill=rgba(face))
    ink = (26, 24, 28)
    d.text((10 * S, (9 + drop) * S), str(k + 1), font=vfont(25 * S, 800), fill=rgba(ink), anchor="lt")
    # Diamond indicator top-right
    dx, dy, dr = (w - 16) * S, (18 + drop) * S, 6 * S
    d.polygon([(dx, dy - dr), (dx + dr, dy), (dx, dy + dr), (dx - dr, dy)],
              fill=rgba(ACCENT) if on else (194, 188, 174, 255))
    name = KEY_TEXT[k]
    size = 15
    while size > 10 and d.textlength(name, font=font(FONT_SEMI, size * S)) > (w - 8) * S:
        size -= 1
    d.text((w * S / 2, (h - 27 + drop) * S), name, font=font(FONT_SEMI, size * S), fill=rgba(ink), anchor="mm")
    if on:
        d.rounded_rectangle([10 * S, (h - 17 + drop) * S, (w - 10) * S, (h - 13 + drop) * S], radius=2 * S, fill=rgba(ACCENT))
    return downsample(im, w, h)


def slot_img(w, h):
    S = SS
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, S, w * S - 1, h * S - 1], radius=6 * S, fill=(255, 244, 210, 52))
    d.rounded_rectangle([0, 0, w * S - 1, h * S - 1 - S], radius=6 * S, fill=(0, 0, 0, 255))
    d.rounded_rectangle([S, 2 * S, w * S - 1 - S, h * S - 1 - 2 * S], radius=5 * S, fill=(8, 8, 9, 255))
    return downsample(im, w, h)


def desk():
    return chassis("desk.png")


def deck_panel():
    w, h = PW, PH
    t = np.linspace(0, 1, h, dtype=np.float32)[:, None, None]
    a = np.array(DECK_HI, np.float32) * (1 - t) + np.array(DECK_LO, np.float32) * t
    im = Image.fromarray(np.broadcast_to(a, (h, w, 3)).astype(np.uint8), "RGB").convert("RGBA")
    big = Image.new("RGBA", (w * 2, h * 2), (0, 0, 0, 0))
    ImageDraw.Draw(big).rounded_rectangle([0, 0, w * 2 - 1, h * 2 - 1], radius=36, outline=(255, 240, 200, 76), width=4)
    im.alpha_composite(downsample(big, w, h))
    m = Image.new("L", (w * 2, h * 2), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * 2 - 1, h * 2 - 1], radius=36, fill=255)
    im.putalpha(downsample(m, w, h))
    return im


def lay_panel(im, pan, x, y):
    a = pan.getchannel("A")
    for dx, dy, blur, alpha in ((2, 3, 2.5, 150), (7, 10, 13, 115)):
        sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
        sh.paste((18, 10, 4, alpha), (x + dx, y + dy), a)
        im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur)))
    im.alpha_composite(pan, (x, y))


def draw_emblem(d, cx, cy):
    """Subtle violin-strings & record-groove emblem in the free 4th slot of column 4."""
    col = rgba(SOFT)
    for r in (26, 20, 14, 6):
        d.ellipse([(cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS], outline=col, width=int(1.4 * SS))
    for k in (-9, -3, 3, 9):
        d.line([((cx + k) * SS, (cy - 32) * SS), ((cx + k) * SS, (cy + 32) * SS)], fill=rgba(LINE, 180), width=int(1.2 * SS))


def draw_pedal_tab():
    im = desk()
    lay_panel(im, deck_panel(), PX, PY)
    big = Image.new("RGBA", (W * SS, HT * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    for c, title in enumerate(TITLES):
        x0, w = COL_X[c], COL_W[c]
        d.rounded_rectangle([x0 * SS, (PY + 10) * SS, (x0 + w) * SS, (PY + PH - 10) * SS], radius=12 * SS,
                            outline=rgba(LINE, 115), width=int(1.6 * SS))
        size = 17
        while size > 13 and d.textlength(title, font=vfont(size * SS, 800)) > (w - 14) * SS:
            size -= 1
        d.text(((x0 + w / 2) * SS, (PY + 29) * SS), title, font=vfont(size * SS, 800), fill=rgba(TEXT), anchor="mm")
    fn = vfont(15 * SS, 700)
    for wd in face_widgets():
        if wd["kind"] == "knob":
            n, sweep = (9, G.VOICE_SWEEP) if wd["frames"] == 9 else (11, 300.0)
            for k in range(n):
                ang = math.radians(-sweep / 2 + sweep * k / (n - 1))
                pts = [((wd["cx"] + r * math.sin(ang)) * SS, (wd["cy"] - r * math.cos(ang)) * SS) for r in (35.5, 39.5)]
                d.line(pts, fill=rgba(SOFT, 210), width=int(1.6 * SS))
            d.text((wd["cx"] * SS, wd["name_y"] * SS), NAMES[wd["param"]], font=fn, fill=rgba(TEXT), anchor="mm")
        elif wd["kind"] == "hold_btn":
            d.text((wd["cx"] * SS, wd["name_y"] * SS), NAMES[wd["param"]], font=fn, fill=rgba(TEXT), anchor="mm")
    cx = COL_X[3] + COL_W[3] // 2
    top = ROW0 + 3 * ROW_H
    draw_emblem(d, cx, top + 38)
    for k, t in enumerate(("AUTO & MANUAL", "FREEZE PADS")):
        d.text((cx * SS, (top + 88 + k * 17) * SS), t, font=vfont(13 * SS, 600), fill=rgba(SOFT), anchor="mm")
    im.alpha_composite(downsample(big, W, HT))
    for wd in face_widgets():
        if wd.get("val"):
            x, y, w = wd["val"]
            im.alpha_composite(slot_img(w, VAL_H), (x, y))
    im.alpha_composite(chassis("pedal.png"))
    return im


def face_widgets():
    wg = []
    for n in ("Dry", "Effect", "Ctrl 1", "Ctrl 2", "Voice"):
        x, y = face_origin(n)
        wg.append(dict(kind="pedal_knob", param=n, x=x, y=y, size=FACE_S, strip="face_%s.png" % n.lower().replace(" ", ""),
                       frames=9 if n == "Voice" else 127))
    l, t, w, h = pip_box()
    wg.append(dict(kind="strip", param="Voice", x=l, y=t, w=w, h=h, strip="pips.png", frames=9, name="pips"))
    lc = ANCH["led"]["c"]
    wg.append(dict(kind="strip", param="Engage", x=int(round(lc[0])) - LED_SIZE // 2, y=int(round(lc[1])) - LED_SIZE // 2,
                   w=LED_SIZE, h=LED_SIZE, strip="led_red.png", frames=2, name="led"))
    fc = ANCH["footswitch"]["c"]
    wg.append(dict(kind="stomp_pedal", param="Engage", x=int(round(fc[0])) - 40, y=int(round(fc[1])) - 32, w=80, h=76))

    def cell(p, c, row):
        x = COL_X[c] + COL_W[c] // 2
        top = ROW0 + row * ROW_H
        vw = 150 if c == 1 else min(96, COL_W[c] - 24)
        wg.append(dict(kind="knob", param=p, cx=x, cy=top + DECK_S // 2, size=DECK_S,
                       strip="deck_voice.png" if p == "Voice" else "deck_knob.png", frames=9 if p == "Voice" else 127,
                       name_y=top + DECK_S + 8, val=(x - vw // 2, top + DECK_S + 18, vw), vw=vw))

    for row, p in enumerate(("Dry", "Effect", "Ctrl 1", "Ctrl 2")):
        cell(p, 0, row)
    cell("Voice", 1, 0)
    kw, kh = (VOICE_W - 2 * 8 - 2 * 6) // 3, (2 * ROW_H - 3 * 6) // 3
    for k in range(9):
        wg.append(dict(kind="key", param="Voice", idx=k, n=9, x=COL_X[1] + 8 + (k % 3) * (kw + 6),
                       y=ROW0 + ROW_H + 4 + (k // 3) * (kh + 6), w=kw, h=kh, img="key_v%d" % k))
    ex = COL_X[1] + VOICE_W // 2
    top = ROW0 + 3 * ROW_H
    wg.append(dict(kind="stomp", param="Engage", x=ex - STOMP_S // 2, y=top - 2, w=STOMP_S, h=STOMP_S,
                   val=(ex - 75, top + DECK_S + 18, 150), vw=150))
    for row, p in enumerate(("Level", "Tone", "Ensemble", "Attack")):
        cell(p, 2, row)
    for row, p in enumerate(("Space", "Spread")):
        cell(p, 3, row)
    # Slot 3 of column 4: Freeze Hold latch toggle button (same height as knob cell so Q-Link frame stays balanced!)
    hx = COL_X[3] + COL_W[3] // 2
    htop = ROW0 + 2 * ROW_H
    hvw = min(96, COL_W[3] - 24)
    wg.append(dict(kind="hold_btn", param="Hold", cx=hx, x=hx - DECK_S // 2, y=htop, w=DECK_S, h=DECK_S,
                   name_y=htop + DECK_S + 8, val=(hx - hvw // 2, htop + DECK_S + 18, hvw), vw=hvw))
    return wg


FONT_NAME = "Titillium Web"


def label(kind, colour, height, just="horizontallyCentred verticallyCentred", style="SemiBold"):
    return Obj([("version", 1),
                ("textStyle", obj(("version", 1),
                                  ("font", obj(("version", 1), ("name", FONT_NAME), ("style", style), ("height", float(height)))),
                                  ("colour", colour), ("justification", just), ("case", "Original"))),
                ("type", kind), ("handleName", "Data")])


def value_label():
    return label("Value", argb(TEXT), 22.0)


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", "ffffffff"),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def acts(overlay="knob overlay"):
    return [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", overlay),
            action("Enter Pressed", "Show Overlay", "Data", overlay)]


def knob_cell_def(wd):
    w, size = wd["vw"], wd["size"]
    cw = max(w, size)
    children = [focus_child(cw, size + 18 + VAL_H),
                entry("knob", "Knob", knob_filmstrip_data(wd["strip"], wd["frames"]), "%d 0 %d %d" % ((cw - size) // 2, size, size),
                      "No", "Show", "Always"),
                entry("value", "Label", value_label(), "%d %d %d %d" % ((cw - w) // 2, size + 18, w, VAL_H), "No", "Show", "Always")]
    return component_definition(acts(), children, "00000000")


def pedal_knob_def(wd):
    s = wd["size"]
    children = [focus_child(s, s),
                entry("knob", "Knob", knob_filmstrip_data(wd["strip"], wd["frames"]), "0 0 %d %d" % (s, s), "No", "Show", "Always")]
    return component_definition(acts(), children, "00000000")


def cell_name(wd):
    if wd["kind"] == "pedal_knob":
        return "pedal_%s" % wd["param"].lower().replace(" ", "")
    return "cell_%s_%d" % (wd["strip"].split(".")[0], wd["vw"])


def widget_box(wd):
    if wd["kind"] == "knob":
        cw = max(wd["vw"], wd["size"])
        return wd["cx"] - cw // 2, wd["cy"] - wd["size"] // 2, cw, wd["size"] + 18 + VAL_H
    if wd["kind"] == "pedal_knob":
        return wd["x"], wd["y"], wd["size"], wd["size"]
    return wd["x"], wd["y"], wd["w"], wd["h"]


def box_str(b):
    return "%d %d %d %d" % tuple(b)


def bank_params(c):
    return [["Dry", "Effect", "Ctrl 1", "Ctrl 2"], ["Voice", "Engage"], ["Level", "Tone", "Ensemble", "Attack"], ["Space", "Spread", "Hold"]][c]


def qrect(c):
    boxes = []
    for wd in face_widgets():
        if wd["param"] in bank_params(c) and wd["kind"] in ("knob", "key", "stomp", "hold_btn"):
            boxes.append(widget_box(wd))
            if wd["kind"] in ("stomp", "hold_btn"):
                x, y, w = wd["val"]
                boxes.append((x, y, w, VAL_H))
    mid = COL_X[c] + COL_W[c] // 2
    half = max(mid - min(b[0] for b in boxes), max(b[0] + b[2] for b in boxes) - mid) + QPAD
    t = min(b[1] for b in boxes) - QPAD
    btm = max(b[1] + b[3] for b in boxes) + QPAD
    return "%d %d %d %d" % (mid - half, t, 2 * half, btm - t)


def build_tui(widgets, cell_defs):
    defs = list(cell_defs.items())
    bgc = "ff5e4330"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), "ff1c1816")))

    ch = []
    for wd in widgets:
        p = wd["param"]
        remap = [("Data", H(p))]
        k = wd["kind"]
        if k in ("knob", "pedal_knob"):
            ch.append(entry(p if k == "knob" else p + " pedal", cell_name(wd), obj(("version", 1), ("handleName", "Data")),
                            box_str(widget_box(wd)), "Yes", "Hide", "Always", remap=remap))
        elif k == "key":
            ch.append(entry("%s %d" % (p, wd["idx"]), "Button", button_data(wd["img"] + "_on.png", wd["img"] + "_off.png", wd["idx"], wd["n"]),
                            box_str(widget_box(wd)), "No", "Hide", "Always", remap=remap))
        elif k == "stomp":
            ch.append(entry(p, "Button", button_data("stomp_on.png", "stomp_off.png", 1, 1), box_str(widget_box(wd)),
                            "Yes", "Hide", "Always", remap=remap))
            x, y, w = wd["val"]
            ch.append(entry(p + " value", "Label", value_label(), "%d %d %d %d" % (x, y, w, VAL_H), "No", "Hide", "Always", remap=remap))
        elif k == "hold_btn":
            ch.append(entry(p, "Button", button_data("hold_on.png", "hold_off.png", 1, 1), box_str(widget_box(wd)),
                            "Yes", "Hide", "Always", remap=remap))
            x, y, w = wd["val"]
            ch.append(entry(p + " value", "Label", value_label(), "%d %d %d %d" % (x, y, w, VAL_H), "No", "Hide", "Always", remap=remap))
        elif k == "stomp_pedal":
            ch.append(entry(p + " pedal", "Button", button_data("clear.png", "clear.png", 1, 1), box_str(widget_box(wd)),
                            "Yes", "Hide", "Always", remap=remap))
        elif k == "strip":
            strip = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", wd["strip"]),
                        ("numFrames", wd["frames"]), ("handleName", "Data"))
            ch.append(entry(wd["name"], "Image", strip, box_str(widget_box(wd)), "No", "Hide", "Always", remap=remap))

    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], ch, bgc, bg_image="bg_pedal.png")),
                ("qlinkBoundsData", [qrect(c) for c in range(4)]))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff1c1816", bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H("Engage")), ("value", ["Bypassed", "Engaged"])),
                     obj(("key", H("Hold")), ("value", ["Live", "Frozen"])),
                     obj(("key", H("Bend")), ("value", ["Off", "On"]))]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(groups):
        m = {}
        for c, params in enumerate(groups):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    face = [bank_params(c) for c in range(4)]
    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(face))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    prog = qmap([["Dry", "Effect", "Ctrl 1", "Ctrl 2"], ["Voice", "Tone", "Ensemble", "Attack"], ["Level", "Space", "Spread", "Hold"]])
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", prog))


DEMO = {"Level": 24, "Dry": 50, "Effect": 75, "Ctrl 1": 55, "Ctrl 2": 42, "Voice": 0, "Engage": 1,
        "Tone": 50, "Ensemble": 55, "Attack": 28, "Space": 38, "Spread": 65, "Hold": 0}
DEMO_TEXT = {"Level": "+0.0 dB", "Dry": "50 %", "Effect": "75 %", "Ctrl 1": "55 %", "Ctrl 2": "42 %", "Voice": "Symphonic",
             "Engage": "Engaged", "Tone": "Flat", "Ensemble": "55 %", "Attack": "63 ms", "Space": "38 %", "Spread": "65 %", "Hold": "Live"}


def norm_of(p):
    if p in CHOICES:
        return DEMO.get(p, 0) / max(1, len(CHOICES[p]) - 1)
    if p in BOOLS:
        return float(DEMO.get(p, 0))
    if p == "Level":
        return 24 / 36.0
    return DEMO.get(p, 0) / 100.0


def frame(img, k, frames):
    hh = img.height // frames
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def render_preview(bg, widgets, assets, qr=None):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    vf = font(FONT_SEMI, 22)

    def value(p, box):
        x, y, w = box
        d.text((x + w / 2, y + VAL_H / 2), DEMO_TEXT.get(p, ""), font=vf, fill=rgba(TEXT), anchor="mm")

    for wd in widgets:
        p, k = wd["param"], wd["kind"]
        if k in ("knob", "pedal_knob"):
            fr = frame(assets[wd["strip"]], int(round(norm_of(p) * (wd["frames"] - 1))), wd["frames"])
            x, y = (wd["x"], wd["y"]) if k == "pedal_knob" else (wd["cx"] - wd["size"] // 2, wd["cy"] - wd["size"] // 2)
            im.alpha_composite(fr, (x, y))
            if k == "knob":
                value(p, wd["val"])
        elif k == "key":
            on = int(DEMO.get(p, 0)) == wd["idx"]
            im.alpha_composite(assets[wd["img"] + ("_on.png" if on else "_off.png")], (wd["x"], wd["y"]))
        elif k == "stomp":
            im.alpha_composite(assets["stomp_on.png" if DEMO.get(p, 0) else "stomp_off.png"], (wd["x"], wd["y"]))
            value(p, wd["val"])
        elif k == "hold_btn":
            im.alpha_composite(assets["hold_on.png" if DEMO.get(p, 0) else "hold_off.png"], (wd["x"], wd["y"]))
            value(p, wd["val"])
        elif k == "strip":
            im.alpha_composite(frame(assets[wd["strip"]], int(DEMO.get(p, 0)), wd["frames"]), (wd["x"], wd["y"]))
    if qr:
        x, y, w, h = map(int, qr.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        for i, (a, b) in enumerate(zip(names, PARAMS)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", expects "%s"' % (i, a, b))
        sys.exit("make_skin: param count mismatch (%d vs %d)" % (len(names), len(PARAMS)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    for n in ("Dry", "Effect", "Ctrl 1", "Ctrl 2"):
        save("face_%s.png" % n.lower().replace(" ", ""), face_pointer_strip(n))
    save("face_voice.png", face_pointer_strip("Voice", frames=9, sweep=G.VOICE_SWEEP, dark=True))
    save("pips.png", pip_strip())
    save("led_red.png", led_strip(LED_SIZE))
    save("clear.png", Image.new("RGBA", (80, 76), (0, 0, 0, 0)))
    save("deck_knob.png", deck_knob_strip("black", DECK_S, 127, 300.0))
    save("deck_voice.png", deck_knob_strip("white", DECK_S, 9, G.VOICE_SWEEP))
    save("stomp_off.png", stomp_img(False))
    save("stomp_on.png", stomp_img(True))
    save("hold_off.png", hold_btn_img(False, DECK_S, DECK_S))
    save("hold_on.png", hold_btn_img(True, DECK_S, DECK_S))
    for wd in face_widgets():
        if wd["kind"] == "key":
            for on in (0, 1):
                save(wd["img"] + ("_on.png" if on else "_off.png"), key_img(wd["idx"], on, wd["w"], wd["h"]))

    bg_pedal = draw_pedal_tab().convert("RGBA")
    bg_pedal.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)

    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cell_defs = {}
    for wd in face_widgets():
        if wd["kind"] == "knob":
            cell_defs.setdefault(cell_name(wd), knob_cell_def(wd))
        elif wd["kind"] == "pedal_knob":
            cell_defs[cell_name(wd)] = pedal_knob_def(wd)
    tui = build_tui(face_widgets(), cell_defs)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(tui) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        render_preview(bg_pedal, face_widgets(), assets, qrect(0)).convert("RGB").save(os.path.join(a.preview, "Stringz - PEDAL.png"))
        for c in range(1, 4):
            render_preview(bg_pedal, face_widgets(), assets, qrect(c)).convert("RGB").save(os.path.join(a.preview, "Stringz - PEDAL bank %d.png" % (c + 1)))
        render_preview(bg_pedal, face_widgets(), assets, None).convert("RGB").save(os.path.join(a.preview, "Stringz - PEDAL (clean).png"))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Stringz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
