# MD/Hexen

<img alt="Can it run Hexen?" src="desc/md-hexen.webp" width="640" />

Microfirmware for the [SidecarTridge Multi-device](https://sidecartridge.com) by [Neil Rackett](https://neilrackett.com/atarist)

## Introduction

The SidecarTridge Multi-device can run DOOM, but can it run Hexen?

MD/Hexen brings Hexen: Beyond Heretic to your Atari ST via your SidecarT, in 16 colours on a colour monitor, in Hexen's own 256 colours on a TT or a Falcon, or in 640×400 on a mono monitor like the SM124. Pick a fighter, a cleric or a mage and play the four levels of the demo, with saved games on your SD card and gamepad support. Sound effects and OPL2 music play together, through the STE DMA chip if you have one or the YM2149 if you don't.

It is an app of its own, built from the same repository as [MD/DOOM](README.md), and you can have both installed.

A big thanks to Graham Sanderson for [rp2040-doom](https://github.com/kilograham/rp2040-doom), whose renderer draws Hexen here too, and to the [Chocolate Doom](https://github.com/chocolate-doom/chocolate-doom) team, whose Hexen this is built from.

## Installation

1. Download MD/Hexen's `.uf2` and `.json` and `mdhexen-level-packs.zip` from the [releases page](https://github.com/neilrackett/md-doom/releases). It is on the same page as MD/DOOM: the `.json` with `"name": "MD/Hexen"` in it, and the `.uf2` of the same name, are the ones.
2. Copy the `.uf2` and `.json` into the `/apps` folder of your SidecarT's microSD card, and extract the level packs into a `/hexen` folder: the `.WHX` files, `SOUNDS.DAT`, the `D_*.MUS` files and `GENMIDI.OP2`. Without `SOUNDS.DAT` there are no sound effects, and without the last two no music.
3. On the Booster screen, press ESC for the app list and select MD/Hexen.

Starting it from the desktop (**MDHEXEN.TOS**), going back to Booster and quitting work as they do in MD/DOOM.

Your saved games go in the `/hexen` folder too. A new version of MD/Hexen that keeps its games differently won't list the old ones, and if the level packs have changed, a map starts afresh with what you were carrying.

## Controls

They are the original PC game's:

| Key                              | Action                                                                |
| -------------------------------- | --------------------------------------------------------------------- |
| ↑ ↓ ← →                          | Move and turn (the keypad's 8, 2, 4 and 6 work too)                   |
| Control                          | Attack                                                                |
| Space                            | Use (doors, switches)                                                 |
| /                                | Jump                                                                  |
| Alternate                        | Strafe                                                                |
| Shift                            | Run                                                                   |
| 1 to 4                           | Weapons                                                               |
| [ and ]                          | Choose an artifact                                                    |
| Return                           | Use the artifact                                                      |
| \\                               | Use a quartz flask                                                    |
| 5 to 0                           | Use an artifact by name, 0 the flechette; Backspace uses one of each  |
| Keypad 3, keypad . and keypad 1  | Look up, down and straight ahead (Delete looks down too)              |
| Keypad 9, keypad 0 and keypad 7  | Fly up, down and stop flying (as Insert and Clr Home do)              |
| Tab                              | Automap                                                               |
| Esc                              | Menu                                                                  |
| F2, F3, F6, F9                   | Save, load, quick-save, quick-load                                    |
| F10                              | Quit                                                                  |
| Help                             | Gamma                                                                 |
| Undo                             | Pause                                                                 |
| - and +                          | Screen size: the view with the status bar, or the full screen         |
| Keypad \*                        | Cycle through the dither options                                      |

The mouse and joystick work as in MD/DOOM. On a gamepad with sticks the d-pad chooses an artifact and East uses it, South jumps and West is use; the rest is as in MD/DOOM.

## What is different from the PC

Hexen needs a good deal more memory than Doom, so some of it had to give:

- Monsters and things always face you; their other sides are not in the packs. A few long animations (smoke, gibs) have fewer frames.
- The busiest maps have some of their wall and floor colours merged.
- What is see-through on the PC is drawn as every other pixel here.
- Where a map has two skies, one moving over the other, there is one.
- The status bar's icons for the powers you have (wings, torch and so on) don't spin.
- The pages at the end of the game change without fading.
- No multiplayer, demos or development cheats.

## Building it

`make hexen` builds the firmware, in `dist/hexen` (`make` builds both games). Everything else that builds MD/DOOM builds MD/Hexen with `HEXEN=1`:

```bash
make hexen            # the same as HEXEN=1 make build
HEXEN=1 make debug
HEXEN=1 make packs    # dist/hexen/mdhexen-level-packs.zip
HEXEN=1 make emu      # runs it in Hatari, with the packs in emu/sd/hexen
```

Its UUID comes from `uuid-hexen.txt` or `HEXEN_APP_UUID_KEY`. `make packs` downloads the demo (id's `hexndemo.zip`, from the idgames archive) and the source of `whd_gen`, both pinned in `tools/build_data.sh`. To try another `HEXEN.WAD`, once `make packs` has built `whd_gen`:

```bash
python3 tools/hexenpack.py HEXEN.WAD packs --hexen-src rp/src/doom/hexen \
    --whd-gen build/data/whd_gen/whd_gen_hexen
```

It says which packs are too big, if any are.
