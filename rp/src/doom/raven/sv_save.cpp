/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Based on Chocolate Doom's hexen/sv_save.c:
 * Copyright(C) 1993-1996 Id Software, Inc.
 * Copyright(C) 1993-2008 Raven Software
 * Copyright(C) 2005-2014 Simon Howard
 * GPL-2.0-or-later.
 *
 * File: sv_save.cpp
 * Description: Saved games, and the maps of a hub that have been left, as
 *              files in the game's folder on the SD card. A slot is
 *              HEX<slot>.HXS, with the player and what scripts keep
 *              between maps, and a HEX<slot><map>.HXS for each map of the
 *              hub that has been visited. The game being played has a slot
 *              too, the base slot; saving it copies that. Heretic never
 *              goes back to a map: its slot is one file, HER<slot>.HXS.
 *
 *              A structure is written as it is in memory, but for its
 *              pointers, which become numbers. That is only good for the
 *              same firmware and the same level pack: Layout() and the
 *              pack's hash say whether it is.
 */
#include "game.h"
#include "hx_main.h"
#include "p_local.h"
#include "s_sound.h"
#include "sv_save.h"
#include <ctype.h>
extern "C" {
#include "fb_chunked.h"
#include "ff.h"
}

#define VERSION 1 /* more whenever what is in the files changes */

#if HEXEN
#define SAVE_PREFIX "HEX"
#elif STRIFE
#define SAVE_PREFIX "STR"
#else
#define SAVE_PREFIX "HER"
#endif

#define BASE_SLOT 6
#define REBORN_SLOT 7 /* for starting again after dying */
#define HEADER (-1)   /* the slot's own file, in place of a map */

/* Too big for the stack, and only needed between two pictures, so in the
 * frame. Loading a pack draws there as well: nothing in here outlives
 * that. */
#define MAX_MOBJS 1024
struct buffers_t {
  FIL file, copy;
  DIR dir;
  FILINFO info;
  char path[96];
  mobj_t *mobjs[MAX_MOBJS]; /* by number, from 1 */
  uint8_t block[8192];
  uint8_t out[8192]; /* what is yet to be written to file */
};
static_assert(sizeof(buffers_t) + 8 <= FB_CHUNKED_SIZE, "");
#define sv ((buffers_t *)(((uintptr_t)fb_chunked_buffer + 7) & ~(uintptr_t)7))

static bool s_ok; /* no error since the file was opened */
static unsigned s_out; /* how much there is in out */
static int s_nummobjs;
static bool s_withplayer;

struct header_t {
  char text[HXS_DESCRIPTION_LENGTH];
  uint32_t layout;
  uint8_t map, skill, pclass, episode;
};

struct maphead_t {
  uint32_t layout, packsize, packhash;
  int32_t leveltime, quake;
  uint16_t mobjs, thinkers, sounds;
  uint8_t changes, newargs;
};

/* ---- files ---- */

static const char *Path(int slot, int map) {
  char num[4] = "";
  if (map != HEADER) snprintf(num, sizeof(num), "%02d", map);
  snprintf(sv->path, sizeof(sv->path), "%s/%s%d%s.HXS", I_HX_Folder(), SAVE_PREFIX, slot, num);
  return sv->path;
}

static bool OpenRead(int slot, int map) {
  return s_ok = f_open(&sv->file, Path(slot, map), FA_READ) == FR_OK;
}

