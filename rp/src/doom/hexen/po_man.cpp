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
// MD/Hexen: from Chocolate Doom's hexen, changed for the RP2040; what is
// different is marked so. Copyright (C) 2026 Neil Rackett,
// SPDX-License-Identifier: GPL-3.0-or-later, for the changes.


// HEADER FILES ------------------------------------------------------------

#include "h2def.h"
#include "i_system.h"
#include "m_bbox.h"
#include "i_swap.h"
#include "p_local.h"
#include "r_local.h"

// PRIVATE FUNCTION PROTOTYPES ---------------------------------------------

static polyobj_t *GetPolyobj(int polyNum);
static int GetPolyobjMirror(int poly);
static boolean CheckMobjBlocking(seg_t * seg, polyobj_t * po);

// PUBLIC DATA DEFINITIONS -------------------------------------------------

polyobj_t *polyobjs;            // list of all poly-objects on the level
int po_NumPolyobjs;

// CODE --------------------------------------------------------------------

// ===== Polyobj Event Code =====

//==========================================================================
//
// T_RotatePoly
//
//==========================================================================

void T_RotatePoly(thinker_t *thinker)
{
    polyevent_t *pe = (polyevent_t *) thinker;
    int absSpeed;
    polyobj_t *poly;

    if (PO_RotatePolyobj(pe->polyobj, pe->speed))
    {
        absSpeed = abs(pe->speed);

        if (pe->dist == -1)
        {                       // perpetual polyobj
            return;
        }
        pe->dist -= absSpeed;
        if (pe->dist <= 0)
        {
            poly = GetPolyobj(pe->polyobj);
            if (poly->specialdata == pe)
            {
                poly->specialdata = NULL;
            }
            SN_StopSequence(POLY_ORG(poly));
            P_PolyobjFinished(poly->tag);
            P_RemoveThinker(&pe->thinker);
        }
        if (pe->dist < absSpeed)
        {
            pe->speed = pe->dist * (pe->speed < 0 ? -1 : 1);
        }
    }
}

//==========================================================================
//
// EV_RotatePoly
//
//==========================================================================

boolean EV_RotatePoly(line_t * line, const byte *args, int direction, boolean
                      overRide)
{
    int mirror;
    int polyNum;
    polyevent_t *pe;
    polyobj_t *poly;

    polyNum = args[0];
    poly = GetPolyobj(polyNum);
    if (poly != NULL)
    {
        if (poly->specialdata && !overRide)
        {                       // poly is already moving
            return false;
        }
    }
    else
    {
        I_Error("EV_RotatePoly:  Invalid polyobj num: %d\n", polyNum);
    }
    pe = P_NewThinker(sizeof(polyevent_t));
    P_AddThinker(&pe->thinker);
    pe->thinker.function = T_RotatePoly;
    pe->polyobj = polyNum;
    if (args[2])
    {
        if (args[2] == 255)
        {
            pe->dist = -1;
        }
        else
        {
            pe->dist = args[2] * (ANG90 / 64);       // Angle
        }
    }
    else
    {
        pe->dist = ANG_MAX - 1;
    }
    pe->speed = (args[1] * direction * (ANG90 / 64)) >> 3;
    poly->specialdata = pe;
    SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                     poly->seqType);

    while ((mirror = GetPolyobjMirror(polyNum)) != 0)
    {
        poly = GetPolyobj(mirror);
        if (poly && poly->specialdata && !overRide)
        {                       // mirroring poly is already in motion
            break;
        }
        pe = P_NewThinker(sizeof(polyevent_t));
        P_AddThinker(&pe->thinker);
        pe->thinker.function = T_RotatePoly;
        poly->specialdata = pe;
        pe->polyobj = mirror;
        if (args[2])
        {
            if (args[2] == 255)
            {
                pe->dist = -1;
            }
            else
            {
                pe->dist = args[2] * (ANG90 / 64);   // Angle
            }
        }
        else
        {
            pe->dist = ANG_MAX - 1;
        }
        poly = GetPolyobj(polyNum);
        if (poly != NULL)
        {
            poly->specialdata = pe;
        }
        else
        {
            I_Error("EV_RotatePoly:  Invalid polyobj num: %d\n", polyNum);
        }
        direction = -direction;
        pe->speed = (args[1] * direction * (ANG90 / 64)) >> 3;
        polyNum = mirror;
        SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                         poly->seqType);
    }
    return true;
}

