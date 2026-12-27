"""Stringz: flat print for the 3D pedal's top face, painted from code (no photos, no third-party art).

    python tools/face_paint.py -> tools/chassis/face.png

White powder-coat outer margin around a black faceplate with cream-gold border and rules, mahogany violin woodgrain on
the left, curved purfling scrollwork, muted lavender sunburst fans in all four corners, four vertical gold strings
behind a tall white-outlined f-hole S + 9, vinyl record grooves in the tailpiece arch, our stringz / ensemble wordmark,
the ruled 1..9 voice list, and the Greasy.wtf mark (tools/gc_mark.py).
"""
import math
import os

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

import face_geom as G
import gc_mark

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_GEO = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
FONT_JURA = os.path.join(HERE, "fonts", "Jura-VF.ttf")
OUT = os.path.join(HERE, "chassis")

PS = 5
FACE_BG = (17, 16, 18)
WHITE = (242, 240, 234)
GOLD = (218, 194, 138)
GOLD_DIM = (168, 148, 102)
MAHOGANY = (118, 48, 22)
MAHOGANY_DK = (48, 16, 8)
MAHOGANY_HI = (176, 86, 38)
COPPER = (196, 98, 46)
LAVENDER = (140, 118, 164)
STRING_GOLD = (212, 184, 122)

LIST_TEXT = ["SYMPHONIC", "POLY 80S", "PCM", "FLOPPY", "ENSEMBLE", "ANALOG STR", "ORCH FREEZE", "SYNTH FREEZE", "VOX FREEZE"]


def vfont(path, size, wght=None):
    f = ImageFont.truetype(path, int(round(size)))
    if wght is not None:
        f.set_variation_by_axes([wght])
    return f


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def draw_woodgrain(im, bx0, by0, bx1, by1):
    """Rich procedural mahogany violin woodgrain on the left side of the faceplate."""
    w, h = im.size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / PS
    v = yy / PS
    # Organic vertical grain waves with subtle curl
    warp = 8.0 * np.sin(v * 0.035) + 4.5 * np.sin(u * 0.09 + v * 0.018) + 2.5 * np.cos(v * 0.08 - u * 0.04)
    g1 = 0.5 + 0.5 * np.sin((u + warp) * 0.62)
    g2 = 0.5 + 0.5 * np.sin((u * 1.9 - warp * 0.7) * 0.85 + 1.3)
    grain = np.clip(0.65 * g1 + 0.35 * g2, 0.0, 1.0)
    grain = grain ** 1.35

    # Mask: left half with contoured violin-body edge receding cleanly before the 9's strings
    edge = 228.0 + 14.0 * np.sin((v - 180.0) * 0.014) - 18.0 * np.exp(-((v - 340.0) / 140.0) ** 2)
    mask = np.clip((edge - u) / 6.0, 0.0, 1.0)
    # Keep inside faceplate inset
    inside = ((u >= bx0 + 6) & (u <= bx1 - 6) & (v >= by0 + 6) & (v <= by1 - 6)).astype(np.float32)
    # Fade softly near top/bottom borders
    fade_v = np.clip((v - (by0 + 18)) / 26.0, 0.0, 1.0) * np.clip(((by1 - 54) - v) / 36.0, 0.0, 1.0)
    alpha = mask * inside * fade_v * 0.88

    c_lo = np.array(MAHOGANY_DK, np.float32)
    c_mid = np.array(MAHOGANY, np.float32)
    c_hi = np.array(MAHOGANY_HI, np.float32)
    col = np.where(grain[..., None] < 0.65,
                   c_lo + (c_mid - c_lo) * (grain[..., None] / 0.65),
                   c_mid + (c_hi - c_mid) * ((grain[..., None] - 0.65) / 0.35))
    lay = np.dstack([np.clip(col, 0, 255), np.clip(alpha * 255.0, 0, 255)]).astype(np.uint8)
    im.alpha_composite(Image.fromarray(lay, "RGBA"))