static void OpenWrite(int slot, int map) {
  s_ok = f_open(&sv->file, Path(slot, map), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
  s_out = 0;
}

static void Read(void *data, unsigned size) {
  UINT got = 0;
  s_ok = s_ok && f_read(&sv->file, data, size, &got) == FR_OK && got == size;
}

static void Flush(void) {
  UINT put = 0;
  s_ok = s_ok && f_write(&sv->file, sv->out, s_out, &put) == FR_OK && put == s_out;
  s_out = 0;
}

/* A block at a time: most of what is written is a few bytes long, and the
 * card is much slower with those. */
static void Write(const void *data, unsigned size) {
  for (const uint8_t *from = (const uint8_t *)data; size;) {
    const unsigned part = MIN(size, (unsigned)sizeof(sv->out) - s_out);
    memcpy(sv->out + s_out, from, part);
    s_out += part;
    from += part;
    size -= part;
    if (s_out == sizeof(sv->out)) Flush();
  }
}

/* A file that could not all be written, for want of room, is deleted. */
static bool CloseWritten(int slot, int map) {
  Flush();
  s_ok = f_close(&sv->file) == FR_OK && s_ok;
  if (!s_ok) f_unlink(Path(slot, map));
  return s_ok;
}

#if !HERETIC /* a file for each map that has been left */
static bool CopyFile(int slot, int map, int to) {
  UINT got, put;
  if (!OpenRead(slot, map)) return false;
  s_ok = f_open(&sv->copy, Path(to, map), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
  if (s_ok) {
    do {
      s_ok = f_read(&sv->file, sv->block, sizeof(sv->block), &got) == FR_OK &&
             f_write(&sv->copy, sv->block, got, &put) == FR_OK && put == got;
    } while (s_ok && got == sizeof(sv->block));
    s_ok = f_close(&sv->copy) == FR_OK && s_ok;
  }
  f_close(&sv->file);
  return s_ok;
}

/* Deletes a slot's files or copies them to another slot. */
#define DELETE (-1)
static bool EachFile(int slot, int to) {
  bool ok = f_opendir(&sv->dir, I_HX_Folder()) == FR_OK;
  if (!ok) return false;
  while (ok && f_readdir(&sv->dir, &sv->info) == FR_OK && sv->info.fname[0]) {
    const char *name = sv->info.fname;
    int map = HEADER;
    if (strncasecmp(name, SAVE_PREFIX, 3) != 0 || name[3] != '0' + slot) continue;
    name += 4;
    if (isdigit((uint8_t)name[0]) && isdigit((uint8_t)name[1])) {
      map = (name[0] - '0') * 10 + name[1] - '0';
      name += 2;
    }
    if (strcasecmp(name, ".HXS") != 0) continue;
    ok = to == DELETE ? f_unlink(Path(slot, map)) == FR_OK : CopyFile(slot, map, to);
  }
  f_closedir(&sv->dir);
  return ok;
}
#endif

/* ---- thinkers other than mobjs ---- */

enum { ON_SECTOR, MOVES_SECTOR, MOVES_POLY, SCRIPT };

static const struct {
  think_t function;
  uint16_t size;
  uint8_t kind;
} s_types[] = {
    {T_MoveFloor, sizeof(floormove_t), MOVES_SECTOR},
    {T_PlatRaise, sizeof(plat_t), MOVES_SECTOR},
    {T_MoveCeiling, sizeof(ceiling_t), MOVES_SECTOR},
    {T_VerticalDoor, sizeof(vldoor_t), MOVES_SECTOR},
#if !HEXEN
    {T_LightFlash, sizeof(lightflash_t), ON_SECTOR},
    {T_StrobeFlash, sizeof(strobe_t), ON_SECTOR},
    {T_Glow, sizeof(glow_t), ON_SECTOR},
#if STRIFE
    {T_FireFlicker, sizeof(fireflicker_t), ON_SECTOR},
#endif
#else
    {T_BuildPillar, sizeof(pillar_t), MOVES_SECTOR},
    {T_FloorWaggle, sizeof(floorWaggle_t), MOVES_SECTOR},
    {T_Light, sizeof(light_t), ON_SECTOR},
    {T_Phase, sizeof(phase_t), ON_SECTOR},
    {T_RotatePoly, sizeof(polyevent_t), MOVES_POLY},
    {T_MovePoly, sizeof(polyevent_t), MOVES_POLY},
    {T_PolyDoor, sizeof(polydoor_t), MOVES_POLY},
    {T_InterpretACS, sizeof(acs_t), SCRIPT},
#endif
};

/* What the first ones all start with. */
struct sectorthinker_t {
  thinker_t thinker;
  sector_t *sector;
};
#define SAME_START(TYPE) static_assert(offsetof(TYPE, sector) == offsetof(sectorthinker_t, sector), "")
SAME_START(floormove_t);
SAME_START(plat_t);
SAME_START(ceiling_t);
SAME_START(vldoor_t);
#if !HEXEN
SAME_START(lightflash_t);
SAME_START(strobe_t);
SAME_START(glow_t);
#if STRIFE
SAME_START(fireflicker_t);
#endif
#else
SAME_START(pillar_t);
SAME_START(floorWaggle_t);
SAME_START(light_t);
SAME_START(phase_t);
static_assert(offsetof(polydoor_t, polyobj) == offsetof(polyevent_t, polyobj), "");
#endif

static int ThinkerType(const thinker_t *thinker) {
  think_t function = thinker->function;
#if !HEXEN /* lifts and crushers can be stopped, to go on later */
  for (const plat_t *const plat : activeplats) {
    if (plat && thinker == &plat->thinker) function = T_PlatRaise;
  }
  for (const ceiling_t *const ceiling : activeceilings) {
    if (ceiling && thinker == &ceiling->thinker) function = T_MoveCeiling;
  }
#endif
  for (unsigned i = 0; i < arrlen(s_types); i++) {
    if (function == s_types[i].function) return (int)i;
  }
  return -1;
}

static mobj_t *AsMobj(thinker_t *thinker) {
  const think_t function = thinker->function;
#if STRIFE
  return function == P_MobjThinker ? (mobj_t *)thinker : NULL;
#else
  return function == P_MobjThinker || function == P_BlasterMobjThinker ? (mobj_t *)thinker : NULL;
#endif
}

/* What Layout() does not cover: raise VERSION when changing one of these. */
static_assert(sizeof(linechange_t) == 4 && sizeof(lineargs_t) == 8, "");
#if HEXEN
static_assert(sizeof(acsInfo_t) == 8 && sizeof(MapVars) == 128 && sizeof(WorldVars) == 256, "");
#endif

/* Says whether a file was written by a build whose structures are these. */
static uint32_t Layout(void) {
  uint32_t sum = VERSION;
  const auto add = [&](uint32_t size) { sum = sum * 31 + size; };
  add(sizeof(mobj_t));
  add(sizeof(player_t));
#if HEXEN
  add(sizeof(acsstore_t));
#endif
  add(NUMSTATES);
  add(NUMMOBJTYPES);
  for (const auto &type : s_types) add(type.size);
  return sum;
}

/* ---- mobjs ---- */

/* In place of a pointer: 0 for none, or a mobj's number, or this for the
 * player where the player is not in the file. */
#define PLAYER_NUM 0xffffu

template <typename T>
static unsigned Num(const sptr<T> &p) {
  return (unsigned)(uintptr_t)p.p;
}
template <typename T>
static void SetNum(sptr<T> &p, unsigned num) {
  p.p = (shortptr_t)(uintptr_t)num;
}

static unsigned MobjNum(const mobj_t *mobj) {
  if (!mobj) return 0;
  if (mobj == players[0].mo && !s_withplayer) return PLAYER_NUM;
  for (int i = 0; i < s_nummobjs; i++) {
    if (sv->mobjs[i] == mobj) return (unsigned)i + 1;
  }
  return 0; /* it has gone since */
}

/* A mobj's pointers to others. What special1 and special2 are depends on
 * what it is. */
template <typename F>
static void EachPointer(mobj_t *mobj, F f) {
#if STRIFE
  f(mobj->tracer);
#else
  switch (mobj->type) {
#if HERETIC
    case MT_MUMMYFX1:
    case MT_WHIRLWIND:
    case MT_MACEFX4:
    case MT_HORNRODFX2:
      f(mobj->special1.m);
      break;
    case MT_POD:
      f(mobj->special2.m);
      break;
#else
    case MT_BISH_FX:
    case MT_HOLY_FX:
    case MT_DRAGON:
    case MT_THRUSTFLOOR_UP:
    case MT_THRUSTFLOOR_DOWN:
    case MT_MINOTAUR:
    case MT_SORCFX1:
    case MT_MSTAFF_FX2:
      f(mobj->special1.m);
      break;
    case MT_LIGHTNING_FLOOR:
    case MT_LIGHTNING_ZAP:
      f(mobj->special2.m);
      break;
    case MT_HOLY_TAIL:
    case MT_LIGHTNING_CEILING:
      f(mobj->special1.m);
      f(mobj->special2.m);
      break;
#endif
    default:
      break;
  }
#endif
  f(mobj->target);
}

static void WriteMobj(const mobj_t *mobj) {
  mobj_t copy;
  memcpy((void *)&copy, mobj, sizeof(copy));
  copy.thinker.next = (thinker_t *)NULL;
  copy.thinker.pool = 0;
  copy.snext = copy.sprev = copy.bnext = copy.bprev = (mobj_t *)NULL;
  copy.subsector.sector = (sector_t *)NULL;
  EachPointer(&copy, [&](sptr<mobj_t> &p) {
    const bool special = &p != &copy.target;
    SetNum(p, special && (copy.flags & MF_CORPSE) ? 0 : MobjNum(p));
  });
#if HEXEN
  if (copy.type == MT_KORAX) copy.special1.i = 0; /* where its search had got to */
#endif
  SetNum(copy.player, copy.player ? 1 : 0);
  Write(&copy, sizeof(copy));
}

static void ReadMobjs(int count) {
  s_nummobjs = count;
  for (int i = 0; i < count; i++) sv->mobjs[i] = P_NewThinker(sizeof(mobj_t));
  for (int i = 0; i < count; i++) {
    mobj_t *const mobj = sv->mobjs[i];
    const uint8_t pool = mobj->thinker.pool;
    Read(mobj, sizeof(*mobj));
    mobj->thinker.pool = pool;
    EachPointer(mobj, [&](sptr<mobj_t> &p) {
      const unsigned num = Num(p);
      if (num != PLAYER_NUM) p = num && num <= (unsigned)count ? sv->mobjs[num - 1] : (mobj_t *)NULL;
    });
    if (Num(mobj->player)) {
      mobj->player = &players[0];
      players[0].mo = mobj;
    }
    P_SetThingPosition(mobj);
    P_AddThinker(&mobj->thinker);
  }
}

/* ---- the other thinkers ---- */

template <typename T>
static T *AsPointer(unsigned num) {
  return (T *)(uintptr_t)num;
}

static void WriteThinker(const thinker_t *thinker) {
  const uint8_t type = (uint8_t)ThinkerType(thinker);
  memcpy(sv->block, thinker, s_types[type].size);
  ((thinker_t *)sv->block)->next = (thinker_t *)NULL;
#if HEXEN
  if (s_types[type].kind == SCRIPT) {
    acs_t *const script = (acs_t *)sv->block;
    script->activator = AsPointer<mobj_t>(MobjNum(script->activator));
    script->line = AsPointer<line_t>(script->line ? script->line - lines + 1 : 0);
  }
#endif
  if (s_types[type].kind == ON_SECTOR || s_types[type].kind == MOVES_SECTOR) {
    sectorthinker_t *const on = (sectorthinker_t *)sv->block;
    on->sector = AsPointer<sector_t>(on->sector - sectors);
  }
  Write(&type, sizeof(type));
  Write(sv->block, s_types[type].size);
}

static void ReadThinker(void) {
  uint8_t type = 0;
  Read(&type, sizeof(type));
  if (type >= arrlen(s_types)) {
    s_ok = false;
    return;
  }
  thinker_t *const thinker = P_NewThinker(s_types[type].size);
  Read(thinker, s_types[type].size);
  if (!s_ok) return;
#if HEXEN
  if (s_types[type].kind == SCRIPT) {
    acs_t *const script = (acs_t *)thinker;
    const uintptr_t num = (uintptr_t)script->activator, line = (uintptr_t)script->line;
    if (num != PLAYER_NUM) script->activator = num ? sv->mobjs[num - 1] : NULL;
    script->line = line ? &lines[line - 1] : NULL;
  } else if (s_types[type].kind == MOVES_POLY) {
    for (int i = 0; i < po_NumPolyobjs; i++) {
      if (polyobjs[i].tag == ((polyevent_t *)thinker)->polyobj) polyobjs[i].specialdata = thinker;
    }
  } else
#endif
  {
    sectorthinker_t *const on = (sectorthinker_t *)thinker;
    on->sector = &sectors[(uintptr_t)on->sector];
    if (s_types[type].kind == MOVES_SECTOR) on->sector->specialdata = thinker;
    if (s_types[type].function == T_PlatRaise) P_AddActivePlat((plat_t *)thinker);
    if (s_types[type].function == T_MoveCeiling) P_AddActiveCeiling((ceiling_t *)thinker);
  }
  P_AddThinker(thinker);
}

#if HEXEN
/* ---- sound sequences ---- */

struct sound_t {
  uint16_t origin;
  uint8_t ispoly, sequence, step, sound, delay;
};

/* False for one that comes from nowhere, which goes no further. */
static bool SoundOrigin(const seqnode_t *node, sound_t *sound) {
  const mobj_t *const from = node->mobj;
  for (int i = 0; i < po_NumPolyobjs; i++) {
    if (from == POLY_ORG(&polyobjs[i])) {
      sound->ispoly = true;
      sound->origin = (uint16_t)i;
      return true;
    }
  }
  const sector_t *const sector = (const sector_t *)from;
  sound->ispoly = false;
  sound->origin = (uint16_t)(sector - sectors);
  return sector >= sectors && sector < sectors + numsectors;
}
#endif

/* ---- the map ---- */

/* What a sector has that can change: up to its pointers, and seqType. */
#define SECTOR_BYTES offsetof(sector_t, soundtarget)
static_assert(SECTOR_BYTES == 8, "");

static void WriteMap(bool withplayer) {
  maphead_t head = {Layout(), whdheader->size, whdheader->hash, leveltime};

  s_withplayer = withplayer;
  s_nummobjs = 0;
  for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) {
    mobj_t *const mobj = AsMobj(t);
    if (!mobj) {
      head.thinkers += ThinkerType(t) >= 0;
    } else if ((withplayer || mobj != players[0].mo) && s_nummobjs < MAX_MOBJS) {
      sv->mobjs[s_nummobjs++] = mobj;
    }
  }
  head.mobjs = (uint16_t)s_nummobjs;
#if HEXEN
  sound_t sound;
  head.quake = localQuakeHappening[0];
  for (const seqnode_t *n = SequenceListHead; n; n = n->next) head.sounds += SoundOrigin(n, &sound);
#endif
  head.changes = hx_level.numchanges;
  head.newargs = hx_level.numnewargs;

  Write(&head, sizeof(head));
  for (int i = 0; i < numsectors; i++) {
    Write(&sectors[i], SECTOR_BYTES);
    Write(&sectors[i].seqType, 1);
  }
  Write(hx_level.linespecials, hx_level.numlinespec);
  Write(hx_level.changes, head.changes * sizeof(linechange_t));
  Write(hx_level.newargs, head.newargs * sizeof(lineargs_t));
  Write(hx_level.mapped.bits, bitset::bytes(numlines));
#if HEXEN
  for (int i = 0; i < po_NumPolyobjs; i++) {
    Write(&polyobjs[i].angle, sizeof(polyobjs[i].angle));
    Write(&polyobjs[i].startSpot, sizeof(polyobjs[i].startSpot));
  }
  Write(MapVars, sizeof(MapVars));
  Write(ACSInfo, ACScriptCount * sizeof(*ACSInfo));
#endif
  for (int i = 0; i < s_nummobjs; i++) WriteMobj(sv->mobjs[i]);
  for (const thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) {
    if (ThinkerType(t) >= 0) WriteThinker(t);
  }
#if HEXEN
  for (const seqnode_t *n = SequenceListHead; n; n = n->next) {
    if (!SoundOrigin(n, &sound)) continue;
    sound.sequence = n->sequence;
    sound.step = n->step;
    sound.sound = n->currentSoundID;
    sound.delay = n->delayTics;
    Write(&sound, sizeof(sound));
  }
#endif
}

/* Puts the map, which has just been started, back as it was saved. Not if
 * that was with another version of its pack: then it stays as new. */
static bool ReadMap(void) {
  maphead_t head;

  Read(&head, sizeof(head));
  if (!s_ok || head.layout != Layout() || head.packsize != whdheader->size || head.packhash != whdheader->hash)
    return false;

  for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) {
    if (AsMobj(t)) P_RemoveMobj((mobj_t *)t);
  }
  P_FreeThinkers();

  leveltime = head.leveltime;
  for (int i = 0; i < numsectors; i++) {
    Read((void *)&sectors[i], SECTOR_BYTES);
    Read(&sectors[i].seqType, 1);
  }
  Read(hx_level.linespecials, hx_level.numlinespec);
  hx_level.numchanges = head.changes;
  Read(hx_level.changes, head.changes * sizeof(linechange_t));
  for (int i = 0; i < head.newargs; i++) {
    lineargs_t n;
    Read(&n, sizeof(n));
    if (s_ok)
      hx_set_line_args(&lines[hx_level.linespec[n.spec].line], n.args[0], n.args[1], n.args[2], n.args[3], n.args[4]);
  }
  Read(hx_level.mapped.bits, bitset::bytes(numlines));
#if HEXEN
  localQuakeHappening[0] = head.quake;
  for (int i = 0; i < po_NumPolyobjs; i++) {
    polyobj_t *const po = &polyobjs[i];
    angle_t angle = 0;
    fixed_t spot[2] = {po->startSpot.x, po->startSpot.y};
    static_assert(sizeof(spot) == sizeof(po->startSpot), "");
    Read(&angle, sizeof(angle));
    Read(spot, sizeof(spot));
    PO_RotatePolyobj(po->tag, angle);
    PO_MovePolyobj(po->tag, spot[0] - po->startSpot.x, spot[1] - po->startSpot.y);
  }
  Read(MapVars, sizeof(MapVars));
  Read(ACSInfo, ACScriptCount * sizeof(*ACSInfo));
#endif
  ReadMobjs(head.mobjs);
#if HEXEN
  P_CreateTIDList();
  P_InitCreatureCorpseQueue(true); /* true = scan for corpses */
#endif
  for (int i = 0; i < head.thinkers && s_ok; i++) ReadThinker();
#if HEXEN
  for (int i = 0; i < head.sounds; i++) {
    sound_t sound;
    Read(&sound, sizeof(sound));
    if (!s_ok) break;
    SN_StartSequence(sound.ispoly ? POLY_ORG(&polyobjs[sound.origin]) : SECTOR_ORG(&sectors[sound.origin]),
                     sound.sequence);
    SequenceListHead->step = sound.step;
    SequenceListHead->currentSoundID = sound.sound;
    SequenceListHead->delayTics = sound.delay;
  }
#endif
  return true;
}