//==========================================================================
//
// T_MovePoly
//
//==========================================================================

void T_MovePoly(thinker_t *thinker)
{
    polyevent_t *pe = (polyevent_t *) thinker;
    int absSpeed;
    polyobj_t *poly;

    if (PO_MovePolyobj(pe->polyobj, pe->xSpeed, pe->ySpeed))
    {
        absSpeed = abs(pe->speed);
        pe->dist -= absSpeed;
        if (pe->dist <= 0)
        {
            poly = GetPolyobj(pe->polyobj);
            if (poly->specialdata == pe)
            {
                poly->specialdata = NULL;
            }
            SN_StopSequence(POLY_ORG(poly));
            P_PolyobjFinished(poly->tag);
            P_RemoveThinker(&pe->thinker);
        }
        if (pe->dist < absSpeed)
        {
            pe->speed = pe->dist * (pe->speed < 0 ? -1 : 1);
            pe->xSpeed = FixedMul(pe->speed, finecosine[pe->angle]);
            pe->ySpeed = FixedMul(pe->speed, finesine[pe->angle]);
        }
    }
}

//==========================================================================
//
// EV_MovePoly
//
//==========================================================================

boolean EV_MovePoly(line_t * line, const byte *args, boolean timesEight, boolean
                    overRide)
{
    int mirror;
    int polyNum;
    polyevent_t *pe;
    polyobj_t *poly;
    angle_t an;

    polyNum = args[0];
    poly = GetPolyobj(polyNum);
    if (poly != NULL)
    {
        if (poly->specialdata && !overRide)
        {                       // poly is already moving
            return false;
        }
    }
    else
    {
        I_Error("EV_MovePoly:  Invalid polyobj num: %d\n", polyNum);
    }
    pe = P_NewThinker(sizeof(polyevent_t));
    P_AddThinker(&pe->thinker);
    pe->thinker.function = T_MovePoly;
    pe->polyobj = polyNum;
    if (timesEight)
    {
        pe->dist = args[3] * 8 * FRACUNIT;
    }
    else
    {
        pe->dist = args[3] * FRACUNIT;  // Distance
    }
    pe->speed = args[1] * (FRACUNIT / 8);
    poly->specialdata = pe;

    an = args[2] * (ANG90 / 64);

    pe->angle = an >> ANGLETOFINESHIFT;
    pe->xSpeed = FixedMul(pe->speed, finecosine[pe->angle]);
    pe->ySpeed = FixedMul(pe->speed, finesine[pe->angle]);
    SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                     poly->seqType);

    while ((mirror = GetPolyobjMirror(polyNum)) != 0)
    {
        poly = GetPolyobj(mirror);
        if (poly && poly->specialdata && !overRide)
        {                       // mirroring poly is already in motion
            break;
        }
        pe = P_NewThinker(sizeof(polyevent_t));
        P_AddThinker(&pe->thinker);
        pe->thinker.function = T_MovePoly;
        pe->polyobj = mirror;
        poly->specialdata = pe;
        if (timesEight)
        {
            pe->dist = args[3] * 8 * FRACUNIT;
        }
        else
        {
            pe->dist = args[3] * FRACUNIT;      // Distance
        }
        pe->speed = args[1] * (FRACUNIT / 8);
        an = an + ANG180;    // reverse the angle
        pe->angle = an >> ANGLETOFINESHIFT;
        pe->xSpeed = FixedMul(pe->speed, finecosine[pe->angle]);
        pe->ySpeed = FixedMul(pe->speed, finesine[pe->angle]);
        polyNum = mirror;
        SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                         poly->seqType);
    }
    return true;
}

//==========================================================================
//
// T_PolyDoor
//
//==========================================================================

