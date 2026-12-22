# DoomTom: Doom für den TomTom GO 700

Doom (Shareware, Episode 1) läuft hier direkt auf einem TomTom GO 700, einem älteren Navigationsgerät. Gespielt wird mit der TomTom-Fernbedienung oder teilweise per Touch, gestartet über ein eigenes Symbol im TomTom-Menü. Die Navigation bleibt erhalten und läuft nach dem Spiel weiter.

*English: A port of shareware Doom to the TomTom GO 700 sat nav (ARM920T, Linux 2.6.13), based on doomgeneric. It needs no toolchain beyond clang and Python 3, and starts from the TomTom menu. Copy the contents of `tomtom/` to the root of the device's USB drive. The in-game text is English, this documentation is German.*

![Titelbild, Spiel, Menü, Karte, Optionen und Menü nach dem Tod](docs/screenshots.png)

## Was geht

- Bildschirmfüllend im originalen 4:3-Format, Geräusche mit 8 Kanälen, Speichern und Laden
- Steuerung allein mit der Fernbedienung, Menüs auch mit dem Finger
- Menü nach dem Tod in der originalen Doom-Schrift: Restart Level, Load Game, Quit Game
- Rückkehr zur Navigation nach dem Beenden, auch nach einem Absturz des Spiels

Es gibt keine Musik und keinen Mehrspielermodus.

## Voraussetzungen

- TomTom GO 700. Entwickelt und getestet mit Navigationssoftware 7.903. Andere Modelle und Softwarestände sind nicht getestet.
- Die Fernbedienung zum Spielen. Per Touch lassen sich nur die Menüs bedienen.
- Etwa 5 MB freier Speicher auf dem TomTom

Vorher am besten eine Sicherung des TomTom-Laufwerks anlegen. Die Benutzung erfolgt auf eigene Gefahr.

## Installieren

Das fertige Programm liegt im Ordner `tomtom/`. TomTom per USB verbinden und den **Inhalt** dieses Ordners in das Hauptverzeichnis des TomTom-Laufwerks kopieren. Unter macOS, im Ordner dieses Repositories:

```
COPYFILE_DISABLE=1 cp -RX tomtom/ /Volumes/TOMTOMGO700/
diskutil eject /Volumes/TOMTOMGO700
```

Danach liegen auf dem TomTom:

| Datei | Zweck |
|---|---|
| `doom/doom`, `doom/doom1.wad` | Programm und Spieldaten |
| `SDKRegistry/doom.cap`, `SDKRegistry/doom.bmp` | Eintrag und Symbol im TomTom-Menü |
| `nowatchdog` | leere Datei, siehe unten |

Kabel abziehen, TomTom starten, auf die Karte tippen und im Menü „DoomTom“ wählen. Spielstände bleiben beim Aktualisieren erhalten.

**Zu `nowatchdog`:** Während des Spiels ist die Navigation angehalten. Ihr Watchdog würde das Gerät deshalb neu starten; diese Datei schaltet ihn ab. Solange sie da ist, startet das Gerät bei einem Absturz der Navigation nicht mehr von selbst neu. Dann hilft die Reset-Taste.

**Entfernen:** Ordner `doom` sowie `SDKRegistry/doom.cap`, `SDKRegistry/doom.bmp` und `nowatchdog` löschen.

## Steuerung

| Knopf | im Spiel | im Menü |
|---|---|---|
| hoch / runter | vorwärts / rückwärts, solange gedrückt | Auswahl |
| links / rechts | drehen: kurz etwa 8 Grad, gehalten immer schneller | Regler |
| Menütaste links / rechts | seitwärts, solange gedrückt | Regler |
| OK | schießen, gehalten Dauerfeuer | bestätigen |
| Tastatur | Tür oder Schalter | zurück |
| Lautstärke − | nächste Waffe; 0,5 s halten: Karte | zurück |
| Lautstärke + | Menü öffnen | schließen, „no“ |

**Touch:** Der kleine Knopf oben rechts öffnet das Menü. Dort lassen sich die Einträge direkt antippen; gewählt wird beim Loslassen, ein Tipp daneben geht zurück. Drei Sekunden auf den Bildschirm drücken beendet das Spiel sofort. Nach 15 Minuten ohne Eingabe beendet es sich selbst.

