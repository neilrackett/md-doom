#!/usr/bin/env python3
#
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#
"""Build the level packs for MD/Hexen.

Like tools/levelpack.py for MD/DOOM, this writes one WHX per level holding
that level and only the art it needs, because the cartridge
has flash for no more than that. Hexen needs more of it than Doom, so:

  * there is a pack per level *per player class* (MAP01F.WHX, MAP01C.WHX,
    MAP01M.WHX): the classes meet different things and share no weapons;
  * a pack holds single sprite frames, not whole sprites, worked out from
    the states each thing can reach;
  * the map is written in MD/Hexen's own form (rp/src/doom/raven/hx_map.h),
    which the engine reads in place, and everything Hexen parses from text
    lumps or looks up by name at run time (MAPINFO, ANIMDEFS, SNDINFO, the
    strings in the ACS scripts) is resolved here;
  * the sounds are not in the packs at all: SOUNDS.DAT has every one of
    them, and the game streams it from the SD card.

    hexenpack.py HEXEN.WAD OUTDIR --hexen-src rp/src/doom/hexen \\
        --whd-gen build/whd_gen/whd_gen_hexen [--maps MAP01] [--classes F]
        [--budget BYTES] [--sfx-rate 5512] [--report]
"""
import re
import struct

from ravenpack import Data, Game, Level, Packer, fail, main, vpatch_list

CLASSES = {'F': (0x20, 'FIGHTER', 0), 'C': (0x40, 'CLERIC', 1), 'M': (0x80, 'MAGE', 2)}

# Lines that belong to a polyobj are found by these specials.
PO_START, PO_EXPLICIT = 1, 5
PO_ANCHOR, PO_SPAWN, PO_SPAWNCRUSH = 3000, 3001, 3002

# Art the game can do without, and what is shown instead: the frames kept
# of each sprite; any other frame shows the nearest kept one before it.
# Measured on the demo, whose first two maps do not fit without this.
THIN_FRAMES = {
    'BBLL': 'A',            # the bell: it no longer swings when hit
    'TSMK': 'ACEGIKMOQSUWY',  # smoke from the summoned maulator
    'MNSM': 'ACEGIKMOQ',
    'ETTB': 'ACEGIKMOQ',    # gibbed ettin
    'CTXD': 'ACEGIK',       # gibbed centaur
}

# The flats that are not plain floor, by p_local.h's FLOOR_*. Only the first
# picture of an animation is ever asked about.
TERRAIN = {'X_005': 3, 'X_001': 4, 'X_009': 5, 'F_033': 1}


def weapon_states(game, cls, wads_things):
    """The states of the weapons this class can hold, and of the pig's snout
    if it can be turned into one."""
    t = game.text['p_pspr']
    body = t[t.index('WeaponInfo[NUMWEAPONS][NUMCLASSES]'):]
    body = body[:body.index('};')]
    recs = re.findall(r'\{\s*(MANA_\w+),\s*([^{}]*)\}', body)
    if len(recs) != 16:
        fail(f'found {len(recs)} weapons in p_pspr, not 16')
    have = {0}
    names = {'F': ('MT_FW_AXE', 'MT_FW_HAMMER', 'MT_FW_SWORD'), 'C': ('MT_CW_SERPSTAFF', 'MT_CW_FLAME', 'MT_CW_HOLY'),
             'M': ('MT_MW_CONE', 'MT_MW_LIGHTNING', 'MT_MW_STAFF')}[cls]
    for i, m in enumerate(names):
        nums = [v['num'] for k, v in game.mobj.items() if k.startswith(m)]
        if any(n in wads_things for n in nums) and (i < 2 or len({n for n in nums if n in wads_things}) == 3):
            have.add(i + 1)
    st = set()
    for w in have:
        st |= set(re.findall(r'\bS_\w+', recs[w * 4 + CLASSES[cls][2]][1]))
    return st


# Pieces of the WAD's pictures. The bar's ornaments stand up into the view
# with more air between them than the packer's runs can jump, and the bar
# is longer than its longest run.
CROPS = {'H2BARL': ('H2BAR', 0, 160, 26, 65), 'H2BARR': ('H2BAR', 160, 320, 26, 65),
         'H2TOPL': ('H2TOP', 0, 80, 0, 26), 'H2TOPC': ('H2TOP', 104, 216, 0, 26), 'H2TOPR': ('H2TOP', 240, 320, 0, 26)}