void T_PolyDoor(thinker_t *thinker)
{
    polydoor_t *pd = (polydoor_t *) thinker;
    int absSpeed;
    polyobj_t *poly;

    if (pd->tics)
    {
        if (!--pd->tics)
        {
            poly = GetPolyobj(pd->polyobj);
            SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                             poly->seqType);
        }
        return;
    }
    switch (pd->type)
    {
        case PODOOR_SLIDE:
            if (PO_MovePolyobj(pd->polyobj, pd->xSpeed, pd->ySpeed))
            {
                absSpeed = abs(pd->speed);
                pd->dist -= absSpeed;
                if (pd->dist <= 0)
                {
                    poly = GetPolyobj(pd->polyobj);
                    SN_StopSequence(POLY_ORG(poly));
                    if (!pd->close)
                    {
                        pd->dist = pd->totalDist;
                        pd->close = true;
                        pd->tics = pd->waitTics;
                        pd->direction = (ANG_MAX >> ANGLETOFINESHIFT) -
                            pd->direction;
                        pd->xSpeed = -pd->xSpeed;
                        pd->ySpeed = -pd->ySpeed;
                    }
                    else
                    {
                        if (poly->specialdata == pd)
                        {
                            poly->specialdata = NULL;
                        }
                        P_PolyobjFinished(poly->tag);
                        P_RemoveThinker(&pd->thinker);
                    }
                }
            }
            else
            {
                poly = GetPolyobj(pd->polyobj);
                if (poly->crush || !pd->close)
                {               // continue moving if the poly is a crusher, or is opening
                    return;
                }
                else
                {               // open back up
                    pd->dist = pd->totalDist - pd->dist;
                    pd->direction = (ANG_MAX >> ANGLETOFINESHIFT) -
                        pd->direction;
                    pd->xSpeed = -pd->xSpeed;
                    pd->ySpeed = -pd->ySpeed;
                    pd->close = false;
                    SN_StartSequence(POLY_ORG(poly),
                                     SEQ_DOOR_STONE + poly->seqType);
                }
            }
            break;
        case PODOOR_SWING:
            if (PO_RotatePolyobj(pd->polyobj, pd->speed))
            {
                absSpeed = abs(pd->speed);
                if (pd->dist == -1)
                {               // perpetual polyobj
                    return;
                }
                pd->dist -= absSpeed;
                if (pd->dist <= 0)
                {
                    poly = GetPolyobj(pd->polyobj);
                    SN_StopSequence(POLY_ORG(poly));
                    if (!pd->close)
                    {
                        pd->dist = pd->totalDist;
                        pd->close = true;
                        pd->tics = pd->waitTics;
                        pd->speed = -pd->speed;
                    }
                    else
                    {
                        if (poly->specialdata == pd)
                        {
                            poly->specialdata = NULL;
                        }
                        P_PolyobjFinished(poly->tag);
                        P_RemoveThinker(&pd->thinker);
                    }
                }
            }
            else
            {
                poly = GetPolyobj(pd->polyobj);
                if (poly->crush || !pd->close)
                {               // continue moving if the poly is a crusher, or is opening
                    return;
                }
                else
                {               // open back up and rewait
                    pd->dist = pd->totalDist - pd->dist;
                    pd->speed = -pd->speed;
                    pd->close = false;
                    SN_StartSequence(POLY_ORG(poly),
                                     SEQ_DOOR_STONE + poly->seqType);
                }
            }
            break;
        default:
            break;
    }
}

//==========================================================================
//
// EV_OpenPolyDoor
//
//==========================================================================

