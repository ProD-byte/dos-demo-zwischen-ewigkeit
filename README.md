# Zwischen Ewigkeit und Nichts – DOS-Demo

Demoscene-Demo zum Lied „Zwischen Ewigkeit und Nichts“ von ProDMusicKI (5:24), nach dem Musikvideo zum Lied.
Läuft unter echtem DOS / DOSBox (VGA Mode 13h, Sound Blaster 8-Bit-PCM per Auto-Init-DMA). Die Demozeit
kommt aus der Abspielposition des DMA-Puffers – Bild und Ton bleiben synchron.

## Aufbau
- `src/dosmain.c` – DOS-Plattform: VGA, Sound Blaster, Tastatur (DJGPP); `-mess` misst die Bildrate je Stelle
- `src/demo.c` – alle Effekte und Szenen, reine Funktion der Zeit; Palette aus fünf Farbrampen, Licht wird je Rampe addiert
- `src/pcshot.c` – PC-Vorschau: rendert Einzelbilder (BMP) oder Rohvideo für ffmpeg
- `src/gen_*.h` – erzeugt: Schrift (VGA 8x16), Liedtext mit Zeiten (aus den Untertiteln des Musikvideos), Lautstärke-Hüllkurven
- `werkzeug/` – Generatoren (Python), `blatt.sh` (Vorschaublatt), `davebox_paket.py` (Hülle, Szenenbilder, Anleitung)
- `daten/LIED.RAW` – Musik, 8 Bit unsigned mono, 22222 Hz (SB-Zeitkonstante 211)

## Szenen
| Zeit | Teil | Effekt |
|---|---|---|
| 0:00 | Intro | Friedhof bei Nacht (Wolken, Mond, Kirche, Blütenbaum), Titel, Laterne, Uhr |
| 0:25 | War da jemand? | Kamerafahrt zum Grab, Blütensturm, Lichtgestalt im Nebel, Grabstein mit Laterne |
| 1:25 | Strophe 1 | Licht im All (Sternfeld), goldene Ringe (3D-Punktwolke mit Z-Puffer), Bokeh mit fallendem Blütenblatt, Galaxie + Glitch |
| 1:48 | Pre-Chorus | Kaleidoskop aus Blütenblättern (Polartabellen, 12-fach gespiegelt) |
| 2:01 | Refrain | Klangwellen ums Grab, Nebeltunnel, Plasma-Nebel, Laterne erlischt, Lichtspur mit Echos |
| 2:32 | Zwischenspiel | Polaroids im All (texturierte Dreiecke), Copper-Balken + Sinus-Laufschrift + 3D-Sterne, Galaxieflug |
| 3:03 | Strophe 2 | Uhr rückwärts, Zimmer mit Tisch, Tassen, Lichtstrahl, rosa Fenster mit Sonne |
| 3:28 | Bridge | Sonnenuntergang über dem Feld (Gras, Linsenreflexe), große Worte, Sterne werden Staub, Sonnenaufgang |
| 3:56 | Letzter Refrain | Friedhof im Morgenlicht (Paletten-Überblendung), weißer Rauch |
| 4:24 | Finale | Baum aus Licht wächst (rekursiv) im Nebel, Ringe, Lichtteilchen |
| 4:54 | Outro | Blütensturm, Bokeh mit rosa Ei, Abspann |

## Bauen
`./build.sh` → `dist/DEMO.EXE`, `dist/LIED.RAW`, `dist/ZWISCHEN.ZIP` (braucht DJGPP in `D:\Projekte\_werkzeuge\djgpp`), `./build.sh -schnell` nur die EXE.
Vorschau: `werkzeug/pcshot.exe bild.bmp 85` (MinGW aus `D:\Projekte\_werkzeuge\msys64`), `werkzeug/blatt.sh name 10 20 30`.
DOS-Optionen: `DEMO -t 120` (ab Sekunde 120), `-nosound`, `-log` (DEMO.LOG), `-dauer 20`, `-mess` (MESS.LOG, Bildrate je 2 s).
