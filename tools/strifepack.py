#!/usr/bin/env python3
#
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#
"""Build level packs from the demo of Strife (STRIFE0.WAD).

A trial, to see whether they fit: no engine reads these yet. It does as
tools/hereticpack.py does for MD/Heretic (see ravenpack.py for what they
share), with the states, things and so on read from Chocolate Strife's own
source.

    strifepack.py STRIFE0.WAD OUTDIR --strife-src chocolate-doom/src/strife \\
        --whd-gen build/data/whd_gen/whd_gen_hexen [--maps MAP33]
        [--budget BYTES] [--quality N] [--report]

The demo is not the full game with fewer levels: its conversations are in an
older form, which Chocolate Strife does not read, and number what they give
and take by an older list of things. TEASER_THINGS turns those into the full
game's.

The pictures behind some conversations are not in the packs: they are
M_*.PIC, 320x200 raw, for the game to read from the SD card to the screen.
"""
import math
import os
import re
import struct

from ravenpack import BLANK_FLAT, Data, Game, Level, Packer, fail, main

FULLGAME = 'MAP01'                      # the demo has 32 to 34

# The demo's numbers for things that differ from the full game's, found by
# setting its conversations beside the same ones in STRIFE1.WAD. Speakers are
# as in the full game but for the guards and beggars, who are not all there.
TEASER_THINGS = {
    53: 'MT_SHADOWGUARD', 54: 'MT_GUARD1', 55: 'MT_GUARD2', 56: 'MT_GUARD3', 57: 'MT_GUARD4', 58: 'MT_GUARD5',
    38: 'MT_BEGGAR1', 39: 'MT_BEGGAR1', 40: 'MT_BEGGAR2', 41: 'MT_BEGGAR3', 42: 'MT_BEGGAR4', 62: 'MT_BEGGAR5',
    124: 'MT_INV_MED1', 125: 'MT_INV_MED2', 126: 'MT_INV_MED3', 128: 'MT_INV_ARMOR2', 129: 'MT_INV_ARMOR1',
    134: 'MT_KEY_TRAVEL', 141: 'MT_KEY_GOLD', 143: 'MT_KEY_SILVER', 148: 'MT_KEY_BRASS', 160: 'MT_INV_SUIT',
    165: 'MT_MONY_1', 166: 'MT_MONY_10', 170: 'MT_INV_CHALICE', 177: 'MT_ACLIP', 178: 'MT_AAMMOBOX',
    184: 'MT_AAROW', 185: 'MT_INV_SATCHEL', 192: 'MT_CROSSBOW', 297: 'MT_TOKEN_AMMO', 298: 'MT_TOKEN_HEALTH',
    300: 'MT_TOKEN_ALARM', 301: 'MT_TOKEN_DOOR1', 302: 'MT_TOKEN_SHOPCLOSE', 303: 'MT_TOKEN_PRISON_PASS',
    304: 'MT_TOKEN_STAMINA', 305: 'MT_TOKEN_NEW_ACCURACY', 306: 'MT_FIELDGUARD', 307: 'MT_TOKEN_TOUGHNESS',
    308: 'MT_TOKEN_ACCURACY',
}

# Who has a picture behind what they say, as the full game's conversations
# have it: the demo has the same three pictures, but does not say whose.
PORTRAITS = {('MAP33', 'HARRIS'): 'M_PEAS1', ('MAP33', 'GOVERNOR MOUREL'): 'M_PEAS7', ('MAP34', 'MACIL'): 'M_LEDR0'}

# MAP33, the town, is far bigger than any level of Hexen's demo. It fits with
# this and with its colours merged (see StrifePacker.art). The other two fit
# as they are.
TOWN = 'MAP33'
TOWN_FRAMES = {
    'XBOW': {'F': 'A', 'G': 'A', 'I': 'H', 'J': 'H'},   # it no longer kicks as it is loaded
    'WAVE': 'AC',               # the player's hands on fire
    'ROB2': {'H': 'G', 'J': 'I', 'L': 'K', 'N': 'M', 'O': 'M', 'Q': 'A'},       # the crusader comes apart
    'BURN': 'ACEGIKMOQSUV',     # anyone else on fire
    'BART': 'ACEGIKL',          # a barrel going up
}

