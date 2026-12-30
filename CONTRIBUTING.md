# Mitmachen / Contributing

**Deutsch.** Fehlerberichte bitte mit Spiel, Fassung, Befehlszeile und Ausgabe von `c64decomp info`. **Keine Disketten, ROMs, Mitschnitte oder
erzeugtes C hochladen**, das ist fremdes Material. Beiträge stehen unter GPL-3.0-or-later. Vor einem Pull Request:

```sh
.venv/bin/pip install -e '.[dev,gui]'
.venv/bin/python -m pytest
```

Die Tests bauen ihre Programme und Disketten selbst. Ohne ROMs werden die Tests der Laufzeit übersprungen. Nach Änderungen an der Laufzeit ein
übersetztes Spiel einmal mit `--frames 2500 --hash 50` und einmal zusätzlich mit `--interp` laufen lassen: Die Prüfsummen müssen gleich sein.

**English.** Please report bugs with the game, its version, the command line and the output of `c64decomp info`. **Do not upload disks, ROMs,
recordings or generated C**; that material belongs to others. Contributions are licensed under GPL-3.0-or-later. Run the commands above before a
pull request. The tests build their own programs and disks; without ROMs the runtime tests are skipped. After changing the runtime, run a
translated game with `--frames 2500 --hash 50`, then again with `--interp` added: the checksums must match.
