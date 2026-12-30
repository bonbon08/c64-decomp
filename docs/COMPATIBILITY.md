# Getestet und Grenzen

Stand: 30. Dezember 2026. Getestet mit 101 Spielen und 104 Demos aus einer eigenen Sammlung, meist gecrackte Fassungen mit Vorspann.

## Gemessen

| Prüfung | Ergebnis |
|---|---|
| Spiele starten (2500 Bilder, einfache Skript-Eingaben) | alle 101 zeigen Vorspann, Menü, Titel oder Spiel, vier davon erst nach längerem Laden |
| Demos starten (2000 Bilder) | 104 ohne Absturz; einige warten auf Tasten oder eine andere Diskettenseite |
| Übersetzung gegen Interpreter (50 Prüfsummen über 2500 Bilder) | alle 101 Spiele identisch; danach geänderte Laufwerks- und Ladeteile mit sechs Spielen nachgeprüft |
| Befehlszeiten gegen VICE | 446 Messungen, keine Abweichung |
| Vom Grafikchip gestohlene Takte gegen VICE | 768 Werte, keine Abweichung |
| Interrupt-Zeiten gegen VICE | 204 Messungen, keine Abweichung |
| Antwortzeit des Laufwerks gegen VICE | im Mittel 5,11 statt 5,04 Takte |
| Musik herausholen, 26 Spiele, zwei Minuten mit einfachen Skript-Eingaben | 18 mit SID-Datei, 3 nur WAV und MIDI, 5 blieben stumm |
| Die 25 SID-Dateien daraus gegen VICE (`vsid`, bis 40 Sekunden) | alle 737.541 Zugriffe auf den Klangchip in Wert und Reihenfolge gleich, höchstens 0,02 s versetzt |
| Nach dem Ausbau von Menü, Netzwerk und Bildoptionen: Cybernoid II über 5000 Bilder gegen die Fassung davor | alle 51 Prüfsummen gleich, übersetzt wie interpretiert |
| 24 weitere Spiele der Sammlung, 1200 Bilder mit Eingaben, alte gegen neue Laufzeit | alle Prüfsummen gleich |
| Jedes 50. übersetzte Stück sofort im Interpreter nachgerechnet (`--verify 50`), Cybernoid II | 144.969 Vergleiche, keine Abweichung |
| Netzwerkspiel, vier Programme auf einem Rechner; zwei mit 80 ms Umlaufzeit | gleicher Speicherinhalt nach 700 und 400 Bildern |
| Bildpunkte gegen VICE, Register wechseln zufällig mitten in der Zeile | 0 bis 217 von 104.448 Punkten verschieden |

Verglichen wurde mit `x64sc -model c64`. **Keines der Spiele wurde von Hand durchgespielt.** Der Klang wurde auf Tonhöhe geprüft, aber nicht mit
einem echten C64 verglichen. Die übrigen Spiele der 101 wurden nach dem Ausbau nicht noch einmal gestartet. Netzwerkspiel zwischen
zwei Rechnern, Maus, Controller und Vier-Spieler-Adapter wurden nur mit Prüfprogrammen getestet, nicht mit echten Geräten oder Spielen.

## Bekannte Auffälligkeiten

- **Trans World:** Im Menü „Continue Game“ führte Joystick links mit Feuer zu einem von sieben geprüften Zeitpunkten zum Absturz. Vermutlich ein
  zeitabhängiger Fehler im Spiel; ein Gegentest in VICE brachte kein klares Ergebnis.
- **Grafikchip:** Wechseln Modus oder Feinverschiebung mitten in der Zeile, können einzelne Punkte an der Wechselstelle abweichen.

## Was fehlt

- Ersatz für die ROMs: Ohne BASIC-, KERNAL-, Zeichen- und Laufwerks-ROM läuft nichts.
- NTSC, Steckmodule (`.crt`), Kassettenabbilder (`.tap`), Speichererweiterungen, zweites Laufwerk.
- C64C mit neuerer CIA; nachgebildet ist der ursprüngliche C64.
- Übersetzung des Codes im Diskettenlaufwerk; der läuft immer im Interpreter.
- Breitbild: Der C64 hat außerhalb des Bildes keine Daten, die sich zeigen ließen.
- Mitgelieferte Spielprofile und Vorführungen; eigene lassen sich anlegen.