#if !HERETIC
static bool SaveMap(bool withplayer) {
#if HEXEN
  P_EndLightning();
#endif
  OpenWrite(BASE_SLOT, gamemap);
  WriteMap(withplayer);
  return CloseWritten(BASE_SLOT, gamemap);
}

/* Starts gamemap, as it was left if it has been. */
static bool LoadMap(void) {
  G_LoadMap(gamemap);
  if (!OpenRead(BASE_SLOT, gamemap)) return false;
  const bool saved = ReadMap();
  f_close(&sv->file);
  if (saved && !s_ok) I_Error("Can't read %s", Path(BASE_SLOT, gamemap));
  return saved;
}
#endif

/* ---- the header ---- */

static bool ReadHeader(int slot, header_t *head) {
  if (!OpenRead(slot, HEADER)) return false;
  Read(head, sizeof(*head));
  if (s_ok && head->layout == Layout()) return true;
  f_close(&sv->file);
  return false;
}

static void WritePlayer(void) {
  player_t *const copy = (player_t *)sv->block;
  int16_t state[NUMPSPRITES];

  *copy = players[0];
  copy->mo = copy->attacker = NULL;
#if HEXEN
  copy->poisoner = NULL;
#elif STRIFE
  copy->message = NULL;
#else
  copy->rain1 = copy->rain2 = NULL;
  copy->message = NULL;
  copy->messageTics = 0;
#endif
  for (int i = 0; i < NUMPSPRITES; i++) {
    state[i] = copy->psprites[i].state ? (int16_t)(copy->psprites[i].state - states) : -1;
    copy->psprites[i].state = NULL;
  }
  Write(copy, sizeof(*copy));
  Write(state, sizeof(state));
}

