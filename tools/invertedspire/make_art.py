"""Draws all the art (palettes, textures, backdrop, figures, the lower screen) into source/art_data.c.
Standard library only. Shapes are drawn at 4x and reduced, so edges stay hard like inked cels."""
import math, os, random

HERE = os.path.dirname(os.path.abspath(__file__))
SS = 4

# ---------------------------------------------------------------- palettes
TOP = [('CLEAR', (0, 0, 0)), ('INK', (7, 9, 14)),
       ('BG0', (14, 26, 36)), ('BG1', (26, 46, 58)), ('BG2', (42, 70, 80)), ('BG3', (66, 104, 100)),
       ('RK0', (27, 36, 52)), ('RK1', (52, 70, 90)), ('RK2', (86, 112, 128)), ('RIM', (170, 204, 192)),
       ('DT0', (38, 28, 29)), ('DT1', (72, 50, 42)), ('DT2', (112, 78, 52)), ('DTR', (196, 154, 92)),
       ('WA0', (18, 50, 88)), ('WA1', (34, 96, 142)), ('WA2', (138, 214, 218)),
       ('OL0', (52, 42, 14)), ('OL1', (104, 84, 22)), ('OL2', (198, 168, 54)),
       ('FL0', (172, 34, 34)), ('FL1', (242, 112, 30)), ('FL2', (255, 206, 82)), ('WHITE', (250, 248, 232)),
       ('BN0', (108, 100, 92)), ('BN1', (190, 180, 150)), ('BN2', (236, 228, 196)),
       ('CR0', (74, 12, 40)), ('CR1', (150, 26, 70)), ('CR2', (228, 60, 108)),
       ('GR0', (24, 58, 40)), ('GR1', (66, 134, 70)), ('GR2', (170, 224, 112)),
       ('VI0', (46, 26, 68)), ('VI1', (104, 66, 138)), ('VI2', (198, 142, 212)),
       ('IR0', (32, 36, 46)), ('IR1', (80, 90, 104)), ('IR2', (164, 174, 180)), ('SMOKE', (74, 84, 94)),
       ('FX0', (255, 206, 82)), ('FX1', (242, 112, 30)), ('FX2', (172, 34, 34)),
       ('WV0', (138, 214, 218)), ('WV1', (34, 96, 142)), ('WV2', (34, 96, 142)), ('WV3', (34, 96, 142)),
       ('OW0', (198, 168, 54)), ('OW1', (104, 84, 22)), ('OW2', (104, 84, 22)), ('OW3', (104, 84, 22))]
T = {n: i for i, (n, _) in enumerate(TOP)}

SUB = [('CLEAR', (0, 0, 0)), ('INK', (8, 8, 12)),
       ('ST0', (20, 24, 32)), ('ST1', (40, 48, 60)), ('ST2', (70, 82, 94)), ('ST3', (116, 132, 138)), ('ST4', (176, 190, 184)),
       ('CR0', (70, 10, 38)), ('CR1', (146, 24, 68)), ('CR2', (228, 62, 110)),
       ('PA0', (112, 80, 46)), ('PA1', (186, 154, 100)), ('PA2', (226, 204, 148)), ('PA3', (244, 230, 180)),
       ('TL0', (18, 62, 78)), ('TL1', (48, 140, 156)), ('TL2', (146, 222, 220)),
       ('WHITE', (248, 246, 230)), ('DIM', (132, 138, 146)),
       ('FL0', (172, 34, 34)), ('FL1', (242, 112, 30)), ('FL2', (255, 210, 90)),
       ('OL1', (112, 90, 24)), ('OL2', (204, 172, 56)), ('WA1', (34, 96, 142)), ('WA2', (138, 214, 218)),
       ('GR2', (170, 224, 112)), ('BK', (13, 13, 19))]
S = {n: i for i, (n, _) in enumerate(SUB)}


# ---------------------------------------------------------------- a tiny rasteriser
class Canvas:
    def __init__(self, w, h, fill=0):
        self.w, self.h = w, h
        self.W, self.H = w * SS, h * SS
        self.p = bytearray([fill]) * (self.W * self.H)

    def poly(self, pts, c):
        pts = [(x * SS, y * SS) for x, y in pts]
        ys = [p[1] for p in pts]
        for y in range(max(0, int(min(ys))), min(self.H, int(max(ys)) + 1)):
            yc = y + .5
            xs = []
            for i in range(len(pts)):
                (ax, ay), (bx, by) = pts[i], pts[(i + 1) % len(pts)]
                if (ay <= yc < by) or (by <= yc < ay):
                    xs.append(ax + (yc - ay) * (bx - ax) / (by - ay))
            xs.sort()
            for a, b in zip(xs[::2], xs[1::2]):
                a, b = max(0, int(a + .5)), min(self.W, int(b + .5))
                if b > a:
                    self.p[y * self.W + a:y * self.W + b] = bytes([c]) * (b - a)

    def ellipse(self, cx, cy, rx, ry, c, n=28):
        self.poly([(cx + rx * math.cos(i * 2 * math.pi / n), cy + ry * math.sin(i * 2 * math.pi / n))
                   for i in range(n)], c)

    def line(self, pts, width, c):
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            dx, dy = bx - ax, by - ay
            d = math.hypot(dx, dy) or 1
            nx, ny = -dy / d * width / 2, dx / d * width / 2
            self.poly([(ax + nx, ay + ny), (bx + nx, by + ny), (bx - nx, by - ny), (ax - nx, ay - ny)], c)
            self.ellipse(bx, by, width / 2, width / 2, c, 10)
        self.ellipse(pts[0][0], pts[0][1], width / 2, width / 2, c, 10)

    def reduce(self, outline=0):
        out = bytearray(self.w * self.h)
        for y in range(self.h):
            for x in range(self.w):
                n = {}
                for j in range(SS):
                    o = (y * SS + j) * self.W + x * SS
                    for v in self.p[o:o + SS]:
                        n[v] = n.get(v, 0) + 1
                clear = n.pop(0, 0)
                out[y * self.w + x] = 0 if clear > SS * SS * 9 // 16 or not n else max(n, key=n.get)
        if outline:
            src = bytes(out)
            for y in range(self.h):
                for x in range(self.w):
                    if src[y * self.w + x]:
                        continue
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        u, v = x + dx, y + dy
                        if 0 <= u < self.w and 0 <= v < self.h and src[v * self.w + u]:
                            out[y * self.w + x] = outline
                            break
        return out


