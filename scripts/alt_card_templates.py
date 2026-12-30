# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts).
"""Writes src/carplay/cp_alt_tpl.h, the templates cp_alt_card.h reads CarPlay's instrument-cluster turn card with.

The card comes from the iPhone's second screen (AltScreen) at 1280 x 200, declared 292 x 46 mm (cp_alt.c): at that size
the iPhone draws every glyph the same, pixel for pixel, up to its antialiasing at a fraction of a pixel. The templates
are the card's own components as recorded (Waze, 2026-12-19), each as its ink's strength (0..255, 255 = the
component's strongest pixel) so light and dark cards match alike, and labelled by hand (local/alt/labels.py): street
letters, the distance's digits and units, the roundabout ring's thin digits, the turn icons, the lane icons and the
next turn's icon on the bar. Letters and digits never seen there are rendered from Inter 4.1 (SIL OFL, local/fonts/inter:
Bold for the street (nearer than SemiBold or Medium on test cards), Regular for the ring's digits), sized as the recorded ones; no Apple font is used.

  python scripts/alt_card_templates.py            (needs local/alt/h/clusters.pkl from local/alt/harvest.py)

The recordings show where the owner drove: they stay in local/, only the glyphs come out of them.
"""
import os
import pickle
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALT = os.path.join(ROOT, "local", "alt")
OUT = os.path.join(ROOT, "src", "carplay", "cp_alt_tpl.h")
FONTS = os.path.join(ROOT, "local", "fonts", "inter")
INTER = os.path.join(FONTS, os.environ.get("ALT_STREET_FONT", "Inter-Bold.ttf"))   # the street's
INTER_RING = os.path.join(FONTS, os.environ.get("ALT_RING_FONT", "Inter-Regular.ttf"))   # the ring's thin digits
sys.path.insert(0, ALT)
from labels import extra, icons, lanes, nexts, street, white  # noqa: E402

KINDS = ["ACT_STREET", "ACT_DIST", "ACT_RING", "ACT_ICON", "ACT_LANE", "ACT_NEXT", "ACT_CYRILLIC"]
BG = {"card": 37, "bar": 69}


