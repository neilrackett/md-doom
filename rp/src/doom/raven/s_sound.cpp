//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 1993-2008 Raven Software
// Copyright(C) 2005-2014 Simon Howard
// Copyright(C) 2026 Neil Rackett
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

// MD/Hexen: Hexen's s_sound.c on the sounds that stream from the SD card
// (md/i_mdsound.c), without its CDs, and with no left and right, as the
// output is mono.

#include "game.h"
#include "m_random.h"
#include "p_local.h"
#include "r_local.h"
#include "s_sound.h"
#include "hx_main.h"

#define PRIORITY_MAX_ADJUST 10
#define DIST_ADJUST (MAX_SND_DIST/PRIORITY_MAX_ADJUST)

static struct
{
    const mobj_t *mo;           // NULL: free
    int16_t priority;
    uint8_t sound_id;
    uint8_t volume;
} Channel[NUM_SOUND_CHANNELS];
static_assert(NUMSFX <= 256, "");

static int Mus_Song = -1;
static boolean MusicPaused;

int snd_MaxVolume = 10;                // maximum volume for sound
int snd_MusicVolume = 10;              // maximum volume for music
#if STRIFE
int snd_VoiceVolume = 15;              // maximum volume for voices
#endif

//==========================================================================
//
// Music. A song is a .MUS file on the SD card.
//
//==========================================================================

static void StartSong(const char *name, boolean loop)
{
    char file[16];

    I_StopSong();
    M_snprintf(file, sizeof(file), "D_%s", name);
    I_PlaySong(I_RegisterSong(file, 0), loop);
    if (MusicPaused)
        I_PauseSong();
}

void S_StartSong(int song, boolean loop)
{
    if (song == Mus_Song)
    {                           // don't replay an old song
        return;
    }
    Mus_Song = song;
    if (const char *const name = P_GetMapSongLump(song))
        StartSong(name, loop);
    else
        I_StopSong();
}

void S_StartSongName(const char *songLump, boolean loop)
{
    Mus_Song = -1;
    StartSong(songLump, loop);
}

void S_PauseSound(void)
{
    I_PauseSong();
}

void S_ResumeSound(void)
{
    if (snd_MusicVolume)
        I_ResumeSong();
}

void S_SetMusicVolume(void)
{
    I_SetMusicVolume(snd_MusicVolume * 8);
    if (!snd_MusicVolume)
        I_PauseSong();
    else if (MusicPaused)
        I_ResumeSong();
    MusicPaused = !snd_MusicVolume;
}

//==========================================================================
//
// Where a sound comes from
//
//==========================================================================

// Whether it is a sector or a polyobj, and so where
static bool FixedOrigin(const mobj_t *origin, fixed_t *x, fixed_t *y)
{
    const sector_t *const sec = (const sector_t *) origin;

    if (sec >= sectors && sec < sectors + numsectors)
    {
        *x = sec->flash->soundx * FRACUNIT;
        *y = sec->flash->soundy * FRACUNIT;
        return true;
    }
    const polyobj_t *const poly = (const polyobj_t *) origin;
    if (poly >= polyobjs && poly < polyobjs + po_NumPolyobjs)
    {
        *x = poly->startSpot.x;
        *y = poly->startSpot.y;
        return true;
    }
    return false;
}

static int Distance(const mobj_t *origin, const mobj_t *listener)
{
    fixed_t x, y;

    if (origin == listener || !listener)
        return 0;
    if (!FixedOrigin(origin, &x, &y))
    {
        x = origin->x;
        y = origin->y;
    }
    return P_AproxDistance(x - listener->x, y - listener->y) >> FRACBITS;
}

// The lump SNDCURVE, every 45th byte
static int Loudness(int dist, int volume)
{
#if STRIFE
    const int here = dist < 200 ? 127 : (MAX_SND_DIST - dist) * 127 / (MAX_SND_DIST - 200);
#else
    static const uint8_t curve[(MAX_SND_DIST + 44) / 45 + 1] = {
#if HEXEN
        127, 109, 101, 95, 90, 85, 81, 77, 74, 71, 68, 65, 62, 59, 57, 54, 52,
        49, 47, 45, 43, 41, 39, 37, 35, 33, 31, 29, 27, 26, 24, 22, 20, 19,
        17, 15, 14, 12, 11, 9, 8, 6, 5, 3, 2, 0
#else
        127, 106, 97, 91, 85, 80, 75, 71, 67, 64, 60, 57, 54, 51, 48, 45, 42,
        40, 37, 35, 32, 30, 28, 25, 23, 21, 19, 17, 15, 13, 11, 9, 7, 5, 3, 1,
        1
#endif
    };
    const int i = dist / 45;
    const int here = curve[i] - (curve[i] - curve[i + 1]) * (dist % 45) / 45;
#endif

    return (here * (snd_MaxVolume * 8) * volume) >> 14;
}

static int Priority(int sound_id, int dist)
{
#if STRIFE                      // whose go the other way; a voice goes before all
    const int importance = sound_id < NUMSFX ? 256 - S_sfx[sound_id] : 1024;
#else
    const int importance = S_sfx[sound_id] >> 1;
#endif
    return importance * (PRIORITY_MAX_ADJUST - (dist / DIST_ADJUST));
}

//==========================================================================
//
// S_StartSound
//
//==========================================================================

void S_StartSound(mobj_t * origin, int sound_id)
{
    S_StartSoundAtVolume(origin, sound_id, 127);
}

