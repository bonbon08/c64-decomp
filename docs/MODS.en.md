# Mods and moving saves

[Deutsch](MODS.md) | **English** · [Back to the README](../README.en.md)

## Exporting and importing saves

Start menu → "Export und Import". "Exportieren" writes a ZIP file to your downloads folder. It holds the save slots, the "Weitermachen" (resume) state
and everything the game itself saved to disk. On the other computer, put the file into the downloads folder and choose "Importieren", or drop it onto the start menu.

- Existing saves are backed up before every import: `~/.local/share/c64decomp/ID.sicherung-DATE.zip`. That file can be imported the same way.
- Slots with the same number are replaced, others stay. Disks the game has written to are replaced as a whole.
- Only saves of the same medium and a matching program version are accepted. Save slots contain the game's memory: do not publish them.
- Without a window: `game --export-saves saves.zip`, `game --import-saves saves.zip`.

## Using mods

Drop a folder or ZIP onto the start menu, or run `game --install-mod my_mod.zip`. On the "Mods" page, Enter switches a mod on or off; the game reloads
when you leave the page. Mods live in `~/.local/share/c64decomp/mods/ID/`. If mods conflict, the alphabetically last folder wins. `--no-mods` starts
without any, `--mod FOLDER` tries one out.

The program and the media stay unchanged. Changes to disks often take effect only in a newly started game, because a save state contains what was already
loaded. In network play, everybody needs the same mods. Mods contain no programs for your computer, only data for the emulated game.

## Making mods

```
my_mod/
  mod.txt         required
  *.patch         changes to disks, tapes or programs
  pack.bin        graphics pack
```

`c64decomp mod my_mod --medium original.d64 --name "My mod"` creates the folder, `c64decomp mod my_mod --zip` packs it.

**mod.txt**: one entry per line, numbers in hexadecimal, `#` starts a comment.

| Line | Effect |
|---|---|
| `name Endless lives` | name in the menu |
| `info Lives stay at 9` | shown when switching it on |
| `id 8832f24ffdd027f1` | ID of the first medium, several lines for several versions; without it the mod applies everywhere |
| `poke c0a1 09` | writes these bytes to RAM every frame |
| `poke c0a1 09 wenn 0400 4ef9` | only while these bytes are at the second address (`wenn` = if) |
| `patch 5a3c ce20d0 eaeaea` | replaces OLD with NEW as soon as OLD is there; good for program code |

At most 64 bytes per line. To find addresses, save the memory at two moments with `--dump FILE` and compare. The bytes always go to RAM, never to the
registers of the graphics and sound chips.

**Media:** change a copy of the image with any tool (same size), then run `c64decomp mod my_mod --medium original.d64 --changed changed.d64`. The file
contains only the changed bytes, not the game. This works with D64, G64, T64 and PRG. For several media, repeat both options in the same order.

**Graphics:** see [Refreshing the picture](REMASTER.en.md#graphics-packs); put the finished pack into the mod as `pack.bin`. It replaces a built-in one.

**Sounds** cannot be swapped for WAV files as in amiga-decomp: the C64 does not play sound files, a program drives the sound chip.

Share only your own content, no files from the game.
