# Mods und Spielstände mitnehmen

**Deutsch** | [English](MODS.en.md) · [Zurück zur README](../README.md)

## Spielstände exportieren und importieren

Startmenü → „Export und Import“. „Exportieren“ schreibt eine ZIP-Datei in den Ordner für Downloads. Sie enthält die Speicherplätze, den Stand von
„Weitermachen“ und alles, was das Spiel selbst auf Diskette gespeichert hat. Auf dem anderen Rechner die Datei in den Downloads-Ordner legen und
„Importieren“ wählen oder sie ins Startmenü ziehen.

- Vor jedem Import wird das Vorhandene gesichert: `~/.local/share/c64decomp/KENNUNG.sicherung-DATUM.zip`. Diese Datei lässt sich genauso wieder importieren.
- Gleich nummerierte Speicherplätze werden ersetzt, andere bleiben. Beschriebene Disketten werden als Ganzes ersetzt.
- Angenommen werden nur Stände desselben Mediums und einer passenden Programmfassung. Speicherplätze enthalten den Arbeitsspeicher des Spiels: nicht veröffentlichen.
- Ohne Fenster: `spiel --export-saves stand.zip`, `spiel --import-saves stand.zip`.

## Mods benutzen

Ordner oder ZIP ins Startmenü ziehen, oder `spiel --install-mod mein_mod.zip`. Unter „Mods“ schaltet Enter jeden Mod an oder aus; beim Verlassen der
Seite lädt das Spiel neu. Mods liegen in `~/.local/share/c64decomp/mods/KENNUNG/`. Bei Widersprüchen gilt der alphabetisch letzte Ordner.
`--no-mods` startet ohne, `--mod ORDNER` probiert einen Mod aus.

Programm und Medien bleiben unverändert. Änderungen an Disketten wirken oft erst in einem neu begonnenen Spiel, weil ein Speicherstand das schon
Geladene enthält. Im Netzwerkspiel müssen alle dieselben Mods eingeschaltet haben. Mods enthalten keine Programme für den Rechner, nur Daten
für das nachgebildete Spiel.

## Mods machen

```
mein_mod/
  mod.txt         Pflicht
  *.patch         Änderungen an Disketten, Kassetten oder Programmen
  pack.bin        Grafikpaket
```

`c64decomp mod mein_mod --medium Original.d64 --name "Mein Mod"` legt den Ordner an, `c64decomp mod mein_mod --zip` packt ihn.

**mod.txt**: eine Angabe je Zeile, Zahlen hexadezimal, `#` leitet eine Bemerkung ein.

| Zeile | Wirkung |
|---|---|
| `name Unendlich Leben` | Name im Menü |
| `info Leben bleiben bei 9` | erscheint beim Einschalten |
| `id 8832f24ffdd027f1` | Kennung des ersten Mediums, mehrere Zeilen für mehrere Fassungen; ohne sie gilt der Mod überall |
| `poke c0a1 09` | schreibt diese Bytes jedes Bild in den RAM |
| `poke c0a1 09 wenn 0400 4ef9` | nur solange an der zweiten Adresse diese Bytes stehen |
| `patch 5a3c ce20d0 eaeaea` | ersetzt ALT durch NEU, sobald ALT dort steht; gut für Programmcode |

Höchstens 64 Bytes je Zeile. Adressen findet man, indem man mit `--dump DATEI` den Speicher zu zwei Zeitpunkten sichert und vergleicht. Die Bytes
landen immer im RAM, nie in den Registern von Grafik- und Klangchip.

**Medien:** Eine Kopie des Abbilds mit beliebigem Werkzeug ändern (gleiche Größe), dann
`c64decomp mod mein_mod --medium Original.d64 --changed Geaendert.d64`. Die Datei enthält nur die geänderten Bytes, nicht das Spiel. Das geht mit D64, G64,
T64 und PRG. Bei mehreren Medien beide Optionen in derselben Reihenfolge wiederholen.

**Grafik:** siehe [Bild auffrischen](REMASTER.md#grafikpakete); das fertige Paket als `pack.bin` in den Mod legen. Es ersetzt ein eingebautes.

**Klänge** lassen sich nicht wie bei amiga-decomp gegen WAV-Dateien tauschen: Der C64 spielt keine Klangdateien ab, ein Programm steuert den Klangchip.

Nur eigene Inhalte weitergeben, keine Dateien aus dem Spiel.