void S_StartSoundAtVolume(mobj_t * origin, int sound_id, int volume)
{
    static int sndcount;
    // On the title screen the player has no object yet: anything will do
    // for the sounds of the menu.
    const mobj_t *listener = players[displayplayer].mo;
    const bool fromsomewhere = origin != NULL;
    fixed_t x, y;
    int i;

    if (!listener)
        listener = (const mobj_t *) players;
    if (sound_id == 0 || snd_MaxVolume == 0 || volume == 0)
        return;
    if (origin == NULL)
        origin = (mobj_t *) listener;

    const int dist = Distance(origin, listener);
    if (dist >= MAX_SND_DIST)
        return;                 // sound is beyond the hearing range...
    const int priority = Priority(sound_id, dist);

    // only allow monsters one sound; the player and the scenery have more
    // (Strife: as Doom has it, one each for whatever makes them)
    i = NUM_SOUND_CHANNELS;
    if (STRIFE ? fromsomewhere : origin != listener && !FixedOrigin(origin, &x, &y))
    {
        for (i = 0; i < NUM_SOUND_CHANNELS; i++)
            if (Channel[i].mo == origin
                && (!STRIFE || Channel[i].sound_id < NUMSFX))
                break;
    }
    if (i == NUM_SOUND_CHANNELS)
    {
        for (i = 0; i < NUM_SOUND_CHANNELS; i++)
            if (!Channel[i].mo)
                break;
    }
    if (i == NUM_SOUND_CHANNELS)
    {
        // look for a lower priority sound to replace.
        int chan;

        sndcount++;
        for (chan = 0; chan < NUM_SOUND_CHANNELS; chan++)
        {
            i = (sndcount + chan) % NUM_SOUND_CHANNELS;
            if (priority >= Channel[i].priority)
                break;
        }
        if (chan == NUM_SOUND_CHANNELS)
            return;             //no free channels.
    }

    int pitch = NORM_PITCH;
    if (!STRIFE && (S_sfx[sound_id] & 1))
    {
        pitch += M_Random() & 7;
        pitch -= M_Random() & 7;
    }
    if (!I_HX_StartSound(i, sound_id, Loudness(dist, volume), pitch))
    {
        Channel[i].mo = NULL;
        return;
    }
    Channel[i].mo = origin;
    Channel[i].sound_id = sound_id;
    Channel[i].priority = priority;
    Channel[i].volume = volume;
}

//==========================================================================
//
// S_StopSound
//
//==========================================================================

static void StopChannel(int i)
{
    I_HX_StopSound(i);
    Channel[i].mo = NULL;
}

void S_StopSound(mobj_t * origin)
{
    for (int i = 0; i < NUM_SOUND_CHANNELS; i++)
        if (Channel[i].mo == origin && origin)
            StopChannel(i);
}

void S_StopAllSound(void)
{
    for (int i = 0; i < NUM_SOUND_CHANNELS; i++)
        StopChannel(i);
}

//==========================================================================
//
// S_UpdateSounds
//
//==========================================================================

void S_UpdateSounds(mobj_t * listener)
{
    for (int i = 0; i < NUM_SOUND_CHANNELS; i++)
    {
        if (!Channel[i].mo)
            continue;
        const int dist = Distance(Channel[i].mo, listener);
        if (dist >= MAX_SND_DIST || !I_HX_SoundIsPlaying(i))
        {
            StopChannel(i);
            continue;
        }
#if STRIFE
        if (Channel[i].sound_id >= NUMSFX)
        {
            I_HX_SetSoundVolume(i, snd_VoiceVolume * 8);
            continue;
        }
#endif
        I_HX_SetSoundVolume(i, Loudness(dist, Channel[i].volume));
        Channel[i].priority = Priority(Channel[i].sound_id, dist);
    }
}

boolean S_GetSoundPlayingInfo(mobj_t * mobj, int sound_id)
{
    for (int i = 0; i < NUM_SOUND_CHANNELS; i++)
        if (Channel[i].sound_id == sound_id && Channel[i].mo == mobj)
            return I_HX_SoundIsPlaying(i);
    return false;
}

#if STRIFE
//==========================================================================
//
// S_StartVoice
//
// I_StartVoice: somebody speaks, by the number of the sound, or if it is 0
// stops doing so. There is only ever one voice.
//
//==========================================================================

void S_StartVoice(int sound_id)
{
    int chan = 0;

    for (int i = 0; i < NUM_SOUND_CHANNELS; i++)
        if (Channel[i].mo && Channel[i].sound_id >= NUMSFX)
            StopChannel(i);
    if (!sound_id || !snd_VoiceVolume)
        return;
    for (int i = 0; i < NUM_SOUND_CHANNELS && Channel[chan].mo; i++)
        if (!Channel[i].mo || Channel[i].priority < Channel[chan].priority)
            chan = i;
    if (!I_HX_StartSound(chan, sound_id, snd_VoiceVolume * 8, NORM_PITCH))
    {
        Channel[chan].mo = NULL;
        return;
    }
    Channel[chan].mo = players[0].mo ? players[0].mo : (const mobj_t *) players;
    Channel[chan].sound_id = sound_id;
    Channel[chan].priority = Priority(sound_id, 0);
    Channel[chan].volume = 127;
}
#endif

//==========================================================================
//
// S_Init
//
//==========================================================================

void S_Init(void)
{
    I_SetMusicVolume(snd_MusicVolume * 8);
}