# ---------------------------------------------------------------- figures (all face right)
def wick(pose):
    """A candle in a tattered crimson cloak. 24x30, feet at (12, 28)."""
    c = Canvas(24, 30)
    bob = 1 if pose in ('idle1', 'run1', 'run3') else 0
    legs = {'idle0': (0, 0), 'idle1': (0, 0), 'run0': (4, -3), 'run1': (1, 0), 'run2': (-3, 4), 'run3': (0, 1),
            'jump': (2, -2), 'fall': (3, -3)}[pose]
    air = pose in ('jump', 'fall')
    for dx, side in zip(legs, (1, -1)):
        hip = (12 + side * 2, 21 + bob)
        foot = (12 + side * 2 + dx, 25 if air else 27)
        c.line([hip, foot], 2.6, T['IR0'])
        c.line([foot, (foot[0] + 2.2, foot[1] + .3)], 2.4, T['IR1'])
    # cloak, streaming behind when moving
    tail = {'run0': -5, 'run1': -4, 'run2': -5, 'run3': -4, 'jump': -3, 'fall': -5}.get(pose, -1)
    lift = -6 if pose == 'fall' else -2 if pose.startswith('run') else 0
    c.poly([(8, 13 + bob), (16, 13 + bob), (17, 23 + bob), (13, 21 + bob), (11, 25 + bob), (9, 21 + bob),
            (5 + tail, 25 + lift), (6, 18 + bob)], T['CR1'])
    c.poly([(8, 14 + bob), (11, 14 + bob), (10, 22 + bob), (5 + tail, 25 + lift), (6, 18 + bob)], T['CR0'])
    c.line([(15.5, 14 + bob), (16.5, 21 + bob)], 1.2, T['CR2'])
    # head: a squat candle with runs of wax
    c.poly([(7.5, 6 + bob), (16.5, 5 + bob), (17, 14 + bob), (12, 15.5 + bob), (7, 14 + bob)], T['BN2'])
    c.poly([(7.5, 6 + bob), (10.5, 5.6 + bob), (10, 15 + bob), (7, 14 + bob)], T['BN0'])
    c.poly([(10.5, 8 + bob), (11.8, 8 + bob), (11.6, 12 + bob), (10.6, 12 + bob)], T['BN1'])
    c.ellipse(9, 6.2 + bob, 1.6, 1.2, T['BN2'])
    for ex in (12.6, 15.6):
        c.ellipse(ex, 10 + bob, 1.1, 1.7, T['INK'])
    c.line([(6.8, 14.2 + bob), (12, 15.8 + bob), (17.2, 14 + bob)], 1.8, T['CR2'])
    # flame
    lean = -1.5 if pose.startswith('run') else 0
    fy = bob + (-.6 if pose in ('idle1', 'run2') else 0)
    c.poly([(9.8, 4.6 + bob), (10.2 + lean, 2 + fy), (12.5 + lean * 2, -.2 + fy), (13.2 + lean, 2.4 + fy),
            (14.4, 4.4 + bob), (12, 5.6 + bob)], T['FL1'])
    c.ellipse(12.2 + lean * .5, 3.8 + bob, 1.3, 1.7, T['FL2'])
    return c.reduce(T['INK'])


def toad(pose):
    """The gloop: a bloated grave toad. 28x22, feet at (14, 20)."""
    c = Canvas(28, 22)
    sq = {'sit': 0, 'crouch': 3, 'leap': -3}[pose]
    if pose == 'leap':
        c.line([(8, 15), (4, 19), (2, 20)], 2.8, T['GR0'])
        c.line([(19, 15), (23, 19), (25, 18)], 2.8, T['GR0'])
    else:
        c.ellipse(6, 18, 5, 3, T['GR0'])
        c.ellipse(21, 18, 5, 3, T['GR0'])
    c.ellipse(13.5, 13 + sq / 2, 10 + sq / 2, 7.5 - sq / 2, T['GR1'])
    c.poly([(3.5, 14 + sq / 2), (8, 9 + sq), (10, 17), (16, 20), (7, 19)], T['GR0'])
    c.ellipse(16, 16 + sq / 3, 6.5, 3.4 - sq / 4, T['BN1'])
    for x, y, r in ((8, 10, 1.7), (11, 7.5, 1.2), (7, 13.5, 1.1)):
        c.ellipse(x, y + sq, r, r, T['GR2'])
        c.ellipse(x + .4, y + sq + .5, r * .5, r * .5, T['GR0'])
    for ex in (15, 21):
        c.ellipse(ex, 8.5 + sq, 3, 3, T['GR1'])
        c.ellipse(ex + .5, 8.4 + sq, 2, 1.9, T['FL2'])
        c.ellipse(ex + .9, 8.4 + sq, .7, 1.7, T['INK'])
    c.line([(13, 13.5 + sq * .7), (18, 15 + sq * .7), (24, 12.5 + sq * .7)], 1.3, T['INK'])
    for x in (15, 18, 21):
        c.poly([(x, 14.6 + sq * .7), (x + 1.6, 14.6 + sq * .7), (x + .8, 17 + sq * .7)], T['BN2'])
    return c.reduce(T['INK'])


def gnat(frame):
    """A horned imp skull on leathery wings. 32x22, centre (16, 14)."""
    c = Canvas(32, 22)
    up = frame == 0
    for side in (-1, 1):
        tip = (16 + side * 15, 3 if up else 18)
        el = (16 + side * 8, 5 if up else 11)
        c.poly([(16 + side * 3, 11), el, tip, (16 + side * 11, 11 if up else 16),
                (16 + side * 9, 10 if up else 14), (16 + side * 6, 15)], T['VI1'])
        c.line([(16 + side * 3, 11), el, tip], 1.5, T['VI2'])
    c.ellipse(16, 13, 6, 5.5, T['BN1'])
    c.poly([(10, 13), (14, 10), (14, 18), (11, 17)], T['BN0'])
    c.poly([(11, 10), (9, 4), (15, 8)], T['IR2'])
    c.poly([(21, 10), (23, 4), (17, 8)], T['IR2'])
    for ex in (14.5, 18.8):
        c.poly([(ex - 1.8, 11), (ex + 1.8, 12.4), (ex, 14.2)], T['INK'])
        c.ellipse(ex, 12.7, .8, .8, T['CR2'])
    c.poly([(13.5, 16), (19.5, 16), (18, 20), (15, 20)], T['BN1'])
    c.line([(14, 16.6), (19.4, 16.6)], 1.1, T['INK'])
    return c.reduce(T['INK'])


def knight(frame):
    """The shelled one: a squat, rusted crimson armour with nobody kind inside. 30x28, feet at (15, 26)."""
    c = Canvas(30, 28)
    step = 2 if frame else -1
    c.line([(11, 20), (10 - step, 25.5), (13 - step, 25.5)], 3.4, T['IR0'])
    c.line([(19, 20), (19 + step, 25.5), (23 + step, 25.5)], 3.4, T['IR0'])
    c.poly([(4, 13), (8, 6), (20, 5), (26, 12), (24, 21), (15, 23), (6, 21)], T['CR1'])
    c.poly([(4, 13), (8, 6), (12, 7), (9, 14), (11, 22), (6, 21)], T['CR0'])
    c.line([(9, 6.5), (20, 5.8), (25, 12)], 1.4, T['CR2'])
    c.line([(6, 17), (15, 19.5), (25, 16.5)], 1.3, T['INK'])
    c.ellipse(7, 10, 4.6, 4.2, T['IR1'])
    c.ellipse(6.4, 9, 2.4, 1.8, T['IR2'])
    c.poly([(14, 8), (23, 7), (26, 13), (23, 17), (16, 16)], T['IR1'])
    c.poly([(14, 8), (17.5, 7.6), (18, 16), (16, 16)], T['IR0'])
    c.poly([(18, 11), (26, 10.6), (25.4, 13), (18.4, 13.4)], T['INK'])
    c.ellipse(21.4, 12, 1.1, .8, T['FL2'])
    c.ellipse(24.4, 11.8, .7, .7, T['FL2'])
    c.poly([(15, 8), (12, 1), (19, 6)], T['BN1'])
    c.poly([(21, 7), (26, 1.5), (24.5, 9)], T['BN1'])
    return c.reduce(T['INK'])


