//
// Copyright(C) 1993-1996 Id Software, Inc.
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
// External definitions for action pointer functions.
//
// MD/Strife: from Chocolate Doom's strife, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.

#ifndef STRIFE_P_ACTION_H
#define STRIFE_P_ACTION_H

void A_Light0(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_WeaponReady(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_Lower(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_Raise(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_Punch(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_ReFire(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_GunFlashThinker(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireElectricBolt(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_CheckReload(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FirePoisonBolt(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireMissile(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_Light1(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_Light2(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireRifle(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireFlameThrower(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireMauler1(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_MaulerSound(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireMauler2(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireGrenade(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_SigilSound(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_GunFlash(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_FireSigil(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_SigilShock(struct mobj_s *actor, struct player_s *player, struct pspdef_s *psp);
void A_DeathExplode3(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_RaiseAlarm(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_MissileTick(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_DeathExplode5(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnGrenadeFire(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_DeathExplode1(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_BurnSpread(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ClearForceField(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FireChainShot(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_MissileSmoke(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Tracer(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ActiveSound(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_TorpedoExplode(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_DeathExplode2(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Pain(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_PlayerScream(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Fall(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_BodyParts(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_XScream(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FriendLook(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_MerchantPain(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ClearSoundTarget(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Scream(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_DropBurnFlesh(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_RandomWalk(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_PeasantCrash(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FaceTarget(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_PeasantPunch(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ZombieInSpecialSector(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_HideZombie(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnZombie(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ShadowOn(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ShadowOff(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Look(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Chase(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CheckTargetVisible(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_BulletAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnSpectreD(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_RobotMelee(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ReaverAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ModifyVisibility(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SetTLOptions(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_AcolyteSpecial(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_TemplarMauler(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CrusaderAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CrusaderLeft(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CrusaderRight(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CheckTargetVisible2(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_BossDeath(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_BishopAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnSpectreB(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_AlertSpectreC(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FloatWeave(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_BossMeleeAtk(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FireHookShot(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnSpectreE(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ProgrammerAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_NodeChunk(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_HeadChunk(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FireSigilEOffshoot(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpectreCAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpectreDAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpectreEAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FireSigilWeapon(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_EntityDeath(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnEntity(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SigilTrail(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Sigil_E_Action(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Sigil_A_Action(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SentinelAttack(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_StalkerSetLook(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_StalkerThink(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_StalkerChase(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_StalkerScratch(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_StalkerDrop(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_InqChase(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_InqFlyCheck(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_InqGrenade(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_InqTakeOff(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_InqFly(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_InqTossArm(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ProgrammerMelee(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ProgrammerDie(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_FlameDeath(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_Listen(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ClaxonBlare(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_QuestMsg(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_SpawnSparkPuff(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CrystalRadiusAtk(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_CrystalExplode(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_ExtraLightOff(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);
void A_TeleportBeacon(struct mobj_s *actor, struct player_s *player = NULL, struct pspdef_s *psp = NULL);

#endif
