# c64decomp

[Deutsch](README.md) | **English**

Takes C64 disks apart and translates games from the 6510 into native Linux programs. Sister project of [amiga-decomp](https://github.com/bonbon08/amiga-decomp).

- **Translate:** 6510 code becomes C and runs on its own C64 runtime (VIC-II, SID, CIA, 1541). Translation and interpreter are cycle-identical and can be checked against each other.
- **Refresh:** higher resolution, edge smoothing, scan lines, several palettes, 6581 or 8580 sound.
- **Play:** settings menu, nine save slots, controllers, loading times are fast-forwarded.
- **Take apart:** files, pictures, characters and sprites (PNG), assembler listing, also from the unpacked memory of a running game.
- **Music and sounds:** tunes as SID file, WAV and MIDI, separate voices, short sounds and samples: `c64decomp sound game.d64 -o out/sound --play`.

> This project contains **no games, disks or ROMs**. You need your own. It is an unofficial fan project and not affiliated with the rights holders.

## Installation

Linux with Python 3.11 or later. Translating also needs `gcc` and SDL 2; single-file programs need `cmake` as well.

```sh
python3 -m venv .venv
.venv/bin/pip install -e .
```

**ROMs are required.** Those of an installed VICE are found automatically; otherwise use `--roms FOLDER` with `basic.rom`, `kernal.rom`, `char.rom` and `drive.rom`.

## Three steps to your own program

```sh
c64decomp port game.d64 -o out/port --play              # play; the tool learns, then translates
out/port/game game.d64 --hd 3 --smooth                  # start the translated game, F12 = settings
c64decomp bundle game.d64 --learned out/port -o game    # pack everything into one file
```

Code that was never reached while playing is run by the interpreter. Further runs with the same folder add to what was learned.

## Documentation (German)

[Translating games](docs/GAMES.md) · [Taking disks apart](docs/ANALYSIS.md) · [Music and sounds](docs/SOUND.md) · [Tested, and limits](docs/COMPATIBILITY.md) · [Contributing](CONTRIBUTING.md)

Program messages and the settings menu are in German.

## Licence

Copyright © 2026 bonbon08. The code is licensed under the [GNU GPL, version 3 or later](LICENSE) and comes **without any warranty**. Third-party software used:
[Pillow](https://github.com/python-pillow/Pillow) (MIT-CMU) and [SDL 2](https://github.com/libsdl-org/SDL) (Zlib); `bundle` downloads SDL and links it statically.

The licence does not cover games. A built program contains the game's code and data, and a single-file program also contains the ROMs. **Do not
distribute it**; the same goes for generated C and extracted pictures.
