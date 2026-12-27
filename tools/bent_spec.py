"""bent_spec.py - Stringz BENT page (REV GC-145): deep amber-violet rosin solder mask, violin scroll in copper.

Q-Links in COLUMNS: Bank 1 = Rosin, Drift, Clock, Ghost; Bank 2 = Starve, Flutter, Voicing, Bend.
"""
import bent_board as bb

bb.MASKS.setdefault("rosin", dict(sub=(46, 20, 34), pour=(116, 48, 72), hi=(140, 62, 88), hi2=(168, 82, 108),
                                  hatch=(150, 68, 92), panel=(30, 14, 24), line=(248, 236, 218),
                                  dim=(230, 210, 186), edge=(38, 16, 28), bevel=(136, 58, 82)))

_mascot_mask = bb.mascot_mask


def _violin_mask(kind, x, y, s=1.0):
    """A stylized violin body + scroll + f-holes etched in copper."""
    if kind != "violin":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        ax, ay = T(cx, cy)
        bb._ell(d, ax, ay, rx * s, ry * s, fill)

    def poly(points, fill=255):
        d.polygon(bb.pts([T(*q) for q in points]), fill=fill)

    # Neck & scroll
    poly([(72, 16), (88, 16), (92, 118), (68, 118)])
    ell(80, 16, 14, 14)
    # Upper & lower violin bouts
    ell(80, 152, 46, 38)
    ell(80, 224, 58, 46)
    # C-bout waist cuts
    ell(30, 188, 18, 24, 0)
    ell(130, 188, 18, 24, 0)
    # f-holes
    for sgn in (-1, 1):
        ell(80 + sgn * 22, 188, 5, 18, 0)
    # Four gold strings
    for k in range(4):
        sx = 72 + k * 5.3
        extras.append(([T(sx, 26), T(sx, 248)], 1.3))
    return m, extras, dots


bb.mascot_mask = _violin_mask

COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


U1 = (470, 112)
U2 = (790, 112)
U3 = (790, 214)
RV1 = (430, 326)
RV2 = (430, 224)
BATT = (770, 462)
JMP = (690, 412)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, U1[0], U1[1], 8, 116, 58, ["ERB BANK", "76 BAND"], print_size=14)
    bb.silk_text(d, (U1[0] - 92, U1[1] + 20), "U1", 14)
    bb.dip(d, U2[0], U2[1], 16, 150, 58, ["ENSEMBLE", "BBD x3"], print_size=14)
    bb.silk_text(d, (U2[0] - 110, U2[1] + 20), "U2", 14)
    bb.dip(d, U3[0], U3[1], 8, 116, 58, ["FREEZE", "GRAIN RAM"], print_size=14)
    bb.silk_text(d, (U3[0] - 92, U3[1] + 20), "U3", 14)
    bb.trimpot(d, RV1[0], RV1[1], 28, 45)
    bb.silk_text(d, (RV1[0] - 16, RV1[1] + 22), "RV1 ROSIN", 13)
    bb.trimpot(d, RV2[0], RV2[1], 26, 15)
    bb.silk_text(d, (RV2[0] - 16, RV2[1] + 22), "RV2 CLOCK", 13)
    bb.battery_9v(d, BATT[0], BATT[1], 150, 84)
    bb.silk_text(d, (BATT[0] + 40, BATT[1] - 22), "BT1  9V", 14, bold=True)
    for k in range(3):
        bb.silk_rect(d, (JMP[0] - 30 + k * 34 - 12, JMP[1] - 10, JMP[0] - 30 + k * 34 + 12, JMP[1] + 10), r=3)
    bb.silk_text(d, (JMP[0] - 42, JMP[1] + 16), "JP1 STOCK AGED GLASS", 12)
    bb.film_box(d, 520, 520, 34, 18, "47n")
    bb.resistor(d, 380, 450, 516)


SPEC = dict(
    mask="rosin",
    title="STRINGZ",
    rev="REV GC-145",
    mascot=("violin", 548, 224, 0.72),
    seed=145,
    top=[
        dict(kind="knob", param="Rosin", name="Rosin", pad_dx=LPAD, to=(RV1[0] - 16, RV1[1]),
             path=bb.route_hv(lpad(0), (RV1[0] - 16, RV1[1]))),
        dict(kind="knob", param="Drift", name="Drift", pad_dx=LPAD, to=(U2[0] - 74, U2[1] + 22),
             path=bb.route_hv(lpad(1), (U2[0] - 74, U2[1] + 22))),
        dict(kind="knob", param="Clock", name="Clock", pad_dx=LPAD, to=(RV2[0] - 14, RV2[1]),
             path=bb.route_hv(lpad(2), (RV2[0] - 14, RV2[1]))),
        dict(kind="knob", param="Ghost", name="Ghost", pad_dx=LPAD, to=(U3[0] - 60, U3[1] + 14),
             path=bb.route_hv(lpad(3), (U3[0] - 60, U3[1] + 14))),
    ],
    bottom=[
        dict(kind="knob", param="Starve", name="Starve", pad_dx=RPAD, to=(BATT[0] + 68, BATT[1] - 24),
             path=bb.route_hv(rpad(0), (BATT[0] + 68, BATT[1] - 24))),
        dict(kind="knob", param="Flutter", name="Flutter", pad_dx=RPAD, to=(U2[0] + 74, U2[1] + 12),
             path=bb.route_hv(rpad(1), (U2[0] + 74, U2[1] + 12))),
        dict(kind="seg", param="Voicing", name="Voicing", options=["Stock", "Aged", "Glass"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(U1[0] + 64, U1[1]), (U2[0] - 80, U2[1])],
        [(U2[0], U2[1] + 36), (U2[0], U3[1] - 36)],
        [(U1[0], U1[1] + 36), (U1[0], 280), (RV1[0], RV1[1] - 18)],
        [(BATT[0] + 70, BATT[1]), (BATT[0] + 70, 396), (RV1[0], 396), (RV1[0], RV1[1] + 18)],
    ],
    parts=parts,
    tape=[(500, 376, 68, 20, -6, 142)],
    wires=[
        ((U2[0] + 46, U2[1] + 30), (U2[0] + 82, U2[1] + 78), (U2[0] + 82, U2[1] + 10), (U2[0] + 56, U2[1] - 30), (220, 180, 60)),
    ],
    leads=[((U3[0] + 66, U3[1] + 28), (RV1[0] + 22, RV1[1] + 4), -20, 150, (220, 44, 44), 50)],
    glue=[(RV1[0] + 18, RV1[1] + 8, 18, 12)],
    kapton=[(JMP[0] + 6, JMP[1] - 28, 56, 14, 7, 21)],
    sticker=(886, 304),
    notes=[
        (388, 168, "extra rosin grit", 19, -3),
        (560, 164, "3x bbd ensemble", 19, 3),
        (370, 466, "starve the bow", 19, 4),
        (760, 366, "ghost shimmer", 19, 4),
        (560, 60, "9 string ensemble", 19, -3),
    ],
    arrows=[[(900, 560), (920, 552), (944, 540)]],
    skulls=[(1150, 120, 10)],
    stars=[(360, 250), (944, 500)],
    tag=(840, 395),
    legend=(360, 560),
)

PRODUCT = "Stringz"
TABS = ["PEDAL", "BENT"]
ACTIVE = 1
DEMO = {"Rosin": (0.35, "35 %"), "Drift": (0.0, "Off"), "Clock": (0.25, "25 %"), "Ghost": (0.45, "45 %"),
        "Starve": (0.15, "15 %"), "Flutter": (0.30, "30 %"), "Voicing": (1, ""), "Bend": (1, "")}