boolean EV_OpenPolyDoor(line_t * line, const byte *args, podoortype_t type)
{
    int mirror;
    int polyNum;
    polydoor_t *pd;
    polyobj_t *poly;
    angle_t an = 0;

    polyNum = args[0];
    poly = GetPolyobj(polyNum);
    if (poly != NULL)
    {
        if (poly->specialdata)
        {                       // poly is already moving
            return false;
        }
    }
    else
    {
        I_Error("EV_OpenPolyDoor:  Invalid polyobj num: %d\n", polyNum);
    }
    pd = P_NewThinker(sizeof(polydoor_t));
    memset(pd, 0, sizeof(polydoor_t));
    P_AddThinker(&pd->thinker);
    pd->thinker.function = T_PolyDoor;
    pd->type = type;
    pd->polyobj = polyNum;
    if (type == PODOOR_SLIDE)
    {
        pd->waitTics = args[4];
        pd->speed = args[1] * (FRACUNIT / 8);
        pd->totalDist = args[3] * FRACUNIT;     // Distance
        pd->dist = pd->totalDist;
        an = args[2] * (ANG90 / 64);
        pd->direction = an >> ANGLETOFINESHIFT;
        pd->xSpeed = FixedMul(pd->speed, finecosine[pd->direction]);
        pd->ySpeed = FixedMul(pd->speed, finesine[pd->direction]);
        SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                         poly->seqType);
    }
    else if (type == PODOOR_SWING)
    {
        pd->waitTics = args[3];
        pd->direction = 1;      // ADD:  PODOOR_SWINGL, PODOOR_SWINGR
        pd->speed = (args[1] * pd->direction * (ANG90 / 64)) >> 3;
        pd->totalDist = args[2] * (ANG90 / 64);
        pd->dist = pd->totalDist;
        SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                         poly->seqType);
    }

    poly->specialdata = pd;

    while ((mirror = GetPolyobjMirror(polyNum)) != 0)
    {
        poly = GetPolyobj(mirror);
        if (poly && poly->specialdata)
        {                       // mirroring poly is already in motion
            break;
        }
        pd = P_NewThinker(sizeof(polydoor_t));
        memset(pd, 0, sizeof(polydoor_t));
        P_AddThinker(&pd->thinker);
        pd->thinker.function = T_PolyDoor;
        pd->polyobj = mirror;
        pd->type = type;
        poly->specialdata = pd;
        if (type == PODOOR_SLIDE)
        {
            pd->waitTics = args[4];
            pd->speed = args[1] * (FRACUNIT / 8);
            pd->totalDist = args[3] * FRACUNIT; // Distance
            pd->dist = pd->totalDist;
            an = an + ANG180;        // reverse the angle
            pd->direction = an >> ANGLETOFINESHIFT;
            pd->xSpeed = FixedMul(pd->speed, finecosine[pd->direction]);
            pd->ySpeed = FixedMul(pd->speed, finesine[pd->direction]);
            SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                             poly->seqType);
        }
        else if (type == PODOOR_SWING)
        {
            pd->waitTics = args[3];
            pd->direction = -1; // ADD:  same as above
            pd->speed = (args[1] * pd->direction * (ANG90 / 64)) >> 3;
            pd->totalDist = args[2] * (ANG90 / 64);
            pd->dist = pd->totalDist;
            SN_StartSequence(POLY_ORG(poly), SEQ_DOOR_STONE +
                             poly->seqType);
        }
        polyNum = mirror;
    }
    return true;
}

// ===== Higher Level Poly Interface code =====

//==========================================================================
//
// GetPolyobj
//
//==========================================================================

static polyobj_t *GetPolyobj(int polyNum)
{
    int i;

    for (i = 0; i < po_NumPolyobjs; i++)
    {
        if (polyobjs[i].tag == polyNum)
        {
            return &polyobjs[i];
        }
    }
    return NULL;
}

//==========================================================================
//
// GetPolyobjMirror
//
//==========================================================================

static int GetPolyobjMirror(int poly)
{
    int i;

    for (i = 0; i < po_NumPolyobjs; i++)
    {
        if (polyobjs[i].tag == poly)
        {
            return polyobjs[i].flash->mirror;
        }
    }
    return 0;
}

//==========================================================================
//
// ThrustMobj
//
//==========================================================================

static void ThrustMobj(mobj_t * mobj, seg_t * seg, polyobj_t * po)
{
    int thrustAngle;
    int thrustX;
    int thrustY;
    polyevent_t *pe;

    int force;

    if (!(mobj->flags & MF_SHOOTABLE) && !mobj->player)
    {
        return;
    }
    thrustAngle = (R_PointToAngle2(seg->v1->x, seg->v1->y,
                                   seg->v2->x, seg->v2->y) - ANG90)
        >> ANGLETOFINESHIFT;

    pe = (polyevent_t *) po->specialdata.get();
    if (pe)
    {
        if (pe->thinker.function == T_RotatePoly)
        {
            force = pe->speed >> 8;
        }
        else
        {
            force = pe->speed >> 3;
        }
        if (force < FRACUNIT)
        {
            force = FRACUNIT;
        }
        else if (force > 4 * FRACUNIT)
        {
            force = 4 * FRACUNIT;
        }
    }
    else
    {
        force = FRACUNIT;
    }

    thrustX = FixedMul(force, finecosine[thrustAngle]);
    thrustY = FixedMul(force, finesine[thrustAngle]);
    mobj->momx += thrustX;
    mobj->momy += thrustY;
    if (po->crush)
    {
        if (!P_CheckPosition(mobj, mobj->x + thrustX, mobj->y + thrustY))
        {
            P_DamageMobj(mobj, NULL, NULL, 3);
        }
    }
}

