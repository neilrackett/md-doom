#!/usr/bin/env python3
#
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#
"""Build the level packs for MD/Heretic.

As tools/hexenpack.py does for MD/Hexen (see ravenpack.py for what they
share), this writes one WHX per level, holding that level and only the art
it needs. Heretic has its animations, its ambient sounds and its liquids in
its code rather than in lumps, so those are read from there.

    hereticpack.py HERETIC1.WAD OUTDIR --heretic-src rp/src/doom/heretic \\
        --whd-gen build/whd_gen/whd_gen_hexen [--maps E1M1]
        [--budget BYTES] [--sfx-rate 5512] [--report]
"""
import re

from ravenpack import BLANK_FLAT, Data, Game, Level, Packer, fail, main, vpatch_list

FULLGAME = 'E2M1'                 # shareware has no such lump
SKIES = ('SKY1', 'SKY2', 'SKY3', 'SKY1', 'SKY3')        # by episode: G_InitNew
# What goes behind the stats after a level, and the text after an episode's last
STATS_FLAT = 'FLOOR16'
FINALE_FLATS = ('FLOOR25', 'FLATHUH1', 'FLTWAWA2', 'FLOOR28', 'FLOOR08')

# Things that shareware Heretic leaves out of its maps: P_SpawnMapThing.
NOT_SHAREWARE = {'MT_WSKULLROD', 'MT_WPHOENIXROD', 'MT_AMSKRDWIMPY', 'MT_AMSKRDHEFTY', 'MT_AMPHRDWIMPY',
                 'MT_AMPHRDHEFTY', 'MT_AMMACEWIMPY', 'MT_AMMACEHEFTY', 'MT_ARTISUPERHEAL', 'MT_ARTITELEPORT',
                 'MT_ITEMSHIELD2', 'MT_WMACE'}

BOSSSPOT, AMBIENT = 56, range(1200, 1300)       # things that are not mobjs

# What picks each weapon up, in weapontype_t's order; the first two and the
# beak, a chicken's, are not found lying about.
WEAPONS = (None, None, 'MT_MISC15', 'MT_MISC14', 'MT_WSKULLROD', 'MT_WPHOENIXROD', 'MT_WMACE', 'MT_MISC13', None)


class HereticGame(Game):
    SOURCES = ('p_enemy', 'p_pspr', 'p_mobj', 'p_user', 'p_inter', 'p_map', 'p_spec', 'p_telept', 'p_switch',
               'p_doors', 'p_floor', 'p_plats', 'p_ceilng', 'sb_bar', 'g_game', 'p_lights', 'in_lude', '../raven/mn_menu',
               '../raven/p_tick')
    SFX = 'sfx_'
    NOSOUND = 'sfx_None'

    def __init__(self, src):
        super().__init__(src)
        # A linked sound is another by a name of its own.
        recs = re.findall(r'^\s*SOUND(_LINK)?\("([^"]*)",\s*(\w+)', self.sounds, re.M)
        self.tags = [n for _, n, _ in recs]
        self.links = {n: self.sfx.index(l) for k, n, l in recs if k}
        # What each monster drops, rather than what any of them might.
        self.drops, who = {}, []
        for m in re.finditer(r'case (MT_\w+)|P_DropItem\(actor, (MT_\w+)|(break)', self.funcs_text('A_NoBlocking')):
            if m[1]:
                who.append(m[1])
            elif m[2]:
                for w in who:
                    self.drops.setdefault(w, []).append(m[2])
            else:
                who = []
        if len(self.drops) < 10:
            fail(f'found what {len(self.drops)} monsters drop, which is too few')
        self.funcs['A_NoBlocking'] = ''

    def funcs_text(self, name):
        t = self.text['p_enemy']
        t = t[t.index('void ' + name + '('):]
        return t[:t.index('\n}')]


