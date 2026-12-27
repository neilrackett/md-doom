//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 1993-2008 Raven Software
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//


// MD/Hexen: the script SNDSEQ is the table below, and the sequences go on
// by the tic (hx_main.cpp) where Hexen went by the frame.

#include "m_random.h"
#include "h2def.h"
#include "s_sound.h"

enum
{
    SS_END,
    SS_PLAY,
    SS_WAITUNTILDONE,           // used by PLAYUNTILDONE
    SS_PLAYREPEAT,
    SS_DELAY,
    SS_WAIT                     // until something else stops the sequence
};

typedef struct
{
    const char *name;
    uint8_t stopSound;
    uint8_t steps[6];
} sequence_t;

#define PLAYUNTILDONE(sound) SS_PLAY, sound, SS_WAITUNTILDONE
#define PLAYTIME(sound, tics) SS_PLAY, sound, SS_DELAY, tics
#define PLAYREPEAT(sound) SS_PLAYREPEAT, sound

#define SILENCE {"Silence", 0, {SS_END}}
#define LAVA {"Lava", 0, {PLAYREPEAT(SFX_LAVA_MOVE)}}
#define WATER {"Water", 0, {PLAYREPEAT(SFX_WATER_MOVE)}}
#define ICE {"Ice", 0, {PLAYUNTILDONE(SFX_ICE_STARTMOVE)}}
#define EARTH {"Earth", 0, {PLAYUNTILDONE(SFX_EARTH_STARTMOVE)}}
#define PLATFORM \
    {"Platform", SFX_PLATFORM_STOP, {PLAYUNTILDONE(SFX_PLATFORM_START), PLAYREPEAT(SFX_STONE_MOVE)}}

static const sequence_t Sequences[SEQ_NUMSEQ] = {
    PLATFORM,
    PLATFORM,                   // a 'heavy' platform is just a platform
    {"PlatformMetal", SFX_PLATFORM_STOP, {PLAYTIME(SFX_PLATFORM_STARTMETAL, 35), PLAYREPEAT(SFX_METAL_MOVE)}},
    PLATFORM,                   // same with a 'creak' platform
    SILENCE,
    LAVA,
    WATER,
    ICE,
    EARTH,
    {"PlatformMetal2", SFX_PLATFORM_STOP, {PLAYUNTILDONE(SFX_PLATFORM_STARTMETAL), SS_WAIT}},
    {"DoorNormal", SFX_DOOR_LIGHT_CLOSE, {PLAYTIME(SFX_DOOR_OPEN, 13), PLAYREPEAT(SFX_STONE_MOVE)}},
    {"DoorHeavy", SFX_DOOR_HEAVY_CLOSE, {PLAYTIME(SFX_DOOR_OPEN, 13), PLAYREPEAT(SFX_STONE_MOVE)}},
    {"DoorMetal", SFX_DOOR_METAL_CLOSE, {PLAYTIME(SFX_DOOR_METAL_OPEN, 35), PLAYREPEAT(SFX_METAL_MOVE)}},
    {"DoorCreak", SFX_DOOR_LIGHT_CLOSE, {PLAYUNTILDONE(SFX_DOOR_CREAK), SS_WAIT}},
    SILENCE,
    LAVA,
    WATER,
    ICE,
    EARTH,
    {"DoorMetal2", SFX_DOOR_METAL_CLOSE, {PLAYUNTILDONE(SFX_DOOR_METAL_OPEN), SS_WAIT}},
    // TODO: the full game's
    {"Wind", 0, {SS_END}}
};

sptr<seqnode_t> SequenceListHead;

//==========================================================================
//
//  SN_StartSequence
//
//==========================================================================

void SN_StartSequence(mobj_t * mobj, int sequence)
{
    seqnode_t *node;

    SN_StopSequence(mobj);      // Stop any previous sequence
    node = (seqnode_t *) Z_Malloc(sizeof(seqnode_t), PU_STATIC, NULL);
    memset((void *) node, 0, sizeof(*node));
    node->sequence = sequence;
    node->mobj = mobj;
    node->next = SequenceListHead;
    SequenceListHead = node;
}

//==========================================================================
//
//  SN_StartSequenceName
//
//==========================================================================

void SN_StartSequenceName(mobj_t * mobj, const char *name)
{
    int i;

    for (i = 0; i < SEQ_NUMSEQ; i++)
    {
        if (!strcmp(name, Sequences[i].name))
        {
            SN_StartSequence(mobj, i);
            return;
        }
    }
}

//==========================================================================
//
//  SN_StopSequence
//
//==========================================================================

static void StopSequence(mobj_t * mobj, bool quietly)
{
    for (sptr<seqnode_t> *link = &SequenceListHead; *link;)
    {
        seqnode_t *const node = *link;

        if (node->mobj != mobj)
        {
            link = &node->next;
            continue;
        }
        *link = node->next;
        S_StopSound(mobj);
        if (!quietly)
            S_StartSound(mobj, Sequences[node->sequence].stopSound);
        Z_Free(node);
    }
}

void SN_StopSequence(mobj_t * mobj)
{
    StopSequence(mobj, false);
}

//==========================================================================
//
//  SN_UpdateActiveSequences
//
//==========================================================================

void SN_UpdateActiveSequences(void)
{
    seqnode_t *next;

    if (paused)
        return;
    for (seqnode_t *node = SequenceListHead; node; node = next)
    {
        const uint8_t *const step = &Sequences[node->sequence].steps[node->step];

        next = node->next;
        if (node->delayTics)
        {
            node->delayTics--;
            continue;
        }
        const boolean sndPlaying = S_GetSoundPlayingInfo(node->mobj, node->currentSoundID);
        switch (step[0])
        {
            case SS_PLAY:
            case SS_PLAYREPEAT:
                if (!sndPlaying)
                {
                    node->currentSoundID = step[1];
                    S_StartSound(node->mobj, node->currentSoundID);
                }
                if (step[0] == SS_PLAY)
                    node->step += 2;
                break;
            case SS_WAITUNTILDONE:
                if (!sndPlaying)
                {
                    node->step++;
                    node->currentSoundID = 0;
                }
                break;
            case SS_DELAY:
                node->delayTics = step[1];
                node->step += 2;
                node->currentSoundID = 0;
                break;
            case SS_WAIT:
                break;
            default:
                SN_StopSequence(node->mobj);
                break;
        }
    }
}

//==========================================================================
//
//  SN_StopAllSequences
//
//==========================================================================

void SN_StopAllSequences(void)
{
    while (SequenceListHead)
        StopSequence(SequenceListHead->mobj, true);
}