class HexenGame(Game):
    SOURCES = ('a_action', 'p_enemy', 'p_pspr', 'p_things', 'p_mobj', 'p_user', 'p_inter', 'p_map',
               'p_spec', 'p_telept', 'p_switch', 'p_acs', 'p_doors', 'p_floor', 'p_plats', 'p_ceilng',
               'po_man', 'sb_bar', 'g_game', 'p_lights', '../raven/p_tick')


class HexenData(Data):
    def _words(self, lump):
        for l in self.wad.lump(lump).decode('latin1').split('\n'):
            t = re.findall(r'"[^"]*"|\S+', l.split(';')[0])
            if t:
                yield t

    def _animdefs(self, game):
        out = []
        for t in self._words('ANIMDEFS'):
            if t[0].lower() in ('flat', 'texture'):
                out.append((t[0].lower(), t[1].upper(), []))
            elif t[0].lower() == 'pic':
                rnd = t[2].lower() == 'rand'
                out[-1][2].append((int(t[1]) - 1, int(t[3]), int(t[4]) if rnd else 0))
        res = []
        for kind, first, pics in out:
            order = self.flatorder if kind == 'flat' else self.texorder
            if first in order:
                base = order.index(first)
                res.append((kind, [(order[base + p], a, b) for p, a, b in pics]))
        return res

    def _mapinfo(self):
        maps, cur = {}, None
        for t in self._words('MAPINFO'):
            k = t[0].lower()
            if k == 'map':
                cur = dict(map=int(t[1]), name=t[2].strip('"'), warptrans=int(t[1]), next=0, cluster=0, sky1=('SKY1', 0.0),
                           sky2=None, doublesky=0, lightning=0, fadetable=None, cdtrack=0)
                maps['MAP%02d' % int(t[1])] = cur
            elif cur is None:
                continue
            elif k in ('sky1', 'sky2'):
                cur[k] = (t[1].upper(), float(t[2]) if len(t) > 2 else 0.0)
            elif k in ('doublesky', 'lightning'):
                cur[k] = 1
            elif k == 'fadetable':
                cur[k] = t[1].upper()
            elif k in ('warptrans', 'next', 'cluster', 'cdtrack'):
                cur[k] = int(t[1])
        for m in maps.values():
            m['sky2'] = m['sky2'] or m['sky1']
        warps = {m['warptrans']: int(n[3:]) for n, m in maps.items()}
        for m in maps.values():
            m['next'] = warps.get(m['next'], 0)
        return maps

    def _sndinfo(self, game):
        snd, songs = {}, {}
        for t in self._words('SNDINFO'):
            if t[0].upper() == '$MAP':
                if int(t[1]) > 0:
                    songs['MAP%02d' % int(t[1])] = t[2].upper()
            elif not t[0].startswith('$') and len(t) > 1:
                snd[t[0].lower()] = t[1].upper()
        return snd, songs

    def _switches(self, game):
        return re.findall(r'\{"(\w+)",\s*"(\w+)",\s*(SFX_\w+)', game.text['p_switch'])


