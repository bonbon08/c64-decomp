# Third-party material

c64decomp itself is licensed under GPL-3.0-or-later (see [LICENSE](LICENSE)).

## Included in this repository

| What | Origin | Licence |
|---|---|---|
| `c64decomp/runtime/font.h` (menu font) | rendered from DejaVu Sans Mono by `tools/make_font.py` | Bitstream Vera / Arev, [text](LICENSES/DejaVu.txt) |

Parts of the runtime and the graphical interface come from [amiga-decomp](https://github.com/bonbon08/amiga-decomp) (same author, same licence).

## Used, but not included

| What | Purpose | Licence |
|---|---|---|
| [Pillow](https://github.com/python-pillow/Pillow) | images | MIT-CMU |
| [SDL 2](https://github.com/libsdl-org/SDL) | window, sound and input of built programs; `bundle` downloads and links it statically | Zlib |
| [PySide6 / Qt](https://doc.qt.io/qtforpython-6/) | optional: graphical interface | LGPL-3.0 |
| [Ghidra](https://github.com/NationalSecurityAgency/ghidra) | optional: pseudo-C | Apache-2.0 |

## Not included and not covered

No games, disk images, ROMs or data taken from them. A program built from a disk contains the work of that game's authors. The licence of this
project does not give you any right to it: keep such programs to yourself. Commodore, C64 and the names of games belong to their owners.
This project is not affiliated with them.