# ---------------------------------------------------------------- textures (64x64, wrapping)
def masonry(seed, base, dark, light, n, jitter):
    """Irregular blocks with black joints, a lit upper-left edge and a shaded lower-right side."""
    rng = random.Random(seed)
    pts = []
    for gy in range(n):
        for gx in range(n):
            pts.append(((gx + (gy % 2) * .5 + rng.uniform(-jitter, jitter)) * 64 / n,
                        (gy + rng.uniform(-jitter, jitter)) * 64 / n))

    def owner(x, y):
        best = sorted((min(abs(x - px), 64 - abs(x - px)) ** 2 + (min(abs(y - py), 64 - abs(y - py)) * 1.35) ** 2, i)
                      for i, (px, py) in enumerate(pts))
        return best[0][1]
    own = [[owner(x, y) for x in range(64)] for y in range(64)]
    out = bytearray(64 * 64)
    for y in range(64):
        for x in range(64):
            i = own[y][x]
            if own[y][(x + 1) % 64] != i or own[(y + 1) % 64][x] != i:
                c = 'INK'
            elif own[(y - 2) % 64][x] != i or own[y][(x - 2) % 64] != i:
                c = light
            elif own[(y + 4) % 64][x] != i or own[y][(x + 4) % 64] != i:
                c = dark
            else:
                c = base
            out[y * 64 + x] = T[c]
    for _ in range(26):                                  # inked cracks and nicks
        x, y = rng.randrange(64), rng.randrange(64)
        for k in range(rng.randrange(3, 7)):
            out[(y % 64) * 64 + x % 64] = T['INK']
            x += 1
            y += rng.choice((0, 1, 1))
    return out


def speckle(seed, base, a, b):
    rng = random.Random(seed)
    out = bytearray([T[base]]) * (64 * 64)
    for _ in range(520):
        x, y = rng.randrange(64), rng.randrange(64)
        c = T[a] if rng.random() < .6 else T[b]
        out[y * 64 + x] = c
        out[y * 64 + (x + 1) % 64] = c
    return out


def backdrop():
    """A far wall of gothic arches and ribbed pillars, 256x256, wrapping, kept very dim."""
    w = Canvas(256, 256, T['BG1'])
    rng = random.Random(7)
    for row in range(2):
        for col in range(3 if row else 2):
            span = 256 / (3 if row else 2)
            cx = col * span + span / 2
            top = row * 128 + 14
            half = span * .33
            arch = [(cx - half, top + 112)]
            for i in range(9):                       # pointed arch: two arcs meeting
                a = math.pi - i / 8 * math.pi / 3
                arch.append((cx + half + 2 * half * math.cos(a), top + 56 - 2 * half * math.sin(a) * .8))
            for i in range(8, -1, -1):
                a = i / 8 * math.pi / 3
                arch.append((cx - half + 2 * half * math.cos(a), top + 56 - 2 * half * math.sin(a) * .8))
            arch.append((cx + half, top + 112))
            w.line(arch, 7, T['BG2'])
            w.line([(x + 1.5, y + 1) for x, y in arch], 1.5, T['BG3'])
            w.poly(arch, T['BG0'])
            if row == 0:                             # a tall barred window in some arches
                w.ellipse(cx, top + 48, half * .5, half * .5, T['BG2'])
                for k in range(6):
                    a = k * math.pi / 6
                    w.line([(cx - math.cos(a) * half * .5, top + 48 - math.sin(a) * half * .5),
                            (cx + math.cos(a) * half * .5, top + 48 + math.sin(a) * half * .5)], 2, T['BG0'])
                w.ellipse(cx, top + 48, 4, 4, T['BG3'])
        for col in range(4 if row else 3):
            x = col * 256 / (3 if row else 2)
            y = row * 128
            w.poly([(x - 9, y), (x + 9, y), (x + 9, y + 128), (x - 9, y + 128)], T['BG2'])
            w.poly([(x - 9, y), (x - 3, y), (x - 3, y + 128), (x - 9, y + 128)], T['BG3'])
            w.poly([(x + 4, y), (x + 9, y), (x + 9, y + 128), (x + 4, y + 128)], T['BG0'])
            for yy in (y + 8, y + 112):
                w.poly([(x - 13, yy), (x + 13, yy), (x + 9, yy + 7), (x - 9, yy + 7)], T['BG2'])
                w.line([(x - 13, yy), (x + 13, yy)], 1.5, T['BG3'])
    out = w.reduce()
    for _ in range(700):
        x, y = rng.randrange(256), rng.randrange(255)
        if out[y * 256 + x] == T['BG1']:
            out[y * 256 + x] = out[(y + 1) * 256 + x] = T['BG0']
    out = [v or T['BG0'] for v in out]
    # the whole wall is hung upside down: this is the inside of a spire that points into the earth
    return bytes(v for y in range(255, -1, -1) for v in out[y * 256:y * 256 + 256])


# ---------------------------------------------------------------- lower screen
def knot(c, x, y, r, col, hi):
    """A small interlaced diamond, the crimson ornament at the corners."""
    for sx, sy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
        cx, cy = x + sx * r * .5, y + sy * r * .5
        pts = [(cx, cy - r * .6), (cx + r * .6, cy), (cx, cy + r * .6), (cx - r * .6, cy), (cx, cy - r * .6)]
        c.line(pts, 2.4, S['INK'])
        c.line(pts, 1.2, S[col])
    c.ellipse(x, y, r * .22, r * .22, S[hi])


def gargoyle(c, x, y, f):
    """A crouched stone watcher; f = 1 faces right, -1 faces left."""
    def m(pts):
        return [(x + px * f, y + py) for px, py in pts]
    c.poly(m([(0, 6), (6, 0), (10, 4), (9, 10), (14, 18), (11, 24), (15, 40), (0, 40)]), S['ST2'])
    c.poly(m([(0, 6), (3, 12), (1, 22), (6, 30), (3, 40), (0, 40)]), S['ST1'])
    c.poly(m([(4, 1), (2, -8), (8, 1)]), S['ST3'])
    c.poly(m([(9, 3), (15, 5), (16, 9), (10, 10)]), S['ST3'])
    c.poly(m([(10, 5), (13, 5.5), (11, 7)]), S['INK'])
    c.line(m([(6, 12), (13, 20), (10, 26), (16, 28)]), 2.4, S['ST4'])
    c.line(m([(2, 24), (9, 32), (7, 38), (13, 39)]), 2.4, S['ST3'])
    c.line(m([(1, 9), (-6, 2), (-3, 20)]), 2, S['ST3'])



def remap(pix, table):
    t = {T[a]: T[b] for a, b in table.items()}
    return bytearray(t.get(v, v) for v in pix)


BOG = {'GR0': 'VI0', 'GR1': 'VI1', 'GR2': 'VI2', 'BN1': 'GR2', 'FL2': 'CR2'}
IMP = {'VI1': 'FL0', 'VI2': 'FL1', 'BN1': 'CR2', 'BN0': 'CR1', 'IR2': 'FL2', 'CR2': 'WHITE'}


