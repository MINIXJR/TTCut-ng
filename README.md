<p align="center"><img src="ui/pixmaps/icons/128/ttcut-ng.png" alt="TTCut-ng logo" width="128" height="128"></p>

# TTCut-ng

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Version](https://img.shields.io/github/v/tag/MINIXJR/TTCut-ng?label=version&color=green)](https://github.com/MINIXJR/TTCut-ng/tags)
[![Vibe Coded with Claude](https://img.shields.io/badge/Vibe_Coded_with-Claude-D97757?logo=claude&logoColor=fff)](https://claude.ai/code)
[![Status](https://img.shields.io/badge/status-beta-yellow.svg)]()

Framegenauer Videoschnitt für MPEG-2, H.264 und H.265 Elementary Streams.
Primär entwickelt zum Schneiden von [VDR](https://www.tvdr.de/)-Aufnahmen (Video Disk Recorder)
— Werbung entfernen ohne den gesamten Stream neu zu kodieren.
Nur die Frames an den Schnittpunkten werden selektiv neu kodiert.

![TTCut-ng Hauptfenster](docs/MainWindow.png)

## Funktionen

- **MPEG-2** — direktes Stream-Copy, Re-Encoding nur an Schnittpunkten (via libav)
- **H.264/H.265** — Smart Cut (~99,5% Stream-Copy, ~0,5% Re-Encode)
- **SRT-Untertitel** — automatisches Laden, Vorschau-Overlay, Schnitt zusammen mit dem Video
- **MKV-Ausgabe** mit Kapitelmarken (via libav matroska muxer)
- **Landezonen** — automatische Erkennung von Schwarzbildern, Stille, Audioformatwechsel,
  Szenenwechsel, Seitenverhältnisänderungen (4:3/16:9) und Pillarbox (4:3 in 16:9); jede Fundstelle
  lässt sich per Kontextmenü als Cut-In oder Cut-Out übernehmen
- **Logo-Erkennung** — Senderlogo-Detektion via markad PGM-Import oder manueller ROI-Selektion zur Werbeblock-Navigation
- **Zeitsprung** — Keyframe-Thumbnail-Browser für schnelle Navigation mit Intervallfilter
- **ttcut-demux** — Multi-Core TS-Demuxer: legt jeden Audio-Frame nach seinem Zeitstempel auf das Bild
  (fehlender Ton wird Stille), liest VDR-Mehrteil-Aufnahmen und VDR-Marks
- Tastaturkürzel für Frame-Navigation und Schnittpunkt-Auswahl (Übersicht mit `F1`)

## Systemanforderungen

| | |
|---|---|
| Betriebssystem | Linux. Entwickelt und getestet auf [Siduction](https://siduction.org/) (Debian unstable), das aktuelle Qt- und libav-Versionen bereitstellt |
| Architektur | `linux-any` — der Quelltext enthält keinen architekturabhängigen Code; getestet wird ausschließlich auf x86_64 |
| Qt | 6.7+ (entwickelt gegen 6.10), C++17 |
| libav/ffmpeg | 5.1 oder ab 6.1 — genutzt wird die `AVChannelLayout`-API, die ältere Versionen nicht kennen. 6.0 geht derzeit nicht: `extern/ttessmartcut.cpp` verwendet schon ab libavutil 57.30 `AV_FRAME_FLAG_INTERLACED`, das erst 6.1 (libavutil 58.7) mitbringt. Entwickelt gegen 9.x |
| libmpeg2 | 0.5.1 |
| Grafik | OpenGL für die Videoausgabe (libmpv rendert in ein `QOpenGLWidget`). Läuft nativ unter Wayland und X11 |

### Abhängigkeiten (Debian/Ubuntu)

```bash
# Build + erforderliche Laufzeit-Bibliotheken
sudo apt install cmake ninja-build qt6-base-dev qt6-l10n-tools libmpeg2-4-dev \
  libavformat-dev libavcodec-dev libavutil-dev libswscale-dev \
  libavfilter-dev libswresample-dev libmpv-dev zlib1g-dev

# Optional: ttcut-demux (ffmpeg), MPEG-2 Multiplexing, Qualitätsprüfung
sudo apt install ffmpeg mjpegtools python3-numpy mkvtoolnix
```

> **libmpv ist nicht optional.** Der Player ist seit v0.71.0 als Bibliothek
> eingebunden (in-process Rendering für Wayland), nicht mehr als externer
> mpv-Prozess — ohne `libmpv-dev` bricht bereits `cmake` beim Konfigurieren ab.

### Plattenplatz

Die elementaren Streams entsprechen in der Summe ungefähr der TS-Aufnahme, und
das Schnittergebnis kommt daneben. Bei H.264/H.265 legt der erste Klick auf
*Play* zusätzlich eine temporäre MKV über die **gesamte** Länge des Streams an
(Elementary Streams tragen keine Zeitstempel, die zum Suchen taugen) — sie wird
über STOP→PLAY zwischengespeichert und im Temp-Verzeichnis abgelegt. Für eine
zweistündige HD-Aufnahme sollte man daher grob das Zweieinhalbfache der
Aufnahmegröße frei haben.

### Build

```bash
cmake -B build -G Ninja && cmake --build build
```

## Verwendung

1. **Demuxen** der TS-Aufnahme in Elementary Streams:
   ```bash
   # MPEG-2/H.264/H.265 (empfohlen); im Debian-Paket enthalten
   ttcut-demux Aufnahme.ts

   # Aus dem Quellbaum: der Build legt die Hilfsprogramme neben ihre Quellen,
   # ttcut-demux sucht sie im PATH
   PATH="$PWD/tools/ttcut-audiofix:$PWD/tools/ttcut-pts-analyze:$PWD/tools/ttcut-ac3fix:$PATH" \
     tools/ttcut-demux/ttcut-demux Aufnahme.ts

   # Alternative für MPEG-2
   projectx Aufnahme.ts
   ```
   > **Hinweis:** ProjectX erzeugt keine `.info`-Metadatendatei. Ohne diese stehen
   > Funktionen wie Framerate-Erkennung und A/V-Sync-Korrektur nicht zur Verfügung.
   > `ttcut-demux` wird für alle Stream-Typen empfohlen.
2. **Öffnen** der Videodatei (.m2v, .264, .265) in TTCut-ng und Audiospuren hinzufügen (.ac3, .mp2)
3. **Navigieren** zu den gewünschten Positionen und Schnittpunkte setzen (Cut-In/Cut-Out)
4. **Schneiden** — das Ergebnis wird als MKV mit allen ausgewählten Audio- und Untertitelspuren geschrieben

> **Hinweis:** TTCut-ng läuft nativ unter Wayland und X11. Sollte ein
> Wayland-Compositor Darstellungsfehler zeigen, hilft ersatzweise
> `QT_QPA_PLATFORM=xcb ./build/ttcut-ng`.

## Dokumentation

Ausführliche Dokumentation im [Wiki](https://github.com/MINIXJR/TTCut-ng/wiki).

## Mitwirken

Issues und Pull Requests sind willkommen.

## Credits

Ursprünglich basierend auf TTCut von B. Altendorf (2005-2008).

Das Tux-Maskottchen im Programm-Logo (`ui/pixmaps/Tux.svg`, unverändert) wurde
1996 von Larry Ewing (`lewing@isc.tamu.edu`) mit The GIMP erstellt; die
Vektorfassung stammt von Larry Ewing, Simon Budig und Garrett LeSage — Details
und die vollständige Erlaubnis in [CREDITS.md](CREDITS.md).

## Lizenz

GPLv3+ — siehe [LICENSE](LICENSE).
