# AGENTS.md — md-doom

This file is the playbook for coding agents working in this repository. It is
the single source of truth; `CLAUDE.md` is a one-line `@AGENTS.md` import, so
Claude Code loads this file too. Edit this file, not `CLAUDE.md`.

MD/DOOM is built on the **md-framebuffer-template** as carried in md-lynx;
most of what follows describes that platform, and the app-specific parts are
under "MD/DOOM" below.

See also: `README.md` (the user-facing guide), `CHANGELOG.md` (what each
version changed and why), `programming.md` (the **upstream**
`md-microfirmware-template` reference — useful for background, but its
shared-region table describes the upstream layout, *not* this template's:
the table below and `cart_shared.h` are authoritative here).

## What this repo is

**MD/DOOM — Doom for the Atari ST / STE / MegaST(E)**, a UF2 microfirmware
for the SidecarTridge Multi-device: the RP2040 in the cartridge slot runs the
game and hands the ST a finished 320×200 16-colour screen every VBL, while
also handling SD card I/O, keyboard/joystick input and audio. The ST is a
display and an input device; everything else happens on the Pico.

**Status: playable.** The shareware episode runs on real hardware (v0.1.0,
7 Sep 2026); since then the palettes, blue-noise dither, saved settings,
the Core 1 audio interrupt and the STE DMA handover fix (v0.2.x). What is
here and builds:

- The framebuffer platform (below), taken from md-lynx.
- `rp/src/doom/` — kilograham/rp2040-doom, with the MD platform layer under
  `rp/src/doom/md/` (see "The engine port" below).
- `doom_video.c` — 256 → 16 colour reduction with ordered dither, fused with
  the chunky-to-planar conversion, split across both cores; in ST high res
  (a mono monitor) a 640×400 one-bit picture instead (see "Mono" under Video),
  and on a TT or Falcon with a colour monitor Doom's own 256 colours as 8
  bitplanes (see "TT and Falcon: 256 colours").
- `doom_input.c` — IKBD scancode → Doom key codes (original PC bindings),
  port-1 joystick folded into the Xpad gamepad's state.
- `doom_sound.c` — the framework-era 8-channel PCM mixer (test card only;
  the game mixes in `doom/md/i_mdsound.c`) and the Ghostbusters YM LUT.
- `doom/md/i_mdmusic.c` + `doom/md/i_mdopl.c` — Doom's music as DMX
  played it on an OPL2, synthesised by rp2040-doom's emu8950
  (`doom/opl/`) in the audio interrupt and mixed into the sound effects'
  stream: MUS songs streamed from the SD card (see "Music" under the
  audio pipeline).
- `pack.c` — SD card → `PACK_FLASH` programmer for per-level asset packs.
- `tools/levelpack.py` + `tools/whd_gen/` — the offline pack builder;
  it also writes the songs and their instruments (`D_*.MUS`, `GENMIDI.OP2`);
  `tools/ymmusic.py` (with `tools/stdl_ym.py`, STDL's synth) — the YM
  register renderings the music used before (STM files, no longer read);
  `tools/png_to_mono.py` — the backdrop converter; `tools/gen_bluenoise.py`
  — the blue-noise tile.
- `doomapp.c` — a pipeline **test card** (build with `MDDOOM_TEST_CARD=1`
  in `rp/src/CMakeLists.txt`) that drives the platform without the engine.

The framebuffer platform underneath provides:
- **Dual (page-flipped) framebuffer on the Atari ST side** — tear-free display, fully managed for you.
- **Real 50 Hz**, locked to the ST's vertical blank (in ST high res, a frame every two of the mono monitor's 71 Hz VBLs).
- **~19 ms of compute every VBL** for the app to draw its frame.
- **Chunked drawing on the RP2040** — one byte per pixel; the framework does the chunked → Atari ST planar conversion for you, straight into the cart framebuffer.
- **Atari ST keyboard and joystick handled on the RP2040** — decoded scancodes and stick state delivered straight to your app.
- **STE DMA sound with a YM2149 fallback**, chosen at runtime from what the machine has.

Network plumbing (WiFi / lwIP / mbedTLS / httpc) was deliberately stripped — apps that need it bring it back from `md-microfirmware-template` upstream.

## Build

Top-level build is driven by `build.sh` in the repo root:

```bash
# <board_type> = pico | pico_w | sidecartos_16mb
# <build_type> = debug | release   (note: always compiled as MinSizeRel — see below)
# <app_uuid_key> = UUID4 identifying this app, must match the .json's uuid
./build.sh pico_w release 123e4567-e89b-12d3-a456-426614174000
```

`make` (release, no version bump, all four games: MD/Hexen, MD/Heretic,
MD/Strife, then MD/DOOM), `make doom`, `make hexen`, `make heretic` and
`make strife` (one of them), `make debug` (bumps the version; MD/DOOM, or the game
that `GAME=hexen`, `GAME=heretic` or `GAME=strife` says) and
`make uart` are the day-to-day entry points. The UUIDs come from `uuid-doom.txt`,
`uuid-hexen.txt`, `uuid-heretic.txt` and `uuid-strife.txt`, or from `APP_UUID_KEY`,
`HEXEN_APP_UUID_KEY`, `HERETIC_APP_UUID_KEY` and `STRIFE_APP_UUID_KEY` in the
environment, which come first.

Required host environment:
- ARM GNU Toolchain 14.2 or newer — export `PICO_TOOLCHAIN_PATH` to its `arm-none-eabi/bin` dir. (15.2.rel1 is what this repo was first built with.)
- `atarist-toolkit-docker` (`stcmd`) — needed for the m68k target. `stcmd` requires a PTY (`pty=true`) and Docker running.
- SDK paths (auto-set from the repo if unset): `PICO_SDK_PATH`, `PICO_EXTRAS_PATH`, `FATFS_SDK_PATH`.
- Git + GNU Make. VS Code users: the C/C++ Extension Pack, CMake Tools and Cortex-Debug.
- Clone with `--recursive` (or `git submodule update --init --recursive`): the Xpad ABI comes from `lib/xpad` and both halves of the build need it.

