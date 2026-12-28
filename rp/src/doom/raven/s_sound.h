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
// What MD/Hexen and MD/Heretic changed is marked so. Copyright (C) 2026
// Neil Rackett, SPDX-License-Identifier: GPL-3.0-or-later, for the changes.
//


#ifndef __S_SOUND__
#define __S_SOUND__

extern int snd_MaxVolume;
extern int snd_MusicVolume;
#if STRIFE
extern int snd_VoiceVolume;
void S_StartVoice(int sound_id);
#endif

// MD/Hexen: what makes a sound can also be a sector or a polyobj, by
// SECTOR_ORG() and POLY_ORG() (h2def.h, doomdef.h).
void S_StartSound(mobj_t * origin, int sound_id);
void S_StartSoundAtVolume(mobj_t * origin, int sound_id, int volume);
void S_StopSound(mobj_t * origin);
void S_StopAllSound(void);
void S_PauseSound(void);
void S_ResumeSound(void);
void S_UpdateSounds(mobj_t * listener);
void S_StartSong(int song, boolean loop);
void S_StartSongName(const char *songLump, boolean loop);
void S_Init(void);
void S_SetMusicVolume(void);
boolean S_GetSoundPlayingInfo(mobj_t * mobj, int sound_id);

#endif