# What picks each weapon up, in weapontype_t's order, and what each looks like
# in the player's hands.
WEAPONS = (None, 'MT_CROSSBOW', 'MT_RIFLESTAND', 'MT_MISSILELAUNCHER', 'MT_GRENADELAUNCHER', 'MT_FLAMETHROWER',
           'MT_BLASTER', 'MT_SIGIL_A', 'MT_CROSSBOW', 'MT_GRENADELAUNCHER', 'MT_BLASTER')

HANDS = {'PNCH', 'XBOW', 'RIFG', 'RIFF', 'FLMT', 'FLMF'}

BLANK_PATCH = struct.pack('<4hIB', 1, 1, 0, 0, 12, 255)

ALWAYS = {'MT_STRIFEPUFF', 'MT_SPARKPUFF', 'MT_BLOOD_DEATH', 'MT_TFOG', 'MT_IFOG'}


def uncomment(t):
    return re.sub(r'/\*.*?\*/', '', t, flags=re.S)


class StrifeGame(Game):
    SOURCES = ('p_enemy', 'p_pspr', 'p_mobj', 'p_user', 'p_inter', 'p_map', 'p_spec', 'p_telept', 'p_switch',
               'p_doors', 'p_floor', 'p_plats', 'p_ceilng', 'p_lights', 'p_dialog', 'p_tick', 'g_game', 'st_stuff',
               'm_menu', 'd_items')
    SFX = 'sfx_'
    NOSOUND = 'sfx_None'

    def __init__(self, src):
        self.src = src
        self.sfxre = r'\bsfx_\w+'

        def rd(f):
            return open(os.path.join(src, f), encoding='latin1').read()
        info, head = rd('info.c'), re.sub(r'//.*', '', rd('info.h'))

        def enum(name, text=head):
            body = re.search(r'typedef enum\s*\{([^}]*)\}\s*' + name, text)[1]
            return [x.split('=')[0].strip() for x in body.split(',') if x.strip()][:-1]
        self.states = {m[1]: (m[2], int(m[3]) & 0x7fff, m[5], m[6]) for m in re.finditer(
            r'/\*(S_\w+)\*/\s*\{\s*SPR_(\w+),\s*(\d+),\s*(-?\d+),\s*\{\s*(\w+)\s*\},\s*(S_\w+)\s*\}', info)}
        self.mobj = {}
        for m in re.finditer(r'\{\s*/\*(MT_\w+)\*/(.*?)\n\s*\},', info, re.S):
            self.mobj[m[1]] = dict(
                num=int(re.search(r'(-?\d+),\s*//doomednum', m[2])[1]),
                states=[s for s in re.findall(r'\bS_\w+', m[2]) if s != 'S_NULL'],
                sfx=[s for s in re.findall(self.sfxre, m[2]) if s != self.NOSOUND])
        self.types = enum('mobjtype_t')
        for what, got, want in (('states', self.states, enum('statenum_t')), ('things', self.mobj, self.types)):
            if set(got) != set(want):
                fail(f'read {len(got)} {what} from info.c, not {len(want)}')
        self.by_num = {}
        for k in self.types:                    # the first of a number: P_SpawnMapThing
            if self.mobj[k]['num'] > 0:
                self.by_num.setdefault(self.mobj[k]['num'], k)
        self.sprites = re.findall(r'"(\w{4})"', info[info.index('sprnames['):info.index('state_t')])
        sounds = re.sub(r'//.*', '', rd('sounds.h'))
        self.sfx = enum('sfxenum_t', sounds)
        self.sounds = re.sub(r'^\s*#.*', '', rd('sounds.c'), flags=re.M)
        self.tags = re.findall(r'^\s*SOUND(?:_LINK)?\("(\w+)"', self.sounds, re.M)
        self.mapnames = dict(re.findall(r'#define HUSTR_(\d+)\s+"([^"]*)"', rd('d_englsh.h')))
        here = os.path.dirname(os.path.abspath(__file__))
        self.map_form(open(os.path.join(here, '../rp/src/doom/raven/hx_map.h')).read())
        self.functions({f: uncomment(rd(f + '.c')) for f in self.SOURCES})
        # What a monster drops if its conversation does not say.
        self.drops, who = {}, []
        for m in re.finditer(r'case (MT_\w+)|\bitem = (MT_\w+)|(break)', self.killed()):
            if m[1]:
                who.append(m[1])
            elif m[2]:
                for w in who:
                    self.drops.setdefault(w, []).append(m[2])
            else:
                who = []
        if len(self.drops) < 10:
            fail(f'found what {len(self.drops)} monsters drop, which is too few')

    def killed(self):
        t = self.text['p_inter']
        t = t[t.index('P_DialogFind(target->type'):]
        return t[t.index('switch'):t.index('MT_TOKEN_SHOPCLOSE')]


