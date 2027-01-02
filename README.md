# The MD/DOOM Collection

<img alt="The title screens of MD/DOOM, MD/Heretic, MD/Hexen and MD/Strife" src="desc/hero.webp" width="100%" />

The [SidecarTridge Multi-device](https://sidecartridge.com) is brilliant, but can it run DOOM?

[Neil Rackett](https://neilrackett.com/atarist) decided to find out!

## Introduction

DOOM, Heretic, Hexen and Strife running at full speed, in full detail with every sound effect and OPL2 music track on every ST, TT and Falcon.

- **16 colours** on an ST or STE, **256** on a TT or Falcon, and **monochrome** in ST high res
- **Sound effects and OPL2 music together**, through DMA sound if you have it or the YM2149 if you don't
- **Keyboard, mouse, joystick and gamepad** controls, with rumble

| App                      | What you can play              | Play as                 | Saved games | SD card folder | Runs from the desktop as |
| ------------------------ | ------------------------------ | ----------------------- | ----------- | -------------- | ------------------------ |
| [MD/DOOM](#mddoom)       | Shareware episode, nine levels | Doomguy                 | No          | `/doom`        | `MDDOOM.TOS`             |
| [MD/Heretic](#mdheretic) | Shareware episode, nine levels | Corvus                  | Yes         | `/heretic`     | `MDHERTIC.TOS`           |
| [MD/Hexen](#mdhexen)     | Demo, four levels              | Fighter, cleric or mage | Yes         | `/hexen`       | `MDHEXEN.TOS`            |
| [MD/Strife](#mdstrife)   | Demo, three levels             | A mercenary             | Yes         | `/strife`      | `MDSTRIFE.TOS`           |

## MD/DOOM

<img alt="A demon attacks in MD/DOOM" src="desc/action-doom.webp" width="640" />

MD/DOOM brings full speed, full detail, fully playable Doom to your Atari ST via your SidecarT. Fight your way through all nine levels of the shareware episode, Knee-Deep in the Dead, with Doom's own music and sound effects.

What's different from the PC:

- Monsters and things always face you, as their other sides don't fit
- There are no saved games, and no help or credits screens

## MD/Heretic

<img alt="A gargoyle and a golem under fire in MD/Heretic" src="desc/action-heretic.webp" width="640" />

MD/Heretic swaps the shotgun for a crossbow and the demons for gargoyles, golems and undead warriors. Play all nine levels of the shareware episode of Heretic: Shadow of the Serpent Riders, City of the Damned, with artifacts to collect and use, looking up and down, flying, and saved games on your SD card.

What's different from the PC:

- Monsters and things always face you, as their other sides don't fit
- Anything see-through on the PC is drawn as every other pixel
- The status bar's icons for the powers you have (wings and tome) don't spin
- There's no multiplayer, and no demos

## MD/Hexen

<img alt="An ettin raises its mace in MD/Hexen" src="desc/action-hexen.webp" width="640" />

MD/Hexen is everything you love about MD/DOOM, plus magic! Choose a fighter, a cleric or a mage, each with weapons of their own, and play the four levels of the Hexen: Beyond Heretic demo, going back and forth between them to solve their puzzles, with saved games on your SD card.

What's different from the PC (Hexen needs a good deal more memory than Doom, so some of it had to give):

- Monsters and things always face you, and a few long animations (smoke, gibs) have fewer frames
- The busiest levels have some of their wall and floor colours merged
- Anything see-through on the PC is drawn as every other pixel
- Where a level has two skies, one moving over the other, there is one
- The status bar's icons for the powers you have (wings, torch and so on) don't spin
- The pages at the end of the game change without fading
- There's no multiplayer, no demos and no development cheats

## MD/Strife

<img alt="Acolytes close in on a crossbow's electric bolt in MD/Strife" src="desc/action-strife.webp" width="640" />

MD/Strife is the one with people to talk to. Take jobs, buy ammunition and armour, choose what to say and join the Movement against the Order in the three levels of the demo of Strife: Quest for the Sigil, going back and forth between them, with the characters' voices, an inventory and saved games on your SD card.

What's different from the PC:

- Monsters and things always face you
- The town, by far the biggest level, has some of its wall and floor colours merged, and a few long animations have fewer frames
- Anything see-through on the PC is drawn as every other pixel
- Pages and levels change without fading into each other
- There's no multiplayer, and no demos

## Installation

You can install the games from the official [SidecarTridge Multi-device store](https://md-store.sidecartridge.com/#atari-st) using the Booster web app, or manually if you prefer. Either way you'll need to download the level packs from the [releases page](https://neilrackett.com/atarist/md-doom) and copy them to your SD card.

### Manual installation

1. Download the `.uf2`, the `.json` and the level packs of each game you want from the [releases page](https://neilrackett.com/atarist/md-doom). The `.json` has the game's name in it, and the `.uf2` with the same file name goes with it.
2. Copy the `.uf2` and `.json` into the `/apps` folder of your SidecarT's microSD card.
3. Extract the `doom`, `heretic`, `hexen` or `strife` folder from the level packs' `.zip` file and copy it to the root of your SD card.
4. On the Booster screen, press ESC for the app list and select the game.
5. To return to Booster, power on your ST while holding the SELECT button on your SidecarT, or press **B** when you quit the game.

| Files in the folder                  | What they are                                                        |
| ------------------------------------ | -------------------------------------------------------------------- |
| `*.WHX`                              | The levels, with their graphics (and in MD/DOOM their sound effects) |
| `SOUNDS.DAT`                         | Every game's sound effects but MD/DOOM's: without it there are none  |
| `D_*.MUS` and `GENMIDI.OP2`          | The music and its instruments: without them there's none             |
| `M_*.PIC`                            | In MD/Strife, the pictures of some of the people you talk to         |
| `HER*.HXS`, `HEX*.HXS` or `STR*.HXS` | Your saved games in MD/Heretic, MD/Hexen or MD/Strife                |

A new version of MD/Heretic, MD/Hexen or MD/Strife that keeps its saved games differently won't list the old ones, and if the level packs have changed, a level starts afresh with what you were carrying.

### Starting from the desktop

The game starts when you power on your ST, and any key or button skips the nr\_ logo while it does. To boot to the desktop instead, hold either **Shift** key while it powers on, as the boot screen says, or turn **Auto start** off in the [settings](#settings) to go there every time (holding Shift then starts the game). You can then start the game by opening the cartridge icon (the lower-case `c` drive) and running its program, which is how you play with a [gamepad](#using-a-gamepad).

The games need a fixed region of memory for their screens. Started from the desktop, a game checks that nothing else is using it first; if something is (a resident program, a RAM disk), it says so and takes you back to the desktop. Letting it start on its own from the cartridge always works, as it runs before the AUTO folder does.

### Using a gamepad

Gamepads need an [Xpad](https://neilrackett.com/atarist/atarist-xpad) driver that runs from your AUTO folder, such as [COMpad](https://neilrackett.com/atarist/pico-compad)'s `COMPAD.PRG`, and TOS 1.06 or later (or a program that adds a cookie jar to an older one). The driver has to be loaded first, so [start the game from the desktop](#starting-from-the-desktop); with Auto start off, you don't need to hold Shift each time.

The sticks are proportional, and the gamepad rumbles when you fire, land a punch or get hurt, if it can and its driver supports it. On an STE the picture updates up to 25 times a second with a driver loaded, because it needs some of your ST's time too.

## Controls

### In the game

| Action                | Keyboard                                                      | Mouse               | Joystick (port 1) | Xpad gamepad                                 | Xpad without sticks                                               |
| --------------------- | ------------------------------------------------------------- | ------------------- | ----------------- | -------------------------------------------- | ----------------------------------------------------------------- |
| Walk                  | ↑ ↓ or keypad 8, 2                                            | Forwards, backwards | Up, down          | Left stick or d-pad                          | D-pad                                                             |
| Turn                  | ← → or keypad 4, 6                                            | Left, right         | Left, right       | Right stick (or d-pad in Doom)               | D-pad                                                             |
| Strafe                | Hold Alternate                                                | Hold left button    |                   | Left stick                                   | Hold West (X) (Doom)                                              |
| Run                   | Hold Shift                                                    |                     |                   | Left stick all the way, or hold left trigger | Hold North (Y) (Doom), left trigger (the others)                  |
| Fire or attack        | Control                                                       | Right button        | Fire              | Right trigger (or East (B) in Doom)          | South (A)                                                         |
| Use (doors, switches) | Space                                                         |                     |                   | West (X) (or South (A) in Doom, Heretic)     | East (B)                                                          |
| Change weapon         | 1 to 7 (Doom), 1 to 4 (Heretic, Hexen), 1 to 3 and 6 (Strife) |                     |                   | Shoulders or North (Y)                       | Shoulders (Doom), left shoulder (the others), North (Y) (Heretic) |
| Automap               | Tab                                                           |                     |                   | Select                                       | Select                                                            |
| Pause                 | Undo                                                          |                     |                   |                                              |                                                                   |

### More for Heretic and Hexen

| Action                           | Keyboard       | Xpad gamepad      | Xpad without sticks |
| -------------------------------- | -------------- | ----------------- | ------------------- |
| Choose an artifact               | [ and ]        | D-pad left, right | Right shoulder      |
| Use the artifact                 | Return         | East (B)          | West (X)            |
| Jump (Hexen)                     | /              | South (A)         | North (Y)           |
| Look up, down, ahead             | Keypad 3, ., 1 |                   |                     |
| Fly up, down, stop               | Keypad 9, 0, 7 |                   |                     |
| Use a quartz flask               | \\             |                   |                     |
| Use a tome of power (Heretic)    | Backspace      |                   |                     |
| Use a time bomb (Heretic)        | 0              |                   |                     |
| Use an artifact by name (Hexen)  | 5 to 0         |                   |                     |
| Use one of each artifact (Hexen) | Backspace      |                   |                     |

### More for Strife

| Action                          | Keyboard                   | Xpad gamepad        | Xpad without sticks |
| ------------------------------- | -------------------------- | ------------------- | ------------------- |
| Talk to somebody                | Space                      | West (X)            | East (B)            |
| Choose what to say              | ↑ ↓ or 1 to 5, then Return | D-pad and South (A) | D-pad and South (A) |
| Choose an item                  | Insert and Delete          | D-pad left, right   | Right shoulder      |
| Use the item                    | Return                     | East (B)            | West (X)            |
| Drop the item                   | Backspace                  |                     |                     |
| Say what the item is            | Q                          |                     |                     |
| Use a medkit                    | H                          |                     |                     |
| Show your mission               | W                          |                     |                     |
| Show your keys                  | K                          |                     |                     |
| Show your skills and ammunition | Z                          |                     |                     |
| Jump                            | A                          | South (A)           | North (Y)           |
| Look up, down, ahead            | Keypad 9, 3, 1             |                     |                     |
| Electric or poison bolts        | 2 again                    |                     |                     |
| Show the last message again     | /                          |                     |                     |

### Menus and settings

| Action                                              | Keyboard     | Mouse        | Joystick (port 1) | Xpad gamepad           |
| --------------------------------------------------- | ------------ | ------------ | ----------------- | ---------------------- |
| Open or close the menu                              | Esc          |              |                   | Start                  |
| Move, change a setting                              | ↑ ↓ ← →      |              | All directions    | D-pad or left stick    |
| Select, yes                                         | Return, Y    | Right button | Fire              | South (A)              |
| Back, no                                            | Backspace, N |              |                   | East (B)               |
| Save, load (not in Doom)                            | F2, F3       |              |                   |                        |
| Quick-save, quick-load (not in Doom)                | F6, F9       |              |                   |                        |
| Sound volume                                        | F4           |              |                   |                        |
| End game                                            | F7           |              |                   |                        |
| Messages on, off                                    | F8           |              |                   |                        |
| [Settings](#settings)                               | Keypad \*    |              |                   | Select, in the menu    |
| [Screen size](#screen-size)                         | - and +      |              |                   |                        |
| Gamma                                               | Help         |              |                   |                        |
| [Dither](#colours-and-dithering) (Doom and Heretic) | Keypad /     |              |                   |                        |
| [TT's internal speaker](#tt-and-falcon)             | Keypad (     |              |                   |                        |
| Quit                                                | F10          |              |                   |                        |
| Quit: to the desktop                                | Y            | Right button | Fire              | South (A) or North (Y) |
| Quit: to the Booster                                | B            |              |                   | West (X)               |

### Settings

Press keypad \* at any time to open the settings, which are the same in all four games and are remembered:

| Setting    | What it does                                                                                            |
| ---------- | ------------------------------------------------------------------------------------------------------- |
| About      | The version, the credits, and the sound and screen in use                                               |
| Quit       | To the desktop or the Booster                                                                           |
| Auto start | On, the game starts when you power on your ST; off, you go [to the desktop](#starting-from-the-desktop) |
| Timings    | Shows how many frames a second the game is drawing, in the top right corner                             |
| Dither     | How [colours are mixed](#colours-and-dithering) in 16 colours or mono                                   |
| Status bar | On, it is there; off, the game has the [whole screen](#screen-size)                                     |
| TT speaker | Turns a [TT's internal speaker](#tt-and-falcon) on or off                                               |

↑ and ↓ move, ← and → change a setting, and Esc or keypad \* closes the box. You only see the settings that your machine has a use for.

## Picture and sound

### Colours and dithering

On an ST or STE the palette is adaptive: it picks the 16 colours for each frame from what is on screen. Dark corridors get dark shades and brown rooms get browns, so there is less dither and less colour cast than with a fixed palette. Shades in between are mixed from up to three of them. The status bar gets 16 colours of its own as well, switched in part-way down the screen.

You can choose how they are mixed in the [settings](#settings), or with keypad / in Doom and Heretic: nearest colour, 2×2 Bayer, 4×4 Bayer (default), blue noise, and checkerboard (each colour is one of the 16, or two of them half and half, nothing in between).

### Screen size

There are two: the view with the status bar, or the whole 320×200 for the game without it, exactly as the originals did at their largest setting. Use the - and + keys or the [settings](#settings), and your choice is remembered. The sizes in between are not available, because this renderer cannot draw a narrower view.

### Mono monitors

On a mono monitor (the SM124, or anything else in ST high res) the games run in black and white at 640×400. Every pixel becomes a 2×2 block, but the dither works at the full resolution, so its pattern is twice as fine as the picture. You have the same dither options. A mono screen refreshes at 71 Hz and copying a whole screen takes longer than one of those, so the picture updates every other refresh: about 36 times a second, which is still more often than the game itself moves on (35).

### TT and Falcon

On a TT or a Falcon with a colour monitor you get the games' own 256 colours, with no dithering: TT Low on a TT, and the Falcon's 256-colour mode at 320×240 on a VGA monitor or 320×200 on an RGB monitor or a TV. A 256-colour screen is twice the size of a 16-colour one, so each frame reaches your machine in two halves and the frame rate is lower than in 16 colours. On a mono monitor both machines use the mono picture as above.

A TT's internal speaker is off until you turn it on, with keypad ( or in the [settings](#settings), and your choice is remembered. TOS's setting comes back when you leave.

### Music and sound effects

The games play their music the way a PC with an AdLib or Sound Blaster did: the cartridge synthesises an OPL2 FM chip, with the game's own instruments, and mixes it with the sound effects, so your ST plays both together. The songs sit on your SD card next to the level packs, so they cost the game no flash.

On an STE, or any other machine with DMA sound, both play through the DMA chip. A plain ST plays them through its YM2149, which manages a rougher version.

## Hardware requirements

- [SidecarTridge Multi-device](https://sidecartridge.com) (RP2040-based ROM cartridge emulator)
- Atari ST, STE, Mega ST, Mega STE, TT or Falcon, with a colour monitor or a mono one such as the SM124
- A microSD card for the level packs (and the music)
- Raspberry Pi Debug Probe or Picoprobe for flashing/debugging (optional, for development)

## Level packs

Your SidecarT has only got 1,152KB available for both code and data, and the smallest we can compress Doom's shareware WAD to is 1,758KB, so the games load level packs one at a time (maximum ~768KB each), which contain just the map, sprites, textures, flats and sounds needed. MD/Hexen has one for each level and class, and all but MD/DOOM keep their sound effects in a file of their own.

The releases page has them ready made, but if you'd like to build them yourself, `make packs` does it all: it downloads the shareware or demo version of the game and the source of rp2040-doom's `whd_gen` (all pinned, in `tools/build_data.sh`), builds the packs and the music, and zips them as the release ships them. You'll need git, cmake, a C++ compiler and Python 3, and for Heretic `bsdtar` (macOS has it; on Linux it is in `libarchive-tools`).

```bash
make packs                 # dist/doom/mddoom-level-packs.zip
make packs GAME=heretic    # dist/heretic/mdheretic-level-packs.zip
make packs GAME=hexen      # dist/hexen/mdhexen-level-packs.zip
make packs GAME=strife     # dist/strife/mdstrife-level-packs.zip
```

### Using another WAD

For Doom, by hand:

```bash
git clone --depth 1 https://github.com/kilograham/rp2040-doom /tmp/rp2040-doom
cmake -S tools/whd_gen -B build/whd_gen -DRP2040_DOOM_SRC=/tmp/rp2040-doom/src
cmake --build build/whd_gen
python3 tools/levelpack.py DOOM1.WAD packs --doom-src rp/src/doom/doom \
    --whd-gen build/whd_gen/whd_gen --no-ui --no-rotations --sfx-rate 5000
```

`levelpack.py` will report every pack's size against the budget, and writes the music files as well (`--no-music` leaves them out). To make just the music, for level packs you already have:

```bash
python3 tools/levelpack.py DOOM1.WAD packs --doom-src rp/src/doom/doom --maps none
```

For Hexen, once `make packs GAME=hexen` has built `whd_gen`:

```bash
python3 tools/hexenpack.py HEXEN.WAD packs --hexen-src rp/src/doom/hexen \
    --whd-gen build/data/whd_gen/whd_gen_hexen
```

It says which packs are too big, if any are. Either way, copy everything it makes into the game's folder on your SD card.

## How it works

The RP2040 runs the game on Core 0 at 400 MHz, rendering 320x200 bytes of palette indices. After every frame both cores map those through a 16-colour dither lookup and pack the ST's four bitplanes straight into the cartridge framebuffer, in the m68k's slack between one blit and the next; the m68k blits that to the ST screen every VBL. On a mono monitor the same 32,000 bytes hold a 640x400 one-bit picture instead, dithered at the full resolution, and the m68k copies it in two halves over two of the mono screen's 71 Hz VBLs. An ST without DMA sound copies in two halves too, as playing the sound effects on the YM2149 leaves too little of each VBL for the whole copy, so it shows up to 25 frames a second; so does an STE with a gamepad driver loaded, for the same reason. Sound effects are mixed from a timer interrupt in step with the ST's VBL, so audio keeps up however long a frame takes. The same interrupt steps the music, read from the SD card a block at a time, and hands the m68k the YM2149's registers to write each VBL. Input, the palette and sound ride the cartridge bus in both directions. The right mouse button is fire because an ST wires it and the joystick's fire button together, so a joystick could not shoot otherwise.

```
IKBD keys + joystick       ──$FB82xx──►  demux → game events
Xpad gamepad               ──$FB96xx──►  sticks, then buttons at $FB88xx and $FB8Axx
gamepad's motors           ◄──$FA4028──  rumble, as you fire or get hurt
Sound chip report (_SND)   ──$FB86xx──►  picks STE DMA or YM2149
Display report (mono?)     ──$FB90xx──►  picks 16 colours or 640x400 mono
Screen: blit + page flip   ◄──$FA8300──  256 → 16 colours + c2p, both cores
Palette: 16 shifter words  ◄──$FA4040──  chosen for each frame
Sound: DMA refill or YM    ◄──$FA4100──  8-channel sfx + OPL2 music on Core 1
```

## Building

Clone with `--recursive`, or run `git submodule update --init --recursive` before the first build.

```bash
# Production builds (pico_w) of all four games
make

# Just one of them
make doom
make heretic
make hexen
make strife

# Debug build (bumps the patch version)
make debug

# Open a UART console on the debug probe
make uart
```

Each game is built in its own folder, and `make debug`, `make packs` and `make emu` are for MD/DOOM unless you say otherwise:

| Game       | Say            | Built in       | UUID from                                    |
| ---------- | -------------- | -------------- | -------------------------------------------- |
| MD/DOOM    |                | `dist/doom`    | `uuid-doom.txt` or `APP_UUID_KEY`            |
| MD/Heretic | `GAME=heretic` | `dist/heretic` | `uuid-heretic.txt` or `HERETIC_APP_UUID_KEY` |
| MD/Hexen   | `GAME=hexen`   | `dist/hexen`   | `uuid-hexen.txt` or `HEXEN_APP_UUID_KEY`     |
| MD/Strife  | `GAME=strife`  | `dist/strife`  | `uuid-strife.txt` or `STRIFE_APP_UUID_KEY`   |

For example, `make debug GAME=heretic`.

Flash and RAM are both nearly full; `AGENTS.md` has the budgets, the architecture notes and the improvements backlog.

### Running it on your computer

You can also run the games on your Mac or Linux PC, no SidecarT required, using [EmuMD](https://neilrackett.com/atarist/emumd) in the `emu/emumd` submodule. It builds the firmware for your computer and runs it in a version of [Hatari](https://www.hatari-emu.org) with a Multi-device on its cartridge port, with a folder standing in for the microSD card. You'll need the tools in [EmuMD's README](https://neilrackett.com/atarist/emumd#getting-started) and the [level packs](#level-packs) in the game's folder in `emu/sd` (`emu/sd/doom`, say), then:

```bash
emu/emumd/tools/mdfw hatari            # once: builds EmuMD's Hatari, downloads EmuTOS
make emu                               # builds and runs MD/DOOM in Hatari
make emu GAME=heretic                  # builds and runs MD/Heretic
make emu GAME=hexen                    # builds and runs MD/Hexen
make emu GAME=strife                   # builds and runs MD/Strife
make emu MONO=1                        # MD/DOOM on a mono monitor
make emu RECORD=doom.avi               # records picture and sound until you quit
make emu-tt                            # MD/DOOM on a TT, in 256 colours
```

EmuMD boots EmuTOS unless you give it another TOS image with `TOS=/path/to/tos.img`. A TT needs EmuTOS's 512k image, which `make emu-tt` downloads the first time; `RECORD=` and `TOS=` work with it too.

To record only part of a session, press Cmd+A (AltGr+A on Linux) to start and stop instead. QuickTime can't play the AVI that Hatari makes, but VLC can, and `ffmpeg -i doom.avi doom.mp4` converts it.

Add `-V` to `emu/emumd/tools/mdfw run` to see the firmware's debug output, including the 64-frame timing line. It's great for testing the game and the code that talks to the ST, but the emulated Multi-device has all the speed and memory it wants, so timing, tearing and running out of memory still need real hardware.

For more on coding for the SidecarT, [the docs are here](https://docs.sidecartridge.com/sidecartridge-multidevice/programming/).

## Thanks

- Graham Sanderson, for [rp2040-doom](https://github.com/kilograham/rp2040-doom), whose engine and renderer made all of this possible
- The [Chocolate Doom](https://github.com/chocolate-doom/chocolate-doom) team, whose Heretic, Hexen and Strife ours are based on

## License

Source code is licensed under the GNU General Public License v3.0. See [LICENSE](LICENSE) for the full text. The vendored engine and games (`rp/src/doom/`) keep their own licences: GPLv2 for the Chocolate Doom code and BSD-3-Clause for the RP2040-specific parts, with the files altered for this port marked as such. [Xpad](https://neilrackett.com/atarist/atarist-xpad), included as the `lib/xpad` submodule, is BSD-2-Clause.

No game data is included in this repository. Doom is a trademark of id Software, and Heretic, Hexen and Strife are trademarks of their respective owners.