## Selbst bauen

Nötig sind nur `clang` (unter macOS die Xcode-Befehlszeilenwerkzeuge) und `python3`. Entwickelt unter macOS.

```
./build.sh     # baut das Programm nach tomtom/doom/doom
./test.sh      # spielt alle Szenarien aus tests/ im Simulator durch
```

Einen ARM-Linker und eine C-Bibliothek braucht es nicht: `tools/link.py` und `src/libc.c` ersetzen beides. `tools/armtest.c` ist ein kleiner ARM-Simulator, der die Geräte des TomTom nachbildet und Bildschirmfotos nach `build/bilder/` schreibt.

## Aufbau

| Pfad | Inhalt |
|---|---|
| `src/doom/` | Doom-Quellcode aus doomgeneric, mit Änderungen (siehe unten) |
| `src/tomtom.c` | Bild, Eingaben, Ton, Start und Ende |
| `src/steuerung.c` | Fernbedienung |
| `src/treiber.h` | schnellere Meldungen des Fernbedienungs-Treibers |
| `src/libc.c`, `src/include/` | kleine eigene C-Bibliothek |
| `tools/symbol.py` | baut das Menüsymbol aus dem Schriftzug in der WAD-Datei |
| `tests/` | Abläufe für den Simulator |

## Technische Hinweise

**Prozesse:** Der Elternprozess hält die Navigation mit SIGSTOP an, startet das Spiel, stellt danach das Bild wieder her und setzt die Navigation fort. Der Ton läuft in einem eigenen Prozess mit 16 kHz.

**Fernbedienung:** Der Treiber im Kernel meldet nur Drücken, nie Loslassen, und Wiederholungen erst nach 0,8 s. Zum Spielen ist das zu träge. DoomTom setzt deshalb über `/dev/kmem` einen Zeitwert des Treibers im Arbeitsspeicher zurück, damit jede Funkmeldung ankommt. Vorher vergleicht es die Programmstelle im Kernel. Passt sie nicht, bleibt alles unverändert, und die Steuerung reagiert nur träger. Der Kernel auf dem Gerät wird nicht dauerhaft geändert.

**Symbol im TomTom-Menü:** BMP, unkomprimiert, 24 Bit, höchstens 90 x 60 Bildpunkte, im Ordner `SDKRegistry`. Reines Rot (255, 0, 0) ist durchsichtig. Der Dateiname steht im dritten Feld der COMMAND-Zeile: `COMMAND|CMD|start|doom.bmp|DoomTom|`.

**Protokoll:** `doom/doom.log` auf dem TomTom enthält Bildrate, Speicher, Fehler und die ersten 60 Tastendrücke mit ihrer Dauer. Spielstände liegen in `doom/doomsav*.dsg`.

**Prüfung:** Demo 3 aus der WAD-Datei endet nach allen Änderungen im selben Spielzustand wie mit dem unveränderten Quellcode.

Die Grundlage für eigene Programme auf dem GO 700, mit Beschreibung aller Geräteschnittstellen, liegt in [TomTom_GO700_App](https://github.com/AntonPower/TomTom_GO700_App).

## Herkunft und Lizenz

- Der Quellcode steht unter der GNU General Public License, Version 2 (`LICENSE`). Er beruht auf [doomgeneric](https://github.com/ozkl/doomgeneric), Commit `e257a09527062bfb986b6e5e0780839b6cbd5b71`, und damit auf Chocolate Doom und dem Doom-Quellcode von id Software.
- Gegenüber doomgeneric im Dezember 2026 geändert: `d_englsh.h`, `g_game.c`, `hu_stuff.c`, `m_fixed.h`, `m_menu.c`, `p_tick.c`, `v_video.c`. Die Plattformdateien von doomgeneric sind durch `src/tomtom.c` ersetzt.
- `doom1.wad` ist die unveränderte Shareware-Version 1.9 von id Software (MD5 `f0cefca49926d00903cf57551d901abe`). Sie steht nicht unter der GPL. Für sie und das daraus erzeugte Symbol `doom.bmp` gelten die Bedingungen von id Software.

Doom ist eine Marke von id Software, TomTom eine Marke von TomTom. Dieses Projekt ist privat und steht mit beiden Unternehmen in keiner Verbindung.
