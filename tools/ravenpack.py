#!/usr/bin/env python3
#
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#
"""What the level packs of Raven's two games have in common: hexenpack.py
and hereticpack.py each add what is their game's own.

A pack is one WHX, with a level and only the art it needs. The map is written
in the form that the engine reads in place (rp/src/doom/raven/hx_map.h), with
everything looked up by name already numbered; a pack holds single sprite
frames, worked out from the states each thing can reach; and the sounds are in
SOUNDS.DAT, which the game streams from the SD card."""
import argparse
import concurrent.futures
import itertools
import math
import multiprocessing
import os
import re
import struct
import subprocess
import sys
import zlib

from levelpack import read_wad, resample_sfx, write_music, write_wad

# What to try, from the best, until a pack fits: see --quality.
QUALITIES = (0, 60, 120, 180, 250, 320, 400, 500, 700)

# What PACK_FLASH has room for (rp/src/memmap_rp.ld).
BUDGET = 716 * 1024

# A flat for when none is needed: whd_gen wants two colours.
BLANK_FLAT = bytes(range(2)) * 2048

# The engine keeps heights in 16 bits, in eighths of a unit. Nobody sees
# the bottom of a pit deeper than that.
DEEPEST = 4095


def cstr(b):
    return b.split(b'\0')[0].decode('latin1').upper()


def fail(msg):
    sys.exit(f'{os.path.basename(sys.argv[0])}: {msg}')


def u16(v, what):
    if not 0 <= v <= 65535:
        fail(f'{v} {what} do not fit 16 bits')
    return v


def u8(v, what):
    if not 0 <= v <= 255:
        fail(f'{what} is {v}, which does not fit in a byte')
    return v


# Walls that are not there. BLANK is a row of pixels at the foot of nothing,
# which scripts give to what they open.
NO_TEXTURE = {'', '-', 'BLANK'}


class Wad:
    def __init__(self, path):
        self.lumps = read_wad(path)
        self.index = {}
        for i, (name, _) in enumerate(self.lumps):
            self.index.setdefault(name, i)

    def __contains__(self, name):
        return name in self.index

    def lump(self, name):
        if name not in self.index:
            fail(f'no {name} in the WAD')
        return self.lumps[self.index[name]][1]

    def section(self, start, end):
        return [(n, d) for n, d in self.lumps[self.index[start] + 1:self.index[end]] if d]


class Game:
    """What the engine's own source says about states, things and sounds.

    SOURCES are those whose functions are looked through for what they
    bring in; SFX is how the names of its sounds start, and NOSOUND is the
    one for none."""

    SOURCES = ()
    SFX = 'SFX_'
    NOSOUND = 'SFX_NONE'

    def __init__(self, src):
        self.src = src
        self.sfxre = r'\b' + self.SFX + r'\w+'
        def rd(f):
            return open(os.path.join(src, f), encoding='latin1').read()
        info = rd('info.cpp')
        self.states = {}
        for m in re.finditer(r'\{SPR_(\w+),\s*(\d+),\s*(-?\d+),\s*(?:AF_)?(\w+),\s*(S_\w+),[^}]*\},?\s*//\s*(S_\w+)', info):
            self.states[m[6]] = (m[1], int(m[2]) & 0x7fff, m[4], m[5])
        self.mobj = {}
        for m in re.finditer(r'\{\s*//\s*(MT_\w+)\s*\n(.*?)\n\s*\}', info, re.S):
            self.mobj[m[1]] = dict(
                num=int(re.search(r'(-?\d+),\s*//\s*doomednum', m[2])[1]),
                states=[s for s in re.findall(r'\bS_\w+', m[2]) if s != 'S_NULL'],
                sfx=[s for s in re.findall(self.sfxre, m[2]) if s != self.NOSOUND])
        self.by_num = {v['num']: k for k, v in self.mobj.items() if v['num'] > 0}
        self.sprites = re.findall(r'^\s*SPR_(\w+)', rd('info.h'), re.M)
        self.sfx = re.findall(r'^\s*(' + self.SFX + r'\w+)', rd('sounds.h'), re.M)
        # What sounds.cpp calls them: Hexen's SNDINFO maps those to lumps.
        self.sounds = rd('sounds.cpp')
        self.tags = re.findall(r'^\s*SOUND\("([^"]*)"', self.sounds, re.M)
        # The form of the map's lumps: their order, and its flags.
        hx_map = rd('../raven/hx_map.h')
        self.maplumps = [n for n in re.findall(r'^\s*HXL_(\w+),', hx_map, re.M) if n != 'LABEL']
        self.flags = {m[1]: int(m[2], 0) for m in re.finditer(r'^#define (LF_\w+|HXP_\w+)\s+(\w+)', hx_map, re.M)}
        self.funcs, self.text = {}, {}
        for f in self.SOURCES:
            t = re.sub(r'//.*', '', rd(f + '.cpp'))
            f = os.path.basename(f)
            self.text[f] = t
            for m in re.finditer(r'^(?:static\s+)?(?:void|boolean|mobj_t \*|int)\s*\*?\s*(\w+)\s*\([^;{]*\)\s*\{(.*?)^\}',
                                 t, re.S | re.M):
                self.funcs[m[1]] = re.sub(r'(case\s+|[=!]=\s*)(MT_|S_)\w+', '', m[2])

    @staticmethod
    def drops_in(text, drops):
        """What each monster drops, by a switch on what it is; `drops` is what
        comes before the name of the thing."""
        out, who = {}, []
        for m in re.finditer(r'case (MT_\w+)|' + drops + r'(MT_\w+)|(break)', text):
            if m[1]:
                who.append(m[1])
            elif m[2]:
                for w in who:
                    out.setdefault(w, []).append(m[2])
            else:
                who = []
        if len(out) < 10:
            fail(f'found what {len(out)} monsters drop, which is too few')
        return out

    STOP = re.compile(r'^(P_|S_|R_|G_|SB_|UI_|I_|M_|Z_)')

    def _calls(self, fn, seen):
        if fn in seen or fn not in self.funcs:
            return seen
        seen.add(fn)
        for c in re.findall(r'\b([A-Za-z_]\w+)\s*\(', self.funcs[fn]):
            if not self.STOP.match(c):
                self._calls(c, seen)
        return seen

    def closure(self, mobjs, states=()):
        """Every thing, state and sound that can follow from these."""
        todo, st = list(mobjs), list(states)
        M, S, F = set(), set(), set()
        while todo or st:
            while todo:
                m = todo.pop()
                if m in M or m not in self.mobj:
                    continue
                M.add(m)
                st += self.mobj[m]['states']
                F |= set(self.mobj[m]['sfx'])
            while st:
                s = st.pop()
                if s in S or s == 'S_NULL' or s not in self.states:
                    continue
                S.add(s)
                _, _, act, nxt = self.states[s]
                st.append(nxt)
                for f in self._calls(act, set()):
                    b = self.funcs[f]
                    todo += re.findall(r'\bMT_\w+', b)
                    st += [x for x in re.findall(r'\bS_\w+', b) if x in self.states]
                    F |= set(re.findall(self.sfxre, b))
        return M, S, F


