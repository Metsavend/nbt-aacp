"""Writes src/android_auto/decoder/nbt_screen_nav_digits.h: the digits nbt_screen_nav.h matches a card's distance
against. Each digit is rendered in bold sans-serif fonts like the iPhone's (SF Pro itself is not free), cut to its ink
and sampled exactly as sn_digit_of() samples a component: one row per font and digit. Uses Windows' fonts:
python scripts/screen_nav_digits.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

GW, GH, INK = 8, 12, 64                                      # as SN_GW, SN_GH, SN_INK
FONTS = ['segoeuib', 'seguisb', 'NotoSans-Bold', 'verdanab', 'arialbd', 'calibrib', 'framd', 'trebucbd']


def grid(ink, x0, y0, w, h):
    """the glyph's ink (ink[y][x] booleans) in its box -> GW x GH cells, 3 x 3 samples each, zero mean, unit length;
    a narrow glyph (1) in a box 0.6 as wide as high"""
    bw = h * 6 // 10 if w * 10 < h * 6 else w
    bx = (2 * x0 + w - bw) // 2
    g = []
    for cy in range(GH):
        for cx in range(GW):
            n = 0
            for sy in range(3):
                for sx in range(3):
                    n += ink[y0 + ((cy * 3 + sy) * 2 + 1) * h // (GH * 6)][bx + ((cx * 3 + sx) * 2 + 1) * bw // (GW * 6)]
            g.append(n / 9.0)
    m = sum(g) / len(g)
    g = [v - m for v in g]
    s = sum(v * v for v in g) ** 0.5 or 1.0
    return [v / s for v in g]


def glyph(name, ch):
    img = Image.new('L', (160, 160), 0)
    ImageDraw.Draw(img).text((40, 20), ch, fill=255, font=ImageFont.truetype(r'C:\Windows\Fonts\%s.ttf' % name, 96))
    x0, y0, x1, y1 = img.point(lambda v: 255 if v >= INK else 0).getbbox()
    px = img.load()
    ink = [[px[x, y] >= INK for x in range(160)] for y in range(160)]
    return grid(ink, x0, y0, x1 - x0, y1 - y0), (x1 - x0) / (y1 - y0)


def main():
    rows = [glyph(f, d) for f in FONTS for d in '0123456789']   # row i: the digit i % 10
    out = os.path.join(os.path.dirname(__file__), '..', 'src', 'android_auto', 'decoder', 'nbt_screen_nav_digits.h')
    with open(out, 'w', newline='\n') as f:
        f.write('/* the digits 0-9 in %d fonts (row i: the digit i %% 10) for nbt_screen_nav.h: written by\n'
                ' * scripts/screen_nav_digits.py, do not edit */\n' % len(FONTS))
        f.write('static const signed char sn_digit[%d][%d] = {\n' % (len(rows), GW * GH))
        for g, _ in rows:
            s = max(abs(v) for v in g)   # the full int8 range; sn_digit_of() divides by the row's length
            f.write('    {' + ','.join(str(round(127 * v / s)) for v in g) + '},\n')
        f.write('};\nstatic const short sn_digit_aspect[%d] = {%s};   /* width / height x 1000 */\n' %
                (len(rows), ','.join(str(round(1000 * a)) for _, a in rows)))
    print('written', os.path.normpath(out))


if __name__ == '__main__':
    main()
