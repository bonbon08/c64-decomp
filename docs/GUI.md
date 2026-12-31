# Grafische Oberfläche

**Deutsch** | [English](GUI.en.md) · [Zurück zur README](../README.md)

```sh
.venv/bin/pip install -e '.[gui]'      # einmalig, holt PySide6
c64decomp gui [spiel.d64 ...]
```

![Fenster von c64decomp](img/gui.png)

Links steht die Spieleliste. Neue Spiele kommen über „Hinzufügen …“ oder per Ziehen ins Fenster dazu. Dateien, die sich nur in „Disk 1“ oder „Side B“
unterscheiden, werden ein Spiel. Ein Doppelklick startet ein übersetztes Spiel.

| Seite | Inhalt |
|---|---|
| Spielen und übersetzen | lernen und übersetzen, Bildoptionen wählen, starten, alles in eine Programmdatei packen |
| Klänge | Musik und Effekte als SID, WAV und MIDI, mit Abspielen |
| Grafikpaket | Grafik mitschneiden, vergrößern, Paket bauen |
| Zerlegen | Dateien, Bilder, Assembler, Speichergrafik und Pseudo-C, mit Vorschau |

Bei „Programmdatei bauen …“ lässt sich auch ein [anderes Gerät](DEVICES.md) wählen. [Leistungsanzeige und Aufzeichnen](RECORDING.md) sind ab Werk aus.

- Jedes Spiel bekommt einen Ordner unter `~/c64decomp/`, änderbar unten links oder mit `--ordner`. „Aus Liste nehmen“ löscht dort nichts außer dem Listeneintrag.
- „Übersetzen“ übersetzt ohne neuen Lauf alles bisher Gelernte, etwa nach einem Abbruch. Ohne jeden Lauf lernt es vorher kurz ohne Fenster. Nach dem Lernen geschieht das Übersetzen von selbst.
- Unten steht das Protokoll mit den ausgeführten Befehlen. „Abbrechen“ beendet auch Spiel und Compiler.
- **Beim Lernen das Spielfenster schließen, nicht „Abbrechen“ drücken**, sonst geht der Lauf verloren.
- Nur auf der Kommandozeile: `disasm`, `gfx`, `view`, Eingabeskripte und eigene Profile.