static void ReadPlayer(void) {
  player_t *const player = &players[0];
  mobj_t *const mo = player->mo;
  int16_t state[NUMPSPRITES] = {};

  Read(player, sizeof(*player));
  Read(state, sizeof(state));
  player->mo = mo;
  for (int i = 0; i < NUMPSPRITES; i++) player->psprites[i].state = state[i] >= 0 ? &states[state[i]] : NULL;
}

/* ---- what the game calls ---- */

boolean SV_SlotText(int slot, char *text, int size) {
  header_t head;
  if (!ReadHeader(slot, &head)) return false;
  f_close(&sv->file);
  head.text[sizeof(head.text) - 1] = '\0';
  M_StringCopy(text, head.text, size);
  return true;
}

static void FillHeader(header_t *head, const char *description) {
  *head = {};
  M_StringCopy(head->text, description, sizeof(head->text));
  head->layout = Layout();
  head->map = (uint8_t)gamemap;
  head->skill = (uint8_t)gameskill;
  head->episode = (uint8_t)gameepisode;
}

#if !STRIFE
/* After loading */
static void ResetInventory(void) {
  inv_ptr = 0;
  curpos = 0;
  players[0].readyArtifact = players[0].inventory[0].type;
}
#endif

#if HERETIC

/* False if the card would not take it. */
boolean SV_SaveGame(int slot, const char *description) {
  header_t head;

  FillHeader(&head, description);
  OpenWrite(slot, HEADER);
  Write(&head, sizeof(head));
  WritePlayer();
  WriteMap(true);
  return CloseWritten(slot, HEADER);
}