class Speech:
    """One of the demo's conversations: ZDoom's FTeaserSpeech."""

    SIZE, CHOICE = 1488, 228

    def __init__(self, raw, game):
        def text(a, n):
            return raw[a:a + n].split(b'\0')[0].decode('latin1')

        def thing(n):
            return None if n in (0, -1) else TEASER_THINGS.get(n) or game.types[n]
        who, drop, self.voice = struct.unpack('<3i', raw[:12])
        self.who, self.drop = thing(who), thing(drop)
        self.name, self.text = text(12, 16), text(28, 320)
        self.choices = []
        for c in range(5):
            o = 348 + c * self.CHOICE
            give, *need = struct.unpack('<7i', raw[o:o + 28])
            link, log = struct.unpack('<2i', raw[o + 140:o + 148])
            if text(o + 28, 32):
                self.choices.append((thing(give), [thing(n) for n in need[:3]], need[3:], text(o + 28, 32),
                                     text(o + 60, 80), text(o + 148, 80), link, log))

    @classmethod
    def lump(cls, raw, game):
        if len(raw) % cls.SIZE:
            fail(f"{len(raw)} bytes of conversation, which is not the demo's form")
        return [cls(raw[i:i + cls.SIZE], game) for i in range(0, len(raw), cls.SIZE)]


class StrifeData(Data):
    def __init__(self, wad, game):
        for i, (n, d) in enumerate(wad.lumps):
            if n in ('TEXTURE1', 'TEXTURE2'):
                wad.lumps[i] = (n, self.doom_textures(d))
        super().__init__(wad, game)
        self.speech = {n: Speech.lump(wad.lump(n), game) for n in wad.index if re.fullmatch(r'SCRIPT\d\d', n)}

    @staticmethod
    def doom_textures(t):
        """TEXTURE1 in Doom's form, which has fields that Strife left out."""
        n = struct.unpack('<I', t[:4])[0]
        offs, body = [], b''
        for o in struct.unpack('<%dI' % n, t[4:4 + 4 * n]):
            name, masked, w, h, count = struct.unpack('<8sIHHH', t[o:o + 18])
            offs.append(4 + 4 * n + len(body))
            body += struct.pack('<8sIHHIH', name, masked, w, h, 0, count)
            for k in range(count):
                body += t[o + 18 + 6 * k:o + 24 + 6 * k] + bytes(4)
        return struct.pack('<%dI' % (n + 1), n, *offs) + body

    def _animdefs(self, game):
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

    def _mapinfo(self):
        maps = {}
        for name in self.wad.index:
            if re.fullmatch(r'MAP\d\d', name):
                m = int(name[3:])
                sky = ('SKYMNT01' if 9 <= m < 32 else 'SKYMNT02', 0.0)      # G_InitNew
                maps[name] = dict(map=m, name='', warptrans=0, next=0, cluster=0, sky1=sky, sky2=sky, doublesky=0,
                                  lightning=0, fadetable=None, cdtrack=0)
        return maps

    def _sndinfo(self, game):
        """The voices go in SOUNDS.DAT too, after the game's own sounds."""
        snd = {t.lower(): 'DS' + t.upper() for t in game.tags}
        for v in sorted(n for n in self.wad.index if re.fullmatch(r'VOC\d+', n)):
            game.tags.append(v.lower())
            game.sfx.append('sfx_' + v)
            snd[v.lower()] = v
        songs = re.findall(r'MUSIC\("(\w+)"\)', game.sounds)
        # S_Start: the demo's three levels have the first of them.
        return snd, {'MAP%02d' % m: 'D_MAP%d' % (m - 31) if m > 31 else 'D_' + songs[m].upper()
                     for m in range(1, 35) if m > 31 or m < len(songs)}

    def _switches(self, game):
        return re.findall(r'\{\s*"(\w+)",\s*"(\w+)",\s*\d,\s*(sfx_\w+)\s*\}', game.text['p_switch'])