def draw_corner_fans(im, bx0, by0, bx1, by1):
    """Muted lavender radial sunburst fans tucked inside all four corners (STRING9 motif)."""
    lay = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay, "RGBA")
    corners = [
        (bx0 + 4, by0 + 4, 0, 90, 92),
        (bx1 - 4, by0 + 4, 90, 180, 92),
        (bx0 + 4, by1 - 4, 270, 360, 102),
        (bx1 - 4, by1 - 4, 180, 270, 102),
    ]
    for cx, cy, a0, a1, rad in corners:
        for k in range(28):
            ang = math.radians(a0 + (a1 - a0) * k / 27.0)
            x2 = cx + math.cos(ang) * rad
            y2 = cy + math.sin(ang) * rad
            d.line([(cx * PS, cy * PS), (x2 * PS, y2 * PS)], fill=rgba(LAVENDER, 145), width=int(1.6 * PS))
    # Clip to inner rounded rectangle
    clip = Image.new("L", im.size, 0)
    ImageDraw.Draw(clip).rounded_rectangle([(bx0 + 4) * PS, (by0 + 4) * PS, (bx1 - 4) * PS, (by1 - 4) * PS],
                                           radius=24 * PS, fill=255)
    lay.putalpha(ImageChops.multiply(lay.getchannel("A"), clip))
    im.alpha_composite(lay)


def draw_purfling_and_record_arch(im):
    """Curved violin scrollwork purfling + our GreasyCratez spin: vinyl record grooves in the tailpiece arch."""
    lay = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay, "RGBA")
    # Decorative curved violin bout scrolls near top & bottom
    d.arc([22 * PS, 92 * PS, 154 * PS, 210 * PS], 200, 345, fill=rgba(COPPER, 220), width=int(3.2 * PS))
    d.arc([28 * PS, 98 * PS, 148 * PS, 204 * PS], 205, 340, fill=rgba(GOLD, 210), width=int(1.5 * PS))
    d.arc([314 * PS, 94 * PS, 466 * PS, 212 * PS], 195, 340, fill=rgba(COPPER, 210), width=int(3.0 * PS))
    d.arc([320 * PS, 100 * PS, 460 * PS, 206 * PS], 200, 335, fill=rgba(GOLD, 200), width=int(1.4 * PS))

    # Lower-left vinyl-grooved violin tailpiece arch (our GreasyCratez spin)
    cx, cy = 152, 514
    for r in range(32, 92, 5):
        col = GOLD if r in (32, 87) else (COPPER if r % 10 == 2 else (142, 74, 42))
        w = 2.4 if r in (32, 87) else 1.15
        d.arc([(cx - r) * PS, (cy - r) * PS, (cx + r) * PS, (cy + r) * PS], 206, 334, fill=rgba(col, 220), width=int(w * PS))
    # Subtle spindle notch at center of the record arch
    d.arc([(cx - 16) * PS, (cy - 16) * PS, (cx + 16) * PS, (cy + 16) * PS], 210, 330, fill=rgba(GOLD, 235), width=int(1.8 * PS))
    # Lower-right purfling flourish
    d.arc([346 * PS, 444 * PS, 476 * PS, 574 * PS], 20, 128, fill=rgba(COPPER, 210), width=int(2.8 * PS))
    d.arc([352 * PS, 450 * PS, 470 * PS, 568 * PS], 24, 124, fill=rgba(GOLD, 200), width=int(1.3 * PS))
    im.alpha_composite(lay)


def outline_mask(m, outer_r=2.5, inner_r=1.3):
    """Fast, buttery anti-aliased stroke around a binary mask."""
    dil = m.filter(ImageFilter.GaussianBlur(outer_r * PS)).point(lambda v: 0 if v < 46 else (255 if v > 96 else int((v - 46) * 255 / 50)))
    ero = m.filter(ImageFilter.GaussianBlur(inner_r * PS)).point(lambda v: 0 if v < 168 else (255 if v > 218 else int((v - 168) * 255 / 50)))
    return ImageChops.subtract(dil, ero)