For on-hardware debugging:
- A Raspberry Pi Debug Probe / Picoprobe wired to the Multi-device header — TX, RX **and both GND pins** must be connected.
- Optional helpers: `ARM_GDB_PATH` (the `arm-none-eabi/bin` dir) and `PICO_OPENOCD_PATH` (OpenOCD's `tcl` dir).

Build flow (orchestrated by `build.sh`):
1. Runs `tools/bump_version.sh`, which increments the patch in `version-doom.txt` (`version-hexen.txt`, `version-heretic.txt` and `version-strife.txt` for the others; each game has a version of its own) and syncs it to `rp/version.txt`, `target/version.txt` and `target/atarist/version.txt`. Set `SKIP_VERSION_BUMP=1` to release the version as-is (this is what `make` and `make doom`, `hexen`, `heretic` and `strife` do). Those three copies and `target_firmware.h` are committed as MD/DOOM's, which is why `make` builds it last; after `make hexen`, `make heretic` or `make strife` alone they are that game's.
2. Builds the Atari ST target (`target/atarist/build.sh`) via `stcmd make`. Enforces a **16 KB hard limit** on `BOOT.BIN` (the cartridge code budget — `CART_CARTRIDGE_CODE_SIZE` in `rp/src/include/cart_shared.h`, mirrored as `CARTRIDGE_CODE_SIZE` in `target/atarist/src/main.s`); a build that exceeds it aborts with `ERROR: cartridge code is N bytes; limit is 16384`. A separate copy (`FIRMWARE.IMG`) is then padded to 64 KB to fill the entire shared region, and `firmware.py` converts it into `rp/src/include/target_firmware.h` (a C byte array embedded in the RP firmware). `FORCE_NO_DMA=1` in the environment forces the m68k to report "no DMA sound" so the YM path can be tested on an STE.
3. Builds the RP firmware (`rp/build.sh`): pins submodule versions (pico-sdk 2.2.0, pico-extras sdk-2.2.0, fatfs-sdk at a specific commit), runs CMake, produces `rp/dist/rp-<board>.uf2`. The FatFs configuration lives at `rp/src/ff/ffconf.h` and shadows the submodule's default via `target_include_directories(... BEFORE PRIVATE)` in `rp/src/CMakeLists.txt`, so the `fatfs-sdk` submodule stays pristine.
4. Computes MD5, renames to `dist/doom/<APP_UUID>.uf2`, and substitutes UUID/MD5/version into `dist/doom/<APP_UUID>.json` from the `desc/app-doom.json` template (the others' are `desc/app-hexen.json`, `desc/app-heretic.json` and `desc/app-strife.json`, and their files go in `dist/hexen`, `dist/heretic` and `dist/strife`). A build empties its own game's folder first, not the others'.

### Build gotchas
- **CMake always builds with `-DCMAKE_BUILD_TYPE=MinSizeRel`** regardless of the `<build_type>` argument. `<build_type>` only controls the `DEBUG_MODE` macro and the dist filename.
- Harmless VASM warnings during the m68k build (`target data type overflow`, `trailing garbage after option -D`) can be ignored, as can the `memset ... overflows the destination` warning from `memfunc.h`.
- VASM/`stcmd` errors like `the input device is not a TTY` mean `stcmd` was invoked without a PTY. `target/atarist/build.sh` already exports `STCMD_NO_TTY=1` for every `stcmd` call it makes; you only need to export it yourself if invoking `stcmd` directly from a non-TTY context. Without it the m68k build can fail silently and the previous `BOOT.BIN` survives — leading to a working RP firmware that displays garbage on the ST because `target_firmware.h` is stale.

### Troubleshooting

| Symptom | Fix |
| --- | --- |
| `the input device is not a TTY` when using `stcmd` | `target/atarist/build.sh` already sets `STCMD_NO_TTY=1` for every stcmd call. If you invoke `stcmd` directly from a non-TTY context, export `STCMD_NO_TTY=1` first. |
| `arm-none-eabi-gcc not found` | Ensure `PICO_TOOLCHAIN_PATH` points to the Arm GNU toolchain bin dir. |
| `ERROR: cartridge code is N bytes; limit is 16384` | The m68k cartridge grew past 16 KB. Trim `target/atarist/src/` (`main.s` / `userfw.s` and their includes), or move data into `APP_FREE` / `SHARED_VARIABLES` rather than embedding it in the cartridge image. |
| `ERROR: .../lib/xpad/src/xpad.inc missing` | Run `git submodule update --init --recursive`. |
| Final steps fail copying the UF2 | An upstream compile failed — scroll back for the first error before the copy step. |
| `region RAM overflowed` at link, or the app bails to Booster at boot | RAM ran out. Check the `__bss_end__` .. `__StackLimit` window in `rp/build-*/rp.elf.map`. See "Memory layout". |
| `region FLASH overflowed` at link | Code outgrew the 372 KB `FLASH` region. Move the `FLASH` / `PACK_FLASH` boundary in `memmap_rp.ld` and lower `tools/levelpack.py`'s `--budget` to match. |
| The Atari ST display shows garbage | Almost always a stale `target_firmware.h`. Confirm `target/atarist/dist/BOOT.BIN` was regenerated by the current build (compare its timestamp to the game's files in `dist/`). |
| Test card's `F3` says `PACK FAILED` | No `/doom/E1M1.whx` on the card, or it is larger than the 780 KB window. Build packs with `tools/levelpack.py` (see `tools/whd_gen/README.md`). |

### CI / release
- **Every push to `main` is a release** (`.github/workflows/release.yml`): `make`, with the `APP_UUID_KEY`, `HEXEN_APP_UUID_KEY`, `HERETIC_APP_UUID_KEY` and `STRIFE_APP_UUID_KEY` secrets, then `make packs` for each; a tag named from `version-doom.txt` (left alone if it already exists; the others' versions are not tagged), the `latest` tag moved to the commit, and each game's UF2 + JSON and level packs (`mddoom-level-packs.zip`, `mdhexen-level-packs.zip`, `mdheretic-level-packs.zip`, `mdstrife-level-packs.zip`) replaced on the `latest` GitHub Release. Any secret missing, or any game failing to build, stops it before anything is published. It can also be run by hand, from `main` only.
- **`make packs` (`tools/build_data.sh`) builds the SD card data**: the level packs and the music, zipped under `doom/` as `dist/doom/mddoom-level-packs.zip`. It fetches its inputs into `build/data`, pinned: the shareware `DOOM1.WAD` from `ataritt-doom`'s `latest` release, by its SHA-256, and rp2040-doom at a commit for `whd_gen` (a pointer, not a submodule: `rp/build.sh` initialises every submodule on every firmware build). The budget is `PACK_FLASH`'s length in `memmap_rp.ld`, and `levelpack.py` exits non-zero if a pack is over it or `whd_gen` fails. The packs are byte-identical between runs and between x86-64 and Arm Linux, but not between Linux and macOS (libstdc++ and libc++ break ties differently; the sizes agree to a few bytes, and in Hatari every map loads with the same zone left and the same picture); a release built by CI is therefore not byte-for-byte the one built by hand on a Mac before it. Run it after building the game, which empties its folder. `DOOM1_WAD=path` uses a WAD you have, if it is that one. With `GAME=hexen` it makes `dist/hexen/mdhexen-level-packs.zip`, under `hexen/`, from the Hexen demo's `HEXEN.WAD` (`HEXEN_WAD=path`), out of id's `hexndemo.zip` from the first idgames mirror that has it.
- `.github/workflows/pr.yml` builds pull requests to `main`, all four games' firmware and data, and publishes nothing.
- Both skip a change that touches nothing but documentation (`**.md`) or the EmuMD build (`emu/**`, which includes the submodule, `mdfw.ini`, `hexen.ini`, `heretic.ini` and `strife.ini`); the two `paths-ignore` lists must match. Run the release by hand to publish one of those anyway. The `Makefile` is not on the list, as the release builds with it, which is why `make emu` lives in `emu/emu.mk`.
- `make tag` tags HEAD with the contents of `version-doom.txt` and pushes the tag.

### Tests
There is no test suite for the firmware. "Verification" is: build succeeds, UF2 boots on hardware, the game plays — plus the serial debug console (`make uart`), where debug builds print a line every 64 frames with the c2p time, the longest frame, the audio interrupt's counters and the per-phase maxima (`md_prof.c`); that line is what every hardware bug so far was diagnosed from, so ask for it. The fused LUT + c2p in `doom_video.c` was checked on the host against a bit-level reference (a random 256-colour frame through a random LUT, compared word for word with a naive planar encoder); repeat that if you touch `doom_c2p_chunks` or `doom_c2p_block`. The 256-colour conversion (`fb_c2p8_rows`, extracted from `fb.c` as it is) was checked on the host word for word against a per-bit planar reference on 20 random frames, and the Falcon palette word for every RGB triple through a C copy of `latch_pal8`'s expansion against `$FF9800`'s format. The mono path (`mono_rows`, `mono_block*`, `wipe_compose_mono`) was checked the same way: every output bit of a random frame through a random PLAYPAL for all five dither modes, and every step of a whole melt, against a per-pixel 640×400 reference that simulates the m68k's chunk reversal and the cart bus's word order. Before any of that, the EmuMD build (next section) plays the game in Hatari on the host. Palette work is measured offline: with `MDDOOM_FRAMEDUMP=DIR` the EmuMD build writes Doom's frames as PLAYPAL indices (`emu/framedump.c`), and `tools/bandpal.py` scores palette schemes on them against the original with an S-CIELAB Delta E (its copy of the old reducer matched a Hatari screenshot pixel for pixel); `tools/palsel.py` does the same for the adaptive selector and the pair matching as they were up to v1.1.17 (k-means, pairs by redmean); for what replaced them, build `doom_video.c` itself for the host with the fb, audio and palette calls stubbed, and feed it the dumped frames in order, as it learns from one to the next. The melt is checked there too, every pixel of every step against a per-pixel reference, and so are the pens the old picture uses, which must not change. The music was checked there by recording a scripted run (`mdfw run --record`): the title's song sounds for its score's 6.86 s and stops, and its level in the 8-bit mix (peaks ~35-58, RMS ~6-12 for E1M1 at the default music volume) leaves the effects room above it. The YM square-wave music before it was lined up the same way, against an offline rendering of its STM file, for tempo and pitch.

### EmuMD: the game in Hatari, on the host
[EmuMD](https://github.com/neilrackett/emumd) (the `emu/emumd` submodule; its skill is `emu/emumd/skills/emumd/SKILL.md`) builds the firmware's C and C++ for the host as `build/md-doom.mdfw` and runs it in a patched Hatari, with the real m68k cartridge (`target_firmware.h`, so whatever the last hardware build made) on the cartridge port and `emu/sd` as the microSD card. `make emu` runs it in a window (EmuTOS, which `mdfw hatari` downloads, unless `TOS=` names another image; `MONO=1` for a mono monitor; `RECORD=FILE.avi` records it). `make emu-tt` does the same on Hatari's TT with a colour monitor (no `MONO=`: Hatari's TT mono monitor is TT high, 1280×960, which main.s lets through and nothing draws), with EmuTOS 1.4's 512k image (`emu/emu.mk` downloads it into EmuMD's cache the first time: the 256k one cannot run a TT, and Hatari quietly runs an STE instead). For a check without one:

```bash
emu/emumd/tools/mdfw run --headless --frames 700 --no-user-config --tos TOS.IMG \
    --screenshot build/title.png --log build/run.log -V --timeout 120
```

`-V` shows `DPRINTF`, the 64-frame line included; the level packs go in `emu/sd/doom`. Hatari's `-- --cmd-fifo FILE` takes `hatari-event keypress 28` (ST scancodes) to drive the menus from a script, and `-- --monitor mono` gives it an SM124, which is how the high-res path was first run. Use `-- --fast-forward off` when a script's key presses are timed in seconds: headless runs are fast-forwarded otherwise. `mdfw run --record FILE.avi` records picture and sound, headless too, every frame at the ST's own rate (50 Hz, or 71 in mono), and a timed run finishes the file properly; with a fifo-driven script that is a way to hear the sound mixer's output on the host.

How it is put together (`mdfw.ini`, `emu/`):
- The game never returns to a main loop, so `emu/mdfw_app.c` runs main.c's configuration and `emul_start()` as EmuMD's `main`, on a thread of its own alongside Hatari. Sleeping there waits for emulated time; the audio refill timer fires on Hatari's thread, in step with the ST. It also stands in for the Booster's first run (this app as `BOOT_FEATURE`, a lookup entry for sector 0), since the emulated flash starts empty (`-O flash=FILE` keeps it between runs).
- Left out and replaced in `emu/`: `main.c`, `romemul`, `commemul` (EmuMD's, plus `commemul_scan_last` on `mdfw_rom3_peek`: EmuMD's own `commemul_scan` only says whether there was a read, and the YM bank is in its low byte), `sdcard`, `hw_config`, `select`, `reset.c` (a `reset_device` that EmuMD can stop), and `fb_chunked.c` — its jobs and arguments are 64-bit pointers on the host and cannot go through the 32-bit FIFO, so they wait in a slot with the FIFO as the doorbell; parking is a no-op, and `fb_c2p_half` is C.
- `emu/shim/` replaces `constants.h` (memmap_rp.ld's regions at the same offsets in EmuMD's flash, `ROM_IN_RAM` as the ROM4 window), `memfunc.h`, `debug.h` and `romemul.h`, and makes `__cart_app_free` an ordinary variable. **The headers in `rp/src/include` include their neighbours in quotes, which finds the neighbour in the same folder before any stand-in**, so `emu/shim/mddoom_emu.h` is force-included first (`cflags`) to set the stand-ins' include guards; a new stand-in for a header in that folder has to go in there too.
- The engine takes rp2040-doom's host paths (`PICO_BUILD=1`, `PICO_ON_DEVICE=0`): ordinary pointers rather than short ones, no interpolator or divider hardware, and the renderer draws everything on core 0 while core 1 only signals. EmuMD compiles with `-fshort-enums`, the RP2040's enum sizes, which the settings library's flash layout depends on.
- Firmware changes for it, all no-ops on the RP2040: pointer arithmetic in `uintptr_t` rather than 32-bit casts (`fb.c`, `pack.c`, `gconfig.c`, `aconfig.c`), `__scratch_x` for the sfx mix buffer, upstream's host `tiny.whd.h` branch dropped from `w_file_memory.c`, the save-slot stubs in `md_main.c` guarded as `p_saveg.h` guards their declarations, and two `EMUMD` guards: the `.cart_app_free` linker check in `emul.c` and a 255 KB zone of its own in `i_system.c` (a tiny zone's block sizes are 16 bits of 4-byte units, and the host's pointers are twice the size, so the RP2040's figures mean nothing there).
- What it cannot tell you: anything about time (the host is far faster, and the frame and c2p figures are in emulated time), tearing, memory (the zone is not the RP2040's), or races between the cores. (A reboot, after Quit or an ST reset, starts from fresh RAM as on the RP2040: EmuMD puts the `.mdfw`'s variables back as they were before the first power-on, keeping flash and the watchdog scratch. Before it did, Doom's palette stayed grey after a Quit and a relaunch.)

## Architecture

The firmware is a **two-target build**: m68k assembly that runs on the Atari ST is compiled into a ROM image, embedded as a C array inside the RP2040 firmware, and served back to the Atari over the cartridge bus that the RP2040 emulates via PIO + DMA.

### Framebuffer pipeline (the headline feature)

End-to-end, every visible pixel on the ST goes through this path each VBL:

1. **RP draws into a chunked off-screen buffer** at RP `0x20000000+` (`fb_chunked_buffer`, 320×200 bytes = 64 KB, one byte per pixel). For the framework's own path the palette index is in the low nibble; **for MD/DOOM the byte is a full PLAYPAL index** and the buffer doubles as the engine's video buffer (see "Video" below). `fb_font.c` writes text.
2. **RP publishes via chunky-to-planar conversion, straight into the cart FB.** Both paths first block until the m68k is between its blit ack and its next VBL (`fb_wait_blit_ack`: a cart-bus read at `$FB8400` after each blit opens the window, the display report at `$FB9000`, the first read of every VBL, closes it) and then write the cart FB at `$FA8300` (RP `0x20030000 + 0x8300`) inside the m68k's ~3 ms post-blit slack, ending with `fb_frame_done` (the frame counter bump). There is **no planar scratch buffer** — md-lynx's 32 KB went to the game — so the write is in place and must never spill past the next VBL or the m68k blits a torn frame. The framework path (`fb_publish` → `fb_chunky_to_planar`) transposes the low nibbles with the Thumb worker `fb_c2p_half` (for each 4-pixel uint32 group, plane K's 4-bit nibble = `((q >> K) & 0x01010101) * 0x80402010 >> 28`), one 96-pixel MOVEM chunk at a time; MD/DOOM's path (`doom_video_publish`) does the same transpose in C but maps each byte through the 16-colour dither LUT on the way in. Either way chunk k of the image lands at cart chunk (665-k) — the 48-byte m68k MOVEM chunks **pre-reversed** so the predec store in step 3 lands each at its natural position (see "Framebuffer chunk layout for the m68k MOVEM blit" in `cart_shared.h`; `fb_cart_offset()` is the mapping) — and the work is split between **Core 0 (chunks 0–332) and Core 1 (333–665)**, synced via the inter-core FIFO. ~1 ms per frame.
3. **m68k blits cart FB → ST screen page** inside `userfw.s`'s VBL loop via the `FBDRV_INLINE` macro — a fully unrolled `movem.l (a6)+, d0-d7/a1-a4` load + `movem.l d0-d7/a1-a4, -(a5)` predec store (**12 longwords / 48 bytes per iter, 666 iterations** for the full 200-line low-res FB, plus a `d16(a5)` MOVEM tail copying the last 32 bytes). A0 and A7 are intentionally omitted from the MOVEM list: A0 is the dedicated YM sample cursor, and A7 keeps the supervisor SP valid so IRQs can fire safely during the macro. Pure 68000 CPU, no STE blitter, no `_MCH` cookie dispatch — same code runs on plain ST / STE / MegaSTE / TT / Falcon.
4. **m68k flips video base** to the page it just wrote. `userfw.s` toggles between `$70000` and `$78000` every frame (`UFW_SCREEN_PAGE` XOR `UFW_SCREEN_XOR`), so the display always reads from a stable page while the next blit fills the other.
5. **PALETTE_IDX0 (`$FFFF8240`) doubles as a timing tape-measure** when `FBDRV_DEBUG_MARKS` is 1 — `userfw.s` writes it at three points so the ST border shows the blit cost as colored bands. (In mono, where bit 0 of that register is the screen's polarity, the marks invert the picture instead.)

**ST high res (a mono monitor, `UFW_MONO`).** `main.s` leaves high res alone (medium is still switched to low), and userfw reads the shifter's resolution at boot. The cart FB is still 32,000 bytes in the same chunk-reversed layout — a 640×400 one-bit screen is 80-byte rows, 400 of them, the same size — and the copy is the same macro. What changes is time: mono VBLs are 71.47 Hz, 14 ms apart, and the whole copy takes ~17.6 ms. So **a mono frame is two VBLs**. `FBDRV_INLINE` takes a chunk count, the copy is written as two parts (`FBDRV_ITERS_A`, `FBDRV_ITERS_B`, then `FBDRV_TAIL`), and in colour the second simply follows the first. In mono the first VBL copies part 1, sets `UFW_HALF`, skips the flip and reads `$FB8401` (`VBLSYNC_HALF_ADDR`) instead of the frame ack; the next VBL copies the rest, flips and reads `$FB8400` as usual. Nothing is saved between the halves: `UFW_SCREEN_PAGE` does not change until the frame is done, and part 2's source and destination follow from it. Everything else in the loop — the reports, the audio copy, the command poll — still runs every VBL. The RP counts only `$FB8400` itself as a frame ack (`fb.c`), because after the half ack half the cart FB is still to be read; the audio refill takes the whole `$84xx` window and so still refills every VBL. Colour 0 is set to `$777` once at boot (white paper, so a set bit is black ink) and the palette copy is skipped: only that bit means anything to a mono monitor. Cost per mono VBL: ~8.8 ms of copy plus the usual ~0.6 ms, against 14 ms, so the RP's write window after the frame ack is ~4.5 ms (~3.5 ms on the YM path, whose sample clock fires during the copy).

**Without DMA sound a colour frame is two VBLs as well** (`UFW_TWO_VBL`, set at boot for mono, no DMA sound or an Xpad provider; the copy tests it rather than `UFW_MONO`). The copy (~17.6 ms) and the YM sample interrupt (~112 fires a VBL, ~2 ms) all but fill a 20 ms VBL on their own, so the palette latches and the status-bar split pushed the loop past the next VBL: in Hatari v1.0.17 overran every VBL on a plain ST, which showed the view in the status bar's colours every other VBL and played every 20 ms of sound effects twice. Copied in halves, each VBL has ~9 ms spare and the RP's write window is about as long, for a frame rate capped at 25 (an STE gets 25 too whenever a frame takes longer than a VBL to render, as the window wait holds it for the next; in Hatari, where the RP's time is free, the STE showed ~34 new pictures a second in play and the plain ST ~23). The view's palette is written at the top of both VBLs, since the split leaves the status bar's in the registers: the first VBL of a frame applies the latch and keeps a copy in `UFW_PAL_SHOW` (page B's tail, `$7FF00`), and the second applies that copy and latches nothing; Timer-B is armed for the split on both. The m68k reports the mode every VBL through `VIDEO_WINDOW_BASE + UFW_MONO` (`$FB9000`/`$FB9001`), ahead of the sound reports and the heartbeat, so `fb_st_mono()` is settled by the time `fb_wait_st_reloc` returns.

The number of lines copied by `FBDRV_INLINE` is parameterized by `FB_COPY_LINES` (default 200). Leaving rows untouched lets an app keep a static status bar in the destination ST page that the FB blit never overwrites. Adjust the tail MOVEM register list manually when changing it (the comments in `userfw.s` list the working values).

### IKBD pipeline (keyboard + joystick input, ESC exit)

`userfw.s` owns the Atari ST IKBD ACIA at `$FFFFFC00`/`02` end-to-end,
replacing TOS's handlers so the m68k VBL blit runs interrupt-free apart from
the two IRQs the app actually needs:

1. **m68k boot stubs 4 IRQ vectors** — HBL (`$68`), Timer-A (`$134`), Timer-C (`$114`) and Timer-D (`$110`) all point at a 1-instruction `userfw_dummy_irq` (just `rte`). Timers C and D are disabled+masked at IERB so they never fire (Timer-C and TOS's serial interrupts stay on for an Xpad provider, see "Xpad" below); HBL is masked by SR=$2300. **The MFP timers are assigned the same way on every machine, highest priority first** (the list above `YM_TIMER_COUNT` in `userfw.s`): Timer-A (`$134`) is audio — `userfw_snd_irq` in event-count mode, one event per DMA frame end, on a DMA-sound machine (the STE wires the DMA sound's frame end to Timer-A's input, so it can be nothing else), or `userfw_ym_irq`, the YM sample clock in delay mode, without; Timer-B (`$120`) is the status bar's palette split (`userfw_hud_irq`, event-count mode on display enable, the only timer that can count lines; armed per frame, see "Video"); the ACIA comes after both. Priority only orders interrupts pending together — all MFP handlers run at IPL 6 and never nest — and audio goes first because a late sample is heard and its handlers are a few dozen cycles, while the split absorbs a late start (it waits on the video counter anyway) and an IKBD byte has 1.28 ms. The YM sample clock was Timer-B until the split needed it.
2. **The ACIA vector (`$118`) gets a real handler**, `userfw_acia_irq`, enabled at IERB/IMRB bit 6. It reads each IKBD byte the instant it arrives and forwards it to the RP with a cart-bus read at `IKBD_WINDOW_BASE + byte` (`$FB8200..$FB82FF`). Interrupt-driven rather than polled: the MC6850 has a one-byte receive buffer, and polling drops bytes, which desynchronises the multi-byte joystick packets. The MIDI ACIA shares the same MFP interrupt, so the handler drains it too. MFP is in auto-EOI mode, so the handler needs no in-service acknowledge; it saves only D0/A1, which makes it safe to fire in the middle of `FBDRV_INLINE`.
3. **m68k boot sends the IKBD nothing at all** — and must not: its default state, which TOS leaves alone, already reports relative mouse packets (`$F8`..`$FB` + signed dx, dy) *and* joystick 1 events (`$FE`/`$FF`) alongside the keyboard scancodes. The 6301 treats the two auto-report modes as one setting, so selecting joystick event reporting (`$14`) switches the mouse off, and `$12` — what this used to send, before the demux could frame mouse packets — switches it off outright. Y is at its default `Y=0 at top`, so positive `dy` is towards the user. md-sidepad's `sidepong` example drives two paddles from a mouse and a joystick the same way.
3b. **The m68k heartbeats once per VBL** at `RELOC_WINDOW_BASE + protocol` (`$FB8E00`), from the display loop and therefore only ever from the relocated copy in ST RAM. One read carries three facts: this firmware relocated itself, so the cartridge code area can be reclaimed; the ST is still alive; and which protocol version to expect. `emul_start` blocks on the first one (`fb_wait_st_reloc`, 15 s) straight after `commemul_init` and before anything could write into that area, and logs which branch it took — a boot without the signal (no ST, older image, Shift held for the desktop) simply runs without the reclaim. This is the only point at which the RP can know the ST exists: `fb_wait_blit_ack` times out rather than blocking.
4. **RP captures via commemul** — the 1 KB ROM3 DMA ring (`commemul.{c,pio}`) records every read in `$FB0000`–`$FBFFFF`. The main loop drains it with `fb_pump_rom3()`, whose callback routes each sample to the IKBD demux, the Xpad receiver, the VBL frame-sync detector, the display report and the sound-capability decoder.
5. **RP demux** (`ikbd_pump()`) classifies each raw byte: `$00..$7F` = key press, `$80..$F1` = key release (scancode = `byte & $7F`), `$FD/$FE/$FF` = joystick packet headers whose following state byte(s) are framed into `s_joy_state[]`, `$F8..$FB` = mouse packet headers (bit 1 = left button, bit 0 = right) whose two signed deltas accumulate into the mouse state. Only port 1 is reported by `ikbd_get_joystick()` (bit0 up, 1 down, 2 left, 3 right, 7 fire). `ikbd_get_mouse()` returns the movement since the last call (cleared by the read, clamped to ±512 so a stall cannot come back as one huge jump) and the current buttons. **The ST wires joystick 1's fire to the right mouse button** — one line, indistinguishable — so `ikbd_get_joystick()` sets bit 7 for the right button too. Apps drain key events via `ikbd_pop_key()`; scancode `$00` is suppressed.
6. **ESC** — `ikbd.c` posts `CART_CMD_BOOT_GEM` to the sentinel slot on an ESC press+release within 200 ms unless the app calls `ikbd_set_esc_auto_exit(false)`. The test card leaves it on (ESC = back to GEM); the game will turn it off (ESC = Doom's menu) and exit through `ikbd_request_boot_gem()` from a menu item. `ikbd_clear_command()` at the top of the main loop re-arms the slot to `CMD_NOP` so the exit is a one-shot and does not re-trigger after an ST reset.

### Audio pipeline (STE DMA sound, YM2149 fallback)

The back-end is chosen at **runtime** from what the machine actually has, and
both paths are compiled in. The RP produces whichever sample format the m68k
asks for; the fill callback keys off `audio_get_mode()`.

1. **Detection.** At boot `userfw.s` walks the cookie jar (`_p_cookies` at `$5A0`) for `_SND` and tests bit 1 (DMA / PCM sound), storing the result in `UFW_HAS_DMA`. Building with `FORCE_NO_DMA=1` forces the fallback so the YM path can be exercised on an STE.
2. **Reporting.** Every VBL the m68k does one cart-bus read at `SNDCAP_WINDOW_BASE + has_dma` (`$FB8600`), plus 2 on a TT (`UFW_TT`, see "TT speaker" under Input). `audio_consume_rom3_sample()` decodes it and calls `audio_set_mode(AUDIO_MODE_DMA | AUDIO_MODE_YM)`. Before the first report the mode is `AUDIO_MODE_SILENT`.
3. **STE DMA path (preferred).** Mono, 8-bit **signed** PCM at 25,033 Hz = ~500 bytes per PAL VBL. The DMA runs in loop mode over a double buffer parked in the unused tails of the two ST screen pages (`$77D00` / `$7FD00`). Each VBL the m68k reads which buffer the DMA is playing and copies the fresh bytes from the cart audio buffer into the *other* one. **The loop's START/END registers are re-pointed from `userfw_snd_irq`**, an MFP Timer-A event-count interrupt that fires at the DMA's own frame end: the chip has just latched START/END and switched buffers, and the handler points them at the buffer it left, a full frame before the next latch. They must not be written from the VBL loop: the chip latches them whenever it reaches END, the six byte writes are not atomic, and a latch landing between the START and END writes plays from one buffer's start to the other's end, i.e. 32 KB of screen memory as ~1.3 s of noise, which happened every few minutes as the chip's phase drifted through the window. **A Falcon only puts its sound frames on Timer-A's input if bit 2 of `$FF8900` says so** (`SND_INT_CTRL`), and TOS 4.04 leaves it clear: until v1.0.3 the handler never ran there, the chip looped on buffer A and the length steered itself to the cap. userfw sets the bit when `_SND` has bit 2 (the Falcon's codec) and puts TOS's byte back on exit. The edge comes at the start of a frame on a Falcon and the end on an STE or TT, which in loop mode is the same moment.
4. **YM2149 fallback.** MFP Timer-A in /4 delay mode with TADR=110 (`YM_TIMER_COUNT`) → 5,585.45 Hz, ~112 fires per PAL VBL = **224 bytes per VBL** of (vA, vB) volume pairs (~78 fires at 71 Hz in mono, so 158 bytes: `audio.c` reads the display report too). Pairing two channels through the 1988 Ghostbusters demo's 64-entry LUT extracts ~6 effective bits from the YM's logarithmic volume curve where one channel would give 4. A0 is the dedicated read cursor of `userfw_ym_irq`, which reads the cart buffer in place. **The samples alternate between two banks**, `$FA4100` and `$FA4300` (`YM_BANK_BYTES` / `CART_AUDIO_YM_BANK_BYTES`, 512): every vsync `userfw_vbl` points A0 at the start of the other one (`UFW_YM_BANK`), and both acks carry the bank playing (`+2` for bank 1: `$FB8400`/`$FB8402`, half acks `$FB8401`/`$FB8403`), so the RP refills the idle bank. With one buffer the refill, which lands part-way through a VBL, overwrote the samples still to be played in it with the next VBL's (the last ~14 of 112 pairs out of order at 50 Hz, ~26 of 79 in mono, about half with two-VBL frames). Checked in Hatari by tracing the YM's register writes (`-- --trace psg_write,video_vbl --trace-file FILE`) against a host-build log of every refill: each VBL with sound played one refill whole, from its start, in order, on a plain ST in colour and in mono.
5. **RP side.** The fill callback is asked for exactly the current mode's byte count and writes into the 1 KB cart buffer at `CART_AUDIO_BUFFER_OFFSET` (`$FA4100`). **MD/DOOM drives it from a 1 ms timer interrupt on Core 1** (`audio_start_vbl_timer(1)`, an alarm pool created on Core 1 so its IRQ is bound there): the handler peeks at the ROM3 ring (`commemul_scan_last`, non-consuming, which returns the low byte of the last read it saw in the window) for the m68k's end-of-blit ack at `$FB8400` and fills right after it (on the YM path, the bank the ack says is not playing), i.e. just after the m68k has copied the previous buffer and before it will copy the next. That keeps the refill on every VBL however long a frame takes, and it can never tear under the m68k's copy. The engine's sfx module (`i_mdsound.c`) is the callback; a spinlock (`PICO_SPINLOCK_ID_OS1`) guards the channel state between the game on Core 0 and the mixer's interrupt. **The interrupt must not run on Core 0**: measured on hardware, the same 1 ms timer on Core 0 (`audio_start_vbl_timer(0)`) makes the renderer's pure-compute phases stall for 100–200 ms every second or two, although the handler itself costs under 1 ms per VBL and fires at the expected rate; the mechanism was not identified. In debug builds keypad `-` cycles off / Core 0 / Core 1 at run time for A/B tests. Core 1's park job (`fb_core1_park`) masks interrupts while parked so the refill cannot execute flash code while a pack is being programmed.
6. **Music.** Doom's songs are synthesised on the RP2040 and mixed into the sound effects' stream, so the ST plays both from the one buffer: through the DMA on an STE, and through the YM volume pairs of a plain ST (there was a keypad `)` to turn it off until v1.0.27; every machine now gets the same). The synthesis is DMX's OPL2 driver as upstream ported it (`i_oplmusic.c`, Chocolate Doom's): GENMIDI instruments on nine two-operator voices, Doom 1.9's voice stealing, volume curve and pitch table, carried over to `md/i_mdopl.c`, which is driven straight from MUS events, as DMX was (a channel is a MUS channel, 15 is percussion). The chip is rp2040-doom's emu8950 (`doom/opl/`, with its Cortex-M0+ slot loops; **EmuMD runs the C version of those loops, not the assembly**, so Hatari cannot catch a fault in `slot_render_pico.S`: upstream's loaded an additive voice's modulator sample unsigned, which its 16-bit stereo output hid and the 32-bit mono mix turned into a full-scale square wave on every tom, heard only on hardware. It was found by running the ARM build under Unicorn, interpolators modelled, against the host build), rendering at its own 49,716 Hz in runs of up to `OPL_MD_RUN` (128) samples into a buffer in scratch X; `I_MD_MusicMix` averages them down to the output rate (25,033 or 5,585 Hz) and adds them to the effects' 16-bit mix before it is clipped to 8 bits, at about the level upstream sends its DAC (`MUSIC_SHIFT`). It runs in the audio interrupt on Core 1, after the effects and outside their lock, steps the score at MUS's 140 ticks a second by counting chip samples (so the tempo holds at any VBL rate), and saves and restores both interpolators around the chip, as the renderer on Core 1 uses them too. With DMA sound the refill waits 3 ms after the ack (`AUDIO_DMA_FILL_DELAY_TICKS` in `audio.c`), clear of Core 1's half of the c2p, which starts at the same ack. The songs are not in the packs, which have no room (E1M2's has 2 KB, against 37 KB for its song): `tools/levelpack.py` writes the WAD's MUS lumps as `D_E1M1.MUS` etc. and its GENMIDI lump as `GENMIDI.OP2` into the pack folder, and the game streams the score from there, a block of 512 B at a time into a 1 KB ring in the first, otherwise unused, KB of the USB controller's RAM. At a song's start the game core reads the instruments its MUS header lists out of `GENMIDI.OP2` into a 24-entry table (the shareware songs use 21 at most), so the 6 KB bank costs no flash. A song loops by reopening its file (cheaper in flash than `f_lseek`). **The SD card is only read from `I_MD_MusicPump`**, at the end of `I_MD_PresentFrame` and between melt steps, Core 0 in the clear: the engine's own music `Poll` is called from the renderer mid-frame, and `PlaySong` can be too (the IDMUS cheat comes in through the input poll), so it only records the song for the pump to open. Everything the interrupt does to the chip comes to it as a request under the sfx mixer's spinlock (start, stop, volume, pause); a song stopped while the interrupt is mid-score is caught by a generation count on the ring. The music volume caps the channels' volumes, as in DMX. A song that is not on the card is not played (one `DPRINTF`), and if the level's own song or the instruments are missing where music would play, the loading screen says "Download latest level pack / to add music" under the bar (`I_MD_MusicFileMissing`, from `program_pack`). The YM register player this replaced (STM files, `CART_YM_PACKET_OFFSET`, `UFW_YM_MUSIC`) is still in `userfw.s` but no longer fed. Costs: ~13 KB of flash (debug build: 1.5 KB left), ~4 KB of static RAM and the chip's 2 KB from the zone; the CPU time in the interrupt is not yet measured on hardware (the 64-frame line's `fill max`).

**The STE buffer length is measured, not assumed.** The sound DMA and the video run off different oscillators, so the samples the chip eats per frame is about 501.5 and machine-dependent (about 350 at mono's 71 Hz, ~417 at the 60 Hz of a TT's or Falcon's VGA monitor; `STE_SND_LEN_MIN` is 320 to cover them all). The starting point is measured at boot too (`snd_measure`: 4 KB of silence played once, the frame counter read four VBLs apart, after two to line up: from the desktop the first may be one already pending, which gave a length near 420 on an STE): a fixed guess of 500 never converged at 60 Hz, as the steer takes a drift of more than 64 for a buffer handover and ignores it, so Hatari's TT sat at `len 500` for good. `userfw.s` steers the length ±1 byte every fourth frame from the drift of the DMA's frame counter and sends it to the RP each VBL through `SNDLEN_WINDOW_BASE` (`$FB8C00`), biased by `STE_SND_LEN_MIN`; `audio_set_fill_bytes()` applies it. **This is why the mixer must produce however many samples it is asked for**, which `doom_sound_fill` does by resampling every channel onto the requested count. `AUDIO_SNDLEN_BIAS` in `audio.c` must match `STE_SND_LEN_MIN` in `userfw.s`; `YM_TIMER_COUNT` must stay in step with `AUDIO_FILL_BYTES_YM` and `AUDIO_FILL_BYTES_YM_MONO`. In mono the length is only steered on the VBL that ends a frame: the two halves reach the sampling point a couple of hundred cycles apart, and comparing across them would bias every measurement the same way, so the chip's phase would walk round the VBL and replay a buffer each time it lapped.

### Atari ST side (`target/atarist/`)
- `src/main.s` — m68k cartridge header + boot dispatcher. Lives at `$FA0000` (ROM4 cartridge region). One header entry carries both jobs: `CA_INIT` (bit 27) autostarts at boot, and `CA_RUN` is what the desktop calls when the cartridge's `MDDOOM.TOS` icon is double-clicked — TOS shows the cartridge as a lower-case `c` drive and lists every `CA_NEXT` chain entry by name, so a launchable file needs no filesystem emulation and no RP-side code. **`CA_RUN` must never be 0**: the desktop calls it for whatever the user clicks, and 0 is a jsr to address 0. All of main.s, messages included, has to end before userfw at `$FA0800`, and has about 65 bytes left; vlink stops if it does not. `pre_auto` runs in supervisor mode, copies `start_rom_code` below ST screen memory and jumps there; that copy checks resolution (low and high run as they are; anything else is switched to low with `Setscreen`, including a TT's or a Falcon's own modes, which a TT or Falcon can start in from its NVRAM. `get_rez_checked` asks a Falcon `VsetMode`, since TOS 4's `Getrez` reports a native 640x480 mode as 2. TT high, `Getrez` 6, is left alone: its mono monitor cannot show low res), prints a banner (`print_banner`, laid out as MD/SideBlaster's: the name in a reversed bar across a cleared screen, then the licence and the site), checks `phystop` for the 512 KB the screen pages assume, and skips to GEM if either Shift key is held — the desktop route, which is what lets an AUTO-folder Xpad provider install itself before MD/DOOM takes the machine. Then it **relocates userfw into ST RAM and jumps there** rather than running it in place from the cartridge: the image carries its own header (a `bra.w` to the entry at +0, `'MDOM'` at +4, its length at +8), main.s checks the magic at both ends of the copy and refuses a bad one, and the destination is `UFW_RAM_DEST` = `$6C000`, a 16 KB window immediately below screen page A that userfw already owns and GEMDOS has nothing in at `CA_INIT` time (8 KB at `$6E000` until the 256-colour path outgrew it in v1.0.5). A `fail` directive in userfw.s breaks the build if the image outgrows the window, which would otherwise overrun the screen silently (verified by building with the window shrunk). This costs nothing in userfw.s, which is linked at `$000800` and has always been position-independent, and it is what allows the cartridge's 16 KB code area to become ordinary SRAM. **`cart_run` (the desktop route) takes that memory only if it is the program's own.** TOS runs a cartridge program as a process — `(sp)` is a return address of 0, `4(sp)` the basepage GEMDOS made, whose TPA is the largest free block — so `cart_run` checks that the basepage is real (its `p_lowtpa` is its own address) and that `$6C000..$80000` lies in that TPA, or in the screen memory above its end (a 512 KB machine's `$78000`, which is never in the free pool). Otherwise — a resident program, a ramdisk, a driver's buffers in the way — it says so, waits for a key and ends with `Pterm0`, as all its error paths now do: a plain `rts` returns to that address 0, which was the two bombs. Checked in Hatari on TOS 1.02, 1.04, 1.62 and 2.06 at 512 KB to 4 MB, and refusing with a 448 KB TSR resident.
- **Atari RAM**: userfw runs from `$6C000` and owns `$6C000..$80000` (its relocated code, then the two screen pages and their tails), and on a TT or Falcon in 256 colours two pages above it from `$80000` (see "TT and Falcon: 256 colours" under Video); `main.s` hands it the top of the free ST RAM in D7 to decide that. **It runs on a stack of its own**, `UFW_STACK_TOP` = `$70000`, the top of the code window above the image (`UFW_STACK_SIZE`, 2 KB, is enforced by the same `fail`), and puts the caller's back only for the return to GEM. From the desktop the stack it is entered on is the top of the program's TPA, which on a 512 KB machine is `$77FF8`, in the middle of userfw's state: in Hatari the interrupt frames pushed there overwrote `UFW_SCREEN_PAGE` (`$72980`), and the copy went 32 KB to the wrong place. Its 32-byte vector/MFP save area is `UFW_SAVE` = `$77FA0`; it used to hang off `physbase - 32`, which is the top of the GEMDOS pool on a 1 MB machine and therefore unsafe once the game can be launched from the desktop. Beyond that the cartridge code uses none of the ST's RAM (no `.bss`, no heap). Data lives in registers or the shared region. Adding naive BSS to `userfw.s` will silently corrupt system variables — keep state in `APP_FREE` / `SHARED_VARIABLES`, the cart code itself (which is **read-only** from m68k — writes bus-error), or registers.
- **68030 caches.** At boot userfw reads `_CPU` and, on a 68020 or 68030 (a TT, a Falcon), turns the data cache off and keeps the instruction cache on (CACR `$0809`); on a 68040/060 both go off after a `cpusha`. A cartridge read the cache answered would never reach the RP, and a stale one would show an old picture: TOS 3.06's PMMU marks `$F00000..$FFFFFF` cache-inhibited on a TT, but nothing promises that of every TOS. TOS's CACR is put back on exit. Taken from md-xt (MD/SuperCharger), which does the same.
- **Xpad** (`XPAD_ENABLE`, on by default). A provider is an AUTO-folder program, so it only exists on the desktop route (`cart_run`); at `CA_INIT` bit 27 the cookie walk finds none, and then nothing below runs. The provider this is tested with is COMpad (`pico-compad`), and what it needs is what MD/MegaDrive worked out: **two of TOS's interrupts stay on for it**, with the enables TOS had (`.no_provider` in `userfw.s`).
  - **The MFP's serial interrupts** (`MFP_SERIAL_A`, `MFP_SERIAL_B`). COMpad reads its adapter through TOS's AUX input buffer, which only TOS's receive interrupt fills. With Timer-C alone the pad is found and then stays for ever as it was at launch, which is what every version before v1.1.7 did. The receiver is emptied (`MFP_RSR`, `MFP_UDR`) once they are back on: a byte that arrived while they were off raises no second interrupt, and on some launches it blocked every byte after it.
  - **Timer-C**, whose TOS handler calls `etv_timer` ($400) at 50 Hz, where the provider hooks in. The vector cannot be called by hand, as a hook may end in TOS's own handler, which rte's off Timer-C's frame. `userfw_timer_c` drops to IPL 5 before going on to TOS's handler, so that the audio, the palette split and the ACIA are not held off by it.
  - **A0 is not safe with a provider about**: a YM sample can fire inside TOS's handler or the provider's, where A0 is theirs. So with one the sample clock is `userfw_ym_irq_xpad`, which keeps its cursor in memory (`UFW_YM_CURSOR`), and `userfw_vbl` leaves A0 alone. Without that, a plain ST's pad froze after one report.
  - **A frame is two VBLs** (`UFW_TWO_VBL`): the provider's interrupts take ~1 ms a VBL, and on an STE one VBL in seven overran and showed the view in the status bar's colours. In 256 colours the copy budget is measured with them running, so nothing changes there.
  - **TOS's key click and repeat are off** (`_conterm`, put back on exit), as TOS's Timer-C handler does both, and a key held at launch would click for good: its release never reaches TOS.
  - The provider runs on userfw's stack, hence its 2 KB; COMpad used 273 B of it.
  - **The report** is five reads a VBL: left X, left Y and right X (`XPAD_AXIS_WINDOW_BASE`, `$FB9600`, `$200` apart, zero from a pad without `XPAD_PAD_ANALOG`), then the buttons' high and low bytes (`$FB88xx`, `$FB8Axx`); the RP commits all five on the last. The Guide button's bit (14) is not passed on: it says whether the pad has sticks (`XPAD_STICKS_BIT`, `XPADIN_STICKS`).
  - **Rumble** goes the other way: the RP puts the two motors' strengths, a length in VBLs and a count in shared slot 6 (`CART_RUMBLE_OFFSET`), and `ufw_rumble` writes them to the provider's request area (`XPAD.req`, if `XPAD_CAP_RUMBLE` is in its caps, which can change with the pad), then zeros when the time is up. The ST times it because a provider holds a strength until told otherwise, and the RP can be busy for seconds loading a level. COMpad sends its adapter a byte a tick, 160 ms for each change, so a shorter pulse is pointless.
  - **Not supported**: providers that hook the VBL autovector at `$70`, which userfw owns. TOS before 1.06 has no cookie jar, so COMpad cannot announce itself there.
  - To try it in Hatari: COMpad's `harness/server.js` writes a pad's serial frames (`--cycle` presses each button in turn) to a fifo, given to Hatari with `--rs232-in`; `COMPAD.PRG` goes in a floppy's AUTO folder with `--timer-d true` as COMpad's own `test/hatari.sh` runs it. Run it at real speed (`--fast-forward off`).
- `src/userfw.s` — **the primary extension point for app-specific m68k code.** `src/userfw.ld` places `main.s` at offset `0x0000` (≤ 2 KB) and `userfw.s` at offset `0x0800`. Total cart code ≤ 16 KB; the current build is ~12.0 KB. Runs the FB blit + audio (STE DMA or YM) + interrupt-driven IKBD VBL loop, the optional Xpad consumer (`XPAD_ENABLE`), and exits on the RP's `CMD_BOOT_GEM`.
- Built via `stcmd make release` (m68k assembler in Docker). A 64 KB padded copy of the BOOT.BIN is then converted to `target_firmware.h` for inclusion in the RP build.

### Shared 64 KB cartridge region
The Atari ST sees a 64 KB window at `$FA0000`–`$FAFFFF` (mirrored RP-side at `0x20030000`). This is the **single source of truth** for any cross-target data layout — both sides derive every offset symbolically from constants in `rp/src/include/cart_shared.h` (RP-side) and `target/atarist/src/main.s` (m68k side). **Apps must never hard-code an address inside this region** — always reference the named offset/symbol.

| Offset | Symbol | Size | Purpose |
| --- | --- | --- | --- |
| `$FA0000` | cartridge image | 16 KB | m68k header + main.s (≤ 2 KB) + userfw.s at `$800`. Read-only from m68k, and **only until the m68k has copied userfw into ST RAM** — after that heartbeat the Doom zone extends over it (see "Memory layout"). |
| `$FA4000` | `CMD_MAGIC_SENTINEL_ADDR` | 4 B | RP→m68k command word (`CMD_NOP`, `CMD_RESET`, `CMD_BOOT_GEM`, `CMD_START`). |
| `$FA4004` | (reserved) | 8 B | Former handshake slots; unused. |
| `$FA400C` | `FB_FRAME_COUNTER_ADDR` | 4 B | RP-incremented dirty-frame counter; `userfw.s` only blits when this changes. |
| `$FA4010` | `SHARED_VARIABLES` | 240 B | 60 × 4 B indexed slots. Slot 0 is the skip-autostart word, slot 1 hands the YM to the music without DMA sound (`CART_YM_MUSIC_OFFSET`), slot 2 says the frame has a status-bar palette (`CART_SPLIT_OFFSET`), slot 3 is the 256-colour part sequence and index (`CART_PART_SEQ_OFFSET`/`CART_PART_IDX_OFFSET`; the index also says the new frame for a melt, `CART_PART_TO_N`, or a melt step, `CART_PART_MELT`), slot 4 the 256-colour palette's sequence (`CART_PAL8_SEQ_OFFSET`), slot 5 the TT speaker (`CART_SPEAKER_OFFSET`), slot 6 the gamepad's rumble (`CART_RUMBLE_OFFSET`), slot 7 AUTO START being off (`CART_NO_AUTOSTART_OFFSET`). **Slots 12–19 are the palette below and 20–27 (`$FA4060`, `CART_HUD_PALETTE_OFFSET`) the status bar's — not free.** |
| `$FA4040` | `PALETTE` (`CART_PALETTE_OFFSET`) | 32 B | 16 ST colour words (`0000.0RRR.0GGG.0BBB`, STE low bit in bit 3 of each nibble). The m68k latches them into `UFW_PAL_LATCH` ($77F20) as it starts each copy and applies the latch to `$FFFF8240..$FFFF825E` at the next VBL, with the page; `doom_video.c` writes them via `palette_set()` in the publish window only. |
| `$FA4100` | `AUDIO_BUFFER_ADDR` | 1024 B | Audio buffer, refilled by the RP once per VBL in whichever format the detected back-end wants. Its last 32 bytes (`$FA44E0`, `CART_YM_PACKET_OFFSET`) are the YM music registers. With DMA sound only the first 512 are samples, and in 256 colours the second half (`$FA4300`, `CART_PAL8_OFFSET`) is the palette, which is why userfw skips the YM packet in that mode. |
| `$FA4500` | `APP_FREE_ADDR` | ~15.5 KB | Contiguous arena, ends at FRAMEBUFFER. The ST never reads it, so the `CART_APP_FREE` linker region overlays it and RP-side buffers are parked there (`__cart_app_free`) — see "Memory layout". |
| `$FA8300` | `FRAMEBUFFER_ADDR` | 32000 B | 320×200×4bpp planar framebuffer, chunk-reversed. Read by `FBDRV_INLINE` every VBL. |

### RP2040 side (`rp/src/`)
- `main.c` — only sets voltage then clock, calls `gconfig_init` then `aconfig_init`, and hands off to `emul_start()`. If config init fails it jumps to the **Booster** app. **Don't add features to `main.c`.**
- `emul.c` — the boot sequence: erase + copy firmware to RAM, init IKBD + Xpad receivers, init romemul, init commemul, init fb (launches Core 1), palette, audio + `audio_start_vbl_timer(1)`, mount SD, configure SELECT, then hand over to `doomgame_start()` (`md/md_main.c`), which never returns — the engine's `I_GetEvent` and `I_MD_PresentFrame` do per frame what a framework main loop would. Only with `MDDOOM_TEST_CARD=1` does `emul.c` run its own loop `{ikbd_clear_command(); fb_pump_rom3(); ikbd_pump(); drain keys → doomapp_handle_key(); doomapp_render_frame();}`. The `cart_check()` canary compares the first 16 bytes of the served cart region against the embedded image at each boot stage — the first thing to look at if the ST bombs.
- `fb.c` / `fb.h` — owns the 32 KB planar framebuffer at `$FA8300`, and `fb_init` publishes one black frame. `fb_publish()` = `fb_wait_blit_ack()` + `fb_chunky_to_planar()` + `fb_frame_done()`; the two bracketing calls are public for `doom_video_publish`. `fb_rom3_dispatch` routes ROM3 samples to ikbd / xpadin / audio / VBL-sync.
- `fb_chunked.c` / `fb_chunked.h` — `fb_chunked_buffer` (64 KB, also Doom's video buffer) + the Core 1 job dispatcher (`fb_core1_dispatch` / `fb_core1_wait`, one dispatch per wait, never straddling a publish) + `fb_core1_park` / `fb_core1_unpark` (hold Core 1 in RAM, interrupts masked, while flash is programmed; `fb_core1_park` returns only once Core 1 has acknowledged, and like any dispatch it must be called with no job outstanding -- in the game that means the tics phase or the end of `I_MD_PresentFrame`, never from the input poll, which the renderer runs mid-frame).
- `fb_chunked_asm.S` — the Thumb c2p worker (`fb_c2p_half`) and the chunk-reversed copy (`fb_chunk_reverse_copy48`).
- `fb_font.c` — text into the chunked buffer: `font_print` for the firmware's own screens, and `font_draw`, in any colour and across or up the screen, for the settings box. Neither clips. Note `font_set_color` masks to 4 bits (the framework's 16-colour assumption), so on the Doom path `font_print` can only use PLAYPAL indices 0..15 — the test palette keeps a grey ramp there for that reason.
- `doom_video.c` / `doom_input.c` / `doom_sound.c` / `pack.c` / `doomapp.c` — the app layer; see "MD/DOOM" below.
- `romemul.c` / `romemul.pio` — the cartridge ROM bus emulator (PIO + DMA, no CPU). `commemul.c` / `commemul.pio` — the ROM3 capture ring.
- `gconfig.c` / `aconfig.c` — global vs per-app configuration in dedicated flash sectors, on top of `settings/`. `aconfig.c`'s `FOLDER` (default `/doom`) is where packs live on the SD card. **Do not trim the global-config defaults** — they mirror the Booster app.
- `sdcard.c`, `hw_config.c` — FatFs over SPI. `select.c`, `reset.c` — SELECT button, jump-to-Booster. `xpadin.c` — Xpad report receiver (`$FB8800`/`$FB8A00`); the ABI comes from the `lib/xpad` submodule.
- `ikbd.c` / `ikbd.h` — IKBD ingest + demux, key-event ring, joystick state, ESC handling.

### Memory layout (`rp/src/memmap_rp.ld`)
The RP2040's 2 MB flash is sliced into named regions, and code is responsible for not stomping on them:

| Region | Origin | Length | Purpose |
| --- | --- | --- | --- |
| `FLASH` | `0x10000000` | 372 K | App code (~357 K release / ~370 K debug: debug has ~800 B left; trim its printf chatter before moving the pack boundary) |
| `PACK_FLASH` | `0x1005D000` | 780 K | The current level's asset pack, programmed from SD (see below). MD/Hexen's, MD/Heretic's and MD/Strife's builds move this boundary up by 64 K (`__raven_code`): 436 K of code and 716 K at `0x1006D000`, repeated in `emu/shim/constants.h` |
| `BOOSTER_APP_FLASH` | `0x10120000` | 768 K | Reserved for the Booster app (do not write from this app) |
| `CONFIG_FLASH` | `0x101E0000` | 120 K | 30 sectors of per-app config |
| `GLOBAL_LOOKUP_FLASH` | `0x101FE000` | 4 K | UUID → config-sector lookup |
| `GLOBAL_CONFIG_FLASH` | `0x101FF000` | 4 K | Global config |
| `RAM` | `0x20000000` | 192 K | Normal RAM |
| `ROM_IN_RAM` | `0x20030000` | 64 K | The shared cartridge region the m68k reads |
| `CART_APP_FREE` | `0x20034800` | 15,104 B | Overlay on the unused hole inside `ROM_IN_RAM` |

**The 1152 KB microfirmware slot is the whole of `FLASH` + `PACK_FLASH`** and
it is the reason this port is built around level packs rather than one WHX:
see "Flash budget" under MD/DOOM. Move the boundary between the two regions
if the code ends up a different size, and keep `tools/levelpack.py --budget`
(default = `PACK_FLASH` length) in step.

**RAM is the binding constraint.** With the engine in, the build leaves a
**~45-49 KB heap window** (`__bss_end__` .. `__StackLimit`, 44,884 B in
the v0.3.1 debug build, 48,808 B in release: debug's larger `.data`
is the difference), of which newlib's boot-time allocations (the settings
library and friends) and `ZONE_HEAP_MARGIN` (4 KB, for FatFs while a pack
loads) come off the top: **Doom's zone is 32,768 B on hardware**
(`0x20028000..0x20030000` in the boot log), less than the ~38 KB estimated
from the map; `RENDER_COL_MAX` 2400 has since taken it to about 38 KB
(see below). **The zone is the only thing standing between this build
and the bigger maps**, and `list_buffer` (`RENDER_COL_MAX` × 12 B) is
the only large tunable static left, so the two trade against each other
directly. Modelled level-data cost for all nine maps, from the shareware
WAD's lumps and this build's own struct sizes (probed with the real
build flags): sectors × 36 B, three line bitmaps, blockmap links × 2 B,
the line buffer × 2 B, mobjs × 32 B eight to a pool block, the
sector-special thinkers (fireflicker and glow 20 B, lightflash and
strobe 28 B, door 32 B), every allocation rounded to 4 B plus an 8 B
block header, and things filtered as `P_SpawnMapThing` does for single
player at the hardest skill:

| | E1M1 | E1M2 | E1M3 | E1M4 | E1M5 | E1M6 | E1M7 | E1M8 | E1M9 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| at load, KB | 10.3 | 21.6 | 23.6 | 16.8 | 18.4 | **31.4** | 22.3 | 13.9 | 16.3 |

**The model ranks the maps correctly but reads low.** On hardware, every
map except E1M6 loads and plays; E1M6 panicked with the zone at 31 KB
and again at 36,864 B, where it filled *every byte* ("out of memory:
wanted 36, 0 free"). So its real cost is at least 37 KB against a
modelled 31.4 KB — treat these figures as a ranking, not a budget. The
zone is now ~46 KB, which is what upstream rp2040-doom quotes for its
own busiest levels. The per-level `DPRINTF` is the measurement that
matters: it reports what was left after each load. Everything else the engine
puts there is small: the lumps are memory-mapped from flash
(`USE_ROWAD`, so even the blockmap and reject are pointers), and the
status bar's backing screen is compiled out. Each level's `DPRINTF`
now reports what was left. What already went: the engine renders
single-buffered into `fb_chunked_buffer` (upstream double-buffers
2 × 54 KB), the 32 KB planar scratch is gone (direct c2p), the
renderer's `visplane_bit`, patch decoder buffers and
`column_heads` (13.9 KB) live in `CART_APP_FREE`, the vpatch lists live in
the unused USB DPRAM, the sfx mix buffer (1 KB) in scratch X below Core 1's
2 KB stack. Left to pull if needed: `RENDER_COL_MAX` lower still; the
4 KB dither LUT will *not* fit scratch X (Core 1's 2 KB stack and the
1 KB mix buffer are already there) and the USB DPRAM has only its first
1 KB free, so neither is a home for it. Freeing the settings contexts
after boot does not help either: `free()` does not lower the break, and
the zone starts from `sbrk(0)`.

- **`CART_APP_FREE`** overlays the 15,104-byte hole between `CART_APP_FREE_OFFSET` (`$4500`) and `CART_FRAMEBUFFER_OFFSET` (`$8300`) inside the shared region — ordinary SRAM that neither the ST nor the framebuffer path reads. Buffers tagged `__cart_app_free("name")` live there (the commemul ring and 13.9 KB of renderer scratch; **192 B is free** — the full-screen size grew `visplane_bit` to 8,000 B and pushed the melt's 640 B of column state out into ordinary RAM). It is `NOLOAD`, so only park things first touched after `emul_start()` has called `ERASE_FIRMWARE_IN_RAM()`. `emul_start()` re-checks the window against `cart_shared.h` at boot, and the linker script asserts the section starts on `ORIGIN`.
- If you add a `static` array, check the link: `__bss_end__` .. `__StackLimit` in `rp/build-*/rp.elf.map` is the whole heap window. The boot-time settings library needs ~8.4 KB of it; "the app launches then lands straight back in Booster" is a heap failure, not a crash. `DPRINT_HEAP()` in `debug.h` reports the window at boot.

The build assumes Core 0 owns flash writes (`PICO_FLASH_ASSUME_CORE0_SAFE=1`). **Core 1 is parked in `fb_core1_loop`** (`fb_chunked.c`), a generic job dispatcher; the c2p bottom half rides it, and so does the RAM-resident park job `pack.c` uses to hold Core 1 still while it programs flash. **Core 1 is otherwise free**: the cartridge bus is served by PIO + DMA with no CPU involvement (the original scoping assumption that one core is reserved for the cartridge interface does not hold), so upstream's Core 1 render split is kept via `fb_core1_dispatch`. The one other thing on Core 1 is the audio refill interrupt (see "Audio pipeline"), which is why it must never be moved to Core 0.

Core 0 runs at **400 MHz at `VREG_VOLTAGE_1_30`** (`RP2040_CLOCK_FREQ_KHZ` in `constants.h`); the cart-bus PIO programs keep their proven 225 MHz cycle timing via the `SAMPLE_DIV_FREQ` clock divider, and the QSPI flash divider is raised to /4 (`PICO_FLASH_SPI_CLKDIV=4`) so flash SCK stays at 100 MHz. That is lower XIP bandwidth than upstream rp2040-doom's 135 MHz, and WHX decompression is XIP-heavy — one of the things to measure once the engine runs. If a board fails to boot at 400 MHz (silicon lottery), step down: 360000 @ `VREG_VOLTAGE_1_25`, then 300000 @ `VREG_VOLTAGE_1_15`, then 225000 @ `VREG_VOLTAGE_1_10` (a /2 flash divider is only safe at 225).

### App identity
`CURRENT_APP_UUID_KEY` (set from the `APP_UUID_KEY` env var at CMake time, with a placeholder default) is the app's UUID4. It must match the `uuid` field in the app's `.json` (from `desc/app-doom.json`) and is used as the key into `GLOBAL_LOOKUP_FLASH` to find this app's config sector. Mismatch → app jumps to Booster. `uuid-doom.txt` and, for MD/Hexen, `uuid-hexen.txt` (both gitignored) hold the apps'.

## MD/DOOM

### Flash budget — why level packs

Measured on 6 Sep 2026 with `whd_gen` built from rp2040-doom and the
shareware `DOOM1.WAD`:

| WHX | Bytes |
| --- | --- |
| doom1.whx, whole shareware WAD | 1,800,312 |
| minus music and demos | 1,696,056 |
| minus all maps but E1M1 | 1,404,848 |
| minus sound effects as well | 1,129,388 |
| no maps at all, no sfx (i.e. the shared graphics alone) | 1,110,100 |

Against a 1152 KB slot that also has to hold the code, nothing built from the
whole WAD fits, and the graphics alone are over. Per-level packs are the only
shape that works: `tools/levelpack.py` derives what each map needs (things →
mobj states → sprites, sidedefs → textures → patches, sectors → flats,
animation and switch partners, the monsters' sounds; the player's weapons and
projectiles always) and writes one WAD per map, which `whd_gen` turns into
a WHX. With everything in, E1M3 is still 1,142 KB, so three levers are needed:

| Lever | E1M3 pack |
| --- | --- |
| everything the level uses | 1,142,012 |
| `--no-ui` (HELP1/2, CREDIT out; TITLEPIC and WIMAP0 stay) | ~1,030,000 |
| + `--no-rotations` (monsters always face the player; ~120 KB) | 843,428 |
| + `--sfx-rate 5000` (half-rate sound effects; ~120 KB) | 725,248 |

With all three, every E1 pack fits the 780 KB window, the largest with
about 2 KB to spare (see the tool's output for current figures). Sounds
referenced by name in the game code (weapons, doors, the player's own pain
and death) are always kept; only a monster's own sounds go with it. The title
and intermission screens ride in every pack; help and credits do not. The two visible compromises — no sprite
rotations and 5 kHz effects — are the user's call; `--no-ui` plus one of
them is 843/862 KB, over by a little, so both are needed unless the code
shrinks enough to move the boundary.

### Level packs at run time (`pack.c`)
`pack_load(path, progress)` copies a file from the SD card into `PACK_FLASH`
32 KB at a time, borrowing `fb_chunked_buffer` as the staging area, with
the whole range erased first, a 64 KB block at a time, and Core 1 parked +
interrupts off around each flash
call (SD reads need XIP live, so the two cannot overlap). The display holds
the last published frame throughout, and the progress callback may draw and
publish between chunks, and between the erase's blocks. A 700 KB pack takes a few seconds. The engine calls
it from `I_MD_LoadLevelPack` at the top of `P_SetupLevel` before touching
any lump (see "The engine port"), and tolerates a WHX that lacks lumps the
full WAD has (other maps, other monsters' sprites, demos, music). Only ever
call it with Core 1 idle (it parks Core 1): the tics phase or the end of
`I_MD_PresentFrame`, never from the input poll.

### Video (`doom_video.c`)
Doom writes 320×200 PLAYPAL indices into `fb_chunked_buffer`;
`doom_video_publish()` maps each pixel through a per-dither-cell LUT to one
of 16 pens and packs the ST planes in the same pass, top half on Core 0 and
bottom half on Core 1, between `fb_wait_blit_ack()` and `fb_frame_done()`.
The 16 colours and the LUT are chosen for each frame, from the frame
(`doom_video_set_playpal` — Doom's `I_SetPalette` — is expected on every
tint and only marks them for rebuilding).

The palette is **adaptive**, the only one there is (`adapt_*`); it
replaced a choice of nine, all removed in v1.0.24: STDOOM's hand-picked
subset of PLAYPAL indices (Jonas Eschenburg's), a median-cut + k-means
palette of the whole page, a grey ramp, and the fixed EGA, CGA, C64, ZX
Spectrum and PICO-8 palettes. It **improves itself as the game goes**
(`adapt_update`). Each frame the 16 pens are judged as they will be used
(`adapt_judge`): every colour in the frame's histogram (every other pixel
of every other row) is drawn in the best mix the pens make (`mix_solve`,
below), and the error is the sum of theirs by how much of the screen they
cover. Then one change is tried and kept if the error falls by enough, two
kinds in turn: all the pens move to where they suit their mixes best
(weighted least squares in linear light), or the pen that does least goes
to one of the four colours, of those no pen has, that the screen misses
most. "Enough" is 4/64 of the error (`ADAPT_GATE`), or 1/64 for a pen
nothing is drawn in, as moving that changes no colour on screen. From
scratch or into a melt it makes 40 tries at once. Levels are 16 a channel,
or 8 without DMA sound, i.e. a plain ST. Pen 0 is held black: it is the
border colour. A new PLAYPAL page moves each pen as the colour nearest it
moved (`adapt_tint`), so a hit is red from its first frame. It replaced a
k-means clustering of the histogram with one least-squares pass after it,
which on an ST left about a quarter of the pens the same colour as another
once rounded to its 8 levels. Two things to know before changing it: the
list of missed colours has to leave out those a pen already has, or idle
pens have nowhere to go and stay black (the ST settles 20% worse), and
ideas that only pay off slowly (moving one pen by one level, a longer
list) make play worse, as the scene changes before they do. Offline
against STDOOM's subset the old selector had already cut the S-CIELAB
error against the 256-colour original from 7.8 to 3.4 on an STE
(`tools/bandpal.py`, below).
**The status bar gets its own palette** (`s_hud`), as
the view's moving pens otherwise make it shimmer (offline 3.4 → 2.9 as
well): rows 168..199 are drawn in one pen or two half and half, through a
256-byte table with a pen for the even cells of a checkerboard in the low
nibble and one for the odd in the high (`s_hud_pen`,
`doom_c2p_block_bar`), and `userfw_hud_irq`, Timer-B
in event-count mode armed each VBL for 167 lines, loads the 16 colours
into registers, spins on the video address counter (`$FF8207`) until the
shifter has fetched row 167, and writes them with one MOVEM in the
horizontal blank (~190 cycles). Hatari shows the split exactly between
rows 167 and 168; `HUD_SPLIT_NOPS` is the knob if real hardware shows
the last pixels of row 167 changing. Every colour machine has it: the
YM sample clock moved to Timer-A to free Timer-B (see the IKBD
pipeline's timer list), and without DMA sound a frame is copied over
two VBLs to make room for it (see "ST high res" above). Into a melt the view pens the old picture uses keep their
colours and the rest are chosen for the new frame; the split is off for
the melt, and the old bar is remapped in place to the melt's pens at the
first step (`remap_bar`). **The palette
travels with its frame**: the RP writes the cart slot only in the
publish window (`publish_begin`), never from `rebuild()`, and `userfw.s`
latches the slot into `UFW_PAL_LATCH` as it starts copying a frame and
applies the latch at the next VBL, when that page goes on screen (it
used to apply the slot straight away, a frame early); the status bar's
palette and split flag are latched the same way (`UFW_HUD_NEXT` →
`UFW_HUD_SHOW`, $77F40..$77F85). That only works if the RP writes
them in the window between the ack and the next VBL, which
`fb_wait_blit_ack` now guarantees (see "Direct c2p tearing"). The
adaptive state costs ~1.1 KB of RAM (the histogram, two palettes'
state, the bar's table) plus 228 B of RAM-resident c2p code for the bar.
Dither modes:
nearest, 2×2 Bayer, 4×4 Bayer (default), blue noise
(md-mjpeg's 32×32 void-and-cluster tile, `bluenoise.h`, regenerated by
`tools/gen_bluenoise.py`; it cannot be a per-cell LUT so it takes a
per-pixel path with a per-index (pen, pen, share) table, and mixes two
pens rather than three), and a
checkerboard (`s_checker`, last so the saved numbers keep their
meaning): a colour is one pen or two half and half (`dither_step`, the
smallest share of the cells a pen can have, is 8 sixteenths), and in mono the
brightness falls into three steps the same way. Measured
on hardware the whole LUT + c2p pass takes ~2.1 ms with Bayer and ~3.4 ms
with blue noise, against the m68k's ~3 ms post-blit slack — blue noise is
over, and no tearing has been reported yet, but it is the first suspect if
any is. (A 4×4 clustered-dot "halftone" went in v1.0.24.) The settings
box has the choice (`md_settings.c`), and keypad `/` in Doom and Heretic,
and it is saved in the app config (`DITHER`, `aconfig.c`, by number) and
restored at boot. **Settings
are not migrated**: when saved ones would no longer mean the same, raise
`ACONFIG_VERSION_NUMBER` (`aconfig.h`; 2 since v1.0.24, when the palette
choice went and the dithers were renumbered), and a config saved under
another version gives way to `aconfig.c`'s defaults at the next boot,
through `main.c`'s first-run path. Never just delete a key from the
defaults without raising it: the settings library reads back only as
many stored entries as there are defaults, in stored order, so the keys
after it would be lost. A new key goes at the end of the defaults and
needs no new version: an older config has the default for it, and an
older release skips it.
A colour is drawn as a mix of up to three pens, each on its share of the
4×4 cells, darkest first so that one shade's dots line up with the next's;
the LUT is per cell, so a third pen costs nothing per pixel. **The mix is
chosen by the colour it really makes, and by its dots** (`mix_solve`): the
eye averages a dither as light, not as 0..255 values, so mixing is done in
linear light and compared with the colour in CIELAB (`gamma.h`, from
`tools/gen_gamma.py`), and the error counts how far apart the pens are as
well (`dots_of`), mostly in lightness and a little in hue. Most of the gain
is there: looking at more pens without counting the dots makes the picture
worse, and with them it is the better pairs that do it, the third pen being
worth another 4-7%. The best pair's shares come straight from a projection,
of 4 candidate pens while palettes are judged and 8 for the table, and each
other candidate is then tried as the third. Without a dither it is the
nearest pen. With the palette choosing its pens for these mixes, the error
over Doom's demos (`doom_video.c` itself built for the host and fed their
frames in order, S-CIELAB, 4×4 Bayer) went from 2.82 to 2.32 in the view
on an STE and from 4.68 to 2.91 on an ST, in the bar from 2.52 to 2.44 and
from 4.28 to 2.57, and still parts of the picture flicker 43% and 64%
less. By cycle count the palette work went from 7.8 ms a
frame to 5.4 on an STE, and from 5.3 to 5.1 on an ST; the longest frames,
when the table is rebuilt, take 10-11 ms as before.
**The melt wipe** (`doom_video_wipe_begin` / `doom_video_wipe_step`) runs
in place on the cart FB: the last published frame is already there in
planar form, so it is the picture that melts, and `fb_chunked_buffer`
holds the one beneath. Each step moves Doom's 160 two-pixel columns by
`wipe_doMelt`'s rules and rewrites the plane words bottom-up, new-frame
bits through the normal LUT + c2p and old bits from `delta` rows up in the
same column; cores split left/right. No second buffer, 640 B of column
state in `CART_APP_FREE`. Checked on the host word for word against a
pen-domain reference for both the LUT and blue-noise paths. A step
measures 1.1 ms at worst on hardware (v0.3.3), inside the m68k's slack;
the first cut that rewrote every row measured 3.9 ms.
An STE level's finest bit is bit 3 of the palette nibble, not bit 0. The
reduction started as the DOOM Accelerator's from atarist-stdoom.

**Mono (ST high res).** When `fb_st_mono()` says so, `rebuild()` builds a
different table and the publish writes a different layout; no palette
is chosen and nothing is written to the palette slot.
Each PLAYPAL index gets a level 0..16 from its **brightest channel**, not
its luminance: the status bar's red numerals have about the luminance of
the grey bar (levels 2..4 against 4..6) and vanish by luminance, but
stand out at 7..13 this way, and the title's red background stops
swallowing the logo. (The average of the two was tried and is worse than
either: it lands the numerals right on the bar.) The frame is doubled to
640×400 and **dithered at the output resolution**, so each Doom pixel's
2×2 block takes four thresholds of the 4×4 matrices; nearest is a fixed
threshold of 7, and blue noise compares per output pixel against the
tile (a 16-pixel source block is exactly one 32-pixel tile row).
`s_lut.mono[y & 1][x & 3][index]` (sharing `s_lut`'s 4 KB with the colour
table) holds a Doom pixel's four ink bits placed for a group of four, so
a group's two output bytes are four lookups ORed; a set bit is black ink.
`mono_rows` writes uint32 pairs of screen words straight to
`fb_cart_offset` positions, rows split between the cores. Only it is
RAM-resident (684 B, one copy for both cores; the first cut unrolled to
3.2 KB). The melt (`wipe_compose_mono`) is the colour one's algorithm on
the mono layout — 4-bit columns, two output rows per Doom row — and
stays in flash. The framework's own
`fb_publish` has a mono path too (`fb_chunky_to_mono` in `fb.c`), which
draws each pen as ink or paper by its brightness in the palette slot; it
only draws `fb_init`'s black frame (and the test card), which is why
`palette_init` runs before `fb_init`.

**TT and Falcon: 256 colours** (v1.0.5). On a TT (`_VDO` 2) with a colour
monitor (MFP GPIP 7 high: the monitor, not the mode, as a TT's colour
monitor shows ST High too) or a Falcon (`_VDO` 3) whose `VgetMonitor` is
not an SM124, with DMA sound and ST RAM free for two pages from `$80000`,
userfw switches to 8 interleaved bitplanes and the RP sends Doom's
frame as it is, PLAYPAL as the palette: no reduction, no dither, no
status-bar split. A TT runs TT Low (`$0700` to `$FF8262`, 320×480) with
each row on two lines (40..439); a Falcon gets `VsetMode` 8 planes, on
VGA with `VERTFLAG` (320×240, lines doubled by the VIDEL, rows on lines
20..219) and on RGB or a TV 320×200 at the desktop's PAL/NTSC, set
while TOS still runs and waited for over two Vsyncs (TOS 4.04 writes the
VIDEL a VBL after the next, as md-xt found). The detection, the mode
words, the palette formats and the cache handling come from md-xt
(MD/SuperCharger); its transfer does not, as it is single-buffered.
**The frame is 64,000 bytes against a 32,000-byte cart FB, so it crosses
in two parts of 100 rows** (cart_shared.h, "256 colours"): row-major,
natural order, 20 groups of 8 plane words a row (`fb_c2p8_rows`, the
4-plane nibble trick run for eight planes, both cores). The RP writes a
part, then the part index and, last, a sequence word (shared slot 3);
the m68k copies a part when the sequence changes and acks it at
`$FB9200` + the sequence's low byte; only then does the RP write the
FB again. Part 0 carries the palette (`$FA4300`, 256 words: a TT's
`0000RRRRGGGGBBBB`; for a Falcon `RRRRRRbb GGGGGGbb`, red and green to 6
bits and blue's top 4 in the `bb` pairs, which `latch_pal8` makes into
`$FF9800`'s longs) and bumps slot 4 when it changed; the m68k latches it
at the start of part 0 and applies it at the VBL the page goes on
screen. After part 1 the m68k writes the base (high, mid, and low, which
TT/Falcon have) and copies nothing more that VBL, so the next frame's
palette latch cannot overtake the apply. `fb_eight_publish` returns once
part 1 is posted, so Doom renders the next frame while the m68k copies
it: a frame takes the render plus one part's copy, and at least two
VBLs. **The copy** (`copy_row8`) is a loop of 40-byte MOVEMs small
enough for a 68030's 256-byte instruction cache, a TT's doubled line
written from the same registers, not a second read of the cartridge;
**how many rows a VBL copies is measured at boot** (`eight_calibrate`:
rows copied between two VBLs, three quarters kept, at most a part),
reported every VBL at `$FB9400` + rows and printed on the 64-frame line
(`256 NNrows`). The pages: `$80000` and `$80000 + 153,600` on a TT,
`+ 76,800` on a Falcon, both cleared at boot so the borders stay black;
the 8-plane state is at the top of userfw's code window, below the
stack (`$6EF00..$6F800`: 256 B of state, the palette latch, TOS's
palette; the image guard at the end of `userfw.s` keeps the code
below it), the two 16-colour pages' first 32,000 B are the melt's
new-frame buffer, and the DMA sound buffers and the rest of
`$6C000..$80000` do what they always did. There is no dither to choose:
keypad `/` does nothing and the settings box leaves it out.
**The melt is the ST's** (cart_shared.h, "the melt"): the RP has no room
for the old picture, but the ST has it on screen. `doom_video_wipe_begin`
sends the new frame first, as two parts with `CART_PART_TO_N`, into the
16-colour pages (rows 0..99 at `$70000`, 100..199 at `$78000`, exactly
100 rows each), with no flip; each `doom_video_wipe_step` advances
Doom's 160 columns as in 16 colours and `fb_eight_melt_step` plans the
step as a display list in the cart FB (`CART_PART_MELT`), which the ST
runs (`melt8_record`) into the page being drawn, then flips and acks.
A row r of a column shows the new frame if r < y, else the page on
screen's row r - (y - y_front): the page being drawn is only written, so
nothing depends on order, and columns it already shows right, and rows
above every changed column's old height, are skipped. Each 16-pixel
group is cut at its columns' heights and at row 100; a record's
sources are the new frame or the page on screen moved by d, each with a
2-bit-per-column mask in all 8 plane words (`AND.L`, two planes at a
time), or one full-width source copied with `MOVEM`. A step costs
`rows x (sources + 1 or 2 writes) + 4` a record, in 16-byte transfers;
the ST runs records a VBL while `melt8_calibrate`'s budget lasts (two-
source records for one VBL at boot, three quarters kept) and at least
one, so the sound is refilled every VBL; the RP's step waits for the
step before, and Doom's tics merge if the ST is slow, so the melt keeps
its length. A0 is never used: `userfw_vbl` reloads it every VBL. The
host model (planner from `fb.c` + a C copy of the records' meaning,
checked word for word against the melt composed directly, on TT, VGA
and RGB layouts) is how it was checked; a step averages ~6,700 units,
the first (a whole page) ~23,000. In Hatari (a new game from the title,
which melts the title into E1M1) a TT took 34-40 steps, the slowest
52 ms, and a Falcon 35 on VGA and 26 on RGB, the slowest 76 and 84 ms
(its 16 MHz 68030 is the limit there); the melt kept Doom's length
either way, the sound stayed steady, and the STE's 16-colour melt is
unchanged. Leaving through `CMD_BOOT_GEM` puts TOS's 256
colours back, and the TT's shift mode or the Falcon's `VsetMode` word.
In Hatari (TOS 3.06 TT, TOS 4.04 Falcon on VGA and RGB) the title and
E1M1 show right, a frame takes the minimum two VBLs, and STE, mono and
plain-ST screenshots are byte-identical to before. On a real TT (TT Low,
60 Hz; v1.0.5, 13 Nov 2026) it plays from the title to the
intermission: `256 75rows` (the copy fits ~100 doubled rows a VBL, a
quarter kept back), so a part takes two VBLs and a frame four or five
(`frame max` 67 ms on the title, 83 ms in play), `ack wait max` ~37 ms,
`len` 414-427.

### Input (`doom_input.c`)
`doom_input_translate(scancode)` returns the Doom key code (doomkeys.h
values) for an IKBD scancode. Bindings are original PC Doom's — cursors,
Ctrl fire, Space use, Alt strafe, Shift run, 1-7 weapons, Esc, Tab, F1-F10,
-/= — with Help → F11 (gamma), Undo → Pause, and keypad digits acting as the
cursor cluster. `doom_input_poll_joystick()` returns the Xpad pad
(`xpadin.c`: the `XPAD_*` buttons, the left stick and the right one's X)
with the port-1 joystick added as its d-pad, and its fire, which is also
the right mouse button, as `DOOM_INPUT_FIRE`.
Keypad `*` is the key `*`, which the menus open the settings box for.
`md/i_input.c` posts the keys as `ev_keydown`/`ev_keyup` and turns the
pad's buttons into key presses on their edges, through `s_pad_keys`: a
row each for play, a menu and a yes/no message, so South is use, Enter
or `y`, and one for play on a pad without sticks, whose South fires (a
one-button joystick driver has nothing else; COMpad says every pad has
sticks, which is why East fires on the others: some have no triggers).
A button releases the key it pressed, whatever the row by then.
The sticks are not keys: `I_MD_AddSticks`, called from `G_BuildTiccmd`,
adds them to the tic in proportion, as shooters have them: the left one
walks and strafes, full tilt a run, and the right one turns, by the
square of the push. A provider folds the left stick into the d-pad bits
too, which only the menus use.
**Rumble** is `rumble(low, high, vbls)` there, called for each shot, saw
or landed punch (`I_MD_WeaponRumble`, from `p_pspr.c`) and for damage
(`I_Tactile`, which vanilla Doom already calls); a weaker one is dropped
while a stronger one lasts. The mouse is a real
`ev_mouse` (X turns, Y walks), posted once per tic from `I_StartTic` —
`G_Responder` overwrites `mousex`/`mousey` with each event, so a second
one in the same tic (the renderer polls input again from `NetUpdate`)
would drop the first one's movement. **The buttons are the other way
round to a PC, and not by choice**: joystick 1's fire and the right
mouse button are one wire, and while the mouse is reporting, the IKBD
puts that wire in the mouse packet's right-button bit and never in the
joystick packet's fire bit — so the right button is the joystick
trigger and *must* map to `mousebfire`, or a stick cannot shoot. That
leaves the left button, which is the mouse's alone, for `mousebstrafe`.
The deltas are scaled on the way through (`MD_MOUSE_TURN_SCALE` 8,
`MD_MOUSE_WALK_SCALE` 4): an ST mouse reports on the order of a hundred
counts an inch and Doom turns eight angle units per count, so unscaled
a full sweep of the mat turns a few degrees. `mouseSensitivity` is left
at its default so those two are the only numbers to tune.
- **Quit → the desktop.** With the cartridge code area reclaimed there is nothing to hand back to: the zone is living where the m68k's code was, and the ST has taken GEM's screen and low RAM. So `I_Quit` posts `CMD_RESET`, sets `RESET_SKIP_AUTOSTART_MAGIC` in watchdog scratch 2, and lets the loss handler restore the image and reboot. On the way back up `emul_start` writes `CART_SKIP_AUTOSTART_MAGIC` into shared-variable slot 0 before the ST can read the cartridge, `main.s` sees it and falls through to GEM, and the slot is cleared once the boot gate resolves so it applies to one boot only. Without the reclaim (no heartbeat) the old `CMD_BOOT_GEM` path still applies.
- **Quit → Booster** (`m_menu.c`, `#if MDDOOM`). The quit prompt takes
  `B` as well as `Y` and sets `md_booster_quit`, which `I_Quit` reads;
  everything else about the exit is the quit's. It lives on the prompt
  rather than as a menu item of its own because the menu is artwork and
  a new item would have no letters (an earlier attempt drew its own and
  looked out of place). `M_Responder`'s message-key filter has to let
  `B` through or the prompt swallows it. Getting there is a three-step handover, and the
  order matters: the RP posts `CMD_RESET` to the sentinel, `userfw.s`
  restores the machine as it does for `CMD_BOOT_GEM` and then jumps
  through the ST's reset vector (no delay — unlike `main.s`'s `.reset`
  it is running *from the cartridge*, which is about to be replaced,
  and the cleared `$420` forces the slow cold boot that covers the
  rest); the RP keeps asking for ~400 ms so the m68k cannot miss it,
  then stops Core 1 and reboots itself with
  `reset_reboot_to_booster()`, which leaves a magic value in watchdog
  scratch 0 that `main.c` acts on. **Do not jump straight to the
  Booster from a running app** — the only proven entry is `main()`'s,
  before this app's PIO, DMA and second core exist.
- **Options → Level** (`m_menu.c`, `#if MDDOOM_LEVEL_SELECT`) picks the
  map a new game begins on, for testing without playing through. **Off
  by default**: build with `MDDOOM_LEVEL_SELECT=1` in
  `rp/src/CMakeLists.txt` to get it, the way `MDDOOM_TEST_CARD` works.
  It has no menu graphic, so `M_DrawOptions` writes the text with
  `M_WriteText` and the item carries `VPATCH_NAME_INVALID`, which the
  drawer skips. That text is the small message font, the only one the
  WAD has — the menu's own letters are one picture per item, so a new
  item cannot be set in them. An earlier version drew doubled 8x8
  glyphs from the firmware's own font to match their size; it looked
  out of place, and for a debug-only item it was not worth the code.
  Deliberately not saved and not sticky:
  `M_FinishGameSelection` passes it to `G_DeferedInitNew` and puts it
  back to 1.

### Sound (`doom_sound.c`, `md/i_mdsound.c`)
The game's mixer is `md/i_mdsound.c` (upstream's channel model and ADPCM
decoder, eight channels), resampled onto however many output samples the
m68k asks for each VBL — signed 8-bit at 25,033 Hz on the STE path,
Ghostbusters (vA, vB) pairs at 5,585 Hz on the YM path — from the
VBL-synced timer interrupt on Core 1 (see "Audio pipeline"). Volume 0..127
and stereo separation fold to a mono gain. The music (`md/i_mdmusic.c`,
see "Music" in the audio pipeline) is mixed into the same buffer. `doom_sound.c` is the
framework-era PCM mixer the test card uses; the game only takes its
Ghostbusters LUT (`doom_sound_ghost_lut`) from it.

### The test card (`doomapp.c`)
A stand-in for the engine that exercises the pipeline on real hardware: a
synthetic 256-colour palette (grey ramp at 0..15, 6×6×6 cube, hue wheel)
rendered as swatches through the reducer; F1 cycles the dither, F3 programs `/doom/E1M1.whx` from the SD card into the pack
window with a progress bar; Ctrl, joystick fire or pad South plays a test
sweep through the mixer; the top band shows the version, the detected sound
chip, the last Doom key name, the stick/pad state, the c2p microseconds and
the frame rate. ESC returns to GEM.

### The engine port (`rp/src/doom/`)

Upstream is kilograham/rp2040-doom's `doom_tiny` configuration (the full
define list is in `rp/src/CMakeLists.txt`, mirroring upstream's
`small_doom_common` / `add_doom_tiny` / `tiny_settings` / `render_newhope`).
Layout: `rp/src/doom/` holds the shared engine files, `rp/src/doom/doom/`
the game, `rp/src/doom/md/` the MD platform layer that replaces upstream's
`pico/`. `doom/opl/` is upstream's emu8950, played by `md/i_mdopl.c`. Not compiled: scanvideo, I2S, upstream's OPL driver layer and music modules (`md/i_mdmusic.c` is the one music module; `S_ChangeMusic` hands it the song's name, as there is no lump),
piconet, TinyUSB, `picoflash`, the flash save slots, `blit.S`. Every
vendored file altered for the port carries `MD/DOOM:` comments at the
change; the platform files under `md/` say which upstream file they derive
from.

- **Screen size.** `MAIN_VIEWHEIGHT` and `STATUS_BAR_TOP` (`i_video.h`)
  were one constant upstream, where the view is always 168 rows and the
  status bar always sits in the 32 below. They are now separate: the
  first is the tallest the view can be (200, what the renderer's buffers
  and clipping are sized for), the second is where the status bar
  overlay starts (168, fixed). `viewheight` is the height actually in
  use. `setblocks` is a variable again, limited to 10 or 11;
  `R_ExecuteSetViewSize` already had the block-11 branch, and `D_Display`
  now acts on `setsizeneeded` in tiny builds (upstream's call was inside
  `#if !DOOM_TINY`, so the size could never change after boot).
  `pd_render.cpp` passes `viewheight == SCREENHEIGHT` to `ST_Drawer`, and
  `st_stuff.c` gates the bar's own patch on `st_statusbaron` the way the
  widgets already were.
- `md/i_video.c` — `I_VideoBuffer` is `fb_chunked_buffer`; both of
  upstream's `frame_buffer[2]` resolve to it (`pd_render.cpp`'s
  "other buffer minus 32 rows" tricks are patched to plain rows 168..199).
  `I_MD_PresentFrame()`, called at the end of `pd_end_frame`, drains the
  `render_frame_ready` / `display_frame_freed` semaphores, draws the overlay
  vpatch list (status bar, HUD, menus) into the frame with `V_DrawPatchList`,
  turns the requested PLAYPAL page into 16 colours + LUT
  (`doom_video_set_playpal`; pages 1–13 are derived from page 0 the way
  upstream's scan-out does, then `gammatable[usegamma - 1]` is applied
  to the result — the tiny build's table drops the identity row, so
  level 1..4 is row 0..3) and calls `doom_video_publish()`. Full-screen
  pages are repainted every frame (`maybe_draw_single_screen`) because
  overlays land in the same buffer. The melt wipe is the platform's:
  `pd_end_frame` passes upstream's `wipe_start` to `I_MD_RequestWipe`
  (its own scan-out wipe stays off, it needs the second buffer) and
  `I_MD_PresentFrame` then runs `doom_video_wipe_begin` / `_step` at
  Doom's tic rate until the melt is done, blocking as the original's
  `D_Display` does.
- `md/i_input.c` — `I_GetEvent` = `ikbd_clear_command` + `fb_pump_rom3` +
  `ikbd_pump`, keys through `doom_input_translate`, the pad's and
  joystick's buttons as edge-triggered key events (see "Input"). Keypad `/`
  asks for the next dither mode with a HUD message, in Doom and Heretic
  only: to Hexen it is jump and to Strife the last message again. Only the
  choice is recorded: the LUT rebuild
  and the settings write both happen from `I_MD_PresentFrame`
  (`I_MD_ApplyVideoMode`, then `I_MD_SaveSettings` →
  `I_MD_FlushSettings` in `md_main.c`), because the input poll also
  runs mid-frame from the renderer, where a millisecond of LUT rebuild
  on the renderer's own deep stack has no business being. In debug
  builds keypad `-` cycles the audio
  interrupt off / Core 0 / Core 1 for A/B tests. `I_GetEvent` is also called by the renderer
  mid-frame (`NetUpdate`), so nothing in it may park Core 1 or touch
  flash. ESC auto-exit is off; quitting is `I_Quit` →
  `ikbd_request_boot_gem()`.
- **The settings box** (`md/md_settings.c`, keypad `*`, or a pad's Select
  in a menu). The same in all four games, and laid out as MD/Lynx's and
  MD/MegaDrive's menus are; each game keeps its own Esc menu as well.
  `MD_SettingsDraw()` draws it, TIMINGS' frame rate and the hint's star
  straight into the 320×200 frame with the firmware's `font8x8`, in
  `I_MD_PresentFrame` after the vpatch overlays, so it takes no RAM and
  every screen mode has it. It keeps clear of each game's status bar,
  which has a palette of its own in 16 colours. The menu code
  (`M_Responder`, `MN_Responder`) passes it keys once the game's own
  questions and save names have had theirs, and acts on what
  `MD_SettingsKey()` returns: the sounds, the view's size and the quit
  question are the game's. The game's menu is open behind it
  (`MD_SettingsUp()` keeps it from being drawn), which pauses the game and
  gives a pad its menu buttons. To add a setting: an item in
  `md_settings.c`, a key at the end of `aconfig.c`, and its load and save
  in `md_main.c`. The hint is on the main menu over the title pages only.
  Heretic's and Hexen's small fonts are grey, so it is drawn with the
  repeat `HX_PATCH_MENU`, which `v_video.c` takes as the menu's colour;
  Doom's and Strife's have a diamond for a `*`, so `MD_SettingsStar()`
  draws them another.
- **The nr_ logo** (`md/md_logo.c`) is up from `doomgame_start` to
  `I_InitGraphics`, which is just before the first frame in all four games,
  so the first pack loads and the engine starts under it; later packs have
  the loading screen. It is for three seconds at least, unless a key or a
  button is pressed. The artwork and timing are those of `nr_logo.c` in the
  author's other ST games, but that runs on the ST: here each step is a
  frame, drawn whole, as `pack_load` uses the frame in between. It ends on
  a black frame and `doom_video_new_scene()`, which has the title's 16
  colours chosen afresh instead of a change a frame from black and white.
- **AUTO START** (the settings box, as MD/MegaDrive has it). Off, slot 7
  is set before the ST can look (`emul_start`, `emul_set_auto_start`) and
  `main.s` says how to run the game and lets TOS boot on, unless Shift is
  held, which starts it: Shift is always the other one. That comes before
  the resolution is touched. `restore_cart_image()` keeps the word, as
  the ST reads it again at every reset, and with it off `emul_start`
  waits for the relocation for good (`FB_WAIT_FOREVER`) rather than 15
  seconds, so that a game run later from the desktop still gets the
  cartridge code area's memory.
- **TT speaker** (keypad `(` and the settings box, ported from MD/Speccy,
  MD/Lynx and MD/MJPEG). On a TT only, keypad `(` turns the internal
  speaker on or off, with a HUD message; it is off until turned on, and
  saved.
  **Setting bit 6 of the YM's port A switches it off**; TOS leaves the
  bit clear, with the speaker on. That is the Booster's polarity
  (`rp2-booster-bootloader`, `term/atarist/src/main.s`), and a real TT
  confirmed it: v1.0.6 had it the other way round, as MD/Speccy, MD/Lynx
  and MD/MJPEG do, and started with the speaker on. Hatari doesn't
  emulate the speaker, so only hardware can tell. Don't reuse this on a
  Falcon without checking its polarity.
  `userfw.s` finds a TT from `_MCH` (high word 2) and adds 2 to the
  sound report (`UFW_TT`), which `audio.c` latches
  (`audio_has_tt_speaker()`); `audio_set_tt_speaker()` sets the word
  in shared slot 5 (`CART_SPEAKER_OFFSET`, `$FA4024`), zero, as the
  region starts, being off. `ufw_speaker_apply`, called each VBL from
  `.after_copy` (so every mode has it), read-modify-writes port A at
  IPL 7 when the value changes and latches reg 8 again for the YM
  sample handler. Boot saves port A; the exit (to GEM or through the
  reset) puts bit 6 back.
- `md/i_system.c` — the zone is everything from the C heap's break plus
  `ZONE_HEAP_MARGIN` to `__StackLimit`; `malloc`/`calloc`/`realloc`/`free`
  are `--wrap`ped into it once it exists (`SKIP_PICO_MALLOC` keeps the SDK's
  own wrappers out), pointers from before then go back to newlib. `I_Error`
  logs and quits to GEM.
- `md/i_mdsound.c` — upstream's channel model and ADPCM decoder with the
  I2S pool replaced by `I_MD_SoundFill`, the framework fill callback: mono,
  resampled onto whatever count the m68k asks for, DMA PCM or YM pairs. Runs
  from the VBL-synced timer interrupt on Core 1; the mix buffer lives in
  scratch X (`__scratch_x_noload`: no flash copy). The music is added to
  the mix outside the lock (`I_MD_MusicMix`).
- `md/i_mdmusic.c` — the music module: MUS songs from the SD card, the
  score stepped and the chip rendered in the audio interrupt; and
  `md/i_mdopl.c`, the DMX OPL2 driver (see "Music" in the audio pipeline).
- `md/md_main.c` — `doomgame_start()` (boot palette, `I_Init`, the logo, E1M1 pack,
  `D_DoomMain`), the firmware's own screens (the 1-bit backdrop from
  `desc/bg-mono.png`, converted by `tools/png_to_mono.py` into
  `rp/src/include/bg_mono.h`, with "LOADING E1Mx" + a bar or the
  packs-missing message in the clear band at rows 81..194) and
  `I_MD_LoadLevelPack(ep, map)`, called at the top of
  `P_SetupLevel`: stops sounds, programs `/doom/E?M?.whx` with a loading
  screen, then re-points what was resolved against the old pack
  (`W_AddFile("")`, `R_InitData()`, **the sky flat** — see
  `G_MD_ResolveSkyFlat`, F_SKY1 is numbered before `P_SetupLevel` and so
  against the outgoing pack, which loses the sky — sfx lump numbers,
  `V_ResetSharedPalettes`, the PLAYPAL pointer). Texture and flat
  *names* need no fixing up: `whd_gen` numbers them identically in every
  pack and `R_TextureNumForName` is the identity here, so the switch and
  animation tables built once in `P_Init` stay valid. Anything resolved
  by **lump lookup** before `P_SetupLevel`, though, is suspect. It also reads the saved settings at boot and
  owns `I_MD_FlushSettings()`, called at the end of
  `I_MD_PresentFrame` (Core 1 idle) to write them, half a second after
  the last change: each write erases a sector with the interrupts off,
  and a direction held on a gamepad steps the dither eight times a second.
  Save-game slots are
  stubbed to "none".
- `md/md_prof.c` — debug-only per-phase frame timer (tics / render / pre /
  cols / join / overlay / present), marked from `d_main.c` and
  `pd_render.cpp`, reported on the 64-frame debug line.
- `pd_render.cpp` — Core 1's `pd_core1_loop` runs as a framework job
  dispatched in `pd_begin_frame` and joined after `core1_done`; the
  per-frame scratch arrays are `__cart_app_free`; the column buffer is
  taken from the zone per level (see "Improvements backlog").
- `w_file_memory.c` — the WHX is `pack_base()`, re-read at every open.
- `d_main.c` — the demo loop only ever shows the title page (no DEMO or
  CREDIT lumps in the packs); `m_menu.c` hides Read This! and ignores F1;
  `d_loop.c`,
  `m_menu.c`, `g_game.c`, `p_saveg.c` have their piconet / flash-save
  references guarded out.

### Improvements backlog

MD/DOOM is a showcase built on "get it working, make it better". Every
shortcut taken on the way to a running game is listed here so it can be
revisited in order of visible payoff.

- **Sprite rotations.** Packs are built with `--no-rotations`, so monsters
  always face the player. Restoring them needs ~120 KB per pack: a
  streamed-from-SD sound path, or a smaller code region.
- **Sound effects at 5 kHz** (`--sfx-rate 5000`). Full 11 kHz needs the
  same ~120 KB. Streaming effects from the SD card at play time would free
  both this and the rotations budget.
- **Help and credits screens** are left out of level packs (the title and
  intermission screens are in every pack, which is why the title works), so
  the menu's Read This! item is hidden and F1 does nothing, and the
  finale skips its art screen (HELP2 after E1M8) and returns to the
  title (`F_Ticker`). A separate title pack that occupies the window
  while no level is loaded would bring them back, along with the demo
  loop.
- **Palette quality.** On an ST an exhaustive search, every colour for
  every pen until nothing helps, still finds palettes ~15% better than
  `adapt_update` settles on, for thousands of times the work. Mixes of
  four pens were not tried. `tools/bandpal.py`
  measured what raster palette splits would add on top (STE, 4×4 Bayer,
  S-CIELAB): a status-bar palette of its own 3.4 → 2.9 (and it stops the
  bar shimmering as the view's pens move), 24-row bands 2.6, 8-row bands
  2.5. The status-bar split is built; bands would need ~2-4 KB more RAM
  for per-band state, per-band LUT rebuilds, and (for a seamless switch)
  about a line of m68k time per band.
- **The music is OPL2, as on a PC with an AdLib or Sound Blaster**, not
  the Sound Canvas Doom was written on: a General MIDI sample set does
  not fit the flash. OPL3 (18 voices, fewer notes stolen) would cost
  about twice the synthesis. On a plain ST the music comes through the
  YM volume pairs at 5.6 kHz and ~6 bits, so it is lo-fi; the YM's own
  square-wave rendering (the STM player this replaced) was cleaner there
  but could not play alongside the effects. Untested on hardware: the
  interrupt's time (it renders 49,716 samples a second whatever the
  output rate, ~1,000 a VBL) is the figure to ask for. The title's intro
  plays once per visit to the title (Doom ignores a request for the song
  already current, and with no demos the title page is all the loop
  shows).
- **Save games** go nowhere at first; the SD card is the place.
- **Demos and the finale cast** are skipped; they need lumps the packs
  leave out.
- **The player sprite (`PLAY`) is left out of packs** (~57 KB). Nothing
  draws it in single player because the player's own mobj is culled at the
  near plane before the sprite lookup, but a look in a mirror-like
  situation (a second player, a corpse view) would want it back.
- **Direct c2p tearing.** The frame is written into the cart FB in the
  m68k's ~3 ms post-blit slack. Measured: ~2.1 ms for the LUT modes,
  ~3.4 ms for blue noise, so blue noise can tear; none has been seen yet.
  A faster blue-noise path (a per-row LUT slice) would close it. Each
  core now writes its half in the cart FB's own order, the order the
  m68k copies it in (`doom_c2p_chunks` and `mono_rows` count down), so
  Core 1 starts at the cart FB's first byte and stays ahead of the next
  copy, and Core 0's half is not reached until ~9 ms into it: a
  conversion only has to *start* before the VBL, which covers blue
  noise too. Before, cart chunk 0 was the last one written.
  `fb_wait_blit_ack` used to accept any ack since the last publish,
  however old, so a frame finished late in a VBL was written while the
  m68k copied it ("ack wait max 0 us") and tore, and with the adaptive
  palette part of it showed in the wrong colours. It now waits for the
  window between an ack and the next VBL: the m68k reads its display
  report (`$FB9000`) first thing every VBL, and the capture ring keeps
  the order of the reads, so once it is drained the last of the two
  says where the m68k is. The cost is frame rate: with one buffer a
  frame finished outside the window waits up to a VBL for the next, so
  a game rendering at 30-odd frames a second gets 25.
- **The renderer's work area is taken from the zone, not carved out at
  build time** (`pd_alloc_work_area` in `pd_render.cpp`, called at the
  end of `P_SetupLevel` and once from `pd_init` for the screens before
  any level). It takes the largest free block less
  `PD_ZONE_RESERVE` (10 KB for the mobjs play spawns and the 4 KB the
  settings library borrows to save), capped at `RENDER_COL_MAX` 3600
  columns and floored at 500. `render_col_max` is the figure in force;
  `RENDER_COL_MAX` is only the ceiling. This is what makes both ends of
  the episode work: a fixed split has to serve E1M1's 12 KB of level
  data and E1M6's 37-plus, and every value tried was either too mean
  for E1M1 (columns discarded, black holes over half the screen) or too
  mean for E1M6 (zone exhausted, panic). Small maps now get the full
  upstream budget; E1M6 gets what is left. The block is `PU_LEVEL`, so
  the next level's `Z_FreeTags` returns it before that level is built.
  Nothing may render between that free and the new allocation —
  `P_SetupLevel` draws nothing, and the pack loader's progress screens
  go through `doom_video`, not the renderer.
- **Zone heap ~88 KB**: ~72 KB of the main RAM region plus the 16,352
  bytes of the cartridge code area, which is contiguous with it and
  reclaimed once the m68k reports that it is running from ST RAM. A boot
  without that heartbeat keeps the old boundary. `__StackLimit` stays at
  the RAM/cartridge boundary either way — it bounds `_sbrk` as well as
  the zone — so the reclaim is a runtime decision in `I_ZoneBase`, not a
  linker-script one. 32 bytes of guard keep an overrun off the command
  sentinel, where a stray write would read as a command and exit the
  game to GEM for no reason. If a map panics with "out of
  memory", the message names what was wanted and what was free, and
  every level reports its columns and remaining zone as it loads.
  `ZONE_HEAP_MARGIN` is 2 KB: once the zone exists,
  `malloc`/`calloc`/`realloc` are wrapped into it and newlib hands out
  almost nothing more.
- **MD/DOOM's debug flash is nearly full** (~800 B left of the 372 K
  `FLASH` region; release has ~14 K, and the other games at least 12 K).
  Trimming got it this far: `DPRINTF` gives the file and line but not the
  function, the boot prints nothing that the linker script says, FatFs's
  unused features are off in `ff/ffconf.h`, `I_Error` uses `vprintf` rather than
  `vfprintf(stderr)` (which drags in newlib's float formatter), and
  `ParseIntParameter` / `M_StrToInt` use `strtol` rather than `sscanf`
  (the scanf family was 12 K). Little more will fit.
- **A freeze on picking up a clip in E1M2** was seen once on v0.1.x and
  has not recurred since the park handshake and the deferred settings
  write were fixed (v0.2.2); not confirmed fixed.
- **Melt wipe at a level start** runs from the loading screen, not the
  intermission, because the pack is programmed (and its screen shown)
  before the level's first frame exists. A title pack would fix it too.
- **Screen size has two positions, not the original's nine.** `-` and
  `+` pick view block 10 (the 168-row view with the status bar below
  it) or 11 (the full 200 rows, no status bar), saved as `SCRNSIZE` in
  the app config. The sizes in between are not renderable here:
  `FIXED_SCREENWIDTH=1` removes the `_distscale[]` table a narrower
  view needs, `NO_RDRAW=1` drops `R_InitBuffer` / `R_FillBackScreen` /
  `R_DrawViewBorder`, and the border art (`BRDR_*`, `FLOOR7_2`) is not
  in the level packs. Restoring them means all of that plus rebuilt
  packs. Note the keys must keep falling through to `AM_Responder`
  while the automap is up, where they zoom.
- **256 colours on a Falcon is untested on hardware**; a real TT plays
  it at 12-15 frames a second (figures under "TT and Falcon: 256
  colours"). The figures to ask for are the 64-frame line's
  `256 NNrows` (the boot-measured rows a VBL; 100 means a part a VBL),
  `frame max` and `ack wait max` (here, the longest wait for a part's
  ack). The melt in 256 colours is the ST's; it works on a real TT
  (v1.1.2, 13 Nov 2026), and the log's `melt done, N steps, step max`
  line is the figure to ask for if it looks slow. The TT's
  copy is the limit, at a part every two VBLs, and **writing each row
  once does not fix it**: scanlines and interlacing were tried on a
  real TT (13 Nov 2026, a keypad `*` choice on a branch since deleted)
  and only took the budget from 72 rows a VBL to 94, still under the
  part's 100, so `frame max` stayed at 66-83 ms. The cartridge reads,
  not the screen writes, are most of the cost.
- **EmuMD's clock ran fast on a TT or a Falcon** until EmuMD c6acfda
  (Hatari fork 0d8586bc): `MultiDevice_NowUs` divided Hatari's cycle
  count, which runs at the CPU's speed, by the 8 MHz base, so the RP's
  time ran 4× fast on a TT and 2× on a Falcon. Doom played four tics
  for one there (a `make emu-tt` recording looked far too fast),
  `frame max` read 133 ms for a 33 ms frame, and EmuTOS reached the
  cartridge after the relocation wait had run out. Rebuild with
  `emu/emumd/tools/mdfw hatari` if an old build says otherwise.
- **Quit on a TT double-faults in Hatari** (TOS 3.06, 1 or 4 MB, back to
  v1.0.1 at least, so not the 256-colour work): after the jump through
  the reset vector TOS sizes TT-RAM afresh, finds as much as there is ST
  RAM above `$1000000` (none was found at power-on), and its pattern
  test at `$E062F6` bus-errors with no handler. Turning the 68030's MMU
  and caches off before the jump did not change it. A Falcon's Quit
  reaches the desktop. Untried on a real TT.
- **ST high res is untested on hardware.**
  EmuMD plays it in Hatari's mono mode and the conversion and melt are
  bit-exact on the host, but the timing claims above — the half copy
  fitting a 14 ms VBL, the ~4.5 ms write window, the DMA length settling
  near 350 — are arithmetic and Hatari, not an SM124. The 64-frame debug
  line's `len` (should sit near 350) and `ack wait` are the figures to
  ask for. The level mapping (brightest channel, linear) was chosen from
  screenshots; a tuned curve could do better.
- **Plain STs run at 25 frames a second at most**, since a frame is
  copied over two VBLs without DMA sound. Untested on hardware (as is
  the whole YM path): a
  `FORCE_NO_DMA=1` build on an STE is the way to try it.
- **Network download of the packs** was considered and rejected: no flash
  for lwIP/TLS beside the engine, and a throwaway downloader overlay in
  the pack window was judged a week of risky work for a one-shot install.
  The packs-missing screen (`missing_pack_screen` in `md_main.c`) points at
  the download URL instead.

## MD/Hexen

`GAME=hexen`, given to `make build`, `debug`, `packs` or `emu`, builds
Hexen instead of Doom, as an app of its own: UUID from `uuid-hexen.txt`,
`desc/app-hexen.json`, folder `/hexen`, `hexen.ini` for EmuMD, its own
version in `version-hexen.txt`. `HEXEN` is 0 or 1 in every C file, and the
names the Atari side shows are in `target/atarist/Makefile`; the README lists
what differs from the PC.

- **The game** is `rp/src/doom/hexen/`, and `rp/src/doom/raven/` for what it
  shares with MD/Heretic (below), from Chocolate Doom's `src/hexen`, as
  C++ (its map structures read packed fields through small classes in
  `hx_types.h`). It replaces `rp/src/doom/doom/`, `d_loop.c`, `d_iwad.c`,
  `net_client.c` and `w_main.c`; everything else is shared, with `MD/Hexen:`
  comments where it differs. `hx_main.cpp` is d_main and d_net: tics, what is
  drawn over the view, start-up. `hx_engine.h` is how the C++ includes the
  shared C headers and `hx_c.h` all that shared C files know of Hexen.
- **Packs** are made by `tools/hexenpack.py`, not `levelpack.py`: one for each
  map *and class* (`MAP01F.WHX`, `C`, `M`) and `TITLE.WHX`, which the app
  boots into. The map in them is in a form of its own (`hx_map.h`), read in
  place, with MAPINFO, ANIMDEFS, SNDINFO and the names in ACS scripts already
  resolved. The wall switches come from the list in `hexen/p_switch.cpp`, which
  is only there for the tool to read. `r_tables.cpp` and `p_setup.cpp` are the other end of it. When a
  pack is over the budget its colours are merged, by as little as makes it fit
  (`QUALITIES`). **Rebuild every pack after changing the tool**: a stale one
  can stop the renderer with an assertion.
- **Heights are 16 bits, in eighths of a unit**: floors, ceilings and what the
  walls are drawn from. It saves RAM and flash for each sector.
- **RAM is the limit, as ever.** The zone has about 84 KB, and MAP02 takes 57
  of them (419 mobjs at 100 B), which leaves the renderer some 1,050 columns
  where its views need up to 4,000. So `pd_draw_strips` (`pd_render.cpp`)
  draws a view in as many strips, side by side, as it takes, each as wide as
  the last frame says will fit, and a strip that runs out is tried again at
  half the width; `viewx1`/`viewx2` limit the BSP walk and the sprites to it.
  Most views are one strip, the worst seen eight. A strip costs a walk of what
  is in it, not of the view.
- **Sound effects** stream from `SOUNDS.DAT`, one file for the whole game;
  its directory is the pack's `SNDDIR`. **Music** is `D_<song>.MUS`.
- **Saves** (`sv_save.cpp`) are files in the game's folder: `HEX<slot>.HXS`
  and one `HEX<slot><map>.HXS` for each map of the hub visited; slot 6 is the
  game in play and 7 the one a death goes back to. Structures are written as
  they are in RAM, with a hash of their layout in the header, so a save from a
  build with another layout is not offered.
- **The status bar has a palette of its own**: `CART_SPLIT_WORD` in
  `cart_shared.h` tells `userfw.s` the line to change it on.
- **Not done**: the double sky, the finale's fades and its chess piece by
  class, and the full game's own sounds (the wind).

## MD/Heretic

`GAME=heretic` builds Heretic, whose shareware episode is the third app, in the
same way: `uuid-heretic.txt`, `desc/app-heretic.json`, folder `/heretic`,
`heretic.ini`, `version-heretic.txt`. In C `HERETIC`
is 0 or 1 as `HEXEN` is, and `RAVEN` is 1 for either (and for MD/Strife).

- **The game** is `rp/src/doom/heretic/`, from Chocolate Doom's `src/heretic`,
  and `rp/src/doom/raven/`, which both Raven games are built from: tics, saves,
  menus, automap, the renderer's front end, sound and what of the play code
  Raven left the same. There, `#include "game.h"` picks the game's own header.
  Heretic's `P_*` files are its own, on Hexen's packed structures.
- **Packs** are made by `tools/hereticpack.py`: `E1M1.WHX` to `E1M9.WHX` and
  `TITLE.WHX`, in MD/Hexen's format. `tools/ravenpack.py` has what the pack tools
  share. Heretic's animations, terrain, switches, ambient sounds and what
  a monster drops come from its C source, which the tool reads, so a pack goes
  with the source it was made from. All of them fit without merging colours.
- **Saves** are one file for each slot, `HER<slot>.HXS`, as Heretic never goes
  back to a map.
- **The rules are checked against the original**: feed the WAD's `DEMO1` to
  `DEMO3` to the port as ticcmds (it does not play demos itself), do the same
  with a PC build of Chocolate Heretic (`-timedemo`), and compare a hash of
  every mobj's position, momentum, angle, health and tics, of every sector's
  heights and light, and `prndindex`. They are the same from the first tic to the
  last; do it again after changing play code.
- **Not done**: episodes 2 and 3 (their code is there, but their endings are
  not) and demos.

## MD/Strife

`GAME=strife` builds Strife, from the game's demo, in the same way:
`uuid-strife.txt`, `desc/app-strife.json`, folder `/strife`, `strife.ini`,
`version-strife.txt`. In C `STRIFE` is 0 or 1 as `HEXEN` is; `RAVEN` is 1
for it too, though the game is Rogue's, as it is built from the same
`rp/src/doom/raven/`.

- **The game** is `rp/src/doom/strife/`, from Chocolate Doom's `src/strife`,
  its `P_*` files and status bar on Hexen's packed structures. Chocolate Strife
  does not play the demo, so there is no original to compare it with: the
  demo's conversations are in an older form (ZDoom's `FTeaserSpeech`).
- **Packs** are made by `tools/strifepack.py`: `MAP32.WHX` to `MAP34.WHX` and
  `TITLE.WHX`, and it turns the conversations and what they give and take into
  the full game's. The animations, floors, switches and drops come from the C
  source, as Heretic's do: tables that are only there for the tool are under
  `#if 0`. MAP33, the town, is the one that is tight: it loses frames
  (`TOWN_FRAMES`) and has its colours merged.
- **Two pictures of one name**: `whd_gen` keeps one lump of a name, and in Strife
  three of the weapons shown over the view are frames that also lie on the
  floor, so `strifepack.py` has those under another (`V_`).
- **Conversations** (`p_dialog.cpp`) are read from the pack as they are needed.
  The pictures behind three of them are `M_*.PIC` on the SD card, raw, and are
  read straight to the screen, once: the view and the bar are not drawn while
  one is up (`P_DialogPictureUp`), and what the cursor covers is put back.
  Voices are in `SOUNDS.DAT` after the effects.
- **Keys** are Strife's own (`M_BindStrifeControls`), as its help pages have them.
- **Saves** are `STR<slot>.HXS` and one `STR<slot><map>.HXS` for each map
  visited, like Hexen's.
- **RAM**: MAP33 on the hardest skill takes about 49 KB of the zone, less than
  Hexen's MAP02.
- **Not done**: the full game, demos and the fades between pages.

## Editing guardrails

- **Never modify** `pico-sdk/`, `pico-extras/`, `fatfs-sdk/`, `lib/xpad/` or `emu/emumd/` — they are git submodules pinned to specific upstream revisions, and the build re-pins the first three on every run. To change FatFs configuration, edit `rp/src/ff/ffconf.h`; for EmuMD, change it upstream and update the submodule. `rp/build.sh` runs `git submodule update --init --recursive`, which puts *every* submodule back to the commit the index records, so stage a submodule move (`git add emu/emumd`) before building or the build silently undoes it.
- Don't touch `main.c` for feature work — boot changes go in `emul.c`, game-side changes in `rp/src/doom/md/` (or `doomapp.c` for the test card).
- Match the existing C style (clang-format config in `.clang-format`, clang-tidy in `.clang-tidy` — both wired up via CMake when the binaries are on `PATH`).
- Keep `cart_shared.h` and `main.s` in step: they are the two halves of one layout.

---

## Working style

These behavioral guidelines bias toward caution over speed. For trivial tasks, use judgment.

### 1. Think before coding

Before implementing:
- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them — don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

### 2. Simplicity first

Minimum code that solves the problem. Nothing speculative.
- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask: "Would a senior engineer say this is overcomplicated?" If yes, simplify.

### 3. Surgical changes

Touch only what you must. Clean up only your own mess.
- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it — don't delete it.
- When your changes orphan an import/variable/function, remove it. Don't remove pre-existing dead code unless asked.

The test: every changed line should trace directly to the user's request.

### 4. Goal-driven execution

Define success criteria. Loop until verified.
- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan with a verification check per step.

### 5. No AI attribution

Never add AI-tool attribution to commits, PR descriptions, code comments,
docs, or any other artifact. This means **no**:
- "Generated with Claude Code", "Co-authored by Claude", "Made with ChatGPT",
  or any similar phrasing.
- `Co-Authored-By: Claude …`, `Co-Authored-By: ChatGPT …`, or any other
  AI co-author trailer.
- "AI-assisted", "written with the help of an LLM", etc., as comments or
  changelog entries.

Write the message as the human author. Do not mention AI tools used to
produce the work.

### 6. Copyright headers

Always include the appropriate copyright notice at the top of every source file
that is created or modified in the following format, where `[AUTHOR_NAME]` is
the name of the human author:

```c
/*
 * Copyright (C) 2026 [AUTHOR_NAME]
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

```