class HexenLevel(Level):
    def read(self):
        self.lines = self.recs('LINEDEFS', '<HHHBBBBBBHH')
        self.things = self._things(self.recs('THINGS', '<hhhhhhhBBBBBB'))
        self._strings()

    def _things(self, all_things):
        """Those this class meets alone, without what only sets up the map."""
        mask = CLASSES[self.cls][0]
        out, self.seqthings, self.polythings, unknown = [], [], [], set()
        for t in all_things:
            tid, x, y, z, angle, typ, opt = t[:7]
            if typ in (PO_ANCHOR, PO_SPAWN, PO_SPAWNCRUSH):
                self.polythings.append(t)
            elif 1400 <= typ < 1410:
                self.seqthings.append(t)
            elif typ in (1, 11):            # monsters are teleported to 11s
                out.append(t)
            elif typ in (2, 3, 4) or 9100 <= typ <= 9103:
                pass                        # starts for other players
            elif not opt & 0x100 or not opt & mask:
                pass
            elif typ in self.g.by_num:
                out.append(t)
            else:
                unknown.add(typ)
        if unknown:
            print(f'  {self.name}: things of unknown type left out: {sorted(unknown)}')
        return out

    def _strings(self):
        b = self.raw['BEHAVIOR']
        off = struct.unpack('<I', b[4:8])[0]
        n = struct.unpack('<I', b[off:off + 4])[0]
        off += 4 + 12 * n
        k = struct.unpack('<I', b[off:off + 4])[0]
        self.strings = [b[p:b.index(b'\0', p)].decode('latin1') for p in
                        struct.unpack('<%dI' % k, b[off + 4:off + 4 + 4 * k])]

    def seq_types(self):
        return {t[5] - 1400 for t in self.seqthings}

    def line_id(self, special, args, moves):
        if special == 121:
            return args[0], 0, (0,) * 5
        if moves and special in (PO_START, PO_EXPLICIT):
            return 0, 0, (0,) * 5
        return 0, special, args

    def polyobjs(self):
        spots = {t[4]: t for t in self.polythings if t[5] != PO_ANCHOR}
        out = []
        for a in (t for t in self.polythings if t[5] == PO_ANCHOR):
            num = a[4]
            if num not in spots:
                fail(f'{self.name}: polyobj {num} has an anchor but no start spot')
            segs, mirror, seq = [], 0, 0
            for i, s in enumerate(self.segs):
                l = self.lines[s[3]]
                if l[3] == PO_START and l[4] == num:
                    segs, start, mirror, seq = [i], self.vertexes[s[0]], l[5], l[6]
                    at = self.vertexes[s[1]]
                    while at != start:
                        i = next((j for j, q in enumerate(self.segs) if self.vertexes[q[0]] == at), None)
                        if i is None or len(segs) > 64:
                            fail(f'{self.name}: polyobj {num} is not closed')
                        segs.append(i)
                        at = self.vertexes[self.segs[i][1]]
                    break
            if not segs:
                found = sorted((self.lines[s[3]][5], i) for i, s in enumerate(self.segs)
                               if self.lines[s[3]][3] == PO_EXPLICIT and self.lines[s[3]][4] == num)
                if not found:
                    fail(f'{self.name}: polyobj {num} has no lines')
                segs = [i for _, i in found]
                first = self.lines[self.segs[segs[0]][3]]
                mirror, seq = first[6], first[7]
            out.append(dict(tag=num, segs=segs, mirror=mirror, seq=seq if seq < 10 else 0,
                            crush=spots[num][5] == PO_SPAWNCRUSH, anchor=a[1:3], spot=spots[num][1:3]))
        return out