def draw_strings_and_hero(im):
    """Four vertical golden violin strings + sleek violin f-hole S & tall 9 + stringz wordmark."""
    d = ImageDraw.Draw(im, "RGBA")
    for k, sx in enumerate((224, 235, 246, 257)):
        w = (1.6 - k * 0.16) * PS
        d.line([(sx * PS, 102 * PS), (sx * PS, 466 * PS)], fill=rgba(STRING_GOLD, 215), width=max(2, int(w)))

    # Tall white-outlined 9 (LED sits inside upper loop at (241, 268)) — solid clean sweeping lower hook
    nx0, nx1 = 212, 270
    ny0, ny1 = 222, 418
    m9 = Image.new("L", im.size, 0)
    dm = ImageDraw.Draw(m9)
    dm.rounded_rectangle([nx0 * PS, ny0 * PS, nx1 * PS, 330 * PS], radius=29 * PS, fill=255)
    dm.rounded_rectangle([246 * PS, 265 * PS, nx1 * PS, ny1 * PS], radius=14 * PS, fill=255)
    dm.rounded_rectangle([nx0 * PS, 378 * PS, nx1 * PS, ny1 * PS], radius=20 * PS, fill=255)
    # Hollow inner bowl around LED & open left waist
    dm.rounded_rectangle([(nx0 + 18) * PS, (ny0 + 18) * PS, (nx1 - 18) * PS, (330 - 18) * PS], radius=14 * PS, fill=0)
    dm.rounded_rectangle([(nx0 - 4) * PS, 330 * PS, 246 * PS, 378 * PS], radius=6 * PS, fill=0)

    body9 = Image.new("RGBA", im.size, (18, 16, 20, 185))
    body9.putalpha(ImageChops.multiply(m9, Image.new("L", im.size, 185)))
    im.alpha_composite(body9)
    out9 = Image.new("RGBA", im.size, rgba(WHITE))
    out9.putalpha(outline_mask(m9))
    im.alpha_composite(out9)

    # Graceful open italic violin 'S' curve on the left (104..200, 222..418)
    ms = Image.new("L", im.size, 0)
    ds = ImageDraw.Draw(ms)
    # Smooth cubic spline points tracing an iconic open italic S ribbon
    s_spine = [
        (192, 246), (176, 232), (148, 232), (126, 246), (120, 268),
        (134, 292), (168, 316), (186, 344), (184, 374), (166, 398),
        (138, 404), (112, 392), (104, 376)
    ]
    r_sw = 14.5 * PS
    for i in range(len(s_spine) - 1):
        p0, p1 = s_spine[i], s_spine[i + 1]
        ds.line([(p0[0] * PS, p0[1] * PS), (p1[0] * PS, p1[1] * PS)], fill=255, width=int(2 * r_sw))
    for px, py in s_spine:
        ds.ellipse([px * PS - r_sw, py * PS - r_sw, px * PS + r_sw, py * PS + r_sw], fill=255)
    # Violin f-hole terminal accent dots at top-right & bottom-left ends
    ds.ellipse([180 * PS, 234 * PS, 204 * PS, 258 * PS], fill=255)
    ds.ellipse([96 * PS, 366 * PS, 120 * PS, 390 * PS], fill=255)

    bodyS = Image.new("RGBA", im.size, (18, 16, 20, 220))
    bodyS.putalpha(ImageChops.multiply(ms, Image.new("L", im.size, 220)))
    im.alpha_composite(bodyS)
    outS = Image.new("RGBA", im.size, rgba(WHITE))
    outS.putalpha(outline_mask(ms))
    im.alpha_composite(outS)
    # Subtle lavender inner sheen along the S
    innS = outline_mask(ms.filter(ImageFilter.GaussianBlur(3.2 * PS)).point(lambda v: 255 if v > 180 else 0), 0.7, 0.7)
    lavS = Image.new("RGBA", im.size, rgba(LAVENDER, 195))
    lavS.putalpha(innS)
    im.alpha_composite(lavS)

    # Wordmark plaque cleanly knocked out across the waist of the S
    d.rounded_rectangle([54 * PS, 298 * PS, 204 * PS, 356 * PS], radius=8 * PS, fill=(17, 16, 18, 240),
                        outline=rgba(GOLD_DIM, 145), width=int(1.2 * PS))
    d.text((129 * PS, 319 * PS), "stringz", font=vfont(FONT_JURA, 34 * PS, 700), fill=rgba(WHITE), anchor="mm")
    d.text((129 * PS, 345 * PS), "ensemble", font=vfont(FONT_JURA, 21 * PS, 600), fill=rgba(GOLD), anchor="mm")


