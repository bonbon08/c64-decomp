# Spiele nach C übersetzen

## Ablauf

1. **Messen:** `port` lässt das Spiel laufen und merkt sich jeden ausgeführten Befehl samt Speicherinhalt. Mit `--play` spielst du selbst, sonst läuft es
   allein oder nach einem Eingabeskript (`--input`).
2. **Erkunden:** Von den bekannten Befehlen aus sucht das Werkzeug in Speicherabbildern nach weiterem Code, der noch nicht gelaufen ist.
3. **Übersetzen:** Zusammenhängender Code wird zu C-Funktionen (`src/`), jeder Buszugriff behält seinen Takt.

Der C64 lädt ständig Code nach und verändert ihn. Eine Funktion gilt deshalb nur, solange im Speicher dieselben Bytes stehen. Veränderte
Operanden liest sie zur Laufzeit; Befehle, die sich selbst umbauen, bekommen eigene Funktionen. Für alles andere springt der Interpreter ein.
Der Code im Diskettenlaufwerk läuft immer im Interpreter.

`port` nimmt `.d64`, `.g64`, `.t64`, `.prg` sowie `.rp9` und `.zip`, auch mehrere Disketten auf einmal.

## Tasten

| Taste | Wirkung |
|---|---|
| Pfeile, rechte Strg-/Alt-Taste oder Ziffernblock 0 | Joystick und Feuer; Controller gehen auch |
| F1, F3, F5, F7 | wie am C64 |
| Esc / Bild auf | RUN/STOP / RESTORE |
| Strg links / Alt links | CTRL / Commodore-Taste |
| F9 | vorspulen, solange gedrückt |
| F10 | Joystick-Port wechseln |
| F11 | Vollbild |
| F12 | Einstellungen: Diskette, Speicherplätze, Bild, Klang |

Viele Spiele wollen den Joystick in Port 2, einige in Port 1. Reagiert ein Spiel nicht, hilft F10.

## Optionen des gebauten Programms

| Option | Wirkung |
|---|---|
| `--hd N` | N-fache Auflösung |
| `--smooth` | Kanten glätten |
| `--crt` | Bildschirmzeilen |
| `--palette N`, `--sid 6581\|8580` | Farbpalette (Nummer wie im Menü, ab 1), Klangchip |
| `--slow-load` | auch das KERNAL-Laden läuft über das nachgebildete Laufwerk |
| `--no-warp` | Ladezeiten nicht vorspulen |
| `--name NAME` | anderes Programm von der Diskette starten |
| `--roms ORDNER` | eigene ROMs |
| `--interp` | nur Interpreter, zum Vergleichen |
| `--frames N`, `--hash N`, `--shots ORDNER`, `--every N`, `--wav DATEI`, `--dump DATEI` | ohne Fenster laufen und Ergebnisse festhalten |
| `--record DATEI` | gespielte Eingaben als Eingabeskript mitschreiben |
| `--save-state DATEI`, `--load-state DATEI` | Speicherstand am Ende schreiben, am Anfang lesen |

Schreibt ein Spiel auf die Diskette, landet das in einer Kopie unter `~/.local/share/c64decomp`. Deine Datei bleibt unverändert.

## Eingabeskripte

Eine Zeile je Ereignis: Bildnummer (50 je Sekunde), dann die Eingabe.

```
900 key space
960 joy2 fire
970 joy2
1200 type load
1500 disk 2
```

`key` tippt kurz, `down` und `up` halten und lösen, `joy1`/`joy2` setzen Richtungen und Feuer bis zur nächsten Zeile.
