# Raspberry Pi, RG350M and Nintendo Switch

[Deutsch](DEVICES.md)

`bundle` builds for another device with `--target`. Learning still happens on the PC.

```
c64decomp bundle game.d64 --learned out/port -o Game --target pi        →  Game_pi
c64decomp bundle game.d64 --learned out/port -o Game --target rg350     →  Game.opk
c64decomp bundle game.d64 --learned out/port -o Game --target switch    →  Game.nro
```

The first time, the program fetches the tools itself into `~/.cache/c64decomp/geraete/`.

| Device | Needed on the PC | On the device |
|---|---|---|
| Raspberry Pi, 32 bit | `clang`, `lld` | Raspberry Pi OS Bullseye or newer, `sudo apt install libsdl2-2.0-0`. Works from the first Pi on (ARMv6). Make the file executable and run it |
| RG350M | `squashfs-tools` | OpenDingux. Copy the file to `/media/sdcard/apps` or `/media/data/apps` |
| Nintendo Switch | devkitPro with `switch-dev` and `switch-sdl2`, or Docker with `devkitpro/devkita64` | Console with homebrew. Copy the file to `/switch` on the SD card and start it from the homebrew menu; better not through the album, which leaves little memory |

## Controls

| | RG350M | Switch |
|---|---|---|
| Menu | Start | + |
| Fire | A | B or Y |
| Up (jump) | B | A |
| Space | X | X |
| F1 | Y | − |
| RUN/STOP | Select | in the menu |
| Fast forward, autofire | L1, R1 | L, R |
| Save, load state | L2, R2 | in the menu |

"C64-Taste drücken" in the menu sends F keys, digits and letters to the game: choose with left and right, then confirm. Everything can be remapped.

If the device cannot draw 50 frames per second, the program drops frames instead of slowing the game down. Upscaling, smoothing and scan lines cost too much on the weak devices; on the RG350M they are always off and missing from the menu.

In the menu on the Switch, A confirms and B goes back. The picture always fills the screen there, handheld or on a TV; there is no fullscreen setting.

## Saves

Save states have the same format on all devices. "Export und Import" in the start menu (see [Mods and saves](MODS.en.md)) moves them from the PC to the device and back.
The ZIP file is in `/switch/c64decomp/` on the Switch and in the home folder (`HOME`) on the RG350M. Put files to import in the same place.

## Limits

- Keep learning only works on the Pi, if `python3` and `gcc` are installed there. On the RG350M and Switch the rest stays with the interpreter.
- The RG350M was checked with QEMU and the libraries of the device: same pictures, save states and recordings as on the PC. QEMU says nothing about the speed. The Pi build works as in the sister projects but is unchecked here.
- This version has not been tried on real devices yet, and the Switch one was only built. Controls and picture size on the Switch work as in the sister project [gba-decomp](https://github.com/bonbon08/gba-decomp), which runs on a real console. Feedback is welcome.