class StrifeLevel(Level):
    SKY = 'F_SKY001'
    OPTIONS = 255

    def read(self):
        self.lines = [(v1, v2, fl, sp, tag & 255, tag >> 8 & 255, 0, 0, 0, s0, s1)
                      for v1, v2, fl, sp, tag, s0, s1 in self.recs('LINEDEFS', '<7H')]
        self.things, unknown = [], set()
        for x, y, angle, typ, opt in self.recs('THINGS', '<5h'):
            if typ <= 0 or 2 <= typ <= 8 or typ == 11 or opt & 16:
                continue                # other players' starts, and what is only there for them
            if typ not in self.g.by_num and typ != 1 and not 118 <= typ <= 127:     # where a way in leads
                unknown.add(typ)
                continue
            # Skills 1, 2, 4; then ambush, stand, friend, see-through and more so.
            o = opt & 7 | (opt >> 5 & 1) << 3 | (opt >> 3 & 1) << 4 | (opt >> 6 & 7) << 5
            self.things.append((0, x, y, 0, angle, typ, o, 0, 0, 0, 0, 0, 0))
        if unknown:
            print(f'  {self.name}: things of unknown type left out: {sorted(unknown)}')
        n = 'SCRIPT' + self.name[3:]
        self.speech = self.d.speech.get(n, []) + self.d.speech.get('SCRIPT00', [])

    def seen(self):
        """How many times over the level has each texture and flat, by the
        area of the walls and floors that it is on."""
        out, area = {}, [0] * len(self.sectors)

        def add(name, width, height):
            if name in self.d.textures and height > 0:
                w, h = self.d.textures[name][0]
                out[name] = out.get(name, 0) + width * height / (w * h)
        for v1, v2, *_, s0, s1 in self.lines:
            (x0, y0), (x1, y1) = self.vertexes[v1], self.vertexes[v2]
            n = math.hypot(x1 - x0, y1 - y0)
            for side, other, turn in ((s0, s1, -1), (s1, s0, 1)):
                if side == 0xffff:
                    continue
                _, _, top, bottom, middle, sec = self.sides[side]
                area[sec] += turn * (x0 * y1 - x1 * y0) / 2
                floor, ceiling = self.sectors[sec][:2]
                if other == 0xffff:
                    add(middle, n, ceiling - floor)
                else:
                    f, c = self.sectors[self.sides[other][5]][:2]
                    add(top, n, ceiling - c)
                    add(bottom, n, f - floor)
                    add(middle, n, min(c, ceiling) - max(f, floor))
        for a, sec in zip(area, self.sectors):
            for flat in sec[2:4]:
                out[flat] = out.get(flat, 0) + abs(a) / 4096
        # What animates is all seen as much as its first picture is.
        for _, pics in self.d.anims:
            for p in pics:
                out[p[0]] = max(out.get(p[0], 0), out.get(pics[0][0], 0))
        return out

    def sector_tag(self, tag, seqtype):
        return (tag & 0xffff).to_bytes(2, 'little')


# The pictures drawn over the view, by what draws them. INVPBAK2 is not among
# them as it is all but one colour, nor are the headings of menus of options.
VPATCHES = (['INVBACK', 'INVTOP', 'INVPOP', 'INVPOP2', 'INVPBAK', 'INVCURS', 'STBACK01']
            + ['INVFON%s%s' % (c, d) for c in 'GY' for d in '0123456789%']
            + ['%s%03d' % (f, c) for f in ('STCFN', 'STBFN') for c in range(33, 96)]
            + ['M_CURS%d' % i for i in range(1, 9)]
            + ['M_THERML', 'M_THERMM', 'M_THERMR', 'M_THERMO', 'M_LSLEFT', 'M_LSCNTR', 'M_LSRGHT', 'M_PAUSE']
            + ['M_NGAME', 'M_LOADG', 'M_SAVEG', 'M_OPTION', 'M_QUITG'])
# Only in the title pack: the menu that starts a game.
TITLE_VPATCHES = ['M_STRIFE', 'M_MAIN', 'M_SKILL', 'M_JKILL', 'M_ROUGH', 'M_HURT', 'M_ULTRA', 'M_NMARE']


USUAL, LEAST, MOST = 8, 0.33, 3