class Data:
    """What the WAD's own tables say. A game's own has these to add:

    _mapinfo()       what PACKINFO is made of, by map
    _sndinfo(game)   {sound's name: lump}, {map: song}
    _switches(game)  (texture, texture, sound) each
    """

    def _animdefs(self, game):
        """('flat' or 'texture', [(name, tics, randmax)..]) each. They are in
        the code, but for Hexen's."""
        out = []
        for tex, end, start, speed in re.findall(r'\{\s*(true|false),\s*"(\w+)",\s*"(\w+)",\s*(\d+)\s*\}',
                                                 game.text['p_spec']):
            order = self.texorder if tex == 'true' else self.flatorder
            if start in order and end in order:
                out.append(('texture' if tex == 'true' else 'flat',
                            [(n, int(speed), 0) for n in order[order.index(start):order.index(end) + 1]]))
        if not out:
            fail('found no animations in p_spec')
        return out

    def __init__(self, wad, game):
        self.wad = wad
        pn = wad.lump('PNAMES')
        self.pnames = [cstr(pn[4 + 8 * i:12 + 8 * i]) for i in range(struct.unpack('<I', pn[:4])[0])]
        self.textures = {}
        for tl in ('TEXTURE1', 'TEXTURE2'):
            if tl not in wad:
                continue
            t = wad.lump(tl)
            n = struct.unpack('<I', t[:4])[0]
            for of in struct.unpack('<%dI' % n, t[4:4 + 4 * n]):
                pc = struct.unpack('<H', t[of + 20:of + 22])[0]
                pats = [struct.unpack('<hhH', t[of + 22 + 10 * j:of + 28 + 10 * j]) for j in range(pc)]
                self.textures.setdefault(cstr(t[of:of + 8]), (struct.unpack('<HH', t[of + 12:of + 16]), pats))
        self.texorder = list(self.textures)
        self.patches = dict(wad.section('P_START', 'P_END'))
        flats = [(n, d) for n, d in wad.section('F_START', 'F_END') if len(d) >= 4096]
        self.flatorder = [n for n, _ in flats]
        self.flats = dict(flats)
        self.sprites = dict(wad.section('S_START', 'S_END'))
        self.anims = self._animdefs(game)
        self.maps = self._mapinfo()
        self.snd, self.songs = self._sndinfo(game)
        sw = self._switches(game)
        self.switches = [s for s in sw if s[0] in self.textures and s[1] in self.textures]
        if not self.switches:
            fail('none of the switches in p_switch.cpp are in the WAD')