void SV_LoadGame(int slot) {
  header_t head;

  if (!ReadHeader(slot, &head)) {
    H2_StartTitle();
    return;
  }
  f_close(&sv->file);
  G_InitNew((skill_t)head.skill, head.episode, head.map);

  if (!ReadHeader(slot, &head)) I_Error("Can't read %s", Path(slot, HEADER));
  ReadPlayer();
  const bool saved = s_ok && ReadMap();
  f_close(&sv->file);
  if (saved && !s_ok) I_Error("Can't read %s", Path(slot, HEADER));
  if (!saved) players[0].mo->health = players[0].health;
  ResetInventory();
}

#else

/* False if the card would not take it. */
boolean SV_SaveGame(int slot, const char *description) {
  header_t head;

  FillHeader(&head, description);
#if HEXEN
  head.pclass = (uint8_t)PlayerClass[0];
#endif
  OpenWrite(BASE_SLOT, HEADER);
  Write(&head, sizeof(head));
#if HEXEN
  Write(WorldVars, sizeof(WorldVars));
  Write(ACSStore, sizeof(ACSStore));
#else
  Write(&mission_log, sizeof(mission_log));
#endif
  WritePlayer();
  if (!CloseWritten(BASE_SLOT, HEADER) || !SaveMap(true)) return false;

  EachFile(slot, DELETE);
  if (EachFile(BASE_SLOT, slot)) return true;
  EachFile(slot, DELETE); /* half a game is no use */
  return false;
}

