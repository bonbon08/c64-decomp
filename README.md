# c64decomp

**Deutsch** | [English](README.en.md)

Zerlegt C64-Disketten und übersetzt Spiele vom 6510 in native Linux-Programme. Schwesterprojekt von [amiga-decomp](https://github.com/bonbon08/amiga-decomp).

- **Übersetzen:** 6510-Code wird zu C und läuft mit einer eigenen C64-Laufzeit (VIC-II, SID, CIA, 1541). Übersetzung und Interpreter arbeiten taktgleich und lassen sich gegeneinander prüfen.
- **Auffrischen:** höhere Auflösung, Kantenglättung, weiche Farbverläufe, eigene Grafikpakete, mehrere Farbpaletten, 6581- oder 8580-Klang.
- **Spielen:** Startmenü, Weitermachen am letzten Stand, neun Speicherplätze, Controller, Maus, bis zu vier Spieler, auch übers Netzwerk. Ladezeiten werden vorgespult.
- **Zerlegen:** Dateien, Bilder, Zeichen und Sprites (PNG), Assembler-Listing, Pseudo-C über Ghidra, auch aus dem entpackten Speicher eines laufenden Spiels.
- **Musik und Klänge:** Lieder als SID-Datei, WAV und MIDI, einzelne Stimmen, kurze Klänge und Samples.
- **Oberfläche:** Spieleliste, Übersetzen, Starten und Klänge herausholen per Klick.

![Oberfläche](docs/img/gui.png)

> Dieses Projekt enthält **keine Spiele, Disketten oder ROMs**. Du brauchst eigene. Es ist ein inoffizielles Fanprojekt ohne Verbindung zu
> den Rechteinhabern.

## Installation

Linux mit Python ab 3.11. Zum Übersetzen zusätzlich `gcc` und SDL 2, für Programme aus einer einzigen Datei auch `cmake`.

```sh
python3 -m venv .venv
.venv/bin/pip install -e .              # mit Oberfläche: -e '.[gui]'
```

**ROMs sind nötig.** Gefunden werden die eines installierten VICE; sonst `--roms ORDNER` mit `basic.rom`, `kernal.rom`, `char.rom` und `drive.rom`.

## In drei Schritten zum eigenen Programm

```sh
c64decomp port spiel.d64 -o out/port --play              # spielen; dabei wird gelernt, danach übersetzt
out/port/spiel --hd 4 --aa 8                             # übersetztes Spiel starten, F12 = Einstellungen
c64decomp bundle spiel.d64 --learned out/port -o spiel   # alles in eine Datei packen
```

Was beim Spielen nicht erreicht wurde, führt der Interpreter aus. Weitere Läufe mit demselben Ordner ergänzen das Gelernte.

## Dokumentation

| Seite | Inhalt |
|---|---|
| [Spiele nach C übersetzen](docs/GAMES.md) | Übersetzer, Bedienung, Tasten, Optionen, Eingabeskripte |
| [Grafische Oberfläche](docs/GUI.md) | dasselbe ohne Befehlszeile |
| [Pi, RG350M, Switch](docs/DEVICES.md) | Spiele für andere Geräte bauen |
| [Leistungsanzeige und Aufzeichnungen](docs/RECORDING.md) | Bilder je Sekunde, Spiele ohne Video aufzeichnen und abspielen |
| [Bild auffrischen](docs/REMASTER.md) | Auflösung, Glättung, Grafikpakete, Profile |
| [Mods und Spielstände](docs/MODS.md) | Mods benutzen und machen, Spielstände exportieren und importieren |
| [Disketten zerlegen](docs/ANALYSIS.md) | Dateien, Grafik, Assembler |
| [Musik und Klänge](docs/SOUND.md) | SID, WAV, MIDI herausholen |
| [Getestet und Grenzen](docs/COMPATIBILITY.md) | was gemessen wurde, was fehlt |
| [Mitmachen](CONTRIBUTING.md) | Fehlerberichte, Tests |

Meldungen des Programms und das Einstellungsmenü sind deutsch.

## Lizenz und Rechtliches

Copyright © 2026 bonbon08. Der Programmcode steht unter der [GNU GPL, Version 3 oder neuer](LICENSE). Er wird **ohne jede Gewährleistung und Haftung**
bereitgestellt, soweit das Gesetz es zulässt. Fremde Bestandteile und ihre
Lizenzen stehen in [THIRD-PARTY.md](THIRD-PARTY.md).

Die Lizenz gilt nicht für Spiele. Ein gebautes Programm enthält Code und Daten des Spiels und in der Einzeldatei auch die ROMs. Es **darf nicht
weitergegeben werden**; dasselbe gilt für erzeugtes C, herausgeholte Bilder und Musik.
