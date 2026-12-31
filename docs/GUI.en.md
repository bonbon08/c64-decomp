# Graphical interface

[Deutsch](GUI.md) | **English** · [Back to the README](../README.en.md)

```sh
.venv/bin/pip install -e '.[gui]'      # once, fetches PySide6
c64decomp gui [game.d64 ...]
```

![c64decomp window](img/gui.png)

The game list is on the left. Add games with "Hinzufügen …" or drop them into the window. Files that differ only in "Disk 1" or "Side B" become one
game. Double-click a translated game to start it. The interface is in German.

| Page | Content |
|---|---|
| Spielen und übersetzen | learn and translate, choose picture options, start, pack everything into one program file |
| Klänge | music and effects as SID, WAV and MIDI, with playback |
| Grafikpaket | record graphics, upscale them, build a pack |
| Zerlegen | files, pictures, assembler, graphics in memory and pseudo-C, with preview |

"Programmdatei bauen …" can also build for [another device](DEVICES.en.md). [Performance display and recording](RECORDING.en.md) are off by default.

- Every game gets a folder below `~/c64decomp/`, which can be changed at the bottom left or with `--ordner`. "Aus Liste nehmen" removes only the list entry.
- "Übersetzen" (translate) translates everything learned so far without a new run, for example after a cancelled one. Without any run it first learns briefly without a window. After learning, translation happens by itself.
- The log at the bottom shows the commands that were run. "Abbrechen" also stops the game and the compiler.
- **While learning, close the game window instead of pressing "Abbrechen"**, otherwise the run is lost.
- Command line only: `disasm`, `gfx`, `view`, input scripts and your own profiles.