def wraith(frame):
    """A hooded nothing with two cold lights. 26x30, feet at (13, 28)."""
    c = Canvas(26, 30)
    d = 1 if frame else -1
    c.poly([(6, 12), (10, 3), (17, 3), (21, 12), (23, 24 + d), (19, 21), (17, 28 - d), (13, 22), (9, 28 + d),
            (7, 21), (3, 24 - d)], T['VI0'])
    c.poly([(10, 3), (17, 3), (20, 11), (16, 20), (10, 12)], T['VI1'])
    c.line([(10, 3.5), (17, 3.5), (20.5, 12)], 1.2, T['VI2'])
    c.ellipse(15, 11, 5, 5.5, T['INK'])
    for x in (13.6, 17.4):
        c.ellipse(x, 10.5, 1.1, .9, T['WA2'])
    c.line([(6, 14), (1 + d, 18), (3, 20)], 1.6, T['BN0'])
    c.line([(20, 14), (25 - d, 18), (23, 20)], 1.6, T['BN1'])
    return c.reduce(T['INK'])


def cap(frame):
    """A rooted spore mother. 26x24, feet at (13, 22)."""
    c = Canvas(26, 24)
    b = frame
    c.poly([(9, 12), (17, 12), (18, 22), (8, 22)], T['BN1'])
    c.poly([(9, 12), (12, 12), (11, 22), (8, 22)], T['BN0'])
    for x in (6, 20):
        c.line([(x, 22), (13, 19)], 2, T['BN0'])
    c.poly([(1, 13 + b), (5, 5 + b), (13, 1 + b), (21, 5 + b), (25, 13 + b), (18, 11 + b), (13, 13 + b), (8, 11 + b)],
           T['CR1'])
    c.poly([(1, 13 + b), (5, 5 + b), (13, 1 + b), (10, 6 + b), (8, 11 + b)], T['CR0'])
    for x, y, r in ((8, 7, 1.6), (15, 4.5, 2), (19, 8.5, 1.4)):
        c.ellipse(x, y + b, r, r * .8, T['GR2'])
    for x in (11, 15):
        c.ellipse(x, 16, 1, 1.4, T['INK'])
    return c.reduce(T['INK'])


def warden(frame):
    """The keeper of the sanctum: a tall mitred judge in black iron with a ring of light. 40x46, feet (20, 44)."""
    c = Canvas(40, 46)
    d = 1 if frame else 0
    c.ellipse(20, 12, 12, 12, T['FL2'])
    c.ellipse(20, 12, 10, 10, T['INK'])
    c.poly([(9, 20), (31, 20), (36, 43 - d), (28, 38), (24, 44), (20, 37), (16, 44), (12, 38), (4, 43 - d)], T['IR0'])
    c.poly([(9, 20), (16, 20), (15, 34), (4, 43 - d)], T['INK'])
    c.poly([(17, 20), (23, 20), (24, 37), (20, 35), (16, 37)], T['CR1'])
    for y in (24, 29):
        c.line([(20, y - 2), (20, y + 2)], 1.4, T['FL2'])
        c.line([(18.5, y - .5), (21.5, y - .5)], 1.4, T['FL2'])
    for side in (-1, 1):
        c.ellipse(20 + side * 11, 21, 5, 4, T['IR1'])
        c.ellipse(20 + side * 11.5, 20, 2.5, 1.6, T['IR2'])
    c.poly([(15, 12), (20, 1), (25, 12), (24, 19), (16, 19)], T['BN1'])
    c.poly([(15, 12), (20, 1), (19, 19), (16, 19)], T['BN0'])
    c.line([(16, 13), (24, 13)], 2, T['INK'])
    for x in (18, 22.4):
        c.ellipse(x, 13, 1, .8, T['CR2'])
    c.line([(34, 8), (34, 42)], 2, T['BN0'])
    c.ellipse(34, 8, 3.5, 3.5, T['FL1'])
    c.ellipse(34, 8, 1.6, 1.6, T['FL2'])
    return c.reduce(T['INK'])


def boss(frame):
    """The Snuffer: an enormous iron candle-snuffer with one pale eye and trailing chains. 64x64, anchor (32, 52)."""
    c = Canvas(64, 64)
    d = 2 if frame else 0
    c.line([(44, 14), (54, 6), (60, 10), (58, 18)], 3.5, T['IR1'])
    c.line([(44, 13), (54, 5), (60, 9)], 1.2, T['IR2'])
    for x0, lean in ((14, -1), (50, 1)):
        for k in range(6):
            x = x0 + lean * (k * 1.6 + (k * d) % 3)
            y = 40 + k * 3.6
            c.ellipse(x, y, 2.4, 2.8, T['IR1'])
            c.ellipse(x, y, 1, 1.4, T['INK'])
        c.ellipse(x0 + lean * 10, 60 - d, 3.5, 3.5, T['BN1'])
    c.poly([(32, 4), (40, 10), (52, 46), (58, 52), (32, 58), (6, 52), (12, 46), (24, 10)], T['IR1'])
    c.poly([(32, 4), (24, 10), (12, 46), (6, 52), (22, 55), (26, 20)], T['IR0'])
    c.poly([(36, 9), (40, 10), (52, 46), (47, 45)], T['IR2'])
    c.line([(12, 46), (32, 50), (52, 46)], 3, T['CR1'])
    c.line([(13, 45), (32, 48.5), (51, 45)], 1, T['CR2'])
    c.ellipse(32, 6, 4, 4, T['BN1'])
    c.ellipse(32, 30, 11, 9 + d / 2, T['INK'])
    c.ellipse(32, 30, 8, 6.5 + d / 2, T['BN2'])
    c.ellipse(33, 30, 4, 4.5, T['CR2'])
    c.ellipse(33.5, 30, 1.6, 3.6, T['INK'])
    c.ellipse(30, 27.5, 1.4, 1.4, T['WHITE'])
    for x in range(12, 54, 7):
        c.poly([(x, 51), (x + 5, 51.5), (x + 2.5, 59 - (x % 3) - d)], T['BN1'])
    for x, y in ((22, 40), (42, 40), (32, 17), (20, 30), (45, 30)):
        c.ellipse(x, y, 1.3, 1.3, T['IR2'])
        c.ellipse(x + .5, y + .6, .7, .7, T['INK'])
    return c.reduce(T['INK'])


# ---------------------------------------------------------------- things to find
def chest():
    c = Canvas(22, 18)
    c.poly([(2, 8), (20, 8), (20, 17), (2, 17)], T['DT2'])
    c.poly([(2, 12), (20, 12), (20, 17), (2, 17)], T['DT1'])
    c.poly([(2, 8), (4, 3), (8, 1), (14, 1), (18, 3), (20, 8)], T['CR1'])
    c.line([(4, 3.6), (8, 2), (14, 2), (18, 3.6)], 1.2, T['CR2'])
    for x in (5, 17):
        c.line([(x, 2.5), (x, 17)], 1.8, T['DTR'])
    c.line([(2, 8.4), (20, 8.4)], 1.6, T['DTR'])
    c.ellipse(11, 10, 2.4, 2.8, T['FL2'])
    c.ellipse(11, 10.4, .8, 1.3, T['INK'])
    return c.reduce(T['INK'])