class Level:
    """One map; of Hexen's, for one class. A game's own has read() to add,
    which gives self.raw's records Hexen's form, and by default none of what
    only Hexen has."""

    SKY = 'F_SKY'           # the flat that is the sky
    OPTIONS = 31            # which of a thing's flags the engine wants
    strings = ()            # of its scripts
    VANISH = ()             # specials of lines whose middle texture can go
    CHANGES = 1             # what a switch can change of its line
    seqthings = ()          # which say what a sector sounds like

    def __init__(self, data, game, name, cls):
        self.d, self.g, self.name, self.cls = data, game, name, cls
        self.info = data.maps.get(name) or fail(f'nothing is known about {name}')
        i = data.wad.index[name]
        self.raw = dict(data.wad.lumps[i + 1:i + 12])
        recs = self.recs
        self.vertexes = recs('VERTEXES', '<hh')
        self.sides = [(a, b, cstr(t), cstr(o), cstr(m), s) for a, b, t, o, m, s in recs('SIDEDEFS', '<hh8s8s8sH')]
        self.segs = recs('SEGS', '<HHhHHh')             # v1 v2 angle line side offset
        self.ssectors = recs('SSECTORS', '<HH')         # numsegs firstseg
        self.sectors = [(f, c, cstr(a), cstr(b), l, sp, tg) for f, c, a, b, l, sp, tg in
                        recs('SECTORS', '<hh8s8shhh')]
        self.read()

    def recs(self, lump, fmt):
        n = struct.calcsize(fmt)
        r = self.raw[lump]
        return [struct.unpack(fmt, r[k:k + n]) for k in range(0, len(r) // n * n, n)]

    def read(self):
        """Sets lines, (v1, v2, flags, special, args[5], side, side) each,
        and things, (id, x, y, z, angle, type, options, special, args[5])."""
        raise NotImplementedError

    def polyobjs(self):
        return []

    def line_id(self, special, args, moves):
        """The id scripts know a line by, and what is left of the rest. It
        moves with a polyobj or not."""
        return 0, special, args

    # --- what it needs ---------------------------------------------------

    def textures_and_flats(self):
        T, F = {self.info['sky1'][0], self.info['sky2'][0]}, {self.SKY} | {f for s in self.sectors for f in s[2:4]}
        for s in self.sides:
            T |= {t for t in s[2:5] if t}
        T |= {s.upper() for s in self.strings if s.upper() in self.d.textures}
        T -= NO_TEXTURE
        F |= {s.upper() for s in self.strings if s.upper() in self.d.flats}
        for kind, pics in self.d.anims:
            r = {p[0] for p in pics}
            if kind == 'flat' and F & r:
                F |= r
            elif kind == 'texture' and T & r:
                T |= r
        # Its other side, but not every other switch that shares that side.
        T |= {t for a, b, _ in self.d.switches if a in T or b in T for t in (a, b)}
        for t in [t for t in T if t not in self.d.textures]:
            fail(f'{self.name} uses the texture {t}, which is not in the WAD')
        return T, F

    # --- the map in the engine's form ------------------------------------

    def convert(self, texnum, flatnum):
        """The map's lumps, given the pack's texture and flat numbering."""
        out, flag = {}, self.g.flags
        tex = lambda n: 0 if n in NO_TEXTURE else texnum[n]
        polys = self.polyobjs()
        polylines = {self.segs[s][3] for p in polys for s in p['segs']}
        polyverts = sorted({v for p in polys for s in p['segs'] for v in self.segs[s][:2]})

        # Vertexes: those that move with a polyobj go last, so that the
        # engine can keep just them in RAM.
        fixed = [i for i in range(len(self.vertexes)) if i not in set(polyverts)]
        for i, l in enumerate(self.lines):
            if i not in polylines and (l[0] in polyverts or l[1] in polyverts):
                fail(f'{self.name}: line {i} shares a vertex with a polyobj')
        vmap = {v: n for n, v in enumerate(fixed + polyverts)}
        out['VERTEXES'] = b''.join(struct.pack('<hh', *self.vertexes[v]) for v in fixed + polyverts)

        # Sides, each different one once.
        uniq, sidemap = {}, []
        for toff, roff, top, bot, mid, sec in self.sides:
            roff = ((roff + 128) & 255) - 128       # textures repeat every 128
            rec = struct.pack('<HBBBbh', sec, tex(top), tex(mid), tex(bot), roff, toff)
            sidemap.append(uniq.setdefault(rec, len(uniq)))
        out['SIDEDEFS'] = b''.join(uniq)

        # Lines. What a script, a switch or a polyobj can change about one
        # goes in LINESPEC, which the engine copies into RAM.
        swtex = {t for s in self.d.switches for t in s[:2]}
        scripted = any(s.upper() in self.d.textures for s in self.strings)
        lines, spec, texchanges = [], [], 0
        for i, (v1, v2, flags, special, a1, a2, a3, a4, a5, s0, s1) in enumerate(self.lines):
            f = flags & flag['LF_FLAGS']
            args = (a1, a2, a3, a4, a5)
            lineid, special, args = self.line_id(special, args, i in polylines)
            if special or lineid:
                f |= flag['LF_HASSPECIAL']
                spec.append(struct.pack('<HHBBBBBBBB', i, f, special, *args, lineid, 0))
            texs = [t for s in (s0, s1) if s != 0xffff for t in self.sides[s][2:5]]
            if (special and set(texs) & swtex) or special in self.VANISH or (lineid and scripted):
                f |= flag['LF_TEXMUTABLE']
                texchanges += 6 if lineid and scripted else self.CHANGES
            if i in polylines:
                f |= flag['LF_POLY']
            lines.append(struct.pack('<HHHHH', vmap[v1], vmap[v2], sidemap[s0],
                                     0xffff if s1 == 0xffff else sidemap[s1], f))
        out['LINEDEFS'] = b''.join(lines)
        out['LINESPEC'] = b''.join(spec)

        # Segs: six bytes, the offset through a table of the distinct ones.
        offsets = {0: 0}
        segs = []
        for v1, v2, _, line, side, off in self.segs:
            o = offsets.setdefault(off, len(offsets))
            v = vmap[v1] | vmap[v2] << 12 | (line | side << 12) << 24 | o << 37
            if max(vmap[v1], vmap[v2], line) > 4095 or o > 2047:
                fail(f'{self.name} is too big for the seg format')
            segs.append(struct.pack('<Q', v)[:6])
        out['SEGS'] = b''.join(segs)
        out['SEGOFFS'] = b''.join(struct.pack('<h', o) for o in offsets)
        out['SSECTORS'] = struct.pack('<%dH' % (len(self.ssectors) + 1), *[s[1] for s in self.ssectors],
                                      len(self.segs))
        for i, (n, first) in enumerate(self.ssectors):
            if first + n != (self.ssectors[i + 1][1] if i + 1 < len(self.ssectors) else len(self.segs)):
                fail(f'{self.name}: subsectors out of order')
        out['NODES'] = self._nodes()

        # Blockmap, without the polyobjs' lines: they move, and have their own.
        bm = struct.unpack('<%dh' % (len(self.raw['BLOCKMAP']) // 2), self.raw['BLOCKMAP'])
        orgx, orgy, bw, bh = bm[:4]
        out['BLOCKMAP'] = self._blockmap(bm, orgx, orgy, bw, bh, polylines)

        # Sectors, with what P_GroupLines would work out.
        seqtype = [0] * len(self.sectors)
        for t in self.seqthings:
            seqtype[self._sector_at(t[1], t[2])] = t[5] - 1400
        seclines = [[] for _ in self.sectors]
        for i, l in enumerate(self.lines):
            for s in {self.sides[s][5] for s in l[9:11] if s != 0xffff}:
                seclines[s].append(i)
        secs, linelist = [], []
        for i, (fl, ce, ff, cf, light, special, tag) in enumerate(self.sectors):
            fl, ce = max(fl, -DEEPEST), min(ce, DEEPEST)
            vs = [self.vertexes[v] for l in seclines[i] for v in self.lines[l][:2]] or [(0, 0)]
            x0, x1 = min(v[0] for v in vs), max(v[0] for v in vs)
            y0, y1 = min(v[1] for v in vs), max(v[1] for v in vs)
            box = (min((y1 - orgy + 32) >> 7, bh - 1), max((y0 - orgy - 32) >> 7, 0),
                   max((x0 - orgx - 32) >> 7, 0), min((x1 - orgx + 32) >> 7, bw - 1))
            secs.append(struct.pack('<hhBBBB2sHBB4Bhh', fl, ce, flatnum[ff], flatnum[cf], u8(light, 'light level'),
                                    u8(special, 'sector special'), self.sector_tag(tag, seqtype[i]),
                                    len(linelist), u8(len(seclines[i]), 'line count'), 0, *box,
                                    (x0 + x1) // 2, (y0 + y1) // 2))
            linelist += seclines[i]
        out['SECTORS'] = b''.join(secs)
        out['SECLINES'] = struct.pack('<%dH' % len(linelist), *linelist)
        out['REJECT'] = self._reject()

        # Things.
        special_args = {bytes(6): 0}
        things = []
        for tid, x, y, z, angle, typ, opt, sp, *args in self.things:
            a = special_args.setdefault(bytes([sp] + args), len(special_args))
            things.append(struct.pack('<hhhHBBBB', x, y, z, typ, (angle % 360) // 45, opt & self.OPTIONS,
                                      u8(tid, 'thing id'), u8(a, 'thing special')))
        out['THINGS'] = b''.join(things)
        out['THINGARG'] = b''.join(special_args)

        # Polyobjs: a record each, then their segs.
        recs, seglist = [], []
        for p in polys:
            recs.append(struct.pack('<hhhhBBBBHH', *p['anchor'], *p['spot'], p['tag'], p['mirror'], p['seq'],
                                    int(p['crush']), len(p['segs']), len(seglist)))
            seglist += p['segs']
        out['POLYOBJS'] = b''.join(recs) + struct.pack('<%dH' % len(seglist), *seglist)

        out['BEHAVIOR'] = self.raw.get('BEHAVIOR', b'')
        if list(out) != self.g.maplumps:
            fail(f"the map's lumps are not in hx_map.h's order: {' '.join(self.g.maplumps)}")
        self.counts = dict(polyverts=len(polyverts), polys=len(polys), texchanges=texchanges)
        return out

    def sector_tag(self, tag, seqtype):
        return bytes([u8(tag, 'sector tag'), seqtype])

    def _nodes(self):
        """rp2040-doom's whdnode_t: a child is found from its parent's own
        number, and its box is sixteenths of its parent's. Its code for two
        leaves has room for 63 either way, which these maps pass, so here
        there is one distance: the left leaf always follows the right."""
        raw = self.raw['NODES']
        nodes = [struct.unpack('<hhhh4h4hHH', raw[k:k + 28]) for k in range(0, len(raw), 28)]
        out = [b''] * len(nodes)

        def axis(lo, hi, plo, phi):
            """(sixteenth it starts at, sixteenths of the rest - 1), and the
            box that gives, which must hold lo..hi."""
            a = min(16 * (lo - plo) // (phi - plo), 15) if phi > plo else 0
            nlo = plo + ((a << 4) * (phi - plo) >> 8)
            b = max((16 * (hi - nlo) - 1) // (phi - nlo), 0) if phi > nlo else 0
            while True:
                nhi = nlo + ((b + 1) * (phi - nlo) >> 4)
                if nhi >= hi or b == 15:
                    break
                b += 1
            if not (0 <= a <= 15 and nlo <= lo and nhi >= hi):
                fail(f'{self.name}: node box {lo}..{hi} in {plo}..{phi}')
            return a << 4 | b, nlo, nhi

        todo = [(len(nodes) - 1, (-32768, 32767, -32768, 32767))]
        while todo:
            i, (px0, px1, py0, py1) = todo.pop()
            x, y, dx, dy, *box = nodes[i][:12]
            right, left = nodes[i][12:]
            if left & 0x8000:
                code = 0x8000 | self._near(i, left)
                if right & 0x8000:
                    code |= 0x4000
                if right != (left - 1 if right & 0x8000 else i - 1):
                    fail(f'{self.name}: node {i} is not in the usual order')
            else:
                if left != i - 1:
                    fail(f'{self.name}: node {i} is not in the usual order')
                code = 0x4000 | self._near(i, right) if right & 0x8000 else i - right
            lw, th = [], []
            for s, child in enumerate((right, left)):
                top, bottom, bl, br = box[4 * s:4 * s + 4]
                a, x0, x1 = axis(bl, br, px0, px1)
                b, y0, y1 = axis(bottom, top, py0, py1)
                lw.append(a)
                th.append(b)
                if not child & 0x8000:
                    todo.append((child, (x0, x1, y0, y1)))
            out[i] = struct.pack('<hhhhHBBBB', x, y, dx, dy, code, *lw, *th)
        return b''.join(out)

    def _near(self, node, leaf):
        return node - (leaf & 0x7fff) & 0x3fff

    def _sector_at(self, x, y):
        nodes = struct.unpack('<%dh' % (len(self.raw['NODES']) // 2), self.raw['NODES'])
        n = len(nodes) // 14 - 1
        while not n & 0x8000:
            r = nodes[14 * n:14 * n + 14]
            left = (y - r[1]) * r[2] > (x - r[0]) * r[3] if r[2] or r[3] else 0
            n = r[13 if left else 12] & 0xffff
        s = self.segs[self.ssectors[n & 0x7fff][1]]
        return self.sides[self.lines[s[3]][9 + s[4]]][5]

    @staticmethod
    def _blockmap(bm, orgx, orgy, w, h, skip):
        """Per row: where its cells start, and which of them have lines. Per
        cell with lines: that line | 0x8000 if one, else where its list
        is: a count, then deltas in one or two bytes."""
        rowsize = 2 + (w + 7) // 8
        rows, cells, lists, seen = [], [], bytearray(), {}
        for y in range(h):
            row = bytearray(rowsize)
            struct.pack_into('<H', row, 0, len(cells))
            for x in range(w):
                i = bm[4 + y * w + x] + 1
                ls = []
                while bm[i] != -1:
                    if (bm[i] & 0xffff) not in skip:
                        ls.append(bm[i] & 0xffff)
                    i += 1
                ls = sorted(set(ls))
                if not ls:
                    continue
                row[2 + x // 8] |= 1 << (x & 7)
                if len(ls) == 1:
                    cells.append(0x8000 | ls[0])
                    continue
                enc, last = bytearray([u8(len(ls), 'lines in a block')]), -1
                for l in ls:
                    dl = l - last - 1
                    enc += bytes([dl]) if dl < 128 else bytes([0x80 | dl >> 8, dl & 255])
                    last = l
                if bytes(enc) not in seen:
                    seen[bytes(enc)] = len(lists)
                    lists += enc
                cells.append(seen[bytes(enc)])
            rows.append(bytes(row))
        if len(lists) > 0x7fff:
            fail('blockmap too big')
        head = struct.pack('<hhHHHH', orgx, orgy, w, h, 12 + rowsize * h + (rowsize * h & 1), len(cells))
        body = b''.join(rows)
        return head + body + b'\0' * (len(body) & 1) + struct.pack('<%dH' % len(cells), *cells) + bytes(lists)

    def _reject(self):
        """Sectors that see the same sectors share a row and a column."""
        n, r = len(self.sectors), self.raw['REJECT']
        bits = int.from_bytes(r, 'little') if len(r) * 8 >= n * n else 0
        full = (1 << n) - 1
        rows = [bits >> (n * i) & full for i in range(n)]
        cols = [sum((rows[i] >> j & 1) << i for i in range(n)) for j in range(n)]
        classes = {}
        cls = [classes.setdefault((rows[i], cols[i]), len(classes)) for i in range(n)]
        k = len(classes)
        if k > 255:
            return b''                      # P_CheckSight then always looks
        rep = [cls.index(c) for c in range(k)]
        stride = (k + 7) // 8
        m = b''.join(sum((rows[a] >> b & 1) << j for j, b in enumerate(rep)).to_bytes(stride, 'little') for a in rep)
        return bytes([k, stride]) + bytes(cls) + m


def picture(raw, w=320, h=200):
    """A raw screen as a patch (posts of up to 100 rows: the row a post
    starts at has to fit in a byte below 255)."""
    cols, ofs, body = [], [], bytearray()
    for x in range(w):
        ofs.append(8 + 4 * w + len(body))
        for y in range(0, h, 100):
            px = raw[x + y * w:x + (y + min(100, h - y)) * w:w]
            body += bytes([y, len(px), px[0]]) + px + bytes([px[-1]])
        body.append(255)
    return struct.pack('<hhhh', w, h, 0, 0) + struct.pack('<%dI' % w, *ofs) + bytes(body)


class Posterizer:
    """Merges colours of a picture that are hard to tell apart.

    The packer codes each pixel by how common its colour is, and Hexen's
    art is noise across long ramps of nearly equal greys and browns. Giving
    a few of those the same colour saves far more than it shows: merges are
    taken in order of least error for the bits they save, until that costs
    more than `quality` allows."""

    def __init__(self, playpal):
        rgb = [playpal[3 * i:3 * i + 3] for i in range(256)]
        self.dist = [[2 * (a[0] - b[0]) ** 2 + 4 * (a[1] - b[1]) ** 2 + 3 * (a[2] - b[2]) ** 2 for b in rgb]
                     for a in rgb]
        self.known = {}         # by counts: the merges so far, and where the rest come from

    def table(self, counts, quality):
        """The colour to use for each colour, given how often each occurs."""
        to = list(range(256))
        if not quality:
            return to
        known, rest = self.known.setdefault(tuple(counts), ([], self.merges(counts)))
        members = {c: [c] for c in to}
        for i in itertools.count():
            if i == len(known):
                known.append(next(rest, (math.inf, 0, 0)))
            cost, keep, drop = known[i]
            if cost > quality:
                break
            members[keep] += members.pop(drop)
        for k, m in members.items():
            for c in m:
                to[c] = k
        return to

    def merges(self, counts):
        """(cost, colour kept, colour that becomes it) each, in the order that
        they are taken, which is the same whatever the quality."""
        log2 = lambda x: math.log2(x) if x else 0.0
        members = {c: [c] for c in range(256) if counts[c]}
        weight = {c: counts[c] for c in members}
        err = {c: 0 for c in members}
        best = {}

        def cost(a, b):
            n, m = weight[a], weight[b]
            saved = (n + m) * log2(n + m) - n * log2(n) - m * log2(m)
            keep = min((a, b), key=lambda k: sum(counts[c] * self.dist[c][k] for c in members[a] + members[b]))
            e = sum(counts[c] * self.dist[c][keep] for c in members[a] + members[b])
            return ((e - err[a] - err[b]) / saved if saved else 0), keep, e

        def nearest(a):
            return min(((*cost(a, b), b) for b in members if b != a), default=None)
        for a in members:
            best[a] = nearest(a)
        while len(members) > 2:
            a = min(best, key=lambda k: best[k][0])
            c, keep, e, b = best[a]
            drop = b if keep == a else a
            yield c, keep, drop
            members[keep] += members.pop(drop)
            weight[keep] += weight.pop(drop)
            err[keep] = e
            err.pop(drop)
            best.pop(drop)
            best[keep] = nearest(keep)
            for k in members:
                if k != keep:
                    if best[k][3] in (keep, drop):
                        best[k] = nearest(k)
                    else:
                        n = (*cost(k, keep), keep)
                        if n[0] < best[k][0]:
                            best[k] = n


def posts(patch):
    """Where a patch's pixels are: (offset, length) of each post."""
    w = struct.unpack('<H', patch[:2])[0]
    for p in set(struct.unpack('<%dI' % w, patch[8:8 + 4 * w])):
        while patch[p] != 255:
            yield p + 2, patch[p + 1] + 2
            p += patch[p + 1] + 4


def crop(patch, x0, x1, y0, y1):
    """Part of a patch: columns x0..x1-1 and rows y0..y1-1."""
    ofs = struct.unpack('<%dI' % struct.unpack('<H', patch[:2])[0], patch[8:8 + 4 * struct.unpack('<H', patch[:2])[0]])
    new, body = [], bytearray()
    for x in range(x0, x1):
        new.append(8 + 4 * (x1 - x0) + len(body))
        p = ofs[x]
        while patch[p] != 255:
            top, px = patch[p], patch[p + 3:p + 3 + patch[p + 1]]
            p += len(px) + 4
            a, b = max(top, y0), min(top + len(px), y1)
            if a < b:
                px = px[a - top:b - top]
                body += bytes([a - y0, len(px), px[0]]) + px + bytes([px[-1]])
        body.append(255)
    return struct.pack('<hhhh', x1 - x0, y1 - y0, 0, 0) + struct.pack('<%dI' % len(new), *new) + bytes(body)


def vpatch_list(src):
    """hx_vpatch.h's pictures: (number's name, kind)."""
    out = []
    for m in re.finditer(r'^HX_VPATCH(ES)?\((\w+),\s*([^)]*)\)', open(os.path.join(src, 'hx_vpatch.h')).read(), re.M):
        a = [x.strip() for x in m[3].split(',')]
        if not m[1]:
            out.append((m[2], a[0]))
        else:
            for i in range(int(a[0]), int(a[1]) + 1):
                n = 'AB'[i - 10] if m[2] == 'KEYSLOT' and i > 9 else str(i).zfill(int(a[2]))
                out.append((m[2] + n, a[3]))
    return out


class Packer:
    """A game's own has these to add, and what is None here:

    needs(lev)          the things, states and sounds the level can have
    vpatches(cls)       vpatch_list(), with the lumps to use
    unneeded_ui(num, lev)  whether a level can do without that picture
    extra_lumps(lev, texnum, flatnum)  the rest of FIXED
    level_splashes(lev)         full screen pictures for its own pack
    title_ui(num)       whether TITLE.WHX has that picture
    """

    GAME = DATA = LEVEL = None      # its classes
    CLASSES = ('',)                 # whose packs differ, by the letter in their names
    CROPS = {}                      # pictures that are part of another
    THIN_FRAMES = {}                # sprites that lose some frames: those kept, or {frame: the one to show}
    TERRAIN = {}                    # the flats that are not plain floor
    FIXED = ('PACKINFO', 'ANIMS', 'SWITCHES', 'TERRAIN', 'SNDDIR', 'AUTOPAGE')
    SPLASHES = ()                   # full screen pictures
    TEXTS = ()                      # lumps of text that TITLE.WHX has
    FULLGAME = None                 # a map that the demo has not

    def __init__(self, args):
        self.a = args
        self.wad = Wad(args.wad)
        self.g = self.GAME(args.src)
        self.d = self.DATA(self.wad, self.g)
        self.maps = [m for m in self.d.maps if m in self.wad]
        self.poster = Posterizer(self.wad.lump('PLAYPAL'))
        self.posterized = {}
        self.levels = {(m, c): self.LEVEL(self.d, self.g, m, c) for m in self.maps for c in args.classes}
        if len(self.g.tags) != len(self.g.sfx):
            fail(f'{len(self.g.tags)} sound names for {len(self.g.sfx)} sounds')
        self.sounds()

    def sounds(self):
        """SOUNDS.DAT: every sound, each on a sector boundary, for the game
        to stream. The packs have its directory, SNDDIR."""
        d, g = self.d, self.g
        lumps = [d.snd.get(t.lower()) for t in g.tags]
        # Shareware Heretic's GFRAG has no header, so no game can play it.
        have = {l: resample_sfx(self.wad.lump(l), self.a.sfx_rate) for l in sorted({l for l in lumps if l})
                if l in self.wad and self.wad.lump(l)[:2] == b'\3\0'}
        # Nor is one of 48 samples or fewer played by any: Strife has a silent one.
        have = {l: d for l, d in have.items() if struct.unpack('<I', d[4:8])[0] > 48}
        stem = os.path.join(self.a.outdir, 'SOUNDS')
        write_wad(list(have.items()), stem + '.wad')
        r = subprocess.run([self.a.whd_gen, '--sounds', stem + '.wad', stem + '.raw'], capture_output=True, text=True)
        if r.returncode:
            fail('sounds: whd_gen: ' + r.stderr[-300:])
        raw = open(stem + '.raw', 'rb').read()
        os.remove(stem + '.wad')
        os.remove(stem + '.raw')
        out, where, pos = bytearray(512), {}, 0
        for m in re.finditer(r'^LUMP \d+ (\S+) (\d+)$', r.stdout, re.M):
            n = int(m[2])
            where[m[1]] = (len(out) // 512, n)
            out += raw[pos:pos + n]
            out += bytes(-len(out) % 512)
            pos += n
        head = struct.pack('<4sHH', b'HXS1', self.a.sfx_rate, len(g.sfx)) + struct.pack('<I', zlib.crc32(out[512:]))
        out[:len(head)] = head
        open(stem + '.DAT', 'wb').write(out)
        self.snd = [where.get(l, (0, 0)) for l in lumps]
        for s, (_, n) in zip(g.sfx, self.snd):
            u16(n, 'bytes of ' + s)
        self.snddir = head + b''.join(struct.pack('<HH', *w) for w in self.snd)
        print(f'SOUNDS.DAT: {len(out):,} B, {len(have)} sounds')

    def build(self, name, cls, q):
        lev = self.levels.get((name, cls)) or fail(f'no {name} in the WAD')
        T, F = lev.textures_and_flats()
        M, S, SF = self.needs(lev)
        d, g = self.d, self.g
        lumps = [(name, b'')]
        nm = []

        # Numbering: texture 0 is "none"; what animates comes next, so the
        # engine's translation tables only cover those.
        texanims = [a[1] for a in d.anims if a[0] == 'texture' and {p[0] for p in a[1]} & T]
        flatanims = [a[1] for a in d.anims if a[0] == 'flat' and {p[0] for p in a[1]} & F]
        animtex = list(dict.fromkeys(p[0] for a in texanims for p in a))
        animflat = list(dict.fromkeys(p[0] for a in flatanims for p in a))
        sky = lev.SKY
        order = [d.texorder[0]] + animtex + [t for t in d.texorder if t in T and t not in animtex and t != d.texorder[0]]
        forder = [sky] + animflat + [f for f in d.flatorder if f in F and f not in animflat and f != sky]
        texnum = {t: i for i, t in enumerate(order)}
        flatnum = {f: i for i, f in enumerate(forder)}
        if len(order) > 255 or len(forder) > 255:
            fail(f'{name}: too many textures or flats')

        maplumps = lev.convert(texnum, flatnum)
        lumps += maplumps.items()
        nm += [('lump', n) for n in maplumps] + [('lump', name)]

        missing = [s for s in sorted(SF - {g.NOSOUND}) if not self.snd[g.sfx.index(s)][1]]

        # Pictures.
        vplumps = {}
        for num, kind, lump in self.vpatches(cls):
            if num in self.CROPS:
                raw = crop(self.wad.lump(self.CROPS[num][0]), *self.CROPS[num][1:])
            else:
                raw = d.sprites.get(lump) or (self.wad.lump(lump) if lump in self.wad else None)
            keep = raw is not None and not self.unneeded_ui(num, lev)
            nm.append(('vpatch', lump if keep else '-' + num, kind if keep else '-'))
            if keep:
                vplumps[lump] = raw

        # Frames of sprites.
        want = {}
        for s in S:
            spr, fr, _, _ = g.states[s]
            want.setdefault(spr, set()).add(fr)
        sprites, aliases = {}, []
        for spr in g.sprites:
            nm.append(('sprite', spr))
            if spr not in want:
                continue
            thin = self.THIN_FRAMES.get(spr)
            for f in sorted(want[spr]):
                ch = chr(65 + f)
                src = ch
                if isinstance(thin, dict):
                    src = thin.get(ch, ch)
                elif thin and ch not in thin:
                    src = max((c for c in thin if c < ch), default=thin[0])
                lump = next((n for n in d.sprites if n[:4] == spr and (n[4:6] in (src + '0', src + '1'))), None)
                if lump is None:
                    continue
                if src != ch:
                    aliases.append((spr, ch, src))
                sprites.setdefault(spr + src + '0', d.sprites[lump])
        nm += [('frame', *a) for a in aliases]

        # Textures and their patches.
        pats = sorted({p[2] for t in order for p in d.textures[t][1]})
        patidx = {p: i for i, p in enumerate(pats)}
        tex, offs = b'', []
        for t in order:
            (w, h), pl = d.textures[t]
            offs.append(4 + 4 * len(order) + len(tex))
            tex += struct.pack('<8sIHHIH', t.encode(), 0, w, h, 0, len(pl))
            tex += b''.join(struct.pack('<hhHHH', x, y, patidx[p], 0, 0) for x, y, p in pl)
            nm.append(('texture', t))
        order_p = [d.pnames[p] for p in pats]

        lumps += [('PLAYPAL', self.wad.lump('PLAYPAL')[:768]),
                  ('COLORMAP', self.wad.lump(lev.info['fadetable'] or 'COLORMAP')),
                  ('PNAMES', struct.pack('<I', len(pats)) + b''.join(p.encode().ljust(8, b'\0') for p in order_p)),
                  ('TEXTURE1', struct.pack('<I%dI' % len(order), len(order), *offs) + tex)]
        base = len(lumps)
        lumps += [(n, b'') for n in self.FIXED]
        nm += [('lump', n) for n in self.FIXED]
        # One table for all a sprite's frames, so that it does not flicker.
        lumps += [('S_START', b'')]
        for spr in sorted(want):
            lumps += self.art(q, 'S', spr, sorted(x for x in sprites.items() if x[0][:4] == spr))
        lumps += [('S_END', b''), ('P_START', b'')]
        for p in order_p:
            lumps += self.art(q, 'P', p, [(p, d.patches.get(p) or self.wad.lump(p))])
        lumps += [('P_END', b''), ('F_START', b'')]
        for f in forder:
            lumps += self.art(q, 'F', f, [(f, self.flat(f))])
        lumps += [('F_END', b'')]
        lumps += vplumps.items()
        self.splashes(self.level_splashes(lev), lumps, nm)
        info = lev.info
        anims = b''
        for a, num, kind in [(a, texnum, 0) for a in texanims] + [(a, flatnum, 1) for a in flatanims]:
            anims += struct.pack('<BB', kind, len(a)) + b''.join(struct.pack('<BBB', num[p], x, y) for p, x, y in a)
        sw = [s for s in d.switches if s[0] in texnum and s[1] in texnum]
        c = lev.counts
        flags = sum(g.flags['HXP_' + k.upper()] for k in ('lightning', 'doublesky', 'fadetable') if info[k])
        made = {
            'PACKINFO': struct.pack('<4sBBBBBBBBhhBBBBBBBB24s12s', b'HXP1', info['map'], self.CLASSES.index(cls), info['next'],
                                     info['cluster'], flags, info['cdtrack'], texnum[info['sky1'][0]],
                                     texnum[info['sky2'][0]], int(info['sky1'][1] * 256), int(info['sky2'][1] * 256),
                                     len(animtex) + 1, len(animflat) + 1, len(texanims) + len(flatanims), len(sw),
                                     u8(c['polyverts'], 'polyobj vertexes'), c['polys'], u8(c['texchanges'], 'texture changes'),
                                     info['warptrans'], info['name'].encode()[:23], d.songs.get(name, '').encode()[:11]),
            'ANIMS': anims,
            'SWITCHES': b''.join(struct.pack('<BBB', texnum[a], texnum[b], g.sfx.index(s)) for a, b, s in sw),
            'TERRAIN': bytes(self.TERRAIN.get(f, 0) for f in forder),
            'SNDDIR': self.snddir,
            **self.extra_lumps(lev, texnum, flatnum),
        }
        if 'AUTOPAGE' in self.FIXED:
            # The middle of the automap's parchment, for am_map.cpp to tile.
            made['AUTOPAGE'] = b''.join(self.wad.lump('AUTOPAGE')[y * 320 + 128:y * 320 + 192] for y in range(47, 111))
        lumps[base:base + len(self.FIXED)] = [(n, made[n]) for n in self.FIXED]
        return lumps, nm, missing

    def song_name(self, lump):
        return lump

    def flat(self, name):
        return self.d.flats[name][:4096]

    def level_splashes(self, lev):
        return ()

    def splashes(self, names, lumps, nm):
        """Full screen pictures."""
        for n in names:
            if n in self.wad:
                raw = self.wad.lump(n)
                lumps.append((n, picture(raw) if len(raw) == 64000 else raw))
                nm.append(('splash', n))

    def posterize(self, q, pictures, flat=False):
        """The same pictures with colours merged, all by one table."""
        counts = [0] * 256
        where = [[(0, len(p))] if flat else list(posts(p)) for p in pictures]
        for p, spans in zip(pictures, where):
            for o, n in spans:
                for c in p[o:o + n]:
                    counts[c] += 1
        to = bytes(self.poster.table(counts, q))
        out = []
        for p, spans in zip(pictures, where):
            b = bytearray(p)
            for o, n in spans:
                b[o:o + n] = p[o:o + n].translate(to)
            out.append(bytes(b))
        return out

    def art(self, q, kind, name, pictures):
        """posterize(), once per picture however many packs it is in."""
        key = (q, kind, name, tuple(n for n, _ in pictures))
        if key not in self.posterized:
            new = self.posterize(q, [p for _, p in pictures], kind == 'F')
            self.posterized[key] = [(n, p) for (n, _), p in zip(pictures, new)]
        return self.posterized[key]

    def title(self):
        """TITLE.WHX: the full screen pictures, and all the menus'."""
        nm = [('texture', '-'), ('lump', 'TITLEPAK'), ('lump', 'SNDDIR')]
        demo = b'\1' if self.FULLGAME not in self.wad else b'\0'
        lumps = [('TITLEPAK', demo), ('PLAYPAL', self.wad.lump('PLAYPAL')[:768]), ('COLORMAP', self.wad.lump('COLORMAP')),
                 ('SNDDIR', self.snddir), ('PNAMES', struct.pack('<I', 0)),
                 ('TEXTURE1', struct.pack('<II8sIHHIH', 1, 8, b'-', 0, 64, 64, 0, 0)),
                 ('S_START', b''), ('S_END', b''), ('P_START', b''), ('P_END', b''),
                 ('F_START', b''), (self.LEVEL.SKY, BLANK_FLAT), ('F_END', b'')]
        for num, kind, lump in self.vpatches(self.CLASSES[0]):
            keep = lump in self.wad and self.title_ui(num)
            nm.append(('vpatch', lump if keep else '-' + num, kind if keep else '-'))
            if keep:
                lumps.append((lump, self.wad.lump(lump)))
        self.splashes(self.SPLASHES, lumps, nm)
        for n in self.TEXTS:
            if n in self.wad:
                lumps.append((n, self.wad.lump(n)))
                nm.append(('lump', n))
        return lumps, nm, []

    def write(self, name, cls):
        """One pack, as good as fits."""
        q = self.a.quality
        if q is not None or not self.a.budget or name == 'TITLE':
            return self.write_at(name, cls, q or 0)
        pack = self.write_at(name, cls, QUALITIES[0])   # the quickest, and most fit
        if pack[1] <= self.a.budget:
            return pack
        lo, hi, last = 1, len(QUALITIES) - 1, None
        while lo < hi:
            mid = (lo + hi) // 2
            last = mid
            pack = self.write_at(name, cls, QUALITIES[mid])
            if pack[1] <= self.a.budget:
                hi = mid
            else:
                lo = mid + 1
        return pack if lo == last else self.write_at(name, cls, QUALITIES[lo])

    def write_at(self, name, cls, q):
        lumps, nm, missing = self.title() if name == 'TITLE' else self.build(name, cls, q)
        stem = os.path.join(self.a.outdir, name + cls)
        write_wad(lumps, stem + '.wad')
        open(stem + '.txt', 'w').write(''.join(' '.join(x) + '\n' for x in nm))
        r = subprocess.run([self.a.whd_gen, stem + '.wad', stem + '.WHX', stem + '.txt'], capture_output=True, text=True,
                           errors='replace')
        if r.returncode:
            fail(f'{name}{cls}: whd_gen: {r.stdout[-300:]}{r.stderr[-300:]}')
        with open(stem + '.WHX', 'r+b') as f:  # whdheader_t.hash: a saved game is for one pack
            crc = zlib.crc32(f.read())
            f.seek(16)
            f.write(struct.pack('<I', crc))
        sizes = [(m[1], int(m[2])) for m in re.finditer(r'^LUMP \d+ (\S*) (\d+)$', r.stdout, re.M)]
        if not self.a.keep:
            os.remove(stem + '.wad')
            os.remove(stem + '.txt')
        return name + cls, os.path.getsize(stem + '.WHX'), sizes, q, missing


def report(sizes):
    kinds, sec = {}, 'map'
    detail = {}
    for n, s in sizes:
        if n in ('S_START', 'P_START', 'F_START'):
            sec = {'S': 'sprites', 'P': 'patches', 'F': 'flats'}[n[0]]
        elif n == 'PLAYPAL':
            sec = 'misc'
        kinds[sec] = kinds.get(sec, 0) + s
        key = n[:4] if sec == 'sprites' else n
        detail.setdefault(sec, {})
        detail[sec][key] = detail[sec].get(key, 0) + s
        if n == 'F_END':
            sec = 'ui'
    return kinds, detail


def write_pack(name, cls):
    return packer.write(name, cls)


def main(kind, doc, src):
    """The command line of the game whose Packer `kind` is."""
    ap = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('wad')
    ap.add_argument('outdir')
    ap.add_argument(src, dest='src', required=True)
    ap.add_argument('--whd-gen', required=True)
    ap.add_argument('--maps')
    ap.set_defaults(classes=kind.CLASSES)
    if len(kind.CLASSES) > 1:
        ap.add_argument('--classes')
    ap.add_argument('--budget', type=int, default=BUDGET,
                    help='what PACK_FLASH has room for, in bytes (rp/src/memmap_rp.ld)')
    ap.add_argument('--quality', type=int,
                    help='how much error merging colours may cost, per bit it saves (0: leave them; '
                         'without this, the least that fits --budget)')
    ap.add_argument('--sfx-rate', type=int, default=5512)
    ap.add_argument('--keep', action='store_true', help="keep whd_gen's input")
    ap.add_argument('--report', action='store_true', help='say what takes the room')
    a = ap.parse_args()
    os.makedirs(a.outdir, exist_ok=True)
    p = kind(a)
    todo = [(m, c) for m in (a.maps.split(',') if a.maps else p.maps) for c in a.classes]
    if not a.maps:
        todo.append(('TITLE', ''))
    over = []
    if not a.maps:
        write_music([(n if n == 'GENMIDI' else 'D_' + p.song_name(n), d) for n, d in p.wad.lumps], a.outdir)
    # Forked, so that each worker has the packer as it is now; the packs of
    # one map share their art, so they go to the same one.
    global packer
    packer = p
    with concurrent.futures.ProcessPoolExecutor(mp_context=multiprocessing.get_context('fork')) as ex:
        for name, size, sizes, q, missing in ex.map(write_pack, *zip(*todo), chunksize=len(a.classes)):
            kinds, detail = report(sizes)
            print(f'{name}: {size:,} B at {q}; ' + ', '.join(f'{k} {v:,}' for k, v in kinds.items())
                  + (f'; no sound for {" ".join(missing)}' if missing else ''))
            if a.report:
                for k, v in detail.items():
                    print(f'   {k}: ' + ' '.join(f'{n}:{s}' for n, s in sorted(v.items(), key=lambda x: -x[1])[:28]))
            if a.budget and size > a.budget:
                over.append(f'{name} by {size - a.budget:,} B')
    if over:
        sys.exit('too big for flash: ' + ', '.join(over))