void SV_LoadGame(int slot) {
  header_t head;

  EachFile(BASE_SLOT, DELETE);
  if (!EachFile(slot, BASE_SLOT) || !ReadHeader(BASE_SLOT, &head)) {
    H2_StartTitle();
    return;
  }
  f_close(&sv->file);
  gameepisode = 1;
  gamemap = head.map;
  gameskill = (skill_t)head.skill;
#if HEXEN
  PlayerClass[0] = head.pclass;
#endif
  players[0].playerstate = PST_REBORN;
  const bool saved = LoadMap();

  if (ReadHeader(BASE_SLOT, &head)) {
#if HEXEN
    Read(WorldVars, sizeof(WorldVars));
    Read(ACSStore, sizeof(ACSStore));
#else
    int log = 0;
    Read(&log, sizeof(log));
    P_SetObjective(log);
#endif
    ReadPlayer();
    f_close(&sv->file);
  }
  if (!s_ok) I_Error("Can't read %s", Path(BASE_SLOT, HEADER));
  if (!saved) players[0].mo->health = players[0].health;
#if HEXEN
  ResetInventory();
  P_InitSlideLine();
#endif
}

/* To another map, leaving this one as it is if it is in the same hub, as all
 * of Strife is. */
void SV_MapTeleport(int map, int position) {
  player_t *const player = &players[0];

#if HEXEN
  if (P_GetMapCluster(gamemap) != P_GetMapCluster(map))
    EachFile(BASE_SLOT, DELETE);
  else
#endif
    SaveMap(false);

  gamemap = map;
  if (!LoadMap()) P_RemoveMobj(player->mo);
  player->attacker = NULL;
#if HEXEN
  player->poisoner = NULL;
#endif
  P_SpawnPlayer(playerstarts[position] ? playerstarts[position] : playerstarts[0]);

  /* What was after the player still is */
  for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next) {
    if (mobj_t *const mobj = AsMobj(t)) {
      EachPointer(mobj, [&](sptr<mobj_t> &p) {
        if (Num(p) == PLAYER_NUM) p = player->mo;
      });
    }
#if HEXEN
    else if (t->function == T_InterpretACS && ((acs_t *)t)->activator == AsPointer<mobj_t>(PLAYER_NUM)) {
      ((acs_t *)t)->activator = player->mo;
    }
#endif
  }

#if HEXEN
  P_TeleportMove(player->mo, player->mo->x, player->mo->y); /* death to all it lands on */
  P_CheckACSStore(); /* scripts that have been waiting for this map */
  SV_SaveGame(REBORN_SLOT, "TEMP GAME");
#endif
}

void SV_InitBaseSlot(void) { EachFile(BASE_SLOT, DELETE); }

int SV_GetRebornSlot(void) { return REBORN_SLOT; }

#if HEXEN
void SV_ClearRebornSlot(void) { EachFile(REBORN_SLOT, DELETE); }

void SV_UpdateRebornSlot(void) {
  EachFile(REBORN_SLOT, DELETE);
  EachFile(BASE_SLOT, REBORN_SLOT);
}

boolean SV_RebornSlotAvailable(void) {
  char text[HXS_DESCRIPTION_LENGTH];
  return SV_SlotText(REBORN_SLOT, text, sizeof(text));
}

#endif
#endif