def heart(frame):
    """A heart held in a little gilt reliquary."""
    c = Canvas(18, 20)
    k = .6 if frame else 0
    c.ellipse(5.8 - k / 2, 7, 4 + k, 4 + k, T['CR2'])
    c.ellipse(12.2 + k / 2, 7, 4 + k, 4 + k, T['CR2'])
    c.poly([(2 - k, 8.5), (16 + k, 8.5), (9, 16.5 + k)], T['CR2'])
    c.poly([(9, 7), (16 + k, 8.5), (9, 16.5 + k)], T['CR1'])
    c.ellipse(5.4, 5.6, 1.4, 1.4, T['WHITE'])
    c.line([(9, .5), (9, 4.5)], 1.6, T['FL2'])
    c.line([(6.5, 2.2), (11.5, 2.2)], 1.4, T['FL2'])
    return c.reduce(T['INK'])


def perk_orb(frame):
    c = Canvas(18, 20)
    y = 8 + frame
    c.ellipse(9, y, 7.5, 7.5, T['VI1'])
    c.ellipse(9, y, 5.5, 5.5, T['VI0'])
    c.poly([(9, y - 5), (10.6, y - 1), (14, y), (10.6, y + 1.4), (9, y + 5), (7.4, y + 1.4), (4, y), (7.4, y - 1)],
           T['FL2'])
    c.ellipse(9, y, 1.4, 1.4, T['WHITE'])
    c.poly([(5, 18), (13, 18), (15, 20), (3, 20)], T['IR1'])
    return c.reduce(T['INK'])


def portal(frame):
    c = Canvas(30, 34)
    c.ellipse(15, 17, 13, 16, T['IR1'])
    c.ellipse(15, 17, 10, 13, T['VI0'])
    for k in range(3):
        a = frame * .7 + k * 2.094
        pts = []
        for i in range(9):
            r = 1 - i / 9
            pts.append((15 + math.cos(a + i * .45) * 9 * r, 17 + math.sin(a + i * .45) * 12 * r))
        c.line(pts, 2, T['VI2' if k else 'WA2'])
    c.ellipse(15, 17, 2, 2.6, T['WHITE'])
    for x, y in ((15, 1.5), (3, 17), (27, 17)):
        c.ellipse(x, y, 2, 2, T['FL2'])
    return c.reduce(T['INK'])


def coin(frame):
    c = Canvas(9, 9)
    w = 3.4 if frame == 0 else 1.8
    c.ellipse(4.5, 4.5, w, 3.6, T['FL2'])
    c.ellipse(4.5, 4.8, w * .5, 2, T['OL2'])
    return c.reduce(T['INK'])


def ember(frame):
    c = Canvas(18, 22)
    y = frame
    c.poly([(9, 1 + y), (15, 11 + y), (9, 19 + y), (3, 11 + y)], T['FL1'])
    c.poly([(9, 1 + y), (9, 19 + y), (3, 11 + y)], T['FL0'])
    c.poly([(9, 6 + y), (12, 11 + y), (9, 15 + y), (6.5, 11 + y)], T['FL2'])
    c.ellipse(9, 11 + y, 1.2, 1.8, T['WHITE'])
    for a in range(6):
        ang = a * math.pi / 3 + frame * .5
        c.ellipse(9 + 7.6 * math.cos(ang), 11 + 9 * math.sin(ang), .8, .8, T['FL2'])
    return c.reduce(T['INK'])


def altar(used):
    c = Canvas(26, 20)
    c.poly([(2, 7), (24, 7), (22, 11), (4, 11)], T['IR2'])
    c.poly([(7, 11), (19, 11), (20, 17), (6, 17)], T['IR1'])
    c.poly([(3, 17), (23, 17), (25, 20), (1, 20)], T['IR0'])
    c.line([(13, 11), (13, 16)], 1.6, T['INK' if used else 'CR2'])
    c.line([(10.5, 13), (15.5, 13)], 1.4, T['INK' if used else 'CR2'])
    if not used:
        for x in (5, 21):
            c.line([(x, 6), (x, 3)], 2, T['BN2'])
            c.ellipse(x, 2, 1.2, 1.8, T['FL2'])
    return c.reduce(T['INK'])


def fungus():
    c = Canvas(20, 18)
    c.poly([(8, 8), (13, 8), (14, 18), (7, 18)], T['BN2'])
    c.poly([(1, 10), (4, 4), (10, 1), (16, 4), (19, 10), (10, 8)], T['WHITE'])
    c.poly([(1, 10), (4, 4), (10, 1), (8, 7)], T['BN1'])
    for x, y in ((6, 6), (13, 5), (11, 3.5)):
        c.ellipse(x, y, 1.3, 1.1, T['VI2'])
    return c.reduce(T['INK'])


def bell():
    c = Canvas(20, 26)
    c.line([(2, 26), (2, 2), (18, 2), (18, 26)], 2.2, T['DT2'])
    c.line([(10, 3), (10, 7)], 1.4, T['IR2'])
    c.poly([(7, 7), (13, 7), (14, 14), (17, 18), (3, 18), (6, 14)], T['OL2'])
    c.poly([(7, 7), (9, 7), (8, 18), (3, 18), (6, 14)], T['OL1'])
    c.ellipse(10, 20, 2, 2, T['IR2'])
    return c.reduce(T['INK'])


def shrine(bloom):
    c = Canvas(22, 24)
    c.poly([(4, 24), (5, 16), (17, 16), (18, 24)], T['IR1'])
    c.poly([(2, 16), (20, 16), (18, 13), (4, 13)], T['IR2'])
    stem = 'GR1' if bloom else 'DT2'
    c.line([(11, 13), (10, 8), (12, 4)], 1.6, T[stem])
    c.line([(10, 9), (6, 6)], 1.3, T[stem])
    c.line([(11, 8), (16, 7)], 1.3, T[stem])
    if bloom:
        for x, y in ((12, 4), (6, 6), (16, 7)):
            c.ellipse(x, y, 3, 2.6, T['CR2'])
            c.ellipse(x, y, 1.2, 1.1, T['FL2'])
    return c.reduce(T['INK'])


def font_basin(frame):
    c = Canvas(24, 24)
    c.poly([(9, 16), (15, 16), (17, 24), (7, 24)], T['IR1'])
    c.poly([(1, 10), (23, 10), (19, 17), (5, 17)], T['IR2'])
    c.poly([(1, 10), (8, 10), (9, 17), (5, 17)], T['IR1'])
    c.ellipse(12, 10.5, 9.5, 2, T['WA1'])
    for x, y in ((12, 3 + frame * 2), (8, 6 - frame), (16, 5 + frame)):
        c.ellipse(x, y, 1.2, 1.8, T['WA2'])
    return c.reduce(T['INK'])