//==========================================================================
//
// PlacePolyobj
//
// MD/Hexen: The lines' boxes and slopes, the segs' angles and so on are all
// worked out from where the vertexes are (r_local.h), and those from the
// pack's, which are about the anchor, so putting a polyobj somewhere is this
// and undoing it is doing it again. It also says which blocks it is in, for
// P_BlockLinesIterator.
//
//==========================================================================

static void PlacePolyobj(polyobj_t * po)
{
    const int an = po->angle >> ANGLETOFINESHIFT;
    const fixed_t c = finecosine[an], s = finesine[an];
    fixed_t box[4];

    M_ClearBox(box);
    for (int i = 0; i < 2 * po->numsegs(); i++)
    {
        const seg_t *const seg = po->seg(i / 2);
        const int v = i & 1 ? (int) seg->rawv2 : (int) seg->rawv1;
        const hxvertex_t *const from = &hx_level.vertexes[v];
        const fixed_t x = (from->x - po->flash->anchorx) * FRACUNIT;
        const fixed_t y = (from->y - po->flash->anchory) * FRACUNIT;
        vertex_t *const to = &hx_level.polyverts[v - hx_level.firstpolyvert];

        assert(v >= hx_level.firstpolyvert);
        to->x = po->startSpot.x + (an ? FixedMul(x, c) - FixedMul(y, s) : x);
        to->y = po->startSpot.y + (an ? FixedMul(x, s) + FixedMul(y, c) : y);
        M_AddToBox(box, to->x, to->y);
    }
    po->bbox[BOXRIGHT] = (box[BOXRIGHT] - bmaporgx) >> MAPBLOCKSHIFT;
    po->bbox[BOXLEFT] = (box[BOXLEFT] - bmaporgx) >> MAPBLOCKSHIFT;
    po->bbox[BOXTOP] = (box[BOXTOP] - bmaporgy) >> MAPBLOCKSHIFT;
    po->bbox[BOXBOTTOM] = (box[BOXBOTTOM] - bmaporgy) >> MAPBLOCKSHIFT;
}

static boolean PolyobjBlocked(polyobj_t * po)
{
    boolean blocked = false;

    for (int i = 0; i < po->numsegs(); i++)
    {
        if (CheckMobjBlocking(po->seg(i), po))
        {
            blocked = true;
        }
    }
    return blocked;
}

//==========================================================================
//
// PO_MovePolyobj
//
//==========================================================================

boolean PO_MovePolyobj(int num, int x, int y)
{
    polyobj_t *po;

    if (!(po = GetPolyobj(num)))
    {
        I_Error("PO_MovePolyobj:  Invalid polyobj number: %d\n", num);
    }
    po->startSpot.x += x;
    po->startSpot.y += y;
    PlacePolyobj(po);
    if (PolyobjBlocked(po))
    {
        po->startSpot.x -= x;
        po->startSpot.y -= y;
        PlacePolyobj(po);
        return false;
    }
    return true;
}

//==========================================================================
//
// PO_RotatePolyobj
//
//==========================================================================

boolean PO_RotatePolyobj(int num, angle_t angle)
{
    polyobj_t *po;

    if (!(po = GetPolyobj(num)))
    {
        I_Error("PO_RotatePolyobj:  Invalid polyobj number: %d\n", num);
    }
    po->angle += angle;
    PlacePolyobj(po);
    if (PolyobjBlocked(po))
    {
        po->angle -= angle;
        PlacePolyobj(po);
        return false;
    }
    return true;
}

//==========================================================================
//
// CheckMobjBlocking
//
//==========================================================================