def alpha(img, bg):
    """ink strength 0..255 against bg, 255 = the component's strongest"""
    c = np.abs(img.astype(np.int32) - bg)
    peak = max(1, int(c.max()))
    return np.clip(c * 255 // peak, 0, 255).astype(np.uint8)


def inter_glyph(ch, px, path=INTER):
    """ch from Inter at px, its ink only (alpha)"""
    font = ImageFont.truetype(path, px)
    im = Image.new("L", (px * 3, px * 3), 0)
    ImageDraw.Draw(im).text((px, px), ch, font=font, fill=255)
    a = np.array(im)
    ys, xs = np.nonzero(a > 40)
    return a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def inter_size(ch, height, path=INTER):
    """the Inter size whose ch is height pixels high"""
    for px in range(8, 80):
        if inter_glyph(ch, px, path).shape[0] >= height:
            return px
    return 40


def main():
    out = pickle.load(open(os.path.join(ALT, "h", "clusters.pkl"), "rb"))
    tpl = []   # (kind, label, alpha, src)

    def take(kind, labels, skip=("?", "ARC", "TXT", "SEP")):
        for i, lab in sorted(labels.items()):
            k, c = out[i]
            if lab in skip:
                continue
            tpl.append((kind, lab, alpha(c["img"], BG["bar" if k.startswith("bar") else "card"]), 0))

    take("ACT_STREET", {i: l for i, l in street.items() if l not in ("DOT", "CMB", "CIRC")})
    take("ACT_DIST", {i: l for i, l in white.items() if len(l) == 1 or l == ","})
    take("ACT_RING", {i: l[1:] for i, l in white.items() if l.startswith("R")})
    take("ACT_ICON", icons)
    take("ACT_LANE", lanes)
    take("ACT_NEXT", nexts)
    frames = np.memmap(os.path.join(ALT, "W1.y"), dtype=np.uint8, mode="r").reshape(-1, 200, 1280)
    for frame, (x0, y0, x1, y1), kind, lab in extra:   # the biggest component in a box of a frame
        from scipy import ndimage
        box = np.array(frames[frame][y0:y1, x0:x1])
        lab_map, n = ndimage.label(np.abs(box.astype(np.int32) - BG["card"]) > 40, structure=np.ones((3, 3)))
        k = 1 + int(np.argmax([(lab_map == i + 1).sum() for i in range(n)]))
        sl = ndimage.find_objects(lab_map)[k - 1]
        img = np.where(lab_map[sl] == k, box[sl], BG["card"]).astype(np.uint8)
        tpl.append((kind, lab, alpha(img, BG["card"]), 0))
    # Inter for what the drive did not show: the street's letters (capitals as high as its 'B', small letters as its
    # 'n', ascenders as its 'd'), digits and signs, the ring's digits as high as its '3'
    seen = {l for k, l, a, s in tpl if k == "ACT_STREET"}
    cap = inter_size("B", 20)
    for ch in "ABCDEFGHJKLMNOPQRSTUVWXYZabcdefghjkmnopqrstuvwxyz0123456789-'&/()":
        if ch not in seen:
            tpl.append(("ACT_STREET", ch, inter_glyph(ch, cap), 1))
    ring_seen = {l for k, l, a, s in tpl if k == "ACT_RING"}
    rpx = inter_size("3", 19, INTER_RING)
    for ch in "123456789":
        if ch not in ring_seen:
            tpl.append(("ACT_RING", ch, inter_glyph(ch, rpx, INTER_RING), 1))
    upx = inter_size("m", 20)
    for ch, unit in (("\u043c", "m"), ("\u043a", "k")):   # the distance's unit in Cyrillic, read as the Latin one (discussion 231)
        tpl.append(("ACT_DIST", unit, inter_glyph(ch, upx), 1))
    for ch in "бвгджзиклмнптфцчшщъыьэюя":   # small letters that are no Latin ones: a street with one is Cyrillic (discussion 488)
        tpl.append(("ACT_CYRILLIC", ch, inter_glyph(ch, cap), 1))
    lines = ["/* SPDX-License-Identifier: GPL-3.0-only",
             " * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts).",
             " * Generated by scripts/alt_card_templates.py: do not edit. Glyphs and icons of CarPlay's instrument-cluster turn",
             " * card at 1280 x 200 (cp_alt_card.h) as ink strength 0..255, row by row; src 1: rendered from Inter 4.1",
             " * (SIL Open Font License 1.1), not seen in the recordings. Labels: street and distance text as UTF-8; ring digits;",
             " * icons and the next turn T<type> (nav.state's), U<type> (U-turn), R<angle> (a roundabout without its number); lanes",
             " * L<shape> (nav.state's lanes=). */",
             "#ifndef CP_ALT_TPL_H", "#define CP_ALT_TPL_H",
             "enum { " + ", ".join(KINDS) + " };",
             "struct act {", "    unsigned char kind, w, h, src;", "    const char* label;", "    const unsigned char* a;", "};"]
    for n, (kind, lab, a, src) in enumerate(tpl):
        data = a.tobytes()
        rows = []
        for i in range(0, len(data), 40):
            rows.append("    \"" + "".join("\\x%02x" % b for b in data[i:i + 40]) + "\"")
        lines.append("static const unsigned char act_%d[] =\n" % n + "\n".join(rows) + ";")
    lines.append("static const struct act ac_tpl[] = {")
    for n, (kind, lab, a, src) in enumerate(tpl):
        esc = lab.replace("\\", "\\\\").replace('"', '\\"')
        lines.append("    {%s, %d, %d, %d, \"%s\", act_%d}," % (kind, a.shape[1], a.shape[0], src, esc, n))
    lines += ["};", "#define AC_NTPL ((int)(sizeof(ac_tpl) / sizeof(ac_tpl[0])))", "#endif", ""]
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    from collections import Counter
    print(OUT, len(tpl), "templates", dict(Counter((k, s) for k, l, a, s in tpl)))


if __name__ == "__main__":
    main()