# ---------------------------------------------------------------- the residents
def sexton(frame):
    """A head on a stone post, still wearing its hat, with a candle wax beard. 24x32, feet (12, 30)."""
    c = Canvas(24, 32)
    c.poly([(7, 22), (17, 22), (19, 31), (5, 31)], T['IR1'])
    c.poly([(7, 22), (11, 22), (9, 31), (5, 31)], T['IR0'])
    c.ellipse(12, 15 + frame * .5, 8, 8, T['BN1'])
    c.ellipse(9, 16, 4, 6, T['BN0'])
    c.poly([(3, 10), (21, 10), (19, 8), (16, 8), (15, 2), (9, 2), (8, 8), (5, 8)], T['VI0'])
    c.line([(8, 7.5), (16, 7.5)], 1.6, T['CR1'])
    if frame:
        c.line([(9, 14), (11.5, 14)], 1, T['INK'])
        c.line([(14, 14), (16.5, 14)], 1, T['INK'])
    else:
        c.ellipse(10.5, 14, 1.2, 1.5, T['INK'])
        c.ellipse(15.5, 14, 1.2, 1.5, T['INK'])
    c.poly([(8, 19), (18, 19), (17, 25), (15, 22), (13, 27), (11, 23), (9, 25)], T['WHITE'])
    return c.reduce(T['INK'])


def moth(frame):
    """A moth the size of a child, with a pedlar's satchel. 34x30, feet (17, 28)."""
    c = Canvas(34, 30)
    d = 2 if frame else 0
    for side in (-1, 1):
        c.poly([(17, 12), (17 + side * 16, 2 + d), (17 + side * 13, 15), (17 + side * 15, 22 - d), (17 + side * 4, 18)], T['DT2'])
        c.ellipse(17 + side * 10, 9 + d / 2, 3, 3, T['BN1'])
        c.ellipse(17 + side * 10, 9 + d / 2, 1.3, 1.3, T['INK'])
        c.line([(17 + side * 2, 7), (17 + side * 6, 1), (17 + side * 9, 1)], 1.2, T['DTR'])
    c.ellipse(17, 16, 5.5, 8, T['BN1'])
    c.ellipse(15, 17, 2.5, 6, T['BN0'])
    for x in (14.5, 19.5):
        c.ellipse(x, 11, 2.2, 2.6, T['INK'])
        c.ellipse(x - .5, 10, .7, .7, T['WHITE'])
    c.poly([(19, 18), (27, 19), (26, 26), (20, 25)], T['CR1'])
    c.line([(14, 13), (23, 19)], 1.4, T['CR0'])
    for x in (14, 20):
        c.line([(x, 23), (x, 28)], 1.4, T['DT1'])
    return c.reduce(T['INK'])


def clerk(frame):
    """A drowned scribe: bloated, spectacled, holding a dry pen. 26x32, feet (13, 30)."""
    c = Canvas(26, 32)
    c.poly([(6, 17), (20, 17), (23, 31), (3, 31)], T['WA0'])
    c.poly([(6, 17), (11, 17), (9, 31), (3, 31)], T['INK'])
    c.ellipse(13, 11, 7.5, 8, T['GR1'])
    c.ellipse(10.5, 12, 3.5, 6, T['GR0'])
    for x in (10.5, 16.5):
        c.ellipse(x, 10, 3, 3, T['DTR'])
        c.ellipse(x, 10, 2, 2, T['WA2'])
        c.ellipse(x + .3, 10.3, .8, .8, T['INK'])
    c.line([(10, 16), (16, 15 + frame)], 1.4, T['INK'])
    for x, y in ((6, 4), (9, 2), (18, 3)):
        c.line([(x, y + 2), (x - 2 + frame, y + 9)], 1.3, T['GR0'])
    c.line([(20, 20), (25, 13 + frame)], 1.6, T['BN2'])
    c.poly([(3, 23), (12, 21), (13, 27), (4, 28)], T['BN1'])
    return c.reduce(T['INK'])


def giant(frame):
    """Old Tamm, asleep sitting up. 60x44, anchor at the middle of his seat (30, 42)."""
    c = Canvas(60, 44)
    d = frame
    c.ellipse(30, 30 + d * .5, 22, 13 - d * .5, T['DT1'])
    c.ellipse(24, 32, 14, 10, T['DT0'])
    for side in (-1, 1):
        c.ellipse(30 + side * 20, 38, 9, 5, T['DT2'])
        c.ellipse(30 + side * 26, 40, 5, 3.5, T['BN0'])
    c.ellipse(32, 15 + d, 11, 10, T['BN1'])
    c.ellipse(28, 16 + d, 6, 8, T['BN0'])
    c.line([(27, 13 + d), (31, 14 + d)], 1.4, T['INK'])
    c.line([(36, 14 + d), (40, 13 + d)], 1.4, T['INK'])
    c.ellipse(34, 18 + d, 2.5, 3, T['BN0'])
    c.poly([(21, 19 + d), (44, 19 + d), (40, 34), (36, 29), (32, 38), (28, 30), (24, 34)], T['IR2'])
    c.poly([(21, 19 + d), (30, 20 + d), (28, 30), (24, 34)], T['IR1'])
    c.ellipse(33, 22 + d, 3, 1.4, T['INK'])
    c.poly([(21, 9 + d), (43, 9 + d), (36, 4), (16, 1), (24, 6)], T['CR0'])
    c.ellipse(16, 1.5, 2, 2, T['BN2'])
    return c.reduce(T['INK'])


def clock(frame):
    c = Canvas(24, 44)
    c.poly([(5, 10), (19, 10), (20, 43), (4, 43)], T['DT1'])
    c.poly([(5, 10), (9, 10), (8, 43), (4, 43)], T['DT0'])
    c.ellipse(12, 11, 10, 10, T['DTR'])
    c.ellipse(12, 11, 8, 8, T['BN2'])
    for k in range(12):
        a = k * math.pi / 6
        c.ellipse(12 + 6.4 * math.cos(a), 11 + 6.4 * math.sin(a), .6, .6, T['INK'])
    c.line([(12, 11), (12 - 4, 11 - 3)], 1.3, T['INK'])
    c.line([(12, 11), (12 + (1 if frame else -1), 4.5)], 1, T['CR1'])
    c.poly([(8, 25), (16, 25), (16, 40), (8, 40)], T['INK'])
    x = 10 if frame else 14
    c.line([(12, 26), (x, 36)], 1, T['IR2'])
    c.ellipse(x, 36, 2.4, 2.4, T['FL2'])
    return c.reduce(T['INK'])


def stargazer(frame):
    """A brass tube on three legs, and whoever is still looking through it. 30x30, feet (15, 28)."""
    c = Canvas(30, 30)
    for x in (5, 14, 22):
        c.line([(14, 17), (x, 29)], 1.4, T['DT2'])
    c.line([(6, 20), (24, 7)], 4.5, T['DTR'])
    c.line([(21, 9), (27, 5)], 6, T['OL2'])
    c.ellipse(27, 5, 1.6, 2.4, T['WA2'])
    c.ellipse(5, 17 + frame, 4, 4, T['VI1'])
    c.poly([(1, 19 + frame), (9, 19 + frame), (10, 28), (0, 28)], T['VI0'])
    c.ellipse(6.5, 17 + frame, .9, .9, T['WHITE'])
    return c.reduce(T['INK'])