static boolean CheckMobjBlocking(seg_t * seg, polyobj_t * po)
{
    mobj_t *mobj;
    int i, j;
    int left, right, top, bottom;
    int tmbbox[4];
    line_t *ld;
    boolean blocked;

    ld = seg->linedef;

    top = (ld->bbox[BOXTOP] - bmaporgy + MAXRADIUS) >> MAPBLOCKSHIFT;
    bottom = (ld->bbox[BOXBOTTOM] - bmaporgy - MAXRADIUS) >> MAPBLOCKSHIFT;
    left = (ld->bbox[BOXLEFT] - bmaporgx - MAXRADIUS) >> MAPBLOCKSHIFT;
    right = (ld->bbox[BOXRIGHT] - bmaporgx + MAXRADIUS) >> MAPBLOCKSHIFT;

    blocked = false;

    bottom = bottom < 0 ? 0 : bottom;
    bottom = bottom >= bmapheight ? bmapheight - 1 : bottom;
    top = top < 0 ? 0 : top;
    top = top >= bmapheight ? bmapheight - 1 : top;
    left = left < 0 ? 0 : left;
    left = left >= bmapwidth ? bmapwidth - 1 : left;
    right = right < 0 ? 0 : right;
    right = right >= bmapwidth ? bmapwidth - 1 : right;

    for (j = bottom * bmapwidth; j <= top * bmapwidth; j += bmapwidth)
    {
        for (i = left; i <= right; i++)
        {
            for (mobj = blocklinks[j + i]; mobj; mobj = mobj->bnext)
            {
                if (mobj->flags & MF_SOLID || mobj->player)
                {
                    tmbbox[BOXTOP] = mobj->y + mobj->radius;
                    tmbbox[BOXBOTTOM] = mobj->y - mobj->radius;
                    tmbbox[BOXLEFT] = mobj->x - mobj->radius;
                    tmbbox[BOXRIGHT] = mobj->x + mobj->radius;

                    if (tmbbox[BOXRIGHT] <= ld->bbox[BOXLEFT]
                        || tmbbox[BOXLEFT] >= ld->bbox[BOXRIGHT]
                        || tmbbox[BOXTOP] <= ld->bbox[BOXBOTTOM]
                        || tmbbox[BOXBOTTOM] >= ld->bbox[BOXTOP])
                    {
                        continue;
                    }
                    if (P_BoxOnLineSide(tmbbox, ld) != -1)
                    {
                        continue;
                    }
                    ThrustMobj(mobj, seg, po);
                    blocked = true;
                }
            }
        }
    }
    return blocked;
}

//==========================================================================
//
// PO_Init
//
// MD/Hexen: the pack has worked out which segs each has.
//
//==========================================================================

void PO_Init(void)
{
    const int size = po_NumPolyobjs * sizeof(polyobj_t);

    if (!po_NumPolyobjs)
        return;
    polyobjs = (polyobj_t *) Z_Malloc(size, PU_LEVEL, 0);
    memset((void *) polyobjs, 0, size);
    for (int i = 0; i < po_NumPolyobjs; i++)
    {
        polyobj_t *const po = &polyobjs[i];
        const hxpoly_t *const flash = &hx_level.polys[i];
        int x = 0, y = 0;

        po->flash = flash;
        po->startSpot.x = flash->spotx * FRACUNIT;
        po->startSpot.y = flash->spoty * FRACUNIT;
        po->tag = flash->tag;
        po->seqType = flash->seqtype;
        po->crush = flash->crush;
        PlacePolyobj(po);

        // It is drawn as part of the subsector its middle is in, wherever
        // it moves.
        for (int j = 0; j < po->numsegs(); j++)
        {
            x += po->seg(j)->v1->x >> FRACBITS;
            y += po->seg(j)->v1->y >> FRACBITS;
        }
        po->subsector = R_PointInSubsector(x / po->numsegs() * FRACUNIT,
                                           y / po->numsegs() * FRACUNIT)
            - subsectors;
    }
}

//==========================================================================
//
// PO_Busy
//
//==========================================================================

boolean PO_Busy(int polyobj)
{
    polyobj_t *poly;

    poly = GetPolyobj(polyobj);
    if (!poly->specialdata)
    {
        return false;
    }
    else
    {
        return true;
    }
}
