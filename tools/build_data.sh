#!/bin/bash

#
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#

# Build the SD card data -- the level packs and the music -- and zip them
# as the release ships them, under doom/:
#
#   tools/build_data.sh [OUT.zip]     (default dist/doom/mddoom-level-packs.zip)
#
# or, with HEXEN=1, MD/Hexen's, under hexen/
# (dist/hexen/mdhexen-level-packs.zip), with HERETIC=1, MD/Heretic's, under
# heretic/ (dist/heretic/mdheretic-level-packs.zip), or with STRIFE=1,
# MD/Strife's, under strife/ (dist/strife/mdstrife-level-packs.zip).
#
# Everything it needs it fetches into build/data, pinned: the shareware
# DOOM1.WAD, the HEXEN.WAD of Hexen's demo, the shareware HERETIC1.WAD or the
# STRIFE0.WAD of Strife's demo, by its checksum, and whd_gen's source
# (rp2040-doom, which MD/DOOM does not vendor; see tools/whd_gen) by its
# commit. The same inputs give byte-identical packs. DOOM1_WAD=path,
# HEXEN_WAD=path, HERETIC1_WAD=path or STRIFE0_WAD=path uses a WAD you have,
# if it is that one.
# `make packs` runs this; so does the release.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=$ROOT/build/data
if [ "${HEXEN:-0}" = 1 ]; then
    GAME=hexen
    WAD_NAME=HEXEN.WAD
    WAD=${HEXEN_WAD:-$WORK/$WAD_NAME}
    # The 4-level demo's, as re-released on 18 October 1995 (10,644,136
    # bytes), from id's own zip in the idgames archive: any mirror will do.
    WAD_URLS="https://www.gamers.org/pub/idgames/idstuff/hexen/hexndemo.zip
        https://mirrors.lug.mtu.edu/idgames/idstuff/hexen/hexndemo.zip
        https://youfailit.net/pub/idgames/idstuff/hexen/hexndemo.zip
        https://ftp.fu-berlin.de/pc/games/idgames/idstuff/hexen/hexndemo.zip"
    WAD_SHA256=c26d6e5ca01039d40f9e53fbc15a242616c633f4bbc0fca0b3f73b871101311d
elif [ "${HERETIC:-0}" = 1 ]; then
    GAME=heretic
    WAD_NAME=HERETIC1.WAD
    WAD=${HERETIC1_WAD:-$WORK/$WAD_NAME}
    # The shareware one, v1.2 (5,120,920 bytes), from id's own zip in the
    # idgames archive: any mirror will do.
    WAD_URLS="https://www.gamers.org/pub/idgames/idstuff/heretic/htic_v12.zip
        https://mirrors.lug.mtu.edu/idgames/idstuff/heretic/htic_v12.zip
        https://youfailit.net/pub/idgames/idstuff/heretic/htic_v12.zip
        https://ftp.fu-berlin.de/pc/games/idgames/idstuff/heretic/htic_v12.zip"
    WAD_SHA256=3ab2f21828877e49e5eb3220785aaf8798050b7c4132003b5db7b8f3678bede4
elif [ "${STRIFE:-0}" = 1 ]; then
    GAME=strife
    WAD_NAME=STRIFE0.WAD
    WAD=${STRIFE0_WAD:-$WORK/$WAD_NAME}
    # The demo's, v1.1 (9,934,413 bytes), from Rogue's own zip in the idgames
    # archive: any mirror will do.
    WAD_URLS="https://www.gamers.org/pub/idgames/roguestuff/strife11.zip
        https://mirrors.lug.mtu.edu/idgames/roguestuff/strife11.zip
        https://youfailit.net/pub/idgames/roguestuff/strife11.zip
        https://ftp.fu-berlin.de/pc/games/idgames/roguestuff/strife11.zip"
    WAD_SHA256=f7f557657cbfd5c7eacaaf9d8aaf3e80512467b51ebfb7c567078ef9bf648ef8
else
    GAME=doom
    WAD_NAME=DOOM1.WAD
    WAD=${DOOM1_WAD:-$WORK/$WAD_NAME}
    # The shareware one, v1.9 (4,196,020 bytes), from ataritt-doom's
    # release, whose own workflow never replaces it.
    WAD_URLS=https://github.com/neilrackett/ataritt-doom/releases/download/latest/DOOM1.WAD
    WAD_SHA256=1d7d43be501e67d927e415e0b8f3e29c3bf33075e859721816f652a526cac771
