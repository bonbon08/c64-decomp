# Disketten zerlegen

```sh
c64decomp info spiel.d64                              # Inhaltsverzeichnis, Ladeadressen
c64decomp extract spiel.d64 -o out/dateien            # alle Dateien; bekannte Bildformate auch als PNG
c64decomp disasm out/dateien/00_SPIEL.prg -o spiel.asm
c64decomp gfx out/dateien/00_SPIEL.prg -o out/grafik --multi
c64decomp snapshot spiel.d64 -o out/bild --frames 2500                 # mit --c auch Pseudo-C
c64decomp decompile out/dateien/00_SPIEL.prg -o spiel.c             # Pseudo-C, braucht Ghidra
c64decomp view out/bild/speicher.bin -o speicher.html               # Grafik im Browser suchen
c64decomp flux diskette.scp -o diskette.g64
```

**Fast alle Spiele sind gepackt.** In der Datei auf der Diskette stehen dann nur Entpacker und Datensalat. `snapshot` lässt das Spiel laufen und
zerlegt danach den Speicher: `code.asm` mit dem gelaufenen Code, `grafik/` mit Zeichen und Sprites aller vier Bänke, `bild.png` und das volle
Abbild `speicher.bin`, das auch `disasm` und `gfx` lesen.

- **Bilder:** Koala, Doodle und Art Studio werden erkannt.
- **Zeichen und Sprites:** Im Speicher steht nicht, wo Grafik liegt. Die Bögen zeigen deshalb alles, Code sieht darin wie Rauschen aus. Mit `--at`, `--art` und `--count` lässt sich eine Stelle gezielt ausgeben.
- **Listing:** folgt dem Programmfluss, benennt Hardware-Register und KERNAL-Routinen und gibt den Rest als `.byte` aus. Weitere Einsprünge nennt `--start`.
- **Pseudo-C:** kommt aus [Ghidra](https://github.com/NationalSecurityAgency/ghidra) und ist zum Lesen gedacht. Gefunden wird es über `--ghidra`, `GHIDRA_INSTALL_DIR`, `.tools/` oder `/opt/ghidra`. Lohnt sich vor allem mit dem Abbild aus `snapshot`.
- **Rohabtastungen:** `.scp` geht auch direkt an `port` und alle anderen Befehle. Geprüft ist die Umwandlung nur mit künstlich erzeugten Abtastungen, nicht mit einer echten Diskette.
- **T64:** Viele Archive tragen ein falsches Dateiende. Dann zählt der wirklich vorhandene Inhalt.
- **G64:** lässt sich spielen, aber nicht als Dateien lesen.
