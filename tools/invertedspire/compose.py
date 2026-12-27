"""The score of The Inverted Spire. Writes one job file per tune for mix.c (run through make_music.sh).

compose.py OUTDIR [--check]

Time is counted in sixteenths. Every tune states how its bar divides (its groups) and all parts follow that.
A melody is 'D5:2 F5:1! -:3' (note:length, '!' accent, "'" short, '-' rest), bars split by '|'.
Chords are one token per bar, 'Gm9' or 'Am7b5,D7alt' (second chord from the second group on)."""
import array, math, os, struct, sys

FONT = os.environ.get('SOUNDFONT', 'FluidR3_GM.sf2')
RATE = 44100.0

# the three layers the game blends: the air of the place, the people playing in it, and alarm
BED = {'ghost', 'swell', 'atmos', 'halo', 'warm', 'strings', 'choir', 'oohs', 'sea', 'glass', 'organ', 'bells'}
# sections: a second desk, a touch sharp, a touch late, across the room
SECTION = {'strings': 9, 'choir': 11, 'oohs': 8, 'violin': 6, 'cello': 5, 'warm': 12, 'halo': 14}
NAMES = {'C': 0, 'C#': 1, 'Db': 1, 'D': 2, 'D#': 3, 'Eb': 3, 'E': 4, 'F': 5, 'F#': 6, 'Gb': 6, 'G': 7, 'G#': 8,
         'Ab': 8, 'A': 9, 'A#': 10, 'Bb': 10, 'B': 11}

DOR, MAJ, MIX, ALT = (0, 2, 3, 5, 7, 9, 10), (0, 2, 4, 6, 7, 9, 11), (0, 2, 4, 7, 9, 10), (0, 1, 3, 4, 6, 8, 10)
# name: (rootless voicing, notes a melody may sit on)
CHORDS = {
    'm7': ((3, 7, 10, 14), DOR), 'm9': ((3, 7, 10, 14), DOR), 'm11': ((3, 10, 14, 17), DOR),
    'm6': ((3, 7, 9, 14), DOR + (11,)), 'mM9': ((3, 7, 11, 14), (0, 2, 3, 5, 7, 8, 11)),
    'M7': ((4, 7, 11, 14), MAJ), 'M9': ((4, 7, 11, 14), MAJ), 'M7#11': ((4, 11, 14, 18), MAJ),
    '69': ((4, 7, 9, 14), MAJ), '7': ((4, 10, 14, 19), MIX), '9': ((4, 10, 14, 19), MIX), '13': ((4, 10, 14, 21), MIX),
    '7#11': ((4, 10, 14, 18), (0, 2, 4, 6, 7, 9, 10)), '7b9': ((4, 7, 10, 13), (0, 1, 4, 7, 8, 10)),
    '7alt': ((4, 8, 10, 15), ALT), 'm7b5': ((3, 6, 10, 12), (0, 2, 3, 5, 6, 8, 10)),
    'dim7': ((3, 6, 9, 14), (0, 2, 3, 5, 6, 8, 9, 11)), 'sus': ((5, 7, 10, 14), (0, 2, 5, 7, 9, 10)),
}

# instrument: GM program, level, pan, reverb, echo, vibrato, extra release
BAND = {
    'ghost': (92, .2, .5, .7, .35, .004, 1.2), 'swell': (119, .42, 0, .55, .15, 0, .1),
    'clean': (27, .85, -.35, .3, .3, 0, .5), 'nylon': (24, .8, -.4, .28, .08, 0, .25), 'harpsi': (6, .5, .42, .25, .06, 0, .2),
    'bass': (33, 1.05, 0, .05, 0, 0, .07), 'lead': (29, .55, .08, .3, .28, .006, .14), 'violin': (40, .7, -.18, .4, .12, .007, .18),
    'pizz': (45, .85, .25, .3, 0, 0, .15),
    'piano': (0, .75, -.25, .28, 0, 0, .2), 'rhodes': (4, .75, -.2, .35, .12, 0, .35), 'celesta': (8, .55, .45, .5, .25, 0, .8),
    'glock': (9, .4, .5, .5, .3, 0, .8), 'vibes': (11, .72, .3, .45, .2, 0, .9), 'marimba': (12, .8, .35, .25, .1, 0, .3),
    'xylo': (13, .6, .3, .3, .1, 0, .3), 'bells': (14, .55, .15, .6, .2, 0, 2.5), 'drawbar': (16, .42, .35, .35, 0, .002, .15),
    'organ': (19, .42, 0, .5, 0, 0, .25), 'steel': (25, .62, -.45, .2, 0, 0, .12), 'jazzgtr': (26, .75, .4, .28, .1, 0, .2),
    'dist': (30, .4, .5, .18, 0, 0, .08), 'drive': (29, .45, -.5, .18, 0, 0, .08), 'upright': (32, 1.1, 0, .08, 0, 0, .1),
    'fretless': (35, 1.0, 0, .14, 0, .003, .12), 'pick': (34, .9, 0, .05, 0, 0, .06), 'cello': (42, .8, .25, .4, 0, .006, .2),
    'harp': (46, .7, .4, .45, .2, 0, .9), 'timp': (47, .85, 0, .35, 0, 0, .8), 'strings': (48, .36, 0, .5, 0, 0, .5),
    'choir': (52, .42, 0, .6, 0, .003, .6), 'oohs': (53, .5, -.1, .6, .15, .004, .5), 'mute': (59, .7, .12, .35, .3, .005, .1),
    'horn': (60, .6, -.3, .5, 0, .003, .25), 'brass': (61, .52, .3, .3, 0, 0, .1), 'soprano': (64, .6, .15, .4, .25, .007, .14),
    'alto': (65, .65, -.15, .35, .15, .006, .12), 'tenor': (66, .72, .1, .38, .18, .006, .14),
    'bari': (67, .8, -.3, .3, 0, .004, .1), 'oboe': (68, .55, .2, .4, .15, .007, .12), 'clarinet': (71, .7, -.1, .32, .12, .005, .12),
    'flute': (73, .6, .3, .45, .25, .007, .15), 'warm': (89, .34, 0, .55, 0, 0, 1.2), 'halo': (94, .26, 0, .6, 0, 0, 1.5),
    'glass': (92, .28, .2, .6, .2, 0, 1.4), 'atmos': (99, .3, -.2, .6, .3, 0, 1.6), 'sea': (122, .22, 0, .4, 0, 0, 1.5),
}
# drum: kit, key, level, pan, reverb
DRUMS = {'kick': (16, 36, .85, 0, .06), 'snare': (16, 38, .6, -.05, .2), 'rim': (0, 37, .55, .2, .3), 'hat': (0, 42, .3, .3, .1),
         'foot': (0, 44, .3, .3, .1), 'ohat': (0, 46, .28, .3, .12), 'ride': (0, 51, .34, .35, .2), 'bell': (0, 53, .28, .35, .3),
         'crash': (0, 49, .4, -.3, .45), 'splash': (0, 55, .3, -.2, .45), 'tom1': (0, 48, .65, -.35, .3),
         'tom2': (0, 45, .7, .05, .3), 'tom3': (0, 41, .75, .35, .3), 'shaker': (0, 70, .3, -.4, .12),
         'wood': (0, 77, .45, .5, .3), 'tamb': (0, 54, .28, .45, .2), 'brush': (40, 38, .7, -.05, .25), 'swirl': (40, 40, .6, -.15, .3),
         'bkick': (40, 36, .7, 0, .08)}


