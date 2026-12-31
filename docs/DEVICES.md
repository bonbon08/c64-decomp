# Raspberry Pi, RG350M und Nintendo Switch

[English](DEVICES.en.md)

`bundle` baut mit `--target` für ein anderes Gerät. Gelernt wird wie immer am PC.

```
c64decomp bundle spiel.d64 --learned out/port -o Spiel --target pi        →  Spiel_pi
c64decomp bundle spiel.d64 --learned out/port -o Spiel --target rg350     →  Spiel.opk
c64decomp bundle spiel.d64 --learned out/port -o Spiel --target switch    →  Spiel.nro
```

Die Werkzeuge holt das Programm beim ersten Mal selbst nach `~/.cache/c64decomp/geraete/`.

| Gerät | Voraussetzung auf dem PC | Auf dem Gerät |
|---|---|---|
| Raspberry Pi, 32 Bit | `clang`, `lld` | Raspberry Pi OS ab Bullseye, `sudo apt install libsdl2-2.0-0`. Läuft vom ersten Pi an (ARMv6). Datei ausführbar machen und starten |
| RG350M | `squashfs-tools` | OpenDingux. Datei nach `/media/sdcard/apps` oder `/media/data/apps` kopieren |
| Nintendo Switch | devkitPro mit `switch-dev` und `switch-sdl2`, oder Docker mit `devkitpro/devkita64` | Konsole mit Homebrew. Datei nach `/switch` auf der Speicherkarte kopieren, im Homebrew-Menü starten; am besten nicht aus dem Album, dort ist der Speicher knapp |

## Bedienung

| | RG350M | Switch |
|---|---|---|
| Menü | Start | + |
| Feuer | A | B oder Y |
| Hoch (Springen) | B | A |
| Leertaste | X | X |
| F1 | Y | − |
| RUN/STOP | Select | im Menü |
| Zeitraffer, Dauerfeuer | L1, R1 | L, R |
| Stand sichern, laden | L2, R2 | im Menü |

F-Tasten, Ziffern und Buchstaben schickt im Menü „C64-Taste drücken“ ans Spiel: mit links und rechts wählen, dann bestätigen. Alles lässt sich umbelegen.

Schafft das Gerät keine 50 Bilder je Sekunde, lässt das Programm Bilder aus, statt das Spiel zu bremsen. Vergrößerung, Glättung und Bildschirmzeilen sind für die schwachen Geräte zu teuer; auf dem RG350M sind sie immer aus und fehlen im Menü.

Im Menü der Switch bestätigt A, und B geht zurück. Das Bild füllt dort immer den Bildschirm, in der Hand wie am Fernseher; „Vollbild“ gibt es nicht.

## Spielstände

Speicherstände sind auf allen Geräten gleich aufgebaut. „Export und Import“ im Startmenü (siehe [Mods und Spielstände](MODS.md)) bringt sie vom PC aufs Gerät und zurück.
Die ZIP-Datei liegt auf der Switch unter `/switch/c64decomp/`, auf dem RG350M im eigenen Ordner (`HOME`). Dort hinein kommt auch eine Datei zum Importieren.

## Grenzen

- Weiterlernen geht nur auf dem Pi, wenn dort `python3` und `gcc` installiert sind. Auf RG350M und Switch bleibt der Rest beim Interpreter.
- Geprüft ist der RG350M mit QEMU und den Bibliotheken des Geräts: gleiche Bilder, gleiche Speicherstände und Aufzeichnungen wie am PC. Das Tempo sagt QEMU nicht voraus. Die Fassung für den Pi ist wie in den Schwesterprojekten gebaut, hier aber ungeprüft.
- Auf echten Geräten ist diese Fassung noch nicht ausprobiert, die für die Switch nur gebaut. Steuerung und Bildgröße der Switch arbeiten wie im Schwesterprojekt [gba-decomp](https://github.com/bonbon08/gba-decomp), das auf einer echten Konsole läuft. Rückmeldungen sind willkommen.