def lantern_post(lit, frame):
    c = Canvas(18, 30)
    c.line([(9, 30), (9, 16)], 2.4, T['IR1'])
    c.line([(5, 29), (13, 29)], 2, T['IR1'])
    c.poly([(3, 7), (15, 7), (13, 17), (5, 17)], T['FL1' if lit else 'IR0'])
    if lit:
        c.ellipse(9, 12 + frame * .6, 2.6, 4, T['FL2'])
        c.ellipse(9, 13, 1.1, 2, T['WHITE'])
    c.line([(3, 7), (15, 7)], 1.8, T['IR2'])
    c.line([(5, 17), (13, 17)], 1.8, T['IR2'])
    c.line([(9, 8), (9, 17)], .9, T['INK'])
    c.poly([(5, 6), (9, 1), (13, 6)], T['IR1'])
    return c.reduce(T['INK'])


def headstone():
    c = Canvas(16, 20)
    c.poly([(2, 19), (2, 7), (5, 3), (11, 2), (14, 7), (14, 19)], T['IR1'])
    c.poly([(2, 19), (2, 7), (5, 3), (7, 3), (6, 19)], T['IR0'])
    for y, w in ((8, 4), (11, 3), (14, 4)):
        c.line([(9 - w / 2, y), (9 + w / 2, y)], 1, T['INK'])
    c.ellipse(4, 18, 3, 1.6, T['GR0'])
    return c.reduce(T['INK'])


def leaf(frame):
    c = Canvas(14, 16)
    y = frame
    c.poly([(2, 3 + y), (11, 1 + y), (12, 12 + y), (3, 14 + y)], T['BN2'])
    c.poly([(2, 3 + y), (5, 2 + y), (6, 13 + y), (3, 14 + y)], T['BN1'])
    for k in range(4):
        c.line([(5, 5 + k * 2 + y), (10, 4.4 + k * 2 + y)], .8, T['DT2'])
    c.ellipse(10.5, 11 + y, 1.6, 1.6, T['CR1'])
    return c.reduce(T['INK'])


def lock():
    c = Canvas(18, 22)
    c.line([(5, 10), (5, 4), (9, 1.5), (13, 4), (13, 10)], 2.6, T['IR2'])
    c.poly([(2, 9), (16, 9), (16, 21), (2, 21)], T['DTR'])
    c.poly([(2, 9), (6, 9), (6, 21), (2, 21)], T['DT2'])
    c.ellipse(9, 13.5, 2.2, 2.2, T['INK'])
    c.line([(9, 14), (9, 18)], 1.6, T['INK'])
    return c.reduce(T['INK'])


TOPC = dict(ink='INK', white='WHITE', f0='FL0', f1='FL1', f2='FL2', w1='WA1', w2='WA2', o1='OL1', o2='OL2',
            r='CR1', r2='CR2', g='GR2', s='IR1', s2='IR2', wood='DT2', wood2='DTR')
SUBC = dict(ink='INK', white='WHITE', f0='FL0', f1='FL1', f2='FL2', w1='WA1', w2='WA2', o1='OL1', o2='OL2',
            r='CR1', r2='CR2', g='GR2', s='ST2', s2='ST4', wood='PA0', wood2='PA1')


def bottle(pal, names):
    """An empty flask, the liquid is painted in behind it by the game. 14x18."""
    k = {a: pal[b] for a, b in names.items()}
    c = Canvas(14, 18)
    c.line([(5, 5), (5, 2), (9, 2), (9, 5), (13, 9), (13, 14), (10, 17), (4, 17), (1, 14), (1, 9), (5, 5)], 1.4, k['s2'])
    c.line([(5, 1.5), (9, 1.5)], 2.4, k['wood2'])
    c.line([(3.4, 9.5), (3.4, 13)], 1, k['white'])
    return c.reduce()


def relic(which, pal, names):
    k = {a: pal[b] for a, b in names.items()}
    c = Canvas(18, 18)
    if which == 0:                                        # thimble spade
        c.line([(4, 3), (10, 9)], 2.6, k['wood'])
        c.poly([(9, 8), (15, 10), (15, 15), (10, 15), (8, 10)], k['s2'])
    elif which == 1:                                      # glass eye
        c.ellipse(9, 9, 7, 6, k['white'])
        c.ellipse(10, 9, 3.6, 3.6, k['w2'])
        c.ellipse(10.4, 9, 1.6, 1.6, k['ink'])
    elif which == 2:                                      # moon lens
        c.ellipse(9, 8, 7, 7, k['wood2'])
        c.ellipse(9, 8, 5, 5, k['w1'])
        c.ellipse(7, 6, 2, 2, k['white'])
        c.line([(12, 13), (15, 17)], 2.4, k['wood'])
    elif which == 3:                                      # key
        c.ellipse(5, 6, 4, 4, k['o2'])
        c.ellipse(5, 6, 1.6, 1.6, k['ink'])
        c.line([(7, 8), (15, 16)], 2.2, k['o2'])
        c.line([(12, 13), (15, 10)], 1.8, k['o2'])
    elif which == 4:                                      # mask
        c.poly([(3, 3), (15, 3), (14, 11), (9, 17), (4, 11)], k['r'])
        c.ellipse(6.5, 7.5, 1.8, 1.4, k['ink'])
        c.ellipse(11.5, 7.5, 1.8, 1.4, k['ink'])
        c.line([(8, 12), (10, 12)], 1.2, k['f2'])
    else:                                                 # feather
        c.poly([(15, 2), (13, 11), (6, 15), (5, 10), (9, 5)], k['s2'])
        c.line([(3, 17), (14, 3)], 1.3, k['white'])
    return c.reduce(k['ink'])


def boss_asleep(frame):
    pix = boss(frame)
    for y in range(21, 40):                               # the lid comes down
        for x in range(21, 44):
            if (x - 32) ** 2 / 121 + (y - 30) ** 2 / 100 < 1:
                pix[y * 64 + x] = T['INK'] if y == 32 + frame else T['IR1']
    return pix


def lower():
    w = Canvas(256, 192, S['BK'])
    rng = random.Random(3)
    for side in (0, 1):                                   # carved stone rails
        x = 0 if side == 0 else 248
        w.poly([(x, 0), (x + 8, 0), (x + 8, 192), (x, 192)], S['ST1'])
        w.line([(x + (6 if side == 0 else 2), 0), (x + (6 if side == 0 else 2), 192)], 1.4, S['ST3'])
        for y in range(6, 192, 14):
            w.line([(x + 1, y), (x + 4, y + 4), (x + 7, y), (x + 4, y - 4), (x + 1, y)], 1.1, S['ST2'])
    for y in (20,):                                       # a moulding with a teal rule
        w.poly([(8, y), (248, y), (248, y + 3), (8, y + 3)], S['ST1'])
        w.line([(8, y + .7), (248, y + .7)], 1, S['ST3'])
        w.line([(14, y + 4), (242, y + 4)], 1, S['TL0'])
    gargoyle(w, 9, 150, 1)
    gargoyle(w, 247, 150, -1)
    edge = [(30, 118)]                                    # the parchment, torn at the edges
    for x in range(30, 227, 7):
        edge.append((x + rng.uniform(-2, 2), 118 + rng.uniform(-1.5, 1.5)))
    for y in range(121, 186, 6):
        edge.append((226 + rng.uniform(-2.5, 2), y))
    for x in range(226, 29, -7):
        edge.append((x + rng.uniform(-2, 2), 187 + rng.uniform(-1.5, 1.5)))
    for y in range(182, 120, -6):
        edge.append((30 + rng.uniform(-2, 2.5), y))
    w.poly([(x + 2, y + 2) for x, y in edge], S['INK'])
    w.poly(edge, S['PA1'])
    w.poly([(128 + (x - 128) * .96, 153 + (y - 153) * .93) for x, y in edge], S['PA2'])
    w.poly([(128 + (x - 128) * .9, 153 + (y - 153) * .86) for x, y in edge], S['PA3'])
    for x, y in ((8, 21), (248, 21)):
        knot(w, x + (3 if x < 128 else -3), y, 7, 'CR1', 'CR2')
    out = w.reduce()
    for _ in range(420):
        x, y = rng.randrange(32, 224), rng.randrange(122, 184)
        if out[y * 256 + x] == S['PA3']:
            out[y * 256 + x] = S['PA2']
    return out


