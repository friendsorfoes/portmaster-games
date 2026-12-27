"""Turns the drawings in make_art.py into shape lists for studio.c to model and light in 3D.
The designs are exactly the DS ones; here each ellipse, stroke and polygon becomes a rounded solid."""
import math, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_art as A


class Recorder:
    def __init__(self, w, h, fill=0):
        self.w, self.h, self.ops = w, h, []
        if fill:
            self.ops.append(('P', fill, [(0, 0), (w, 0), (w, h), (0, h)]))

    def poly(self, pts, c):
        self.ops.append(('P', c, list(pts)))

    def ellipse(self, cx, cy, rx, ry, c, n=28):
        self.ops.append(('E', c, (cx, cy, rx, ry)))

    def line(self, pts, width, c):
        for a, b in zip(pts, pts[1:]):
            self.ops.append(('C', c, (a[0], a[1], b[0], b[1], width / 2)))

    def reduce(self, outline=0):
        return self


A.Canvas = Recorder
GLOW = {'FL1', 'FL2', 'WHITE', 'WA2'}
NAMES = [n for n, _ in A.TOP]


def emit(out, name, frames, w, h, ox, oy, scale, flags=0):
    """flags: 1 wraps round, 2 no ink outline, 4 nothing glows"""
    out.append('I %s %d %d %d %d %d %g %d' % (name, len(frames), w, h, ox, oy, scale, flags))
    for f in frames:
        out.append('F %d' % len(f.ops))
        for kind, c, data in f.ops:
            rgb = A.TOP[c][1]
            glow = 0 if flags & 4 else int(NAMES[c] in GLOW)
            head = '%s %d %d %d %d' % (kind, rgb[0], rgb[1], rgb[2], glow)
            if kind == 'P':
                out.append('%s %d %s' % (head, len(data), ' '.join('%.2f %.2f' % p for p in data)))
            else:
                out.append('%s %s' % (head, ' '.join('%.2f' % v for v in data)))


def boss_asleep(frame):
    c = A.boss(frame)
    c.ellipse(32, 30, 11, 10, A.T['IR1'])
    c.line([(23, 32 + frame), (32, 34 + frame), (41, 32 + frame)], 1.4, A.T['INK'])
    return c


def lid_relic(i):
    return A.relic(i, A.T, A.TOPC)


def hung(c):
    """everything on the walls hangs: this is the inside of a spire that points into the earth"""
    flipped = []
    for kind, col, data in c.ops:
        if kind == 'P':
            flipped.append((kind, col, [(x, 256 - y) for x, y in data]))
        elif kind == 'E':
            flipped.append((kind, col, (data[0], 256 - data[1], data[2], data[3])))
        else:
            flipped.append((kind, col, (data[0], 256 - data[1], data[2], 256 - data[3], data[4])))
    c.ops = flipped
    return c


def box(c, x0, y0, x1, y1, col):
    c.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], A.T[col])


def arch(c, cx, top, half, bottom, fill, rib, edge):
    pts = [(cx - half, bottom)]
    for i in range(9):
        a = math.pi - i / 8 * math.pi / 3
        pts.append((cx + half + 2 * half * math.cos(a), top + half * 1.4 - 2 * half * math.sin(a) * .8))
    for i in range(8, -1, -1):
        a = i / 8 * math.pi / 3
        pts.append((cx - half + 2 * half * math.cos(a), top + half * 1.4 - 2 * half * math.sin(a) * .8))
    pts.append((cx + half, bottom))
    c.poly(pts, A.T[fill])
    c.line(pts, 7, A.T[rib])
    c.line([(x + 1.5, y + 1) for x, y in pts], 1.5, A.T[edge])


def pillar(c, x, y0, y1, w=9):
    box(c, x - w, y0, x + w, y1, 'BG2')
    for yy in (y0 + 8, y1 - 16):
        box(c, x - w - 4, yy, x + w + 4, yy + 7, 'BG3')


def rose(c, cx, cy, r):
    c.ellipse(cx, cy, r, r, A.T['BG2'])
    c.ellipse(cx, cy, r * .85, r * .85, A.T['BG0'])
    for k in range(8):
        a = k * math.pi / 4 + math.pi / 8
        ux, uy, q = math.cos(a), math.sin(a), r * .8
        c.poly([(cx + ux * 4, cy + uy * 4), (cx + ux * q * .6 - uy * 2.6, cy + uy * q * .6 + ux * 2.6),
                (cx + ux * q, cy + uy * q), (cx + ux * q * .6 + uy * 2.6, cy + uy * q * .6 - ux * 2.6)], A.T['BG2'])
    c.ellipse(cx, cy, 3.5, 3.5, A.T['BG3'])


