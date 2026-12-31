# Spiele nach C übersetzen

## Ablauf

1. **Messen:** `port` lässt das Spiel laufen und merkt sich jeden ausgeführten Befehl samt Speicherinhalt. Mit `--play` spielst du selbst, sonst läuft es
   allein oder nach einem Eingabeskript (`--input`).
2. **Erkunden:** Von den bekannten Befehlen aus sucht das Werkzeug in Speicherabbildern nach weiterem Code, der noch nicht gelaufen ist.
3. **Übersetzen:** Zusammenhängender Code wird zu C-Funktionen (`src/`), jeder Buszugriff behält seinen Takt.

Der C64 lädt ständig Code nach und verändert ihn. Eine Funktion gilt deshalb nur, solange im Speicher dieselben Bytes stehen. Veränderte
Operanden liest sie zur Laufzeit; Befehle, die sich selbst umbauen, bekommen eigene Funktionen. Für alles andere springt der Interpreter ein.
Der Code im Diskettenlaufwerk läuft immer im Interpreter.

`port` nimmt `.d64`, `.g64`, `.t64`, `.prg`, `.scp` sowie `.rp9` und `.zip`, auch mehrere Disketten auf einmal.

## Startmenü und Weiterlernen

Das gebaute Programm findet sein Spiel im Ordner `medien` daneben, ein Doppelklick genügt. `--basic` startet ohne Spiel.

Das Programm öffnet ein Startmenü, dahinter läuft der Vorspann. Beim Beenden sichert es den Stand; „Weitermachen“ setzt dort fort. Ein neues Spiel
unter 30 Sekunden überschreibt den alten Stand nicht. `--play` überspringt das Menü. „Export und Import“ und „Mods“ beschreibt [eine eigene Seite](MODS.md).

Was der Interpreter ausführen musste, merkt sich das Programm und baut es beim nächsten Start ein, sofern `gcc` und Python da sind.
Abschalten: Einstellungen oder `--no-learn`.

## Mehrspieler im Netzwerk

Im Startmenü „Mehrspieler im Netzwerk“: Einer eröffnet, die anderen (bis zu drei) finden ihn im eigenen Netz oder geben seine Adresse ein. Alle
brauchen dieselbe Programmfassung, dieselben Disketten und ROMs. Übertragen werden nur Eingaben, über TCP-Anschluss 46465 (`--net-port`). Weicht ein Rechner ab,
wird er von selbst abgeglichen. Die Verbindung ist nicht verschlüsselt; nur mit Leuten spielen, denen du vertraust.

## Tasten

| Taste | Wirkung |
|---|---|
| Pfeile, rechte Strg-/Alt-Taste | Joystick und Feuer; Controller gehen auch |
| Ziffernblock 0 | springen (Joystick nach oben) |
| F6 / F8 | Stand sichern / laden |
| Ende | Dauerfeuer |
| Rollen | Eingabe umschalten: Tastatur und Controller, nur Tastatur, reine C64-Tastatur ohne Joystick |
| F1, F3, F5, F7 | wie am C64 |
| Esc / Bild auf | RUN/STOP / RESTORE |
| Strg links / Alt links | CTRL / Commodore-Taste |
| F9 | vorspulen, solange gedrückt |
| F10 | Joystick-Port wechseln |
| F11 | Vollbild |
| F12 | Einstellungen: Diskette, Speicherplätze, Bild, Klang, Tasten, Controller, Maus, Spielerzahl |

Viele Spiele wollen den Joystick in Port 2, einige in Port 1. Reagiert ein Spiel nicht, hilft F10. Die Tasten lassen
sich in den Einstellungen ändern; gespeichert wird in `~/.config/c64decomp`.

## Optionen des gebauten Programms

| Option | Wirkung |
|---|---|
| `--hd N` | N-fache Auflösung |
| `--aa N`, `--smooth` | Kanten glätten mit 2, 4, 8 oder 16 Stufen; `--smooth` ist `--aa 4` |
| `--blend` | Farbverläufe glätten |
| `--pack DATEI`, `--dump-gfx DATEI` | [Grafikpaket](REMASTER.md) benutzen, Grafik mitschneiden |
| `--profile DATEI` | [Spielprofil](REMASTER.md#profile) |
| `--port 1\|2`, `--autofire N` | Joystick-Port, Dauerfeuer |
| `--play`, `--no-learn` | ohne Startmenü, ohne Weiterlernen |
| `--verify N` | jedes N-te übersetzte Stück mit dem Interpreter nachrechnen |
| `--crt` | Bildschirmzeilen |
| `--palette N`, `--sid 6581\|8580` | Farbpalette (Nummer wie im Menü, ab 1), Klangchip |
| `--slow-load` | auch das KERNAL-Laden läuft über das nachgebildete Laufwerk |
| `--no-warp` | Ladezeiten nicht vorspulen |
| `--name NAME` | anderes Programm von der Diskette starten |
| `--roms ORDNER` | eigene ROMs |
| `--interp` | nur Interpreter, zum Vergleichen |
| `--frames N`, `--hash N`, `--shots ORDNER`, `--every N`, `--wav DATEI`, `--dump DATEI` | ohne Fenster laufen und Ergebnisse festhalten |
| `--record DATEI` | gespielte Eingaben als Eingabeskript mitschreiben |
| `--fps 1\|2`, `--rec`, `--capture DATEI`, `--replay DATEI` | [Leistungsanzeige, Bewegungen aufzeichnen und abspielen](RECORDING.md) |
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

`key` tippt kurz, `down` und `up` halten und lösen, `joy1`/`joy2` setzen Richtungen und Feuer bis zur nächsten Zeile. `joy3`/`joy4` gehen an den Vier-Spieler-Adapter, `mouse X Y` bewegt die Maus.