class HereticData(Data):
    def _animdefs(self, game):
        out = []
        for tex, end, start, speed in re.findall(r'\{\s*(true|false),\s*"(\w+)",\s*"(\w+)",\s*(\d+)\s*\}',
                                                 game.text['p_spec']):
            order = self.texorder if tex == 'true' else self.flatorder
            if start in order:
                out.append(('texture' if tex == 'true' else 'flat',
                            [(n, int(speed), 0) for n in order[order.index(start):order.index(end) + 1]]))
        if not out:
            fail('found no animations in p_spec')
        return out

    def _mapinfo(self):
        maps = {}
        for name in self.wad.index:
            if re.fullmatch(r'E\dM\d', name):
                e, m = int(name[1]), int(name[3])
                sky = (SKIES[min(e, len(SKIES)) - 1], 0.0)
                maps[name] = dict(map=(e - 1) * 9 + m, name='', warptrans=0, next=0, cluster=0, sky1=sky, sky2=sky,
                                  doublesky=0, lightning=0, fadetable=None, cdtrack=0)
        return maps

    def _sndinfo(self, game):
        snd = {t.lower(): t.upper() for t in game.tags if t}
        snd.update({t.lower(): game.tags[l].upper() for t, l in game.links.items()})
        songs = re.findall(r'MUSIC\("MUS_(\w+)"\)', game.sounds)
        return snd, {f'E{i // 9 + 1}M{i % 9 + 1}': n for i, n in enumerate(songs[:-3])}

    def _switches(self, game):
        return [(a, b, 'sfx_switch') for a, b in re.findall(r'\{"(\w+)",\s*"(\w+)",\s*\d\}', game.text['p_switch'])]


class HereticLevel(Level):
    SKY = 'F_SKY1'

    def read(self):
        # A line's special takes sectors by their tag, which is 16 bits here:
        # it goes where Hexen has its first two arguments.
        self.lines = [(v1, v2, fl, sp, tag & 255, tag >> 8, 0, 0, 0, s0, s1)
                      for v1, v2, fl, sp, tag, s0, s1 in self.recs('LINEDEFS', '<7H')]
        full = FULLGAME in self.d.wad
        self.things, unknown = [], set()
        for x, y, angle, typ, opt in self.recs('THINGS', '<5h'):
            mt = self.g.by_num.get(typ)
            if typ in (2, 3, 4, 11) or opt & 16:
                continue                # other players' starts, and what is only there for them
            if mt is None and typ not in (1, BOSSSPOT) and typ not in AMBIENT:
                unknown.add(typ)
            elif full or mt not in NOT_SHAREWARE:
                self.things.append((0, x, y, 0, angle, typ, opt, 0, 0, 0, 0, 0, 0))
        if unknown:
            print(f'  {self.name}: things of unknown type left out: {sorted(unknown)}')

    def sector_tag(self, tag, seqtype):
        return (tag & 0xffff).to_bytes(2, 'little')


