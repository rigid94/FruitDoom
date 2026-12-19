# FruitDoom

Doom on the GTA VI phone, as a [FruitBasket](https://github.com/hadobedo/FruitBasket) app. It ships with
[Freedoom: Phase 1](https://freedoom.github.io/): four free episodes, 36 levels, with sound effects and music.

Unofficial. Not made by or connected to id Software, ZeniMax, Bethesda or Rockstar Games. The Freedoom project does
not endorse this app.

## Playing

| Button | In the game | In menus |
| --- | --- | --- |
| D-pad | Forward, back, turn | Move |
| Cross | Fire | Choose |
| Square | Open doors, use switches | |
| L1 / R1 | Step left / right | |
| Triangle / R3 | Next / previous weapon | |
| L3 | Map | |
| Circle, Options | Doom's menu | Back |

- Settings swaps Cross and Square, turns always-run off, and picks where the sound plays (TV, controller, both).
  Volumes are in Doom's own menu.
- Quit in Doom's menu goes back to FruitDoom's start screen. Circle leaves the app from there.
- Put the phone away and the game stops and saves. Back on the phone, Doom's menu is open, so nothing shoots you
  while you look.
- **GTA does not pause.** Your character can still be attacked while you play.
- Resume on the start screen goes on from the autosave, which is written at the start of every level and whenever
  the phone is put away. Doom's own six save slots work too.

### Your own WAD

Copy a Doom IWAD you own to `/data/fruitbasket/apps/fruitdoom/wads/` (FTP) and pick it under Choose game. Freedoom:
Phase 2 (`freedoom2.wad`) works the same way. Saves are kept per game. Add-ons (PWADs) are not supported yet.
FruitDoom never downloads or includes commercial WADs.

## Building

In WSL (Ubuntu 24.04 with clang 18, python3-pil, python3-numpy, the
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) in `/opt/ps5-payload-sdk`), with FruitBasket v0.3.4's
source next to this folder (`fruitbasket-v0.3.4-official`, or set `FRUITBASKET`):

```sh
sh wsl-build.sh test release check
```

- `make test`: every Phase 1 level for 30 seconds with made-up input under AddressSanitizer and UBSan, Freedoom's
  demos twice, the pad, saves, WAD checks, and the app on the SDK's desktop phone with the real engine. Screens land
  in `build/test/app/test-*.png`.
- `make release`: `build/install-fruitdoom.elf`, the installer (about 11.6 MB: Freedoom travels compressed inside the
  app and is unpacked to `wads/` on the first start, checked by SHA-256).
- Freedoom 0.13.0 is downloaded by `tools/fetch_freedoom.py` and checked against pinned hashes.

## Licences

FruitDoom is GPL-3.0-or-later (LICENSE). The engine is doomgeneric and Chocolate Doom (GPL-2.0-or-later), the music
chip Nuked OPL3 (LGPL-2.1-or-later): see `engine/UPSTREAM.md`. The drawing code and letters come from FruitScape
(Aileron, SIL OFL 1.1). Freedoom is BSD 3-clause: `freedoom/COPYING.txt`, `freedoom/CREDITS.txt`,
`freedoom/CREDITS-MUSIC.txt`; the app writes the same files into its folder. "Doom" is a trademark of its owner.
