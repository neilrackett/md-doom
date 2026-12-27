/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: hx_types.h
 * Description: The small field types that let Hexen's structures fit the
 *              RP2040. Hexen's code was written for 32-bit pointers,
 *              fixed_t and int everywhere; here a field is stored in as
 *              few bytes as it needs and these classes turn it back into
 *              what the code expects when it is read or written, so
 *              "mobj->target->floorz = sec->floorheight" compiles as it
 *              always did. This, and only this, is why the game is
 *              compiled as C++.
 */
#ifndef HX_TYPES_H
#define HX_TYPES_H

#include "hx_engine.h"

/* A pointer into RAM (the zone, or a static), in 16 bits on the RP2040:
 * see doomtype.h. What it points to must be 4 byte aligned. */
template <typename T>
struct sptr {
  shortptr_t p;

  T *get() const { return (T *)shortptr_to_ptr(p); }
  operator T *() const { return get(); }
  T *operator->() const { return get(); }
  sptr &operator=(T *t) {
    p = ptr_to_shortptr((void *)t);
    return *this;
  }
};

/* What an allocator returns: a pointer to whatever it is assigned to, as
 * C has it. */
struct anyptr {
  void *p;

  template <typename T>
  operator T *() const { return (T *)p; }
};

/* A fixed_t in 16 bits, keeping SHIFT fewer fraction bits than FRACBITS.
 * SHIFT 13: +-4096 units in eighths, which is the step Hexen's floors,
 * doors and lifts move in. SHIFT 16: whole units. */
template <int SHIFT, typename S = int16_t>
struct sfixed {
  S v;

  constexpr operator fixed_t() const { return (fixed_t)((uint32_t)v << SHIFT); }
  sfixed &operator=(fixed_t f) {
    v = (S)(f >> SHIFT);
    return *this;
  }
  sfixed &operator+=(fixed_t f) { return *this = (fixed_t)*this + f; }
  sfixed &operator-=(fixed_t f) { return *this = (fixed_t)*this - f; }
  sfixed &operator>>=(int n) { return *this = (fixed_t)*this >> n; }
  sfixed &operator<<=(int n) { return *this = (fixed_t)*this << n; }
};
typedef sfixed<13> height16_t;

/* An int that is known to fit fewer bits. Written so that a value which
 * does not fit is caught by the debug builds rather than wrapped. */
template <typename S>
struct small {
  S v;

  constexpr operator int() const { return v; }
  small &operator=(int i) {
    v = (S)i;
    assert(v == i);
    return *this;
  }
  small &operator+=(int i) { return *this = v + i; }
  small &operator-=(int i) { return *this = v - i; }
  small &operator|=(int i) { return *this = v | i; }
  small &operator&=(int i) { return *this = v & i; }
  small &operator^=(int i) { return *this = v ^ i; }
  small &operator>>=(int i) { return *this = v >> i; }
  small &operator<<=(int i) { return *this = v << i; }
  int operator++() { *this = v + 1; return v; }
  int operator--() { *this = v - 1; return v; }
  int operator++(int) { int o = v; *this = v + 1; return o; }
  int operator--(int) { int o = v; *this = v - 1; return o; }
};
typedef small<int16_t> int16f_t;

/* One bit per item, all cleared by one memset: what replaces a validcount
 * in every line and sector. */
struct bitset {
  uint32_t *bits;

  bool get(unsigned i) const { return (bits[i >> 5] >> (i & 31)) & 1u; }
  void set(unsigned i) { bits[i >> 5] |= 1u << (i & 31); }
  static size_t bytes(unsigned n) { return (n + 31) / 32 * 4; }
};

#endif
