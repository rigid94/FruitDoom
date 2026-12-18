# Where the engine comes from

| Folder | Source | Licence |
| --- | --- | --- |
| `engine/` | [doomgeneric](https://github.com/ozkl/doomgeneric) at commit `e257a09`, `src/` | GPL-2.0-or-later (COPYING-GPL2.txt) |
| `engine/deh_*.[ch]` | [Chocolate Doom](https://github.com/chocolate-doom/chocolate-doom) 2.2.1, the release closest to doomgeneric's base | GPL-2.0-or-later |
| `music/` (all but the two below) | Chocolate Doom 2.2.1: `opl/` and `src/i_oplmusic.c`, `midifile.[ch]` | GPL-2.0-or-later |
| `music/opl3.[ch]`, `music/wf_rom.h` | Nuked OPL3 as carried by Chocolate Doom master (`a2dfd51`) | LGPL-2.1-or-later |
| `music/opl_phone.c` | FruitDoom: Chocolate Doom's `opl_sdl.c` without SDL | GPL-2.0-or-later |

FruitDoom's changes are marked `FruitDoom` in the code. In short:

- No exit(): errors go to the app (`fd_fatal`), Quit goes back to the app's start screen (`fd_leave`).
- `i_video.c` and `i_input.c` are replaced by `port/engine.c`; sound is `port/mixer.c` plus the OPL music player.
- Old limits raised (visplanes, drawsegs, sprites, openings, intercepts, spechits, switches, buttons, platforms,
  ceilings, adjoining sectors, scrollers), the savegame size limit off, saves written to a new file first.
- DEHACKED on (Freedoom's names and texts), config and saves in the app's folder, save names made by the app,
  a question before a save is overwritten, prompts that name the controller's buttons.
- Music from memory (MUS converted with memio, no temporary files).
- DOS Doom's read past `finetangent` into `finesine` (r_segs.c) made explicit, so it reads the same numbers.
- `D_DoomMain`'s demo name is static (doomgeneric returns from it).
