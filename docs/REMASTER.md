# Bild auffrischen

**Deutsch** | [English](REMASTER.en.md) · [Zurück zur README](../README.md)

```sh
spiel spiel.d64 --hd 4 --aa 8 --blend
```

`--hd` vergrößert, `--aa` rundet die Treppen an Kanten, `--blend` macht aus waagerechten Farbstreifen weiche Verläufe, `--crt` zeichnet Bildschirmzeilen.
Am Spielablauf ändert das nichts. Alles steht auch in den Einstellungen (F12); was dort gewählt wurde, geht den Startoptionen vor.

## Grafikpakete

```sh
spiel spiel.d64 --dump-gfx mitschrift.bin              # spielen; gesehene Zeichen und Sprites werden mitgeschrieben
c64decomp pack mitschrift.bin -o bilder                # bilder/orig und vergrößerte Fassungen in bilder/hd
c64decomp pack --hd bilder/hd -o paket.bin             # nach dem Bearbeiten packen
spiel spiel.d64 --hd 4 --pack paket.bin
```

Die Bilder in `hd` lassen sich mit jedem Malprogramm ändern; Namen und Größe beibehalten. `pack mitschrift.bin --auto -o paket.bin` überspringt das
Bearbeiten. **Ohne Handarbeit sieht `--aa` meist besser aus:** Der C64 setzt Bilder aus Zellen mit 8×8 Punkten zusammen, und einzeln vergrößerte Zellen
zeigen an den Rändern feine Nähte. Jede Farbkombination einer Zelle ist ein eigenes Bild.

## Profile

Ein Profil beschreibt ein Spiel: Name, Bedienung und Dinge, die von selbst geschehen sollen. `--profile DATEI` lädt es, `bundle --profile` packt es ein.

```
name Mein Spiel
info Feuer startet
port 1
players 2
input joystick
variant TRAINER|Mit Trainer
hint C010 55 Diskette 2 einlegen
press C010 55 fire1 100
insert C010 55 2 50
```

`hint`, `press` und `insert` gelten, solange ab der Adresse die genannten Bytes stehen: Hinweis zeigen, Feuer oder Taste drücken, Diskette wechseln; die
letzte Zahl ist die Wartezeit in Bildern. `input` kennt `joystick`, `mouse` und `keys`, `sid` nimmt 6581 oder 8580. Mitgeliefert sind keine Profile.

`bundle --demo eingabe.txt` spielt hinter dem Startmenü ein [Eingabeskript](GAMES.md#eingabeskripte) ab. Die Zeilen `900 start` und `3000 end` legen fest, von wo bis wo.