class HereticPacker(Packer):
    GAME, DATA, LEVEL = HereticGame, HereticData, HereticLevel
    # The bar and its chain are longer than the packer's longest run.
    CROPS = {'BARBACKL': ('BARBACK', 0, 160, 0, 42), 'BARBACKR': ('BARBACK', 160, 320, 0, 42),
             'CHAINBKL': ('CHAINBAC', 0, 160, 0, 10), 'CHAINBKR': ('CHAINBAC', 160, 320, 0, 10),
             'CHAINL': ('CHAIN', 0, 160, 0, 8), 'CHAINR': ('CHAIN', 160, 296, 0, 8)}
    SPLASHES = ('TITLE', 'CREDIT', 'ORDER', 'HELP1', 'HELP2')
    FULLGAME = FULLGAME
    FIXED = Packer.FIXED + ('BACKFLAT',)

    def __init__(self, args):
        super().__init__(args)
        floors = {'WATER': 1, 'LAVA': 2, 'SLUDGE': 3}   # p_local.h's FLOOR_*
        self.TERRAIN = {flat: floors[f] for flat, f in
                        re.findall(r'\{\s*"(\w+)",\s*FLOOR_(\w+)\s*\}', self.g.text['p_spec'])}

    def vpatches(self, cls):
        sub = {'SPFLY': 'SPFLY0', 'SPINBK': 'SPINBK0'}
        return [(n, kind, sub.get(n, n)) for n, kind in vpatch_list(self.a.src)]

    def found(self):
        """Everything that lies about in some map, or is dropped there: a
        player can carry it into any other."""
        out = {self.g.by_num.get(t[5]) for l in self.levels.values() for t in l.things}
        return out | {d for m in out for d in self.g.drops.get(m, ())}

    # What using each artifact brings into the world.
    ARTI_USE = {'MT_ARTIEGG': ['MT_EGGFX', 'MT_CHICKEN'], 'MT_ARTIFIREBOMB': ['MT_FIREBOMB']}

    def weapon_states(self, found):
        """Of every weapon that can be had: both of its levels."""
        st = set()
        t = self.g.text['p_pspr']
        for table in ('wpnlev1info[NUMWEAPONS]', 'wpnlev2info[NUMWEAPONS]'):
            recs = re.findall(r'\{\s*am_\w+,([^{}]*)\}', t[t.index(table):])[:9]
            for r, thing in zip(recs, WEAPONS):
                if thing is None or thing in found:
                    st |= set(re.findall(r'\bS_\w+', r))
        return st

    def needs(self, lev):
        g, found = self.g, self.found()
        for w in WEAPONS:
            if w and w not in g.mobj:
                fail(f'no {w} in info.cpp')
        mts = {g.by_num[t[5]] for t in lev.things if t[5] in g.by_num}
        mts |= {'MT_TFOG', 'MT_BLOOD', 'MT_BLOODSPLATTER', 'MT_CHICPLAYER'}
        _, F = lev.textures_and_flats()
        for terrain, ms in ((1, ('MT_SPLASHBASE', 'MT_SPLASH')), (2, ('MT_LAVASPLASH', 'MT_LAVASMOKE')),
                            (3, ('MT_SLUDGESPLASH', 'MT_SLUDGECHUNK'))):
            if any(self.TERRAIN.get(f) == terrain for f in F):
                mts |= set(ms)
        for a, ms in self.ARTI_USE.items():
            if a in found:
                mts |= set(ms)
        # A player who comes to pieces watches it from their own head.
        states = self.weapon_states(found) | {'S_PLAY_XDIE1'}
        while True:
            M, S, SF = g.closure(mts, states)
            more = {d for m in M for d in g.drops.get(m, ()) if d in found} - mts
            if not more:
                break
            mts |= more

        # Sounds that come from code rather than from a thing or a state.
        for t in g.text.values():
            SF |= set(re.findall(r'\bsfx_\w+', t))
        return M, S, {s for s in SF if s in g.sfx}

    def title_ui(self, num):
        return num.startswith(('M_', 'FONT', 'ADVISOR'))

    def unneeded_ui(self, num, lev):
        return num in ('ADVISOR', 'M_HTIC') or num.startswith('M_SKL')

    def level_splashes(self, lev):
        """The map of the episode, for the way to the next level."""
        return () if lev.name[3] == '8' else ('MAPE' + lev.name[1],)

    def extra_lumps(self, lev, texnum, flatnum):
        back = FINALE_FLATS[int(lev.name[1]) - 1] if lev.name[3] == '8' else STATS_FLAT
        return {'BACKFLAT': super().flat(back)}

    def song_name(self, lump):
        return re.sub('^MUS_', '', lump)

    def flat(self, name):
        """The sky's is four bytes, which is all Heretic reads of it."""
        return BLANK_FLAT if name == HereticLevel.SKY else super().flat(name)


if __name__ == '__main__':
    main(HereticPacker, __doc__, '--heretic-src')