class HexenPacker(Packer):
    GAME, DATA, LEVEL = HexenGame, HexenData, HexenLevel
    CLASSES = ''.join(CLASSES)
    CROPS, THIN_FRAMES, TERRAIN = CROPS, THIN_FRAMES, TERRAIN
    FIXED = ('PACKINFO', 'ANIMS', 'SWITCHES', 'TERRAIN', 'CLUSTERS', 'SNDDIR', 'ACSNAMES', 'AUTOPAGE')
    SPLASHES = ('TITLE', 'CREDIT', 'HELP1', 'HELP2', 'INTERPIC', 'FINALE1', 'FINALE2', 'FINALE3')
    TEXTS = [f'CLUS{i}MSG' for i in range(1, 6)] + [f'WIN{i}MSG' for i in range(1, 4)]
    FULLGAME = 'MAP05'

    def vpatches(self, cls):
        k = CLASSES[cls][2]
        sub = {'WPSLOT': f'WPSLOT{k}', 'WPFULL': f'WPFULL{k}', 'CHAINBAR': ('CHAIN', 'CHAIN2', 'CHAIN3')[k],
               'LIFEGEMS': ('LIFEGMF2', 'LIFEGMC2', 'LIFEGMM2')[k],
               'SPFLY': 'SPFLY0', 'SPSHLD': 'SPSHLD0', 'SPBOOT': 'SPBOOT0', 'SPMINO': 'SPMINO0'}
        sub.update({f'MAULO{i}': f'FBUL{"ABCDEFG"[i]}0' for i in range(7)})
        sub.update({f'WPIECE{i}': f'WPIECE{cls}{i}' for i in (1, 2, 3)})
        return [(n, kind, sub.get(n, n)) for n, kind in vpatch_list(self.a.src)]

    def hub_artifacts(self, cls):
        """Artifacts this class can carry into a map from any other."""
        out = set()
        for m in self.maps:
            for t in self.levels[m, cls].things:
                mt = self.g.by_num.get(t[5], '')
                if mt.startswith('MT_ARTI') or mt in ('MT_HEALTHFLASK', 'MT_SUMMONMAULATOR', 'MT_TELEPORTOTHER',
                                                      'MT_BLASTRADIUS', 'MT_BOOSTMANA', 'MT_BOOSTARMOR',
                                                      'MT_SPEEDBOOTS', 'MT_HEALRADIUS'):
                    out.add(mt)
        return out

    # What using each artifact brings into the world.
    ARTI_USE = {
        'MT_ARTIPOISONBAG': {'F': ['MT_THROWINGBOMB'], 'C': ['MT_POISONBAG', 'MT_POISONCLOUD'], 'M': ['MT_FIREBOMB']},
        'MT_SUMMONMAULATOR': ['MT_SUMMON_FX', 'MT_MINOTAUR'], 'MT_ARTIEGG': ['MT_EGGFX', 'MT_PIG'],
        'MT_TELEPORTOTHER': ['MT_TELOTHER_FX1', 'MT_TELOTHER_FX2', 'MT_TELOTHER_FX3', 'MT_TELOTHER_FX4',
                             'MT_TELOTHER_FX5'],
        'MT_SPEEDBOOTS': ['MT_PLAYER_SPEED'],
    }

    def needs(self, lev):
        cls, g = lev.cls, self.g
        cname = CLASSES[cls][1]
        others = [CLASSES[c][1] for c in CLASSES if c != cls]
        mts = {g.by_num[t[5]] for t in lev.things if t[5] in g.by_num and t[5] != 1}
        mts |= {'MT_TFOG', 'MT_BLOOD', 'MT_BLOODSPLATTER', 'MT_WATER_SPLASH', 'MT_SPLASHBASE', 'MT_ICECHUNK',
                'MT_CORPSEBLOODDRIP'}
        _, F = lev.textures_and_flats()
        for flats, ms in (({'X_001'}, ('MT_LAVASMOKE', 'MT_LAVASPLASH')), ({'X_009'}, ('MT_SLUDGESPLASH', 'MT_SLUDGECHUNK'))):
            if F & flats:
                mts |= set(ms)
        for a in self.hub_artifacts(cls):
            use = self.ARTI_USE.get(a, [])
            mts |= set(use[cls] if isinstance(use, dict) else use)
        # Things a script or a line brings in by their number.
        things_c = g.text['p_things']
        body = things_c[things_c.index('TranslateThingType'):]
        body = body[:body.index('};')]
        order = re.findall(r'\bMT_\w+', body)
        mts |= {order[i] for i in self.spawned(lev) if i < len(order)}
        maps_things = {t[5] for m in self.maps for t in self.levels[m, cls].things}
        M, S, SF = g.closure(mts, weapon_states(g, cls, maps_things))

        # Sounds that come from code rather than from a thing or a state.
        for f in ('p_user', 'p_inter', 'p_mobj', 'p_map', 'p_spec', 'p_telept', 'sb_bar', 'p_tick', 'g_game'):
            SF |= set(re.findall(r'\bSFX_\w+', g.text[f]))
        for a in self.d.switches:
            SF.add(a[2])
        SF = {s for s in SF if not any(o in s for o in others) or cname in s}
        if 'MT_PIG' not in M:
            SF = {s for s in SF if 'PIG' not in s}
        tags = {g.tags[i].lower(): s for i, s in enumerate(g.sfx)}
        for s in lev.strings:
            if s.lower() in tags:
                SF.add(tags[s.lower()])
        for q in lev.seq_types() | {0} | {p['seq'] for p in lev.polyobjs()}:
            for n in self.SEQ_SOUNDS.get(q, ()):
                SF.add(tags[n.lower()])
        return M, S, SF

    # SNDSEQ's sounds, by sequence type (platform and door).
    SEQ_SOUNDS = {
        0: ('PlatformStart', 'StoneMove', 'PlatformStop', 'DoorOpen', 'DoorCloseLight'),
        1: ('PlatformStart', 'StoneMove', 'PlatformStop', 'DoorOpen', 'DoorCloseHeavy'),
        2: ('PlatformStartMetal', 'MetalMove', 'PlatformStop', 'DoorOpenMetal', 'DoorCloseMetal'),
        3: ('PlatformStart', 'StoneMove', 'PlatformStop', 'DoorCreak', 'DoorCloseLight'),
        5: ('LavaMove',), 6: ('WaterMove',), 7: ('IceStartMove',), 8: ('EarthStartMove',),
        9: ('PlatformStartMetal', 'PlatformStop', 'DoorOpenMetal', 'DoorCloseMetal'),
    }

    # Pcodes that carry operands, and how many. The rest carry none.
    ACS_OPERANDS = {3: 1, 9: 2, 10: 3, 11: 4, 12: 5, 13: 6, 52: 1, 53: 1, 56: 1, 58: 2, 60: 2, 62: 1, 64: 1,
                    66: 2, 68: 2, 79: 1, 82: 1, 84: 2}
    ACS_OPERANDS.update({i: 1 for i in range(4, 9)})        # LSPECn special
    ACS_OPERANDS.update({i: 1 for i in range(25, 52)})      # variables

    def spawned(self, lev):
        """The type numbers that lines, things and scripts can spawn."""
        spawns = (134, 135, 136, 137)       # Thing_Projectile, _Spawn, ...
        out = {t[9] for t in lev.things if t[7] in spawns} | {l[5] for l in lev.lines if l[3] in spawns}
        b = lev.raw['BEHAVIOR']
        code = struct.unpack('<%dI' % (len(b) // 4), b[:len(b) // 4 * 4])
        info = code[1] // 4
        pos = min(code[info + 2 + 3 * i] for i in range(code[info])) // 4
        end = min([info] + [o // 4 for o in struct.unpack_from('<%dI' % len(lev.strings), b, code[1] + 8 + 12 * code[info])])
        # Good enough to know which numbers can be on the stack: the last
        # few pushed, and whatever each variable is ever set to.
        stack, setto = [], {}
        for go in range(2):
            i = pos
            while i < end:
                op, n = code[i], self.ACS_OPERANDS.get(code[i], 0)
                if op > 101:
                    fail(f'{lev.name}: bad pcode {op} in its scripts')
                arg = code[i + 1:i + 1 + n]
                if op == 3:
                    stack.append({arg[0]})
                elif op == 58:
                    stack.append(set(range(arg[0], arg[1] + 1)) if arg[1] - arg[0] < 64 else set())
                elif 25 <= op <= 27:
                    setto.setdefault((op, arg[0]), set()).update(stack.pop() if stack else set())
                elif 28 <= op <= 30:
                    stack.append(set(setto.get((op - 3, arg[0]), set())))
                elif 4 <= op <= 8:
                    k = op - 3
                    if arg[0] in spawns and k >= 2 and len(stack) >= k:
                        out |= stack[-k + 1]
                    stack = stack[:-k]
                elif 10 <= op <= 13 and arg[0] in spawns:
                    out.add(arg[2])
                i += 1 + n
        return out

    def extra_lumps(self, lev, texnum, flatnum):
        tags = {t.lower(): i for i, t in enumerate(self.g.tags)}
        maps = self.d.maps
        return {
            # Every map there is, and the hub each is part of.
            'CLUSTERS': bytes(maps[m]['cluster'] if (m := 'MAP%02d' % i) in self.maps else 0 for i in range(100)),
            'ACSNAMES': b''.join(struct.pack('<BBB', texnum.get(s.upper(), 0), flatnum.get(s.upper(), 0),
                                             tags.get(s.lower(), 0)) for s in lev.strings),
        }

    def title_ui(self, num):
        return num.startswith(('M_', 'MAULO', 'FONT'))

    def unneeded_ui(self, num, lev):
        """Pictures of what cannot be had in this WAD, or only while no level
        is loaded."""
        carried = self.hub_artifacts(lev.cls)
        if num == 'M_HTIC' or num.startswith(('MAULO', 'M_FBOX', 'M_CBOX', 'M_MBOX', 'M_FWALK', 'M_CWALK', 'M_MWALK')):
            return True
        if num.startswith('ARTI') and num not in ('ARTIBOX', 'ARTICLS'):
            icon = {'ARTIINVU': 'MT_ARTIINVULNERABILITY', 'ARTIPTN2': 'MT_HEALTHFLASK', 'ARTISPHL': 'MT_ARTISUPERHEAL',
                    'ARTIHRAD': 'MT_HEALRADIUS', 'ARTISUMN': 'MT_SUMMONMAULATOR', 'ARTITRCH': 'MT_ARTITORCH',
                    'ARTIPORK': 'MT_ARTIEGG', 'ARTISOAR': 'MT_ARTIFLY', 'ARTIBLST': 'MT_BLASTRADIUS',
                    'ARTIPSBG': 'MT_ARTIPOISONBAG', 'ARTITELO': 'MT_TELEPORTOTHER', 'ARTISPED': 'MT_SPEEDBOOTS',
                    'ARTIBMAN': 'MT_BOOSTMANA', 'ARTIBRAC': 'MT_BOOSTARMOR', 'ARTIATLP': 'MT_ARTITELEPORT'}.get(num)
            if icon:
                return icon not in carried
            return not any(c.startswith('MT_ARTIPUZZ') for c in carried) or num != 'ARTISKL2'
        return False


if __name__ == '__main__':
    main(HexenPacker, __doc__, '--hexen-src')