class StrifePacker(Packer):
    GAME, DATA, LEVEL = StrifeGame, StrifeData, StrifeLevel
    # The bar and what pops up from it are longer than the packer's longest run.
    CROPS = {f'{n}{s}': (n, x, x + w, 0, h) for n, w, h in
             (('INVBACK', 160, 32), ('INVTOP', 160, 8), ('INVPOP', 158, 104), ('INVPOP2', 158, 104),
              ('INVPBAK', 143, 100))
             for s, x in (('L', 0), ('R', w))}
    SPLASHES = ('TITLEPIC', 'RGELOGO', 'VELLOGO', 'CREDIT', 'HELP0', 'HELP1', 'HELP2', 'HELP3', 'PANEL1', 'PANEL2',
                'PANEL3', 'PANEL4', 'PANEL5', 'PANEL6', 'PANEL7')
    FULLGAME = FULLGAME
    FIXED = ('PACKINFO', 'ANIMS', 'SWITCHES', 'TERRAIN', 'SNDDIR', 'DIALOGS', 'LOGS')

    def __init__(self, args):
        super().__init__(args)
        floors = {'WATER': 1, 'SLIME': 2}
        self.TERRAIN = {flat: floors[f] for flat, f in
                        re.findall(r'\{\s*"(\w+)",\s*FLOOR_(WATER|SLIME)', self.g.text['p_spec'])}
        if FULLGAME in self.wad:
            fail("this is for STRIFE0.WAD, the demo's")
        for n in set(PORTRAITS.values()):
            open(os.path.join(args.outdir, n + '.PIC'), 'wb').write(self.screen(self.wad.lump(n)))

    # --- pictures ---------------------------------------------------------

    @staticmethod
    def colours(patch):
        used, w = set(), struct.unpack('<H', patch[:2])[0]
        for p in struct.unpack('<%dI' % w, patch[8:8 + 4 * w]):
            while patch[p] != 255:
                used |= set(patch[p + 3:p + 3 + patch[p + 1]])
                p += patch[p + 1] + 4
        return len(used)

    def vpatches(self, cls):
        icons = sorted({'I_' + s for s in self.g.sprites if 'I_' + s in self.wad})
        out = []
        for n in VPATCHES + icons + TITLE_VPATCHES:
            for num in ([n + 'L', n + 'R'] if n + 'L' in self.CROPS else [n]):
                raw = self.wad.lump(n) if n in self.wad else BLANK_PATCH
                w, h = struct.unpack('<HH', raw[:4])
                kind = 'run64' if self.colours(raw) > 16 else 'run16' if w * h > 4096 else 'alpha16'
                out.append((num, kind, num if num in self.CROPS else n))
        return out

    def title_ui(self, num):
        return num.startswith(('M_', 'STCFN', 'STBFN'))

    def unneeded_ui(self, num, lev):
        return num in TITLE_VPATCHES

    @staticmethod
    def screen(patch):
        """A picture as big as the screen, raw."""
        out, w = bytearray(64000), struct.unpack('<H', patch[:2])[0]
        for x, p in enumerate(struct.unpack('<%dI' % w, patch[8:8 + 4 * w])):
            while patch[p] != 255:
                for y in range(patch[p + 1]):
                    out[(patch[p] + y) * 320 + x] = patch[p + 3 + y]
                p += patch[p + 1] + 4
        return bytes(out)

    # --- making the town fit ----------------------------------------------

    def build(self, name, cls, q):
        lev = self.levels[name, cls]
        town = name == TOWN
        self.THIN_FRAMES = TOWN_FRAMES if town else {}
        seen, self.repeats = lev.seen(), {}
        for t, (_, pats) in self.d.textures.items():
            for _, _, p in pats:
                self.repeats[self.d.pnames[p]] = self.repeats.get(self.d.pnames[p], 0) + seen.get(t, 0)
        self.repeats.update({f: seen.get(f, 0) for f in self.d.flats})
        sky = self.d.textures[lev.info['sky1'][0]]
        for _, _, p in sky[1]:
            self.repeats[self.d.pnames[p]] = USUAL
        whole = dict(self.d.textures)
        if town:
            # A quarter of its clouds, four times round, as Doom's go: of the
            # parts it could be, the one whose ends meet best.
            self.d.textures[lev.info['sky1'][0]] = ((256, sky[0][1]), [p for p in sky[1] if p[0] < 256])
        try:
            return super().build(name, cls, q)
        finally:
            self.d.textures = whole

    def art(self, q, kind, name, pictures):
        """With colours merged less in what is seen most: q is for a wall or
        a floor that is repeated USUAL times."""
        if kind == 'S':
            scale = 0.5 if name in HANDS else 1
        else:
            scale = min(max((USUAL / max(self.repeats.get(name, 0), 0.01)) ** 0.5, LEAST), MOST)
        return super().art(round(q * scale), kind, name, pictures)

    # --- what a level needs -----------------------------------------------

    def found(self):
        """Everything that lies about in some map, or is dropped, sold or
        given there: a player can carry it into any other."""
        out = {self.g.by_num.get(t[5]) for l in self.levels.values() for t in l.things}
        out |= {d for m in out for d in self.g.drops.get(m, ())}
        for l in self.levels.values():
            for s in l.speech:
                out |= {s.drop} | {c[0] for c in s.choices}
        return out - {None}

    def weapon_states(self, found):
        """Of every weapon that can be had, of those the demo allows."""
        t = self.g.text['d_items']
        recs = re.findall(r'\{\s*am_\w+,([^{}]*)\}', t[t.index('weaponinfo['):])
        if len(recs) != len(WEAPONS):
            fail(f'found {len(recs)} weapons in d_items, not {len(WEAPONS)}')
        st = set()
        for r, thing in zip(recs, WEAPONS):
            if r.split(',')[-1].strip() == '1' and (thing is None or thing in found):
                st |= set(re.findall(r'\bS_\w+', r))
        return st

    def needs(self, lev):
        g, found = self.g, self.found()
        for w in WEAPONS:
            if w and w not in g.mobj:
                fail(f'no {w} in info.c')
        mts = {g.by_num[t[5]] for t in lev.things if t[5] in g.by_num} | ALWAYS
        mts |= {s.drop for s in lev.speech if s.drop and s.who in mts}
        # What a player can put down again: whatever has a picture in the bar.
        icon = lambda m: any('I_' + g.states[s][0] in self.wad for s in g.mobj[m]['states'][:1])
        mts |= {m for m in found if icon(m)}
        states = self.weapon_states(found) | {'S_BLOD_00', 'S_BLOD_01', 'S_BLOD_02', 'S_POW2_00', 'S_RGIB_00'}
        if 'MT_FLAMETHROWER' in found:
            states |= {'S_BURN_00', 'S_WAVE_00'}
        if 'MT_INV_TARGETER' in found:
            states |= {'S_TRGT_00', 'S_TRGT_01', 'S_TRGT_02'}
        while True:
            M, S, SF = g.closure(mts, states)
            more = {d for m in M for d in g.drops.get(m, ())} - mts
            if not more:
                break
            mts |= more
        for t in g.text.values():
            SF |= set(re.findall(r'\bsfx_\w+', t))
        return M, S, {s for s in SF if s in g.sfx}

    # --- conversations ----------------------------------------------------

    def dialogs(self, lev):
        """Where each speech is, then the speeches: who, what they drop, their
        voice, picture and number of choices, their name and what they say;
        then the choices. Strings end in 0. Things are 0 for none, or their
        number and one."""
        num = lambda t: 0 if t is None else self.g.types.index(t) + 1
        s0 = lambda t: t.encode('latin1') + b'\0'
        out, where = b'', []
        base = 2 + 2 * len(lev.speech)
        pics = sorted(set(PORTRAITS.values()))
        for s in lev.speech:
            where.append(base + len(out))
            voice = 'sfx_VOC%d' % s.voice
            pic = PORTRAITS.get((lev.name, s.name))
            out += struct.pack('<HHBBB', num(s.who), num(s.drop), self.g.sfx.index(voice) if voice in self.g.sfx else 0,
                               pics.index(pic) + 1 if pic in pics else 0, len(s.choices)) + s0(s.name) + s0(s.text)
            for give, need, amount, text, yes, no, link, log in s.choices:
                out += struct.pack('<H3H3HbH', num(give), *map(num, need), *amount, link, log) + s0(text) + s0(yes) + s0(no)
        return struct.pack('<%dH' % (len(where) + 1), len(where), *where) + out

    def extra_lumps(self, lev, texnum, flatnum):
        logs = b''.join(struct.pack('<H', int(n[3:])) + d.split(b'\0')[0] + b'\0' for n, d in self.wad.lumps
                        if re.fullmatch(r'LOG\d+', n))
        return {'DIALOGS': self.dialogs(lev), 'LOGS': logs}

    def song_name(self, lump):
        return lump[2:] if lump.startswith('D_') else lump

    def flat(self, name):
        """The sky's is never drawn. F_LIGHT1 is all one colour, and whd_gen
        wants two: a pixel of it gets the next nearest."""
        if name == StrifeLevel.SKY:
            return BLANK_FLAT
        f = super().flat(name)
        if len(set(f)) == 1:
            near = min((d, c) for c, d in enumerate(self.poster.dist[f[0]]) if c != f[0])[1]
            f = bytes([near]) + f[1:]
        return f


if __name__ == '__main__':
    main(StrifePacker, __doc__, '--strife-src')
