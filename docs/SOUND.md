# Musik und Klänge

```sh
c64decomp sound spiel.d64 -o out/klang --play          # selbst spielen; ausgegeben wird, was zu hören war
c64decomp sound spiel.d64 -o out/klang                 # ohne Fenster, zwei Minuten mit einfachen Eingaben
c64decomp sound spiel.d64 -o out/klang --input eingabe.txt --frames 9000
```

| Datei | Inhalt |
|---|---|
| `musik01.sid` | Abspielroutine und Daten des Spiels, für SID-Player wie VICE (`vsid`) |
| `lied01.wav`, `lied01.mid` | das Lied als Ton und als Noten |
| `lied01_stimme1.wav` … | jede Stimme einzeln, mit `--stems` |
| `klang001.wav` | Klänge unter fünf Sekunden |
| `sample001.wav` | digitalisierte Klänge, die über das Lautstärkeregister laufen |
| `mitschnitt.wav`, `eingabe.txt` | der ganze Lauf, mit `--play` auch die Eingaben zum Wiederholen |

`--length` begrenzt die Sekunden je Lied (Vorgabe 300), `--sid 8580` nimmt den neueren Klangchip.

## So geht es

Ein C64-Lied ist kein Notenblatt, sondern ein Programm im Spiel. `sound` schneidet alle Zugriffe auf den SID mit, sucht die Routine, von der sie
kommen, und lässt sie allein laufen. Spielt sie dasselbe wie im Spiel, wird sie zur SID-Datei. Diese Datei wird vor dem Speichern noch einmal
abgespielt und verglichen.

- **Weitere Lieder:** Findet sich auch die Startroutine, werden andere Liednummern durchprobiert. So können Lieder dazukommen, die beim Spielen nicht zu hören waren. Sonst beginnt die SID-Datei an der Stelle, an der das Lied im Spiel einsetzte.
- **Keine SID-Datei:** Läuft die Routine nicht allein, gibt es WAV und MIDI aus dem Mitschnitt, dann auch mit Klängen des Spiels darin. Das trifft vor allem sehr alte Spiele, deren Töne mitten im Spielcode entstehen, und Routinen, die vom restlichen Spiel abhängen.
- **Länge:** In der SID-Datei stehen nur Daten, die in der geprüften Zeit gebraucht wurden. Bei Liedern über fünf Minuten `--length` erhöhen.
- **MIDI:** Tonhöhe und Dauer stimmen, Klangfarbe und Filter fehlen. Schnelle Akkordzerlegungen stehen als viele kurze Noten darin, Rauschen als Schlagzeug.
- **Nichts zu hören:** Dann wartet das Spiel meist in einem Menü. Mit `--play` selbst weitergehen.

Titel und Komponist kennt das Werkzeug nicht; in der SID-Datei steht der Dateiname. Musik aus Spielen ist geschützt und **darf nicht weitergegeben
werden**.
