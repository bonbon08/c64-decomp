# Refreshing the picture

[Deutsch](REMASTER.md) | **English** · [Back to the README](../README.en.md)

```sh
game game.d64 --hd 4 --aa 8 --blend
```

`--hd` scales up, `--aa` rounds off stair-stepped edges, `--blend` turns horizontal colour bars into soft gradients, `--crt` draws scan lines.
None of this changes how the game runs. Everything is also in the settings (F12); choices made there take precedence over start options.

## Graphics packs

```sh
game game.d64 --dump-gfx recording.bin                 # play; characters and sprites that appear are recorded
c64decomp pack recording.bin -o images                 # images/orig, and enlarged versions in images/hd
c64decomp pack --hd images/hd -o pack.bin              # pack them after editing
game game.d64 --hd 4 --pack pack.bin
```

Edit the images in `hd` with any paint program; keep names and sizes. `pack recording.bin --auto -o pack.bin` skips the editing. **Without manual work,
`--aa` usually looks better:** the C64 builds pictures from cells of 8×8 pixels, and cells enlarged one by one show fine seams at their edges.
Each colour combination of a cell is a separate image.

## Profiles

A profile describes a game: name, controls and things that should happen by themselves. `--profile FILE` loads it, `bundle --profile` packs it.

```
name My game
info Fire starts
port 1
players 2
input joystick
variant TRAINER|With trainer
hint C010 55 Insert disk 2
press C010 55 fire1 100
insert C010 55 2 50
```

`hint`, `press` and `insert` apply while the given bytes are at the address: show a hint, press fire or a key, change the disk; the last number is the
wait in frames. `input` knows `joystick`, `mouse` and `keys`; `sid` takes 6581 or 8580. No profiles are included.

`bundle --demo input.txt` plays an input script behind the start menu. The lines `900 start` and `3000 end` set where it begins and ends.
