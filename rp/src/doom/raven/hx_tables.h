/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_tables.h
 * Description: The names the game knows the sine tables and the clock by.
 */
#ifndef HX_TABLES_H
#define HX_TABLES_H

// MD/Hexen: tables.h has functions for these, which the code indexes.
struct hx_finesine_t
{
    fixed_t operator[](int i) const { return finesine(i); }
    fixed_t operator()(int i) const { return finesine(i); }
};
struct hx_finecosine_t
{
    fixed_t operator[](int i) const { return finesine(i + FINEANGLES / 4); }
    fixed_t operator()(int i) const { return finesine(i + FINEANGLES / 4); }
};
static constexpr hx_finesine_t hx_finesine = {};
static constexpr hx_finecosine_t hx_finecosine = {};
#undef finecosine
#define finesine hx_finesine
#define finecosine hx_finecosine

// MD/Hexen: no d_loop.c; hx_main.cpp runs the tics.
#define TICRATE 35
extern int gametic;
extern "C" void NetUpdate(void);

#endif