fi
OUT=${1:-$ROOT/dist/$GAME/md$GAME-level-packs.zip}
# whd_gen's source.
RP2040_DOOM_URL=https://github.com/kilograham/rp2040-doom.git
RP2040_DOOM_COMMIT=29a453c980918a03e40fc8b69b024e7a3bdb5dc2

sha256() {
    python3 -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' "$1"
}

mkdir -p "$WORK"

have_wad() {
    [ -f "$WAD" ] && [ "$(sha256 "$WAD")" = "$WAD_SHA256" ]
}

# The zip has the WAD itself, or id's installer: a self-extracting LHA
# archive cut into floppy-sized pieces. bsdtar (Linux: libarchive-tools)
# reads that.
unpack_installer() {
    [ -f "$WORK/wad/$WAD_NAME" ] && return
    cat "$WORK"/wad/*.[1-9] > "$WORK/wad/installer" &&
        bsdtar -xf "$WORK/wad/installer" -C "$WORK/wad" "$WAD_NAME"
}

if [ "$WAD" = "$WORK/$WAD_NAME" ] && ! have_wad; then
    echo "Fetching $WAD_NAME"
    for url in $WAD_URLS; do
        case $url in
        *.zip)
            curl -fsSL --connect-timeout 20 --max-time 120 -o "$WORK/wad.zip" "$url" &&
                python3 -m zipfile -e "$WORK/wad.zip" "$WORK/wad" &&
                unpack_installer &&
                mv "$WORK/wad/$WAD_NAME" "$WAD" || true
            rm -rf "$WORK/wad.zip" "$WORK/wad"
            ;;
        *) curl -fsSL -o "$WAD" "$url" || true ;;
        esac
        have_wad && break
        echo "Not from $url"
    done
fi
if ! have_wad; then
    echo "ERROR: $WAD is not the $WAD_NAME this is for (SHA-256 $WAD_SHA256)"
    exit 1
fi

SRC=$WORK/rp2040-doom
if [ "$(git -C "$SRC" rev-parse HEAD 2>/dev/null || true)" != "$RP2040_DOOM_COMMIT" ]; then
    echo "Fetching rp2040-doom ${RP2040_DOOM_COMMIT:0:7}"
    rm -rf "$SRC"
    git init -q "$SRC"
    git -C "$SRC" fetch -q --depth 1 "$RP2040_DOOM_URL" "$RP2040_DOOM_COMMIT"
    git -C "$SRC" -c advice.detachedHead=false checkout -q FETCH_HEAD
fi

# The packs' budget is the window the firmware programs one into, which for
# MD/Hexen, MD/Heretic and MD/Strife is smaller by what their code takes.
LD=$ROOT/rp/src/memmap_rp.ld
KB=$(sed -nE 's/^ *PACK_FLASH\(rw\) *: *ORIGIN *=[^,]*, *LENGTH *= *([0-9]+)k.*/\1/p' "$LD")
RAVEN_KB=$(sed -nE 's/^__raven_code *= *DEFINED\(__raven\) *\? *([0-9]+)k.*/\1/p' "$LD")
if [ -z "$KB" ] || [ -z "$RAVEN_KB" ]; then
    echo "ERROR: no PACK_FLASH length or __raven_code in rp/src/memmap_rp.ld"
    exit 1
fi

echo "Building whd_gen"
cmake -S "$ROOT/tools/whd_gen" -B "$WORK/whd_gen" -DRP2040_DOOM_SRC="$SRC/src" > /dev/null
cmake --build "$WORK/whd_gen" --parallel > /dev/null

rm -rf "$WORK/$GAME"
if [ "$GAME" != doom ]; then
    python3 "$ROOT/tools/${GAME}pack.py" "$WAD" "$WORK/$GAME" \
        "--$GAME-src" "$ROOT/rp/src/doom/$GAME" --whd-gen "$WORK/whd_gen/whd_gen_hexen" \
        --budget $(((KB - RAVEN_KB) * 1024))
else
    python3 "$ROOT/tools/levelpack.py" "$WAD" "$WORK/doom" \
        --doom-src "$ROOT/rp/src/doom/doom" --whd-gen "$WORK/whd_gen/whd_gen" \
        --budget $((KB * 1024)) --no-ui --no-rotations --sfx-rate 5000
    rm -f "$WORK"/doom/*.wad # whd_gen's input, one per map
fi

mkdir -p "$(dirname "$OUT")"
rm -f "$OUT"
(cd "$WORK" && python3 -m zipfile -c "$OUT" "$GAME")
echo "Wrote $OUT"