def corner():
    """Carved bracket with a crimson knot for the corners of the upper screen (top left)."""
    c = Canvas(34, 34)
    c.poly([(0, 0), (34, 0), (30, 3), (13, 4), (4, 13), (3, 30), (0, 34)], T['IR1'])
    c.line([(32, 1.5), (13, 2), (2, 13), (1.5, 32)], 1.3, T['IR2'])
    c.line([(29, 4.5), (15, 6), (6, 15), (4.5, 29)], 1.2, T['INK'])
    for sx, sy in ((-4, 0), (4, 0), (0, -4), (0, 4)):
        x, y = 9 + sx, 9 + sy
        pts = [(x, y - 4.5), (x + 4.5, y), (x, y + 4.5), (x - 4.5, y), (x, y - 4.5)]
        c.line(pts, 2.6, T['INK'])
        c.line(pts, 1.3, T['CR1'])
    c.ellipse(9, 9, 2, 2, T['CR2'])
    return c.reduce(T['INK'])


# ---------------------------------------------------------------- writing it out
def arr(name, data):
    rows = [','.join(map(str, data[i:i + 48])) + ',' for i in range(0, len(data), 48)]
    return 'const uint8_t %s[%d] __attribute__((aligned(4))) = {\n%s\n};\n' % (name, len(data), '\n'.join(rows))


def main():
    out = ['/* generated by tools/make_art.py */\n#include "art.h"\n']
    for name, pal in (('pal_top', TOP), ('pal_sub', SUB)):
        flat = [v for _, rgb in pal for v in rgb]
        out.append(arr(name, flat))
    out.append(arr('tex_rock', masonry(11, 'RK1', 'RK0', 'RK2', 4, .28)))
    out.append(arr('tex_dirt', masonry(23, 'DT1', 'DT0', 'DT2', 5, .42)))
    out.append(arr('tex_bed', masonry(5, 'IR0', 'INK', 'IR1', 3, .15)))
    out.append(arr('tex_sand', speckle(9, 'DT2', 'DTR', 'DT1')))
    out.append(arr('tex_bg', backdrop()))

    sheets = [('spr_wick', 24, 30, 12, 28, [wick(p) for p in
                                            ('idle0', 'idle1', 'run0', 'run1', 'run2', 'run3', 'jump', 'fall')]),
              ('spr_corner', 34, 34, 0, 0, [corner()]),
              ('spr_sexton', 24, 32, 12, 30, [sexton(0), sexton(1)]),
              ('spr_moth', 34, 30, 17, 28, [moth(0), moth(1)]),
              ('spr_clerk', 26, 32, 13, 30, [clerk(0), clerk(1)]),
              ('spr_frog', 28, 22, 14, 20, [toad('sit'), toad('crouch')]),
              ('spr_giant', 60, 44, 30, 42, [giant(0), giant(1)]),
              ('spr_clock', 24, 44, 12, 42, [clock(0), clock(1)]),
              ('spr_ghost', 26, 30, 13, 28, [wraith(0), wraith(1)]),
              ('spr_spore', 26, 24, 13, 22, [cap(0), cap(1)]),
              ('spr_snuffer', 64, 64, 32, 52, [boss(0), boss(1)]),
              ('spr_asleep', 64, 64, 32, 52, [boss_asleep(0), boss_asleep(1)]),
              ('spr_stars', 30, 30, 15, 28, [stargazer(0), stargazer(1)]),
              ('spr_lantern', 18, 30, 9, 29, [lantern_post(False, 0), lantern_post(True, 0), lantern_post(True, 1)]),
              ('spr_grave', 16, 20, 8, 19, [headstone()]),
              ('spr_page', 14, 16, 7, 15, [leaf(0), leaf(1)]),
              ('spr_lock', 18, 22, 9, 21, [lock()]),
              ('spr_ember', 18, 22, 9, 20, [ember(0), ember(1)]),
              ('spr_bell', 20, 26, 10, 25, [bell()]),
              ('spr_font', 24, 24, 12, 23, [font_basin(0), font_basin(1)]),
              ('spr_flask', 14, 18, 7, 17, [bottle(T, TOPC)]),
              ('sub_flask', 14, 18, 0, 0, [bottle(S, SUBC)]),
              ('spr_relic', 18, 18, 9, 16, [relic(i, T, TOPC) for i in range(6)]),
              ('sub_relic', 18, 18, 0, 0, [relic(i, S, SUBC) for i in range(6)])]
    for name, w, h, ox, oy, frames in sheets:
        out.append(arr(name + '_pix', bytes().join(bytes(f) for f in frames)))
        out.append('const Sprite %s = { %d, %d, %d, %d, %s_pix };\n' % (name, w, h, ox, oy, name))
    out.append(arr('art_lower', lower()))
    with open(os.path.join(HERE, '..', 'source', 'art_data.c'), 'w', newline='\n') as f:
        f.write(''.join(out))

    head = ['/* generated by tools/make_art.py */', '#ifndef ART_H', '#define ART_H', '#include <stdint.h>']
    head += ['#define T_%s %d' % (n, i) for i, (n, _) in enumerate(TOP)]
    head += ['#define TOP_COLORS %d' % len(TOP)]
    head += ['#define S_%s_ %d' % (n, i) for i, (n, _) in enumerate(SUB)]
    head += ['#define SUB_COLORS %d' % len(SUB),
             'typedef struct { int w, h, ox, oy; const uint8_t *pix; } Sprite;',
             'typedef struct { int off, w, adv; } Glyph;',
             'typedef struct { int h; const Glyph *glyphs; const uint8_t *pix; } Font;',
             'extern const Font font_small, font_body, font_head, font_title;',
             'extern const uint8_t pal_top[], pal_sub[], tex_rock[], tex_dirt[], tex_bed[], tex_sand[], tex_bg[], art_lower[];',
             'extern const Sprite ' + ', '.join(n for n, *_ in sheets) + ';',
             '#endif', '']
    with open(os.path.join(HERE, '..', 'source', 'art.h'), 'w', newline='\n') as f:
        f.write('\n'.join(head))


if __name__ == '__main__':
    main()