def draw_text_rot90(im, xy, s, fnt, colour):
    pad = 8 * PS
    asc, desc = fnt.getmetrics()
    w = int(fnt.getlength(s)) + 2 * pad
    h = asc + desc + 2 * pad
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).text((pad, pad + asc), s, font=fnt, fill=255, anchor="ls")
    m = m.rotate(90, expand=True, resample=Image.BICUBIC)
    lay = Image.new("RGBA", m.size, rgba(colour))
    lay.putalpha(m)
    im.alpha_composite(lay, (int(xy[0] * PS - m.width // 2), int(xy[1] * PS - m.height // 2)))


def paint():
    W, H = G.FW, G.FH
    im = Image.new("RGBA", (W * PS, H * PS), G.ENAMEL + (255,))
    d = ImageDraw.Draw(im, "RGBA")

    # Black inset faceplate with cream-gold border
    bx0, by0, bx1, by1 = 18, 18, W - 18, H - 18
    d.rounded_rectangle([bx0 * PS, by0 * PS, bx1 * PS, by1 * PS], radius=28 * PS, fill=rgba(FACE_BG))
    draw_woodgrain(im, bx0, by0, bx1, by1)
    draw_corner_fans(im, bx0, by0, bx1, by1)
    draw_purfling_and_record_arch(im)

    # Outer cream-gold keyline
    d = ImageDraw.Draw(im, "RGBA")
    d.rounded_rectangle([(bx0 + 6) * PS, (by0 + 6) * PS, (bx1 - 6) * PS, (by1 - 6) * PS],
                        radius=24 * PS, outline=rgba(GOLD), width=int(2.4 * PS))

    # Side jack labels breaking the keyline cleanly
    f_side = vfont(FONT_GEO, 14 * PS, 800)
    for x, y, s, col in ((bx0 + 6, 294, "DRY", GOLD), (bx0 + 6, 386, "OUTPUT", WHITE),
                         (bx0 + 6, 478, "EFFECT", GOLD), (bx1 - 6, 394, "INPUT", WHITE)):
        d.rectangle([(x - 9) * PS, (y - 34) * PS, (x + 9) * PS, (y + 34) * PS], fill=rgba(FACE_BG))
        draw_text_rot90(im, (x, y), s, f_side, col)

    # 9V center-negative power icon at top center
    py = 40
    d.text((226 * PS, py * PS), "9V", font=vfont(FONT_GEO, 15 * PS, 800), fill=rgba(WHITE), anchor="rm")
    d.ellipse([236 * PS, (py - 8) * PS, 252 * PS, (py + 8) * PS], outline=rgba(WHITE), width=int(2.0 * PS))
    d.ellipse([241 * PS, (py - 3) * PS, 247 * PS, (py + 3) * PS], fill=rgba(WHITE))
    d.line([(230 * PS, py * PS), (236 * PS, py * PS)], fill=rgba(WHITE), width=int(1.8 * PS))
    d.text((259 * PS, py * PS), "+", font=vfont(FONT_GEO, 15 * PS, 800), fill=rgba(WHITE), anchor="lm")

    draw_strings_and_hero(im)

    # Knob names under the 4 top knobs
    d = ImageDraw.Draw(im, "RGBA")
    fb, fg = vfont(FONT_GEO, 17 * PS, 800), vfont(FONT_GEO, 17 * PS, 700)
    xs = [G.KNOBS[n][0] for n in ("Dry", "Effect", "Ctrl 1", "Ctrl 2")]
    ly = G.NAME_V
    for x0, x1 in ((xs[0] - 28, xs[1] + 34), (xs[2] - 36, xs[2] + 36), (xs[3] - 36, xs[3] + 36)):
        d.rounded_rectangle([x0 * PS, (ly - 12) * PS, x1 * PS, (ly + 12) * PS], radius=5 * PS, fill=(17, 16, 18, 215))
    d.text((xs[0] * PS, ly * PS), "DRY", font=fg, fill=rgba(GOLD), anchor="mm")
    d.text((((xs[0] + xs[1]) / 2.0) * PS, ly * PS), "VOL", font=fb, fill=rgba(WHITE), anchor="mm")
    d.text((xs[1] * PS, ly * PS), "EFFECT", font=fg, fill=rgba(GOLD), anchor="mm")
    d.text((xs[2] * PS, ly * PS), "CTRL 1", font=fb, fill=rgba(WHITE), anchor="mm")
    d.text((xs[3] * PS, ly * PS), "CTRL 2", font=fb, fill=rgba(WHITE), anchor="mm")

    # Voice rotary selector numerals 1..9
    fnum = vfont(FONT_GEO, 15.5 * PS, 800)
    for k in range(9):
        ang = math.radians(-90 - G.VOICE_SWEEP / 2 + G.VOICE_SWEEP / 8 * k)
        tx = G.VOICE_C[0] + math.cos(ang) * G.VOICE_NUM_R
        ty = G.VOICE_C[1] + math.sin(ang) * G.VOICE_NUM_R
        d.text((tx * PS, ty * PS), str(k + 1), font=fnum, fill=rgba(WHITE), anchor="mm")

    # Ruled 1..9 voice list with dark translucent backing so rows 8-9 pop cleanly over corner fan
    d.rounded_rectangle([(G.LIST_U - 6) * PS, (G.LIST_V - 4) * PS, (G.LIST_U + G.LIST_W + 4) * PS, (G.LIST_V + 9 * G.LIST_PITCH + 2) * PS],
                        radius=6 * PS, fill=(17, 16, 18, 224))
    flist = vfont(FONT_GEO, 14.5 * PS, 700)
    fnum_l = vfont(FONT_GEO, 14.5 * PS, 800)
    for k, name in enumerate(LIST_TEXT):
        y0 = G.LIST_V + k * G.LIST_PITCH
        yc = y0 + G.LIST_H * 0.46
        d.text(((G.LIST_U + 8) * PS, yc * PS), str(k + 1), font=fnum_l, fill=rgba(GOLD), anchor="mm")
        d.text(((G.LIST_U + 22) * PS, yc * PS), name, font=flist, fill=rgba(WHITE), anchor="lm")
        px, py_ = G.PIPS[k]
        d.polygon([(px * PS, (py_ - 3.6) * PS), ((px + 3.6) * PS, py_ * PS), (px * PS, (py_ + 3.6) * PS), ((px - 3.6) * PS, py_ * PS)],
                  fill=rgba(GOLD_DIM, 110))
        d.line([(G.LIST_U * PS, (y0 + G.LIST_H - 1.5) * PS), ((G.LIST_U + G.LIST_W - 4) * PS, (y0 + G.LIST_H - 1.5) * PS)],
               fill=rgba(GOLD_DIM, 175), width=int(1.0 * PS))

    # Greasy.wtf mark (family logo via tools/gc_mark.py) + tagline cleanly inside bottom border
    cx0 = W / 2.0
    m = gc_mark.mask(int(G.MARK_W * PS))
    lay = Image.new("RGBA", m.size, rgba(WHITE))
    lay.putalpha(m)
    im.alpha_composite(lay, (int((cx0 - G.MARK_W / 2.0) * PS), int(G.MARK_V * PS)))
    d = ImageDraw.Draw(im, "RGBA")
    d.text((cx0 * PS, G.TAG_V * PS), "CRATE-DUG FILTH  \u00b7  MADE FOR MPC",
           font=vfont(FONT_GEO, 11.5 * PS, 600), fill=rgba(GOLD), anchor="mm")

    return im.convert("RGB")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    paint().save(os.path.join(OUT, "face.png"))
    print("face_paint: tools/chassis/face.png")