def skull(c, x, y, k=1.0):
    c.ellipse(x, y, 8 * k, 7 * k, A.T['BG3'])
    box(c, x - 4 * k, y + 4 * k, x + 4 * k, y + 10 * k, 'BG3')
    for dx in (-3.4, 3.4):
        c.ellipse(x + dx * k, y + k, 2.4 * k, 2.6 * k, A.T['INK'])
    c.poly([(x, y + 3 * k), (x - 1.4 * k, y + 6 * k), (x + 1.4 * k, y + 6 * k)], A.T['INK'])
    for dx in (-2, 0, 2):
        c.line([(x + dx * k, y + 7 * k), (x + dx * k, y + 10 * k)], .8, A.T['INK'])


def backdrop(region):
    """the far wall of each depth of the spire"""
    rng = __import__('random').Random(31 + region)
    c = A.Canvas(256, 256, A.T['BG1'])
    if region == 0:                                   # the foundation: arches and rose windows
        for row in range(2):
            count = 3 if row else 2
            for col in range(count):
                span = 256 / count
                cx, top, half = col * span + span / 2, row * 128 + 14, span * .33
                arch(c, cx, top, half, top + 112, 'BG0', 'BG2', 'BG3')
                if row == 0:
                    rose(c, cx, top + 52, half * .55)
            for col in range(count + 1):
                pillar(c, col * 256 / count, row * 128, row * 128 + 128)
    elif region == 1:                                 # the flooded library: shelf upon shelf
        for row in range(4):
            y = row * 64
            box(c, 0, y, 256, y + 60, 'BG0')
            x = 6
            while x < 250:
                w, h = rng.choice((5, 6, 7, 9)), rng.randrange(30, 50)
                if rng.random() < .1:
                    x += 10
                    continue
                col = rng.choice(('BG1', 'BG2', 'BG2', 'VI0', 'GR0', 'WA0'))
                box(c, x, y + 56 - h, x + w, y + 56, col)
                box(c, x + 1, y + 62 - h, x + w - 1, y + 64 - h, 'BG3')
                x += w + 1
            box(c, 0, y + 56, 256, y + 64, 'BG2')
        for x in (0, 128, 256):
            pillar(c, x, 0, 256, 7)
    elif region == 2:                                 # the amber storeys: comb
        r = 256 / 8 / math.sqrt(3) * 2 * .5
        for row in range(10):
            for col in range(9):
                cx, cy = col * 32 + (row % 2) * 16, row * 25.6
                hexa = [(cx + 17 * math.cos(math.pi / 6 + k * math.pi / 3), cy + 17 * math.sin(math.pi / 6 + k * math.pi / 3))
                        for k in range(6)]
                c.poly(hexa, A.T[rng.choice(('BG0', 'BG0', 'BG0', 'DT0', 'OL0'))])
                c.line(hexa + [hexa[0]], 3.4, A.T['BG2'])
        for x in (64, 192):
            pillar(c, x, 0, 256, 6)
    elif region == 3:                                 # the choir lofts: organ pipes
        for x0 in (0, 128):
            box(c, x0, 0, x0 + 128, 256, 'BG0')
            for i in range(9):
                x = x0 + 14 + i * 12.5
                h = 232 - abs(i - 4) * 26
                box(c, x - 5, 0, x + 5, h, 'BG2')
                box(c, x - 4, 0, x - 1.5, h, 'BG3')
                c.poly([(x - 5, h), (x + 5, h), (x, h + 13)], A.T['BG2'])
                c.ellipse(x, h - 16, 3, 5, A.T['INK'])
            box(c, x0, 0, x0 + 128, 14, 'BG2')
            box(c, x0 + 2, 40, x0 + 126, 47, 'BG3')
        for x in (0, 128, 256):
            pillar(c, x, 0, 256, 6)
    elif region == 4:                                 # the bone storeys: niches
        for row in range(4):
            for col in range(4):
                cx, top = col * 64 + 32, row * 64 + 8
                arch(c, cx, top, 21, top + 50, 'BG0', 'BG2', 'BG3')
                if rng.random() < .75:
                    skull(c, cx + rng.randrange(-3, 4), top + 32, 1.45)
                if rng.random() < .6:
                    c.line([(cx - 14, top + 49), (cx + 12, top + 45)], 3.2, A.T['BG3'])
            box(c, 0, row * 64 + 58, 256, row * 64 + 66, 'BG2')
    else:                                             # the fires at the tip: flues and grates
        for x in (20, 108, 196):
            box(c, x, 0, x + 40, 256, 'BG2')
            for y in range(0, 256, 16):
                box(c, x, y, x + 40, y + 1.6, 'BG0')
                for k in range(2):
                    box(c, x + 10 + k * 20 + (y // 16 % 2) * 6, y, x + 11.6 + k * 20 + (y // 16 % 2) * 6, y + 16, 'BG0')
        for x, y in ((84, 60), (172, 188), (252, 92), (-4, 92)):
            c.ellipse(x, y - 6, 20, 18, A.T['BG3'])                 # an arched iron door, its slots alight
            box(c, x - 20, y - 6, x + 20, y + 22, 'BG3')
            c.ellipse(x, y - 6, 15, 13, A.T['BG0'])
            box(c, x - 15, y - 6, x + 15, y + 18, 'BG0')
            for dy in (-12, -4, 4, 12):
                half = 9 if dy < -8 else 12
                box(c, x - half, y + dy - 1.6, x + half, y + dy + 1.8, 'FL0')
                box(c, x - half + 4, y + dy - .6, x + half - 4, y + dy + 1, 'FL1')
            box(c, x - 23, y + 22, x + 23, y + 27, 'BG2')
        for y in (130, 244):
            box(c, 0, y, 256, y + 9, 'BG3')
    return hung(c)


def chain(c, x, y0, y1):
    y = y0
    while y < y1:
        c.line([(x, y), (x + 3.4, y + 3), (x + 3.4, y + 7), (x, y + 10), (x - 3.4, y + 7), (x - 3.4, y + 3), (x, y)], 1.7,
               A.T['IR1'])
        c.line([(x, y + 9), (x, y + 14)], 2.2, A.T['IR0'])
        y += 14


def middle(region):
    """things that hang between you and the wall; they slide past faster than it does"""
    rng = __import__('random').Random(77 + region)
    c = A.Canvas(256, 256)
    for x in (38, 165):
        n = rng.randrange(60, 130)
        chain(c, x, 0, n)
        if region == 0:                               # an iron ring and a broken stub of column
            c.line([(x - 9, n + 6), (x, n), (x + 9, n + 6), (x + 6, n + 15), (x - 6, n + 15), (x - 9, n + 6)], 3.4, A.T['IR1'])
        elif region == 1:                             # weed
            for k in range(5):
                pts = [(x - 10 + k * 5 + math.sin(i + k) * 4, n + i * 9 - 20) for i in range(rng.randrange(4, 9))]
                c.line(pts, 3, A.T['GR0'])
        elif region == 2:                             # censer
            c.ellipse(x, n + 9, 11, 10, A.T['OL1'])
            box(c, x - 13, n + 6, x + 13, n + 10, 'OL2')
            c.ellipse(x, n + 9, 3, 3, A.T['FL1'])
        elif region == 3:                             # bell
            c.poly([(x - 6, n), (x + 6, n), (x + 10, n + 17), (x + 14, n + 22), (x - 14, n + 22), (x - 10, n + 17)], A.T['OL1'])
            c.ellipse(x, n + 25, 4, 4, A.T['OL0'])
        elif region == 4:                             # a string of bones
            for k in range(4):
                c.line([(x - 8, n + k * 12), (x + 8, n + k * 12 + 3)], 3, A.T['BN0'])
                c.ellipse(x - 8, n + k * 12, 2.6, 2.6, A.T['BN0'])
                c.ellipse(x + 8, n + k * 12 + 3, 2.6, 2.6, A.T['BN0'])
        else:                                         # a pipe elbow
            box(c, x - 7, n, x + 7, n + 16, 'IR1')
            box(c, x - 9, n + 16, x + 9, n + 22, 'IR2')
    for x in (100, 228):
        chain(c, x, 0, rng.randrange(14, 40))
    return c


# ------------------------------------------------------------------ carved lettering: strokes on a 6 x 10 grid
LETTERS = {
    'A': '0,10 3,0 6,10|1.3,6.4 4.7,6.4', 'D': '0.5,0 0.5,10|0.5,0 3.5,0 6,2.5 6,7.5 3.5,10 0.5,10',
    'E': '5.5,0 0.5,0 0.5,10 5.5,10|0.5,5 4,5', 'G': '6,1.8 4.5,0 1.8,0 0,2 0,8 1.8,10 4.5,10 6,8 6,5.4 3.4,5.4',
    'H': '0.5,0 0.5,10|5.5,0 5.5,10|0.5,5 5.5,5', 'I': '3,0 3,10|1.4,0 4.6,0|1.4,10 4.6,10',
    'K': '0.5,0 0.5,10|5.5,0 0.5,5.6|2.4,4.2 6,10', 'L': '0.5,0 0.5,10 5.6,10', 'M': '0,10 0.6,0 3,6 5.4,0 6,10',
    'N': '0.5,10 0.5,0 5.5,10 5.5,0', 'O': '1.8,0 4.2,0 6,2.4 6,7.6 4.2,10 1.8,10 0,7.6 0,2.4 1.8,0',
    'P': '0.5,10 0.5,0 4,0 6,1.8 6,3.8 4,5.6 0.5,5.6', 'R': '0.5,10 0.5,0 4,0 6,1.8 6,3.4 4,5.2 0.5,5.2|3,5.2 6,10',
    'S': '5.6,1.6 4.2,0 1.6,0 0.2,1.6 0.2,3.4 1.6,4.8 4.4,5.2 5.8,6.6 5.8,8.4 4.4,10 1.6,10 0.2,8.4',
    'T': '0,0 6,0|3,0 3,10', 'U': '0.5,0 0.5,7.6 2,10 4,10 5.5,7.6 5.5,0', 'V': '0,0 3,10 6,0',
}


def carve(text, u, weight, colour, gap=2.2):
    """the word, u pixels to a grid step; strokes are round bars with diamond-cut ends"""
    step = (6 + gap) * u
    width = int(len(text) * step - gap * u + 4 * weight)
    c = A.Canvas(width, int(10 * u + 4 * weight))
    for n, ch in enumerate(text):
        if ch == ' ':
            continue
        ox, oy = n * step + 2 * weight, 2 * weight
        for stroke in LETTERS[ch].split('|'):
            pts = [tuple(float(v) * u for v in p.split(',')) for p in stroke.split()]
            pts = [(x + ox, y + oy) for x, y in pts]
            c.line(pts, weight, A.T[colour])
            for x, y in (pts[0], pts[-1]):
                r = weight * .95
                c.poly([(x - r, y), (x, y - r), (x + r, y), (x, y + r)], A.T[colour])
    return c


def emit_word(out, name, text, u, weight, colour):
    c = carve(text, u, weight, colour)
    emit(out, name, [c], c.w, c.h, c.w // 2, 0, 1, 4)


def sconce(frame):
    c = A.Canvas(14, 20)
    c.line([(7, 11), (7, 19)], 2.4, A.T['IR1'])
    c.line([(3.5, 18), (10.5, 18)], 2, A.T['IR2'])
    c.poly([(1.5, 9), (12.5, 9), (10, 13.5), (4, 13.5)], A.T['IR2'])
    if frame:
        s = frame - 1
        c.poly([(3.4, 9), (4, 5), (6 + s * 2, 0.5), (9, 4.5), (10.6, 9)], A.T['FL1'])
        c.poly([(5, 9), (7 - s, 3.6), (9, 9)], A.T['FL2'])
    return c


def spire():
    """the title picture: four storeys of a cathedral spire hanging point down"""
    T = A.T
    c = A.Canvas(160, 112)
    mid = 80
    for tier in range(4):
        top, half = tier * 22, 58 - tier * 13
        c.poly([(mid - half, top), (mid + half, top), (mid + half - 4, top + 22), (mid - half + 4, top + 22)], T['RK1'])
        for row in range(3):
            c.line([(mid - half + 3, top + 6 + row * 6), (mid + half - 3, top + 6 + row * 6)], .7, T['RK0'])
        c.poly([(mid - half - 5, top), (mid + half + 5, top), (mid + half + 2, top + 3.5), (mid - half - 2, top + 3.5)],
               T['RK2'])
        for side in (-1, 1):
            x = mid + side * (half + 3)
            c.poly([(x - 3, top + 3), (x + 3, top + 3), (x, top + 21)], T['RK2'])
        count = 4 - tier
        for i in range(count):
            wx = mid + i * 20 - (count - 1) * 10
            c.poly([(wx - 4, top + 6), (wx + 4, top + 6), (wx + 4, top + 13), (wx, top + 19), (wx - 4, top + 13)], T['INK'])
            c.poly([(wx - 2.6, top + 7), (wx + 2.6, top + 7), (wx + 2.6, top + 13), (wx, top + 17),
                    (wx - 2.6, top + 13)], T['FL1'])
    c.poly([(mid - 6, 88), (mid + 6, 88), (mid, 106)], T['RK2'])
    c.ellipse(mid, 105, 3.4, 3.4, T['OL2'])
    c.poly([(mid - 1.6, 107), (mid + 1.6, 107), (mid, 112)], T['OL2'])
    return c


def main():
    out = []
    k = 1.25                                     # DS art pixel -> pixel of the 320x240 picture
    emit(out, 'wick', [A.wick(p) for p in ('idle0', 'idle1', 'run0', 'run1', 'run2', 'run3', 'jump', 'fall')],
         24, 30, 12, 28, k)
    for name, fn, w, h, ox, oy, n in (('sexton', A.sexton, 24, 32, 12, 30, 2), ('moth', A.moth, 34, 30, 17, 28, 2),
                                      ('clerk', A.clerk, 26, 32, 13, 30, 2), ('giant', A.giant, 60, 44, 30, 42, 2),
                                      ('clock', A.clock, 24, 44, 12, 42, 2), ('ghost', A.wraith, 26, 30, 13, 28, 2),
                                      ('spore', A.cap, 26, 24, 13, 22, 2), ('snuffer', A.boss, 64, 64, 32, 52, 2),
                                      ('asleep', boss_asleep, 64, 64, 32, 52, 2),
                                      ('stars', A.stargazer, 30, 30, 15, 28, 2), ('page', A.leaf, 14, 16, 7, 15, 2),
                                      ('ember', A.ember, 18, 22, 9, 20, 2), ('font', A.font_basin, 24, 24, 12, 23, 2)):
        emit(out, name, [fn(i) for i in range(n)], w, h, ox, oy, k)
    emit(out, 'frog', [A.toad('sit'), A.toad('crouch')], 28, 22, 14, 20, k)
    emit(out, 'lantern', [A.lantern_post(False, 0), A.lantern_post(True, 0), A.lantern_post(True, 1)], 18, 30, 9, 29, k)
    emit(out, 'grave', [A.headstone()], 16, 20, 8, 19, k)
    emit(out, 'lock', [A.lock()], 18, 22, 9, 21, k)
    emit(out, 'bell', [A.bell()], 20, 26, 10, 25, k)
    emit(out, 'flask', [A.bottle(A.T, A.TOPC)], 14, 18, 7, 17, k)
    emit(out, 'relic', [lid_relic(i) for i in range(6)], 18, 18, 9, 16, k)
    emit(out, 'corner', [A.corner()], 34, 34, 0, 0, k)
    for r in range(6):
        emit(out, 'far%d' % r, [backdrop(r)], 256, 256, 0, 0, k, 1 | 2 | (4 if r != 5 else 0))
        emit(out, 'mid%d' % r, [middle(r)], 256, 256, 0, 0, k, 1 | 4)
    emit_word(out, 'w_the', 'THE INVERTED', 1.25, 2.4, 'WA2')
    emit_word(out, 'w_spire', 'SPIRE', 3.7, 6.4, 'BN2')
    emit_word(out, 'w_morning', 'MORNING', 2.6, 4.5, 'FL2')
    emit_word(out, 'w_rekindled', 'REKINDLED', 2.6, 4.5, 'FL2')
    emit_word(out, 'w_paused', 'PAUSED', 1.5, 2.8, 'BN2')
    emit(out, 'sconce', [sconce(i) for i in range(3)], 14, 20, 7, 14, k)
    emit(out, 'spire', [spire()], 160, 112, 80, 0, 1.1)
    print('\n'.join(out))
    print('.')


main()