def num(n):
    return 12 * (int(n[-1]) + 1) + NAMES[n[:-1]]


def parse(sym):
    root = sym[:2] if len(sym) > 1 and sym[1] in 'b#' else sym[:1]
    return NAMES[root], CHORDS[sym[len(root):]]


class Tune:
    def __init__(self, bpm, groups, swing=.5):
        self.bpm, self.groups, self.swing = bpm * .9, groups, swing      # a little slower than awake
        self.bar = sum(groups)
        self.marks = [sum(groups[:i]) for i in range(len(groups))]
        self.notes, self.changes, self.lines, self.bars = [], [], [], 0

    def time(self, step):
        """swung tunes delay the off-beat eighth; everything between stretches to suit"""
        beat, f = divmod(step, 4)
        s = self.swing
        g = f * s * 2 if f < 2 else 4 * s + (f - 2) * (1 - s) * 2
        return (beat * 4 + g) * 60 / self.bpm / 4

    # ---- harmony
    def form(self, at, chords):
        for b, tok in enumerate(chords.split()):
            parts = tok.split(',')
            where = [0, self.marks[len(self.marks) // 2] if len(self.marks) > 1 else self.bar // 2]
            for i, sym in enumerate(parts):
                self.changes.append(((at + b) * self.bar + where[i], sym))
        self.changes.sort(key=lambda c: c[0])

    def chord_at(self, step):
        sym = self.changes[0][1]
        for start, s in self.changes:
            if start <= step + 1e-6:
                sym = s
        return sym

    def voicing(self, sym, low):
        root, (shape, _) = parse(sym)
        return sorted(low + (root + i - low) % 12 for i in shape)

    # ---- playing
    def note(self, inst, step, length, midi, vel=88, stem=0):
        self.notes.append((inst, self.time(step), self.time(step + length) - self.time(step), midi, vel, stem))

    def mel(self, inst, at, text, vel=88, up=0, stem=0, gate=.95):
        for b, bar in enumerate(text.split('|')):
            step = (at + b) * self.bar
            end = step + self.bar
            for tok in bar.split():
                n, length = tok.split(':')
                loud, short = '!' in length, "'" in length
                length = int(length.rstrip("!'"))
                if n != '-':
                    self.note(inst, step, length * (.5 if short else gate), num(n) + up,
                              vel + (18 if loud else 0) + (6 if (step - (at + b) * self.bar) in self.marks else 0), stem)
                    self.lines.append((inst, step, length, num(n), at + b))
                    if not stem and (length >= 3 or len(self.lines) % 2):
                        # someone else is playing it too: late, high, and not quite in tune
                        self.note('ghost', step + 3, length, num(n) + up + 12.17, 52)
                step += length
            assert step == end, (inst, at + b, bar, step - end + self.bar)

    def comp(self, inst, at, count, rhythm, low=52, vel=66, roll=0.0):
        """play the written changes in a rhythm: x hit, X accent, o soft, - hold. A hit on the last
        off-beat before a new chord takes that chord early, the way a pianist would push it"""
        shapes = rhythm.split('|')
        for b in range(count):
            r = shapes[b % len(shapes)]
            assert len(r) == self.bar, (inst, r, len(r), self.bar)
            for i, c in enumerate(r):
                if c in 'xXo':
                    n = 1
                    while i + n < self.bar and r[i + n] == '-':
                        n += 1
                    step = (at + b) * self.bar + i
                    sym = self.chord_at(step + 2 if i == self.bar - 2 else step)
                    for k, m in enumerate(self.voicing(sym, low)):
                        self.note(inst, step + k * roll, n * (.9 if n > 1 else 1.4), m,
                                  vel + {'X': 18, 'x': 0, 'o': -18}[c] - k * 2 + (i * 5 + b * 3) % 7)

    def arp(self, inst, at, count, order, step=2, low=60, vel=64, ring=2.0):
        for b in range(count):
            for i in range(self.bar // step):
                s = (at + b) * self.bar + i * step
                c = order[i % len(order)]
                if c != '.':
                    tones = self.voicing(self.chord_at(s), low)
                    k = int(c)
                    self.note(inst, s, step * ring, tones[k % 4] + 12 * (k // 4),
                              vel + (14 if i * step in self.marks else 0))

    def walk(self, inst, at, count, vel=100):
        """a walking line: the root when the chord arrives, chord notes on the way, a semitone's lean into the next"""
        prev, way = 40, 1
        for b in range(count):
            for q in range(self.bar // 4):
                s = (at + b) * self.bar + q * 4
                sym, then = self.chord_at(s), self.chord_at(s + 4) if (at + b) * self.bar + self.bar > s + 4 or b + 1 < count else self.chord_at(at * self.bar)
                root, (shape, scale) = parse(sym)
                before = self.chord_at(s - 4) if s >= 4 else None
                pool = [m for m in range(29, 50) if (m - root) % 12 in scale]
                if sym != before:
                    m = min((m for m in range(29, 48) if m % 12 == root), key=lambda m: abs(m - prev))
                elif then != sym:
                    goal = min((m for m in range(29, 48) if m % 12 == parse(then)[0]), key=lambda m: abs(m - prev))
                    m = goal + (1 if prev > goal else -1)
                else:
                    ahead = [m for m in pool if (m - prev) * way > 1]
                    if not ahead:
                        way = -way
                        ahead = [m for m in pool if (m - prev) * way > 1]
                    m = min(ahead, key=lambda m: abs(m - prev))
                self.note(inst, s, 3.7, m, vel + (10 if q == 0 else 0) + (q % 2) * 4)
                prev = m

    def bass(self, inst, at, count, figure, vel=100, low=29):
        """a riff that follows the changes: 'r:6 5:4 r:2 7:4' (degrees r 3 5 7 9 and 8 for the octave)"""
        shapes = figure.split('|')
        for b in range(count):
            step = (at + b) * self.bar
            end = step + self.bar
            for tok in shapes[b % len(shapes)].split():
                d, length = tok.split(':')
                loud, short = '!' in length, "'" in length
                length = int(length.rstrip("!'"))
                if d != '-':
                    root, (shape, scale) = parse(self.chord_at(step))
                    third = 3 if 3 in scale and 4 not in shape else 4
                    fifth = 6 if 6 in shape and 3 in shape else 8 if 8 in shape else 7
                    seventh = 9 if 9 in shape and 10 not in scale else 11 if 11 in shape else 10
                    up = {'r': 0, '3': third, '5': fifth, '7': seventh, '8': 12, '9': 13 if 1 in scale else 14, 'l': -1}[d]
                    base = low + (root - low) % 12
                    self.note(inst, step, length * (.45 if short else .9), base + up, vel + (16 if loud else 0))
                step += length
            assert step == end, (inst, figure, step - end)

    def drums(self, at, count, stem=0, **parts):
        for name, pattern in parts.items():
            shapes = pattern.split('|')
            for b in range(count):
                p = shapes[b % len(shapes)]
                assert len(p) == self.bar, (name, p, len(p), self.bar)
                for i, c in enumerate(p):
                    if c in 'xXo':
                        self.note('@' + name, (at + b) * self.bar + i, 1, 0,
                                  {'X': 112, 'x': 86, 'o': 48}[c] + (i * 7 + b * 3) % 9 - 4, stem)

    def check(self, name):
        """long notes and notes on the strong points of the bar must agree with the chord under them"""
        bad = []
        for inst, step, length, midi, bar in self.lines:
            strong = (step % self.bar) in self.marks
            if length < 4 and not (strong and length >= 3):
                continue
            sym = self.chord_at(step + 2 if step % self.bar == self.bar - 2 else step)
            root, (_, scale) = parse(sym)
            if (midi - root) % 12 not in scale:
                bad.append('%s bar %d step %d: %s%d over %s' % (inst, bar, step % self.bar,
                           [k for k, v in NAMES.items() if v == midi % 12][-1], midi // 12 - 1, sym))
        for b in bad:
            print('  clash', name, b)
        return len(bad)


class SoundFont:
    def __init__(self, path):
        data = open(path, 'rb').read()
        assert data[:4] == b'RIFF' and data[8:12] == b'sfbk'
        chunks = {}

        def walk(at, end):
            while at < end:
                tag, size = data[at:at + 4], struct.unpack_from('<I', data, at + 4)[0]
                if tag == b'LIST':
                    walk(at + 12, at + 8 + size)
                else:
                    chunks[tag.decode()] = (at + 8, size)
                at += 8 + size + (size & 1)
        walk(12, len(data))
        self.data = data
        self.smpl = chunks['smpl'][0]

        def records(tag, fmt):
            at, size = chunks[tag]
            step = struct.calcsize(fmt)
            return [struct.unpack_from(fmt, data, at + i) for i in range(0, size, step)]
        self.phdr = records('phdr', '<20sHHHIII')
        self.pbag = records('pbag', '<HH')
        self.pgen = records('pgen', '<HH')
        self.inst = records('inst', '<20sH')
        self.ibag = records('ibag', '<HH')
        self.igen = records('igen', '<HH')
        self.shdr = records('shdr', '<20sIIIIIBbHH')

    def zones(self, bags, gens, first, last, link):
        """the zones of a preset or instrument, each with the shared settings laid underneath"""
        shared, out = {}, []
        for b in range(first, last):
            g = {op: amt for op, amt in gens[bags[b][0]:bags[b + 1][0]]}
            if link in g:
                z = dict(shared)
                z.update(g)
                out.append(z)
            elif b == first:
                shared = g
        return out

    def find(self, bank, program, key, vel=100):
        def inside(z, op, v):
            r = z.get(op, 0x7f00)
            return r & 255 <= v <= r >> 8
        for i, p in enumerate(self.phdr[:-1]):
            if p[2] == bank and p[1] == program:
                break
        else:
            raise KeyError((bank, program))
        for pz in self.zones(self.pbag, self.pgen, p[3], self.phdr[i + 1][3], 41):
            if not (inside(pz, 43, key) and inside(pz, 44, vel)):
                continue
            n = pz[41]
            for z in self.zones(self.ibag, self.igen, self.inst[n][1], self.inst[n + 1][1], 53):
                if inside(z, 43, key) and inside(z, 44, vel):
                    return z, pz
        raise KeyError((bank, program, key))


def signed(v):
    return v - 65536 if v > 32767 else v


# ------------------------------------------------------------------ the tunes
# Jazz harmony, not a jazz band: guitars, strings, choir, keys, bells and straight breakbeats.
# Each tune states its bar as groups; bass, chords and drums are all written to those groups.

def title():
    """The Inverted Spire. Seven eighths, counted 2+2+3: bells in fog, a clean guitar turning, then the whole spire."""
    t = Tune(104, (4, 4, 6))
    a = 'Dm9 BbM7#11 Gm11 A7alt Dm9 BbM7#11 EbM7#11 A7alt'
    b = 'Gm9 C13 FM9 BbM7#11 Em7b5 A7alt Dm9 A7alt'
    t.form(0, 'Dm9 Dm9 BbM7#11 A7alt')
    t.form(4, a); t.form(12, a); t.form(20, b)
    head = ('-:4 A4:2 D5:2 E5:6!|F5:4! E5:4 A4:6|-:4 Bb4:2 D5:2 C5:6!|C#5:4! F5:4 Eb5:6|'
            '-:4 A4:2 D5:2 A5:6!|G5:4! F5:4 E5:6|D5:4! F5:4 A5:6|G5:4! F5:4 C#5:6')
    bridge = ('Bb4:4! D5:4 A5:6|G5:4! E5:4 A4:6|A4:4! C5:4 G5:6|E5:4! D5:4 A5:6|'
              'Bb5:4! G5:4 D5:6|F5:4! C#5:4 C5:6|E5:4! D5:4 F5:6|G5:4! F5:4 C#5:6')
    for k, bar in enumerate((0, 2)):
        t.note('bells', bar * t.bar, 14, num('D4' if not k else 'A3'), 88)
    t.comp('halo', 0, 4, 'x-------------', 52, 60)
    t.note('atmos', 0, 4 * t.bar, num('D3'), 70)
    t.arp('clean', 0, 12, '0213243', 2, 55, 66)
    t.arp('harpsi', 2, 2, '4567654', 2, 55, 46)
    t.drums(3, 1, snare='........o.oxxX', tom3='x.......x.....')
    for start in (4, 12, 20):
        t.bass('bass', start, 8, "r:4! r:4 r:2 5:2 8:2|r:4! r:4 7:2 5:2 3:2")
        t.drums(start, 8, kick='x.......x..x..|x.x.....x.....', snare='....x.....o.x.|....x..o....x.', hat='x.x.x.x.x.x.x.')
        t.drums(start, 1, crash='X.............')
    t.mel('lead', 4, head, 92)
    t.comp('strings', 4, 8, 'x-------------', 52, 50)
    t.mel('violin', 12, head, 90)
    t.mel('cello', 12, head, 84, -12)
    t.arp('clean', 12, 8, '0123210', 2, 55, 58)
    t.comp('organ', 12, 8, 'x---x---x-----', 52, 60)
    t.mel('horn', 20, bridge, 92, -12)
    t.mel('violin', 20, bridge, 82)
    t.comp('drive', 20, 8, 'x---x---x-----', 45, 66)
    t.comp('choir', 20, 8, 'x-------------', 55, 62)
    t.arp('harpsi', 20, 8, '0123456', 2, 55, 54)
    t.note('bells', 20 * t.bar, 14, num('G3'), 80)
    t.drums(4, 24, stem=1, snare='..o...o....o.o', tamb='x.x.x.x.x.x.x.', tom3='........x.....')
    t.bars = 28
    return t


def threshold():
    """The Foundation. Setting out: a fingered bass riff, a breakbeat, and a guitar that knows where it is going."""
    t = Tune(108, (4, 4, 4, 4))
    a = 'Gm9 Gm9 Cm9 Cm9 Am7b5 D7alt Gm9 Am7b5,D7alt'
    b = 'EbM7 Ab13 DbM7 Gb7#11 Cm9 F13 BbM7 D7alt'
    t.form(0, 'Gm9 Gm9 Gm9 Am7b5,D7alt'); t.form(4, a); t.form(12, b); t.form(20, a)
    head = ('-:2 D5:2 G5:2 A5:2 Bb5:6! A5:2|-:4 F5:2 D5:2 A4:8|-:2 G4:2 C5:2 D5:2 Eb5:6! D5:2|-:4 Bb4:2 G4:2 D5:8|'
            '-:2 C5:2 Eb5:2 G5:2 A5:6! G5:2|F#5:4! Eb5:4 C5:2 Bb4:6|A4:4! Bb4:2 D5:2 -:8|-:2 G5:2 Eb5:2 C5:2 F#5:4! Eb5:4')
    mid = ('-:2 G5:2 Bb5:2 D6:2 C6:6! Bb5:2|Bb5:4! F5:4 C5:8|-:2 F5:2 Ab5:2 C6:2 Bb5:6! Ab5:2|E5:4! C5:4 Bb4:8|'
           '-:2 Eb5:2 G5:2 Bb5:2 D6:8!|C6:2 A5:2 G5:2 D5:2 A5:6! G5:2|F5:4! D5:4 A4:8|-:4 F5:2 Eb5:2 C5:4! Bb4:4')
    high = ('D5:2 G5:2 A5:2 Bb5:2 D6:4 C6:2 Bb5:2|A5:4! F5:2 D5:2 -:2 G5:6|-:2 Eb5:2 G5:2 Bb5:2 D6:2 C6:2 Bb5:4|'
            'G5:6! D5:2 -:4 C5:2 D5:2|Eb5:2 G5:2 Bb5:2 A5:2 G5:4 Eb5:4|D5:2 F5:2 Bb5:2 Ab5:2 F#5:4! C5:4|'
            'Bb4:2 D5:2 F5:2 A5:2 G5:8|-:4 C6:2 Bb5:2 G#5:4 F#5:4')
    riff = "r:3! r:3 8:2 r:3! 5:3 7:2|r:3! r:3 8:2 5:3! r:3 3:2"
    t.bass('bass', 0, 4, riff, 92)
    t.arp('clean', 0, 4, '01231231', 2, 55, 62)
    t.drums(0, 4, hat='x.x.x.x.x.x.x.x.', rim='....x.......x...')
    t.note('atmos', 0, 4 * t.bar, num('G2'), 60)
    for start in (4, 12, 20):
        t.bass('bass', start, 8, riff)
        t.drums(start, 8, kick='x.x.......xx....|x.x.....x.x.....', snare='....x..o.o..x..o|....x..o.o....x.',
                hat='x.x.x.x.x.x.x.x.')
        t.drums(start, 1, crash='X...............')
        t.drums(start + 7, 1, tom2='............x.x.')
    t.arp('clean', 4, 8, '01231231', 2, 55, 58)
    t.mel('lead', 4, head, 94)
    t.comp('strings', 12, 8, 'x---------------', 52, 54)
    t.comp('drive', 12, 8, 'x-----x-----x---', 45, 60)
    t.mel('violin', 12, mid, 90)
    t.mel('cello', 12, mid, 82, -12)
    t.arp('harpsi', 20, 8, '01231231', 2, 55, 58)
    t.comp('organ', 20, 8, 'x---------------', 52, 58)
    t.mel('lead', 20, high, 94)
    t.mel('celesta', 20, high, 58)
    t.drums(4, 24, stem=1, snare='.o....o....o....', kick='......x.......x.', ohat='..x...x...x...x.')
    t.bars = 28
    return t


def drowned():
    """The flooded storeys. Five, counted 3+2, under water: echoing guitar, a flute far off, slow heavy drums."""
    t = Tune(96, (12, 8))
    a = 'Em11 CM7#11 Em11 CM7#11 Am9 F#m7b5 CM7#11 B7alt'
    t.form(0, 'Em11 CM7#11 Em11 CM7#11'); t.form(4, a); t.form(12, a); t.form(20, a)
    head = ('-:4 B4:2 E5:2 A5:4! F#5:8|G5:4! E5:4 F#5:4 B4:8|-:4 D5:2 E5:2 B5:4! A5:8|G5:4! F#5:4 E5:4 D5:8|'
            '-:4 C5:2 E5:2 G5:4! B5:8|A5:4! E5:4 C5:4 B4:8|E5:4! G5:4 B5:4 F#5:8|G5:4! F5:4 D#5:4 C5:8')
    for a0 in (0, 4, 12, 20):
        n = 4 if a0 == 0 else 8
        t.bass('fretless', a0, n, "r:6! r:4 5:2 r:4! 7:4|r:6! r:4 8:2 7:4 5:4", 92)
        t.arp('clean', a0, n, '0.2.3.1.4.', 2, 52, 62)
        t.comp('warm', a0, n, 'x-------------------', 48, 46)
    for a0 in (4, 12, 20):
        t.drums(a0, 8, kick='x.........o.x.......', snare='......x.........x...', hat='x.x.x.x.x.x.x.x.x.x.')
    t.note('sea', 0, 8 * t.bar, num('C3'), 70)
    t.note('sea', 16 * t.bar, 8 * t.bar, num('C3'), 60)
    t.arp('glass', 0, 4, '3.5.6.7.2.', 2, 64, 56)
    t.mel('flute', 4, head, 84)
    t.mel('clean', 12, head, 96)
    t.mel('celesta', 12, head, 56)
    t.comp('choir', 12, 8, 'x-------------------', 55, 46)
    t.mel('violin', 20, head, 84)
    t.mel('cello', 20, head, 82, -12)
    t.comp('strings', 20, 8, 'x-------------------', 55, 50)
    for bar, n in ((1, 'B5'), (3, 'E6'), (9, 'G5'), (17, 'A5'), (25, 'E6'), (27, 'D#6')):
        t.note('celesta', bar * t.bar + 14, 2, num(n), 62)
    t.drums(4, 24, stem=1, snare='.........o.....o..oo', tom3='x...........x.......', shaker='x.x.x.x.x.x.x.x.x.x.')
    t.bars = 28
    return t


def amber():
    """The amber storeys. A slow three, warm and still: a music box, plucked guitar and a cello that sings."""
    t = Tune(112, (4, 4, 4))
    a = 'FM9 Ebm9 DbM7#11 C7alt FM9 Am7,D7alt Gm9 C13'
    b = 'BbM7#11 Bbm6 Am7 D7b9 Gm9 Db7#11 FM9 C7alt'
    t.form(0, 'FM9 Ebm9 DbM7#11 C7alt'); t.form(4, a); t.form(12, a); t.form(20, b); t.form(28, a)
    head = ('A4:8! E5:4|F5:8! Db5:4|C5:8! G5:4|E5:6! Eb5:2 Ab4:4|G4:4! C5:4 E5:4|E5:6! C5:2 F#5:4|D5:4! F5:4 A5:4|G5:6! E5:2 A4:4')
    mid = ('D5:4! F5:4 A5:4|G5:8! Db5:4|C5:4! E5:4 G5:4|F#5:8! Eb5:4|D5:4! F5:4 Bb5:4|B5:6! G5:2 F5:4|E5:4! A5:4 G5:4|Ab5:6! Eb5:2 Db5:4')
    box = ('-:4 A5:2 C6:2 E6:4|-:4 Bb5:2 Db6:2 F6:4|-:4 Ab5:2 C6:2 G6:4|-:4 E6:2 Bb5:2 Ab5:4')
    t.arp('celesta', 0, 4, '013245', 2, 64, 66)
    t.comp('warm', 0, 4, 'x-----------', 52, 52)
    t.note('atmos', 0, 4 * t.bar, num('F3'), 54)
    for a0 in (4, 12, 20, 28):
        t.bass('bass', a0, 8, "r:8! 5:4|r:6! r:2 8:4", 90)
        t.arp('nylon', a0, 8, '012321', 2, 52, 64)
    for a0 in (12, 20, 28):
        t.drums(a0, 8, kick='x......o....|x.........o.', snare='........x...', hat='x.x.x.x.x.x.')
    t.mel('cello', 4, head, 90, -12)
    t.comp('strings', 12, 8, 'x-----------', 55, 48)
    t.mel('violin', 12, head, 88)
    t.mel('clean', 20, mid, 98)
    t.mel('cello', 20, mid, 80, -12)
    t.comp('choir', 20, 8, 'x-----------', 55, 48)
    t.comp('organ', 28, 8, 'x-----------', 52, 54)
    t.mel('violin', 28, head, 92)
    t.mel('horn', 28, head, 76, -12)
    t.mel('celesta', 28, box + '|' + box.split('|')[0] + '|-:4 C6:2 E6:2 F#6:4|-:4 A5:2 D6:2 F6:4|-:4 E6:2 A5:2 G5:4', 56)
    t.drums(4, 32, stem=1, snare='....o..o..o.', tamb='x.x.x.x.x.x.', tom2='..........x.')
    t.bars = 36
    return t


def choir():
    """The choir lofts. Seven beats, counted 4+3, modal and huge: voices, organ, guitars, a procession of drums."""
    t = Tune(112, (16, 12))
    a = 'Dm11 Dm11 EbM7#11 EbM7#11 Dm11 Dm11 Bm7b5 BbM7#11'
    t.form(0, 'Dm11 Dm11 EbM7#11 EbM7#11'); t.form(4, a); t.form(12, a)
    head = ('A4:12! D5:4 G5:8 E5:4|D5:16! A4:4 C5:8|Bb4:12! D5:4 A5:8 G5:4|F5:16! D5:4 Eb5:8|'
            'A4:12! D5:4 C6:8 A5:4|G5:12! F5:4 E5:12|F5:12! E5:4 D5:8 A4:4|D5:16! E5:4 A4:8')
    for a0, n in ((0, 4), (4, 8), (12, 8)):
        t.bass('bass', a0, n, "r:6! r:6 8:4 r:4! 5:4 7:4|r:6! r:6 5:4 r:4! 8:4 5:4", 100)
        t.comp('oohs', a0, n, 'x---------------x-----------', 53, 58)
    for b in (0, 4, 8, 12, 16):
        t.note('bells', b * t.bar, 16, num('D4'), 72)
    t.comp('organ', 0, 4, 'x---------------------------', 48, 56)
    t.note('atmos', 0, 4 * t.bar, num('D3'), 72)
    t.drums(0, 4, tom3='x...............x...........', hat='....x.......x.......x.......')
    t.drums(4, 16, kick='x.........x.....x.....x.....|x.x.......x.....x...........', snare='............x.......x.......',
            hat='x.x.x.x.x.x.x.x.x.x.x.x.x.x.', tom2='..........................x.')
    t.comp('organ', 4, 8, 'x-----....x---..x---....x---', 52, 62)
    t.mel('violin', 4, head, 88)
    t.arp('harpsi', 4, 8, '01234567654321', 2, 52, 52)
    t.comp('drive', 12, 8, 'x-----....x---..x---....x---', 45, 70)
    t.comp('choir', 12, 8, 'x---------------x-----------', 60, 56)
    t.mel('lead', 12, head, 96)
    t.mel('horn', 12, head, 80, -12)
    t.arp('clean', 12, 8, '01234567654321', 2, 52, 56)
    t.note('@crash', 4 * t.bar, 1, 0, 90)
    t.note('@crash', 12 * t.bar, 1, 0, 100)
    t.drums(4, 16, stem=1, snare='...o.....o.o...o...o.o..o...', tamb='x.x.x.x.x.x.x.x.x.x.x.x.x.x.', tom1='..............x.........x.x.')
    t.bars = 20
    return t


def ossuary():
    """The bone storeys. Skeletons dancing: harpsichord, xylophone, plucked strings and a fast rattling break."""
    t = Tune(160, (4, 4, 4, 4))
    a = 'Cm6 Cm6 Ab7#11 G7b9 Cm6 Cm6 Ab7#11,G7b9 Cm6'
    b = 'Fm9 Fm9 Cm6 Cm6 D7#11 D7#11 Ab7#11 G7alt'
    t.form(0, 'Cm6 Cm6 Ab7#11 G7b9')
    for a0, f in ((4, a), (12, a), (20, b), (28, a), (36, a), (44, b)):
        t.form(a0, f)
    head = ("-:2 G4:2' C5:2' Eb5:2' G5:4! A5:2' G5:2'|-:2 Eb5:2' C5:2' A4:2' G4:6! -:2|C5:2' Eb5:2' F#5:2' Ab5:2' C6:4! Bb5:4|B5:4! Ab5:2' F5:2' D5:4! -:4|"
            "-:2 G4:2' C5:2' Eb5:2' G5:4! A5:2' G5:2'|C6:4! A5:2' G5:2' Eb5:6! -:2|F#5:2' Eb5:2' C5:2' Bb4:2' B4:2' D5:2' F5:2' Ab5:2'|G5:4! Eb5:2' D5:2' C5:4! -:4")
    mid = ("-:2 Ab4:2' C5:2' Eb5:2' G5:6! F5:2|-:2 C5:2' F5:2' Ab5:2' C6:4! Ab5:4|-:2 G4:2' C5:2' Eb5:2' A5:6! G5:2|-:4 Eb5:2' D5:2' C5:8!|"
           "-:2 F#4:2' A4:2' C5:2' E5:6! D5:2|-:2 A4:2' C5:2' F#5:2' G#5:4! F#5:4|C6:4! Ab5:2' F#5:2' Eb5:4! C5:4|B4:2' Eb5:2' F5:2' Ab5:2' B5:4! -:4")
    riff = "r:2! r:2 8:2 r:2 5:2! r:2 7:2 r:2"
    t.drums(0, 4, wood='x...x...x...x...|x...x.x.x...x...', rim='....x.......x...')
    t.bass('pizz', 0, 4, riff, 100, 36)
    for a0 in (4, 12, 20, 28, 36, 44):
        t.bass('bass', a0, 8, riff, 100)
        t.comp('pizz', a0, 8, "..x...x...x...x.", 52, 66)
        t.drums(a0, 8, kick='x.....x...x.....|x.x.......xx....', snare='....x..o.o..x...|....x.......x.o.',
                hat='x.x.x.x.x.x.x.x.')
    t.mel('harpsi', 4, head, 100)
    t.mel('xylo', 12, head, 90, 12)
    t.mel('harpsi', 12, head, 80, -12)
    t.mel('violin', 20, mid, 92)
    t.comp('organ', 20, 8, 'x---------------', 52, 54)
    t.mel('lead', 28, head, 92)
    t.mel('marimba', 28, head, 60, -12)
    t.comp('drive', 28, 8, 'x-....x-....x-..', 45, 64)
    t.mel('celesta', 36, head, 90)
    t.mel('violin', 36, head, 82)
    t.comp('choir', 36, 8, 'x---------------', 55, 52)
    t.mel('violin', 44, mid, 96)
    t.mel('harpsi', 44, mid, 88, -12)
    t.comp('drive', 44, 8, 'x-....x-....x-..', 45, 68)
    t.drums(4, 48, stem=1, snare='..o...o...o..o.o', tom3='x.......x.......', ohat='....x.......x...')
    t.bars = 52
    return t


def furnace():
    """The fires at the tip. Post-rock at full heat, every bar 3+3+2: one riff for guitars and bass, a wail above."""
    t = Tune(144, (6, 6, 4))
    a = 'Dm11 Dm11 Dm11 Ab13 Dm11 Dm11 Bbm9 A7alt'
    b = 'BbM7#11 C13 Am7 Dm9 Gm9 C13 Em7b5 A7alt'
    t.form(0, 'Dm11 Dm11 Dm11 A7alt'); t.form(4, a); t.form(12, a); t.form(20, b); t.form(28, a)
    riff = ("r:3! r:3 7:3! 5:3 r:2! 3:2|r:3! r:3 8:3! 7:3 5:4!|"
            "r:3! r:3 7:3! 5:3 r:2! 3:2|r:3! r:3 3:3! 5:3 8:2! 7:2")
    cry = ('D5:6! F5:6 G5:4|A5:12! E5:4|D5:6! F5:6 C6:4|Bb5:6! Gb5:6 F5:4|'
           'D5:6! A5:6 G5:4|C6:12! A5:4|Db6:6! Bb5:6 F5:4|Eb5:6! F5:6 C#6:4')
    sky = ('E5:12! D5:4|A5:12! E5:4|G5:6! E5:6 C5:4|F5:12! A5:4|Bb5:6! A5:6 F5:4|G5:12! E5:4|Bb5:6! G5:6 D5:4|F5:6! Eb5:6 C#5:4')
    for a0, n in ((0, 4), (4, 8), (12, 8), (28, 8)):
        t.bass('pick', a0, n, riff, 108, 26)
        t.bass('dist', a0, n, riff, 80, 38)
        t.bass('drive', a0, n, riff, 78, 45)
    t.note('atmos', 0, 4 * t.bar, num('D3'), 70)
    t.drums(0, 4, hat='x.x.x.x.x.x.x.x.', kick='x.....x.....x...')
    for a0 in (4, 12, 28):
        t.drums(a0, 8, kick='x.....x.....x...|x.....x..x..x...', snare='....x.....x...x.', hat='x.x.x.x.x.x.x.x.')
        t.note('@crash', a0 * t.bar, 1, 0, 100)
    t.comp('organ', 4, 8, '......x---..x---', 53, 76)
    t.mel('lead', 4, cry, 100)
    t.comp('organ', 12, 8, 'x-----x-----x---', 55, 62)
    t.mel('violin', 12, cry, 102)
    t.mel('lead', 12, cry, 90, -12)
    t.bass('bass', 20, 8, "r:6! r:6 r:4|r:6! 5:6 8:4", 100)
    t.arp('clean', 20, 8, '01234567', 2, 55, 66)
    t.comp('strings', 20, 8, 'x---------------', 55, 62)
    t.mel('horn', 20, sky, 92, -12)
    t.mel('violin', 20, sky, 86)
    t.drums(20, 8, kick='x.....x.....x...', snare='............x...', ride='x...x...x...x...')
    t.mel('lead', 28, cry, 104)
    t.mel('violin', 28, cry, 88)
    t.comp('brass', 28, 8, 'X-....X-....X-..', 55, 66)
    t.comp('choir', 28, 8, 'x---------------', 55, 58)
    t.drums(4, 32, stem=1, snare='..o.o...o.o..o..', tom2='...x.....x...x.x', ohat='x.....x.....x...')
    t.bars = 36
    return t


TUNES = [title, threshold, drowned, amber, choir, ossuary, furnace]


# ------------------------------------------------------------------ the sampler

def voices(font, bank, program, key, vel):
    """every recording the soundfont plays for this note (two, for the stereo ones)"""
    def inside(z, op, v):
        r = z.get(op, 0x7f00)
        return r & 255 <= v <= r >> 8
    for i, p in enumerate(font.phdr[:-1]):
        if p[2] == bank and p[1] == program:
            break
    else:
        raise KeyError((bank, program))
    out = []
    for pz in font.zones(font.pbag, font.pgen, p[3], font.phdr[i + 1][3], 41):
        if not (inside(pz, 43, key) and inside(pz, 44, vel)):
            continue
        n = pz[41]
        for z in font.zones(font.ibag, font.igen, font.inst[n][1], font.inst[n + 1][1], 53):
            if inside(z, 43, key) and inside(z, 44, vel):
                out.append((z, pz))
    return out


def onset(font, start, end, step, attack):
    """how long this recording takes to speak, so it can be started that much early and land on the beat"""
    block = 64
    x = array.array('h')
    x.frombytes(font.data[font.smpl + start * 2:font.smpl + min(end, start + int(.4 * RATE * step) + block) * 2])
    env, n = [], 0
    while True:
        a, b = int(n * block * step), int((n + 1) * block * step)
        if b > len(x) or a >= b:
            break
        rise = min(1.0, (n + .5) * block / RATE / attack)
        env.append(math.sqrt(sum(v * v for v in x[a:b]) / (b - a)) * rise)
        n += 1
    if not env:
        return 0.0
    top = max(env)
    first = next(i for i, v in enumerate(env) if v >= .45 * top)
    return min(.11, first * block / RATE)


def job(font, tune, path):
    samples, index, rows, early = [], {}, [], {}
    loop = tune.time(tune.bars * tune.bar)
    for inst, start, dur, midi, vel, stem in tune.notes:
        if inst[0] == '@':
            kit, key, level, pan, send = DRUMS[inst[1:]]
            bank, program, vib, echo, extra = 128, kit, 0, 0, 1.0
            level, send = level * .72, send + .18
        else:
            program, level, pan, send, echo, vib, extra = BAND[inst]
            bank, key = 0, midi
        vel = max(1, min(127, vel))
        layer = 2 if stem else 0 if inst in BED else 1
        if inst[0] != '@':                                     # hands are not clocks
            start += (((int(start * 997) * 31 + int(midi)) % 13) - 6) * .0011
        bend = (key - int(key)) * 100
        key = int(key)
        found = voices(font, bank, program, key, vel)
        while not found and inst[0] != '@' and 40 < key:         # past the top of the instrument: down an octave
            key -= 12
            found = voices(font, bank, program, key, vel)
        assert found, (inst, key)
        for z, p in found:
            def gen(op, default=0):
                v = signed(z[op]) if op in z else default
                return v + (signed(p[op]) if op in p and op not in (41, 43, 44) else 0)
            name, s0, s1, l0, l1, rate, root, fix, _, _ = font.shdr[z[53]]
            s0 += gen(0) + gen(4) * 32768
            s1 += gen(1) + gen(12) * 32768
            l0 += gen(2) + gen(45) * 32768
            l1 += gen(3) + gen(50) * 32768
            looped = z.get(54, 0) & 1 and l1 - l0 > 8 and inst[0] != '@'
            k = (s0, s1, l0 if looped else 0, l1 if looped else 0)
            if k not in index:
                index[k] = len(samples)
                samples.append(k)
            if z.get(58, 0xffff) < 128:
                root = z[58]
            cents = (key - root) * gen(56, 100) + gen(51) * 100 + gen(52) + fix + bend
            step = 2 ** (cents / 1200) * rate / RATE
            secs = lambda op, d=-12000: 2 ** (gen(op, d) / 1200)
            attack = max(.002, secs(34))
            if (k, key) not in early:
                early[k, key] = 0.0 if inst in ('sea', 'atmos', 'halo', 'warm') else onset(font, s0, s1, step, attack)
            # these swell for longer than the measurement sees
            if inst == 'swell':                                  # it should arrive, loudest, on the beat
                n = min(s1 - s0, int(3 * rate))
                x = array.array('h', font.data[font.smpl + s0 * 2:font.smpl + (s0 + n) * 2])
                peak = max(range(0, n - 400, 400), key=lambda i: sum(v * v for v in x[i:i + 400]))
                early[k, key] = (peak + 200) / step / RATE
                dur = 0.0
            lead = early[k, key] + {'cello': .055, 'choir': .05, 'oboe': .028, 'glass': .07}.get(inst, 0)
            fc = gen(8, 13500)
            gain = level * (vel / 127) ** 1.6 * 10 ** (-max(0, gen(48)) * .4 / 200)
            cut = 8.176 * 2 ** (fc / 1200) if fc < 13000 else 0
            if inst[0] != '@':                                 # played harder is played brighter
                bright = 2600 + 17000 * (vel / 127) ** 2
                cut = min(cut, bright) if cut else bright
            where = max(-1, min(1, pan + max(-1, min(1, gen(17) / 500)) * .7))
            if len(found) > 1:
                gain *= .75
            row = [index[k], layer, (start - lead) % loop, 9.0 if inst[0] == '@' else dur + lead,
                   step, gain, where, attack, secs(35), max(.02, secs(36)), min(96, max(0, gen(37)) / 10),
                   max(.05, min(3, secs(38)), extra), cut, send, vib, echo]
            if inst in SECTION:
                row[5] *= .72
                rows.append(tuple(row))
                row[2] = (row[2] + .014) % loop
                row[4] *= 2 ** (SECTION[inst] / 1200)
                row[6] = max(-1, min(1, -where + (.45 if where <= 0 else -.45)))
                row[14] = vib * .7
            rows.append(tuple(row))
    with open(path, 'wb') as f:
        f.write(struct.pack('<iif', int(round(loop * RATE)), len(samples), 3 * 60 / tune.bpm / 4))
        for s0, s1, l0, l1 in samples:
            f.write(struct.pack('<iii', s1 - s0, l0 - s0 if l1 else 0, l1 - s0 if l1 else 0))
            f.write(font.data[font.smpl + s0 * 2:font.smpl + s1 * 2])
        f.write(struct.pack('<i', len(rows)))
        for r in rows:
            f.write(struct.pack('<ii14f', *r))
    print('%-10s %3d bars %5.1f s %5d notes, started early by up to %d ms' % (
        tune_name, tune.bars, loop, len(rows), max(early.values()) * 1000))


if __name__ == '__main__':
    font = SoundFont(FONT)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    clashes = 0
    for i, make in enumerate(TUNES):
        tune_name = make.__name__
        tune = make()
        total = tune.bars * tune.bar
        roots = [parse(sym)[0] for _, sym in tune.changes]
        for bar in range(0, tune.bars, 8):                           # a breath drawn backwards into each section
            tune.note('swell', ((bar + 4) % tune.bars) * tune.bar, 1, 60, 80)
        for bar in range(0, tune.bars, 4):                           # and the floor humming underneath
            tune.note('halo', bar * tune.bar, 4 * tune.bar, 36 + parse(tune.chord_at(bar * tune.bar))[0], 46)
        clashes += tune.check(tune_name)
        if '--check' not in sys.argv:
            job(font, tune, os.path.join(out, 'job%d.bin' % i))
    print('%d melody notes clash with their chords' % clashes)
