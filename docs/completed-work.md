# Erledigte Arbeit

Abgeschlossene Untersuchungen, Fixes und Funktionen — mit den Belegen,
auf denen der Abschluss beruht: Messwerte, Commits, widerlegte Hypothesen,
Namen der Prüf-Harnesses.

Hier steht **nicht**:

- offene Punkte und bekannte Einschränkungen → `TODO.md`
- die Anwendersicht auf eine Version → `CHANGELOG.md`
- wie ein Teilsystem heute funktioniert → `docs/code-map/`

Einträge werden hier nicht mehr gepflegt. Widerspricht ein späterer Befund
einem Eintrag, gehört der Befund in die betroffene Karte unter
`docs/code-map/` und der offene Rest zurück in `TODO.md`.

## Untersuchungen und Fixes

### Schnitt-Vorschau

- **Vorschau mit allen Tonspuren; fehlgeschlagener Tonschnitt nicht mehr
  verschwiegen** → **DONE (2026-11-28, Zweig
  `feature/preview-multitrack-audio`)**. Aus TODO „Mehrere Tonspuren“, Teile
  „Vorschau“ (Anwender 2026-11-09) und „Fehlgeschlagener Tonschnitt in der
  Vorschau wird verschwiegen“ (Lesebefund 2026-11-09). Vorher spielte jeder
  Clip nur Spur 0; die vier Clip-Erzeuger schnitten nur sie.
  - Nachgestellt 2026-11-28 vor dem Code (Tondatei nach dem Öffnen
    unlesbar; Fall `audionoread` in `test_previewcut_abort`,
    `PREVIEW_CLIP_AUDIO_NOREAD=1` in `test_preview_clip`):

    | Erzeuger | H.264 | MPEG-2 |
    |---|---|---|
    | Task | Vorschau fertig, beide Clips nur Bild, keine Meldung; Log „Preview audio cut failed“ | ganze Vorschau scheitert, Meldung „The audio track for preview clip 1 could not be cut.“ |
    | Neubau | gibt `true`, Clip mit 0 Tonpaketen | gibt `true`, Clip mit 0 Tonpaketen |

  - Lösung (Anwender-Entscheide 2026-11-28: gemeinsamer Schluss statt ganzer
    Zusammenlegung; Burst-Zeile folgt der Wahl; gewählte Spur fehlt → ohne
    Ton + Hinweis, kein Ersatz): Ton, Untertitel 0 und Mux aller vier
    Erzeuger in `ttFinishPreviewClip` (`data/ttpreviewclip.cpp`), alle Spuren
    über ein `cutAudioTracks`; eine gescheiterte Spur fehlt im Clip und steht
    in `TTPreviewClipResult::failedTracks`, der Clip entsteht trotzdem
    (MPEG-2-Verhaltensänderung: kein Abbruch der ganzen Vorschau mehr).
    Tondateien je Clip und Spur `preview_NNN_aK.<ext>` (vorher teilten sich
    zwei gleiche Codecs bei MPEG-2 einen Namen). Dialog: Spurwahl
    `cbAudioTrack` (bei einer Spur versteckt), Hinweiszeile
    `lblMissingTrack`; mpv-Spur = Position in der Spurliste des Clips + 1
    (`ttPreviewMpvAudioId`), `TTMpvWrapper::setAudioTrack` hält die Wahl
    über `load()` (dessen `setSpeed(1.0)` setzte `aid=auto`). Burst-Wrapper
    mit Spurparameter (Vorgabe 0; Spalte 5 und Warndialog unverändert).
  - Gemessen: per-Datei-`--aid=2` gewinnt gegen das zur Laufzeit gesetzte
    `aid=auto` (Gate `mpv_loadfile_args` Teil 3, Zwei-Ton-MKV aus lavfi).
    Bauzeit der Vorschau (Tux H.264 1080p50, 3 Schnitte à 500 Bilder,
    25 s Vorschau, Last ≈ 1 von 32 CPUs, je 3 Läufe,
    `test_preview_audio_tracks buildtime`): 1 Spur 3,64/3,73/3,78 s,
    2 Spuren 3,66/3,55/3,87 s, 3 Spuren 3,69/3,47/3,72 s — kein Unterschied
    über der Streuung von ≈ 0,3 s; der Tonschnitt ist neben dem Smart Cut
    klein.
  - Gates: `preview_clip` (Fälle `…_twotrack_h264/_mpeg2`: zwei Spuren je
    Clip, Task gegen Neubau je Spur exakt; `…_noaudio_*`: unlesbare Spur →
    `ok`, Spur in `failedTracks`), `previewcut_abort` (Fälle
    `previewcut_audionoread(_mpeg2)` jetzt mit Prüfungen; die Abbruchfälle
    prüfen Reste aller Spuren), `mpv_speed`, `mpv_loadfile_args`,
    `preview_audio_tracks` (Fälle `…_burst`, `…_dialog`, `…_dialogburst`).
  - Nicht Teil davon: „Aktueller Frame“ und Spalte 5/Warndialog bleiben bei
    Spur 0 (TODO); der Burst prüft ohne den Versatz der Spur (TODO
    „Burst-Prüfzeit ohne Ton-Versatz“); die Videopfade bleiben getrennt
    (TODO P3).

- **Vorschau-Fenster ragten über den Schnitt hinaus** → **DONE (2026-09-25,
  Zweig `fix/preview-window-in-cut`)**. Gefunden beim Sichttest des Users
  (Auswahlliste: jede Naht „00:00:00 - 00:00:11“ bei 12 s Testbild).
  Gemessen mit einer Wegwerf-Sonde bei den 25 s des Users: die Fenster waren
  nur am Stream begrenzt, „Cut 1-2“ spielte 283 statt 161 Bilder (Lücke,
  Schnitt 3 und weggeschnittenes Ende hinter Schnitt 2). Regel seit dem
  ersten Commit (`a65ccd22`, aus TTCut), nicht aus Lauf 9. Jetzt liegen beide
  Fenster im Schnitt, der IDR-Rücksprung nur, solange er im Schnitt bleibt;
  die Kantenverschiebung baut beide Fenster des Schnitts neu. Auswahlliste
  nach User-Entscheid mit den Schnittzeiten (Cut-In des ersten bis Cut-Out des
  zweiten Schnitts, `clipLabel`), dazu „Vorlauf … · Nachlauf …“ als Tooltip
  der Einträge mit dem, was der Clip wirklich spielt (`prePostRollToolTip`;
  eine eigene Zeile in der Knopfzeile passte mit deutschen Texten nicht in
  die Mindestbreite 660 px – gemessen 807 px nötig). Gate `preview_window_in_cut`
  (auf dem alten Stand 8 Fehler, neu 0); H.264 (Tux, 25 s): jeder
  Übergangs-Clip = zwei ganze Schnitte (202 Bilder), Drift unverändert.

- **Audit-Lauf 9: Lese-Hypothesen der Karte `cut-preview.md`** → **DONE
  (2026-09-25, Zweig `cleanup/code-audit-run9`)**. Gemessen mit Wegwerf-Sonden
  auf `make_aspect_m2v` (drei Schnitte, nur der mittlere beginnt 40 Bilder in
  4:3; Vorschau „mittlerer Schnitt mit Nachbarn“, `skipFirst`/`skipLast`) und
  im echten Hauptfenster (Tux, fünf Schnitte). Protokoll
  `CLAUDE_TMP/TTCut-ng/code-audit-run9/messungen.md` [gelöscht 2026-10-11].
  - **H1** Combo-Index als Clip-Index: Hinweis „Cut 2 starts in 4:3“ erschien
    bei „Cut 2-3“ statt „Cut 1-2“; der Neubau schrieb Clip 0 in Datei 002.
    Jetzt `TTCutPreview::clipIndexOf`, `ttPreviewClipCount`,
    `ttPreviewCutOutEntry`.
  - **H3** Sprung aufs Seitenverhältnis-Ziel außerhalb des Vorschau-Fensters →
    Eintrag 118–105 (umgedreht). Jetzt wird das Fenster um die neue Kante neu
    berechnet (`ttPreviewCutInWindow`/`ttPreviewCutOutWindow`, dieselbe Regel
    wie `createPreviewCutList`).
  - **H8 (neu beim Messen)** der umgedrehte Bereich ließ den MPEG-2-Neubau mit
    „Error in encode part!“ scheitern; die `TTException` des synchronen Tasks
    blieb ungefangen → `std::terminate` (SIGABRT, zwei Core-Dumps der Sonde).
    Jetzt fängt `ttRebuildMpeg2PreviewClip` sie und gibt `false` zurück.
  - **H9 (neu beim Messen)** MPEG-2 ohne Ton: `QFile::rename` überschreibt nicht,
    der Neubau ließ die alte `.mkv` stehen und meldete Erfolg. Jetzt Ziel löschen,
    Ergebnis prüfen (auch im Task).
  - **H4** Neubau schnitt keine Untertitel; jetzt `rebuildClipSubtitle`.
  - **H2** Drift einer Nachbar-Vorschau landete in den Zeilen 0–2 und war nur
    über die Teilliste summiert (−4/−8/−12 ms). User-Entscheid: Drift über alle
    Schnitte; jetzt in `TTAVData::onCutPreviewFinished` auf dem GUI-Thread.
  - Messfalle: `regeneratePreviewClip(0 − offset)` = −1 brach früh ab; die
    ersten „returned/NO“-Werte waren wertlos.
  - Nicht gemessen/offen: H5 (stille H.26x-Fehler) → P3; H6 (Drift des reinen
    Tonschnitts ohne Empfänger) bleibt, Karte vermerkt es.
  - Gates `preview_clip_index` (14 Prüfungen), `preview_drift_rows`.

### Spurverwaltung (Ton- und Untertitelspuren)

- **Marker für Tondatenschäden, Demux-Log, Scan-Log: drei Texte**
  → **DONE (2026-10-04, Zweig `fix/audio-data-error-texts`)**.
  - **Name** (`a4416e78`): „Tonstörungen" → „Ton-Datenfehler" (Quelltext
    „Audio data error"). Der Marker steht für entfernten Müll oder einen
    Rahmen mit falscher Prüfsumme; am Fall „Paul Panzer – Apaulkalypse"
    (AC3-Rahmen 189153, 1:40:52,9) meldet `ttcut-audiofix` `crc_bad_frames`,
    ffmpeg bestätigt es nur mit `-err_detect crccheck`, dekodiert stimmt der
    Pegel auf 0,2 dB mit der MP2-Spur überein (Ähnlichkeit je 32-ms-Block
    0,88, wie 50 von 170 Nachbarblöcken), der Anwender hört nichts.
  - **Demux-Log** (`a4416e78`): „junk removed (1300 bytes) at video frame(s)
    151322" stand dort, obwohl an der Stelle nichts entfernt wurde und die
    1300 Bytes die angeschnittenen Rahmen am Rand waren. `audiofix_report`
    schreibt je Art eine Zeile. Gate `audiofix_log_text` (auf dem alten
    Text rot); ein neuer Demux derselben Aufnahme liefert byte-gleiche
    ES-Dateien und eine gleiche `.info`.
  - **Scan-Log** (`a4416e78`): „98.8%% null" — `QString::arg` kennt `%%`
    nicht als Maskierung. Text in `TTAudioAnomalyScanTask::unsuitableMessage`,
    geprüft in `test_anomalyscan`.
- **Die eine Fehlerzeile in „1 -> N errors" von `repair_ac3_track`** →
  **geklärt (2026-10-04), kein Defekt**. Sie ist der angeschnittene Rahmen
  am Rand der Aufnahme. Gemessen an 05x08: die Rohspur aus der Aufnahme
  liegt 1554 Bytes über ganzen Rahmen und gibt mit dem Aufruf aus
  `ac3_decode_errors` genau eine Zeile, `[ac3] incomplete frame`;
  `ttcut-audiofix` meldet dafür `edge_junk_bytes=1554` und sonst nichts; die
  bereinigte Spur gibt null Zeilen. `repair_ac3_track` läuft vor der
  Bereinigung, die Zeile steht deshalb vor und nach der Kopf-Reparatur
  gleichermaßen im Zähler und verfälscht den Vergleich nicht.
- **Marker „Tonstörungen" nannte die falsche Spur** → **DONE (2026-10-04,
  Zweig `fix/audio-corruption-marker-track`, `a4416e78`)**. Der Marker trug
  eine Spurnummer in der Reihenfolge der `.info`; die Tonliste sortiert AC3
  nach vorn und lässt sich umordnen. Am Fall „Paul Panzer – Apaulkalypse"
  (`.info`: MP2 vor AC3, Schaden in der AC3-Spur) stand „Spur 2", in der
  Liste war Spur 2 die MP2-Spur — vom Anwender so gelesen. Jetzt nennt der
  Marker den Dateinamen der Spur (erste Spalte der Tonliste):
  „Tonstörungen: 151322–151322 (…_deu.ac3)". Die Marker-Erzeugung liegt in
  `TTAVData::audioCorruptionPoints`. Gate `audio_corruption_marker` (auf
  dem alten Stand rot: „(track 2)"). Marker in gespeicherten Projekten
  behalten ihren alten Text.

- **Audit-Lauf 8: Lese-Hypothesen H1–H7 der Karte `track-management.md`**
  → **DONE (2026-09-25, Zweig `cleanup/code-audit-run8`)**. Alle zur Laufzeit
  gemessen, bevor gebaut wurde (Protokoll `CLAUDE_TMP/TTCut-ng/code-audit-run8/messungen.md` [gelöscht 2026-10-11]).
  - **H1** `.info`-Sprachen beim normalen Öffnen nie angewandt: geparkt unter
    `(Item, Fund-Index)`, die Spuren kamen mit `order −1`. Gemessen: `.info`
    sagt `ita`, Spur hatte `und`. Jetzt nach Dateipfad geparkt, vor der
    Sortierung angewandt; `und` aus der `.info` zählt nicht. Gate `track_persist`.
  - **H2** Untertitel mit `<Order>-1` gespeichert (gefundene und von Hand
    hinzugefügte behielten −1, der Schreiber nahm `item.order()`). Gemessen:
    zwei SRTs, nach dem Neuladen `ita/222` → `eng/0`, Reihenfolge verloren.
    Jetzt sichtbare Position als `<Order>`, alte Dateien per Abschnittsnummer,
    Projekt-Reihenfolge beim Laden wiederhergestellt. Gate `track_persist`
    (H2, H2b für alte Dateien).
  - **H3** `audioLanguagePreferenceChanged` ohne Empfänger (Kommentar
    versprach Neusortierung, die seit dem User-Entscheid 2026-08-18 nicht
    gewollt ist) → Signal entfernt.
  - **H4** Längenwarnung beim manuellen Öffnen prüfte die vorher letzte Spur.
    Messfalle: Kleine Dateien kamen über `processEvents()` in
    `TTProgressBar::showBar` bzw. in der modalen Box scheinbar rechtzeitig an;
    erst eine 210-MB-Datei zeigte `audioCount` unverändert, beide Läufe
    meldeten die alte Spur (Audio 2:00,128). Jetzt Prüfung beim Eintreffen
    genau dieser Datei. Gate `track_gui` (4 FAIL auf dem alten Hauptfenster).
  - **H5** `_ger` im Dateinamen: Modell `ger`, Combo `und`. Jetzt
    `TTCut::canonicalLangCode` für Dateinamen und `.info`, unbekannte Codes
    als eigener Combo-Eintrag. Gate `track_language`.
  - **H6** Overlay blieb nach Tauschen/Entfernen auf der alten (auch einer
    entfernten) Spur. Jetzt `showSubtitleTrackZero()` bei jeder Listen-
    änderung und nach dem Neuladen. Gate `track_gui`.
  - **H7** geparkte Werte überlebten ihr Item (roher Zeiger als Schlüssel).
    Jetzt beim Entfernen/Leeren/abgebrochenen Laden verworfen — bewusst nicht
    am Pool-Ende, weil der Pool das Ende einer Aufgabe vor dem Fertig-Handler
    von `TTAVData` erfährt. Kein beobachtbares Gate.
  - Nicht gebaut, als Projekte in `TODO.md`: Freigabe entfernter Streams (P7),
    gemeinsame Vorlage der Spur-Listen (P6).

### Smart Cut (H.264 / H.265)

- **Absturz beim Neukodieren am Schnittende ohne dekodierte Bilder** →
  **DONE (2026-12-25, Zweig `fix/cutlist-teardown-crash`)**, Spec
  `docs/superpowers/specs/2026-12-25-two-crashes-design.md`, Belege
  `$TTCUT_EVIDENCE/2026-12-25-two-crashes/`.
  - `tux_h264_1080i_paff_leading_test.264`, Schnitte 20–110 und 20–112:
    SIGSEGV in `avcodec_send_frame` aus `flushEncoder`. Der für das
    Schnittende wiederverwendete, nur zurückgesetzte Decoder
    (`avcodec_flush_buffers`) lieferte 0 Bilder aus 69 AUs; ohne Bild wird
    kein Encoder angelegt.
  - Ein neu angelegter Decoder liefert 67 Bilder. Warum der zurückgesetzte
    schweigt, ist NICHT geklärt. Widerlegt: fehlende Recovery-Point-SEI (die
    Testvideos haben keine SEI), stehengebliebenes `has_b_frames` (Löschen
    ändert nichts).
  - Fix: `resetDecoderForSegment` legt den Decoder je Stück neu an;
    `reencodeFrames` meldet einen Fehler, wenn kein Bild dekodiert wurde
    (dieser Zweig hat kein eigenes Testvideo mehr).
  - Gemessen: 20 Schnitte (8 Tux inkl. HEVC 4K, 12 DF1 HD) bytegleich zum
    Stand davor, Laufzeit gleich. Gate `h264_seam_paff_tail` (91/91).

- **PAFF-Naht: Bildverlust am POC-Überlauf, 24 falsche Bilder bei einem
  Referenzbild; Test mit vorlaufenden Bildern** → **DONE (2026-12-25, Zweig
  `test/paff-seam-leading`)**, Spec
  `docs/superpowers/specs/2026-12-25-paff-seam-wrap-and-1ref-design.md`,
  Belege `$TTCUT_EVIDENCE/2026-12-25-paff-seam-wrap-1ref/`.
  - Offene Frage von 2026-12-24 „Anker verliert vor einem IDR ein Bild":
    nicht der Anker, sondern `applyPocDomainFix`. Mit Anker endet die POC des
    letzten neu kodierten Bildes direkt unter dem Kopierstart, am Überlauf
    also z. B. 8190 vor 0. Die Korrektur verglich ohne Überlauf, hielt das
    für einen Sprung und setzte das Bild auf 4096; der Decoder verwarf
    daraufhin ein Bild („no picture ooo"). Tux PAFF 310–690 mit erzwungenem
    Anker: 380 von 381, ohne die Korrektur 381 und bildgleich.
  - Nicht auf IDR beschränkt: neues Testvideo, Schnitt 80–240 (Kopierstart
    Nicht-IDR, 58 vor 0): 160 von 161. Fix: Korrektur überspringen, solange
    der Anker gesetzt ist. PAFF mit IDR-Kopierstart bleibt linear nummeriert.
  - Zweiter Fund: Testvideo mit einem Referenzbild, jede Naht 24 abweichende
    Kopien (die ganze erste Bildgruppe). Das erste Halbbild des I-Bildes gibt
    das Bild davor frei; neutralisiert bleibt ein Ersatzbild liegen und
    rutscht im zweiten Halbbild auf Referenzindex 0. Fix: keine
    Neutralisierung bei `max_num_ref_frames == 1`. Nicht gebaut: der
    allgemeine Fall (größerer DPB, den das I-Bild leert; MMCO 5) — kein
    Material.
  - Testvideos (`make_test_video.sh paff_leading`): `…paff_leading_test`
    (JM, Abstand 24, zwei Referenzbilder, `PList0References=1`,
    `IntraBottom=1` — die vorlaufenden B-Bilder brauchen das Bild vor dem
    I-Bild; ohne `IntraBottom` ist das I-Bild kein sauberer Einstieg) und
    `…paff_leading_1ref_test`. Gates `h264_seam_paff_leading`,
    `h264_seam_paff_wrap`, `h264_seam_paff_leading_1ref`.
  - Unverändert: 12 DF1-HD-Schnitte bytegleich zum Bau davor (dort greift
    die Korrektur nie), Moon Crash 131609–132400 besteht.
  - Dabei gefunden, offen in `TODO.md`: Absturz beim Neukodieren am
    Schnittende ohne dekodierte Bilder.

- **PAFF: Parsen vor Vorschau und Schnitt dauerte quadratisch lange** →
  **DONE (2026-12-25, Zweig `perf/paff-merge-linear`)**, Spec
  `docs/superpowers/specs/2026-12-25-paff-merge-linear-design.md`.
  - Auslöser: 38 s zwischen „Erstelle Vorschau-Clips" und dem ersten Clip
    (Moon Crash DF1 HD, 3,4 GB, 158531 Bilder).
  - Ursache: `TTNaluParser::mergeFieldPairsPAFF` entfernte das zweite
    Halbbild jedes Paars mit `removeAt()`; jedes Mal rückte der Rest der
    Liste nach. Gemessen mit `test_smartcut_seam` (Datei im Arbeitsspeicher,
    ein Kern): 25 % der Datei 2,9 s, 50 % 9,1 s, 100 % 31,8 s.
  - Fix: Verdichten an Ort und Stelle mit Schreibindex, gleiche Vergleiche in
    gleicher Reihenfolge. Nachher 4,3 s für die ganze Datei. Schnitt-Ausgaben
    bytegleich zum Bau davor: Moon Crash 131609–132400, Tux PAFF 310–690,
    Tux PAFF Nicht-IDR 92–240, Tux MBAFF und progressiv 300–700.
  - Kein Gate mit Zeitgrenze (lastabhängig). Nicht geändert: Der Parser läuft
    weiter bei jeder Vorschau und jedem Schnitt neu.

- **PAFF-Naht mit Nicht-IDR-Kopierstart: Ruckeln und Blöcke hinter der Naht,
  „illegal short term buffer state"** → **DONE (2026-12-25, Zweig
  `fix/paff-poc-anchor`)**, Spec
  `docs/superpowers/specs/2026-12-24-paff-poc-anchor-design.md`, Belege
  `$TTCUT_EVIDENCE/2026-12-24-paff-standin-release/`.
  - Auslöser: Vorschau 5-6 von Moon Crash (DF1 HD), auch in v0.88.1.
  - Grundbefund: ffmpegs H.264-Decoder überliest das EOS-NAL (`h264dec.c`).
    Die neu kodierten Bilder („Ersatzbilder") bleiben nach der Naht im DPB.
    Die bisherige Annahme „EOS leert den DPB" war für H.264 falsch.
  - Ursache 1: Die Ersatzbilder waren ab POC 0 linear nummeriert und
    überschnitten sich mit den POCs der kopierten Bildgruppe → Ausgabe in
    falscher Reihenfolge, B-Felder mit Ersatzbildern als Vorlage (Naht
    131609: 30 Kopien falsch). Fix: POC-Anker wie bei Nicht-PAFF. Bei
    IDR-Kopierstart bleibt PAFF linear: mit Anker fehlte dort ein Bild (Tux
    PAFF 310–690: 380 von 381; Grund nicht untersucht).
  - Ursache 2: Der Ausgabe-SPS erlaubt 8 Referenzbilder, die Encoder-Slices
    nutzen das Gleitfenster, die Quelle gibt nur per MMCO 1 frei. Bis zu 8
    Ersatzbilder liegen an der Naht im DPB; die Quelle gibt nur die frei,
    deren `frame_num` sie zufällig nennt. Der Rest gerät in die
    Standard-Referenzlisten kopierter Felder und stößt beim
    `frame_num`-Überlauf auf ein kopiertes Bild. Fix: `planStandinRelease`
    spielt die Markierung der kopierten AUs nach (`ttPlanStandinRelease`),
    `ttPrependMmcoReleaseInAU` gibt die übrigen Ersatzbilder und die Ziele
    der geleerten Befehle im ersten Referenzbild hinter den vorlaufenden
    Bildern frei.
  - Gemessen: neues Testvideo `tux_h264_1080i_paff_nonidr_test.264`,
    Schnitt 92–240: vorher 147 von 149 Bildern und 7 Meldungen, nachher alle
    Urteile bestanden, 0 Meldungen. Moon Crash 131609–132400: 792 Bilder,
    0 Meldungen, alle Kopien bitgleich. 12 DF1-HD-Schnitte, ein Thread:
    „illegal …" vorher in 12, nachher in 0; 8 ganz ohne Meldung, 4 behalten
    je 2 „mmco: unref short failure" (Annahme, nicht je Schnitt geprüft: die
    Quelle nennt ein Bild, das älter ist als die Ersatzbilder).
  - Verworfen: Gleitfenster in den Encoder-Slices nachbilden (weniger
    Ersatzbilder, aber eines bleibt liegen); die letzten 8 Ersatzbilder
    pauschal freigeben (bei vorlaufenden Bildern mehr Meldungen als vorher).
  - Messfallen: `gate_h264_seam.sh` hielt die Prüfsummen des Originals je
    Dateiname vor (nach Neuerzeugen des Testvideos falsches COPY-Urteil);
    ffmpegs Frame-Threads erzeugen auf echtem PAFF eigene „illegal …"-Zeilen;
    „Last message repeated" zählte als harter Fehler. Alle drei behoben.
    JM mit zwei Referenzbildern ergibt kein sauber einsteigbares I-Bild
    (Kaltstart: kein Bild stimmt) — das Testvideo nutzt eines.
  - Gates `h264_seam_paff_nonidr`, `h264_standin_release` neu. Offen: kein
    Repository-Test mit vorlaufenden Bildern (nur die Messreihe).
- **PAFF-Naht: kopierte Bilder wichen vom Original ab** → **DONE
  (2026-12-24, Zweig `fix/paff-mmco-leading-pics`)**, Spec
  `docs/superpowers/specs/2026-12-24-paff-mmco-neutralization-design.md`,
  Belege `$TTCUT_EVIDENCE/2026-12-24-paff-seam-mmco/`.
  - Ursache: die MMCO-Neutralisierung leerte pauschal die ersten 32 kopierten
    AUs. PAFF-Quellen brauchen diese Befehle (Log „17 bits removed" auf
    P-Feldern); ohne sie wirft das Gleitfenster andere Bilder aus dem DPB, und
    die kopierten Bilder danach driften bis zur nächsten Bildgruppe.
  - Gemessen (`gate_h264_seam.sh … 25 injectmap`): Tux-PAFF 310–690 vorher
    42 abweichende Kopie-Positionen, DF1-HD-PAFF (Moon Crash, The Stolen,
    Entenfellner, je 4 Schnitte) 16–36 in 11 von 12. Ganz ohne
    Neutralisierung: 0 bzw. ≤ 3, aber die vorlaufenden Bilder des
    Kopier-Keyframes zerfallen (SSIM bis 0,595).
  - Fix: nur vom Nicht-IDR-Kopier-Keyframe bis zu seinem letzten
    vorlaufenden Bild (`lastLeadingPicAu`), sonst gar nicht. Ergebnis: Tux 0,
    alle 12 echten Schnitte ≤ 3 (genau die vorlaufenden Bilder, SSIM
    ≥ 0,995). Verworfen: „Keyframe bis letztes vorlaufendes Bild, immer"
    — Moon Crash 5521 (Keyframe ohne vorlaufende Bilder) hatte dann 33.
  - Gate `h264_seam_paff` neu. Warum der Juli-Check es nicht sah: nach
    Defekt A (2026-07-20) wurde PAFF nur auf Gleichheit mit dem vorigen Bau
    geprüft, nicht gegen die Quelle.
  - Offen, eigener Fehler: 4× „illegal short term buffer state detected"
    in jeder Ausgabe aus echtem PAFF, in jeder Variante; fehlt in den Quellen.

- **B-Frame-Reorder über die Kopiergrenze: kein Leak mehr** → **DONE
  (2026-03-08, `b52ac86b`, v0.61.5)**; exakt seit `afdda3af` (2026-06-13).
  - Vorher (v0.61.4, „Case B"): lag der Cut-In in Anzeigereihenfolge hinter
    dem Kopier-Keyframe, ließ der Schnitt bis zu `reorder_delay` Bilder von
    vor dem Cut-In durch, um einen POC-Bruch zu vermeiden.
  - `b52ac86b` legte Case A und B zusammen: beide verlängern das Neu-Kodieren
    bis zum nächsten Keyframe. `afdda3af` prüft die Überschneidung exakt über
    die Anzeige-Tabelle: zeigt ein AU in `[streamCopyLimit, nextKF)` vor
    `startDisplay` an, wird bis `nextKF` neu kodiert
    (`selectFramesByDisplayOrder`, Log „Boundary crossing: … extending
    re-encode to keyframe").
  - Lesebefund 2026-12-24: im heutigen Code gibt es keinen Zweig mehr, der
    Bilder durchlässt. Der alte Satz stand bis dahin noch in `TODO.md`
    (Known Limitations, „Cut point stutter") und im Wiki (berichtigt in
    `57ca28f`).

- **Ein Bild ohne Slice machte die ganze Aufnahme unschneidbar** → **DONE
  (2026-10-13, Zweig `fix/h26x-au-without-slice`)**, Spec
  `docs/superpowers/specs/2026-10-13-au-without-slice-design.md`.
  - Anlass: „The Rookie 07x12" (H.264 720p50, 5 VDR-Dateien, 500 s
    Signalverlust) — jeder Schnitt endete mit „display-order map unavailable
    or misaligned (map 184960 vs 184961 AUs)".
  - Gemessen (master `5ea3d899`, frischer Demux): die zwei Bild-Zerleger
    unterscheiden sich an genau einer Stelle. AU 139452 (Dateiposition
    3810673552, in `es_missing_ranges` 139093-139964) bestand nur aus AUD und
    einer SEI von 16866 Bytes; vor den Slice-Bytes steht `00 04 00 01` statt
    eines Startcodes. `TTNaluParser::buildAccessUnits` begann bei jedem AUD
    ein neues Bild und zählte dieses mit; libav (`TTFrameIndexer`, daraus die
    Anzeige-Tabelle) hängt die Bytes vor das nächste Paket (54134 = 16872 +
    37262). Alle übrigen 184960 Startpositionen deckten sich.
  - Ein einzelner solcher Fehler in einer sonst heilen Aufnahme reicht:
    erzeugte TS mit AUDs (libx264 und libx265), ein Slice-Startcode auf
    `00 04 01` gesetzt, durch `ttcut-demux` → Parser 500, Indexer 499, Schnitt
    rc 1; die unbeschädigte TS zählt gleich. `ttcut-demux` meldet die Stelle
    von selbst (`es_missing_ranges=251-252:20`), ein eigener Marker war
    deshalb nicht nötig.
  - Änderung: ein AU endet an einem AUD oder an einem Slice mit
    `first_mb_in_slice == 0` nur noch, wenn es schon ein Slice enthält; die
    Einheiten ohne Slice gehören zum nächsten Bild — die Zerlegung, die libav
    macht. Gilt für H.264 und H.265 (eine Funktion).
  - Belege: Gate `au_without_slice` (Fälle h264/hevc, je drei Prüfungen;
    am alten Stand je zwei rot: 500 gegen 499, Schnitt rc 1), Prüfprogramm
    `test_au_count_match`. AU-Auflistung vorher/nachher an Aufnahmen mit
    AUDs (jedes Bild beginnt mit einem): Moon Crash (PAFF, 158531 Bilder),
    ServusTV (MBAFF, 162530), Designermode (HEVC 2160p50, 178224) gleich,
    beide Zerleger zählen dort gleich; 07x12 gleich bis auf die zwei AUs,
    die eines wurden. Die sieben Tux-Videos sind ebenfalls gleich, tragen
    aber keine AUDs und prüfen damit nur den Zweig „erstes Slice". 07x12 mit
    dem Korpus-Projekt geschnitten (45616–144623, enthält die Stelle): rc 0,
    99008 Bilder, 1980,17 s; die SEI (16863 Bytes) und das Slice (37215
    Bytes) stehen unverändert in der Ausgabe; Dekodierung des Abschnitts
    zwischen den Schlüsselbildern 139114 und 139768: 203 Fehlerzeilen in der
    Quelle, 203 in der MKV, je Art gleich viele.
  - Nicht geprüft: der Ton der geschnittenen 07x12; ein Schnitt der drei
    Vergleichsaufnahmen mit dem neuen Stand; ob die zwei Zerleger noch auf
    andere Weise verschieden zählen können — die Prüfung in `smartCutFrames`
    bleibt dafür stehen.

- **Bit-Stream-API in `extern/` vereinheitlichen** → **DONE (2026-09-23,
  Zweig `refactor/bitstream-unification`)**, Spec
  `docs/superpowers/specs/2026-09-23-bitstream-unification-design.md`.
  - War: nicht zwei, sondern **drei** Bit-APIs (`TTNaluParser::readBits` /
    `readExpGolombUE/SE`, die dateilokalen `sps*`-Helfer in
    `extern/ttessmartcut.cpp`, `THevcBitReader/Writer` in
    `extern/tthevcseam.cpp`), zwei Paare für Emulation Prevention und vier
    Durchläufe des H.264-SPS-Kopfs. Die Smart-Cut-Helfer waren `static` in
    einer 5101-Zeilen-Datei und nur über ganze Schnitte geprüft; Scaling-
    Matrizen, `poc_type 1`, 4:4:4, VUI mit HRD erreichte keine Fixture.
  - Umbau: `avstream/ttbitstream` (Leser mit Fehler-Flag, anhängender
    Schreiber, `ttOverwriteBits`, `ttRbspFromNal`/`ttNalFromRbsp`),
    `avstream/tth264syntax` (`ttParseH264SpsHeader`, ein Durchlauf für
    `TTNaluParser` und Smart Cut), Helfer unverändert nach
    `extern/tth264bitstream.{h,cpp}` verschoben (`ttessmartcut.cpp` 5101 →
    3184 Zeilen), dann alle Nutzer umgestellt und die alten APIs gelöscht.
  - **Befund EPB (behoben):** `parseH264SpsBasics` las die SPS ohne
    Entfernen der EPB-Bytes. Synthetische SPS mit EPB vor
    `frame_mbs_only_flag` (große `poc_type-1`-Offsets): falsch gelesene
    POC-Zykluslänge, `frame_mbs_only_flag` blieb unbekannt → Feldstream als
    Framestream. Reichweite gemessen: 0 von 8 echten Dateien (5 Tux-Fixtures,
    3 DVB-Aufnahmen) — deren EPB liegen alle in der VUI. Gate
    `test_sps_basics_epb` (rot vor, grün nach dem Fix).
  - **Befund Hänger (behoben):** Lesen am Pufferende lieferte `ue()` = 2³¹−1;
    die MMCO- und RPLM-Schleifen in `neutralizeMmcoInAU` (Quell-AUs direkt
    nach der Naht) und in `rewriteEncoderSliceForSourceSps` enden nur bei 0
    bzw. 3. Gemessen: 4 von 5 abgeschnittenen Slices hingen (10-s-Wächter).
    Fix: Schleifenwächter am Datenende, `num_ref_idx` auf 31 begrenzt.
    Das Code-Review fand danach zwei Lücken, beide per Harness belegt und
    behoben: Mehr als 31 Null-Bits mitten in der Liste setzen den Fehler
    des neuen Lesers, ohne das Ende zu erreichen (der Wächter prüft jetzt
    `error() || atEnd()`), und ein Header, der erst nach den Schleifen
    abbricht, wurde noch umgebaut (jetzt: unverändert bzw. verworfen).
    Gate `test_h264_truncated_slice` (7 Fälle + 2 Urteile).
  - Belege: `test_h264_syntax_golden` — 495 Zeilen (Fixtures, Vektoren unter
    `tools/diag/testdata/h264-syntax/`, handgebaute SPS/Slices/Streams),
    aufgezeichnet mit dem alten Bit-Layer, nach jeder umgestellten Gruppe
    identisch; gcov über den Golden-Satz: `tth264bitstream.cpp` 37 nie
    ausgeführte Zeilen, alle Logging oder defensiv. EPB-Differenztest
    (alle Folgen ≤ 4 Byte über {00,01,02,03,FF}, 10⁵ Zufallsfolgen) gegen
    beide alten Paare ohne Abweichung. `gate_cut_identity.sh` 5/5 nach
    jedem Schritt, `test_hevc_seam roundtrip` auf der Referenz-Schnitt-
    ausgabe unverändert, `run-gates.sh` 96 PASS (einziger FAIL
    `aspect_autocut`, Umgebung: `LANGUAGE=de` sticht `LC_ALL`, schon in der
    Baseline).
  - Bewusst offen: HEVC `scaling_list_data` mit expliziten Listen, positive
    RPS-Einträge und die Fehlerzweige der CRA-Probe deckt der Golden-Satz
    nicht ab. `neutralizeMmcoInAU` parst `redundant_pic_cnt` nicht (nur
    Baseline/Extended), die Encoder-Umschreibung keine B-Slices (Re-Encode
    mit `bf=0`). Breitere EPB-Reichweite auf dem NAS-Korpus nicht gemessen.
  - **Review-Nacharbeit (User-Entscheid: alle fünf offenen Punkte), jeder
    Punkt erst per Harness als FAIL belegt:**
    abgeschnittene SPS gilt jetzt als unvollständig (`frame_mbs_only_flag`
    unbekannt statt 0, keine erfundene `frame_num`-Breite; `test_sps_basics_epb`);
    `ttNeutralizeMmcoInAU` kopiert CAVLC-Slice-Daten bitgenau bis zum Stoppbit
    statt CABAC-Ausrichtung (`test_h264_mmco_neutralize`, golden.txt gezielt in
    genau zwei Zeilen geändert — die zwei handgebauten CAVLC-Slices);
    nicht umschreibbare Encoder-Slices werden gezählt, geloggt und nach dem
    Schnitt als Frame-Liste mit „Ergebnis behalten"/„Verwerfen" und Kopieren in
    die Zwischenablage vorgelegt (`test_unrewritten_frames`); die sieben
    Annex-B-Scanner und die zwei HEVC-Helfer sitzen auf `avstream/ttannexb`
    (golden identisch); die global gewordenen Helfer tragen das tt/TT-Präfix.
    Danach `run-gates.sh` 98 PASS, Cut-Identität 5/5, HEVC-Round-Trip gleich.

- **H.264 gemischt MBAFF+PAFF (08x04-Korpus) — Befunde B, D, E** → **GELÖST
  (2026-07-19)**. Wurzel war der TS↔ES-AU-Nummerierungs-Drift der
  `es_extra_frames`, Spec
  `docs/superpowers/specs/2026-07-19-es-extras-field-awareness-design.md`.
  Verschoben aus `TODO.md` beim v0.82.2-Abgleich; offen blieb dort nur der
  PAFF-**Playback**-Fehler unter mpv.
  - **Befund B — Decode-Hänger** beim Navigieren auf ein PAFF-Feldpaar-AU
    (`46d3dcb`): Index-Adopter erben jetzt den PAFF-Zustand des Owners
    (`adoptStreamMetadata`); Diag `test_adopt_paff`. Die Crash-Variante
    (SIGABRT in `avcodec_send_packet`) ist als Folge des beseitigten
    EOF-Drains plausibel, aber nicht formal bewiesen (GUI-Soak ohne Crash
    bestanden). Der Core-Dump `core.456277` wurde am 2026-07-31 gelöscht; ein
    Backtrace wäre ohnehin unbrauchbar, weil das Binary seit dem 19.07.
    vielfach neu gebaut ist. Nachprüfbar nur über einen neuen Repro-Lauf auf
    dem 08x04-Korpus.
  - **Befund B kam zurück — und wurde am 2026-08-28 strukturell geschlossen**
    (`d8ed08e5`, gemergt als `a1aa31e4`). Der Fix vom 19.07. gab die
    Strommetadaten nur über `provideFrameIndexTo()` weiter und hielt in seiner
    Spec fest: *„All adopters share the one adoption path, so all are
    covered."* Das war schon beim Schreiben unwahr — **fünf** Stellen riefen
    `setFrameIndex()` nackt auf: der Zeitsprung-Worker
    (`gui/ttquickjumpworker.cpp`), der Suchtask und seine N Sub-Dekoder
    (`data/ttsearchtask.cpp`) und die zwei Analyse-Wrapper
    (`gui/ttcutmainwindow.cpp`). Der Header nannte den Quickjump-Sonderweg
    sogar ausdrücklich.
    - **Symptom:** Der Zeitsprung-Dialog fror nach Auswahl eines Bildes
      minutenlang ein; bei Intervall 1 blieben Kacheln leer.
    - **Messung:** `06x03` (H.264 PAFF, 80 613 Frames), Anzeigebild 3566 →
      **72 675 ms** über den Quickjump-Weg gegen **13 ms** über die beiden
      metadatenführenden Wege. Danach 13 ms; ein absichtlich falsch
      versorgter Adopter scheitert in **325 ms** statt 71 062 ms.
    - **Wurzel der Blockade:** `~TTQuickJumpDialog` gibt den Task-Pool frei,
      dessen `cleanUpQueue()` auf `QThreadPool::waitForDone()` wartet — im
      GUI-Thread, aus dem Destruktor eines **Stack-Objekts** in
      `TTCutMainWindow::onQuickJump`. Der Live-Backtrace zeigte den
      Hauptthread bei **0 CPU** genau dort; das widerlegte sowohl die
      Ressourcen- als auch die Deadlock-Hypothese.
    - **Vier Defekte zusammen:** (A) fehlende Metadaten; (B) `guardMax` =
      Streamlänge statt Suchdistanz, also ein voller Lauf bis Dateiende je
      Fehlversuch; (C) `decodeFrame()` nicht abbrechbar, `mIsAborted` war ein
      nacktes `bool`; (D) das blockierende Warten. **D bleibt bewusst ohne
      Zeitgrenze** — eine abgelaufene Frist zerstört den Pool, während eine
      Task noch hineinsignalisiert.
    - **Struktureller Schutz:** `TTFrameIndexBundle` trägt Index und
      Metadaten als einen Wert, `setFrameIndexEntries` ist privat. Ein
      Adopter *kann* den Index nicht mehr ohne Metadaten bekommen — der
      Rückfall ist ein Compilerfehler, keine Regel zum Merken.
    - **Belege:** Diag `test_index_bundle_adopt` (auch mit
      `BREAK_METADATA=1`), `test_decode_cancel`, `test_adopt_paff`; Regression
      über MPEG-2, H.264 progressiv, H.265 UHD und ein zweites PAFF-Sample,
      alle ohne `WARNING: null image`. Spec
      `docs/superpowers/specs/2026-08-28-frame-index-bundle-design.md`, Karte
      `docs/code-map/quick-jump.md`.
    - **Offen geblieben** (in `TODO.md`): `decodeFrameYUV()` trägt dieselbe
      unbegrenzte Schleife weiter; `TTH26xVideoStream::ffmpegFrameIndex()` ist
      jetzt tot (entfernt im Dead-Code-Audit 2026-09-02); `cleanUpQueue()` wartet auf den **globalen** Pool, ein
      Tonanomalie-Scan ohne Abbruchsignal begrenzt die Wartezeit weiterhin.
  - **Befund E — Smart-Cut-Re-Encode liefert uniform graue Frames**
    (`8dfda6d`): der SPS-Unification-Rewriter schrieb/las die
    CABAC-Alignment-Bits unbedingt; endete der umgeschriebene Slice-Header
    exakt byte-aligniert (08x04: 42+6 = 48 Bits am ersten IDR), schob ein
    falsches 0xFF-Byte die Payload weg → Slice still verworfen, Frame grau
    concealed, bf=0-P-Frames trugen das Grau bis zum Copy-IDR. Alignment
    jetzt spec-bedingt (H.264 7.3.4) auf Lese- und Schreibseite; Details in
    `docs/code-map/smart-cut.md`, Diag `tools/diag/test_feed_decode`.
  - **Befund D — H.264/H.265-Standbild-Aspect fehlt**: `showVideoFrame()`
    korrigiert im FFmpeg-Zweig jeden SAR≠1:1 in Upscale-Richtung
    (Breite×SAR, z.B. 720×576 SAR 16:11 → 1047×576), Quelle
    `TTFFmpegWrapper::sampleAspectRatio()` (Codec-Kontext,
    codecpar-Fallback). MPEG-2-Pfad unverändert. Spec
    `docs/superpowers/specs/2026-07-19-h26x-still-aspect-design.md`, Diag
    `tools/diag/test_sar`.

- **`av_packet_alloc`-Fehlschlag schnitt das Segment still ab** → **GELÖST
  (2026-08-15)**. Zwei Stellen (`decodeFramesIntoList`, `runEncodePass`)
  antworteten mit `break` und die Funktion meldete Erfolg; jetzt
  `setError` + `return false` wie jeder andere Fehler derselben Schleifen
  (`flushEncoder` tat es schon richtig). Nur bei gescheiterter
  Speicheranforderung erreichbar — deshalb ohne Repro, als Angleichung.
  Regression: `test_h26xcut_abort` (none), `test_smartcut_abort` (Achtung:
  braucht sein festes Ausgabeverzeichnis `CLAUDE_TMP/TTCut-ng/cut-abort/` [Material verloren 2026-08-16];
  nach einem Temp-Aufräumen schlägt er auch auf unverändertem Stand fehl).

- **H.265 Smart Cut: RASL-Verlust an der Non-IDR/CRA-Naht (Defekt A,
  H.265-Teil)** → **DONE (2026-07-21, branch `feature/hevc-seam-rasl`)**
  - War: Der EOS an der Naht verwarf die RASL-Bilder des Copy-Start-CRA still
    (`NoRaslOutputFlag=1`, exakt das RASL-Fenster, 0 Fehler). Mux-Zeitachse
    inhaltstreu → Symptom = ~200-ms-Standbild pro Naht, kein Sync-Drift.
    **User-Entscheid 2026-07-20: nicht akzeptabel.**
  - Fix: RASL-erhaltende Naht (`planHevcSeamFix` + neues Modul
    `extern/tthevcseam.{h,cpp}`) — Quell-Parametersätze ab Segmentbeginn,
    kein EOB an der Naht, Encoder-PPS auf freier `pps_id`, Slice-Rewrite
    (IDR→CRA-Demotion, POC-Ankerung, RPS-Retain-Erweiterung). Encoder-SPS
    wird gemessen statt angenommen; jede Preflight-Absage fällt auf die
    bisherige Naht zurück und meldet das im Schnitt-Fortschritt.
  - Belege: synthetisch 237/237 Frames (vorher 233), Designermode 4K und
    Astra HLG je 301/301 (vorher 294), 0 Dekoderfehler, Kopie ab Copy-CRA
    bit-identisch, RASL-SSIM 0,997–0,9997; SES-IDR-Material und alle
    H.264-Gates unverändert (byte-identisch zu master).

- **H.264 Smart Cut: EOS+Non-IDR-Naht beschädigt Leading-Pics des Copy-Start-Keyframes**
  → **DONE (2026-07-20, branch `feature/defect-a-seam-unification`)**
  (Defekt A, BESTÄTIGT 2026-07-16; H.264-Teil GEFIXT 2026-07-20)
  - **Fix:** Non-IDR-Copy-Starts mit Leading-Pics nehmen jetzt die
    Unification-Branch (`seamNeedsUnification`-Trigger, Probe
    `kfHasLeadingPics`); IDR- und Leading-Pic-freie Nähte bleiben auf dem
    byte-identischen Standard-Pfad. Zwei dabei freigelegte, vorbestehende
    Unification-Defekte mitgefixt: RPLM-Kurzzeit-Diffs werden aus der
    modularen Encoder-PicNum-Domäne (MaxPicNum 16, Voll-Zyklus-Padding!)
    in die lineare Quell-Nummerierung übersetzt; MMCO-Neutralisierung nur
    noch bei PAFF. Gates: Synthetik 160/260/349, MBAFF 500, Petro 900
    (96 harte Fehler → 0) + 1500 alle PASS; PAFF/IDR byte-identisch;
    MKV-PTS monoton. Qualitäts-Gate `tools/diag/gate_h264_seam.sh`.
    Rest-Artefakt: 1 gutartige `mmco: unref short failure` pro Naht auf
    Material mit periodischen MMCOs (Ketten-Neuaufsatz, pixel-neutral).
  - Nach dem EOS am Re-Encode→Stream-Copy-Übergang ist der DPB leer; die
    Leading-B-Frames des Non-IDR-Copy-Start-Keyframes referenzieren Vor-Naht-Bilder.
    Die frame_num-Brücke lässt diese Referenzen **still auf falsche Bilder** auflösen
    (bf=1: 1 Frame verloren + korruptes Duplikat, 0 Decoder-Fehler; real ONE-HD
    720p50: 3 korrupte Frames = Reorder-Tiefe, `mmco: unref short failure`).
  - Reichweite: ARD/ONE progressive HD ist durchgehend non-IDR → jeder
    frame-genaue Cut-In über die Standard-Branch betroffen (~60–120 ms Glitch).
    Auch die (gefixte) Unification-Branch zeigt an der Naht dasselbe
    Rest-Fenster (34 Frames Drift, SSIM ≥0,84, keine Artefakte).
  - Alte Schutz-Annahme widerlegt: Die Boundary-Crossing-Extension feuert bei
    Mitten-GOP-Cuts NIE (nur wenn Leading-Pics vor dem Cut-In anzeigen) —
    `has_b_frames≥2` schützt nicht.
  - **H.265-Teilfrage GEMESSEN (2026-07-17): ja, Frame-VERLUST statt Korruption.**
    Synthetik x265 open-gop bf=4 (CRA-Keyframes), Cut 160..400: 237 statt 241
    Frames, 0 Decoder-Fehler — die 4 RASL-Pictures des Copy-Start-CRA
    (Display 196–199) werden nach dem EOS still verworfen (`NoRaslOutputFlag=1`).
    ~~Folge-Verdacht (noch zu messen): fortlaufende Mux-Timestamps ⇒ ~160 ms
    A/V-Verschiebung ab der Naht bei 25fps.~~ → widerlegt, s. Mess-Session.
  - **Mess-Session 2026-07-20 (Design-Entscheid steht noch aus):**
    - **Extension-Hypothese als Fix-Richtung WIDERLEGT.** Jeder Mitten-GOP-Cut
      sitzt schon heute an einem "nächsten Keyframe"; die verschobene Naht ist
      strukturgleich. Auf IDR-freiem bf=3-Material (Keyframes alle 50) zeigen
      zwei Standard-Branch-Nähte (KF 199 mit 1 Leading-B, KF 297 mit 3)
      dieselbe Schadensklasse: **der KF wird N Display-Slots zu früh
      ausgegeben, die N Leading-Bs kommen danach und sind still korrupt**
      (Hash matcht kein Quellbild; 0–1 Decoder-Fehler; Rest ab KF
      bit-identisch). Rekursion unmöglich: auf IDR-freiem Material hat jeder
      Ziel-KF wieder Leading-Pics.
    - **Schwere = Branch-Lotterie** (POC des Copy-Start-KF entscheidet
      pocBridgeable): dieselbe Naht-Klasse über die Unification-Branch
      (KF 248, 2 Leading-Bs) liefert korrekte Reihenfolge + **richtigen Inhalt
      in Re-Encode-Qualität** (SSIM 0,973/0,981; Nachbar-Baseline 0,92;
      Kreuz-SSIM 0,906), 0 Fehler, ab KF bit-identisch. Die
      MMCO-Neutralisierung + POC-Domain-Kontinuität der Unification-Naht
      erreichen das "Standins statt Korruption"-Ziel MIT EOS.
      ⇒ Evidenz-gestützte Fix-Richtung H.264: der Standard-Branch-Naht die
      Unification-Naht-Behandlung geben (statt Extension oder EOS-Verzicht).
    - **H.265: Verlust wandert exakt mit** (Cut 210..450, Naht am nächsten
      CRA 246: wieder genau 4 RASL-Frames weg, 0 Fehler, Rest bit-identisch).
    - **A/V-Shift-Verdacht WIDERLEGT** (echte Mux-Pipeline via neuem Diag-Tool
      `tools/diag/test_mkvmux`, app-getreu inkl. `outputDisplayOrder`):
      RASL-AUs bekommen eigene PTS-Slots, die MKV-Zeitachse bleibt
      inhaltstreu (PTS-Sprung 1,400→1,600 s an der Naht, Gesamtdauer voll
      9,64 s). Symptom = **200-ms-Standbild** an der Naht (4 verlorene Slots
      + Frameabstand bei 25fps), **kein kumulativer Sync-Drift**.
    - H.264 im MKV: Container-PTS tragen die korrekten Slots (KF 1,600 s,
      korruptes B 1,560 s; nicht-monoton in Decode-Reihenfolge) — die
      ES-Inversion wird bei PTS-treuer Präsentation maskiert; sichtbares
      Symptom = N korrupte Frames + PTS-Wobble (deckt sich mit realem
      60–120-ms-Glitch).
  - Repro: `tools/diag/test_smartcut_seam`, `tools/diag/test_mkvmux`; Karte
    [docs/code-map/smart-cut.md](docs/code-map/smart-cut.md); Artefakte
    `CLAUDE_TMP/TTCut-ng/eos_nonidr/` [Material verloren 2026-08-16].

- **H.264 Smart Cut: SPS-Unification zerstört progressive Quellen** →
  **FIXED** (2026-07-16, Defekt B) — Slice-Rewriter ließ bei poc_type-2-Encoder
  (progressiv) das von der Quell-SPS verlangte `pic_order_cnt_lsb` weg → alle
  Header ab dort bit-verschoben (real: 495 Decoder-Fehler, 13/1001 Frames weg).
  Feld wird jetzt eingefügt (verankerte POC-Nummerierung). MBAFF-Unification und
  Standard-Branch byte-identisch. Details CHANGELOG (Unreleased) + Karte.

- **Smart Cut Quality Test Suite** → **DONE** (`tools/ttcut-quality-check.py` + `verify-smartcut` skill)

- **HEVC CRA-only Stream: Smart Cut Verifikation** → **DONE** (v0.72.0)
  - Testfall: `Ausdrucksstarke_Designermode.265` (HEVC 4K 3840x2160, 50fps, CRA-only, has_b_frames=5)
  - Der reale Verifikationslauf im Zuge der Display-Order-Map-/RASL-Arbeit deckte
    zusätzlich einen echten Bug auf: die Display-Order-Map rankte die RASL-Leading-
    Pictures des ersten CRA, die jeder konforme Decoder (ffmpeg/mpv) verwirft →
    HEVC-Framezahl inflationiert, jede Framenummer um eine Konstante (+7 auf dem
    Referenz-DVB-Stream) verschoben. Fix: `TTLeadingPicClassifier` erkennt
    verworfene RASL dynamisch (NAL-Typ + `NoRaslOutputFlag`), sie werden aus der
    Display-Dimension gedroppt (`f85d659`, `455f9f3`, `6dc0ccf`).
  - Verifiziert end-to-end: `decodeFrame(N)`/Suche/Cut landen auf ffmpeg-Display-
    Frame N (Pearson r ≈ 1.0); voller HEVC-Cut startet exakt beim gewählten
    Display-Frame (keine Werbe-/Logo-Frames am Anfang); keine "backward
    timestamps"/"co located POCs". CRA korrekt nicht als IDR → Re-Encode
    (`ttnaluparser.cpp` / `ttessmartcut.cpp`).

- **Smart Cut Performance: mmap statt QFile für Stream-Copy** → **IMPLEMENTIERT** (2026-03-28, commits d80b918 + 2f3bb69)
  - `accessUnitPtr()` für Zero-Copy mmap Frame-Zugriff, Bulk-Write für ungepatche Segmente
  - Funktionale Verifikation de-facto erledigt: nachfolgende Smart-Cut-Refactors (reencodeFrames-Split
    9f31ede, buildFrameIndex-Split 38bb6ea) wurden bit-identisch via `ffprobe show_packets` verifiziert —
    der mmap-Pfad ist dabei mit abgedeckt. Offen bleibt nur eine optionale dedizierte Performance-Messung.

- **Smart-Cut Code-Map Findings prüfen** → **ALLE 4 PUNKTE ERLEDIGT** (2026-07-11/12, Details unten)
  - Punkte (1)–(3) **ERLEDIGT 2026-07-11** (Branch `refactor/redundancy-safe-batch`):
    - (1) PAFF-fallback-Zweig: unerreichbar bestätigt (Bedingungsanalyse) und samt
      exklusiver toter Helfer (`convertAUToIDR`, `convertSliceNalToIDR`) entfernt —
      372 Zeilen, reine Löschung (`3191d98`).
    - (2) `realStartAU` entfernt, Debug-Ausgabe erhalten (`1c0bd2b`).
    - (3) Korrigierter Befund: **zwei** Encoder→Copy-Kopien (der Inter-Segment-Block
      ist eine andere Rechnung und bleibt); vereinheitlicht in `bridgeFrameNum` mit
      korrekter IDR-Semantik + `writeEos` für die 4 EOS-Stellen (`df20bb3`,
      `24fea34`). Verifiziert: bit-identisch auf ServusTV/Moon_Crash/Petrocelli/
      Designermode, Pixel-identisch auf gezieltem IDR-Naht-Projekt (`servus_idr`,
      Sonde `tools/diag/probe_copystart`). Nebenbefund behoben: alter Standard-Zweig
      patchte IDR-`frame_num` (Verstoß gegen 7.4.3); alter Unification-Guard
      übersprang Wrap-auf-0-Keyframes.
  - ~~**(4) Annahme `kExpectedEncoderLog2PocLsb = 4`**~~ → **ERLEDIGT 2026-07-12**
    (`4ed3a4e`..`b0e1335`): `probeEncoderPocParams()` misst die echte Encoder-SPS
    vorab (Wegwerf-libx264 mit GLOBAL_HEADER, SPS aus extradata); Konstante nur
    noch Fallback; Post-hoc-Check vergleicht Sonde↔Real (log2 UND poc_type).
    - Norm-Befund: die gefürchtete Richtung war unmöglich — H.264 7.4.2.1.1
      erlaubt minimal log2=4, die Annahme war also nie zu klein, nur ggf.
      konservativ.
    - **Neubefund:** libx264 nutzt bei progressivem bf=0 **poc_type=2** (0 nur
      interlaced). Stand seit der v0.72-Ära in der Debug-Zeile („Encoder SPS:
      … poc_type=2"), wurde aber nie gegen das poc_type-0-Denkmodell gehalten;
      der warnende Check war auf poc_type==0 gegated. Naht dort über
      EOS+frame_num (bewiesen), Routing bewusst unverändert; Meldung ist info,
      nicht warning. Byte-identisch verifiziert auf MBAFF/IDR-Naht/progressiv/
      HEVC.

### MPEG-2-Schnitt

- **Video laden hängt endlos, wenn die Datei auf 0xB8 endet** → **GEFIXT**
  (2026-08-29, Branch `fix/filebuffer-eof-loop`)
  - Symptom: „Laden dauert ewig". Tatsächlich Endlosschleife —
    `~/.cache/ttcut-ng/logfile.log.1` auf 2,5 GB gewachsen, Prozess bei 7,9 GB
    RSS, beides weiter steigend, `read_bytes` seit Sekunden bei 0.
  - Ursachenkette: die Datei endet ohne `sequence_end_code`, ihr letztes Byte
    ist 0xB8 = `group_start_code`. `createHeaderList()` baut daraus einen
    GOP-Header; dessen `readHeader()` will 4 Datenbytes, bekommt keine; der
    Fangblock in `TTFileBuffer::readByte(quint8*, int)` setzte `readPos =
    writePos` und löschte damit genau die Bedingung, die `atEnd()` prüft
    (`isAtEnd && readPos > writePos`). Die Schleife begann von vorn — pro
    Runde zwei qDebug-Zeilen und ein Header-Objekt.
  - Der Pfad wurde erst durch `add2ac84` (2026-07-13) erreichbar, dessen
    Commit-Text die Annahme festhielt, `readByte(array)` fange die Exception
    als „regular end-of-stream path" ab. Genau diese Annahme war falsch.
  - Nebenbefund derselben Zeile: der Rückgabewert war systematisch **ein Byte
    zu klein** (`writePos` statt der echten Leseposition) — betraf die
    Stream-Typ-Erkennung in `ttavtypes.cpp` und die `bytesProcessed <= 0`-Prüfung
    im Kopierpfad.
  - Zweiter Defekt, dadurch sichtbar geworden: `createHeaderList()` wertete den
    Rückgabewert von `readHeader()` nie aus, `TTGOPHeader::readHeader()` merkte
    eine Teillesung gar nicht (die 4-Byte-Überladung wirft nicht) und parste
    uninitialisierten Stack. Ein Phantom-Header blieb also selbst nach dem
    Terminierungs-Fix in der Liste — gemessen: Eintrag #172, Typ 0xb8 bei
    Offset 3999993, wo in der Datei `35 0d bb 88` steht.
  - Messfalle: **TEST.m2v trifft den Defekt nie.** Sie endet sauber auf
    `00 00 01 b7` (`sequence_end_code`), weshalb die vorhandene Cut-Matrix
    durchlief. Zufälliges Abschneiden reicht ebenfalls nicht (`end: 2` statt
    `end: 0`) — die Repro braucht gezielt ein letztes Byte, das als
    Start-Code-Typ durchgeht. `gate_headerlist_eof.sh` schneidet deshalb am
    ersten 0xB8 jenseits 4 MB.
  - Belege: `gate_headerlist_eof.sh` vorher `TERMINATES: FAIL` (16,5 Mio
    stderr-Zeilen in 30 s), nachher `VERDICT: PASS` mit 172 statt 173
    Einträgen. Originaldatei des Nutzers (678 MB): 0,67 s, 59 483 Header, alle
    auf echten Start-Codes, 2 statt 26,7 Mio stderr-Zeilen. Cut-Matrix aus
    `add2ac84` (Singles 4/10/22, Paare 9–10/10–11, Bereiche 0..3/0..10)
    unverändert exakt, 0 Decoderfehler.

- **Gemeinsame Temp-Namen in `encodePart()` + Nullzeiger in
  `firstSequenceHeader()`** → **GELÖST (2026-08-12, master `f5f51d1f`; der
  Eintrag stand danach noch als „erledigt" im TODO und wandert erst beim
  Abgleich am 2026-08-15 hierher)**
  - `TTMpeg2VideoStream::encodePart()` legte `encode.avi`/`encode.m2v` direkt
    unter `TTSettings::tempDirPath()` an und räumte am Ende jede `encode.*`
    dort weg — auch die einer gleichzeitig laufenden Instanz. Vier parallele
    `test_mpeg2cut_abort`-Läufe scheiterten 3–5 von 12 Malen mit
    Speicherabzug; einzeln liefen rund 60 Durchgänge fehlerfrei
    (→ `reference_shared_tempdir_parallel_runs` im Memory: vor jeder Deutung
    sporadischer Harness-Fehlschläge lesen). Fix: `QTemporaryDir` je Vorgang.
  - Der Absturz selbst kam aus `TTVideoHeaderList::firstSequenceHeader()`:
    `at(index)`-Zugriff vor der Bereichsprüfung; nach dem NULL-Fix wurde
    daraus ein Nullzeiger-Zugriff in `encodePart()` (8 von 12 Läufen,
    rc=139) — beides behoben, `getSequenceHeader()` wird geprüft.
  - **Richtigstellung**: Der Absturz passiert *nicht* nach dem PASS, sondern
    trifft den Kontrolllauf („restart after cancel") mitten im Video-Schnitt
    (rc=134). „Meldet PASS, stirbt beim Beenden" war eine Deutung ohne Beleg.
  - Gates: `tools/diag/gate_encode_tempdir.sh` (vorher `failed=8 dumps=5`,
    nachher `failed=0 dumps=0`), `tools/diag/test_seqheader_missing`
    (vorher rc=134, nachher NULL). Die Schwester-Baustellen (Vorschau- und
    Wiedergabe-Temp-Namen) stehen weiter offen in `TODO.md`.

- **MPEG-2-Vorschau meldete Fehlschläge als Erfolg, MPEG-2-Schnitt bemerkte
  Schreibfehler gar nicht** → **FIXED** (2026-08-13)
  - Ausgangspunkt war ein Harnisch-Fehlschlag, nicht ein Anwenderbericht:
    `test_previewcut_abort` scheiterte mit MPEG-2-Material in zwei von vier
    Fällen. Der TODO-Eintrag dazu nannte zwei mögliche Lesarten und hielt sie
    für Alternativen — gemessen waren **beide zugleich** wahr, und der
    Harnisch-Mangel verdeckte die Produktionsdefekte.
  - **Harnisch (die Maskierung):** `cutList.append(avItem, 1000, 4000)` war
    hart kodiert und passte nur zum 6000-Frame-H.264-Korpus. Auf dem
    3000-Frame-MPEG-2-Korpus existiert Frame 4000 nicht;
    `createPreviewCutList()` → `findIDRBefore(3500)` warf
    `TTIndexOutOfRangeException` (gdb `catch throw`). Weil diese Ausnahme
    zufällig genau die Signatur eines Abbruchs erzeugte (`cancel=1 exit=0
    finished=0`), **bestanden die Fälle `video` und `audio` aus dem falschen
    Grund** — zwei weitere Leertests der Art, die das Abbruch-Vorhaben schon
    sechsmal gefunden hatte. Grenzen jetzt aus `frameCount()` abgeleitet und
    per Argument überschreibbar, wie `test_mpeg2cut_abort` es längst tat; bei
    6000 Frames ergibt die Ableitung rechnerisch die alten Werte, die
    H.264-Messbasis bleibt also vergleichbar. Dieselbe harte Kodierung steckte
    in `test_cut_outcome` (`3000, 3999`) und wurde mitbehoben.
  - **`TTThreadTask::run()` verschluckte jeden Fehler** (`common/ttthreadtask.cpp`):
    der `catch(const TTException&)` band die Ausnahme nicht einmal, protokollierte
    also nichts — eine Ursache wie „Index 3500 exceeds list bounds: 3000" erschien
    nirgends —, und anders als der `TTAbortException`-Zweig darüber warf er bei
    `mIsSynchron` nicht weiter. Der `catch`, mit dem `TTCutPreviewTask` seinen
    genesteten Schnitt seit jeher umgibt, konnte deshalb **nie** feuern. Gemessene
    Folge: kein Vorschauclip wurde geschrieben, drei Fehler standen im Protokoll,
    und die Vorschau meldete „fertig".
  - **`TTFileBuffer::directWrite()` prüfte nichts** und versprach im Kommentar
    „-1 if an error occured" — bei Rückgabetyp `quint64`, wo `-1` als
    18446744073709551615 ankommt; eine Prüfung auf `< 0` hätte nie greifen
    können, und kein Aufrufer prüfte überhaupt. Ein vollständiger MPEG-2-Schnitt
    in ein nicht beschreibbares Verzeichnis erzeugte **102** Qt-Warnungen
    („device not open"), und der Task meldete `finished`. Direkt danach stürzte
    `TTAVData::onCutFinished()` über `mpCutList->at(0)` auf leerer Liste ab
    (`ASSERT`, SIGABRT, rc=134; im Paket ohne `Q_ASSERT` wäre derselbe Zugriff
    undefiniertes Verhalten). Mit der Prüfung in `directWrite` verschwindet
    **beides**: der Schnitt endet beim ersten fehlgeschlagenen Schreibvorgang
    mit „Could not write 42319 bytes to …: Permission denied", der Absturz
    tritt nicht mehr auf. `TTAVStream::copySegment()` hält seinen Puffer jetzt
    per `unique_ptr` — der neue Ausnahmeweg hätte ihn geleckt, der bestehende
    Abbruchweg tat es bereits.
  - **`onCutAborted()` meldete jeden Fehler als „Cut cancelled".** Der Code
    kannte das Problem (der Kommentar über dem Aufräumblock beschreibt es
    wörtlich und nutzt `mSyncPhaseAbort`, um die Dateien eines Fehllaufs *nicht*
    zu löschen), nur die schließende Klammer machte den Unterschied nicht mit.
    `TTThreadTask` merkt sich die Ursache jetzt in `mFailureMessage`, der Pool
    reicht sie über `lastFailureMessage()` weiter, und `onCutAborted()` wählt
    danach zwischen `CutOutcome::Cancelled` und `CutOutcome::Failed`.
    **Abweichung vom TODO-Vorschlag:** dort stand „ein zweites Signal
    (`failed(task, grund)`)" — verworfen, weil ein neues Signal alle 15
    Verbraucher von `TTThreadTask::aborted` berührt hätte (elf in
    `ttcutmainwindow.cpp`, vier im Pool), während die Fehlermeldung am Task
    genau dem Muster folgt, das `TTCutPreviewTask::errorMessage()` schon
    verwendet. Gleiches Ergebnis, kleinere Reichweite.
  - **MPEG-2-Vorschau-Abbruch** (bis dahin als eigener offener Punkt geführt,
    mit ausdrücklicher Warnung vor einer stückweisen Lösung): kein neues
    Abbruchverfahren nötig, sondern eine Weiterleitungslücke.
    `TTThreadTaskPool::onUserAbortRequest()` sendet nur an `mTaskQueue`, und
    `startNested()` trägt seinen Task dort nicht ein — beim Endschnitt liegt
    `TTCutVideoTask` per `start()` in der Queue und bekommt den Abbruch, in der
    Vorschau läuft derselbe Task genestet und bekam ihn nie. Die Prüfungen
    selbst gab es längst. `TTCutPreviewTask::onUserAbort()` reicht jetzt weiter
    (ohne Mutex, anders als bei `mpActiveSmartCut`: `cutVideoTask` lebt vom
    Konstruktor bis zum Destruktor), die Audiophase bekommt dasselbe
    Abbruch-Prädikat wie der H.264-Zweig, der `ok`-Rückgabewert von
    `cutAudioTracks` wird nicht mehr verworfen, und beide Ausgänge räumen die
    Dateien des Clips ab. Messung vorher/nachher: Abbruch bei 36 ms, Clip 1 lief
    trotzdem 2,4 s zu Ende und ließ drei Dateien liegen → Abbruch bei 268 ms,
    Lauf endet nach 1107 ms **innerhalb** Clip 1, Temp-Verzeichnis leer.
  - **Auch die Harnesse prüften material-spezifisch statt sachlich:** die
    Dialogprüfung verlangte den H.26x-Wortlaut „too damaged" (für ein fehlendes
    Verzeichnis eine falsche Diagnose — die MPEG-2-Meldung nennt stattdessen die
    Ursache), und `test_cut_outcome` prüfte auf „Cannot create output file"
    statt auf den fehlgeschlagenen **Pfad**, den seine eigene Begründung nennt.
    Beide prüfen jetzt die Sache, nicht die Formulierung einer Engine.
  - Prüfstand danach, beide Korpora: `test_previewcut_abort` 4/4 (MPEG-2 und
    H.264; `audio` mit ausgewiesenem INCONCLUSIVE, weil die Audiophase schneller
    ist als der 2-ms-Takt des Harnisch), `test_cut_outcome` 4/4 (beide),
    `test_mpeg2cut_abort` 4/4, `test_h26xcut_abort` 4/4,
    `test_audioonlycut_abort` 2/2. Spec:
    `docs/superpowers/specs/2026-08-13-preview-abort-mpeg2-design.md`.

- **MPEG-2: Cut-Out auf B-Frame verliert bis zu M−1 Frames** → **FIXED** (2026-07-12, `3b087ae`)
  - Der Block in `getCutEndObject()` (Display-Index + Bitstream-B-Zählung vermischt,
    unterdrückte den Tail-`encodePart()`) wurde ersatzlos entfernt. Die
    „Duplikat"-Begründung seines Kommentars war widerlegt: strukturell (Trailing-Bs
    zeigen VOR dem I/P an, Nachkodier-Bereich disjunkt zur Kopie) und per
    Laufzeit-A/B (8 Cut-Out-Lagen TEST.m2v inkl. Open-GOP-Grenze: keine Doppler,
    I/P-Fälle bit-identisch mit/ohne Block).
  - Regression: TEST.m2v-Matrix exakt (I/P bit-identisch zur Baseline, SSIM-Diagonale
    ≥0,97); Futurama M=4 alle B-Lagen exakt (Worst Case verlor 3 = M−1); GUI-Cut
    via `--auto-cut` byte-identisch zur Engine. Spec/Protokolle:
    `docs/superpowers/specs/2026-07-12-mpeg2-cutout-bframe-fix-design.md` (lokal),
    `CLAUDE_TMP/TTCut-ng/dupcase/REGRESSION-*.md` [Material verloren 2026-08-16].
  - Map: [docs/code-map/mpeg2-cut.md](docs/code-map/mpeg2-cut.md)

- **MPEG-2-Re-Encoder: Einzelbild-Encode kann beschädigten letzten Slice liefern**
  → **FIXED** (2026-07-13, `add2ac8`) — und die geerbte Verdachtsrichtung war
  doppelt falsch: der Encoder war unschuldig, und die frühere „Entlastung" des
  Cut-/Kopier-Pfads (dupcase/DIAGNOSE-neu10.md) ein Fehlschluss, weil auch der
  Standalone-Repro durch `cut()` lief.
  - Echte Root Cause: `TTFileBuffer::readByte()` warf am EOF nie, sondern
    lieferte stale Ringpuffer-Bytes hinter `writePos`. Der Header-Parser las
    nach dem stillen EOF-Return des Startcode-Scanners so ein Phantom-Typ-Byte
    (zufällig 0x00 = picture_start_code) → Phantom-Picture-Header 3 Bytes vor
    Dateiende → `getByteCount()` beendete die Kopie am Phantom → die letzten
    3 Entropie-Bytes des letzten Slice fehlten (`ac-tex damaged` am letzten
    Makroblock). „Inhaltsabhängig" war nur, ob das stale Byte 0x00 war.
  - Fix: `readByte()` wirft `StreamEOF` (der Vertrag, den alle Aufrufer schon
    implementierten); `nextStartCodeTS()` stoppt bei < 4 gültigen Restbytes.
  - Verifiziert: TEST.m2v-Matrix (Einzelbilder 4/10/22, Paare 9-10/10-11,
    Bereiche 0..3–0..10) exakte Framezahlen + 0 Decoder-Warnungen; Repro 10..10
    schreibt jetzt das volle Encoder-Paket. Isolationstool
    `tools/diag/test_startcode_scan` (Scanner allein: 41 echte Startcodes,
    sauberes EOF, kein Phantom).

- **MPEG-2: Cut der letzten Frames der Datei → Segfault**
  → **FIXED** (2026-07-13, `2dd104c`)
  - Kein Memory-Bug: uncaught `TTInvalidOperationException`. Cut-In auf ein
    Nicht-I-Frame ohne folgendes I-Frame (Aufnahme mitten in der GOP
    abgeschnitten) → `moveToNextIndexPos` liefert -1 → `encodeEnd = -2` →
    `encodePart(cutIn, -2)` schlägt fehl und wirft → `std::terminate`.
  - Fix in `getCutStartObject()`: `iFramePos < 0` wie „nächstes I jenseits
    cutOut" behandeln — ganzen Bereich re-encodieren, letzten Header
    zurückgeben (Transfer wird übersprungen).
  - Verifiziert: TEST.m2v 73470..73474 (vorher Crash) = 5 Frames, 0 Warnungen;
    Regressionsmatrix unverändert; weitere EOF-Randfälle exakt.

- **MPEG-2 field-picture: Cut-Positionen zählen Felder statt Frames** → **HARMLOS, GESCHLOSSEN** (2026-07-16)
  - `createIndexList()` legt pro `picture_start_code` einen `TTVideoIndex` an, also
    **zwei Einträge pro Field-Picture-Frame** (gleicher `temporal_reference` ⇒ gleicher
    `display_order`). `mExtraIndices` markiert den Zweiteintrag, **entfernt ihn aber nicht**.
    Gelesen wird `extraIndices()` nur von der Audio-Schnittkorrektur (`data/ttavdata.cpp`)
    und der Standbildanzeige (`gui/ttcurrentframe.cpp`) — **nicht** vom Video-Cut.
  - **Repro-Ergebnis (echtes Material, Futurama 02x01, beide Demux-Wege):** kein
    sichtbarer Cut-Defekt. Prüfmatrix mit `tools/diag/dump_mpeg2_fields` +
    `tools/diag/test_mpeg2_cutout`:
    - **Erreichbarkeit (korrigiert 2026-07-18):** Der reale Workflow ist ttcut-demux
      für ALLE Codecs (`-c copy`) — dessen ES **enthält die Feldpaare** (222,
      85 721/85 499). Die frühere „unerreichbar via ProjectX"-Begründung war
      hinfällig (ProjectX ist nicht Teil des Workflows; sein Feld-Stripping wurde
      nur in meinem Testlauf beobachtet). Das Harmlos-Urteil stützt sich allein
      auf die Messungen am ffmpeg-Copy-ES — dem realen Fall (nächster Punkt).
    - **Kein Frame-Verlust:** Cut über die Field-Region (39 Pictures → 37 Frames, alle
      da); Cut-Out **auf** einem Extra-Feld bzw. „halbem Paar" ebenfalls sauber.
    - **0 Decoder-Fehler** über alle Cuts; dekodierter Inhalt **pixel-identisch** zur
      Quelle (md5 über 9 Frames inkl. beider Field-Frames).
    - **Audio:** `countExtraFramesBefore()` zieht die Extra-Felder ab
      (`time=(frame−extras_before)/fps`) — im realen Workflow aktiv.
  - Einziger realer Effekt: kosmetisch — Frame-Zähler
    um bis zu 222 erhöht, zwei Navigations-Stops pro echtem Frame in der Field-Region.
    Kein Korrektheitsfehler → **kein Fix**.
  - **Ordnungs-Vermischung: gemessen folgenlos** (2026-07-31, Harness
    `tools/diag/test_extra_index_rank`, Protokoll
    `CLAUDE_TMP/TTCut-ng/fieldrank/MESSUNG.md` [Material verloren 2026-08-16]). `mExtraIndices` speichert
    Bitstrom-Ordnung (`current_pic_num`, `ttmpeg2videostream.cpp:163`), wird nach
    `sortDisplayOrder()` (`ttopenvideotask.cpp:144`) aber gegen Anzeigepositionen
    gelesen. Die früher hier vermutete „±1–2 Frame Ungenauigkeit der
    Audio-Korrektur" ist auf echtem Material **nicht reproduzierbar**:
    - Der **Einzelversatz ist real**: 807 von 904 gespeicherten Positionen liegen
      nach der Sortierung woanders (Bereich −3…+6, Mittel ~2,5). Vier Aufnahmen,
      Comedy Central SD 576i (Futurama 150 Paare, Benders 324, AV-async 315,
      multifile 115).
    - Die **Zählung stimmt trotzdem exakt**: 0 Abweichungen über alle 323 381
      Anzeigepositionen. Grund gemessen, nicht angenommen — beide Felder eines
      Paares landen immer auf zwei benachbarten Anzeigeplätzen (0 von 904
      Ausnahmen), und die Menge der so belegten Doppelplätze ist elementweise
      identisch mit der Menge der gespeicherten Bitstrom-Positionen. Die
      Sortierung tauscht nur, welches Paar welchen Platz belegt; `countBefore()`
      sieht davon nichts.
    - Betroffen wären nur Verbraucher, die eine **einzelne** Position aus der
      Liste nehmen statt zu zählen — heute keiner: `countExtraFramesBefore()` und
      die beiden Stellen in `ttcurrentframe.cpp` zählen, und `clusterConfirmed`
      (`ttavdata.cpp:580`, ±4-Fenster, das +6 überschreiten würde) vergleicht
      gegen `.info`-Roh-AU-Nummern, also beide Seiten in Bitstrom-Ordnung.
    - Messung, kein Beweis: die Platzerhaltung ist eine beobachtete Eigenschaft
      der MPEG-2-Umordnung auf diesem Material. Ein neuer Verbraucher, der
      Einzelwerte benutzt, braucht vorher wieder eine Messung.
    - Nebenbefund: die frühere Abmoderation „irrelevant, da im Standard-Workflow
      leer" war falsch — die Listen sind nicht leer (115–324 Paare je Aufnahme).

- **TTCut-ng Cut-Pipeline A/V Drift bei MPEG-2 mit field-picture-encoding** → **RESOLVED** (2026-05-13, branch `feature/mpeg2-field-picture-fix`)
  - Root Cause: Field-Picture-Detection im MPEG-2-Parser (`picture_coding_extension` nicht gelesen, jeder picture_start_code als Frame gezählt, doppelte Zählung bei field-picture-encoded Frames). Fix in `avstream/ttmpeg2videostream.cpp` + Pipeline-Wiring in `data/ttavdata.cpp`. Spec: `docs/superpowers/specs/2026-05-12-mpeg2-field-picture-fix-design.md`.
  - Validation: Audio_a_sync.m2v Cut [60s..2400s] zeigt im Verlauf perfekt 0ms drift an mehreren Sample-Points (0/600/1200/1800/2300s). Pre-fix war 11.85s Drift. Der vorher gemeldete 104ms "Rest-Drift" war End-PTS-Asymmetrie-Artefakt (Frame-Duration 24ms+40ms quantisiert End-Diff bis ~64ms) + 2 Frames cutOut-Snap, ohne dass Verlauf-Inhalt asynchron ist.
  - Lessons Learned: A/V-Drift-Diagnose IMMER mit Verlauf-Sample-Points, nicht End-PTS allein. Memory: [feedback_av_drift_diagnosis.md](memory/feedback_av_drift_diagnosis.md)
  - Memory: [project_av_drift_cut_pipeline.md](memory/project_av_drift_cut_pipeline.md)

### ttcut-demux

- **Ton nach Schadstellen bis 28 ms neben seiner Lage (Befund C)** →
  **ERLEDIGT (2026-12-06)**, `8dc362d9` (ttcut-audiofix) + `731c2b97`
  (ttcut-demux).
  - Anlass: `plan_audio_slots` entschied auf dem reinen Frame-Raster mit
    0,75·FD Toleranz. Fehlte ein Frame, lag der Rest der Spur um FD + Phase
    daneben (RTLZWEI: MP2 bei −2 ms ab 41075,8 s bis zum Ende +16 ms,
    86 min). Korpus vorher (master `00780205`): 13 Spuren in 6 Aufnahmen
    mit Frames mehr als FD/2 neben dem Start-Versatz.
  - Teil 1 (Entscheid des Anwenders „genauer Abgleich, kleine Lücke ist
    ok“): jeder Frame wird gegen die Phase der Spur gesetzt (Start-Versatz in
    ganzen ms), Toleranz FD/2 + 3 Ticks.
  - Teil 2: Probe mit `-fflags +nofillin`; hinter einem beschädigten Paket
    (Größe > häufigste + 4) nehmen `N/A`-Pakete ihre Zeit rückwärts von der
    nächsten echten PTS des Laufs (Korpus: 185 von 216 richtig).
  - Teil 3: Op `g N` in `ttcut-audiofix -p`; ein Frame mit Müll nur davor
    kommt hinter die Lücke (Korpus: 110 von 133).
  - Teil 4: `find_whole_frame` nimmt den Frame, der am Paketende endet und
    dessen CRC stimmt, statt des ersten Kopfs (Rookie 07x11 AC3: 27 → 13
    CRC-falsche Frames, keiner neu). Erstbegründung über Gate-Fall `loss`
    war eine Fehldeutung (ES von `ffmpeg -c copy`, um einen Frame versetzt).
  - Abschluss-Review: „beschädigt“ hieß zuerst „größer als die häufigste
    Paketgröße + 4“. Ein Block mit anderer Bitrate (größere Frames) galt dann
    ganz als beschädigt, ein dort verlorenes PES setzte unbeschädigte Frames
    bis zur nächsten echten PTS zu spät (nachgestellt: 3 Frames 96 ms).
    Entscheid des Anwenders: jede Größe, deren ±4-Familie mindestens
    max(100, Pakete/1000)-mal vorkommt, ist eine Frame-Größe. Im Korpus
    dieselben Schadpakete (12 544 284 Pakete in 68 Spuren, kein Unterschied).
    Zweiter Punkt: `+nofillin` galt auch für das Video. Lässt ein Sender
    den PTS an Video-PES weg (bei MPEG-2 erlaubt), fehlten diese Bilder in
    der Bildtabelle (nachgestellt: PTS an 2 von 3 Video-PES entfernt, 167
    statt 333 Bildplätze wie auf master). Entscheid des Anwenders: Video
    bekommt einen eigenen ffprobe-Lauf ohne `+nofillin` (Gate
    `demux_slot_e2e` Fall F; Korpus: 0 Video-`N/A` so oder so).
  - Korpus nachher: kein Frame mehr als FD/2 + 1 ms neben dem Start-Versatz,
    `start_offset_ms` überall gleich; RTLZWEI Paket 11834 auf Slot 11803 =
    Sender-Zeit 41075,164 s. Preis: einige Drop+Stille-Paare je Spur
    (Comedy Central +5/+5, Rookie 07x12 AC3 +38/+38).
  - Offen: ein PES, dessen erster Frame der kaputte ist (PTS echt, aber von
    ffmpeg an den nächsten Frame gehängt; nur synthetisch, im Korpus 0 von
    760 Fällen, eine Regel dafür hätte 59 richtige PTS verschoben).
  - Belege: `$TTCUT_EVIDENCE/audio-phase-2026-12-05/` (`nofillin`, `part4`,
    `pes-start`, `after`); Gates `demux_slotplan`, `demux_damaged_packets`,
    `demux_slot_e2e`, `audiofix_assemble`.

- **Beschädigte Tonpakete seit der Slot-Regel nicht mehr gemeldet
  (Befund B, `gate_audiofix.sh` Check 18)** → **ERLEDIGT (2026-12-04)**,
  Zweig `feature/audio-damaged-packets`.
  - Anlass: Check 18 meldete FAIL, die Testdatei fehlte. Seit der Slot-Regel
    (`9b32909d`) wurde ein Tonpaket, das kein genau ein Frame ist, beim
    Platzieren zu Stille; `ttcut-audiofix -a` fand danach nichts mehr,
    `audio_N_corrupt_ranges` und der Marker „Ton-Datenfehler“ fehlten.
  - Gemessen am Korpus (26 Aufnahmen, master `7c9a6643`, Spur-Mitschnitt in
    `-p`): 870 ersetzte Pakete — 577 Müll + ein ganzer Frame am Ende (575
    CRC ok), 228 ein ganzer Frame am Anfang + Müll (225 CRC falsch, AC3,
    beide Rookie-Aufnahmen), 65 ohne ganzen Frame (meist Spur-/Gruppenränder);
    nie zwei ganze Frames.
  - Entscheid des Anwenders: Frame erhalten und melden. `ttcut-audiofix -p`
    behält den ganzen Frame eines beschädigten Pakets in seinem Slot und
    listet das Paket (`rescued_packets`, ohne Frame `silenced_packets`,
    `PKT@MS:BYTES`); `ttcut-demux` meldet nur Pakete innerhalb einer
    Dateigruppe (erstes und letztes Paket einer Gruppe sind angeschnittene
    Frames) als `audio_N_corrupt_ranges`.
  - Check 18 bekam einen eigenen Ausschnitt
    (`$TTCUT_SAMPLES/audiofix_defect_slice.ts`, RTLZWEI ab Byte 118796260,
    11999852 Byte) und erwartet `240-240`, nicht mehr `236-236`: Paket-PTS
    41075,140489 s, Bild 0 bei 41065,534933 s, 241 Bilder ohne Lücke → Slot
    240. Die alte Zahl stammt aus der Zeit vor der Slot-Regel.
  - Korpus vorher/nachher: Video überall gleich; Tonspuren und
    `corrupt_ranges` neu nur in Rookie 07x11 und 07x12 (Spuren 0–3), Babylon
    Berlin 05x06 (0, 2, 3), Comedy Central AV-async (0, 1), RTLZWEI
    (`7081-7081` = Paket 11834). ServusTV: Paket 0 (Gruppenrand) jetzt als
    Frame statt Stille, ohne Meldung.
  - Dabei gefunden und behoben (`28749f60`): ein geretteter erster Frame
    galt als „erster kopierter Frame“, die MD5-Probe gegen das Quellpaket
    schlug fehl, ServusTV verlor `audio_0/1_start_offset_ms=6` und
    `av_offset_ms=6`. Gates: `audiofix_assemble` „first packet rescued“,
    `demux_damaged_packets` „head“ (rot mit dem Binary davor).
  - Gates: `audiofix_assemble`, `demux_damaged_packets` (neu, erzeugtes
    Material mit `tools/diag/ts_pes_junk.py`), `gate_audiofix.sh` Check 18.
  - Belege: `$TTCUT_EVIDENCE/audio-damaged-packets-2026-12-04/` (measure/,
    before/, after/, servus-d05e3d06/, README, SHA256SUMS).
  - Offen geblieben: E-AC3 mit abhängigem Teilstrom, siehe `TODO.md`
    (Known Limitations).

- **Stille an jeder Dateigrenze einer VDR-Aufnahme (Befund A)** →
  **ERLEDIGT (2026-12-04)**, `c5ba29a5` (`ttcut-pts-analyze --boundaries`)
  + `7db71923` (ttcut-demux). Stand vorher in `TODO.md` unter „Nach der
  Zeitstempel-Regel offen“: „der über die Grenze geteilte Tonrahmen geht
  verloren (jede Datei wird für sich gelesen), sein Platz bekommt Stille
  und einen ‚Audio-Gap‘-Marker“, gemessen nur an einem geteilten 12-s-TS.
  - Anlass (gemessen 2026-11-30, vdrslz, `MaxVideoFileSize = 100`, 11
    Dateien, alle Grenzen lückenlos): je Datei gelesen 11 statt 1 ersetztes
    Paket je Spur, Stille MP2 1080 statt 600 ms, AC3 1408 statt 608 ms,
    `audio_gap_frames` 18 statt 0; als ein Strom gelesen alle vier Spuren
    byte-gleich.
  - VDR-Schnittstelle: CC ist dort lückenlos (VDR glättet), das letzte PES
    kann trotzdem abgeschnitten sein — CC taugt nicht als Kriterium,
    entscheidend ist, ob jedes PES mit genau seinen fehlenden Bytes in der
    nächsten Datei weitergeht.
  - Lösung: `ttcut-pts-analyze --boundaries` urteilt je Grenze;
    lückenlose Grenzen werden in einem `concat:a|b`-Listeneintrag gelesen,
    eine Schnittstelle bleibt Listengrenze; die Slot-Regel prüft dieselben
    Gruppen. Ein Pfad mit `|` oder `'` bleibt unlesbar (offen in `TODO.md`,
    Low Priority).
  - Ergebnis am 9-teiligen Mittagsmagazin (6 von 8 Grenzen durchgelesen,
    die zwei Schnittstellen getrennt): Stille je Spur z. B. deu MP2 2496 →
    1992 ms, Pakete ohne ganzen Frame 8 → 2, `audio_gap_frames` 19 → 4
    Einträge; Video gleich. Die Untertitel wandern nicht mehr an jeder
    Datei später (4,468 s an der neunten Datei vorher, 0,020 s nachher, ab
    der ersten Schnittstelle). Die anderen drei Mehrdatei-Aufnahmen des
    Korpus (Ausschnitte, Grenzen nicht lückenlos): unverändert.
  - Belege: `$TTCUT_EVIDENCE/demux-file-boundaries-2026-11-30` (Messung,
    VDR-Patch), `$TTCUT_EVIDENCE/demux-file-boundaries-2026-12-04`
    (vorher/nachher); Gates `pts_boundaries`, `demux_file_boundaries`.

- **ffprobe 9.1: `audio_N_start_offset_ms` nicht mehr geschrieben** →
  **ERLEDIGT (2026-11-21)**, Zweig `fix/ffprobe-csv-trailing-comma`.
  - Anlass: ffmpeg/libav 9.0.2-dmo5 → 9.1-dmo1 (apt, 2026-11-21 16:00:53).
    Danach meldete ttcut-demux für jede Tonspur „first copied frame does
    not match its source packet“; `gate_av_sync_real.sh` maß Comedy Central
    (Mehrdatei) +13 statt −11 ms (ein MP2-Frame), weiterhin in der Grenze.
  - Gemessen: 9.0.2 privat aus dem apt-Cache entpackt
    (`LD_LIBRARY_PATH`), derselbe `ffprobe … -of csv=p=0` auf beiden: 1741
    Paketzeilen, gleicher Inhalt, nur das abschließende Komma fehlt bei
    9.1 (`…,MD5:a58b…,` gegen `…,MD5:a58b…`). Die Prüfung verglich wörtlich
    mit dem Komma. Ton-ES unter beiden Versionen byte-gleich; NAS und
    lokaler Spiegel ebenfalls (viermal demuxt). Kein Spiegel-Fehler.
  - Fix: `PKT_ROW=${PKT_ROW%,}`, Vergleich ohne Komma (wie
    `COUNTED_FRAMES`). `demux_slot_e2e` unter 9.1 vorher 9/17 (alle FAIL
    „START OFFSET MISSING“), nachher 17/17; unter 9.0.2 17/17. Comedy
    Central unter 9.1 mit Fix: `.info` und Ketten-Prüfung gleich dem
    9.0.2-Lauf (−5 ms Versatz, −11 ms Kette) — die 24 ms kamen allein vom
    fehlenden Versatz, nicht von libav 9.1 im Schnitt.
  - Übrige ffprobe-CSV-Auswertungen (ttcut-demux, Python-Werkzeuge,
    Gates) durchgesehen: `tr -d ','`, `cut`, `IFS=, read`, `awk -F,`,
    `rstrip(",")` — mit beiden Formen richtig. Falle:
    `gate_cut_identity.sh` vergleicht Paketlisten von `ref` und `cand`;
    aus verschiedenen ffmpeg-Versionen meldet es DIFFERENT.
  - Zweite Änderung von 9.1, im vollen Gate-Lauf (150 PASS, 1 FAIL):
    `ffmpeg -c:a ac3` hängt einen letzten Frame mit den 256 Samples der
    Encoder-Verzögerung an (`duration 256`, Skip Samples) — 8 s Rauschen
    ergeben 251 statt 250 Frames, `-frames:a N` ergibt N+1.
    `ac3fix_contract` brach beim Erzeugen der Testdateien ab; jetzt werden
    die beiden 448k-Dateien auf 250 × 1792 Byte gekürzt (nur gekürzt, nie
    verlängert). PASS unter 9.1 und 9.0.2. `TTAC3ReEncoder` (libav-API,
    eigenes Priming) ist nicht betroffen: `ac3_reencode` misst unter 9.1
    0 Samples Versatz.
  - Stand vorher in `TODO.md` unter den kleineren Befunden der Durchsicht
    vom 2026-10-08 („der Startversatz-Nachweis hängt am Komma am
    Zeilenende von ffprobes CSV"); dort mit v0.87.2 entfernt.

- **Fester Pfad des Quellbaums in der Helfer-Suche** → **ERLEDIGT
  (2026-10-11)**, Zweig `fix/duplicate-cut-and-glyph-path` (Lesebefund der
  vollen Kartenprüfung; der erste Wortlaut im `TODO.md` war falsch).
  - Gemessen (Suchlogik für drei Lagen des Skripts nachgerechnet):
    installiert unter `/usr/bin` → Helfer `/usr/bin/ttcut-ocr-glyphs`,
    Vorlagen `/usr/share/ttcut-ng/ocr-glyphs`, der feste Pfad wird nicht
    benutzt; im Quellbaum → beides neben dem Skript; nur ein einzeln
    kopiertes Skript fiel auf
    `/usr/local/src/TTCut-ng/tools/ttcut-demux/` zurück. Kein Fehler im
    Paket.
  - Auf Entscheid des Anwenders ersetzt: neue Funktion
    `locate_glyph_helper SCRIPT_DIR` — Helfer neben dem Skript, sonst
    `command -v ttcut-ocr-glyphs`, sonst leer; Vorlagen neben dem Skript,
    sonst `/usr/share`. Gate `demux_glyph_lookup` (sechs Prüfungen, eine
    davon: kein Pfad unter `/usr/local/src` im Skript).
  - `tools/vdr-demux-example.sh` nennt seinen Quellbaum weiter in der
    Variable `TTCUT_SRC` — eine Vorlage zum Anpassen, nicht angefasst.

- **Karte `audio-cut-timing.md`: Hinweis zur Tonbilanz des Demuxers neu gefasst** → **DONE
  (2026-10-11, Kartenauffrischung vor v0.86.0)**. Die alte Fassung beschrieb die Bilanz
  (`audio_N_silence_ms`, `audio_N_removed_ms`) für den Demux vor der Slot-Regel und nannte
  die Funktion `emit_video_only_truncations`, die es seit 2026-10-08 nicht mehr gibt. Unter
  der Slot-Regel hat Stille am Anfang und am Ende keinen Marker; das Urteil „als Anzeige
  redundant" vom 2026-07-21 ist dafür nicht neu geprüft. Wortlaut der alten Fassung:

  - **Die Reparaturbilanz des Demuxers erreicht diese Kette NICHT.** `TTESInfo`
    parst pro Tonspur `audio_N_silence_ms` (eingefügte Stille) und
    `audio_N_removed_ms` (entferntes Audio zur A/V-Korrektur) nach
    `TTAudioTrackInfo::silenceMs`/`removedMs`, abrufbar über `audioSilenceMs(track)`
    / `audioRemovedMs(track)`. **In der App ruft diese Getter niemand auf** (Stand
    2026-07-21; einziger Aufrufer im Baum ist der Diag-Harness
    `tools/diag/test_esinfo`). Das ist **kein Versehen in der Zeitkette**: die
    Demux-Reparatur ist zeitachsentreu — Audiolöcher werden mit Stille aufgefüllt,
    und für Videoverlust, den der Ton nicht teilt, wird genau die überschüssige
    Tonzeit entfernt (`emit_video_only_truncations`, negative `silence_ms`-Zeile).
    Nach der Reparatur laufen Bild und Ton also wieder synchron; die `.info`-Werte
    sind die **Rechenschaftsbilanz** darüber, keine noch anzuwendende Korrektur.
    Wer sie künftig doch in die Zeitrechnung einbezieht, korrigiert zweimal.
    **Auch als Anzeige wären sie redundant** (geprüft 2026-07-21): Beide Ursachen
    der Bilanz sind bereits markiert — eingefügte Stille stammt aus Audiolücken,
    die als `audio_gap_frames` → Marker „Audio-Gap: X–Y (Ts)" erscheinen;
    entfernter Ton stammt aus Videoverlust, der als `es_missing_ranges` → Marker
    „Videoverlust: X–Y (T s) — Audio angepasst" erscheint. Beide Marker tragen
    ihre Dauer, die Bilanz ist nur deren Summe. Die Spec
    (`project_demux_defect_repair`) sah TTCut-seitig konsequenterweise nur die
    Range-Felder vor. Damit sind Parser + Getter **Kandidaten für den nächsten
    Dead-Code-Audit**; das `.info`-Feld selbst bleibt als Rechenschaft des
    Demuxers sinnvoll.

- **Recording name pasted into Python source** → **DONE (2026-10-11, branch
  `fix/demux-trailing-null-path`)**. Found by the security review before
  v0.86.0; the code is older (`9ac0c99b`, 2026-04-08) and was in v0.85.0.
  - **Defect:** the MPEG-2 branch counted the null bytes at the end of the
    video ES with `python3 -c "… open('$OUTPUT_VIDEO','rb') …"`. The path
    carries the `-n NAME` argument, i.e. the recording's name.
  - **Measured on the function** (`gate_demux_trailing_nulls.sh`, a file of
    4 bytes + 100 null bytes per name): plain name 100; apostrophe 0;
    backslashes 0; a name that is a Python expression 0 — and the command
    inside it ran (a marker file appeared). Double quote, `$(…)`, backticks
    and a space were never affected (the string is not parsed again by the
    shell).
  - **Not measured:** the effect on a recording. Neither the Tux MPEG-2
    recording nor the three demux logs at hand ever show "Truncated …
    trailing null bytes", so no material here reaches the truncation; and
    which characters VDR lets through from a programme title into the
    directory name was not checked.
  - **Fix:** `trailing_null_bytes FILE` — the path is `sys.argv[1]`. After
    it: all eleven checks pass, no marker file. A demux of the Tux MPEG-2
    recording under the name `Grey's_Tux` gives the same video file as under
    a plain name, with the old and the new script (82803061 bytes).
  - **Same pattern elsewhere:** none — the other inline `awk`/`sed`
    programs of the shipped scripts take numbers from `ffprobe` or the
    script's own output, not names.
  - **Gate:** `demux_trailing_nulls`.

- **Ton nach Zeitstempeln platzieren (Slot-Regel)** → **DONE** (2026-10-08,
  Zweig `feature/av-sync-timestamp-rule`: `d2345751` ttcut-audiofix `-p`,
  `9b32909d` ttcut-demux + Gates + Messwerkzeuge, `a344b304` TTCut-ng)
  - **Befund (2026-10-07):** In der fertigen MKV lag der Ton gegen das Bild
    anders als im Original. Gemessen über die ganze Kette (Original-TS →
    `ttcut-demux` → `--auto-cut`, Bilder 500–2000 → MKV; Bilder über die MD5
    des dekodierten Bildes, Tonpakete über die MD5 der Nutzdaten im Original
    wiedergefunden; positiv = Ton später zum Bild als im Original; Kontrolle
    reiner `ffmpeg -c copy`-Umpack: 0 ms).
  - **Drei Ursachen, jede einzeln gemessen:**
    1. Der Ton wurde aus dem umgestempelten TS geholt. Der Reparatur-Remux
       (`-fflags +genpts+igndts`) gibt den ersten 5–10 Paketen einer Tonspur
       einen um 140 ms kleineren Zeitstempel, `-ss TRIM` zählte ab dem
       ersten Paket der Spur: +120 bis +136 ms auf 4 von 5 Aufnahmen
       „Das Erste HD". Auslöser `+igndts` (je Lauf eine Option geändert);
       warum ffmpeg 9.0.2 das tut, ist ungeklärt.
    2. Der Trim zielte auf ein Bild, das TTCut-ng nicht als Bild 0 zeigt.
       H.264/H.265: kleinster Bild-PTS (7 vorgezogene B-Bilder = 140 ms auf
       „Das Erste HD"), Bild 0 ist aber das erste Paket
       (`TTDisplayOrderMap::markH264ColdStartLeadingPics`). MPEG-2
       umgekehrt: erstes Paket (das I-Bild), TTCut-ng zählt die vorgezogenen
       B-Bilder als Bild 0 und 1.
    3. Störzonen. Die Zonenbilanz nahm als Bildverlust die PTS-Differenz der
       Pakete um den DTS-Sprung (05x06 380 ms, Tatort 2340 ms); tatsächlich
       fehlten 460 und 2500 ms. Auf „The Rookie 07x12" (5 Dateien, 500 s
       Verlust) lagen die Spuren bis 19 s daneben und untereinander bis 7 s
       auseinander.
    Dazu: `-ss` taugt nicht als Trim (Einzeldatei: zählt ab dem ersten Paket
    der Spur; concat-Eingabe: ab dem frühesten Strom), und den Rest unter
    einem Tonrahmen trug niemand (`audio_N_first_pts`/`audio_N_trimmed_ms`
    las `TTESInfo`, benutzte sie aber nicht).
  - **Geprüft und verworfen:** `Ts2MKV.sh`/tsMuxeR als Vorbild (schreibt die
    Zeitstempel nie um, lag auf 05x08 aber selbst 60 ms (MP2) und 156 ms
    (AC3) daneben — nur an den Zeitstempeln des `.m2ts` gemessen); die
    DTS-Länge als Gaplänge (2026-08-24: auf MPEG-2 besser, auf H.264
    schlechter); „nur `+igndts` weglassen" und „Ton aus dem Original mit
    `-ss`" (beheben Ursache 1, nicht 2 und 3).
  - **Regel:** Jeder Tonrahmen kommt an den Bildplatz, den sein eigener
    Zeitstempel nennt. Bildachse = TTCut-ngs Bildindex (Bilder in
    Anzeigereihenfolge, Bild *i* bei *i*/fps). Rahmen ohne Bild fällt weg,
    Platz ohne Rahmen bekommt Stille, beschädigter Rahmen behält seinen
    Platz als Stille. Ersetzt Kopf-Trim, Störzonen-Bilanz und End-Padding.
    Aufbau: `docs/code-map/ttcut-demux.md`. Auf Paketlisten durchgerechnet
    und als ES gebaut wurde sie schon am 2026-10-07 (Wegwerf-Skripte unter
    `tools/diag/scratch/av-sync-2026-10-07/`).
  - **Ergebnis** (`tools/diag/gate_av_sync_real.sh`, 2026-10-08, vierter
    Lauf nach allen Korrekturen, 15 Aufnahmen: 14 bestanden, bei „The
    Rookie" nur die ES-Prüfung; „Prüfung ES" = `av_track_audit.py`, jeder Tonrahmen gegen das
    Bild an seinem PTS über den geprüften Teil, als Bereich; „MKV" =
    `av_chain_check.py` am Schnitt 500–2000; MP2-Spuren / AC3; ms):

    | Aufnahme | vorher (MKV) | Prüfung ES | MKV |
    |---|---|---|---|
    | Babylon Berlin 05x05 (Das Erste HD) | +116 / +100 | +4 / −12 | −4 / +4 |
    | 05x06, Störzone bei 14 s | +252…+328 / +100…+208 | −4…0 / −12…0 | −12; −8 / +4; +16 |
    | 05x08 | +268 / +124 | −12 / +12 | +4 / −4 |
    | Tatort 2011x01, Lücke 2,5 s | +464 / +440 | −12…−8 / +4…+8 | +4; +8 / −12; −8 |
    | Navy CIS 23x14 (MPEG-2 SD) | −72…−80 / −88…−96 | −8 / 0 | 0 / 0 |
    | Ted 02x07 (MPEG-2 SD) | wie oben | −8 / +8 | 0 / +8 |
    | Simpsons 02x06 (MPEG-2 SD) | wie oben | +8 / +8 | −8 / +8 |
    | Whitney Houston (H.264, 3 MP2 + AC3) | −8, −28, +56 / +37 | +2, +6, −6 / −9 | −5,8, −1,8, +10,2 / +7,1 |
    | DF1 Moon Crash (H.264 PAFF) | +128 | +8 | −8 |
    | TELE5 (MPEG-2 SD) | −72 | −8 | 0 |
    | ServusTV HD (H.264 MBAFF) | nicht gemessen | −6, −6 / +2 | +1,5, +1,5 / +2,2 |
    | Designermode (H.265 2160p50) | +268 | −12 | +4 |
    | Remington Steele 03x15 (MPEG-2, 2 Dateien, 135,7 s Verlust), ganz | ~150 an der Naht | −6…+2 | +2,4; +10,4 |
    | Comedy Central (MPEG-2, 2 Dateien, PTS-Umlauf), ganz | Lücke unsichtbar | +5 | −11 |
    | The Rookie 07x12 (5 Dateien, 500,8 s Verlust), ganz | −10 ms … −19 s | −18…+10 (alle drei) / −21…+19 | nicht schneidbar |

    „Prüfung ES" ist die rohe Lage im ES; der in der `.info` gemeldete
    Startversatz ist ihr Gegenwert am Anfang und geht in den Schnitt ein.
    Ganze 05x08 (7,8 GB), altes gegen neues Skript: Video-ES bytegleich, Ton
    nur am Kopf und am Ende verschieden, keine Bearbeitung dazwischen;
    67 s gegen 97 s (unter Fremdlast gemessen, kein sauberer Zeitvergleich).
  - **Funde beim Bauen, jeder gemessen:**
    - H.264 PAFF kommt als zwei Pakete je Bild, das zweite Feld 20 ms hinter
      dem ersten (DF1 HD). Ohne Zusammenfassen zählt die Bildachse doppelt.
      Das alte Skript zählte dort Felder als Bilder („20939 frames =
      837560ms" für 418,8 s) und hängte 419,7 s Stille an.
    - Jede Aufnahme endet mitten in einer Bildgruppe; die noch nicht
      gesendeten Bilder sind Löcher unter den letzten 16 Plätzen. Sie werden
      nicht als Videoverlust gemeldet.
    - **libav überspringt den ersten MP2-Rahmen einer Datei, wenn der zweite
      einen anderen Kopf hat** (Modus, Copyright, Original, Emphasis).
      ffmpegs Stille-Rahmen trägt das Original-Bit, der Sender nicht: EIN
      Stille-Rahmen am Anfang verschob alle Zeitstempel, die TTCut-ng liest,
      um einen Rahmen — Simpsons MP2 −32 ms, Comedy Central −35 ms bei
      richtiger ES. Probe am Dateikopf: Bit im ersten Rahmen löschen, im
      zweiten setzen oder zwei Stille-Rahmen → erstes Paket wieder bei
      Byte 0. `ttcut-audiofix -p` baut MP2-Stille seither selbst (Kopf des
      Nachbarrahmens, nichts zugeteilt, CRC falls die Spur eine führt).
      Die erste Vermutung (Rundung am Rahmenrand im Tonschnitt) hat der
      Code widerlegt (1 ms Toleranz).
    - Beginnt eine Spur nach dem Bild, ist ihr erstes Paket der
      angeschnittene Rahmen des Aufnahmeanfangs; er wird durch Stille
      ersetzt. Der Nachweis des Startversatzes läuft deshalb über den ersten
      **kopierten** Rahmen (ServusTV HD).
    - Das alte Skript fügte an der Naht der Zwei-Datei-Tux-Aufnahme 96 ms
      Stille ein; die Paket-PTS laufen dort durch (65,336 → 65,360).
    - Mit einem älteren `ttcut-audiofix` im Pfad blieben alle Spuren
      unplatziert; `ttcut-demux` bricht jetzt am Anfang ab.
    - Messwerkzeug: Matroska speichert ganze Millisekunden (Kontrolle liest
      bis +0,4 ms); an einer Naht des Originals brechen Ton und Bild nicht
      am selben Paket (Kontrolle las für 20 Pakete −109 s) — das Werkzeug
      nimmt dort das Bild auf der Seite des Pakets.
  - **TTCut-ng:** `TTESInfo` liest `audio_N_start_offset_ms`;
    `effectiveAudioDelayMs` = Benutzer-Delay + Startversatz geht in
    `cutAudioTracks` und die Drift-Spalte; die H.26x-Wiedergabe-MKV bekommt
    den Versatz der ersten Spur. 05x08: ohne den Versatz −20 / −4, mit
    +4 / −4.
  - **Durchsicht des ganzen Zweigs durch einen frischen Prüfer** (kein
    kritischer Befund, vier wichtige, alle zuerst per Gate nachgestellt):
    ein einzelner Ausreißer-PTS im Bild (ein kaputtes Paket) wurde nach
    seinem Wert einsortiert — Loch an seinem Platz, Extra-Platz woanders,
    ein zu kleiner Wert wurde Bild 0 mit falschem „Material loss"; jetzt
    kehrt das Bild an den freien Platz bei seinen Nachbarn zurück.
    Rahmendauern liefen auf sechs Stellen gerundet in die Regel: bei
    29,97 fps oder 44,1 kHz Drift um einen Tonrahmen in 23 min und ein
    eingefügter Stille-Rahmen; jetzt als Brüche. Unter `mawk` und de_DE
    brach das Skript mit einem awk-Syntaxfehler ab (Komma als
    Dezimaltrenner, bestand schon vorher); das Skript setzt `LC_NUMERIC=C`.
    Changelog-Formulierung („ganze Aufnahme") berichtigt.
  - **Entschieden (Anwender, 2026-10-08): Ton vor Bild 0 bleibt weg.** AC3
    beginnt deshalb oft mit einem Stille-Rahmen (32 ms): der Rahmen, dessen
    PTS vor Bild 0 liegt, fällt auch dann, wenn sein größerer Teil hinter
    Bild 0 spielt, der nächste landet auf Platz 1 (gemessen auf „Das Erste
    HD", 05x08). Ihn zu behalten wäre eine Änderung der Regel gewesen.
  - **Gates:** `audiofix_assemble` (10), `demux_slotplan` (39 je awk, unter
    gawk und mawk), `demux_slot_e2e` (17; gegen das alte Skript 9 von 13
    FAIL), `esinfo`; `gate_av_sync_real.sh` mit Aufnahmen. Entfallen:
    `demux_zonesync`, `demux_gapsync`.
  - Offen geblieben: `TODO.md`, „Nach der Zeitstempel-Regel in
    `ttcut-demux` offen".

- **„Tonstörungen"-Marker auf praktisch jeder Aufnahme** → **GEFIXT**
  (2026-08-30, Branch `fix/audiofix-edge-junk`)
  - Meldung des Nutzers: „die Audiospuren haben meistens am Ende einen
    Fehler". Der Marker war echt, der gemeldete Schaden nicht.
  - Ursache: Eine VDR-Aufnahme beginnt und endet mitten im Tonrahmen. Dieser
    angeschnittene Rest ist per Definition kein gültiger Rahmen
    (`ttcut-audiofix.c:111`, „Rahmen ragt ueber EOF"), landete deshalb in
    `junk_regions` wie jeder Defekt, wurde von
    `audiofix_ranges_to_video_frames()` in `audio_N_corrupt_ranges`
    umgerechnet und in TTCut-ng als Marker gezeigt.
  - Warum er nie ganz am Ende saß: Das Audio-ES endet um die
    Längendifferenz früher als das Video, und die Position wird in eine
    **Videoframe**-Nummer umgerechnet. Über neun Aufnahmen gemessen stimmte
    der Abstand zum Dateiende auf ≤16 ms mit der jeweiligen Längendifferenz
    überein — weniger als eine Videoframe-Dauer (40 ms), also reine Rundung:
    400/384, 440/456, 320/312, 760/744, 560/576, 520/528, 840/840, 600/600,
    480/480 ms.
  - Direkter Byte-Beleg (rohe ES-Extraktion, vor jeder Sanitize): das Muster
    war ausnahmslos `0@0:<n>` plus `<total_frames>@<Ende>:<m>`, nie etwas
    dazwischen, und die Bytes dazwischen gingen exakt auf — 576,0000
    Bytes/Rahmen in allen neun MP2-Fällen, ohne Rest.
  - **Kein MP2-Problem.** AC3 zeigt dasselbe: eine bei Byte 500 beginnende
    und mitten im Rahmen endende Kopie von `TEST_deu.ac3` meldet
    `0@0:1036,199@6368:1200` — Frameindex 199 = `total_frames`, beide
    kleiner als die AC3-Rahmengröße 1536. Zwei rohe Extraktionen aus einem
    anderen TS (AC3 und MP2 derselben Quelle) waren dagegen beide sauber und
    gingen exakt auf: das Muster hängt an der Aufnahme, nicht am Codec.
  - Fix: `ttcut-audiofix` weist Randregionen getrennt als `edge_junk_bytes`
    aus (Rand = vor dem ersten oder nach dem letzten gültigen Rahmen **und**
    kleiner als ein Rahmen). Entfernt werden sie weiterhin, und der
    Exit-Code bleibt 1 — sonst hätte `ttcut-demux` bei `rc=0` („structure
    OK") gar nicht mehr repariert und der Rest stünde nach dem Padding
    mitten in der Datei. `ttcut-demux` speist `corrupt_ranges` nur noch aus
    echten Funden, zählt aber weiter alle entfernten Bytes in
    `junk_bytes`, und loggt ohne echten Fund `info` statt `warn`.
  - Zwei Fallen dabei: (1) `junk_bytes` und `dropped_frames` hingen an
    derselben `if`-Bedingung wie `corrupt_ranges` und verschwanden im ersten
    Anlauf mit — die Bedingungen sind jetzt getrennt. (2) Das Gate meldete
    zunächst „source clean" für eine **nicht existierende** Datei, weil eine
    fehlende Datei ebenfalls leere `junk_regions` liefert; es prüft jetzt
    Lesbarkeit und Exit-Code.
  - Belege: `gate_audiofix_edge.sh` grün für AC3 (Rahmengröße 1536) und MP2
    (576), mit drei Urteilen EDGE/MIDDLE/OVERSIZE. Die neun echten
    Aufnahmen liefern nach dem Fix `junk_regions=` leer und
    `edge_junk_bytes` 264–620 bei unverändertem `rc=1`. Vollständiger
    Demux-Lauf auf 04x11: `.info` ohne `corrupt_ranges`, mit
    `junk_bytes=520` und `dropped_frames=1`; Log
    `structure OK (trimmed 520 bytes of partial frame at the recording edges)`.
    Umrechnungsfunktion in allen vier Kombinationen geprüft — reine
    CRC-Funde ohne Junk erzeugen weiterhin Bereiche.

- **ffmpeg-Warnungen über das angeschnittene letzte PES-Paket** → **GEFIXT**
  (2026-08-30, Branch `fix/audiofix-edge-junk`)
  - Direkte Folgemeldung zum Tonstörungs-Marker: sieben von neun frischen
    Demuxes trugen je fünf `[WARN] ffmpeg:`-Zeilen (`PES packet size
    mismatch`, `Packet corrupt (stream = 1, …)`, `corrupt input packet`).
  - Gemessen über DTS gegen `start_pts` und Aufnahmelänge: **alle** lagen
    0,3–0,8 s vor Schluss (2098,9/2099,4 · 2699,5/2700,0 · 2098,9/2099,4 ·
    2098,5/2098,8 · 2099,3/2100,0 · 2698,6/2699,4 · 2099,5/2100,0). Die zwei
    Aufnahmen ohne Warnung endeten zufällig auf einer Paketgrenze. Dasselbe
    Randphänomen wie beim Tonrahmen, eine Ebene höher.
  - Fix: `ffmpeg_audio_corruption_is_edge_only()` prüft die
    `Packet corrupt (stream = N, dts = M)`-Zeilen der Tonspuren gegen ein
    2-Sekunden-Fenster an beiden Enden. Nur wenn **alle** darin liegen,
    entfällt die Gruppe zugunsten einer Info-Zeile. Das „alle oder keine"
    ist erzwungen: von den drei Zeilen je Paket trägt nur eine eine Position,
    die beiden anderen sind nicht zuordenbar. Bildspur unberührt.
  - **awk-Falle:** `exit 1` im Rumpf springt in den `END`-Block, dessen
    eigenes `exit 0` den Status überschreibt — jedes Log galt als
    randbereinigt. Erst ein Flag mit Auswertung in `END` funktioniert. Das
    Gate hat es gefunden (MIDDLE/MIXED).
  - **Gate-Falle:** Die Prüffunktion wird per `sed` aus dem Skript gezogen.
    Ohne die `readonly`-Konstanten ist das Fenster leer, alles kommt als
    „noedge" heraus, und die drei Fälle, die genau das erwarten, bestehen aus
    dem falschen Grund. Das Gate prüft die Konstanten jetzt einzeln nach.
  - `ttcut-ac3fix` (mit abgedeckt): Die Warnung
    `N bytes at end of file could not be parsed` meldete denselben Rand,
    wurde aber von niemandem gelesen (`ttcut-demux:1780` fängt die Ausgabe
    ein und sucht nur `Inconsistent frames:`; die Fix-Phase zeigt nur
    `| tail -1`). Sie unterscheidet jetzt Rand von Schaden — **wozu erst ein
    Zähler nötig war**: der Scan verwarf Müllbytes einzeln per `processed++`,
    ohne sie zu zählen, sodass am Dateiende immer unter 7 Bytes übrig blieben.
    Ohne den Zähler wäre die Größenprüfung eine Attrappe gewesen: 3072 Bytes
    Zufallsmüll meldeten „6 bytes". Verifiziert in drei Fällen: 700 Bytes
    angeschnittener Rahmen → neutral, 3072 Bytes Müll → Warnung mit der
    echten Zahl, saubere Datei → stumm.
  - Belege: `gate_ffmpeg_edge_packets.sh` 6/6 (EDGE_END, EDGE_START, MIDDLE,
    MIXED, VIDEO, NONE). Demux-Lauf auf 04x29: **0 WARN-Zeilen** statt 5,
    stattdessen zwei Info-Zeilen; `.info` mit denselben Werten wie im Lauf
    davor (`junk_bytes=258`, `dropped_frames=1`, Drift 0, `es_lost_ms=0`).

- **Lückenreparatur auf einen Durchlauf umgebaut** → **DONE (v0.82.1,
  2026-08-23)**. Auslöser: eine Aufnahme mit 6730 Lücken lief ~18 Minuten ohne
  Rückmeldung. Details in den Commits `a7aecee0` (Engine) und `1656df85`
  (Beispielskript); Datenfluss in `docs/code-map/ttcut-demux.md`.

  **Gate — so wird es nachgebaut.** Die Testmedien werden erzeugt, nicht
  aufbewahrt; die vier Befehle sind der eigentliche Beleg:

  ```bash
  # Kontrolldateien mit berechenbarer Sollgröße
  ffmpeg -f lavfi -i "sine=f=440:r=48000:d=1800,volume=0.5" -ac 2 -c:a mp2 -b:a 256k ctrl.mp2
  ffmpeg -f lavfi -i "sine=f=440:r=48000:d=1500,volume=0.5" -ac 2 -c:a ac3 -b:a 192k ctrl.ac3
  # echtes AC3 mit Bitratenwechsel (67 % 192k / 33 % 384k, deckt den
  # format=duration-Fehler auf): aus dem Korpus, Tux_Video/tux_video_deu.ac3

  # Lückenliste: 400 Zeilen mit allen drei Zeilentypen
  awk 'BEGIN{for(i=0;i<400;i++){s=20+i*4.0; e=s+0.2; sms=200;
        if(i%7==0)sms=0; if(i%11==0)sms=-150;
        printf "%.6f %.6f %.0f %.0f\n",s,e,200,sms}}' > gaps.txt

  # Splice-Segmente mit gebauter 7,800-s-Lücke (belegt den Komma-Fix)
  ffmpeg -i <quelle.ts> -t 10 -c copy -output_ts_offset 1000 -muxdelay 0 -muxpreload 0 segA.ts
  ffmpeg -i <quelle.ts> -t 10 -c copy -output_ts_offset 1017 -muxdelay 0 -muxpreload 0 segB.ts
  ```

  Geprüft wird die **echte** Funktion, aus alter und neuer Fassung
  herausgeschnitten (`awk '/^repair_audio_with_silence_inserts\(\) \{/,/^\}/'`
  plus `probe_audio_props`, `audio_es_duration`, `quantize_up_to_frame`,
  `repair_progress`), beide auf derselben Kopie laufen lassen, Kriterium
  **Byte-Identität**. Messwerte: 50,7 s → 11,7 s (400 MP2-Lücken), 32,6 s → 7,0 s
  (300 AC3-Lücken); Splice: alt 0 Zeilen und 2 „ffprobe failed", neu genau
  `1010.045000 1017.845000 7800`.

  Falle beim Nachbauen: eine Probe, die als `t1 && echo ok` aufgerufen wird,
  läuft im Bedingungskontext — dort schaltet bash `set -e` ab, und der Test
  winkt die kaputte Fassung durch.

- **Untertitel-Zeitachse: ES-Rebase war komplett wirkungslos — alle Cues
  um die Länge des untertitelfreien Vorlaufs zu früh** → **GEFIXT
  (2026-08-17, `5b2b0256`, released v0.81.1)**
  - **Symptom** (User-Fund an 03x06): Untertitel „massiv versetzt", TS OK.
    Gemessen: erster Untertitel im Original-TS bei 27117,848 s absolut,
    `first_video_pts` 27079,308 s → korrekte ES-Position **38,540 s**; die
    SRT begann aber bei 1,400 s, die `.mks` bei 0 → konstant **−37,14 s**
    über die volle Länge (letzte Cue alt 01:19:20,485 / neu 01:19:57,625).
  - **Mechanismus**: Der Subs-Only-TS enthält nur den Untertitelstrom.
    ffmpegs Default-Rebase nimmt dessen erstes Paket als Startzeit,
    `avoid_negative_ts` pinnt es fest, der mpegts-`muxdelay` addiert 1,4 s
    — das beabsichtigte `-output_ts_offset -ORIG_VIDEO_PTS` war damit
    vollständig neutralisiert: **jede** Aufnahme meldete „delay 1400 ms"
    (der rauchende Colt in allen sechs Logs vom 2026-08-17). Die
    ccextractor-`-delay`-Ableitung aus dem ersten Paket zementierte den
    Fehler in die SRT. Maskiert auf Material, dessen Untertitel nahe am
    Videostart beginnen (GUI-Abnahme 2026-08-16: Fehler ≈ 0; die übrigen
    Folgen der Staffel: ~4 s bzw. ~0 — deckt sich exakt mit dem Modell
    „Vorlauf − 1,4 s").
  - **Fix**: `-copyts -muxdelay 0 -avoid_negative_ts disabled` an der
    Subs-Only-Extraktion (Offset wird ehrliche Subtraktion) und `-copyts`
    am `.mks`-Schritt (sonst re-nullt die Matroska-Stufe). Verifiziert per
    Voll-Demux 03x06: „delay 38540 ms", SRT-Cue 1 = 00:00:38,540 mit
    korrektem Text, `.mks`-Pakete identisch, Versatz am Dateiende exakt 0.
  - Details der Flag-Semantik in `docs/code-map/ttcut-demux.md`
    (Untertitel-Export-Zeile).

- **Untertitel-Export als Option — und drei Schichten vorbestehender
  Defekte, die ihn immer leer laufen ließen** (2026-08-16, branch
  `feature/subs-option`)
  - **Option**: `--subs`/`--no-subs` (Default AUS, Long-Option-Shim vor
    getopts); DVB-Bitmap → `.mks`, eingebettetes SubRip → `.srt`;
    `[subtitles]`-Sektion der `.info` bleibt bei „aus" mit `count=0`
    gültig. GUI-Wahl je Lauf im User-Wrapper `VDR_Demux.sh`
    (Skripte-Repo `7dcb314`).
  - **Drei gemessene Altdefekte** (die bisherige Immer-an-Extraktion hat
    für DVB-UT nachweislich nie etwas geliefert):
    1. Der „empty, skipped"-Vorab-Check nutzte `ffprobe -read_intervals`,
       das auf realen DVB-UT-Streams NULL Pakete aufzählt, wo
       `ffmpeg -c copy` 678 KB/10 min extrahiert (Tatort 1994x05) —
       jeder Stream galt als leer. Fix: Byte-Zählung einer
       120-s-ffmpeg-Stream-Copy-Probe (Mitte, dann Dateianfang).
    2. Extraktion las aus der Timestamp-reparierten TS — die mappt nur
       `0:v:0`+`0:a?`, enthält also gar keine UT-Streams. Fix:
       `SUBS_INPUT_ARGS` sichert die Original-Quelle vor der Reparatur.
    3. ffmpegs `.sup`-Muxer akzeptiert nur PGS, kein `dvb_subtitle` —
       selbst erreichte Extraktion schrieb eine leere Datei. Fix:
       `.mks` mit `-f matroska`.
  - **Positiv-Beweis**: Rookie-07x11-Korpus-Demux mit `--subs` →
    `00001_deu.mks` 1,99 MB, `.info` `count=1`; Default-Lauf: keine
    UT-Dateien, „Subtitle export disabled"-Zeile, A/V-ES byte-identisch
    zum `--subs`-Lauf (Slice-Messung); `gate_audiofix.sh` 22/22.
  - **Materiallage gemessen**: 15/21 lokale Aufnahmen mit echten
    DVB-UT-Daten (237–440 KB je 2-min-Fenster); NAS-Stichprobe (26 von
    3296): 1× Das Erste HD mit Daten, Privatsender überwiegend ohne.
  - **Teletext bewusst NICHT umgesetzt** (Negativbefund): Voll-Scan aller
    3296 NAS-Aufnahmen → 43 PMT-Einträge `dvb_teletext`, davon nur 4 mit
    Datenpaketen (VDR schrieb die PMT mit, den PID meist nicht), und
    **keiner** davon enthält UT-Tafeln — ccextractor „No captions" und
    ffmpeg/libzvbi 0 Bytes selbst mit `-txt_page all` auf allen 4
    (ProSieben/Nitro 2013, SIXX 2015, arte HD 2015). Wer Teletext erneut
    erwägt: erst neues Material mit belegten UT-Tafeln beschaffen.
  - **Messfalle für die Nachwelt**: `ffprobe -read_intervals`/-Paket-
    Aufzählung ist auf DVB-Untertitel-Streams blind (0 Pakete bei
    nachweislich vollen Streams, alle Varianten inkl. `-probesize 8M`,
    `-show_packets`) — Datenpräsenz IMMER per
    `ffmpeg -c copy -f mpegts - | wc -c` messen.

- **ttcut-demux reicht beschädigte Tonrahmen durch, statt sie zu ersetzen**
  → **GEFIXT (2026-08-16, branch `feature/ttcut-audiofix`, Commits
  `a27954e7`..`70749afe`)**
  - War (Befund 2026-08-15, ProjectX-Vergleich gemessen): ein 90-min-Schnitt
    über MPG/mplex hatte 85 min Bild und nur 4,7 min Ton. Ursache lag in der
    Quelle: bei Byte-Offset 6 796 224 endete die gültige MP2-Rahmenkette (nach
    11799 Rahmen), es folgten 468 Bytes ohne Rahmenkopf, danach setzte die
    Kette wieder ein — mplex erklärte den Strom für defekt und ließ die
    Tonspur ab dort weg. Zusätzlich gefunden (Task 7): eine zweite, bis dahin
    unentdeckte Bruchstelle am Aufnahmeende (390 Bytes Junk).
  - **Fix**: neues eigenständiges C-Werkzeug `tools/ttcut-audiofix/ttcut-audiofix.c`
    — läuft die ES frame-genau ab (MP2/AC3/E-AC3), entfernt Junk-Bytes
    zwischen gültigen Rahmen, meldet CRC-defekte Rahmen (ohne sie
    anzufassen), Fix-Modus mit Selbstprüfung, Exit 0/1/2 (sauber/behoben/
    Fehler). Integriert in `tools/ttcut-demux/ttcut-demux`: pro Spur nach
    der AC3-Header-Reparatur und der Interlace-FPS-Korrektur, vor der
    Rev-3-Lückenreparatur. Fail-safe auf jedem Zweig: Werkzeug-Fehlschlag
    lässt die Originaldatei unangetastet; fehlt `ttcut-audiofix` im PATH,
    warnt das Skript und fährt fort.
  - **Meldung**: neue `.info`-Felder je Spur `audio_N_corrupt_ranges`
    (geclusterte Video-Frame-Bereiche aus Junk- und CRC-ms-Positionen, per
    korrigierter FPS umgerechnet, `≤2s`-Clustering wie `corrupt_frame_ranges`),
    `audio_N_junk_bytes`/`audio_N_dropped_frames` (Diagnose, bewusst nicht
    geparst). `TTESInfo` parst `audio_N_corrupt_ranges` in
    `TTAudioTrackInfo::corruptRanges` (gehärtet wie der globale
    `corrupt_frame_ranges`-Block). `TTAVData`-Cluster-Pass 3b macht daraus
    Zeitleisten-Marken „Tonstörungen: X–Y (Spur N)"; der Früh-Ausstieg-Wächter
    der Cluster-Dialog-Funktion wurde erweitert, damit ein reiner Ton-Defekt
    (kein Video-Befund) den Dialog trotzdem öffnet.
  - **Belege (Task 10)**: derselbe Realfall (2023-10-19 RTLZWEI-Aufnahme)
    lässt mplex jetzt bis zum Ende scannen („Scanned to end AU 119999", kein
    Abbruch mehr); finales .mpg Video=4799,440s / Audio=4799,976s /
    Diff=0,536s, vollständiger Audio-Decode fehlerfrei. Rohe Junk-Regionen im
    unangetasteten Quellauszug: `0@0ms:178`, `11834@284016ms:468`,
    `227212@5453088ms:390` (Summe 1036); demuxte `audio_0_junk_bytes=858` =
    468 (die im ursprünglichen TODO-Befund dokumentierte Region) + 390 (neu
    entdeckte Region am Aufnahmeende) — die 178-Byte-Startregion fällt in den
    818-ms-Vorspann-Trim (plausibler Mechanismus, so gekennzeichnet, nicht
    einzeln nachgewiesen). `.info` der Realaufnahme:
    `audio_0_corrupt_ranges=7079-7079,136306-136306`; der alte, unveränderte
    Video-Marker `corrupt_frame_ranges=7095-7095` bleibt bestehen (der
    Bildschaden dort war real). Defekt-Slice (40 MB, isoliert getestet):
    `audio_0_corrupt_ranges=1024-1024,2452-2452`, 990 Bytes Junk
    (Slice-Rand-Artefakte eingeschlossen), `dropped_frames=1`.
  - **Korpus-Nebenbefund (Task 7)**: die Comedy-Central-SDTV-Aufnahme
    (`MPEG2_SD576i25_16-9_AV-async_MP2-deu+eng`) trägt echte Defekte — Junk
    auf beiden Tonspuren plus abgeschnittenes Ende —, vom Sanitizer beim
    Korpuslauf gefunden, nicht künstlich erzeugt.
  - **Gate**: `tools/diag/gate_audiofix.sh`, 20 Checks im Default-Lauf
    (~11 s) + 2 weitere mit `--full` (voller Realaufnahme-Demux plus
    Auto-Cut/mplex End-zu-End). ASAN/UBSan über das gesamte Gate sauber,
    0 Reports (Task 6).
  - Offen: Anwender-GUI-Abnahme und Aufnahme in ein v-next-Release.

- **Audio-Padding bricht bei relativem `output_dir` ab** → **DONE
  (2026-07-31, `40087a4c`, v0.77.0)**
  - War: Der concat-Demuxer löst `file`-Einträge relativ zum Verzeichnis der
    Liste auf. `TEMP_CONCAT` liegt in `$OUTDIR` und listete `$OUTDIR/…`-Pfade
    → gesucht wurde `dir/dir/file`. Die Padding-Subshell starb, `set -e` riss
    das Skript am `wait` um: exit 254, keine `.info`, und auf dem Bildschirm
    keine Fehlermeldung (das Padding-Log liegt in `$PAD_LOG_DIR`).
  - Fix: `realpath` auf beide Einträge — dieselbe Absicherung, die die
    VDR-Multi-Datei-Liste am Kopf des Skripts längst hatte, samt Begründung
    im Kommentar. Die Listen von `repair_audio_with_silence_inserts` sind
    **nicht** betroffen (Basename-Einträge, Segmente liegen neben der Liste) —
    beim Fix mitgeprüft.
  - Beleg: 8-s-Tux-TS mit 7 s Ton (damit der Padding-Zweig läuft), relativ
    gegen absolut. Vorher exit 254 / nur `.m2v` + `.ac3`, nachher exit 0.
    Beide Läufe byte-identisch in `.m2v` und `.ac3`; die `.info` unterscheidet
    sich nur in Zeitstempel und Quellpfad. Absolute Aufrufe — der
    VDR_Demux.sh-Workflow — waren nie betroffen.

- **ttcut-demux: Löcher aus TS-Korruption / VDR-Signalverlust werden
  weder erkannt noch repariert** → **DONE** (2026-07-18, branch
  `feature/demux-defect-repair`)
  - Frame-skaliger PTS-Lücken-Scan (Video: DTS-basiert, 2,5× Frame-Dauer —
    PTS ist unter B-Frame-Reorder nicht monoton; Audio: 0,08s = 2,5× größte
    Paketdauer) über ALLE VDR-Segmente + Segmentnähte (vorher nur das erste
    Segment gescannt). Reparatur zeitachsen-treu: Audio-eigene Löcher →
    codec-native, layout-treue Stille (korrektes AC3-acmod statt
    Kanalzahl-Raten); Video-Löcher → passendes Audio-Stück entfernt.
    Assembly per Segment-Stream-Copy (kein Re-Encode der erhaltenen Audio-
    Anteile); überlappende/aneinandergrenzende Reparaturfenster werden vor
    der Assembly koalesziert (sonst ffmpeg-Abbruch „-to smaller than -ss").
  - Meldung: neue .info-Felder `es_missing_frames`/`es_missing_ranges`,
    `corrupt_frame_ranges`, `audio_N_silence_ms`/`audio_N_removed_ms` +
    unabhängiger, von der Lücken-Erkennung entkoppelter Zähl-Check-Warn
    (fängt stille Löcher ohne PTS-Sprung ab). TTCut-ng zeigt die Bereiche
    als geclusterte Error-Landezonen ("Videoverlust: X–Y (T s) — Audio
    angepasst", zusätzlicher "Signalverlust-Ende"-Marker bei >2s,
    "Bildstörungen: X–Y" für erhaltene, aber korrupt geflaggte Frames).
  - Gates (`docs/superpowers/sdd/progress.md`, Task 7): 07x11 (real, milde
    Beschädigung) 0 Fehlschläge, Drift −11ms. 07x12 (real, 5 Segmente,
    ≈7,6min Signalverlust) Drift von −35s auf −23ms, 496/496 Splices
    angewendet, alle 4 Segmentgrenz-Großlücken in `es_missing_ranges`.
    Saubere Aufnahmen byte-identisch (beide Codec-Familien).
  - Karte: `docs/code-map/ttcut-demux.md` ("Defekt-Erkennung und
    -Reparatur — Rev 3").

- **ttcut-demux: `repair_audio_with_silence_inserts` bricht bei
  überlappenden Gap-Fenstern ab (Silence-Insert schlägt fehl →
  Fallback-Padding statt echter Reparatur)** → **FIXED** (2026-07-18,
  commit 9c345ea fand den Defekt, Fix-Commit "ttcut-demux: coalesce
  overlapping gap windows before splice assembly")
  - ffmpeg meldete `-to value smaller than -ss; aborting`. Die Funktion ging
    von einer chronologisch sortierten, ÜBERLAPPUNGSFREIEN Partition der
    CLASSIFIED_FILE-Zeilen aus. Bei dicht beieinanderliegenden Mikro-Lücken
    überlappten `compute_audio_gap_silence_ms`-Zeilen und
    `emit_video_only_truncations`-Zeilen im Quell-PTS-Fenster.
  - **Fix**: Nach dem Intake-Loop werden die (pos,dur)-Einträge zuerst nach
    `pos` sortiert (Quell-Zeilen sind nur nach `src_start` sortiert; bei
    überlappenden Quell-Fenstern kann `pos = src_start - accumulated_collapse`
    dadurch NICHT-monoton werden — real auf Gate-1-Daten gemessen, ~13,7 ms
    Rückwärtssprung) und dann per Sweep zusammengeführt, wenn das nächste
    `pos` INNERHALB oder GENAU AUF dem Fensterende des vorherigen Eintrags
    liegt (`<=`, nicht `<` — zwei lückenlos aneinandergrenzende
    Audio-Gap-Zeilen erzeugen sonst einen Nullbreite-Schnitt, den ffmpeg
    ebenfalls als "-to smaller than -ss" ablehnt). Zusammengeführte
    Einträge nahe Null (< 1 ms) werden verworfen.
  - **Zweiter, dadurch erst sichtbarer Defekt mitgefixt**: Sobald die
    Überlappungs-Crashes weg waren, erreichten 3 von 4 Spuren erstmals den
    Concat-Schritt und scheiterten dort NEU (`Impossible to open
    './.gap_repair_PID/./.gap_repair_PID/segN.ext'`) — die Concat-Liste
    enthielt `work_dir`-relative Pfade, aber ffmpegs Concat-Demuxer löst
    relative Pfade IN der Listendatei relativ zu deren EIGENEM Verzeichnis
    auf (das ist bereits `work_dir`), wodurch der Präfix verdoppelt wurde.
    War vorher immer durch den früheren Überlappungs-Crash maskiert.
    Fix: nur `basename` in die Concat-Liste schreiben.
  - Gates (`/usr/local/src/CLAUDE_TMP/TTCut-ng/demuxrepair/gateruns/` [Material verloren 2026-08-16],
    `g1_final`/`g2_final`): 07x11 0 FAILED-Zeilen (39/39 Silence-Inserts
    angewendet, Delta -92ms), 07x12 0 FAILED-Zeilen (496/496 angewendet,
    Delta -35040ms → **-23ms**, alle 4 Großlücken weiterhin in
    `es_missing_ranges`). Clean-H.264-Regression byte-identisch zur alten
    Baseline.

- **ttcut-demux: Video-Dauer falsch gemessen → Über-Padding + irreführende Meldungen**
  → **FIXED 2026-07-12** (`f85b237` + `d7a046b` Skript, `fc2a573` TTCut-GUI)
  - Video-Dauer jetzt aus der Video-PTS-Spanne: `start_time` (erstes dekodierbares
    Bild, schließt Open-GOP-Leading-Bs aus) bis letzte PTS + eine Frame-Dauer, auf
    der reparierten TS. Futurama: 3 419 800 ms = 85 495 Frames, exakt gegen ffprobe
    count_frames (vorher Container 3 420 269 → Über-Padding). Frame-Zahl, Padding-Ziel,
    Drift folgen korrekt; Container-Dauer nur noch als Seek-Hilfe.
  - Warntext neutral: „N pictures with doubled PTS (field-picture pairs or TS corruption)".
  - GUI: Cluster-Klassifikation gleicht die .info-Positionen gegen die MPEG-2-Parser-
    Feldpaare ab → bestätigte heißen „Feldpaare:", nur unbestätigte „Defekt:"; reiner
    Feldpaar-Fall importiert still ohne Dialog. **Reihenfolge-Fix:** Auswahl + Dialog
    laufen in `onOpenVideoFinished` (Parser dann bereit), Pending-Flag verhindert
    Dialog beim Projekt-Reload.
  - Verifiziert: Video-ES byte-identisch, Audio-vor-Padding byte-identisch,
    es_extra_frames unverändert, H.264-Regression läuft, Benders-Audio bit-identisch.
    Protokoll `CLAUDE_TMP/TTCut-ng/demuxfix/REDEMUX.md` [Material verloren 2026-08-16].
  - `/usr/bin/ttcut-demux` aktualisiert (byte-identisch mit dem Repo-Stand, geprüft 2026-07-12).

- **Decode error detection for H.264/H.265 streams during demux** → **DONE** (v0.63.0)
  - Implemented as `ttcut-pts-analyze` (formerly `ttcut-esrepair`): mmap-based start-code scanner,
    per-segment decode testing with custom AVIOContext, multi-threaded, integrated into ttcut-demux and TTCut-ng
  - H.265 false positives fixed: `AV_EF_CAREFUL` only for H.264/H.265 (not MPEG-2)

- **Slot rule dropped audio at one-tick picture jitter** → **DONE**
  (2026-11-21, branch `fix/slot-rule-pts-jitter`). Reported by
  the user as short dropouts in BR Fernsehen Süd HD recordings (vdrslz),
  first suspected as hardware or DVB driver.
  - Measured on "Tatort – Schlangengrube" (7199 s): the TS is intact (CC,
    TEI, sync 0 errors over 63.4 M packets, no PTS jump, VDR journal clean);
    picture intervals are 1799 or 1801 ticks instead of 1800 (367× / 216×).
  - Replay of `pts_runs` + `video_slots` + `plan_audio_slots` (unchanged,
    from v0.87.1) on the ffprobe PTS lists gives exactly the demux log's
    numbers: MP2 kept 299885, dropped 38, silence 55; AC3 kept 224907,
    dropped 33, silence 48. With the fix: dropped 0, no silence insert
    inside the recording, slot table identical.
  - Cause: an audio frame exactly one frame duration behind a picture whose
    successor is 1801 ticks away was neither advanced to that successor nor
    inside its slot (1e-6 s tolerance, one tick = 11.1 µs) and was dropped
    "in a hole"; `video_slots` calls only > 1.5 frame durations a hole.
    AC3 (+8 ms start offset) got one silence frame right after. MP2 (−8 ms)
    continued on `last + 1` inside the 0.75·fd window and ran one frame
    (24 ms) early until a later jitter point put it back with two silence
    frames: 129,931 of 299,885 frames (43 %) sat 24 ms early, and the drops
    without silence appeared in no `audio_gap_frames` entry.
  - Introduced with the slot rule (`9b32909d`, 2026-10-08).
    `gate_av_sync_real.sh` did not see it: it demuxes the first 250 MB
    (~150 s here, first jitter point at 246.5 s) and bounds each frame at
    ±1 audio frame, which the 24 ms shift just meets.
  - Gate `demux_slotplan` cases 17 (MP2 and AC3 on a ±1-tick grid, plan
    equal to the jitter-free one) and 18 (1.4-picture gap is no hole); RED
    before the fix under gawk and mawk, GREEN after. Recordings demuxed
    since 2026-10-08 from such a channel need a new demux.
  - Was listed in `TODO.md` among the minor findings of the 2026-10-08
    review ("zwei Definitionen eines Lochs … bei Bild-PTS-Jitter fiele Ton
    ohne gemeldetes Loch weg, nicht gesehen"); removed there with v0.87.2.

- **`gate_av_sync_real.sh` missed the slot-rule jitter defect** → **DONE**
  (2026-11-21, branch `feature/av-sync-gate-whole-recording`).
  - Measured on "Schlangengrube" (now in the corpus as
    `HDTV/H264_High-8bit-SDR_720p50_progressive-pts-jitter-1799-1801_…`),
    unchanged gate: head mode (250 MB) PASS with identical figures for the
    broken and the fixed `ttcut-demux`; whole mode PASS as well — MP2
    alternated +8 / −16 ms (37 sections) inside ±25 ms, AC3 stayed at −8 ms
    because every drop got a silence frame.
  - Fix: `av_track_audit.py` counts per track source frames missing from the
    ES (whole-frame size, unique payload, inside the pictures) and ES frames
    the source does not carry, each only farther than 1 s from a picture
    hole, run break, edge (and, for inserted ones, a gap of the source
    track or the time before / after the source track); any count fails. The gate always audits the whole recording.
    Broken demux: LOST / FOREIGN 38 / 38 per MP2 track, 33 / 33 AC3 → FAIL;
    fixed: 0 → PASS.
  - Evidence the criteria do not fire on correct demuxes: 19 corpus
    recordings, fixed demux, 0 / 0; farthest allowed event 0.73 s (lost) and
    0.85 s (inserted) from its place. Final gate run, 20 recordings: 19 PASS,
    Comedy Central AV-async FAIL from the chain check only (TODO).
  - Rejected criteria, measured: one reading per track (correct recordings
    with signal loss have up to 26; one unexplained reading change in Rookie
    07x12 AC3 at 2892 s; blind to the AC3 side); the demuxer's own `dropped`
    stats (self-report of the tool under test); a tighter bound (correct
    readings reach −21 ms AC3, −18 ms MP2).
  - Traps: (1) the audit picked the source track from every 50th frame —
    on DF1 The Stolen deu and mul are byte-equal for long stretches and the
    mul ES was compared against deu (834 "lost" frames); now all frames.
    (2) Damaged packets are partial frames (968 instead of 576 bytes, 3400
    instead of 1792): without the size filter both Rookie recordings showed
    "lost" frames away from holes. (3) Work directories cut to 80 characters
    made Bibi-Files and Tatort share one; now the full name.

### Suche und Dekodierung

- **Audit-Lauf 18: Lese-Hypothesen der Karte `quality-check.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run18`)**. Scanner: 0 Kandidaten
  (Python). Messungen mit eigenem Material (Tux-H.264 + rosa Rauschen) und an
  Babylon Berlin 05x05.
  - **Q1** Konfiguration mit Abstand 9 s / Vorlauf 4 s → Bericht 5/2 „from
    TTCut-ng.conf" (gesucht wurde `[Common]`, geschrieben wird `[Settings]`
    mit `Common\…`). Mit 9 s wären zwei Störstellen 7 s auseinander eine
    Region gewesen.
  - **Q2** 200 ms Versatz ab Segment 2 (nachgemessen −203 ms) → PASS +0 ms.
    Jetzt Fenster an Anfang und Ende jedes Segments: −200 ms FAIL.
  - **Neu:** Tux-Ton ist ein reiner 1-kHz-Sinus — jede Korrelation darauf ist
    bedeutungslos; die frühere Grundlinie „A/V −2 ms PASS" sagte nichts.
    Jetzt Spitzenverhältnis ≥ 1,25 nötig, sonst „nicht messbar"; echter
    Fernsehton 2,98–6,84, Sinus ≈ 1.
  - **Q3** korrekte 29,97-fps-MKV: 219 „Anomalien" (Abstände genau 33/34 ms).
    Toleranz = ein Zeitschritt; dabei Gleitkomma-Falle 0,034 − 0,033 > 0,001.
  - **Q4** ohne `mkvmerge` Abbruch → `Recommends: mkvtoolnix`.
  - **Q5** zwei Referenzen (33 + 36 MB bei 33 MB ES), Standard `/tmp` (tmpfs
    46 GB) → eine Referenz neben dem Schnitt; echter Lauf 4,8 GB in 39 s.
  - **Q6** Hilfetext (7 Tests, Python 3.9 wegen `list[...]`-Annotationen).
  - Gate `quality_check` (5 Prüfungen alt rot, Kontrolle grün); run-gates 141.
  - Fallen: (1) Test-Ton immer auf Aussagekraft prüfen, bevor ein
    „A/V gleich" zählt. (2) Temp-Pfade: Werkzeug liefert `realpath`
    (`/media/…`), das Gate kannte den Symlink-Pfad.

- **Dead-Code-Audit, dritter Lauf** → **DONE (2026-09-27, Zweig
  `cleanup/dead-code-audit-3`)**. Skill `dead-code-audit`; 33 Kandidaten.
  Einstufung ohne Subagenten (User-Regel; Includes prüft der Compiler).
  - **Includes:** 50 Zeilen in 25 Dateien (30 Kandidaten); jede Übersetzungs-
    einheit ohne die Zeile und ohne alle zusammen mit `-fsyntax-only` und
    echter Compile-Zeile übersetzt — alle ok, keiner lieferte einen Typ nur
    transitiv.
  - **`TTMpeg2Decoder::decodeMPEG2Frame`:** seit Audit-Lauf 13 ohne Aufrufer.
  - **Alte Markerliste** (User-Entscheid): `TTMarkerList`/`TTMarkerItem`
    (369 Zeilen), Marker-API von `TTAVItem`/`TTAVData`, `<Marker>` schreiben.
    Befüllt vom VDR-Import („for the Marker tab") und vom Projekt-Parser, aber
    seit dem ersten Dead-Code-Audit (Marker-Tab weg) nirgends angezeigt;
    einziger Abnehmer war das Dirty-Flag. Gate `project_marker_dropped`.
  - `TTSearchTask::collectNextBatch` lebendig (Aufruf in Header-Template).
  - Prüfung: frisches Build-Verzeichnis je Stapel inkl. `diag` und
    `ttcut-burst-probe`; run-gates 140 PASS; `--auto-cut` master vs. Zweig auf
    Tux H.264 (3413 Pakete) und MPEG-2 (3850) — Paket-Prüfsummen, PTS, DTS
    identisch; Nachscan mit und ohne Linker-Signal konvergiert.
  - Fallen: (1) Build-Verzeichnis unter `CLAUDE_TMP` scheitert an moc
    (relative Pfade über den Symlink auf die andere Platte) — `build-audit`
    im Repo oder den echten Pfad nehmen. (2) Gate-Kriterium `grep -i marker`
    traf den Pfad des Arbeitsverzeichnisses. (3) `output-mux.md` führte seit
    Audit-Lauf 7 eine gelöschte Quelle (`extern/imuxprovider.h`) — der Pfad-
    Abgleich fand es.

- **Audit-Lauf 20: Lese-Hypothesen der Karte `dev-tools.md`** → **DONE
  (2026-10-02, Zweig `cleanup/code-audit-run20`)**.
  - **T1** `nal-verify.py`: lief mit zwei ffmpeg-Abschnitten, übersprang
    `h264_analyze` und `ldecod`, obwohl beide vorhanden sind
    (`os.path.exists` auf den nackten Programmnamen), ignorierte seine
    dokumentierten Argumente, fünf Funktionen ohne Aufrufer, Exit 0 trotz
    Fehlern → entfernt (User-Entscheid).
  - **T3** `make_damage_fixtures.sh` + `damage_ts.py`: kein Aufrufer, Ziel
    `CLAUDE_TMP/…/demuxrepair/fixtures` existiert nicht mehr, kein Gate
    liest es → entfernt (User-Entscheid).
  - **T5** `ttcut-screenshots.sh` mit `/bin/false` als Programm: „0 updated,
    0 unchanged", Exit 0. Jetzt Exit-Status der App und „kein Bild" als
    Fehler; Gate `screenshots_script` (alt rot). Offscreen läuft durch (21
    Bilder, 7 s); Gleichheit zu `xcb` nicht gemessen.
  - **T4** `make_test_video.sh`: Tux-Pfad relativ zum Skript, Zahlen und
    Aufrufhilfe berichtigt; Suite `mtv` vorher/nachher gleich.
  - **T6** Paketkopie: 76,7 MB in 2039 Dateien, davon 1466 ungetrackt
    (`.qtc_clangd`, `.cache`, `.superpowers`, `.claude`, ein Core-Dump von
    50 MB) → Ausschlussregeln, jetzt 15,7 MB in 574 Dateien. Paket vorher und
    nachher gebaut: dieselben 16 Dateien, bis auf Programm und
    Debian-Changelog prüfsummengleich.
  - **T2** Burst-Nachbau gegen den Detektor an einer echten AC3-Spur: Median
    bei gerader Rahmenzahl verschieden (24 von 25 Fenstern) → angeglichen.
    Pegel je Rahmen 0,6–1,9 dB verschieden; der Detektor trifft exakt
    `ffmpeg -drc_scale 0`, sein Decoder meldet aber `drc_scale=1`; nicht
    die Locale. **Ursache (Nachmessung am selben Tag):**
    `avcodec_flush_buffers` setzt im AC3-Decoder die Optionen auf null
    (`ac3_decode_flush` löscht den Kontext ab `frame_type`). Gefunden mit
    einem Messprogramm, das die Schritte des Detektors einzeln zuschaltet:
    Sprung ohne `flush` → Kompression an, mit `flush` → aus, unabhängig von
    der gesetzten `drc_scale`. Der Nachbau ruft ffmpeg jetzt mit
    `-drc_scale 0`; danach an 120 Grenzen alle Rahmen gleich bis auf den
    ersten nach dem Sprung (0,1–0,3 dB). Falle: `av_opt_get` VOR dem
    `flush` zeigt 1 und führt in die Irre.
  - **Folgemessung** an den beiden Neu-Kodier-Pfaden (Tonreparatur,
    acmod-Normalisierung) auf derselben Spur: neu kodierte Rahmen tragen
    `dialnorm` −31 statt −23 (+8,0 dB bei Abspielern mit `dialnorm`), die
    Kompression der Quelle fest im Ton (+1,2…+1,7 dB bei Abspielern ohne
    Kompression) und den Ton 256 Samples später. Offen → `TODO.md`. Falle:
    der Pegelvergleich je Rahmen streute um ±5 dB, solange der Zeitversatz
    nicht ausgeglichen war — erst die Kreuzkorrelation zeigte ihn.
  - Fallen: (1) Das Gate auf dem ALTEN Skript startet das echte Programm mit
    `xcb` — ein Fenster auf dem Desktop und ein geändertes
    `docs/MainWindow.png`. (2) `build-package.sh` ändert
    `debian/changelog` bis zum Ende des Laufs; solange nichts mit
    `git add -u` einsammeln. (3) Ein Vergleich mit den Wiki-Bildern sagt
    nichts über offscreen gegen xcb: sie stammen von anderem Material.
    (4) Shell-Hier-Dokument ohne Anführungszeichen am Endezeichen: Backticks
    im Text werden ausgeführt — ein `dpkg-buildpackage` in der Doku-Zeile
    startete so einen Paketbau im Repo selbst (1,1 GB Quellarchiv neben dem
    Repo, `build-deb/`, `debian/.debhelper`, die drei Werkzeug-Binaries
    ersetzt). Immer `<<'EOF'`.

- **Audit-Lauf 19: Lese-Hypothesen der Karte `ttcut-ac3fix.md`** → **DONE
  (2026-10-02, Zweig `cleanup/code-audit-run19`)**. Material: erzeugte
  AC3-Dateien (rosa Rauschen, 448 kbit/s, 250 Rahmen) und vier echte
  Aufnahmen; ffmpeg 9.0.2.
  - **Echtes Material:** Die Zählregel „Stereo-Header ab 384 kbit/s" schlägt
    bei 2 von 4 Spuren an (30 638 und 29 Rahmen). Beides ist gültiges Stereo
    mit 448 kbit/s neben 5.1, dekodiert ohne eine Fehlerzeile. Ein Fall, der
    die Reparatur brauchte, lag nicht vor.
  - **A1** bestätigt: Analyse-Lauf mit rc=1 unter `set -e` beendet den Demux
    ohne Meldung (altes Skript mit Stub: rc=1, keine `.info`). Jetzt Warnung.
  - **A2** bestätigt: Status der Pipeline war der von `tail -1`; eine
    Reparatur, die nach dem Schreiben scheiterte, wurde über die Spur
    geschoben. Jetzt beide Exit-Codes ausgewertet.
  - **A3** teils: Der Dekodiertest trennte 5.1-mit-Stereo-Header (rc=69) von
    gültigem Stereo (rc=0), auch bei 63 zerstörten Rahmen am Anfang — eine
    Fehlauslösung ließ sich nicht provozieren. Lücke: falsche Header ab
    Rahmen 100 → rc=0, 150 Rahmen blieben. Der Exit-Status ist kein Maß: er
    kippt erst über zwei Dritteln Fehlerrate. Jetzt volle Dekodierung mit
    gezählten Fehlerzeilen (2,8–3,5 s je 70-Minuten-Spur, nur bei Anschlag).
  - **A4** bestätigt: 5.1 mit Stereo-Header wird byte-gleich zum Original
    repariert; gültiges Stereo zwangsrepariert ist in 250 von 250 Rahmen
    CRC-defekt. Das Ergebnis prüfte niemand. Jetzt ersetzt die Kopie die Spur
    nur bei weniger Fehlerzeilen (beschädigtes Stereo: 315 gegen 1761).
  - **A5** bestätigt: 3000 Fremdbytes mitten in der Datei fielen im Fix-Lauf
    weg, vor dem Sanitizer, der sie gemeldet hätte. Jetzt bleibt jedes Byte.
    Dabei gefunden: Fremdbytes in der Dateimitte gaben gar keine Meldung.
  - **A6/A7** bestätigt, anders als vermutet: 44,1 kHz und E-AC3 ergaben je
    3 Zufallsrahmen statt 0; ein Fix-Lauf schrieb 4864 von 448 610 Bytes.
    Jetzt zählt ein Rahmen hinter Fremdbytes nur mit folgendem Sync-Wort,
    `bsid` über 10 ist kein AC3.
  - **A8** bestätigt: gleiche Ein-/Ausgabedatei leerte die Datei bei rc=0,
    dritter Dateiparameter ignoriert, Fehlertext nannte `-o`. **A9**: Wiki.
  - Gate neu `ac3fix_contract` (17 Prüfungen, 11 davon auf dem alten Stand
    rot). `gate_ac3fix.sh` alt gegen neu: alle Berichte gleich, die zwei
    reparierten Dateien nur um die vier jetzt erhaltenen Fremdbytes länger.
    Demux-Identität auf vier Fixtures gleich. Echte Spuren: Bericht vorher
    und nachher gleich, Kopie byte-gleich zur Eingabe.
  - Fallen: (1) ffmpeg erkennt `spur.ac3.fixed` nicht an der Endung — ohne
    `-f ac3` zählte die Prüfung der Kopie zu wenige Fehler, und das Gate
    (D4) fand es. (2) Ohne `-loglevel repeat+…` faltet ffmpeg gleiche
    Zeilen zusammen. (3) Nullen als Nutzlast dekodieren fehlerfrei; für
    „beschädigt" Zufallsbytes nehmen. (4) `/usr/bin/time` fehlt hier.

- **Audit-Lauf 17: Lese-Hypothesen der Karte `demux-helpers.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run17`)**. Echtes Material: Babylon
  Berlin 05x05 (1035 OCR-Untertitel, spupng-Dump mit denselben Flags wie
  `ttcut-demux`), Auswertung mit den Funktionen des Werkzeugs selbst.
  - **D1** TTCut-Rückfallpfad des Beispiels tot (geprüft). Dabei **D7**
    gefunden: `[ -x "$TTCUT_DEMUX" ]` auf den nackten Namen → das Beispiel
    brach ab, sobald `ttcut-demux` installiert war. Jetzt absolute Pfade.
  - **D2** gemessen: zweiter Lauf mit gleichem `-n` ersetzt Video, Ton,
    `.info` ohne Warnung (4 s → 6 s). Beide Skripte hängen jetzt bei Doppelung
    im selben Lauf das Aufnahmedatum an; `VDR_Demux.sh` per Pfad-Kopie mit
    Stub-`kdialog` geprüft.
  - **D3** gemessen (`python3 -S`-Wrapper): ohne Pillow weder Reparatur noch
    Hinweis → Warnung. **D4** → Gate `ocr_glyphs_selftest`.
  - **D5** bestätigt: 10/1035 Bänder ≠ Zeilen — 7 × Umlaut-Pünktchen als
    eigenes Band, 3 × leere OCR-Zeile. Jetzt 1035/1035. **D6** kein Fall.
  - C1: Untertitel-Extraktion und OCR-Aufruf je einmal; direkter und
    erzwungener Rückfallweg (Wrapper lässt die erste OCR mit 139 scheitern)
    vorher/nachher: SRT byte-gleich, MKS-Pakete, Video, Ton gleich.
  - Gates neu `vdr_example_names`, `ocr_glyphs_selftest`; run-gates 137 → 139.
  - Umbau: 6 Kandidaten (Scanner sieht nur Bash), 3 umgebaut (C1), 3
    deliberate. Store `docs/code-audit/build-verdicts-2026-09-27-run17.py`.
  - Fallen: (1) Stub-`kdialog` muss beide Aufrufformen können (mit/ohne
    `--separate-output`). (2) Eigene Befehlszeile mit dem Skriptpfad ergibt
    Treffer bei `ps | grep` — Prozesse mit `ps -eo pid,etime,args` ansehen.
    (3) Untertitel-Byte-Zahl vor dem Test messen: der erste Kandidat hatte
    einen PMT-Eintrag, aber 0 Bytes Daten.

- **Audit-Lauf 16: Lese-Hypothesen der Karte `navigator-window.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run16`)**. Wegwerf-Sonde
  `probe_navigator`: echtes Hauptfenster offscreen, Tux-Projekt, Ereignisfilter
  auf dem Übersichtsbalken (zählt Schnitte beim letzten Paint).
  - **N1** bestätigt: Schnitt über das Signal des Knopfes angelegt → Liste 2,
    Balken zuletzt mit 1 gezeichnet, 0 Paints seither; erst die nächste
    Schieberegler-Bewegung zeichnete neu. `emit refreshDisplay()` in
    `TTCutTreeView::onAppendItem` war seit dem Initial-Commit auskommentiert.
    Jetzt bei Anfügen und Entfernen, Navigator mit `update()`.
  - **N2** kein Problem: nur `onEntryDelete` entfernt einzelne Schnitte.
    **N3** unsichtbar (ein Bild = 0,15 px bei 6000 Bildern auf 888 px).
    **N5** harmlos (gespeichert werden nur die aktuellen Werte).
  - **N4** nicht gemessen (zwei Bildschirme beim User, offscreen nicht
    prüfbar) → `TODO.md`.
  - Gate `navigator_refresh` (alt rot beim Anfügen); run-gates 136 → 137.
    Screenshot-Lauf mit zwei Schnitten: Balken richtig, Hauptfenster
    unverändert.
  - Umbau: 10 Kandidaten auf den 14 Quellen der Karte, 9 umgebaut (mechanisch
    in `TTNavigatorDisplay`, leeres `setTitle` samt leerer `.ui`-Eigenschaft
    weg, `readSize`/`writeSize`, `centredGroupBox`, Proxy-Kopie aus
    `test_pulse_stylesheet`), 1 + 1 deliberate. Store
    `docs/code-audit/build-verdicts-2026-09-27-run16.py`.
  - Fallen: (1) `QScreen::grabWindow` liefert offscreen ein leeres Bild —
    Pixel-Prüfungen dort wertlos, Paint-Ereignisse zählen. (2) Eine leere
    Methode, die der Scanner als ungenutzt meldet, kann von `uic` aufgerufen
    werden (`.ui`-Eigenschaft `title`) — erst bauen. (3) Mein Klon-Urteil
    „`readSize` erledigt `f2467ce9`“ war falsch: der Klon war das
    Schreib-Paar; der Konvergenz-Scan zeigte es als offen.

- **Audit-Lauf 15: Lese-Hypothesen der Karte `logging.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run15`)**. Wegwerf-Sonde
  `probe_logging` und App-Läufe, alle mit eigenem `XDG_CONFIG_HOME`/
  `XDG_CACHE_HOME` (Einstellungs-Schlüssel liegen unter `[Settings]` als
  `LogFile\…` — zwei erste Läufe mit `[LogFile]` lasen nichts).
  - **H2** „Logfile erstellen“ aus: die alte Sitzung wanderte trotzdem nach
    `.1`, drei Zeilen landeten in der Datei — die Einstellung griff erst im
    Hauptfenster. Jetzt hält `main` alle Zeilen (`holdUntilConfigured`), bis
    `TTSettings::load` sie über `applyLogSettings` → `configure` freigibt;
    mit `qt.qpa.*`-Debug fallen Zeilen schon im `QApplication`-Konstruktor an.
  - **H3** in der GUI anders als gelesen: echter DVB-H.264-Schnitt (2500
    Bilder) mit `LogLibav=true` → 0 `[libav]`-Zeilen, 9 × `Playback error:
    [mpv:ffmpeg/video] h264: mmco: unref short failure`. libmpv übernimmt den
    prozessweiten av_log-Callback; der Schalter war wirkungslos. Ohne mpv
    verschluckte der Callback jeden libav-`ERROR`. Jetzt: Callback nach
    `mpv_initialize` zurückgeholt, Fehler immer, der Rest mit Schalter.
  - **H4** 128 `[][`-Zeilen in isolierten Gate-Logs, alle von abgefangenen
    „Unsupported audio type“-Ausnahmen. Jetzt loggt der `(caller, line)`-
    Konstruktor als `[error]`, FATAL trägt `[fatal]` und geht auf stderr.
  - **H5** schlimmer als gelesen: ohne `gzip` blieb die `.uncompressed`-Datei
    liegen und ab der zweiten Rotation wurde die vorletzte Sitzung gelöscht
    (`rename` aufs belegte Ziel scheitert, dann `remove(.1)`). Jetzt zlib im
    Prozess, kein Kindprozess mit 30-s-Wartezeit unter dem Mutex; neue
    Build-Abhängigkeit `zlib1g-dev`.
  - **H6** `[qt]` auf jeder eigenen `qDebug`-Zeile → `QT_MESSAGELOGCONTEXT`.
  - **H1** `acm-cut.sh`/`qc-autocut.sh` rotierten das Nutzer-Log → eigenes
    `XDG_CACHE_HOME`. Offen und nicht gemessen: zweite Instanz rotiert die
    Datei einer laufenden.
  - Gates neu (alle zuerst rot): `log_levels`, `log_file_off`,
    `log_libav_mpv`, `log_rotation`, `log_app_file_off`,
    `log_qdebug_context`, `acm_cut_isolated`; run-gates 129 → 136, alle PASS (die zwei Sanitizer-Gates brauchten zlib in ihrer eigenen Linkzeile).
  - Umbau: 19 Kandidaten auf den 11 Quellen der Karte, 14 umgebaut (C
    mechanisch: Ausnahme-Unterklassen erben die Konstruktoren, `explicit`,
    `const QString&`, Initialisierungsliste, `logFilePath()` per Referenz),
    5 deliberate (drei GUI-Klone gleicher Form, zwei Log-Methoden-Familien).
    Store `docs/code-audit/build-verdicts-2026-09-27-run15.py`.
  - Fallen: (1) mpv startet nur mit `LC_NUMERIC=C` — im Harness nach
    `QApplication` setzen. (2) Harnesses, die Logger-Optionen setzen, müssen
    das nach dem Laden der Einstellungen tun (`test_h26x_framerate`).

- **Audit-Lauf 14: Lese-Hypothesen der Karte `subtitle-core.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run14`)**. Wegwerf-Sonde `probe_srt`
  (parse/lookup/cut mit dem echten Parser und Schnitt) auf kleinen SRT-Dateien.
  - **H1** Keep-Segment nach dem letzten Untertitel: `searchTimeIndex` liefert
    den letzten, der Schnitt schrieb ihn erneut — `00:00:02,500 -->
    00:00:01,500 Drei`, Text aus einem entfernten Teil. Jetzt übersprungen.
  - **H2** Punkt statt Komma, einstellige Stunde, Positionsfelder → 0..0 ms
    (Qt: ungültige `QTime` = 0). Jetzt ein toleranter Ausdruck, unlesbare
    Zeile → Untertitel übersprungen mit Warnung.
  - **H4** Zeilenende nur aus der ersten Zeile → bei CRLF-dann-LF blieb nur
    der erste Untertitel. Jetzt LF-Trennung, CR davor weg.
  - **H6** unsortierte Datei → Overlay fand Untertitel nicht; jetzt stabil
    nach Start sortiert. **H3** Überlappung → Overlay zeigte einen; jetzt
    `TTSubtitleHeaderList::textAt` (alle, CRLF). **H5** BOM: kein Problem.
  - Zehn echte SRT-Dateien (9065 Untertitel): keine zeigt H2/H3/H4/H6; der
    neue Parser liest alle identisch zu einer unabhängigen Auswertung.
  - Gate `subtitle_core` (5 Prüfungen, alt alle rot); run-gates 129 PASS.
  - Umbau: 24 Kandidaten auf den 12 Quellen der Karte, 22 umgebaut (C1
    `TTAVData::warnLater` für vier verzögerte Warnfenster, C2 mechanisch in
    Untertitel-Klassen und `TTFileBuffer`, der jetzt nicht kopierbar ist),
    2 + 1 deliberate. Store `docs/code-audit/build-verdicts-2026-09-27-run14.py`.

- **Audit-Lauf 13: Lese-Hypothesen der Karte `mpeg2-decoder.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run13`)**. Wegwerf-Sonde
  (`probe_mpeg2_decoder`, Modi seq/race/last/qj/seek/cmp/null) auf den
  Tux-MPEG-2-Fixtures.
  - **H4** Zeitsprung: nach `moveToFrameIndex` noch `decodeMPEG2Frame` → 5 von 5
    Vorschaubildern zeigten das Bild danach. Jetzt `getFrameInfo`.
  - **H2** GOP ohne eigenen Sequenz-Header: Fixtures haben je GOP einen
    (255/255, 120/120, 255/255), echte DVB-TS fast immer (eine von sechs:
    772 vs 776 Startcodes). 50. Header aus dem 576i-Fixture entfernt → alle
    12 Positionen dieses GOP falsch (Bild des GOP davor). Jetzt nach dem
    Sequenz-Header ein zweiter Sprung auf den GOP-Header des Ziels (ohne
    Voll-Reset); Halbbild-Fixture mit zwei entfernten Headern: 1100–1300 gleich.
  - **H1** ein `static TFrameInfo` für alle Decoder (Wettlauf GUI↔Worker):
    in 2 × 300 Sprüngen nicht beobachtet, derselbe Zeiger aber belegt → Member.
  - **H5** `ArgumentNull` nur bei beiden Listen null; eine leere Kopfliste →
    Absturz (Exit 139) in `moveToFrameIndex`. Jetzt `||`.
  - **H3** Dateiende: letzte acht Positionen dekodieren richtig — nicht beobachtet.
  - **H6** Sprung je Bild beim Neu-Encode: 8–30× langsamer als sequentiell,
    Bilder gleich — außer mit Halbbild-Paar im Bereich (dann verschieden).
    User-Entscheid: belassen, als TODO („an einem echten Beispiel sehen“).
  - Gate `mpeg2_decoder_contract` (H1/H2/H4/H5 alt rot, neu grün); run-gates 128 PASS.
  - Umbau: 12 Kandidaten auf den 10 Quellen der Karte, 8 umgebaut (C1:
    `ttAvErrorToString` + `drainPackets` in `TTTranscodeProvider`, Komplexität
    `encodeFrames` 36 → 29; C2: `static_cast`, `const`), 4 + 2 (Nachscan)
    deliberate. Store `docs/code-audit/build-verdicts-2026-09-27-run13.py`.
  - Fallen: (1) Harness-Vorschaubild in Originalgröße → `QImage::scaled` gibt
    eine flache Kopie über dem Decoder-Puffer zurück, nach dem Worker-Ende
    freigegeben → Absturz im Vergleich; halbe Größe nehmen. (2) Stichproben
    aus zwei Bildpunkten meldeten „gleich“ auch dort, wo die Y-Prüfsumme
    Unterschiede zeigt — immer ganze Ebenen vergleichen. (3) `pkill -f` mit
    einem Muster, das in der eigenen Kommandozeile steht, beendet die Shell.

- **Bildrate roher H.26x-ES ohne .info + ttcut-demux-Halbierung** → **GEFIXT
  (2026-09-27, Zweig `fix/frame-rate-source`, Spec
  `2026-09-27-frame-rate-source-design`)**. Aus H5 von Audit-Lauf 12.
  - Gemessen (libav 9.0.2): `r_frame_rate` roher ES — Tux progressiv 100
    (echt 50), MBAFF 50 (25), PAFF 50 (25, wurde halbiert), HEVC 50 (50),
    DVB 720p50 100 (50); ohne SPS-Timing (JM-H.264 ohne VUI, x265
    `vui-timing-info=0`) 1200000/1. `avg_frame_rate` roher ES = Option
    `framerate` des Rohdemuxers (Vorgabe 25). `codecpar->framerate` (SPS/VPS-
    Timing des Parsers) auf allen Dateien mit Timing richtig.
  - Folge vorher: Schnitt Bild 1000–2499 ohne `.info` → MKV 15,008 s, Ton aus
    10,016–25,024 s (Chirp-AC3, Paket-MD5); nachher wie mit `.info` 30,016 s,
    Ton 20,000–50,016 s.
  - Regel jetzt `TTFrameIndexer::effectiveFrameRate`: `.info` (PAFF halbiert)
    → SPS-Timing → 25 angenommen (`TTFrameRateOrigin`), GUI-Hinweis
    `frameRateAssumed`. User-Entscheid beim Planen: `r_frame_rate`/
    `avg_frame_rate` ganz weg statt Plausibilitätsgrenze.
  - Gates: `h26x_framerate` (alt rot: 100/50), `framerate_assumed` (alt rot:
    1,2e+06), `framerate_hint`, `demux_framerate` (alt rot: Funktion fehlt).
  - `ttcut-demux`: Halbierung verglich TS-`r_frame_rate` mit ES-`avg_frame_rate`
    (immer 25) — 25i zufällig richtig, 29,97i-PAFF gerechnet falsch. Jetzt
    TS-`avg_frame_rate` (Korpus: überall richtig; libav summiert dafür die
    Paketdauern, die aus dem SPS-Timing kommen — ein PAFF-TS ohne SPS-Timing
    bliebe ungemessen auf der Halbbildrate). A/B auf drei Korpus-TS-
    Kopfstücken (DF1 PAFF, ServusTV MBAFF, Das Erste 720p50): `.info` und ES
    identisch. VDR-Mehrteiler nur gelesen.
  - Nebenbefund: Quellenangaben „ffmpeg 8.1.2“ waren falsch (installiert
    9.0.2); die betroffenen Stellen sind in 9.0.2 unverändert.
  - Abschluss-Review (Fable): merge-reif, 5 kleinere Befunde. Dabei gefunden:
    eine `.info` ohne `frame_rate` zwang still 25 fps (TTESInfo parste dann
    `"25/1"` als Vorgabe und `timingForVideo` gab sie als Rate der Datei
    weiter) — gemessen: 50p-Kopfstück mit solcher `.info` → 25/Info statt
    50/SPS. Jetzt `TTESInfo::hasFrameRate`; Gate-Fälle `norate` in
    `h26x_framerate` und `framerate_assumed` (alt rot). Die Begründung „TS-
    `avg_frame_rate` aus den Zeitstempeln“ war falsch (Summe der Paketdauern
    aus dem SPS-Timing, `demux.c` `compute_frame_duration`) und ist
    berichtigt; `gate_demux_framerate` prüft jetzt stderr (Mutante ohne
    avg-Schutz fällt durch); `_parse_fraction`-Altfehler → TODO.
- **Audit-Lauf 12: Lese-Hypothesen der Karte `h26x-stream.md`** → **DONE
  (2026-09-27, Zweig `cleanup/code-audit-run12`)**. Gemessen mit einer
  Wegwerf-Sonde (Keyframe-Flag gegen NAL-IDR, `findIDRBefore` an jeder
  Anzeigeposition, Vorschau-Fenster am Cut-Out, Cut-In-Gate bei
  ausgeschaltetem Encoder-Modus) auf den Tux-Fixtures (H.264 progressiv/PAFF/
  MBAFF, HEVC CRA) und 400 MB vom Anfang einer DVB-H.264-Aufnahme.
  - **H1** `findIDRBefore` lieferte kein IDR: die typisierten Access Units
    füllten `isIDR` aus dem libav-Keyframe-Flag (H.264 Recovery Point, HEVC
    jedes IRAP). Der IDR-Vorzug der Vorschau (`3535f922`, 2026-02-22,
    „excludes CRA/BLA“) hat nie gewirkt. Tux progressiv/HEVC: 120 Keyframes,
    1 IDR; DVB: 434 Keyframes, 0 IDR; PAFF/MBAFF geschlossen (120/120).
  - **H2** Suche in Dekodier-Reihenfolge: von einem führenden Bild aus kam
    der Keyframe dahinter — DVB 2555 von 12 834 Positionen (~20 %), z. B.
    `findIDRBefore(25) = 32`; 4-Bild-Schnitt [25, 28] → Vorschau-Fenster
    [32, 28] (1439 Fälle DVB, 119 HEVC). User-Entscheid: echtes IDR, Suche
    über Anzeigepositionen (auch HEVC-RADL nach einem IDR). Gate
    `h26x_idr_before` (600-AU-Kopfstücke): alt 552/554 falsche Positionen und
    11 gekippte HEVC-Fenster, neu grün.
  - **H3** (Nicht-Key-I-Bild bei H.265 Einstiegspunkt, bei H.264 nicht):
    in keiner Datei ein solches Bild; die H.265-Regel fiel mit C1 weg.
  - **H4** typisierte SPS/VPS/AU-Klassen als zweite Kopie des Bündels →
    C1: `tth264videoheader.*`/`tth265videoheader.*` entfernt, die Basisklasse
    liest das Bündel, Bildraten-Regel in `TTFrameIndexer::effectiveFrameRate`
    (−1016/+96 Zeilen). Verhalten je Anzeigeposition (Bildtyp, Cut-In/Out-
    Gate, `findIDRBefore`) plus Bildrate/Bildzahl auf fünf Dateien
    zeilengleich.
  - **H5** Kommentar in `ttStreamInfo` („r_frame_rate reliable“) falsch —
    gemessen: rohes H.264 progressiv/MBAFF meldet die doppelte Bildrate
    (50p → 100, 25i MBAFF → 50), PAFF die Halbbildrate (wird halbiert), rohes
    HEVC richtig; `avg_frame_rate` ist nur die `framerate`-Option des
    Rohdemuxers (Vorgabe 25). Schnitt ohne `.info` (Bild 1000–2499, echt
    50 fps, Chirp-AC3 per Paket-MD5 zugeordnet): MKV 15,008 s statt 30,016 s,
    Ton von 10,016–25,024 s statt 20,000–50,016 s. Kommentar korrigiert; ein
    Fix für den Fall ohne `.info` ist nicht entschieden (Warnung oder
    Bildrate aus dem SPS-Timing).
  - Umbau: 95 nie beurteilte Kandidaten auf den 22 Quellen der Karte, 76
    umgebaut (C1 ~60, C2 mechanisch: override, const, const-Referenz,
    Argumentnamen, ein H.26x-Cast, Hervorhebungs-Helfer im Zeitsprung),
    19 deliberate (Einrückung: `ttavutil`, `ttdisplayordermap` in die
    Ausnahmeliste); Nachscan konvergiert, offen im Umfang und projektweit 0.
    Store `docs/code-audit/build-verdicts-2026-09-27-run12.py`. run-gates.sh
    123 PASS; Screenshot-Lauf: Zeitsprung-Dialog und Videoliste unverändert.

- **`decodeFrameYUV()` hatte noch die alte unbegrenzte Skip-Schleife** →
  **GEFIXT** (2026-09-11, Branch `fix/decodeframeyuv-skip-loop`)
  - Der nicht-sequenzielle Zweig (Seek + Skip bis zum Ziel-Tag) hatte
    `guardMax = Streamlänge` und keine Abbruchprüfung — die Form, die
    `decodeFrame()` am 2026-08-28 verloren hat. Genutzt von
    `TTFrameSearchTask` (Gleichbild-Suche) einmal je verglichenem Bild.
  - **Zweiter Befund:** `TTFrameSearchTask` gab seinen zwei Wrappern gar
    keinen Cancel-Token, und `mAbort` war ein nacktes `bool` (GUI-Thread
    schreibt, Worker liest). Eine Abbruchprüfung in der Schleife wäre im
    Suchpfad also wirkungslos geblieben. Jetzt `std::atomic<bool>` und
    `setCancelToken(&mAbort)` an Referenz- und Suchwrapper.
  - Fix in `decodeFrameYUV()`: `guardMax` wie in `decodeFrame()` (Distanz
    Seek-Start→Ziel + Headroom bis zum zweiten Keyframe, mindestens 256),
    `isCancelled()` je Iteration mit stillem `return false` (kein Warnlog).
  - Gate `tools/diag/test_decode_cancel_yuv` (selbstkalibrierend wie
    `test_decode_cancel`; Moon-Crash, Display 5000 und 77777): vorher lief
    der Decode trotz Abbruch zu Ende und meldete „ok"; nachher kehrt er
    **2 ms** nach dem Signal ohne Bild zurück, danach dekodiert er wieder.
    Die 200-ms-Latenzprüfung greift bei diesem Material nicht (Decode 150–
    240 ms), entscheidend ist „kein Bild".
  - **Kein Laufzeit-Repro für das Drain-Bound:** mit verfälschten
    Metadaten (`BREAK_METADATA`-Muster) laufen die Tags auf diesem Pfad dem
    Ziel voraus und treffen es immer — 117 ms, falsches Bild, kein Drain
    (Defekt A, strukturell durch das Bündel verhindert). Die Grenze ist als
    Spiegel von `decodeFrame()` übernommen, nicht gemessen.
  - Regression: `test_framesearch_progress` (Duplicate-Fixture: 1452
    Meldungen, „Frame found" bei Schritt 1450) und `test_directed_search`
    (Tux H.264, Start 1500) vorher/nachher bis auf Zeitstempel identisch;
    `test_decode_cancel` weiterhin 4/4.
  - **Folge-Commit (Branch `fix/searchtask-cancel-token`):** `TTSearchTask`
    (gerichtete Suchen) reichte seinen Unter-Decodern ebenfalls keinen
    Cancel-Token weiter; der Abbruch griff nur zwischen den Batches (ein
    Batch = N parallel dekodierte Bilder, Latenz ≈ ein Decode). Keine
    unbegrenzte Schleife dort: `isFrameBlack()`/`buildHistogram()` sind
    distanzbegrenzt, `decodeFrame()` war bereits abbrechbar, nur ohne Token.
    Jetzt `setCancelToken(&mIsAborted)` in `openDecoder()` und
    `setupWorkers()` und je ein `isCancelled()`-Poll in den zwei
    distanzbegrenzten Skip-Schleifen. Gate `tools/diag/test_search_cancel`
    (Moon-Crash, Frames 5000/77777): vorher liefen `buildHistogram()` und
    `isFrameBlack()` trotz Absage zu Ende (114/112 ms, Bild geliefert),
    `decodeFrame()` mit Token kehrte schon in 49 ms zurück; nachher alle
    drei 0–1 ms nach dem Signal. `test_directed_search` (Tux H.264, Start
    1500, inkl. Abbruchfall) vorher/nachher identisch.

- **Equal-Frame Search: H.264/H.265-Support fehlt** → **DONE** (commit 24562c0)
  - `TTFrameSearchTask::decoderKindFor()` dispatcht codec-aware: `TTFFmpegWrapper` (YUV-API)
    für H.264/H.265, `TTMpeg2Decoder` für MPEG-2 — für Reference- und Search-Stream.
  - Algorithmus bleibt YUV-byte-delta (SSIM/cross-correlation wäre separate Verbesserung).

- **Parallele Dekodierung mit mehreren FFmpegWrapper-Instanzen** → **DONE** (Search-Performance-Refactor, gemerged d20a070)
  - `TTSearchTask` ist Coordinator mit lokalem `QThreadPool` + `parallelMap`; N Sub-Decoder
    (`TTSettings::searchWorkerCount`, Default 4) für Black-/Scene-/Logo-Suche
  - Scaling-Investigation: Sweet Spot 4-8 Worker, siehe `project_hevc_search_perf_investigation.md`

### GUI und Wiedergabe

- **Abbruch beim Schließen des Fensters nach Verschieben einer
  Schnittlisten-Zeile** → **DONE (2026-12-25, Zweig
  `fix/cutlist-teardown-crash`)**, Spec
  `docs/superpowers/specs/2026-12-25-two-crashes-design.md`.
  - SIGABRT 2026-12-25 12:38, `Q_ASSERT` in `QList<TTCutItem>::at`. Zuerst
    als „beim Entfernen eines Eintrags" notiert; die Aufrufkette beginnt aber
    bei `closeEvent → closeProject → TTAVData::clear`.
  - Beim Leeren verlässt der Eintrag die Datenliste, bevor seine Zeile aus
    der Anzeige genommen wird. Das Herausnehmen ändert die Markierung, und
    `onItemSelectionChanged` las `cutItemAt(aktuelle Zeile)` hinter dem Ende
    der schon kürzeren Liste. Nachgestellt nur nach „Zeile nach oben" (vier
    Schnitte, Zeile 1 markiert und verschoben); neun andere Kombinationen
    blieben stabil.
  - Fix: `TTCutTreeView::onRemoveItem` sperrt die Meldung
    (`mAllowSelectionChanged`) während des Herausnehmens, wie
    `onEntryDelete` es schon tat. Gate `cutlist_teardown` (3 Fälle).

- **Logo für TTCut-ng** → **DONE (2026-10-25, branch `feature/logo-redo`,
  commits `caf10ce2`, `031723e1`, `d77ed64c`, merge `adcc21c5`; released in
  v0.86.5)**
  - Projekt braucht ein wiedererkennbares Logo/Icon für GitHub, Debian-Paket, Desktop-Launcher
  - Anforderungen: SVG (skalierbar), funktioniert als 16x16 bis 512x512, passt zu Video-Editing
  - **Result:** hand-built SVG from a generator (`tools/logo/gen-logo.py`,
    `tools/logo/render-icons.sh`): curved film strip, scissors, Tux.svg
    unchanged in the last frame. 16/22/32 px are a separate, bolder drawing.
    Spec `docs/superpowers/specs/2026-10-25-ttcut-logo-redo-design.md`, plan
    `docs/superpowers/plans/2026-10-25-ttcut-logo-redo.md`.
  - **Qt findings (measured, Qt 6.11.2):** the SVG icon engine Plasma uses
    draws nothing inside a nested `<svg>`, ignores `clip-path` entirely and
    skips `feComponentTransfer`; `<mask>` and `feColorMatrix` work. The
    generator turns Tux's 13 clipPaths into white masks. RMSE could not
    detect the "clips ignored" case (0.01336 vs limit 0.0134); gate check
    `qt_matches_rsvg` counts pixels differing >10 % at 512 px instead (good
    5.3-6.1, limit 9.2, regressions >= 80).
  - **App icon:** `ttAppIcon()` (`gui/ttthemedicon.h`) uses the bundled PNGs
    only; `QIcon::fromTheme("ttcut-ng")` found the old package's
    `/usr/share/pixmaps/ttcut-ng.png` and the About dialog showed the old
    logo (measured; `test_app_icon` case `stale_fallback_ignored`
    RED→GREEN). `debian/rules` installs into the hicolor theme instead.
  - **Gates:** `logo` (`tools/diag/gate_logo.sh`, 15 checks: assets equal
    generator output, Tux attribution, ring/film separation, Qt vs librsvg)
    and `app_icon`. Full gate run 145 PASS / 0 FAIL / 0 SKIP. The user
    checked Plasma on both screens (scale 1.5/1.75): new logo in title bar,
    task bar, launcher, Alt+Tab and About dialog, all sharp.

- **Schieber und Mausrad auf allen Codecs gleich schnell** (TODO
  „H.265-UHD: Schieber reagiert träge") → **DONE (2026-10-18, Zweig
  `fix/slider-drag-preview`)**. Vorgabe des Users: „bei Codecwechsel nie die
  Einstellung ändern müssen".
  - **Ausgangslage, gemessen**: genaues `decodeFrame()` auf UHD
    `Designermode` 1262 ms (Ziehen) / 1390 ms (Sprung) im Median
    (2026-08-28); je Codec 2026-10-18 (`test_slider_decode_cost`, 10
    Sprünge, Median/Max): Tux H.264 84/121 ms, PAFF 39/150, MBAFF 44/124,
    Tux H.265 4K 689/756, UHD 1396/1631. Neues Harness
    `tools/diag/test_slider_latency` (echtes Hauptfenster offscreen, Stil
    Breeze, Bildwechsel = Paint mit neuem Pixmap-Schlüssel, 10-ms-Herzschlag
    für Stillstand): Ziehen zeigte **0 Bilder** (Entprellung startete bei
    jeder Bewegung neu), Festhalten in der Leiste ebenso, fünf Mausrad-Rasten
    froren 6 s ein, ein Klick 1,07 s.
  - **Umbau in Schritten**, jeder mit User-Rückmeldung: Ziehen im Takt statt
    entprellt („viel besser"); Festhalten in der Leiste per Event-Filter wie
    Ziehen, vorwärts aufs I-Bild danach (Seitenschritt 40 < GOP 49 stand
    sonst still); Mausrad gesammelt — auf HD langsamer als vorher (~220 statt
    ~70 ms je Raste, „träger"), daher ersetzt: **FastSlider an** → Rad,
    Klick, Sprung und Loslassen nur zu I-Frames über den schnellen
    Keyframe-Weg (pixelgleich zum genauen, Gate `keyframe_preview_identity`,
    auch UHD 20/20); **FastSlider aus** → Rad nach Kosten der letzten drei
    genauen Bilder (< 200 ms sofort genau). Hinter dem letzten I-Frame bewegte
    sich mit FastSlider nichts (Taste „Ende" auf dem Schieber, auch master) →
    `TTVideoIndexList::iFrameForward`. Beschriftung „Schieber und Mausrad nur
    zu I-Frames springen".
  - **Ergebnis FastSlider an** (Median, freie Maschine): Klick/Sprung MPEG-2
    49–50 ms, H.264 53–59, H.265 4K 95–97, UHD 197–203 ms; Rad je Raste 2–7 /
    6 / 139 ms; längster Stillstand UHD 175 ms (vorher 1,4–2,4 s).
    User 2026-10-18 mit H.265: „Scrollen und Slider verschieben fühlen sich
    beide gut an".
  - **Unterwegs gefunden**: MPEG-2-Decoder hing am Dateiende eines
    Halbbild-Videos endlos (`decodeNextFrame`, auch master; Gate
    `mpeg2_end_frame`). Absturz beim Schließen eines Meldungsfensters nach
    dem Dateidialog = KDE-Bug 523039 (plasma-integration 6.7.4, behoben in
    6.7.5), nicht TTCut-ng; User wartet auf das Paket.
  - **Messfallen**: Ziel-Orakel vor der Messung füllt den Bildcache (alle
    Bilder nach 5 ms); `join()` des Sender-Threads blockiert den GUI-Thread;
    die GUI sortiert die Indexliste bei Öffnen (`sortDisplayOrder`), ein
    Harness ohne das vergleicht falsche Stellen.
  - Gates: `slider_drag`, `slider_hold`, `slider_wheel`, `slider_click`,
    `slider_end`, `keyframe_preview_identity`, `mpeg2_end_frame`. Spec
    `docs/superpowers/specs/2026-10-17-slider-drag-preview-design.md` (lokal).

- **Vorschau ohne geteilte Smart-Cut-Engine: stilles Ende, Abbruch
  verloren** (TODO „Vorschau-Rückfall-Engine ist nicht abbrechbar“,
  Kartenbefund 2026-08-15) → **ERLEDIGT (2026-10-17)**, Zweig
  `fix/preview-fallback-cancel`, Commit `5df23670`.
  - Gemessen vor dem Fix (`test_previewcut_abort`, Tux H.264 + AC3, Kopie
    des Videos ohne Leserecht): die geteilte Engine und je Clip eine lokale
    scheiterten sofort an „Cannot open ES file“; die Vorschau endete als
    fertig — `cutPreviewFinished`, 0 Clips, kein Dialog. Leserecht zurück
    vor der lokalen Engine von Clip 1 und Abbruch im selben Moment: Ende
    nach 332 ms als Abbruch, aber der Encoder hatte Clip 1 ganz gerechnet
    (I:1, P:47, gleiche Größen wie ohne Abbruch; Clip 1 dauert 347 ms).
    Der Abbruch erreichte weder `initialize` noch `smartCutFrames` der
    lokalen Engine, erst die Abfrage im Tonschnitt.
  - Gelesen: `TTESSmartCut::initialize` scheitert nur an einer nicht
    lesbaren Datei, einem unbekannten Codec oder einem Abbruch; die lokale
    Engine half also nur, wenn die Datei zwischendurch wieder lesbar
    wurde. Sie war der ursprüngliche Weg je Clip (`1cf22691`), beim
    Einführen der geteilten Engine als Rückfall stehen geblieben.
  - Fix (vom User gewählt: Rückfall entfernen statt abbrechbar machen):
    scheitert die geteilte Engine ohne Abbruch, endet die Vorschau als
    Fehlschlag mit `lastError()` im Dialog; die lokale Engine ist weg.
  - Gate `previewcut_abort`, neuer Fall `previewcut_noread` (vorher rot:
    „cutPreviewFinished fired“).
  - Befund des Abschluss-Reviews, gemessen und behoben: ein Abbruch in der
    Durchsicht der geteilten Engine ließ die Clip-Schleife ohne Engine
    weiterlaufen — `onUserAbort` erreicht die Engine, bevor es das
    Task-Kennzeichen setzt, und die Schleife verließ sich auf
    `isAborted()`. Bis zu diesem Zweig fing das die lokale Engine auf.
    Fall `previewcut_initcancel` (Abbruch beim Log „Parsing ES file“, das
    Fenster per Message-Handler 200 ms aufgehalten): vorher 5 von 5 SIGSEGV
    in `smartCutFrames` mit `this=0x0`, danach 20 von 20 grün. Ohne das
    Aufhalten 0 Abstürze in 150 Läufen. Der Init-Zweig wirft jetzt selbst
    `TTAbortException`.
  - Nicht gemessen: was das Hauptfenster bei der alten leeren Vorschau
    zeigte; wie lange der verlorene Abbruch bei einer abendfüllenden
    Aufnahme gedauert hätte.

- **Öffnen-Tasks und Ton-/Untertitelstreams wurden nie freigegeben** →
  **ERLEDIGT (2026-10-17)**, Zweig `fix/open-task-lifetime`, Commit
  `7d38cc65` (gefunden beim Fix des H.26x-Öffnen-Abbruchs).
  - Gemessen vor dem Fix (`test_open_cancel pending`, lebende Objekte über
    die Objekt-Hooks von Qt): nach jedem Lauf, fertig oder abgebrochen,
    lebten alle Öffnen-Tasks weiter — niemand löschte sie. Und ein Abbruch
    in der Kopfliste einer langen MP2-Spur (30 × Tux-MP2, 86 MB) ließ
    1 `TTAudioStream` ohne Besitzer zurück (bei 30, 60 und 100 ms).
  - Erster Fix-Versuch verworfen: `finished`/`aborted` → `deleteLater` beim
    Besitzer (wie `TTCutMainWindow::startAnalysisTask`) stürzte in 5 von 30
    Läufen ab (SIGSEGV in `TTThreadTaskPool::disconnectTaskSignals`; vor
    jedem Absturz „task destroyed while still enqueued“) — das
    `deleteLater` lief vor dem Pool-Handler. Erklärung abgeleitet: die
    Aufgabe sendet aus dem Arbeitsthread, der GUI-Thread führt das erste
    Ereignis aus, bevor das zweite eingereiht ist.
  - Fix: `TTThreadTaskPool::startOwned` — der Pool löscht die Aufgabe am
    Ende seines eigenen Handlers. `onUserAbort` der Öffnen-Tasks sichert
    sich mit `QPointer` (`abort()` einer wartenden Aufgabe lässt die
    Ereignisschleife laufen). Ton- und Untertitel-Task geben ihren Stream
    in `cleanUp` frei wie der Video-Task (Untertitel nur gelesen, nicht
    ausgelöst).
  - Gate `open_cancel`: `pending`-Fälle verlangen 0 lebende Tasks (alle
    vier vorher rot; Positivkontrolle: beim Ende des Pool-Laufs sieht die
    Zählung die Tasks noch); `open_cancel_index_264_repeat` (20 Läufe, gegen die
    verworfene Variante Absturz im 2. Lauf); `open_cancel_audio_mp2`
    (vorher rot). 120 Wiederholungsläufe der Absturzfälle ohne Fehler.
  - Offen → `TODO.md`: dasselbe Wettrennen bei Hauptfenster und Suche (nicht
    gemessen); Ton-/Untertitel-Öffnen prüft `isAborted()` nirgends (gelesen).

- **Abbruch beim Öffnen eines H.264/H.265-Videos wirkte nicht** →
  **ERLEDIGT (2026-10-17)**, Zweig `fix/h26x-open-cancel`, Commit
  `6a910649` (gefunden beim Fix des Elements eines abgebrochenen Öffnens).
  - Gemessen vor dem Fix: `TTOpenVideoTask::onUserAbort` setzte
    `TTAVStream::mAbort`, aber weder `TTH26xVideoStream::createHeaderList`
    noch die Paketschleife von `TTFrameIndexer` fragten es ab. Abbruch beim
    ersten Fortschrittsbericht über 10 % (Tux H.264 bei 3654628 von
    33223896 Bytes, Tux HEVC bei 8249904 von 74999133): beide Male lief der
    Indexaufbau bis zum Ende, das Video stand in der Liste.
  - Fix: `TTFrameIndexer::build` bekommt das Kennzeichen als
    `const std::atomic<bool>*` und liest es vor jedem Paket; ein
    abgebrochener Aufbau gibt `false` mit `wasCancelled()` zurück,
    `createHeaderList` wirft `TTAbortException` (Abbruch, kein Fehler).
    `mAbort` ist jetzt `std::atomic<bool>` (auch MPEG-2-, Ton- und
    SRT-Leser).
  - Beim Umsetzen gemessen und mit behoben: ein Abbruch nach 0–3 ms traf
    den Task, bevor er einen Stream hatte — `onUserAbort` konnte kein
    Kennzeichen setzen, der Index wurde ganz gebaut (3 von 3 Läufen).
    `TTOpenVideoTask::operation` prüft `isAborted()` jetzt vor und nach
    `createHeaderList`.
  - Gate `open_cancel`, neuer Modus `test_open_cancel index`, Fälle
    `open_cancel_index_264`, `_265` (Abbruch nach Fortschritt) und
    `_264_0ms`; alle drei vorher rot, danach 14 von 14 grün in drei Läufen
    (erster Stand des Fixes).
  - Nicht gemessen: wie lange der Indexaufbau einer abendfüllenden
    Aufnahme dauert.
  - Befunde des Abschluss-Reviews, gemessen und behoben:
    der Stream eines abgebrochenen oder gescheiterten Öffnens wurde nie
    freigegeben (nach jedem Abbruch 1 lebender `TTVideoStream` samt offener
    Datei, auch MPEG-2; bestand schon vorher) — `cleanUp` gibt ihn jetzt
    frei, solange `finished()` ihn nicht übergeben hat, ein Mutex schützt
    den Zeiger gegen `onUserAbort`. Und ein Abbruch während
    `createIndexList`/Sortierung ließ das Video erscheinen (Abbruch beim
    Bericht „header list created“: 25 von 25 Läufen) — die zweite
    Abfrage steht jetzt direkt vor `finished()`. Gate-Fall
    `open_cancel_index_264_late`; alle Index-Fälle zählen die lebenden
    `TTVideoStream` mit. Danach 15 von 15 grün in drei Läufen, der späte
    Fall 10 von 10 je Codec.

- **Element eines gescheiterten oder abgebrochenen Öffnens wurde nie
  freigegeben** → **DONE (2026-10-16, Zweig `fix/pending-video-items`)**
  (Rest des Abbruch-Fixes darunter).
  - Gemessen mit gdb (Haltepunkte auf Konstruktor und Destruktor von
    `TTAVItem`, bis zum Prozessende): gelungenes Öffnen 1/1 (Kontrolle),
    Video scheitert (Füllbytes als `.264`, Tonspur lädt) 1/0, MPEG-2 nach 20
    und 100 ms abgebrochen 1/0 — im 100-ms-Fall hing die fertig geladene
    Tonspur mit dran. LeakSanitizer meldete es nicht. Speicherbedarf nicht
    gemessen.
  - Fix: `onThreadPoolExit` gibt frei, was am Ende eines Pool-Laufs noch in
    `mPendingVideoItems` steht (`dropPendingVideoItems`, auch von
    `endAbortedProjectLoad` benutzt; nimmt das Element auch aus der
    Vormerkung für den Fehlerbild-Dialog). Die Falle aus dem TODO —
    `onThreadPoolExit` läuft innerhalb des modalen Fehlerbild-Dialogs von
    `onOpenVideoFinished` — ist entschärft: das Element verlässt
    `mPendingVideoItems` jetzt am Anfang des Handlers statt vor dem
    Anhängen. Gegenprobe ohne diesen Teil: Element im Dialog freigegeben,
    Liste zeigt ins Leere, Absturz (rc 139).
  - Gate `open_cancel`, neue Fälle `pending_fail`, `pending_cancel` (beide
    vorher rot: 1 lebendes Element, 0 in der Liste), `pending_ok` und
    `pending_dialog` (Kontrollen). Gezählt werden die lebenden `TTAVItem`
    über die Objekt-Hooks von Qt (`qtHookData`), ohne neue Schnittstelle im
    Programm.
  - Dabei gefunden: der Abbruch beim Öffnen eines H.264/H.265-Videos wirkt
    nicht (kein Abbruch-Abfrage im Indexaufbau) → `TODO.md`.

- **Abbruch beim Öffnen eines Videos oder Projekts stürzte ab** →
  **ERLEDIGT (2026-10-16)**, Zweig `fix/logo-roi-profile` (Lesebefund der
  vollen Kartenprüfung „Abbruch während eines Projektladens: mögliches
  doppeltes Löschen“; die Messung fand zwei andere Fehler).
  - Gemessen vor dem Fix (Wegwerf-Prüfprogramm, Hauptfenster offscreen,
    Abbrechen-Knopf der Fortschrittsleiste `<ms>` nach dem Start): ohne
    Sanitizer SIGSEGV beim Tux-H.264-Projekt nach 20 ms, beim HEVC-Tux
    nach 20 und 100 ms, beim frischen Öffnen nach 20 und 100 ms (330-MB-ES
    aus zehn Tux-Kopien); gdb jedes Mal in `onOpenVideoFinished` bzw. den
    Baumansichten. Später (Laden schon fertig) sauber.
  - **A**, AddressSanitizer: `TTOpenVideoTask::onUserAbort` gab das
    `TTAVItem` frei (`if (!isInList()) delete`, aus dem ursprünglichen
    TTCut), das seit `b56927cd` `TTAVData` über `mPendingVideoItems`
    gehört; die eingereihten `finished` von Video-, Ton- und
    Untertitelaufgabe benutzten es danach (`setVideoStream`,
    `appendAudioEntry`). Das im TODO vermutete doppelte Löschen in
    `endAbortedProjectLoad` kam in keinem Lauf dran — der Absturz kam
    vorher. Fix: das `delete` fällt weg.
  - **B**, AddressSanitizer bei 0 ms: `TTThreadTask::abort()` hielt „nicht
    laufend, nicht abgebrochen, nicht fertig“ für „nie gestartet“, sendete
    `aborted` und rief `cleanUp()`. So sieht es auch kurz nach dem Start
    aus (`TTOpenVideoTask::cleanUp` gab `mpVideoType` unter `operation()`
    frei) und während `run()` in `cleanUp()` steht (doppeltes Freigeben in
    `TTOpenSubtitleTask::cleanUp`). Eine wirklich wartende Aufgabe wurde
    gemeldet und vom Besitzer gelöscht, `QThreadPool` startete sie trotzdem
    noch. Fix: „nie gestartet“ heißt `QThreadPool::tryTake()` gelingt; dann
    `cleanUp()` vor `aborted` (wie in `run()`), sonst nur `mIsAborted`.
  - Gates: `open_cancel` (Einheit: Element lebt nach `onUserAbort`; Ablauf
    0/20/100 ms für frisches Öffnen und Projekt), vorher Einheit und beide
    20-ms-Fälle rot (rc 139 und 134); `task_cleanup_order` mit den Fällen
    `end` (vorher cleanUp 2, aborted 1) und `queued` (vorher cleanUp 2,
    aborted 2). Unter ASAN nach beiden Fixes: 0 und 20 ms, Projekt und
    frisches Öffnen, 40 von 40 Läufen ohne Befund. 22 weitere Abbruch- und
    Aufgaben-Gates grün; `abort_after_finish` Fall 2 wurde rot und ist
    umgestellt: er brach eine Aufgabe ab, die keinem Pool übergeben war —
    das tut die Anwendung nirgends (Suche, Zeitsprung, Vorschau übergeben
    vorher; die Vorschau reicht an eine `startNested`-Aufgabe weiter, die
    jetzt beim Start über `mIsAborted` endet). Jetzt wartet die Aufgabe
    hinter einer Sperre in der Warteschlange von `QThreadPool`: aborted 1,
    cleanUp 1, keine `operation()`.
  - User-Entscheid 2026-10-16: die frühere Gate-Zusage aus `0af72ab1` (auch
    eine nie übergebene Aufgabe meldet `aborted`) entfällt, und Fix B bleibt
    bei `tryTake()` statt des im Entwurf genannten Kennzeichens in `run()` —
    das Kennzeichen hätte die Lücke zwischen Warteschlange und Start von
    `run()` nicht geschlossen.
  - Offen geblieben: das Element eines abgebrochenen oder gescheiterten
    frischen Öffnens blieb in `mPendingVideoItems` liegen → erledigt am
    selben Tag, Eintrag „Element eines gescheiterten oder abgebrochenen
    Öffnens“ darüber.

- **Fenster ohne Schutz im Lauf ohne Oberfläche** → **ERLEDIGT ohne
  Code-Änderung (2026-10-16): nicht erreichbar** (Lesebefund der vollen
  Kartenprüfung: `TTAVData::showImportAsStreamPointsWarning` ruft
  `msgBox.exec()` ohne Abfrage von `mNonInteractive`).
  - Gemessen (Wegwerf-Prüfprogramm, Tux-H.264 mit `audio_gap_frames=1000`
    in der `.info`, Projekt mit einem Schnitt, jedes modale Fenster gezählt
    und geschlossen): frisches Öffnen (`onReadVideoStream`) zeigt „Defective
    Frames Detected“; der Weg von `--auto-cut` (`runAutoCutMode`) zeigt
    kein Fenster, Rückgabe 0, MKV geschrieben.
  - Grund: beide Aufrufer hängen am frischen Öffnen — der Fehlerbild-Dialog
    nur für Videos, die `openAVStreams` vorgemerkt hat, die
    Integritätswarnung steht in `openAVStreams`. `--auto-cut` setzt als
    einziger Lauf `mNonInteractive` und lädt nur Projekte; das Projektladen
    geht an `openAVStreams` vorbei, Video-Argumente wertet `main()` in dem
    Zweig nicht aus.
  - Festgehalten in der Karte `ttcut-demux` (Abschnitt zum ungeschützten
    Dialog): öffnet `--auto-cut` je frisch, braucht es die Abfrage.

- **SRT mit UTF-8-BOM: falsche Warnung, vor einer Leerzeile fehlte der
  erste Eintrag** → **ERLEDIGT (2026-10-16)**, Zweig `fix/logo-roi-profile`
  (Lesebefund der vollen Kartenprüfung; die Karte `subtitle-core` nannte
  den BOM nach Audit-Lauf 14 „not a problem“).
  - Gemessen vor dem Fix (Gate `subtitle_core`, Fall H5, zwei Einträge,
    der erste „Über“): BOM direkt vor „1“ ergab die richtigen Einträge und
    die Warnung „Subtitles in bom.srt missing. Reading subtitle 0, last
    was 2.“; BOM mit folgender Leerzeile verlor den ersten Eintrag
    („subtitle 0 skipped, unreadable timing line "1"“).
  - Ursache: `TTFileBuffer::readLine` liest Latin-1, der BOM kam als „ï»¿“
    vor der ersten Zeile an und galt als Eintragsnummer (`toInt()` = 0)
    bzw. allein als Nummer, und die echte Nummer wurde zur Zeitzeile.
  - Fix: `createHeaderList` entfernt den BOM von der ersten Zeile.
    Nebenbei: die Lücken-Warnung nannte die beiden Nummern vertauscht
    (Lücke 1→3: „Reading subtitle 1, last was 3“); jetzt „Reading subtitle
    3, last was 1“. Gate `subtitle_core` H5 (drei Prüfungen, vorher alle
    rot); `subtitle_delay` danach unverändert grün.
  - Nicht gemessen: echte Dateien mit BOM — die einzige SRT im Repo hat
    keinen, die zehn Dateien aus Audit-Lauf 14 sind nicht wieder geprüft.

- **Logo-Bereich: „Logo profile created“ ohne Profil** →
  **ERLEDIGT (2026-10-16)**, Zweig `fix/logo-roi-profile` (Lesebefund der
  vollen Kartenprüfung „Logo-Auswahl 4×4“; die Messung zeigte mehr).
  - Gemessen vor dem Fix (`test_logo_roi`, Hauptfenster offscreen,
    `tux_h264_1080p_progressive_test.ttcut`, Bereich direkt an
    `onLogoROISelected`, danach `onSearchLogo`): 4×4 und ein 50×50-Bereich
    ganz außerhalb des Bildes meldeten „Logo profile created (10 frames)“,
    die Suchknöpfe gingen an, der Suchklick startete nichts und sagte
    nichts. 200×120 und 5×5 arbeiteten richtig. Beim Aufziehen im Bild
    sendete das Widget bei 8 von 17 Fensterbreiten (800–2400 px) als
    ersten Bereich 4×4.
  - Ursache: `onLogoROISelected` meldete Erfolg nach der Zahl dekodierter
    Bilder; `addEdgeSample` verwirft still jedes Bild, solange `hasROI()`
    (Seite > 4) oder der Teil im Bild (≥ 4) nicht reicht, und dann gibt es
    kein Profil. Drei Grenzen nebeneinander: Widget ≥ 4, `hasROI` > 4,
    Zuschnitt ≥ 4. Im Fehlerzweig blieben außerdem Rahmen und Suchknöpfe
    eines früheren Bereichs stehen.
  - Fix: Erfolg ist `hasProfile()` nach `finalizeProfile`; im Fehlerzweig
    Rahmen weg und Suchknöpfe aus. Eine Grenze
    `TTLogoDetector::kMinRoiSide` (5) für Widget, `hasROI` und Zuschnitt;
    ein zu kleines Aufziehen lässt die Auswahl offen. Gate `logo_roi`
    (vier Bereiche samt Suchklick, Aufziehen bei 17 Fensterbreiten),
    vorher drei Prüfungen rot.
  - Nebenbefund, nicht geändert: die Grenze gilt in Bildpunkten. Bei einem
    310 px breiten Bild ergibt schon ein Klick ohne Bewegung 6×6 und
    startet die Profilerstellung (`QRect(p, p)` ist 1 px breit, ein
    Widget-Pixel sind dort gut 6 Bildpunkte).
  - Nicht gemessen: der MPEG-2-Weg (Bilder über das Vorschaufenster statt
    über den Analyse-Dekoder) und ein gespeichertes Projekt mit einem
    Bereich aus anderer Auflösung — die Zeile „außerhalb des Bildes“ ruft
    `onLogoROISelected` direkt, wie es `onLogoDataLoaded` tut.

- **Duplizieren von Schnitten zweier Videos beendete das Programm** →
  **ERLEDIGT (2026-10-11)**, Zweig `fix/duplicate-cut-and-glyph-path`
  (Lesebefund der vollen Kartenprüfung; der Befund lautete „kein Fangnetz“,
  die Messung zeigte mehr).
  - Gemessen vor dem Fix (`test_duplicate_cut`, `tux_mpeg2_576i_pal_test`
    mit 3000 und `…_fieldpic_test` mit 3060 Indexpositionen, auf jedem ein
    Schnitt, beide Zeilen markiert wie nach Strg-Klick, das kürzere Video
    aktuell): „Duplicate“ hängt jeden markierten Bereich an das AKTUELLE
    Video. Bereich 3039–3059 des längeren Videos: Ausnahme „Cut out 3059
    exceeds the video frame count of 3000!“ verlässt den Slot; über die
    Kontextmenü-Aktion in der Ereignisschleife ausgelöst endet der Prozess
    mit `terminate called after throwing an instance of
    'TTInvalidOperationException'` (rc 134). Bereich 200–300: kein Fehler,
    das Duplikat liegt am falschen Video.
  - Ursache: `TTAVData::copyCutEntry` nahm `mpCurrentAVItem` statt des
    Videos der Zeile; `onEntryDuplicate` fing nichts.
  - Fix: `copyCutEntry` hängt an `cutItem.avDataItem()` an;
    `onEntryDuplicate` fängt eine Ablehnung und zeigt sie an wie
    `onAppendCutEntry`. Gate `duplicate_cut` (Fälle „beyond“ und „fits“,
    beide über die Aktion): vier Zeilen, jede Kopie am Video ihrer Zeile.
  - Das Fangnetz selbst erreicht kein Fall des Gates: nach dem Fix lehnt
    auf diesem Weg nichts mehr ab.

- **Zeitsprung: Vorschaubild-Worker wurden nie gelöscht, ein noch nicht
  gestarteter nicht abgebrochen** → **ERLEDIGT (2026-10-11)**, Zweig
  `fix/quickjump-worker-lifetime` (zwei Lesebefunde der vollen
  Kartenprüfung).
  - Gemessen vor dem Fix (`test_quickjump_worker`, Dialog über den Knopf im
    Hauptfenster geöffnet, je 3 von 3 Läufen auf dem H.264- und dem
    MPEG-2-Tux): lebende Worker 2 nach dem Öffnen, je Seitenwechsel,
    Größenänderung und Intervallwechsel einer mehr, 7 nach drei Wechseln,
    nach dem Schließen weiter 7. Zwei Seitenwechsel in einem Durchlauf der
    Ereignisschleife dekodierten beide Seiten (4 Vorschaubilder statt 2).
  - Ursache: `TTThreadTask::setAutoDelete(false)`, der Dialog verband kein
    `deleteLater` und vergaß nur seinen Zeiger; `abortCurrentWorker` rief
    `onUserAbort()` nur bei `isRunning()`.
  - Fix: `startThumbnailWorker` verbindet `finished` und `aborted` des
    Workers mit dessen `deleteLater` (wie `startAnalysisTask`),
    `mCurrentWorker` ist ein `QPointer`, `abortCurrentWorker` bricht immer
    ab. Danach: 0 lebende Worker an jeder Messstelle, zwei schnelle Wechsel
    dekodieren eine Seite; die Seiten selbst werden wie vorher dekodiert
    (je 2 Bilder).
  - Gate `quickjump_worker` (Fälle H.264 und MPEG-2). `TTQuickJumpWorker`
    trägt dafür zwei Zähler (`liveCount()`, `decodedCount()`). Die
    Tux-Videos füllen nur eine Seite; das Prüfprogramm verkleinert den
    Dialog und stellt das Intervall aufs Minimum.
  - Nicht gemessen: wie viel Speicher ein liegengebliebener Worker hielt,
    und wie oft zwei Starts im echten Gebrauch in einen Durchlauf fallen
    (im Dialog selbst löst das kein Weg aus).

- **Projektname ohne Endung wurde unter zwei Namen gespeichert** →
  **ERLEDIGT (2026-10-11)**, Zweig `fix/save-suffix-and-cutpoint-guard`
  (Lesebefund der vollen Kartenprüfung).
  - Gemessen vor dem Fix (`test_save_suffix`, Qts eigener Dateidialog,
    offscreen, Name `noext`): erstes Speichern schreibt `noext`,
    `projectFileName` und Titel sagen `noext.ttcut`; zweites Speichern
    schreibt `noext.ttcut` als zweite Datei.
  - Ursache: `TTCutMainWindow::onFileSave` bildete das `QFileInfo` für
    `writeProjectFile`, bevor `.ttcut` angehängt wurde.
  - Fix: das `QFileInfo` aus dem Namen mit Endung bilden. Gate
    `save_suffix` (sechs Prüfungen, zwei vorher rot).
  - Nicht gemessen: was der KDE-Dateidialog für einen Namen ohne Endung
    zurückgibt.
  - Nachtrag am selben Tag: das Gate war in seiner ersten Fassung
    unzuverlässig (allein gestartet 5 von 12 Läufen rot, im vollen Lauf
    einmal). Das Prüfprogramm setzte den Namen per `selectFile`, und der
    eben geöffnete Dialog überschrieb ihn mit seinem Vorschlag. Jetzt
    schreibt es den Namen ins Eingabefeld des Dialogs und bestätigt erst
    einen Takt später: 30 von 30 Läufen allein, 36 von 36 parallel; am
    alten `onFileSave` weiter rot (6 von 6).

- **Schnittpunkte, die die Knöpfe ablehnen, über Marker und Tasten
  gesetzt** → **ERLEDIGT (2026-10-11)**, selber Zweig (Lesebefund der
  vollen Kartenprüfung).
  - Gemessen vor dem Fix (`test_marker_cutpoint`, Encoder-Modus aus):
    „Set cut-in“ am Marker nimmt Bild 1 (P auf dem MPEG-2-Tux, B auf dem
    H.264-Tux), obwohl der Knopf dort gesperrt ist; auf H.264 ebenso „Set
    cut-out“ auf Bild 21; der Schnitt landet in der Schnittliste. Gelesen,
    nicht gemessen: die Tasten `[` und `]` rufen dieselben Slots direkt.
  - Ursache: `isCutInPoint`/`isCutOutPoint` setzten nur den Zustand der
    beiden Knöpfe (`checkCutPosition`); `TTCutFrameNavigation::onSetCutIn`
    und `onSetCutOut` prüften ihn nicht.
  - Fix: beide Slots kehren sofort zurück, solange ihr Knopf gesperrt ist.
    Gate `marker_cutpoint` (Fälle MPEG-2 und H.264, je mit Gegenprobe: ein
    erlaubtes Bild wird gesetzt und der Schnitt angelegt). Der
    MPEG-2-Tux hat keine B-Bilder; die Cut-Out-Regel prüft nur der
    H.264-Fall.
  - Mit Encoder-Modus an (Vorgabe) ist jedes Bild ein Schnittpunkt, dort
    ändert sich nichts. Nicht Teil des Fixes: die Menüeinträge am Marker
    auszugrauen — ein Klick auf einem abgelehnten Bild tut jetzt nichts.

- **Begriffskollision „Tonstörung" vs. „Tonanomalie"** → **ERLEDIGT**
  (2026-09-11, Branch `fix/tonanomalie-wording`)
  - Die englischen Quelltexte waren schon einheitlich („Audio anomaly …");
    uneinheitlich war allein die deutsche Übersetzung, in drei Schreibweisen
    für dieselbe Funktion: „Tonstörung (AC3 5.1)" (Einstellung),
    „Tonstörungs-Suche" (eine Meldung), „Ton-Anomalie-Suche" (vier
    Meldungen) neben „Tonanomalie" (Marker, Reparaturdialog, Wiki-Seite).
    Jetzt durchgehend **„Tonanomalie"** ohne Bindestrich; `.ui` und Quellen
    unverändert, nur `.ts` + `lrelease`.
  - Nebenbefund behoben: der audiofix-Marker „Tonstörungen: X–Y (Spur N)"
    war in `data/ttavdata.cpp` ein hartcodierter deutscher String ohne
    `tr()` (gegen die i18n-Konvention). Jetzt `tr("Audio corruption: %1–%2
    (track %3)")` mit derselben deutschen Übersetzung — deutsche Oberfläche
    unverändert, englische bekommt Englisch. Kein Skript/Harness parst den
    Text (grep über `tools/`).
  - Wiki (eigenes Repo, committet, **Push erst mit dem Release**):
    `Landezonen.md` (Begriffslage-Absatz, Einstellungs-Bullet, „-Werte",
    „-Scan"), `Tonanomalie-Reparatur.md`, `Projektdatei-Format.md`.
  - Beleg: `lrelease` 817/817, Vollbau sauber; `grep 'Tonstörung[^e]'` im
    Wiki und in der `.ts` leer.

- **`setEncoderCodec()`-Early-Return liess `workingOutputContainer` und
  `Mpeg2Muxer` auseinanderlaufen** → **GEFIXT** (2026-09-11, Branch
  `fix/working-container-sync`)
  - Wurzel lag nicht im Early-Return, sondern in `TTSettings::load()`: der
    Encoder-Block setzte Preset/CRF/Profil aus den codec-spezifischen
    Defaults des geladenen `EncoderCodec`, den transienten Container aber
    aus dem Legacy-Schlüssel `Muxer/OutputContainer` (Default 1 = MKV, kein
    Setter-Aufrufer mehr). `setEncoderCodec()` synchronisiert nur bei
    Codec-WECHSEL und konservierte den inkonsistenten Zustand — betroffen
    ist jede Konfiguration, deren gespeicherter oder kompilierter Codec dem
    Stream entspricht, auch die leere (MPEG-2 → MKV statt mplex).
  - GUI-Pfad (im TODO offen): `TTCutAVCutDlg::populateMuxerProg()` liest
    denselben Working-Wert und dokumentiert genau den Vertrag „aus dem
    Per-Codec-Default" — der Dialog belegte also auf frischer Konfiguration
    MKV vor, sichtbar und korrigierbar; headless (`--auto-cut`) nicht.
  - Fix: `load()` setzt `mWorkingOutputContainer` im vorhandenen
    `switch (mEncoderCodec)` aus `mMpeg2Muxer`/`mH264Muxer`/`mH265Muxer`.
    Der Early-Return bleibt (Zustand nach `load()` stimmt jetzt),
    Projektdateien überschreiben den Working-Wert weiterhin danach, der
    Legacy-Schlüssel wird weiter gelesen und geschrieben.
  - Gate `tools/diag/test_container_sync` (ein Prozess je Fall, frische
    `XDG_CONFIG_HOME`): vorher 4 FAIL / 2 PASS, nachher 6/6. **Harness-Falle:**
    `load()` fällt bei fehlendem Schlüssel auf den aktuellen Feldwert zurück,
    zwei Fälle im selben Prozess erben also Werte voneinander — deshalb
    `QProcess` je Fall.
  - `gate_audiofix.sh` setzt weiterhin beide Schlüssel (harmlos), der
    Kommentar dort ist nachgezogen.

- **Wiedergabe-Mux blockierte den GUI-Thread** → **GEFIXT** (2026-09-11,
  Branch `feature/playback-mux-async`)
  - Der H.26x-Wiedergabe-Mux lief synchron in `TTCurrentFrame::onPlayVideo()`:
    kein Fortschritt, kein Abbruch, Fenster „reagiert nicht" für die Dauer
    des Mux (~3–6 s je Quelle). Jetzt läuft er als `TTPlaybackMuxTask`
    (`data/ttplaybackmuxtask.{h,cpp}`, `TTThreadTask` auf
    `QThreadPool::globalInstance()`) hinter einem abbrechbaren
    `QProgressDialog`; `onPlayVideo()` ist an der Mux-Stelle geteilt, der
    Rest wandert in `onPlaybackMuxFinished()` / `onPlaybackMuxAborted()`.
    Die gemeinsame Lade-Vorbereitung beider Codec-Pfade steht in
    `beginPlayerLoad()`.
  - **Warum nicht der TTAVData-Pool** (wie im TODO vorgeschlagen): `start(task,
    true)` läuft synchron auf dem Aufrufer-Thread (`runSynchron()`), bringt
    also nichts; der asynchrone Pool-Lauf löst bei jedem Exit `avDataReloaded`
    aus (Baumansichten neu), meldet in das Schnitt-Fortschrittsfenster, und
    TTCurrentFrame hat keinen Zugang zu TTAVData.
  - **Abbruchpfad-Details:** `onUserAbort()` setzt nur das Flag
    (`mIsAborted`) statt `TTThreadTask::abort()` aufzurufen — das würde für
    einen noch nicht gestarteten Task `aborted()`+`cleanUp()` sofort auf dem
    GUI-Thread ausführen und das `deleteLater` des Eigentümers gegen den
    später doch laufenden Worker rennen lassen. Streamwechsel oder
    Widget-Ende während des Mux: `detachPlaybackMux()` trennt die Slots und
    ruft `discard()`, der Task verwirft sein Ergebnis in `cleanUp()` auf dem
    Worker selbst — deshalb **ein Dateiname je Mux** (`ttcut-ng_playback_
    <pid>_<n>.mkv`); der geteilte Name `ttcut-ng_playback_temp.mkv` hätte den
    nächsten Mux mit dem noch aufräumenden alten kollidieren lassen.
  - Gate `tools/diag/test_playback_mux_async` (echtes Hauptfenster, offscreen,
    Moon-Crash 3,4 GB ES): 18 PASS — Dialog erscheint, Abbrechen räumt in
    11 ms auf (keine Datei, Play wieder aktiv), vollständiger Mux 3,1 s mit
    **156 von 156** 20-ms-Timer-Ticks auf dem GUI-Thread (vorher: 0 während
    des Mux), Fortschritt bis 100 %, Cache-Play ohne Dialog, Streamwechsel
    mitten im Mux hinterlässt keine Datei.
  - **Zwei Harness-Fallen:** `QProgressDialog::cancel()` versteckt den Dialog
    nur und sendet **kein** `canceled()` (der Mux lief unbemerkt zu Ende) —
    der Knopf muss geklickt werden. Und nach dem Klick auf Abbrechen ist der
    Dialog sofort weg, das `aborted()` des Workers kommt Millisekunden
    später; wer vorher Play prüft oder klickt, misst die Kaskade, nicht den
    Fehler. Ausserdem braucht ein Harness mit libmpv `setlocale(LC_NUMERIC,
    "C")` wie `gui/ttcutmain.cpp`.
  - Nicht per Harness geprüft: der MPEG-2-Pfad (unverändert verschobener
    Code, `beginPlayerLoad()` + `load(es, startSec, audio)`).

- **PAFF-Wiedergabe: mpv meldet `reference picture missing during reorder`**
  → **KEIN DEFEKT (2026-09-10)**, Branch `fix/paff-playback-message-closed`.
  Der letzte offene Punkt des 08x04-Komplexes (Befunde B, D, E und die
  Wurzel sind seit 2026-07-19 gefixt, siehe Smart Cut).
  - Die Meldung stammt aus `libavcodec/h264_refs.c` und entsteht, sobald der
    Decoder an einem Nicht-IDR-Bild zu dekodieren beginnt; DVB-Sender codieren
    Open-GOP mit Recovery-Point-SEI statt IDR. Moon-Crash (DF1 HD, PAFF,
    3,4 GB ES aus der NAS-Aufnahme demuxt): 4903 GOPs mit SPS + non-IDR-I,
    IDR-Startcodes in der ganzen Datei höchstens 10.
  - **Gegenprobe an der Original-TS:** `ffmpeg -ss 600` bzw. `-ss 1234.5`
    meldet dort genau diese Meldung (2–3×) plus `Missing reference picture`,
    `mmco: unref short failure` (6×) und `number of reference frames exceeds
    max` — mehr als beim Wiedergabe-MKV. Die Meldung gehört zum Stream, nicht
    zum Mux.
  - Das Wiedergabe-MKV, mit `tools/diag/repro_playback_mkv` exakt wie in
    `TTCurrentFrame::createTempMkvForPlayback()` gebaut (PAFF-Flag,
    Display-PTS, Audio): 158 531 Videopakete = Display-Map, Keyframes alle
    32 Bilder, keine Muxer-Warnung. mpv 0.41 und ffmpeg melden beim Seek an
    fünf Positionen nur 4× `mmco: unref short failure` und 1–3× `exceeds
    max`; kein Concealment, Luma der ersten 12 Bilder nach dem Seek stabil
    (54,7 → 54,4). Synthetisches Tux-PAFF (JM, mit IDR) meldet nichts.
  - Die App behandelt das bereits richtig: `TTCurrentFrame` und
    `TTCutPreview` loggen `playerError` nur und setzen den Play-Zustand
    nicht zurück (dokumentiert im Code, mpv stuft non-fatale h264-Warnungen
    als „error" ein).
  - **Annahme, nicht Beleg:** das 08x04-Material (gemischt MBAFF/PAFF), auf
    dem die Meldung 2026-07-19 gesehen wurde, existiert nicht mehr; der
    Mechanismus ist derselbe. Ebenso bleibt die Crash-Variante von Befund B
    (SIGABRT in `avcodec_send_packet`) formal unbewiesen — als Folge des
    beseitigten EOF-Drains plausibel, ohne Core-Dump und Material nicht mehr
    nachprüfbar.
  - Messfalle: `ffprobe -read_intervals '%+20'` zählte nur 1 Keyframe in
    20 s — Artefakt; die Vollzählung zeigte 4903 regelmäßig verteilte.

- **`doH264Cut`-Absturz (core.500359, 2026-08-07): Forensik-Archiv, KIO-Hypothese
  widerlegt, Eintrag herabgestuft** → **HERABGESTUFT (2026-09-07)**, Rest als
  Low-Priority-Eintrag in `TODO.md`.
  - **Der Absturz:** GUI-Abnahme auf `bb553cd6`, Öffnen → Vorschau → Cut-Dialog
    → GUI-Schnitt einer 75-min-H.264-Aufnahme (03x01, per Core-Strings belegt);
    SIGSEGV am Ende des Schnitts (Smart Cut ist fast reiner Stream-Copy, der
    Schnitt dauert rund eine Minute). Absturz-Thread:
    `QAbstractItemModelPrivate::invalidatePersistentIndexes` ←
    `QAbstractProxyModelPrivate::_q_sourceModelDestroyed` ← (Frames fehlen) ←
    `TTAVData::doH264Cut` (~ttavdata.cpp:1637 bei `bb553cd6`, -O2) ← `onDoCut`
    ← `onAudioVideoCut` ← `mouseReleaseEvent`. Der Proxy-Private-Block war
    freigegebener, wiederverwendeter Speicher (ungültiger vtable-Zeiger,
    `persistent.indexes` mit m_size 2 951 281). Der Dump enthielt nur einen
    Thread. Core und Dump sind gelöscht (2026-08-09 bzw. CLAUDE_TMP-Purge
    2026-08-16); Qt-Debugsymbole waren nicht installiert, ob Frame #1 exakt
    oder „nächstes exportiertes Symbol" war, ist nicht mehr feststellbar.
  - **Sechs Nachbauten unter ASAN, alle sauber** (2026-08-09 bis 2026-08-15,
    Originalmaterial, Originalschnittgrenzen 49719..190218, Ausgabe je
    2810,016 s): komplette GUI-Sequenz von Hand (`8b156cb4`);
    `test_filedialog_proxy` ×20; `--auto-cut`; `test_dialog_then_cut` ×2;
    `test_preview_then_cut` (`PREVIEW_FULL=1`, Vorschau-Dialog samt Clips, mpv,
    Abbau per `delete`); `test_mainwindow_then_cut` (echtes Hauptfenster,
    Projekt, Cut-Dialog, Bedienung über `pbPreview`/`pbCutAudioVideo`).
    Dazu >10 uninstrumentierte GUI-Zyklen am 2026-08-09 und ein Monat
    Nutzung bis 2026-09-07 ohne neuen Core (`coredumpctl`).
  - **Hypothese „KIO-Dialog-Abbau aufgeschoben in doH264Cut" — widerlegt
    (2026-09-07, gemessen).** Sie trug den High-Priority-Status: ein
    Dateidialog bringt unter `KDEPlasmaPlatformTheme` ein
    `KDirSortFilterProxyModel` mit (gemessen 2026-08-13), und die fehlenden
    Frames sollten dessen aufgeschobener Abbau im `processEvents()` von
    `cutAudioTracks` sein. Messung mit einem DeferredDelete-Ereignisfilter auf
    `qApp`: nach `delete` des KDE-Dialogs bleiben genau zwei
    `Breeze::EnableData` als aufgeschobene Löschung — kein KIO-Modell, kein
    Proxy, kein Job, auch nicht bei Abbau mit laufender Verzeichnisauflistung
    (30 ms nach dem Öffnen). plasma-integration 6.7.4 löscht den Dialog im
    Helper-Destruktor synchron (`delete m_dialog`, kein `deleteLater`). Die
    Modelle sterben also im `getExistingDirectory()`-Aufruf selbst, lange vor
    `onDoCut`.
  - **Was tatsächlich in Schnitt-Ereignisschleifen aufgeschoben gelöscht wird**
    (`test_mainwindow_then_cut` mit `PROBE_TRACE_DEFERRED=1`, 01x01 5,7 GB,
    Ausgabe 2651,872 s): bei jedem Pool-Ende `avDataReloaded` →
    `TTTrackTreeView::onReloadList` → `QTreeWidget::clear()` → Qt löscht die
    Zeilen-Widgets (Delay-`QSpinBox`, Sprach-`QComboBox`) per `deleteLater`
    (`QAbstractItemView::reset` → `releaseEditor`); dazu `TTH26xCutTask`,
    `TTAudioAnomalyScanTask`, `QWaylandXdgActivationTokenV1`. Kein Item- oder
    Proxy-Modell darunter; die Comboboxen sind nicht editierbar (kein
    `QCompleter`/`QCompletionModel`). Bei `bb553cd6` konnten diese Löschungen
    im verschachtelten `processEvents()` des synchronen `doH264Cut` landen —
    das erklärt die Form des Backtrace (Abbau unter `doH264Cut`), nicht den
    Use-after-free.
  - **Der Code-Stand existiert nicht mehr:** bei `bb553cd6` lief `doH264Cut`
    synchron im GUI-Thread mit sieben `processEvents()`; seit `9e1e502c`
    (2026-08-11) läuft der H.26x-Schnitt als `TTH26xCutTask` im Pool,
    `doH264Cut` hat nur noch zwei Aufrufe vor dem Start. Einen Dauerlauf oder
    echte Mausereignisse gäbe es nur gegen einen Stand, den kein Anwender mehr
    fährt.
  - **Zwei Sonden-Fallen** (je ein täuschend ähnlicher Fehl-Absturz): ein
    Wächter-Zeitgeber mit rohem Zeiger auf einen gelöschten Dialog feuerte im
    `processEvents()` (→ `QPointer`, Zeitgeber nach `exec()` stoppen);
    `accept()` auf einer Plasma-nativen `QMessageBox` stürzt zuverlässig ab
    (`~QDialog` → `setNativeDialogVisible` → `QWidget::hide`), ein Knopfklick
    nicht (`PROBE_DISMISS=accept` → SEGV, `=click` → sauber; kein
    Anwendungscode ruft `accept()` auf Meldungen).
  - **Nebenbefund, KIO, kein TTCut-Fehler:** ein Dateidialog auf `/usr/share`,
    30 ms nach dem Öffnen per `delete` abgebaut, hängt endlos in
    `KIO::FileSystemFreeSpaceJob::~FileSystemFreeSpaceJob` → `QThread::wait`
    auf einen KIO-Worker-Thread in `QAbstractSocket::waitForReadyRead` (gdb,
    alle Threads). Das ist der „Hänger" der Sonde vom 2026-08-13, damals dem
    modalen `exec()` zugeschrieben.
  - **Messfallen:** `tools/diag/` ist Ausgabeziel beider Builds — ein
    `cmake --build build-asan --target X` überschreibt das normale `X`;
    `TTThreadTaskPool::exit` ist nicht das Ende des Schnitts (ein Harnisch,
    der darauf wartet, meldet Zahlen über einen Schnitt, der noch läuft —
    Ausgabe per `ffprobe` gegenprüfen); `printf`-Puffer geht beim Abwürgen
    verloren (`setvbuf(stdout, nullptr, _IONBF, 0)`); der Logpuffer wird beim
    Absturz nicht geschrieben, das Log endet nicht am Absturzzeitpunkt; erst
    klicken, wenn das Hauptfenster wieder freigegeben ist (ein Klick 2 s nach
    `openProjectFile()` ließ den GUI-Thread über zehn Minuten rechnen).

- **TTMpv-Wrapper: zwei Folge-Verbesserungen aus den Player-Reviews** →
  **GELÖST**. Verschoben aus `TODO.md` beim v0.82.2-Abgleich; die beiden
  übrigen Punkte des Eintrags (Stop-Rest-Versatz ~5 Frames, erster PLAY ~5 s)
  bleiben dort offen.
  - **`TTMpvWrapper::stop()` „best-effort", gestoppter Frame ~1 Frame
    ungenau** → überholt/erledigt (2026-07-25): die vorgeschlagene synchrone
    Lesung ist längst implementiert. `TTMpvLibBackend::shutdown()` macht ein
    synchrones `pause` + synchrone `time-pos`-Lesung und propagiert sie nach
    `mPlaybackPosition`; `onPlaybackFinished()` nimmt als Stop-Frame
    `lastRenderedTimePos()`. Die verbleibende Ungenauigkeit ist allein der
    ~5-Frame-Pipeline-Versatz, kein Sync-Problem.
  - **`createTempMkvForPlayback` ohne Absicherung gegen `frameRate==0` und
    ohne Destruktor-Cleanup** → erledigt (2026-07-25, `25c966eb`):
    `frameRate <= 0` bricht mit Warn-Log ab und liefert einen leeren Pfad
    (der Aufrufer behandelt das als „Wiedergabe nicht möglich");
    `~TTCurrentFrame()` ruft `cleanupTempPlaybackFile()`. Der Temp-Dateiname
    ist seit v0.71.0 eindeutig (`ttcut-ng_playback_temp.mkv`).

- **„Wiedergabe-MKV dauert 6 Minuten, Fenster reagiert nicht" — Muxer war
  unschuldig, Ursache Konsole-cgroup-Limit** → **AUFGEKLÄRT (2026-08-17)**
  - Messkette: In-App-Mux 22 MB/s; `bench_playback_mux` standalone 55 MB/s
    von btrfs, aber 545 MB/s von tmpfs und linear bis 5,2 GB; `dd` liest
    dieselbe Datei mit 4,8 GB/s; Prozess dauernd State R, 485 µs pro
    32-KB-read, physische Reads 2,5× der logischen (Cache-Thrash).
  - Ursache: Konsole 26.04 Speicher-Monitoring (`konsolerc
    [MemorySettings] MemoryLimitValue=1000`) schreibt `memory.high=1 GB`
    direkt in die cgroup jedes Terminal-Tabs (auch Dolphins eingebettetes
    Terminal; `systemctl --user show` zeigt trotzdem `infinity`). Jeder
    daraus gestartete Prozess erbt das Korsett; das 8-GB-tmpfs-Schreiben
    des Wiedergabe-MKV erzwang Dauer-Reclaim.
  - Gegenbeweis: identischer Lauf unter `systemd-run --user --scope
    -p MemoryHigh=infinity` → 53 s → **2,1 s (1478 MB/s), Faktor 25**.
    Erklärt auch „finaler Schnitt ist schneller": der schreibt auf btrfs
    (Dirty Pages fließen ab), die Wiedergabe in tmpfs (shmem bleibt in der
    cgroup). Werkzeug: `tools/diag/bench_playback_mux` (`ed8f8db8`);
    Messfallen-Memory `reference_konsole_memory_high_cgroup`.
  - Verbleibender struktureller Rest (GUI-Thread-Blockade ~6 s) → TODO.md
    „Wiedergabe-Mux blockiert den GUI-Thread".
  - Nebenbefund derselben Sitzung: Roh-ES-Wiedergabe in mpv ist kein
    Ersatz für das Temp-MKV — libav meldet raw H.264 als timestamp-los
    (Seek „generally broken", gemessen: `--start` scheitert selbst bei
    60 s; Framerate ohne `--demuxer-lavf-o=framerate=50` um Faktor 2
    falsch); Timestamp-Sidecar-Dateien liest kein Player (mkvmerge
    `--timestamps` ist eine Muxer-Eingabe, MP4-`dref` hätte nur eine
    Lese-Hälfte in libav).

- **Untertitel-Delay editierbar + Delay-Vorzeichen auf mkvmerge-Konvention
  gedreht** → **DONE (2026-08-16, Branch `feature/subtitle-delay`)**
  - Die tote „Delay"-Spalte der Untertitelliste (hart `"0"` mit FIXME seit
    ihrer Einführung) ist jetzt eine QSpinBox (±9999 ms) nach dem
    Audio-Muster (v0.66.0). Wirkorte: Overlay-Lookup
    (`getSubtitleTextAtCurrentFrame`, Videozeit − Delay), mpv-Wiedergabe
    (`--sub-delay`, nur Current-Frame-Widget — die Schnittvorschau spielt
    die bereits geschnittene SRT, dort wäre ein `--sub-delay` eine
    Doppelanwendung), Schnitt (`cutSubtitleTracks`: Quellfenster −Delay,
    Ausgabe-Anker `offsett` backt den Versatz ein), Persistenz
    (`<Delay>` in der Subtitle-Sektion + `setPendingSubtitleDelay`).
  - **Vorzeichen-Recherche:** Die Audio-Delay-Richtung (v0.66.0) war
    nirgends entschieden oder dokumentiert (Spec `6c795bff`, Plan, Commit
    `497a103a`, Wiki — alle ohne Richtungsaussage); der in der Spec
    vorgesehene Matroska-Container-Delay wurde nie gebaut. Die
    Ist-Richtung war ein Implementierungsartefakt von `planAudioCut` und
    invers zu mkvmerge/mpv. User-Entscheid 2026-08-16: beide Spalten auf
    mkvmerge-Konvention (positiv = Spur später); Bruch für gespeicherte
    `.ttcut` mit Delay ≠ 0 akzeptiert (CHANGELOG-Hinweis).
  - **Beleg:** Harness `tools/diag/test_subtitle_delay` (im `diag`-Target),
    ALL PASS: SRT-Eintrag Quelle 10.0–11.0 s, Fenster 9.5–12.5 s →
    Ausgabe 500..1500 ms (Delay 0), 1000..2000 ms (+500, später ✓),
    0..1000 ms geklemmt (−500); `planAudioCut`-Fensterstart 10.016 s
    (Delay 0), 9.504 s (+500, früher holen = später spielen ✓),
    10.496 s (−500). Toleranz ±1 AC3-Frame (32 ms), Tux-AC3.
  - Randwissen: negatives `startMs` im Untertitel-Fenster ist zulässig
    (`searchTimeIndex` läuft linear ab Eintrag 0, kein Header vor 0);
    `audio_N_trimmed_ms`/`first_pts` aus der `.info` haben null Konsumenten
    und hängen nicht am Delay; `av_offset_ms` läuft getrennt über
    `setAudioSyncOffset` und wird bewusst nicht verrechnet
    (`ttmkvmergeprovider.cpp:549`).
  - GUI-Abnahme durch den User bestanden (2026-08-16, eigenes Video).

- **Nie gestartete Landezonen-Analysen erklären sich jetzt** → **GELÖST
  (2026-08-15, Commit `3b24be6a` im MPEG-2-Vorschau-Zweig; TODO-Eintrag von
  der Schlussprüfung 2026-08-11 war danach veraltet und wurde erst beim
  Abgleich am selben Abend zurückgezogen)**
  - `onAnalyzeStreamPoints()` legt für jede aktivierte, aber auf diesem
    Material nicht baubare Analyse eine Notiz an (Sequenzkopf-Analyse ohne
    Header-Liste = jedes H.26x-Material; Pillarbox ohne Indexliste; Audio
    ohne Tonspur). Läuft mindestens ein Worker, erscheinen die Notizen nach
    dem ersten `Start` im Detailbereich (nach dem Dialog-Reset, der sie
    sonst löschte — GUI-Abnahme-Nachkorrektur) und im Log; läuft keiner,
    listet ein eigener Dialog die Gründe, statt fälschlich „No detection
    methods enabled" zu behaupten.
  - Der einst unerreichbare Worker-Text „kein MPEG-2-Strom – übersprungen"
    ist durch die Notiz an der Aufrufstelle ersetzt; der Kommentar dort
    dokumentiert die doppelte Unerreichbarkeit.

- **Fortschrittszeilen fluteten den Detailbereich** → **GELÖST (2026-08-15;
  User-Befund vom 2026-08-12, bewusst zurückgestellt gewesen)**
  - War: der Bildformat-Scan meldete alle 20 Proben `Aspect format: %1 of %2
    samples` — der Zähler im Text hebelte die Wiederholungs-Unterdrückung von
    `TTProgressBar` aus (`msg != mLastStepMsg`), bei 5452 Stichproben 272
    Detailzeilen je Lauf. Die anderen beiden Analysen melden seit jeher
    konstante Texte und waren unschuldig — der TODO-Eintrag sprach von „drei
    Tasks", betroffen war eine Stelle in einer Datei.
  - Fix (`data/ttsearchtask_aspectscan.cpp`): Text konstant „Checking aspect
    format...", Zählerstand nur noch im Zahlwert (war dort schon immer —
    Balken und Prozentanzeige unverändert). Preis wie dokumentiert: die
    Aktionszeile über dem Balken zeigt keinen Zählerstand mehr. Übersetzung
    ergänzt (761/761).
  - Beleg: `test_aspectscan` — alle Step-Meldungen gleicher Text, Zähler im
    Wert (64/80/112/120), Abschluss-Statistikzeile unverändert; im Dialog
    entsteht daraus genau eine Zeile.

- **Teilfehlschläge beim Spurenschnitt meldeten sich als Erfolg** →
  **GELÖST (2026-08-15)**
  - War: `cutAudioTracks()` überspringt gescheiterte Spuren still (Index
    außer Bereich, fehlender Stream, leerer Plan) und `cutAudioStream()` kann
    `ok=false` liefern — nur der Audio-only-Pfad verglich seit `c7436a07` die
    Spurenzahl. MPEG-2-Schnitt und `TTH26xCutTask` muxten ein MKV **ohne die
    Spur**, meldeten Erfolg und schrieben einen Kalibrierfaktor auf falscher
    Arbeitsbasis.
  - **Laufzeit-Repro zuerst** (Regel [[feedback_repro_before_code]] — der
    TODO-Eintrag war eine Code-Lesung): neuer Harnisch
    `tools/diag/test_partial_track` erzeugt einen echten Teilfehlschlag —
    zweite Tonspur als Kopie, Datei nach dem Kopflisten-Aufbau gelöscht,
    `cutAudioStream` scheitert echt. Rot auf beiden Pfaden gemessen:
    `lastCutError=''`, „mux stage seen" trotz fehlender Spur.
  - Fix, Entscheid des Users: **Fehlschlag, Stopp vor dem Mux** (wie der
    mplex-Präzedenzfall). H26x: Zählung `cutAudioFiles.size()` gegen
    `audioCount()`, bei Abweichung `fail(...)` + `return` vor dem Mux —
    die bestehende `mError`-Kette meldet `Failed`. MPEG-2: `ok`-Zählung in
    der Rückruf-Lambda, Prüfung **nach** dem Sync-Abort-Zweig (Abbruch
    behält Vorrang) und **vor** dem Pool-Start — weder Videoschnitt noch Mux
    laufen an. Beide Pfade: Meldung „Only %1 of %2 audio track(s) could be
    cut", fertige ES-Dateien bleiben liegen (echter Fehler räumt nicht auf),
    kein Kalibrierfaktor (nur regulärer `Exit` schreibt einen). Übersetzung
    ergänzt (761/761).
  - Belege: Harnisch grün auf H.264 und MPEG-2 (Kontrolllauf mit 2/2 Spuren
    unverändert erfolgreich, Mux-Stage gesehen; Teilfehlschlag: Fehlertext
    „1 of 2", Mux-Stage nie erreicht, `_cut.264` + `_audio1.ac3` liegen).
    Regression grün: `test_cut_outcome`, `test_h26xcut_abort` (audio),
    `test_audioonlycut_abort` (none/audio), `test_cutsequence_abort`.
  - Nicht im Umfang: `cutSubtitleTracks()` (meldet weiter nur über die
    Dateiliste) und die Rest-Randnotiz, dass Empfänger außerhalb des
    Pool-Wegs (Suchen) einen echten Fehler als Abbruch sehen.

- **Schieber: Entprellung + Keyframe-Vorschau beim Ziehen** → **GELÖST
  (2026-08-15, GUI-Abnahme durch den User auf UHD und H.264)**
  - War (auch nach dem EAGAIN-Fix): `onVideoSliderChanged()` dekodierte
    **jede** Rastung eines Zugs synchron im GUI-Faden — 50 Ereignisse ×
    2,6 s auf UHD hieß Minuten Blockade; auf H.264 1080p immerhin 50 × 68 ms
    ≈ 3,4 s. Dazu pumpte `onSliderMoved` → `processEvents()` mitten im
    Dekodieren weitere Schieber-Ereignisse in die Warteschlange.
  - Zur Frage „reichen N Bilder vor dem Ziel?": frei wählbar ist N nicht —
    P/B-Bilder verweisen auf den Keyframe ihrer GOP, dekodiert wird zwingend
    ab Keyframe, und das tat der Code schon. Teuer waren die Zwischenpositionen
    und die DPB-Vorfüll-GOP (Sprung zum Keyframe **vor** dem Ziel-Keyframe).
  - Fix, drei Bausteine:
    1. **Entprellung** (`TTCutMainWindow`, 50-ms-Einzelschuss): `valueChanged`
       merkt nur die neueste Position; veraltete Zwischenpositionen werden nie
       dekodiert. `sliderReleased` feuert sofort.
    2. **Keyframe-Vorschau beim Ziehen** (`TTFFmpegWrapper::
       decodeNearestKeyframe` → `TTMPEG2Window2::showKeyframeFastAt` →
       `TTCurrentFrame::onGotoFramePreview`): solange der Knopf gedrückt ist,
       wird das Keyframe am/vor dem Ziel **ohne** Vorfüllung dekodiert — das
       No-Prefill-Muster des Suchmodus, für I-Bilder dokumentiert sicher.
       Beim Loslassen kommt das exakte Bild auf dem bisherigen Weg (volle
       Vorfüllung, WYSIWYG für Schnitte). MPEG-2 nimmt beim Ziehen bewusst
       den normalen Weg (libmpeg2 ist pro Bild billig).
    3. `processEvents()` im Navigator entfernt (Wiedereintritt).
  - Messwerte (`tools/diag/test_slider_decode_cost`, Median je Ereignis,
    exakt → Vorschau): UHD-SES 2,6 s → **99 ms**; HEVC-4K-CRA 628 → 51 ms;
    H.264 1080p 68 → 8 ms; MBAFF 30 → 5 ms; PAFF 28 → 4 ms. Gates
    `test_stilldisplay` und `test_wrapper_map` (Tux-MBAFF) unverändert grün.
  - Die dokumentierte Immer-Seek/DPB-Entscheidung für das **endgültige** Bild
    ist unangetastet; die Vorschau ist ein zusätzlicher, ehrlich beschrifteter
    Pfad (Positionsanzeige zeigt das wirklich angezeigte Keyframe).

- **UHD-Schieber-Hänger: EAGAIN-Paketverlust in `skipCurrentFrame()`** →
  **GELÖST (2026-08-15)**
  - Symptom (GUI-Abnahme 2026-08-15): eine Schieber-Bewegung auf UHD-HEVC,
    Programm minutenlang nicht bedienbar; gemessen 335 s CPU im GUI-Faden bei
    5 min Laufzeit, alle anderen Fäden bei null.
  - **Widerlegte Erklärungen, jede gemessen** (Sonde
    `tools/diag/test_slider_decode_cost`): (1) „viele billige Ereignisse
    stapeln sich" — ein einzelnes Ereignis lief in den Timeout; (2) „Index
    ohne Keyframes/Offsets → Seek auf Byte 0" — Index hat 155 Keyframes,
    18478/18478 gültige Offsets; (3) „4K-Dekodieren ist eben langsam" —
    ffmpeg dekodiert dieselbe Datei mit ~60 fps, sogar einfädig.
  - **Ursache, per Tag-Logging gezeigt**: `avcodec_send_packet` liefert
    EAGAIN (Ausgabe-Warteschlange voll — bei B-Hierarchie staut der Dekoder
    mehr, als der Ein-Paket-ein-Frame-Takt abholt). Der Code tat
    `if (ret < 0) continue;` — Paket **verworfen**, Decode-Tag verbraucht.
    Die Warteschlange blieb voll, also traf jedes weitere Paket bis zum
    Dateiende dasselbe EAGAIN: Log zeigt „packet with tag 4562 … DROPPED"
    lückenlos bis EOF. Das Ziel-Tag des Skip-Loops erschien nie, `decodeFrame()`
    wiederholte komplett und fiel dann **rekursiv** auf `frameIndex-1` zurück —
    Minuten bis Stunden für einen Aufruf.
  - Fix (`extern/ttffmpegwrapper.cpp`): korrekte libav-Pumpe. Erst
    `avcodec_receive_frame` versuchen (bereitliegende Ausgabe ist das
    Ergebnis dieses Aufrufs); bei Send-EAGAIN das Paket als
    `mPendingPacket` halten und im nächsten Durchgang zuerst senden.
    Schwebendes Paket wird bei Seek (fremdes Tag-Umfeld) und `closeFile()`
    verworfen. Diagnose-Logging hinter `logFFmpegDecoder` bleibt drin.
  - Belege: UHD-Einzelbild **2589 ms statt Timeout** (>240 s, real
    Kaskade ohne Ende), volle Messung Median 2,6 s je Ereignis, Bild
    geliefert. Regression unverändert grün: Tux H.264 progressiv 70 ms,
    MBAFF 30 ms, HEVC-4K-CRA 630 ms (Werte wie vor dem Fix),
    `test_wrapper_map` (mit Tux-MBAFF; der Default-Pfad des Harnisch zeigt
    auf eine gelöschte Datei — Fehlschlag besteht auch ohne den Fix),
    `test_stilldisplay`, `test_h264_leading`, `test_h26xcut_abort`,
    `test_preview_then_cut`-Kette.
  - Rest des UHD-Punkts (synchrones Dekodieren im GUI-Faden, SIGABRT)
    bleibt in `TODO.md`.

- **Ein Abbruch nach dem Abschluss meldete die fertige Aufgabe als
  abgebrochen** → **GELÖST (2026-08-15)**
  - War: `TTThreadTask::abort()` entschied allein an `!mIsRunning &&
    !mIsAborted`. Dieser eine Zweig bediente zwei Zustände, die er nicht
    unterscheiden konnte. **Nie gestartet** (Aufgabe hängt in der
    Pool-Warteschlange) braucht `aborted()`, und `TTCutMainWindow` verlässt
    sich darauf. **Schon fertig** sieht von dort identisch aus: `run()` hat
    `mIsRunning = false` gesetzt, `cleanUp()` gerufen und `finished(this)`
    abgesetzt, das als Ereignis in der Warteschlange des Oberflächen-Fadens
    liegt. Ein Abbruch in diesem Fenster legte ein `aborted()` obendrauf und
    ließ `cleanUp()` ein zweites Mal laufen, diesmal im anderen Faden.
  - **Gemessen**, nicht gelesen: neue Sonde
    `tools/diag/test_abort_after_finish` öffnet das Fenster gezielt statt
    darum zu würfeln — der Hauptfaden wartet **ohne** `processEvents()` auf
    das „operation ist zurück"-Flag der Aufgabe, dann erst kommt der Abbruch.
    Vorher `finished=1 aborted=1 cleanUp=2`, nachher `finished=1 aborted=0
    cleanUp=1`. Der Pool protokollierte vorher „Last thread task aborted" und
    meldete den Lauf als abgebrochen, obwohl er durchgelaufen war.
  - Fix: Abschluss-Merker (`std::atomic<bool> mIsFinished`), gesetzt in
    `run()` unmittelbar **vor** `emit finished`; `abort()` kehrt dann sofort
    zurück und schreibt eine Warnzeile ins Log statt still zu verpuffen
    (`AfterFinish: abort request arrived after the task had finished -
    ignored`) — damit der nächste Bericht „ich hab abgebrochen, es lief
    trotzdem durch" aus dem Log beantwortbar ist.
  - **Die Falle, die den naheliegenden Fix falsch macht:** Aufgaben werden
    wiederverwendet. `TTCutVideoTask` startet **eine** `TTCutTask`-Instanz für
    jeden Schnittlisteneintrag neu (`data/ttcutvideotask.cpp:170`). Ein
    stehenbleibender Merker hätte ab dem zweiten Eintrag jeden Abbruch
    verschluckt — genau der Defekt, den `1f372cca` behoben hat. Der Merker
    wird deshalb bei jedem Eintritt in `run()` zurückgesetzt; Fall 3 der Sonde
    prüft das. **Negativkontrolle gemessen**: ohne das Rücksetzen bleibt
    Fall 3 auf `aborted=0`, das Kriterium kann also fehlschlagen.
  - Regression, weil die Änderung die Basisklasse **jeder** Aufgabe betrifft,
    alle bestanden: `test_pool_abort`, `test_stale_abort`,
    `test_progressbar_reshow`, `test_cut_outcome`, `test_cutsequence_abort`,
    `test_h26xcut_abort` (none/video/audio/mux), `test_mpeg2cut_abort`
    (none/video/mux), `test_audioonlycut_abort` (none/audio). Nicht gelaufen:
    der GUI-Dauerlauf `soak-abort.sh` (braucht XWayland und den Bildschirm,
    und er zielt ohnehin auf den offenen `doH264Cut`-Absturz).

- **Gleichbild-Suche baute den Bildindex ein zweites Mal** → **GELÖST
  (2026-08-15)**; der TODO-Punkt, aus dem das kam („`TTSearchTask` trägt nichts
  zum Fortschritt bei"), **beruhte auf einer falschen Zählung**
  - Behauptet war: `TTFrameSearchTask` melde „1× Start und 3× Step für eine
    ganze Suche", der Balken bewege sich deshalb kaum. Beides falsch. Die
    Zählung stammte aus einer Stichprobe, der Satz über den Balken war eine
    **Ableitung daraus, keine Beobachtung** — in der Oberfläche hat das nie
    jemand gesehen. Neue Sonde `tools/diag/test_framesearch_progress` (führt
    einen echten `TTFrameSearchTask` synchron aus und stempelt jede
    Statusmeldung): die Vergleichsschleife meldet **einen `Step` pro Bild**,
    auf echtem Material 2251 Stück, größte Lücke im Millisekundenbereich.
  - Was die Messung stattdessen fand: zwischen `Start` und dem ersten
    verglichenen Bild lagen auf einer 224 930-Bilder-Aufnahme **5553 ms ohne
    jede Meldung** — 48 % der Laufzeit. Ursache war doppelte Arbeit, nicht
    fehlende Meldung: `initFrameSearch()` übernahm für den **Referenz**-Strom
    einen vorhandenen Bildindex (`TTH26xVideoStream::provideFrameIndexTo()`),
    der **Such**-Strom rief 110 Zeilen weiter unten bedingungslos
    `buildFrameIndex()` — ein voller zweiter Dateiscan desselben Materials,
    dessen Index die Anwendung beim Öffnen schon gebaut hatte (dort 5506 ms,
    von der Sonde getrennt ausgewiesen).
  - Fix: derselbe Übernahmeversuch auch für den Suchstrom, mit Rückfall auf
    den Scan, wenn der Strom noch keinen Index hat (anderes Element, nie
    geöffnet). Eine Datei, `data/ttframesearchtask.cpp`.
  - Belege vorher → nachher, `found index` als Gegenprobe unverändert:

    | Material | Vorbereitung | Laufzeit | `found index` | Steps |
    |---|---|---|---|---|
    | echt, 224 930 Bilder | 5553 → **199 ms** | 11 464 → 5864 ms | 180 = 180 | 2251 |
    | Tux H.264 1080p | 78 → 71 ms | 2997 → 3054 ms | 600 = 600 | 1451 |
    | Tux HEVC 4K | 608 → 495 ms | 22 987 → 22 435 ms | 600 = 600 | 1450 |
    | Tux MPEG-2 576i | 3 → 3 ms | 886 → 876 ms | 300 = 300 | 701 |

    MPEG-2 ist nicht betroffen: dort läuft kein `TTFFmpegWrapper`, der
    `TTMpeg2Decoder` nutzt die Listen des Stroms. Der HEVC-Rest von 495 ms ist
    die Dekodierung des 4K-Referenzbildes, nicht der Index.
  - **Nicht angefasst und kein Fehler:** die Schwarzbild-/Szenen-/Logo-Suche
    (`TTSearchTask`) meldet bewusst nicht an den Dialog. Sie sendet ihr eigenes
    `progress(int)` alle ~20 Bilder in die Statuszeile und hat ihren
    Abbrechen-Knopf im Navigationsbereich; ein Dialog erscheint dort gar nicht,
    weil `TTProgressBar` erst bei `Start` oder `Step` sichtbar wird. Der alte
    TODO-Text warf beide Suchen zusammen.

- **Der „Puls" des Fortschrittsbalkens bewegte sich nicht** → **GELÖST
  (2026-08-15)**
  - War: Nach 5 s ohne `Step` schaltet `TTProgressBar` auf `setRange(0, 0)`
    (unbestimmter Modus). Der Balken zeigte statische helle/dunkle Streifen,
    während die Debug-Uhr im Detailbereich weiterlief — der 1-s-Herzschlag
    arbeitete also, nur die Style-Animation fehlte.
  - Ursache: `gui/ttcutmain.cpp` setzte ein anwendungsweites Stylesheet
    (`QGroupBox::title { subcontrol-position: top center; }`). **Jedes**
    Stylesheet auf der `QApplication` legt `QStyleSheetStyle` über den
    Plattform-Style — für alle Widgets, nicht nur für `QGroupBox`. Unter den
    KDE-Styles hört der unbestimmte `QProgressBar` damit auf zu animieren.
  - **Gemessen** mit `tools/diag/test_pulse_stylesheet` (zählt `QEvent::Paint`
    am Balken selbst, statt jemanden hinschauen zu lassen; 3–5 s je Lauf,
    Wayland):

    | Style | ohne Sheet | mit Sheet | mit Proxy | Produktionsklasse |
    |---|---|---|---|---|
    | Breeze | 63,5 | **1,0 statisch** | 63,7 | 63,7 |
    | Oxygen | 63,8 | **1,0 statisch** | 63,8 | 63,5 |
    | Fusion | 60,4 | 60,7 | 60,8 | 60,7 |
    | Windows | 31,2 | 31,2 | 31,2 | 31,2 |

    Der Fehler war also KDE-spezifisch: Fusion und Windows animieren auch mit
    Stylesheet. Umgekehrt braucht **nur** Fusion die Zentrierung überhaupt —
    Breeze zentriert Gruppentitel von sich aus (Bildbelege je Style über
    `PULSE_GRAB`). Das Stylesheet zahlte den Preis dort, wo es nichts nützte.
  - Fix: `gui/ttcentredtitlestyle.{h,cpp}` — ein `QProxyStyle`, der das
    `textAlignment` der `QStyleOptionGroupBox` in `drawComplexControl` **und**
    `subControlRect` auf `AlignHCenter` setzt (ohne das Rechteck wäre der Text
    mittig gezeichnet, aber linksbündig beschnitten). `install()` erzeugt die
    Basis mit `QStyleFactory::create(objectName)` neu, weil `setStyle()` den
    bisherigen Style löscht und der Proxy ihn sonst als Wildzeiger hielte.
    Liefert die Factory für den Namen nichts — denkbar bei einem
    Fremdanbieter-Style —, wird **kein** Proxy gesetzt: ein `QProxyStyle` auf
    `nullptr` fiele still auf den Standard-Style zurück und tauschte damit das
    Aussehen des Nutzers aus. Lieber ein linksbündiger Titel. Der Zweig ist
    mit `PULSE_FAKE_STYLENAME` gemessen (Style bleibt `breeze`, 63,5 Paints/s).
  - **Vier widerlegte Erklärungen** (nicht wieder aufwärmen): deaktivierter
    Dialog, wiederholtes `Init`, `value=-1` nach `reset()` — alle drei mit
    `tools/diag/test_pulse_animation` widerlegt — und AddressSanitizer, der
    als letzter verbliebener Unterschied galt: der Fehler tritt im normalen
    Build genauso auf, sichtbar sobald man die 5-s-Schwelle vorübergehend auf
    1 s senkt.

- **Ein fehlgeschlagener Schnitt meldete sich als gelungener** → **GELÖST
  (2026-08-12, branch `feature/cut-outcome-reporting`, 11 Commits)**
  - War: Sechs Abschlussstellen in `TTAVData` schlossen eine Schnittoperation
    ab, und jede regelte für sich, in welcher Reihenfolge sie Fehlerfeld,
    Meldung und `cutFinished()` behandelt — teils gar nicht. Der H.26x-Pfad
    setzte `mLastCutError` **nach** dem `Exit`; `TTCutMainWindow::onStatusReport`
    liest es genau dort, um zu entscheiden, ob der Lauf regulär endete, und
    `TTProgressEstimator` schreibt für einen regulären Lauf einen
    Kalibrierfaktor. Ein misslungener Schnitt verzog also die Restzeit-
    schätzung aller folgenden Läufe.
  - **Gemessen statt abgeleitet:** Ein schreibgeschütztes Zielverzeichnis
    erzeugt einen echten Fehlschlag (`Cannot create output file`,
    `extern/ttessmartcut.cpp:589`). Der Lauf endete mit `Exit` und dem Text
    „Cutting failed", während `mLastCutError` erst drei Zeilen später
    zugewiesen wurde.
  - Fix: `TTAVData::finishCutOperation(CutOutcome, message, errorText)` legt
    Reihenfolge und Feldbelegung an **einer** Stelle fest — Ergebnis vor
    Meldung. Alle sechs Abschlussstellen rufen nur noch sie.
    `mCutOperationActive` bleibt bewusst beim Aufrufer, weil die
    Klammer-Logik daran hängt (`docs/code-map/progress-reporting.md`).
  - Dabei geschlossen, was vorher **nie** ein Fehlerfeld setzte: der
    Audio-only-Pfad (die Aufgabe wies ihr Feld an keiner Stelle zu — belegt
    mit `grep -c mError` = 0, ihr eigener Header sagte es), der mplex-Zweig
    und — nach einer Messung, die das Gegenteil zeigte — der **Startfehler**
    des Multiplexers: Bei fehlendem `mplex` schlägt `QProcess::start` fehl,
    Qt sendet **kein** `finished()`, die Exit-Code-Auswertung wird nie
    erreicht. Da mplex optional ist, war das der häufigste Fehlerfall
    überhaupt. Auch Teilfehlschläge sind jetzt sichtbar („Only 1 of 2 audio
    track(s) could be cut", echt ausgelöst).
  - **Prüfmittel:** `tools/diag/test_cut_outcome` (neu) greift `lastCutError()`
    **im** `Exit`-Moment ab, nicht danach. Er war vor der Behebung rot und
    danach grün — der Umschlag ist der Beleg. Zwei weitere Zusicherungen kamen
    dazu, nachdem sich zeigte, dass „Feld ist gefüllt" zu schwach war: Es muss
    sich vom kurzen Klammertext unterscheiden **und** den ausführlichen Grund
    tragen. Gegengewicht waren die vier bestehenden Abbruch-Harnesse, die
    unverändert grün blieben — inklusive der `mux`-Phase, die die neue
    Abbruch-Absicherung unter echter Zeitlage prüft.
  - **Lehre, die diese Arbeit teuer gemacht hat:** Vier Detailannahmen des
    Plans waren falsch, alle vier aus dem TODO-Text übernommen statt am Code
    geprüft — die zwei H.26x-Texte waren vertauscht (`tth26xcuttask.h:64-68`
    dokumentiert das Gegenteil), `TTAudioOnlyCutTask::lastError()` war immer
    leer, der Elementary-Zweig hat gar keine Fehlerquelle, und der
    vorgeschlagene „Rückgabewert von `mplexPart()`" existiert nicht
    (`void mplexPart(int)`). Gefunden hat sie jedes Mal die zweistufige
    Prüfung, indem sie die im Quelltext dokumentierten Verträge las statt der
    Behauptung im Auftrag. Der TODO-Eintrag zeigte auf die richtige Ecke —
    aber auf keine einzige richtige Zeile.
  - **Offen geblieben (Teil B):** Ein echter Fehler meldet sich weiterhin als
    Abbruch, weil `TTThreadTask::run()` aus beiden `catch`-Zweigen dasselbe
    Signal sendet. Wurzel und Behebungsweg stehen in `TODO.md`.

- **Vorschau und MPEG-2-Schnitt gaben nicht frei, was sie anlegten** →
  **GELÖST (2026-08-12)**
  - War: `TTCutPreviewTask::operation()` löschte den geteilten Smart-Cut-Motor
    an **drei** Stellen (Init-Fehler, `catch`, Funktionsende) — und ein
    vierter Ausgang hatte keine: der Abbruchwurf am Kopf der Clip-Schleife
    (`:202`) liegt außerhalb des `try` und springt an allen dreien vorbei.
    Wer *zwischen* zwei Vorschau-Clips abbrach, verlor den Motor samt aller
    darin gehaltenen dekodierten Bilder (im TODO-Eintrag vom 2026-08-10 mit
    ~535 MB gemessen). Dazu vier Objekte, die niemandem gehörten:
    der `TTCutVideoTask` der Vorschau, deren Vorschau-Schnittliste, die
    innere `TTCutTask` und — auf dem Abbruchpfad — der Dateipuffer des
    MPEG-2-Schnitts samt offenem Deskriptor.
  - Fix: Der Motor hängt an einem `qScopeGuard`, der die heikle Reihenfolge
    (Verfolgungszeiger unter `mSmartCutMutex` nullen, **dann** löschen) an
    einer statt an drei Stellen trägt und auf jedem Ausgang greift.
    `TTCutPreviewTask` und `TTCutVideoTask` haben Destruktoren bekommen.
    Nebenbei zwei uninitialisierte Zeiger in `TTCutVideoTask` beseitigt
    (`mpTgtStream`, `mpCutParams`) — ohne die hätte der neue Destruktor auf
    Müll gezeigt; sie waren vorher harmlos, weil sie niemand las.
  - **Beleg (ASAN, `tools/diag/test_previewcut_abort`, Fall `audio`, Tux
    1080p progressive):** die vier Fundstellen `ttcutpreviewtask.cpp:60`,
    `ttcutvideotask.cpp:37` und `createPreviewCutList` im Leak-Bericht
    vorher → **null** nachher. Die **Gesamtsumme taugt hier nicht als Maß**:
    sie wird vom Grundrauschen des Harness bestimmt (der baut in `main`
    Video- und Audiostream auf und gibt sie nie frei) und schwankte schon
    vor dem Eingriff zwischen 4 205 480 und 4 253 944 B. Ein Referenzlauf
    ohne jeden Abbruch (`none`) leckte genauso viel wie die Abbruchläufe —
    erst das zeigte, dass die 4,2 MB nichts mit dem Defekt zu tun haben.
  - **Nicht bewiesen:** Das 535-MB-Leck selbst wurde in sechs Läufen **nie
    ausgelöst** — der Harness armiert den Abbruch an einer festen Dateigröße
    (`size=262144 bytes at 1490 ms`) und landet damit reproduzierbar
    *innerhalb* Clip 1, wo schon vorher der `catch` aufräumte. Belegt ist
    also: die kleinen Lecks sind weg, und der Weg, auf dem das große
    entstand, räumt jetzt auf wie alle anderen. Wer es messen will, muss den
    Auslösepunkt des Harness an den Clip-Übergang hängen.

- **Detailausgabe der Landezonen-Analyse war unvollständig** → **GELÖST
  (2026-08-11, branch `feature/landezonen-detailausgabe`,
  `3c756b9b`..`8714169f` + Übersetzungs-/Doku-Commit)**
  - War: Der Detailbereich zeigte während der Analyse nur einen Zählerstand
    (`Aspect format: N of M samples`, alle 20 Proben). Ob etwas erkannt wurde,
    und vor allem *warum nicht*, war nicht ablesbar — ein Lauf ohne Fund war
    nicht von einem Lauf zu unterscheiden, in dem die Erkennung gar nicht
    ansprang. Die interessanten Zahlen existierten bereits, gingen aber nur
    per `qDebug()` hinter `logCutPipeline()` heraus, also im Normalbetrieb
    nirgendwohin.
  - Betroffen waren alle **drei** parallel laufenden Worker, nicht nur der im
    TODO genannte Pillarbox-Scan: `TTAspectScanTask`,
    `TTStreamPointVideoWorker` (Seitenverhältnis aus MPEG-2-Sequenzköpfen)
    und `TTStreamPointAudioWorker` (Stille, Tonformatwechsel).
  - Umsetzung: neuer GUI-freier Protokollierer `TTAnalysisLog`
    (`data/ttanalysislog.{h,cpp}`, Deckelung bei 20 Ereigniszeilen je
    Abschnitt, Positionsformat wie in der Landezonen-Liste). Transport über
    `StatusReportArgs::AddProcessLine` — der einzige Statuszustand ohne
    Fortschrittswirkung: er passiert `TTThreadTask` und `TTThreadTaskPool`
    ohne Berührung der Schrittzähler und erreicht `TTProgressBar` nur als
    `appendDetailLine()`. Dafür geben zwei bestehende Bausteine erstmals
    heraus, was sie bisher verschluckten: `classifyAspectSample()` seinen
    Ablehnungsgrund (`TTAspectReason`, optionaler Ausgabeparameter mit
    Vorgabewert, damit die ~15 bestehenden Aufrufe gültig bleiben) und
    `TTAspectHysteresis` ihre verworfenen Kandidaten
    (`takeDiscardedCandidate()`, `feed()`-Signatur unverändert).
  - **Beleg für „Fortschritt unverändert":** Vor der ersten Codeänderung
    wurde mit `tools/diag/test_aspectscan` eine Referenzaufzeichnung aller
    Statusmeldungen über `03x01_-_Drunter_und_drüber.264` gezogen (45 Zeilen:
    1× `Start` mit Wert 899, 43× `Step`, 1× `Finished`). Nach der Änderung
    war derselbe Vergleich **zeichengleich leer**; nur `AddProcessLine`-Zeilen
    kamen hinzu. Der Harness schreibt die Meldungen seit `3c756b9b` selbst
    mit (`STATUS|<state>|<value>|<msg>`), der Vergleich ist also wiederholbar.
  - **Nebenbefund, den die neue Ausgabe sofort beantwortete:** Der Lauf über
    `03x01` findet genau *einen* Übergang (16:9 → 4:3pb bei 00:16:34). Ob ein
    Rückübergang fehlte, war vorher nicht zu klären. Die Bilanz zeigt
    192 Proben 16:9 (≈ 16 min, exakt bis zum Übergang) und 669 Proben 4:3pb
    (≈ 56 min): die Aufnahme endet im 4:3-Format, es fehlt nichts.
  - **Sichtbar gemachte Lücke, nicht geschlossen:** `detectAudioChanges()`
    wertet ausschließlich AC3-`acmod` aus, MP2-Kopfdaten werden übersprungen
    (`ttstreampoint_audioworker.cpp`, Kommentar „Skip for now"). Bei einer
    MP2-Tonspur meldet der Dialog das jetzt ausdrücklich, statt wie ein Lauf
    ohne Funde auszusehen.
  - Prüfmittel: `tools/diag/test_analysislog` (neu; Deckelung, `resetCap()`,
    Positionsformat inkl. Bildrate 0), `tools/diag/test_aspectdetect`
    (erweitert: alle fünf Ablehnungsgründe, verworfene Kandidaten inkl. des
    Einzelproben-Laufs mit Haltedauer 0 — dieser Fall war zunächst nur
    `(void)`-gecastet und wurde in einer Nachbesserungsrunde nachgezogen,
    mit Gegenprobe: 7 Fehlschläge bei deaktivierter Aufzeichnung),
    `tools/diag/test_streampoint_order` (gegen echtes MPEG-2-Material mit
    4:3→16:9-Wechsel, Markerpositionen 20305/99695 unverändert).
  - Falle für später: `lupdate` **muss** `ui/` mit scannen. Ohne dieses
    Verzeichnis meldet es 267 Oberflächentexte als verschwunden, und ein
    `-no-obsolete` im selben Lauf hätte sie gelöscht. Aus demselben Grund
    wurde `-no-obsolete` hier bewusst weggelassen — die Datei trägt 64
    Alteinträge, deren Aufräumen nicht in diesen Zweig gehört.

- **„Abbrechen" wirkte nur auf den MPEG-2-Videoschnitt** → **GELÖST
  (2026-08-10, branch `feature/cut-abort`, `f5a22762`..`f9352969`, 17 Commits)**
  - War: Der Abbruch erreichte ausschließlich Pool-Aufgaben. Der H.26x-Schnitt
    lief synchron auf dem GUI-Faden und damit ungebremst zu Ende; ebenso die
    Audio- und Mux-Phasen des MPEG-2-Schnitts, der reine Audioschnitt und die
    Vorschau. Das Hauptfenster blieb bis zum Ende deaktiviert.
  - Jetzt: `TTESSmartCut` und `TTMkvMergeProvider` haben ein
    Abbruchflag (`requestAbort()`/`wasAborted()`), `TTFFmpegWrapper::cutAudioStream`
    ein `shouldAbort`-Prädikat; `doH264Cut` und `doAudioOnlyCut` laufen als
    Pool-Aufgaben (`TTH26xCutTask`, `TTAudioOnlyCutTask`), der MPEG-2-MKV-Mux
    als zweiter Pool-Lauf (`TTMuxTask`). Ein Abbruch löscht alles, was der
    Lauf erzeugt hat, meldet `Canceled` statt `Exit`, sendet kein
    `cutFinished()` und schreibt keine Fehler-, Warn- oder Fatal-Zeile.
    Ein echter Fehler lässt seine Teildateien liegen.
  - Nebenbefund, in Aufgabe 1 als Blocker behoben: **Double-Free in
    `TTESSmartCut::runEncodePass()`** (`4547c300`). Die Schleife band
    `AVFrame*` per Wert, `av_frame_free(&frame)` nullte nur die Kopie; jeder
    frühe `return` übersprang das rettende `framesToEncode.clear()`, und
    `~ReencodeContext` gab dieselben Zeiger erneut frei. Ohne Abbruch nur bei
    einem seltenen Encoderfehler erreichbar — mit Abbruch der Normalfall.
    Belegt: SIGABRT („corrupted size vs. prev_size") reproduzierbar mit
    zurückgenommenem Fix, sauber mit Fix, auf beiden Codecs.
  - Belege: sieben neue Prüf-Harnesses in `tools/diag/`. Drei prüfen die
    Motoren einzeln (`test_smartcut_abort`, `test_audiocut_abort`,
    `test_mkvmux_abort`), vier fahren die echte `TTAVData::onDoCut` →
    Pool → Task-Kette kopflos und brechen über ein in die GUI-Schleife
    gestelltes `onUserAbortRequest()` ab — also über genau den Weg, den der
    Abbrechen-Knopf nimmt (`test_h26xcut_abort`, `test_mpeg2cut_abort`,
    `test_audioonlycut_abort`, `test_previewcut_abort`; die Vorschau kommt
    über `doCutPreview()` statt `onDoCut()`).
    Abschlussmatrix 2026-08-10: 24 Läufe (H.264, H.265, MPEG-2 inkl. mplex,
    Audio-only, Vorschau; je Phase ein Abbruch plus Kontrolllauf) bestanden,
    dieselben 24 unter ASAN ohne einen einzigen
    `ERROR: AddressSanitizer`.
  - Nicht-Vakuität wurde für jede Aufräum-Zusage einzeln gezeigt: mit
    abgeschaltetem Löschen bleiben die Teilprodukte messbar liegen (z. B.
    157 440 von 960 000 B Audio, 2 948 872 B teilweise geschriebene MKV,
    20 492 134 B teilweises Video-ES).
  - A/B gegen `8cc32c6a` (letzter Motor-Commit, **nicht** `master`) über
    `--auto-cut`: Sollwerte zuerst geprüft (40,000 s / 2000 Video- /
    1250 Audiopakete für H.264 und H.265; 84,000 s / 2100 / 3500 für
    MPEG-2), dann verglichen — H.264 und H.265 paketweise identisch in Bild
    und Ton, MPEG-2 identisch in Paketzahl, Dauer und Tonspur.
  - Nach der Gesamtdurchsicht des Zweiges nachgezogen (2026-08-10):
    - Eine **abgebrochene Vorschau** meldete `Exit "exiting thread pool"`
      statt `Canceled` — der Balken sprang damit auf 100 % und der Dialog
      meldete „Finished after …" für einen Lauf, den der Nutzer abgebrochen
      hatte. `onCutPreviewAborted()` setzt jetzt (nur bei einem echten
      Abbruch, nicht bei einem Fehler) `mCutOperationActive` und meldet
      `Canceled "Preview cancelled"`; `onThreadPoolExit()` verbraucht das
      Flag wie auf den vier Schnittpfaden.
    - Die Verbindung `aborted → onCutAborted` wurde auf dem **Erfolgspfad**
      des MPEG-2-Schnitts nie gelöst — jeder fertige MPEG-2-Schnitt ließ
      eine dauerhafte Verbindung zu einem Slot zurück, der Dateien löscht.
      Gelöst in `finishMpeg2Cut()`; dieselbe Disziplin für die Vorschau in
      `onCutPreviewFinished()`.
    - Neues Harness `tools/diag/test_cutsequence_abort`: sechs Operationen
      auf **einem** langlebigen `TTAVData` (wie in der Anwendung). Kein
      bisheriges Harness prüfte zwei Operationen auf demselben Objekt.
    - Alle Abbruch-Harnesses hängen jetzt am Ziel `diag-abort`, damit ein
      Prüflauf nicht wieder unbemerkt alte Binaries aus einer früheren
      Sitzung ausführt.
    Abschlussmatrix danach: 25/25 einfach und 25/25 unter ASAN, jeweils
    ohne `ERROR: AddressSanitizer`.
  - Bleibende Einschränkungen und die dabei gefundenen vorbestehenden
    Defekte stehen in `TODO.md`; wie die Kette heute funktioniert, in
    `docs/code-map/progress-reporting.md` und `docs/code-map/smart-cut.md`.

- **Fortschrittsanzeige-Überholung** (Details-Panel leer, Audio-Cut ohne
  echte Prozente, MPEG-2-Finalschnitt teilweise außerhalb des Dialogs) →
  **GEFIXT (2026-08-06/07, branch `feature/progress-details`)**
  - War: Details-Panel des Fortschrittsdialogs blieb leer — die
    Cut-Pipeline meldete `task==0` und `AddProcessLine` wurde verworfen.
    Audio-Cut sprang pro Spur in einem Sprung (`TTFFmpegWrapper::cutAudioStream`
    hatte keinen Pro-Packet-Callback). MPEG-2-Finalschnitt hatte
    Pool- statt Operationsklammern: Audio wurde VOR dem Dialog stumm
    geschnitten, Mux lief NACH dessen Verstecken unsichtbar, und es gab
    keinen End-Exit im Erfolgspfad. Fensterkreuz (X) ging in drei
    Import-Dialogen ("Defekte Frames erkannt", "Stream-Integritätswarnung")
    nicht (zwei AcceptRole-Buttons → kein RejectRole/Escape-Button; Repro
    `CLAUDE_TMP/TTCut-ng/msgbox_close_repro.cpp` [Material verloren 2026-08-16]).
  - Fix: zentrales Zeitstempel-Log in `TTProgressBar` (Details-Panel als
    Live-Statuslog, inkl. Re-Encoder-/mplex-Ausgabe); bei angehaktem
    „Details anzeigen" bleibt der Dialog nach Abschluss offen
    (Abbrechen→Schließen), Mid-Task-Fehlermeldungen halten ihn ebenfalls
    offen (`d0240fbf`, `91a5d014`, `071800e5`). `cutAudioStream` bekam
    einen optionalen `std::function<void(int percent)>`-Callback an der
    `av_read_frame`-Schleife (`9b8b2746`), verdrahtet in H.26x- und
    Audio-Only-Pipelines (`720c083f`). MPEG-2-Finalschnitt bekommt eigene
    Operationsklammern über `mCutOperationActive`, konsumiert am
    Pool-Exit, um einen doppelten Exit nach Abbruch zu vermeiden
    (`6e71d79c`, `ec45323a`). Deutsche Übersetzungen ergänzt (`3b7b6499`).
  - Nebenbefund: totes `TTTaskProgress` + `isBlocking` entfernt. Statuskette
    komplett inventarisiert: Öffnen / Framesuche / Vorschau (Pool-Klammern
    bereits korrekt), Quick-Jump (eigener Pool, unverbunden),
    Playback-Temp-MKV (sendet nichts) — beide unauffällig, kein Fix nötig.
  - Belege: Gate `tools/diag/test_audioprogress` auf Tux-AC3 — streng
    steigende Prozente, Ende bei 100, ≤101 `av_read_frame`-Aufrufe (Bound
    gegen Busy-Loop-Regression). GUI-Abnahme (Details-Log, Schließen-Button,
    MPEG-2-Dialog-Abdeckung, Stream-Point-Analyse, Fensterkreuz,
    Abbruch-Verhalten) steht beim User noch aus.

- **KWin-Stale-Area-Fehler („eingefrorene" Standbild-Fläche bei fraktionaler
  Skalierung) — App-Auslöser gefunden und entschärft** → **GEFIXT
  (2026-08-06, `f87ea06c`)**
  - Symptom (seit 2026-07-30 verfolgt, zwei Tage als TTCut-Defekt gejagt):
    KWin 6.7.2 + Skalierung 1,5/1,75 + großes Fenster → Teile des Fensters
    werden nicht aufgefrischt; Alt-Tab-Vorschau zeigt den korrekten Puffer.
    Schwellen-Matrix, Wayland-Protokollbeweis, Messfallen: Memory
    `kwin-fractional-scale-bug` + `/usr/local/src/CLAUDE_TMP/TTCut-ng/`
    (`kwin-*`, `wayland-diff/`, `kwin-bugreport/`) [Material verloren 2026-08-16].
  - Neuer Einstieg war die User-Beobachtung „Fehler ist weg, sobald einmal
    Play gedrückt wurde" + die Frage „warum besteht das Problem bei CutOut
    nicht?". Experiment-Matrix 2026-08-06 (alle User-verifiziert, Qt6):
    native Fenster-Neuerzeugung → Fehler blieb; ein komponierter GL-Frame
    (Warmup v1) → blieb; 25-fps-Frame-Strom über 3 s (Warmup v2) → blieb;
    `TTCUT_DIAG_NO_PLAYER` (kein GL-Widget) → **Fehler weg**. CutOut ist
    strukturell identisch minus GL-Widget und war nie betroffen.
  - Auslöser (Qt6): das permanent sichtbare-aber-verdeckte QOpenGLWidget im
    StackAll-Frame-Stack. Notwendig, aber nicht hinreichend — der minimale
    Testfall mit QOpenGLWidget reproduziert weiterhin nicht (zweite Zutat
    unbekannt, Upstream-Report offen → TODO.md).
  - **Pfad-Abhängigkeit statt Widerspruch:** dieselbe Bisektion unter Qt5
    (2026-08-02) sah den Fehler `TTCUT_DIAG_NO_PLAYER` und das fast leere
    Fenster überleben — Qt5 lief über KWins forced-server-side-scale-Pfad
    (kein fraktionales Protokoll), Qt6 bindet `wp_fractional_scale`. Die
    Auslöser-Mengen der beiden Pfade unterscheiden sich.
  - Fix: Frame-Stack läuft außerhalb der Wiedergabe im Default StackOne
    (GL-Widget wirklich versteckt, Struktur wie CutOut); StackAll nur für
    die Wiedergabe-Session (vor mpv-Load gesetzt, in onPlaybackFinished
    zurück) — dort muss das Widget verdeckt anrendern können, bevor
    firstFrameReady es nach vorn hebt (Henne-Ei-Problem bleibt gelöst).
  - Abnahme (User, alle drei PASS): kein Einfrieren mehr ab Start ohne
    Play; Play→Stop→Play funktioniert ohne Schwarzbild; nach Stop bleibt
    die Navigation sauber. Damit sind xcb-/Ganzzahl-Skalierungs-Workarounds
    für TTCut-ng nicht mehr nötig. Warmup-Diagnoseschalter
    (`diag/gl-warmup`-Branch) nach negativem Ergebnis verworfen,
    `TTCUT_DIAG_NO_PLAYER` bleibt als Bisektionswerkzeug.

- **Hauptfenster wurde beim ersten Video-Open sichtbar neu aufgebaut**
  (User-Beobachtung 2026-08-06: „Oberfläche wird noch mal geladen") →
  **GEFIXT (2026-08-06, `be007c19`)**
  - Beleg per Event-Filter auf dem Top-Level: ~50 ms nach Beginn des
    Video-Opens Hide → 2× PlatformSurface/WinIdChange → Show = native
    Fenster-Neuerzeugung. Ursache: `ensurePlayerCreated()` fügte das erste
    QOpenGLWidget (mpv-Render-Widget) ins bereits sichtbare Fenster ein →
    Qt stellt den Surface-Typ auf RasterGLSurface um und muss das Fenster
    dafür abreißen (dokumentiertes Qt-Verhalten; bestand seit dem
    libmpv-Render-Backend v0.71.0).
  - Fix: `ensurePlayerCreated()` aufgeteilt — Player + Widget entstehen im
    TTCurrentFrame-Konstruktor (vor dem ersten show()), die GL-/mpv-
    Render-Context-Realisierung bleibt lazy beim Stream-Open (neu:
    `realizeRenderContext()`, braucht ein sichtbares Fenster).
    `TTCUT_DIAG_NO_PLAYER`-Bisektionsschalter greift auch im Konstruktor.
  - Abnahme: Event-Trace nach Fix ohne jedes Fenster-Ereignis nach dem
    Open; User-GUI-Abnahme (kein Neuladen, Play/Stop unverändert) PASS.

- **Aspect-Präsentation Standbild vs. Play inkonsistent bei 4:3** → **GEFIXT
  (2026-08-06, `b83cd002` + `9b4b78e2`)**
  - TODO-Hypothese („mpv-Renderpfad füllt ohne Aspekt-Erhalt, keepaspect
    prüfen") per Messung WIDERLEGT: der mpv-Pfad war korrekt (Harness
    `aspecttrace`, 4:3-Clip 720×576 DAR 4:3 → Content-Box 1,333 mit
    Pillarbox). Defekt war der **Standbild-Pfad**: `showVideoFrame()`
    (MPEG-2-Zweig) behandelte nur Aspekt-Code 3 (16:9, in
    Schrumpf-Richtung), Code 2 (4:3) gar nicht → Storage-Aspekt 1,25
    (Harness `stillgrab`, gemessen 1,249).
  - Fix 1 (`b83cd002`): DAR aus dem Aspekt-Code (2→4:3, 3→16:9, 4→2,21:1),
    Korrektur in Upscale-Richtung (Befund-D-Prinzip); 16:9 wechselt von
    Höhe-Schrumpfen auf Breite-Aufweiten.
  - Fix 2 (`9b4b78e2`, von der User-Abnahme aufgedeckter latenter Altfehler):
    Die Header-Suche lief über `currentIndex`, den `invalidateDisplay()` im
    Stop-Pfad auf -1 parkt → `getSequenceHeader(-1)` = ERSTER Header der
    Datei; bei Aufnahmen mit 4:3-Werbeblock am Anfang wurde das
    16:9-Standbild nach Stop/Resize auf 4:3 gequetscht (Repro: konkatenierter
    4:3+16:9-Clip, invalidate+resize → 1,333 statt 1,778). Jetzt eigener
    `mAspectIndex`, gesetzt beim Dekodieren, übersteht die Invalidierung.
  - Abnahme: stillgrab/aspecttrace 4:3 = 1,333, 16:9 = 1,778 auf beiden
    Pfaden, invalidate+resize stabil; User-GUI-Abnahme 16:9 (Play→Stop,
    Resize) + 4:3 PASS. Harnesses in
    `/usr/local/src/CLAUDE_TMP/TTCut-ng/avlog-diag/` [Material verloren 2026-08-16].

- **Vorschau: Play-Button blieb auf „Start" trotz laufender Wiedergabe
  (VOR-Klick)** → **GEFIXT (2026-08-06, `908a672f`)**
  - Symptom (User-Report): Vorschau öffnen → VOR, oder Play → Stop → VOR;
    Wiedergabe startet, Button bleibt im Play-Zustand.
  - Root Cause per instrumentiertem Build + User-Repro (DIAG-Logzeilen):
    `onCutSelectionChanged` setzt bei VOR-Autoplay den Button synchron auf
    „Stop"; unmittelbar danach kippt `onPlayerError` ihn zurück, weil mpv
    error-Level-Meldungen zur Untertiteldatei loggt („Can not open external
    file preview_002.srt", 2×). Der Übergangs-Clip lag im Werbeblock →
    `cutSubtitleTracks` erzeugte eine 0-Byte-`.srt` (Datei wird
    bedingungslos geöffnet), der Dialog prüfte nur `exists()`.
  - Zwei Vor-Hypothesen widerlegt (Wrapper-Signal-Trace + headless
    getriebener echter Dialog, beide korrekt): END_FILE-Replace-Event
    (reason=STOP wird bereits gefiltert) und eof-reached-Race.
  - Fix: `onPlayerError` nur noch loggen (wie `TTCurrentFrame`, dort als
    Lektion schon dokumentiert); `.srt` nur bei Größe > 0 an mpv;
    `cutSubtitleTracks` löscht leere Ausgabe + `ok=false` (auch kein leerer
    Untertitel-Track mehr im finalen MKV).
  - Abnahme: Harness `dlgtrace` (Fall A leere srt: kein Fehler, Button
    „Stop"; Fall B unlesbare srt: 6 mpv-Fehlerzeilen, Button bleibt „Stop")
    + User-GUI-Repro beide Szenarien PASS; Fix-3-Laufzeitbeleg im Log
    („no subtitle entries in cut range, removed empty …", 2×).
  - Harness-Falle fürs nächste Mal: `TTCutPreview::cleanUp()` löscht beim
    Schließen ALLE `preview*` im tempDirPath — tempDirPath für Harnesses
    nie auf ein Verzeichnis mit eigenen `preview*`-Dateien zeigen (hat
    hier die Harness-Quellen gefressen).

- **libav-Konsolenausgaben trotz deaktiviertem libav-Logging** → **GEFIXT
  (2026-08-06, branch `fix/avlog-callback-after-mpv`)**
  - Beobachtet bei der Qt6-GUI-Abnahme 2026-08-04: nach der ersten
    mpv-Wiedergabe erschienen libav-Meldungen im ffmpeg-Default-Format auf
    stderr, obwohl der `logLibav()`-gegatete Callback installiert war.
  - Hypothese bestätigt und präzisiert (Laufzeit-Beleg `avlog_mpv_diag`,
    `/usr/local/src/CLAUDE_TMP/TTCut-ng/avlog-diag/` [Material verloren 2026-08-16]): libmpv übernimmt den
    prozessglobalen av_log-Callback schon bei `mpv_create()` (nicht erst beim
    Playback) und stellt bei `mpv_terminate_destroy()` ffmpegs
    *Default*-Callback wieder her — nicht den der Anwendung.
  - Fix: Callback aus `ttcutmain.cpp` nach `common/ttavlog.{h,cpp}`
    verschoben (`ttInstallAvLogCallback()`); `TTMpvLibBackend` installiert
    ihn nach beiden `mpv_terminate_destroy()`-Stellen neu.
  - Separater zweiter Kanal, vom av_log-Fix unberührt: `Cannot load
    libcuda.so.1` (1× pro Play-Session, schon vor dem ersten Play sichtbar).
    gdb-Beleg: `dlopen("libcuda.so.1")` aus `mpv_render_context_create()` —
    libmpv lädt mit `gpu-hwdec-interop=auto` eifrig ALLE Interops, auch bei
    `hwdec=no`; die Fehlermeldung druckt ffnvcodecs Fallback-`FFNV_LOG_FUNC`
    als nacktes `fprintf(stderr)` (ffmpeg biegt das Makro auf `av_log` um,
    mpv nicht). Fix: `gpu-hwdec-interop=no` wenn `hwdec` auf „no" steht;
    ein `MPV_HWDEC`-Override lässt den Interop-Pfad unangetastet.
  - Abnahme: Mini-Player-Harness aus echten Projektklassen
    (`miniplayer.cpp`, TTMpvWrapper→Backend→RenderWidget, 3 s Playback) —
    stderr vorher 1 cuda-Zeile, nachher leer; GUI-Prüfweg (navigieren →
    Play → navigieren) durch den User bestanden: Terminal durchgehend still.

- **`--auto-cut` beendet sich bei MPEG-2 nicht selbst** → **GEFIXT (2026-08-02,
  `9da00f13`)**
  - Ursache: das Signal wurde auf diesem Pfad schlicht nie gesendet.
    `doH264Cut()` und `doAudioOnlyCut()` laufen synchron und emittieren am
    Ende; der MPEG-2-Schnitt endet dagegen in `TTAVData::onCutFinished()` —
    einem Slot am `exit`-Signal des Thread-Pools —, und die Methode muxte und
    kehrte zurück, ohne `emit cutFinished()`.
  - Zwei Folgen, eine davon bis dahin unbemerkt: `--auto-cut` verbindet
    `cutFinished` mit `QApplication::quit()`, also lief der Schnitt korrekt
    durch und der Prozess blieb danach ewig im Leerlauf stehen. Und
    `TTCutMainWindow::onCutFinished` lief ebenfalls nie — das ist der
    „Cutting Complete"-Dialog: **nach einem interaktiven MPEG-2-Schnitt gab es
    gar keine Abschlussmeldung**, während H.264 eine zeigte.
  - Fix: `emit cutFinished()` am Ende von `onCutFinished()`, dazu vorher
    `setCutVideoName()` auf den tatsächlich geschriebenen `.mkv`-Namen (wie im
    H.264-Pfad), damit der Dialog die richtige Datei nennt. Geprüft, dass sich
    das nicht aufschaukeln kann: der Schnittdialog normalisiert den Namen bei
    jedem Durchlauf über `completeBaseName()` + codec-spezifische ES-Endung.
  - Bewusst **unabhängig vom Mux-Erfolg** emittiert — ein fehlgeschlagener Mux
    darf einen headless-Lauf nicht hängen lassen.
  - **Nachgezogen im selben Zug (2026-08-02):** der H.264-Pfad hatte *drei*
    Fehlerausgänge (Engine-Start, Schnitt, Mux), alle ohne `emit` — derselbe
    Defekt, nur schwerer zu bemerken, weil erst etwas schiefgehen muss. Gemessen
    am selben Fall (Ausgabe in ein nur lesbares Verzeichnis): master hing nach
    30 s immer noch, der Fix beendet sich nach 4 s. Da ein Emittieren im
    Fehlerfall sonst den Abschlussdialog „erfolgreich beendet" melden ließe,
    trägt `TTAVData` jetzt die Fehlerursache (`mLastCutError`, zu Beginn jedes
    Schnitts geleert) und `TTCutMainWindow::onCutFinished` zeigt eine Warnung
    statt der Erfolgsmeldung — dem Vorbild des Audio-Pfads folgend.
  - Belege: Prozess beendet sich nach 4 s selbst (vorher nie), `--auto-cut`-QC
    gegen master bit-identisch (1202 Video-, 2003 Audiopakete). Messfalle auf
    dem Weg dorthin in [[reference_auto_cut_modal_dialogs]]: `timeout` als
    Absicherung täuscht Erfolg vor, es braucht einen Wächter plus Sollwerte.

- **Einmaliger Absturz beim zweiten Landezonen-Analyselauf (2026-08-01)**
  → **GEKLÄRT (2026-08-02), Ursache liegt nicht in TTCut-ng**
  - Ablauf war: MPEG-2 geladen
    (`MPEG2_SD576i25_aspect-switch-4-3-to-16-9_MP2-deu_RTLZWEI.m2v`), Analyse
    gestartet, 4:3-Erkennung aktiviert, Analyse erneut gestartet — das Programm
    verschwand ohne Meldung. Nicht reproduzierbar in zwei `gdb`-Läufen und
    einem ASAN-Lauf.
  - Ursache: **Use-after-free in Qt**, `QtWaylandClient::WlCallback::callback_done`
    (`qwaylandinputdevice.cpp:186`, Qt 5.15.19), aufgerufen über
    `wl_display_dispatch_queue_pending` ← `QWaylandDisplay::flushRequests()`.
    **Kein Frame in TTCut-Code auf dem Absturzstapel**; alle vier
    `setOverrideCursor`-Stellen haben ihr `restoreOverrideCursor`.
  - Beleg für Use-after-free statt Überlauf: der Speicher des Callback-Objekts
    (`_vptr = 0x400000004`, `_M_invoker = 0x1000300010003`) liegt mitten in
    einem ARGB32-Pixelpuffer, der über mehrere KB davor und danach konsistent
    ist (`0x002b5a61` = A/R/G/B). Der freigegebene 64-Byte-Block wurde also neu
    vergeben. Die Bilddaten stammen vom laufenden Scan: Thread 5 stand in
    `data/ttsearchtask_aspectscan.cpp:77`
    (`QImage::convertToFormat(Format_Grayscale8)`), die übrigen 42 Threads
    schliefen im Syscall.
  - **Zwei Irrtümer der damaligen Notiz, beide korrigiert:** (1) „kein
    Core-Abbild trotz `core_pattern=core`" — es lag als `core.291969` im
    Projektwurzelverzeichnis, unsichtbar allein deshalb, weil das Repo
    `status.showUntrackedFiles=no` setzt; `git status` zeigt Cores nicht. (2)
    Der saubere ASAN-Lauf galt als Entlastung für einen Speicherfehler —
    tatsächlich war er folgerichtig, weil ASAN unseren Heap prüft, der
    Fehlgriff aber im Qt-Wayland-Klienten passierte.
  - Vorgehen (ohne sudo reproduzierbar): Build-ID des Cores gegen die des
    Binaries prüfen (`eu-unstrip -n --core=` gegen `readelf -n`), Symbole für
    Systembibliotheken per `DEBUGINFOD_URLS=https://debuginfod.debian.net/` und
    `set debuginfod enabled on` nachladen. Handzuordnung über `nm -D` führt in
    die Irre: die Absturzstelle lag hinter dem Ende des letzten exportierten
    Symbols in einer statischen Funktion.
  - **Auf Nutzerentscheid nicht weiterverfolgt** (2026-08-02); Core gelöscht.

- **Einstellungs-Tab der Landezonen staucht bei knapper Panel-Höhe**
  → **ERLEDIGT (2026-08-01, `1481f1cd`), anders als vorgeschlagen**
  - Der Tab ist weg: die Erkennungseinstellungen sind eine eigene Kategorie im
    Einstellungsdialog, erreichbar über das Symbol neben der
    Landezonen-Überschrift (sie waren immer schon globale `TTSettings`-Felder,
    nie projektbezogen). Damit erledigt sich die Stauchung ebenso wie die
    ursprünglich vorgeschlagene `QScrollArea` — die zielte auf das **Formular**,
    das nicht von selbst scrollt; die verbliebene Liste ist ein `QListView` und
    bringt Scrollbalken mit.
  - **Die Ursache war eine andere als das Symptom nahelegte.** Nicht das Layout
    war falsch: `ttcutmainwindow.ui` deklarierte eine `minimumSize` von 900×700,
    während der Inhalt 1067 verlangte. Qt rechnet die Untergrenze korrekt aus
    und propagiert sie sauber — die feste Angabe überschrieb nur das Ergebnis,
    sodass das Fenster unter seinen Bedarf gezogen werden konnte und Qt die
    Widgets stauchte. Ohne sie erzwingt Qt die echte Untergrenze: **1067 → 863**.
  - Drei Messfallen auf dem Weg: im Konstruktor gemessene Layout-Werte sind
    Zwischenstände (617 statt 1052 — messen per `QTimer::singleShot` nach dem
    ersten `show()`); `minimumSizeHint` ist gecacht (ohne
    `layout()->invalidate()` auf der ganzen Kette liest man veraltete Werte);
    und `QT_QPA_PLATFORM=offscreen` meldet fest 800×600 (nicht konfigurierbar)
    und schneidet jede Beschriftung ab — für Referenzbilder
    `tools/ttcut-screenshots.sh` oder `xvfb-run -s "-screen 0 2560x1440x24"`.

- **Schnittdialog: Button-Leiste überarbeiten + alle Dialoge auf einheitliches Design prüfen**
  → **DONE (2026-07-25, branch `feature/dialog-button-consistency`, GUI-verifiziert)**
  - **Schnittdialog** (`ui/avcutdialog.ui`): Reihenfolge auf `[Reset] ⎯ [Abbrechen] [Starten]`
    (Reset links abgesetzt via neuem Spacer), `okButton` `default=true`/`autoDefault=true`,
    Reset+Cancel `autoDefault=false`. Keine Signal/Slot-Änderung. Konstruktor setzte vorher
    keinen Default.
  - **Vorschau** (`ui/previewwidget.ui`): Transport-Leiste, kein OK/Cancel-Fall. `pbPlay`
    (Start) als Enter-Default; Back/Forward/Close + dynamischer BurstShift `autoDefault=false`.
  - **About** (`ui/aboutdlg.ui`): einziger Button rechtsbündig (zweiter Spacer entfernt),
    `okButton` explizit Default.
  - **Einstellungen** (`ui/ttsettingsdialog.ui`): **bewusst abweichend** — persistiert sofort
    (`accept()` → `saveTabData()`, kein Apply). OK→**Speichern** umbenannt (Label nennt die
    Aktion), und **kein** Enter-Default: eine `findChildren<QPushButton*>`-Schleife im
    Konstruktor setzt alle Buttons `autoDefault=false`, sonst würde Qt einen Tab-eigenen
    „Reset"-Button zum Default machen. Enter inert, Escape verwirft (QDialog-Standard),
    Speichern nur per Klick. Deutsche Übersetzung „Speichern" ergänzt.
  - **QuickJump** bewusst ausgelassen: dynamische Back/Forward-Navigationsleiste mit
    Thumbnail-Auswahl, kein sinnvoller primärer Enter-Default (strukturell wie Vorschau).
  - Zwei begründete Muster statt strikter Uniformität: Aktion-nicht-sofort-persistent
    (Schnitt/About) → primäre Aktion = Enter-Default; sofort-persistent+feldreich
    (Einstellungen) → kein Enter-Default.

- Display the resulting stream lengths after cut → **DONE (2026-07-25)**
  - `TTAVData::computeCutLengths()` speichert Quell- und Ergebnisdauer
    (`mLastCutSourceMs` = `at(0)`-Video, `mLastCutResultMs` = Σ Segmentlängen)
    einmal pro Schnitt; `onCutFinished` zeigt `Quelle → Ergebnis (entfernt)` in
    beiden Abschlussdialogen (Video und Audio-only).
  - Nebeneffekt (vom Schluss-Review gefunden): die MPEG-2-Kapitelmarken bei
    „Auswahl schneiden" summierten vorher die volle Projekt-Schnittliste und
    konnten hinter das Dateiende reichen — jetzt korrekt die tatsächlich
    geschnittene Liste.
  - Spec: `docs/superpowers/specs/2026-07-25-cut-result-length-display-design.md` (lokal)

- Make the current frame position clickable (enter current frame position)
  → **DONE (2026-07-25/26)**
  - Klick auf die Positionsanzeige öffnet `TTGotoFrameDialog`
    (`gui/ttgotoframedialog.{h,cpp}`) mit zwei synchronen Feldern: Frame
    (`QSpinBox`, klemmt auf `0..frameCount-1`) und Timecode (`[hh:]mm:ss[.zzz]`,
    akzeptiert auch Dezimalkomma). OK springt über das bestehende
    `onGotoFrame()`.
  - Geste bewusst Einfachklick statt Doppelklick (User-Entscheid): das Label
    zeigt den Hand-Cursor, der überall Einfachklick signalisiert.
  - Spec: `docs/superpowers/specs/2026-07-25-goto-frame-position-design.md` (lokal)

- Prepare long term processes for user cancellation (abort button) → **DONE**
  - `TTProgressBar` hat Cancel-Button → `TTAVData::onUserAbortRequest()` → `TTThreadTaskPool`;
    Cut-, Search- und QuickJump-Tasks werfen `TTAbortException` bei `onUserAbort()`

- **FastForward-Player-Feature** → **DONE** (TTMpv-Wrapper-Refactor)
  - Geschwindigkeits-Stufen −4×…1×…4× via mpv `speed`/`play-dir`, ◀◀/▶▶-Buttons +
    Tempo-Label im "Aktueller Frame"-Widget. Verwaistes `playSkipFrames`-Setting entfernt.

- **Wayland: Ursache für `QT_QPA_PLATFORM=xcb`-Zwang ermitteln** → **DONE** (v0.71.0, libmpv-Render-Backend)
  - Root Cause war das mpv-`--wid`-Embedding des alten Process-Backends. Mit dem
    libmpv-in-process-Render-Backend (vo=libmpv, `TTMpvRenderWidget` als
    `QOpenGLWidget`) entfällt das Fremdfenster-Embedding; TTCut-ng läuft nativ
    unter Wayland ohne `QT_QPA_PLATFORM=xcb`.

- **Live-Timecode bei mpv-Wiedergabe** → **DONE** (TTMpv-Wrapper-Refactor)
  - `TTMpvWrapper::positionChanged` (aus `observeProperty("time-pos")`) → der Timecode
    im "Aktueller Frame"-Widget läuft während der mpv-Wiedergabe live mit.

### Audio

- **Kopfliste: Kopf aus nicht belegtem Speicher am Dateiende, falsches
  E-AC3 nach einer Störung** → **DONE (2026-10-16, Zweig
  `refactor/audio-headerlist`)**. Beim Umbau P10 gefunden.
  - **Dateiende:** fand die Sync-Suche bis zum Ende nichts mehr, wurde der
    Kopf trotzdem gelesen — `readByte(quint8*, int)` meldet das Ende nur
    über die Rückgabe, die keiner prüfte. valgrind: „uninitialised value“
    in beiden `readAudioHeader`. Folge: mit 300 Null-Bytes am Ende in 2 von
    3 Läufen ein erfundener letzter Kopf (MP2 835 statt 834, einmal AC3 626
    statt 625). Jetzt endet die Liste dort; valgrind 0 Fehler.
  - **Falsches E-AC3:** hinter einem kaputten AC3-Kopf traf die Suche auf
    ein `0B 77` in den Tondaten mit bsid > 10 und beendete die Liste. Auf
    einer roh gezogenen DVB-Spur mit Signalverlust (The Rookie 07x12,
    `ffmpeg -c:a copy` ohne `ttcut-audiofix`): 20 420 Köpfe, Länge 10:53
    statt 61:22. Jetzt beendet E-AC3 die Liste nur an der Stelle, wo der
    vorige Rahmen endete; anderswo bekommt ein solcher Kopf die Länge 0 und
    wird übersprungen. Ergebnis 115 340 Köpfe.
  - **Verworfen nach Messung:** zuerst sollte ein Kopf nach einer Störung
    nur zählen, wenn genau eine Rahmenlänge dahinter der nächste beginnt
    (gegen den Befund „ein kaputter MP2-Kopf kostet zwei Rahmen“, Lauf 11).
    Der Vergleich mit libav zeigte: libav zählt genau dieselben Rahmen wie
    der einfache Lauf — `mp2_badhdr` 832/832, H3-Material 2498/2498, rohe
    Rookie-MP2 153 837/153 837, Remington Steele 206 815/206 815, Rookie-AC3
    ohne den E-AC3-Abbruch 115 342 (Python-Nachbau, bildet die alten 20 420
    genau nach) gegen 115 340. Der Tonschnitt nummeriert seine Rahmen nach
    libav (`frameNo = pktTime / frameDur`, `TTAudioCutter`), acmod und
    Reparatur nach dem Platz in der Kopfliste; mit der Prüfung lag die Liste
    hinter jeder Störung daneben (Rookie-MP2 −116, Rookie-AC3 −179).
    User-Entscheid: so zählen wie libav.
  - Gate `audio_es_input`: H3 jetzt „Kopfzahl = Paketzahl bei libav“ (vorher
    `>= 2498`); neu „false E-AC3“ (alter Code immer rot: 300 von 625) und
    „tail“ (MP2/AC3 mit 300 Null-Bytes; alter Code nur manchmal rot).
  - Vorher/nachher: 46 bereinigte DVB-Spuren Byte für Byte gleich — unter
    ihren 2,5 Mio. Köpfen liegt keiner außerhalb der Reihe, der geänderte
    Weg wird dort nie betreten. Der Arbeitsablauf mit `ttcut-demux` ist
    also nicht betroffen, nur roh gezogene Spuren. Die zwölf Dateien von
    P10 im Programmweg gleich.

- **P10: ein Kopflisten-Lauf für MPEG-Audio und AC3** → **DONE (2026-10-16,
  Zweig `refactor/audio-headerlist`)**. Umbau-Projekt aus Audit-Lauf 11.
  - `TTAudioStream::createHeaderList` ist der eine Lauf: Abbruch, Sync,
    Kopf, Ende der Liste, unbrauchbarer Kopf, `abs_frame_time`, Sprung,
    Fortschritt. Je Codec bleiben `searchNextSyncByte`, `headerBytes` (4 / 8)
    und `readHeader`; AC3 dazu `endsHeaderList` (E-AC3 beendet die Liste).
    „Unbrauchbar“ heißt jetzt für beide `frame_length < headerBytes()` (bei
    AC3 gleichwertig mit `syncframe_words == 0`, die Tabelle kennt nur
    Längen ab 128 Byte).
  - Gewollte Änderungen (User-Entscheid im Entwurf): AC3 schreibt beim
    Abbruch die Logzeile und wirft den übersetzten Text „Index list creation
    aborted!“ statt eines unübersetzten; übersprungene Köpfe werden für beide
    gewarnt („Skipped N invalid audio header(s) in …“, vorher nur MPEG). Die
    Fortschrittstexte haben den Kontext `TTAudioStream` (dafür `Q_OBJECT`);
    zur Laufzeit deutsch geprüft.
  - Gate (Wegwerf-Sonde mit CMake-Eintrag, neuer als die Quellen geprüft):
    alle Kopfwerte und -texte, Anzahl und Länge auf zwölf Dateien — die neun
    aus Lauf 11, dazu MP2 und AC3 mit Müll vor dem ersten Sync und mitten in
    der Datei (`start_pos > 0`) und E-AC3 — jeweils über `TTAudioType`, direkt
    als AC3, direkt als MPEG und mit Abbruch: 21 918 Zeilen, gleich bis auf
    den gewollten Abbruchtext. Gates `audio_es_input`, `open_cancel`,
    `audiorepair`, `audiocutter_paths`, `audio_order_reset`,
    `audiocut_abort`, `audioonlycut_abort` grün.
  - Dabei gefunden: Kopf aus nicht belegtem Speicher am Dateiende → eigener
    Eintrag darüber.

- **Reparatur folgt ihrer Spur beim Laden** → **DONE (2026-10-11, branch
  `fix/repair-track-after-missing-track`)**.
  - **Defect:** a repair is saved under its track's `<Order>` and was taken
    as a list position after loading. A track of lower order that cannot be
    opened lets the ones behind it move up; the repair then pointed one
    position too far (found in the review of 2026-10-10).
  - **Measured through the program** (`tools/diag/acm-cut.sh`, Tux material,
    track of order 0 missing, a `silence-fade` repair on the 5.1 track of
    order 1): with all tracks present "Audio track 2: repairs applied: 1
    (frames replaced: 8)". With the track missing the repaired track went
    through untouched; a stereo AC3 track behind it: "Audio repair failed
    for track 2: channel mask 0xc references channel(s) beyond the stream's
    2 channel(s)", the cut failed without an MKV; a 5.1 track behind it:
    the repair was applied to that track without a message. Saving such a
    project wrote the repairs under the wrong track
    (`test_donorfill_app`, red before the fix).
  - **Fix:** a loaded repair carries `trackIsSavedOrder`;
    `TTAVItem::resolveLoadedRepairs` (formerly `resolveLoadedDonorFills`)
    looks the track with that order up when the tracks are loaded, before
    it resolves the donors. `remapAudioRepairTracks` leaves an unresolved
    order alone (a removal or swap inside the load window shifted it like a
    position). A repair whose own track is not in the list goes, as with a
    removed track.
  - **After the fix**, the same three cuts: "Audio track 1: repairs
    applied: 1 (frames replaced: 8)" on the repaired track in both cases,
    its audio payload equal to the repaired track of the run with all
    tracks, the track behind it unchanged; both cuts complete.
  - **Harness:** `test_donorfill_app` (gate `donorfill_app`), cases
    "repair gap" and "saved order". A pitfall met on the way: a second
    `TTAVData` load while the first object lives opens the first one's
    pending "Tracks not opened" box inside the second load's event loop —
    offscreen that waits forever (backtrace: `QDialog::exec()` under
    `loadProject`); each load of a test gets a scope of its own.
  - **Open:** `TODO.md` — an `<Order>` used twice in a hand-edited project.

- **Tonanomalie: Loch aus zweiter Tonspur füllen** → **DONE (2026-10-10,
  branch `feature/audio-repair-donor-fill`)**. Spec and plans (not in the
  repo): `docs/superpowers/specs/2026-10-10-audio-repair-donor-fill-design.md`,
  `docs/superpowers/plans/2026-10-10-audio-repair-donor-fill-{engine,app}.md`.
  - **Occasion:** a "Loch im Ton" marker offered no repair — muting with a
    short fade ends as hard as the hole. The holes of 02x06 are only in the
    AC3 track; the MP2 track plays through.
  - **User's verdicts (2026-10-10):** on hearing samples built through the
    program path (±3 s, original and repaired, the 5.1 hole at 3099.8 s and
    the stereo hole at 3468.3 s), first: „Wie gehabt, ich höre das Loch
    nicht und die Reparatur macht es für mich nicht schlechter."; after
    listening again several times: „Ja im Original gibt es einen kaum
    wahrnehmbaren Knacks und repariert ist er weg." The guard threshold
    could not be set by ear (2026-10-09, pretended 17 ms holes in the
    centre: „Bei keiner Loch Variante kann ich das Loch wahrnehmen");
    0.80 follows from a measurement instead and was agreed as „0,80 mit
    dem Hinweis".
  - **Rule for the hole** (`TTDonorFill::locateHole`): per filled plane the
    block boundary with the largest drop, then the longest run of samples
    at or below the level before − 30 dB; shorter than 2 ms or touching
    the edge of the region (the marker's frames ± 1) is no hole. On the two
    real holes: 16.83 ms (centre, −14 → −70 dBFS) and 17.42 ms (stereo,
    −24 → −75 dBFS); at 20 dB the edges move by at most 6 samples, at 40 dB
    the hole gets up to 1.7 ms shorter and falls apart in one channel.
  - **Fit** (`fitDonor`): 150 ms before and behind the hole, 5 ms away from
    its edges, every shift within ±50 ms of the one the `.info` start
    offsets predict; best correlation wins, gain by least squares. Offsets
    measured against the prediction on three recordings (slot-rule demux):
    −8.6 ms (02x06), −19.5 / −8.6 ms (05x05), −19.5 ms (05x08). Recordings
    demuxed before the slot rule are out of scope (user: „Alter
    Demux-Output interessiert mich nicht.").
  - **Guard:** 1658 pretended 17 ms holes — above match 0.80 the fill is
    worse than the hole in ≤ 3 % of the places (then by ≤ 1.5 dB); below
    0.80 it gains less than 6 dB in ≥ 94 %. The Hörfilm track (`mis`)
    cannot be told from the right one by the match.
  - **Program against the reference** (`gate_donorfill_real.sh`, 02x06):
    5.1 hole 148791635..148792446 (reference ..638/..446), shift −413,
    match 0.9986, gain 1.4601; stereo hole 166476750..166477586, shift
    −413, match 0.9842, gains 0.9803 / 0.9786.
  - **Generated files** (`make_donorfill_sample.sh`): fill 11.7–15.0 dB
    closer to the sound without the hole than silence; a stereo fill taken
    from the other channel −3 dB.
  - **Pitfalls:** libavformat skips a first MP2 frame whose header differs
    from the second — the donor reader takes frame positions from the byte
    position (counting packets was off by 1152 samples: shift 525 → −627).
    `aevalsrc`'s `random(idx)` gives every index the same sequence — the
    first set of test files carried one noise in all channels; `join`
    without `map` put the centre's input on FR. ffmpeg's AC3 encoder smears
    the edges of a generated hole (289–478 of 816 samples are found).
  - **Harnesses:** `test_donorfill` (gate `donorfill`), `test_donorfill_app`
    (`donorfill_app`), case 8 of `test_marker_delete_repair`. The scripts
    behind the measurements above: `tools/diag/donor-guard/`.
  - **Pictures of the repair dialog** (all three views) come from the
    screenshot script's second run: `tools/ttcut-screenshots.sh` generates
    a 5.1 track with a C+LFE burst, a stop and a hole plus an MP2 donor
    (the Tux tone carries none of it — the NAS file is silence and a tone
    at −41 dBFS, the repository's a steady tone), and
    `--screenshot-set repair` opens the dialog once per kind of marker.
    With noise as the sound the scan did not report a 17 ms hole (ffmpeg's
    AC3 encoder smears its edges); with a chord of sines it does. Gate
    `screenshots_repair`.
  - **Open:** `TODO.md` — other layouts, stored repairs after a new demux.
  - **Aus `TODO.md` verschoben (2026-10-11, Release v0.86.0) — der Stand
    vor dem Bau, ungekürzt:**

    - **Für „Loch im Ton"-Marker gibt es keine Reparatur.** Ein bleibender
      Abbruch („Ton bricht ab") wird seit 2026-10-06 ausgeblendet
      (`docs/completed-work.md`, „Tonreparatur: Ausblenden vor dem Abbruch").
      Für ein Loch hilft das nicht: Stummschalten mit kurzer Blende endet so
      hart wie das Loch selbst (am Loch bei 77493 hörte der Anwender zwischen
      Original und Repariert keinen echten Unterschied). Vorgesehen ist das
      Füllen aus der zweiten Tonspur (unten: „Idee des Anwenders: die AC3-Spur
      aus der zweiten Spur reparieren"; eigenes Vorhaben).
      Die Kanal-Vorwahl der Marker (alle Kanäle der Stelle,
      `<AudioChannels>`) bleibt dafür in Code und Projektdatei.
    - **Idee des Anwenders: die AC3-Spur aus der zweiten Spur reparieren.**
      An einem Loch hat die MP2-Spur den fehlenden Ton. Gemessen auf 02x06
      (Mitte aus L und R, um 8,6 ms verschoben, im Pegel angepasst): sie
      trifft den Center der AC3-Spur direkt neben der Stelle auf 26,0 / 25,2 /
      23,9 dB genau (Löcher 77493, 3617, 59024), bei 64477 nur auf 13,4 dB.
      An der Störung bei 0:34 springt der Center um 7 dB, die MP2-Spur nicht —
      dort ließe sich der Dialog wiederherstellen, den die heutige Reparatur
      stummschaltet. Nichts davon gebaut oder gehört. **Achtung
      (Anwender): die zweite Spur kann Hörfilm oder Fremdsprache sein.** Ob
      die Kreuzkorrelation als Wächter dafür reicht, ist ungemessen. Offen
      außerdem: die MP2-Spur ist Stereo, das Loch sitzt im Center einer
      5.1-Spur; Pegel und Versatz müssen angeglichen werden. Nicht
      untersucht.
      **Entscheid des Anwenders (2026-10-05):** die Spenderspur wählt der
      Anwender im Dialog selbst; vorbelegt ist die nächste andere Tonspur,
      also nicht die zu reparierende. Hörproben (Loch 77493, Störung 0:34)
      gehen dem Bau voraus.
      **Hörproben, Urteil des Anwenders (2026-10-05,
      dekodierter Ton als 5.1-WAV, nicht über die AC3-Neu-Kodierung):** Loch
      77493 aus der MP2-Spur gefüllt: „scheint gut zu funktionieren". Störung
      0:34: zwischen heutiger Reparatur (Stille) und Füllung aus der MP2-Spur
      „kein Unterschied" — der dort erwartete Gewinn (Dialog bleibt erhalten)
      ist nach Gehör nicht bestätigt; der Nutzen liegt bei den Löchern.

- **Tonreparatur: Ausblenden vor dem Abbruch** → **DONE (2026-10-06, Zweig
  `feature/repair-fade-out`)**. Spec und Plan (nicht im Repo):
  `docs/superpowers/{specs,plans}/2026-10-05-audio-repair-fade-out*`.
  - **Anlass:** Die Reparatur an „Ton bricht ab"-Markern war seit
    2026-10-05 abgeschaltet: Stummschalten mit 5-ms-Blende fällt in rund
    5 ms von −14 dBFS auf Stille, 52 ms vor dem Abbruch — fast so hart wie
    der Abbruch selbst (Bild 24238, AC3-Frames 30296–30298). Der Abbruch
    steckt in beiden Tonspuren, lässt sich also nicht aus der zweiten
    füllen.
  - **Urteile des Anwenders:** Hörprobe außerhalb des Programms
    (2026-10-05, alle Kanäle vor dem ersten Sprung ausgeblendet, 20 und
    50 ms): „hier scheinen 20 ms zu reichen". Hörprobe über den
    Programmweg mit AC3-Neu-Kodierung (2026-10-06,
    `test_audiorepair --fade`, 20 ms): „Ja, hört sich für mich gut an".
    Im laufenden Programm (2026-10-06, Marker bei Bild 24237): „angehört
    und geschnitten. IO". Sichttest auf 02x06 am selben Tag — vier Marker
    mit ihren Texten, kein „Reparieren..." an den beiden Löchern, die
    Ausblend-Ansicht mit Vorbelegung 969515 ms / 20 ms, Bearbeiten nach
    dem Vormerken, Speichern und Laden, die Zeile im Abschlussfenster, die
    unveränderte Ansicht am LFE-Marker: „A bis G IO".
  - **Kurve** (`TTAudioRepair::fadeOutGain`, alle Kanäle): voller Pegel,
    Kosinus-Blende auf 0 über die Länge (Vorgabe 20 ms, 10–100), die am
    **Ende der Ausblendung** endet; Stille bis 1 ms hinter dem Tonende;
    in festen 5 ms zurück zum Original. Die Reparatur speichert drei
    Werte in Samples (Ende, Länge, Stille); ihr Frame-Bereich folgt
    daraus (`makeFadeOutItem`).
  - **Abbruch-Suche** (`locateStop` rein, `findStop` dekodiert wie der
    Reparatur-Bau): (1) Blockgrenze (256 Samples, Raster des Scans) mit
    dem größten Abfall von drei Blöcken davor zu zwei danach, mindestens
    20 dB; (2) Pegel davor = RMS der 16 ms, die einen Block vor der Grenze
    enden; von einem Block hinter der Grenze rückwärts bis zum ersten
    Sample über Pegel davor −12 dB — dahinter liegt das **Tonende**;
    (3) in den 15 ms davor der früheste Sprung von mindestens dem
    20-fachen des mittleren Schritts der 20 ms davor = Ende der
    Ausblendung, ohne Sprung das Tonende.

    | Stelle | Ende der Ausblendung | Tonende | Stille |
    |---|---|---|---|
    | 02x06, 24238, Wegwerf-Skript (ffmpeg) | 46536704 | 46537178 | 522 |
    | dieselbe Stelle über den Programmweg | 46536704 | 46537178 | 522 |
    | erzeugte Tonprobe, harter Schnitt bei 480144 (5.1 und Stereo) | 480401 | 480401 | 48 |

    AC3 verschmiert einen harten Schnitt über einen Block: die dekodierte
    Tonprobe hat keinen Sprung, ihr Ton endet 257 Samples hinter dem
    Schnitt.
  - **Verworfen (gemessen):** „größter Sprung irgendwo in den drei
    Frames" fand an der Tonprobe nichts und hielt einen Einsatz nach einer
    leisen Stelle für einen Sprung; „Sample-Position des größten
    Pegelabfalls" lag 13–16 ms hinter dem Schnitt der Tonprobe.
  - **Messung am Haltepunkt (24238, 20 ms, Programmweg):** reparierte
    Frames 30296–30297; größter Sprung am Abbruch 0,1193 im Original,
    0,0001 repariert. An den Tonproben: vor der Blende höchstens 0,0003
    Abweichung, in der Stille höchstens 0,0004, Pegelverhältnis in der
    Mitte der Blende 0,50.
  - **Marker-Arten:** der Scan gibt die Form weiter, die er schon kannte:
    `LastingStop` („Ton bricht ab", Ausblend-Reparatur) und `Hole` („Loch
    im Ton", keine Reparatur); `AbruptStop` bleibt für Projekte vom
    2026-10-04/05. 02x06: 969,5 s Abbruch, 3099,7 s und 3468,2 s Loch.
  - **Dialog:** zweite Ansicht für die Ausblendung (Ende in 1-ms-Schritten
    innerhalb der Marker-Frames, Länge); findet die Suche nichts, steht
    das Feld auf dem Anfang des mittleren Frames und ein Hinweis erscheint.
  - **Projektdatei:** `<FadeEnd>`, `<FadeLength>`, `<Silence>`; die
    Reparaturart wird beim Laden ausgewertet (unbekannte Art oder
    unpassende Werte → Eintrag deaktiviert). Spuren tauschen/entfernen
    kopiert den Eintrag, statt ihn neu zu bauen.
  - **Harnesses:** `test_audiorepair` (Kurve, Suche, Bau, Modus `--fade`),
    `test_anomalyscan`, `gate_anomaly_real.sh` (Art je Stelle),
    `test_audiorepair_persist`, `test_repairdialog_model`,
    `test_marker_delete_repair`, `test_audiorepair_cut`.

- **Tonanomalie-Scan: LFE-Grenze und Abbruch-Suche** → **DONE (2026-10-04,
  Zweig `feature/anomaly-stop-search`)**. Spec und Plan (nicht im Repo):
  `docs/superpowers/{specs,plans}/2026-10-04-audio-anomaly-stop-search*`.
  - **Umbau:** `TTAudioAnomalyScanTask::evaluate()` verwirft LFE-Funde über
    15 AC3-Rahmen (0,48 s; die Störung hat 8 Rahmen, die fünf falschen Funde
    23 und mehr). Neue reine Funktion `evaluateStops()`: `collectFrameStats`
    hält je Rahmen die Leistung von sechs 256er-Blöcken (alle Kanäle außer
    LFE addiert) und die Kanalzahl fest; gemeldet wird ein Abfall von den
    drei Blöcken vor einer Grenze zu den zwei danach, Pegel davor über
    −35 dBFS. Zwei Formen: **Loch** (einer der sechs Blöcke ab der Grenze
    erreicht wieder den Pegel davor minus 10 dB) zählt ab 45 dB,
    **bleibender Abbruch** ab 30 dB. Ereignisse innerhalb von 19 Blöcken
    sind eines; ein Abbruch, nach dem bis zum Spurende nur Stille
    (< −80 dBFS) folgt, ist das von `ttcut-demux` angehängte Ende. Marker
    beider Suchen tragen eine Kanalmaske (`TTStreamPoint::audioChannelMask`,
    `<AudioChannels>` in der Projektdatei); der Reparaturdialog wählt sie
    vor.
  - **Messung im Scan-eigenen Pfad** (`tools/diag/gate_anomaly_real.sh`,
    drei frisch gedemuxte Aufnahmen). Die erste Fassung (drei Blöcke
    danach, 30 dB für alles) verfehlte auf 02x06 das Loch bei 3099,730 s
    (im 256er-Raster nur zwei volle Blöcke lang, größter Abfall 10,1 dB)
    und meldete zusätzlich 74,560 s. Ohne Kompression dekodiert
    (`drc_scale` 0): dieselben Stellen, höchstens 0,3 dB Unterschied. Zwei
    Blöcke danach, 30 dB für alles, Urteile des Anwenders vom 2026-10-04:

    | Stelle | Bild | Form | Abfall | Urteil |
    |---|---|---|---|---|
    | 144,699 s | 3617 | Loch, 2 Blöcke | 31,1 dB | „OK" |
    | 969,525 s | 24238 | bleibender Abbruch | 32,4 dB | Knacks, bestätigt |
    | 2360,949 s | 59024 | Loch, 2 Blöcke | 31,8 dB | „OK" |
    | 2579,115 s | 64477 | Loch, 3 Blöcke | 40,8 dB | unauffällig |
    | 3099,733 s | 77493 | Loch, 2 Blöcke | 51,9 dB | leiser Knacks, bestätigt |
    | 3468,171 s | Werbeblock | Loch, 3 Blöcke | 45,4 dB | nicht beurteilt |
    | 74,576 s | 1864 | Lücke von 70 ms | 29,3 dB (30,6 mit 3 Blöcken) | „nichts Ungewöhnliches" |

    Endstand mit den zwei Formen: 02x06 LFE-Fund nur 63894–63901, Abbrüche
    969,504 / 3099,712 / 3468,160 s; 05x08 und 05x05 nichts.
  - **Was gehört von nicht gehört trennt** (02x06, Schnipsel durch Abzählen
    der Sync-Rahmen geschnitten, gegen die Pegel des Scans geprüft):
    Frequenzverteilung nicht (77493 und 64477 beide mittenbetont, Bass und
    Höhen rund −20 dB); Länge nicht (alle fünf Löcher rund 17 ms, beidseitig
    hart); Sprunghöhe an der Kante nicht. Je Kanal: alle vier 5.1-Löcher
    sind im Center rund 50 dB tief; bei 77493 sind im Loch alle Kanäle
    still (−98…−100 dBFS), bei 3617, 59024 und 64477 spielen mindestens
    zwei andere Kanäle weiter (−53…−69 dBFS). Der Gesamtabfall misst also,
    ob neben dem Center etwas weiterspielt. 24238: Wellenform am Scheitel
    einer Bass-Schwingung abgeschnitten. 1864: natürlich ausklingender
    Zischlaut, kein Sprung.
  - **Zweite Tonspur:** alle fünf Löcher gibt es nur in der AC3-Spur, die
    MP2-Spur spielt durch (Pegeländerung −4,8…+1,6 dB); 24238 und 1864
    stehen in beiden Spuren. MP2 liegt an allen sieben Stellen 8,6 ms gegen
    AC3 versetzt, Kreuzkorrelation 0,97–0,99.
  - **Widerlegt: „VDR oder `ttcut-demux` erzeugt die Löcher"** (Vermutung
    des Anwenders). Eigener TS/PES-Leser auf der VDR-Aufnahme (`00001.ts`,
    PID 0x203): die 21 AC3-Rahmen um jede der sieben Stellen stehen
    bytegleich in Aufnahme und gedemuxter Spur (fester Versatz 24 414 Byte
    über die ganze Datei), 0 Continuity-Fehler, 0 Fehlermarkierungen,
    Rahmen-Prüfsummen gültig (Gegenprobe mit gekipptem Byte schlägt an). Die
    Löcher sind so kodiert empfangen worden.
  - **Sichttest des Anwenders (2026-10-05, 02x06 frisch geöffnet):** nur die
    vier erwarteten Marker. Reparatur am Abbruch-Marker bei Bild 24237 und
    am Loch bei 77492, jeweils Original gegen Repariert: kein echter
    Unterschied zu hören (am Loch nimmt er den Fehler schon im Original
    fast nicht wahr). Gemessen (`test_audiorepair <ac3> 30296 30298 63`,
    beide Fassungen dekodiert): die Reparatur greift (−110 dBFS von 5 bis
    90 ms des Bereichs), blendet aber in rund 5 ms von −14 dBFS aus — ein
    fast ebenso harter Abbruch, 52 ms früher. Folge: für
    „Ton bricht ab"-Marker wird keine neue Reparatur angeboten
    (`TTStreamPoint::offersNewAudioRepair`, Markerart als `<AnomalyKind>`
    in der Projektdatei); offene Wege dazu in `TODO.md`. Geprüft in
    `test_marker_delete_repair` (Fall 5).
  - **Prüfung:** `test_anomalyscan` (Fälle A2, S1–S14, Tonproben
    `make_anomaly_sample.sh <out> 0.2` und `make_stop_sample.sh` in 5.1 und
    2.0), `test_repairdialog_model` (Fall 7), `test_audiorepair_persist`
    (`<AudioChannels>`), `gate_anomaly_real.sh` für echte Aufnahmen.
    Pegel um eine Stelle: `test_anomalyscan <ac3> 0 25 <sekunden…>`.
  - **Fallen:** `printf("%.3f")` schreibt unter de_DE ein Dezimalkomma
    (awk-Vergleich bricht) → `QString::number`. In einem
    `aevalsrc`-Ausdruck läuft `pow(10, -3*(t-30)/0.1)` vor t = 19,7 s auf
    unendlich, `0 * inf` ist NaN, die Spur war bis dorthin still →
    Exponent mit `max()` klemmen.
  - **Befunde vor dem Umbau, aus `TODO.md` übernommen: „Der Scan trennt
    gewollten Ton nicht von Störungen"** (gemessen 2026-10-04). Geprüft
    wurden vor dem Umbau nur LFE-Insel und Sprung im Center; das
    erfüllt jede Explosion in einem Film mit sonst stillem LFE.
    - Zählung über 14 AC3-Spuren (8 aus dem Korpus als Rohspur, 6 frisch
      gedemuxte Aufnahmen): 6 ohne 5.1; 3 mit 5.1, aber LFE zu oft aktiv (kein
      Urteil: The Rookie 07x12, 05x06 mit 98,8 %, 05x07 mit 98,9 % still);
      3 geeignet ohne Fund (ServusTV, The Rookie 07x11, 05x05); 2 geeignet
      mit je 3 Funden.
    - Sieben weitere Aufnahmen aus dem VDR-Archiv (unter 54 per Stichprobe
      an drei Stellen als 5.1 erkannt, dann voll gescannt): bei allen kein
      Urteil, LFE still in 46,5–97,5 % der 5.1-Rahmen (Ted, Navy CIS 23x15,
      UFOs ×2, Lola rennt, Tatort 2011x01, Good bye, Lenin!). Jede hat eine
      AC3-Spur, die zwischen 2.0 und 5.1 wechselt. Zusammen: von 15 Spuren
      mit 5.1 ist der Scan auf 5 anwendbar. 173 Comedy-Aufnahmen sind bis auf
      eine Stereo.
    - Der Fund auf 02x06 bei 0:34:04,8 ist eine echte Störung (Anwender,
      gehört 2026-10-04: bei Wiedergabe ab Videobild 51118 zu hören, ab 51121
      nicht mehr). Gemessen: harte Sprünge im Center über 84 ms
      (0:34:04,740–04,824), LFE-Puls von 19 ms. Es ist der einzige Fund, den
      der Scan an den Merkmalen der Störung selbst erkannt hat. Alle sechs
      Funde tragen Vertrauen 1,00.
    - Der Abspann-Fund auf 02x06 (0:16:09, bisher „Abspann-Knacks") ist
      falsch eingeordnet (Anwender, gehört 2026-10-04): der Scan meldet einen
      gewollten tiefen Ton (LFE um −20 dBFS, 509 ms). Die Störung ist ein
      Knacks an dessen Ende: Sprünge in Center und Rechts über 10 ms
      (969,515–969,524 s der gedemuxten Spur), dann fallen alle sechs Kanäle
      in 5 ms um 30–40 dB. Gegengeprüft: ab Videobild 24238 noch zu hören, ab
      24239 nicht mehr. Der gemeldete Bereich (736 ms) ist fast ganz gewollter
      Ton — eine Reparatur mit der Maske C+LFE hätte ihn entfernt. Eine
      Sprungfolge nur im Center 127 ms vor dem Ton (9,6 ms) hört der Anwender
      nicht als Störung.
    - Die übrigen vier sind gewollter Ton, jeweils vom Anwender am
      2026-10-04 geprüft: der dritte Fund auf 02x06 (1:04:24, ein tiefer Ton
      wie im Abspann) und alle drei auf 05x08 (Explosion 0:37:42, Schuss
      0:38:02, laute Szene 0:46:50).
    - Vorgabe des Anwenders: gesucht sind lokal eng begrenzte Ereignisse,
      keine Erhöhung der Lautstärke. Der Scan kennt keine Obergrenze für die
      Länge. Dauer des LFE über −30 dBFS je Fund: 21 ms (0:34), 512 ms
      (tiefer Ton im Abspann), 875 ms (Schuss), 1232 ms (tiefer Ton 1:04),
      1259 ms (laute Szene), 4320 ms (Explosion).
    - „Die übrigen Kanäle bleiben ruhig" trennt die Fälle nicht (Anstieg in
      L/R: 17–20 dB am Abspann-Fund, 6–7 dB an der lauten Szene).
    - Übersehene Störungen: unbekannt. Bekannt sind zwei echte Störungen aus
      einer Aufnahme, beide kürzer als 100 ms; nur eine hat einen LFE-Anteil.
      Belegbar ist bisher nur: Marker als Kandidat ausweisen, Vertrauen
      weglassen.
    - Einschätzung des Anwenders (2026-10-04): die Erkennung leistet so nicht,
      was gedacht war; vor jedem Umbau braucht es mehr echte Störungen.
    - **Versuch „Ton bricht schlagartig ab"** (2026-10-04, Wegwerf-Skripte
      außerhalb des Repos). Kennzahl: Pegel je Kanal (C, L, R, SL, SR) in
      5-ms-Schritten; er fällt vom 15-ms-Fenster davor zum 15-ms-Fenster
      danach um mindestens 30 dB, bei einem Ausgangspegel über −35 dBFS. Nur
      5.1-Abschnitte.
      - 02x06 (54 min Sendung): 8 Stellen. Urteile des Anwenders nach Gehör:
        Bild 24238 Knacks (Störung); 77493 sehr leiser Knacks, Marker; 81198
        Grenzfall; 9516, 22213, 64477, 46172 und 56313 unauffällig (56313
        zuerst als „anhören" eingestuft, beim zweiten Hören nichts). Sieben
        der acht schlagen im Center an; 46172 nur in SL
        und SR: dort liegt ein 20 ms langer Tonfetzen bei −33 dBFS in sonst
        stillen Rückkanälen, der Center läuft unverändert weiter.
      - Fünf der acht (9516, 22213, 64477, 77493, 81198) sind Löcher von
        16,8–17,0 ms: der Ton fällt mitten in der Schwingung in allen Kanälen
        auf null und setzt schlagartig wieder ein, an beliebiger Stelle im
        AC3-Rahmen. Was die hörbaren von den unhörbaren Löchern trennt, ist
        offen (Sprunghöhe am Rand und Pegel davor ordnen die fünf nicht).
      - 05x08 und 05x05: keine einzige Stelle — auch nicht an Explosion,
        Schuss und lauter Szene, die der LFE-Scan meldet. Ob dort Störungen
        dieser Art übersehen werden, ist unbekannt.
      - Die Störung bei 0:34 findet diese Kennzahl nicht (kein Abbruch,
        sondern rechteckige Blöcke von je etwa 5 ms).
      - Variante „alle Kanäle zusammen" (Leistung der fünf Hauptkanäle
        addiert, sonst gleich): auf 02x06 bleiben 3 der 8 Stellen — 24238
        (Störung), 77493 (leiser Knacks), 64477 (unauffällig); verloren geht
        nur der Grenzfall 81198, die vier übrigen unauffälligen Stellen
        fallen weg. Auf 05x08 keine Stelle. Der Anwender zieht diese Variante
        vor, auch weil sie für jede Kanalzahl passt (Mono bis 7.1).
      - Beide Varianten melden auf 05x05 genau eine Stelle: den Übergang in
        die Stille, die `ttcut-demux` am Ende anhängt (704 ms). Ein Einbau
        muss das angehängte Ende ausnehmen.
      - Über ganze Spuren samt Werbung („alle zusammen"): 02x06 4 Stellen
        in 66 min, 05x08 keine in 70 min; auf zwei MP2-Stereospuren (Comedy
        Central, Korpus „Audio-Burst-Beispiele") 3 in 57 min und 4 in 54 min
        — dort von niemandem gehört. Schlagartige *Einsätze* sind dagegen
        häufig (76 bis 167 je Spur) und taugen nicht als Merkmal.
      - Mit der Burst-Erkennung am Schnittrand hat die Kennzahl nichts zu
        tun: an beiden Korpus-Fällen mit hörbarem Werbe-Knall am Cut-Out
        (Schnittgrenzen 2547,80 s und 2374,6 s) meldet sie nichts. Dort
        *setzt* der Werbeton 75–80 ms vor der Grenze ein und läuft über sie
        hinaus; den Abbruch erzeugt erst der Schnitt. Im 5-ms-Pegelverlauf ist
        der Einsatz deutlich zu sehen (Anstieg um 20–30 dB) — ein möglicher
        Ansatz für die im Known-Limitations-Eintrag beschriebene Schwäche der
        Burst-Erkennung, nicht untersucht.
      - Klarstellung des Anwenders (2026-10-04): gesucht sind **Ausreißer in
        Richtung laut**, nicht Abbrüche. Die Abbruch-Suche deckt das nicht
        ab (die Störung bei 0:34 ist kein Abbruch); eine Entscheidung, den
        LFE-Scan zu ersetzen, steht deshalb nicht.
    - **Versuch „kurzer Ausreißer nach laut"** (2026-10-04, Wegwerf-Skripte).
      Kennzahl je Kanal: Pegel je 5 ms liegt um X dB über dem üblichen Pegel
      (Median) der 200 ms davor UND der 200 ms danach; nur Ereignisse bis
      100 ms, Pegel über −40 dBFS.
      - 02x06 (Sendung), X = 30 dB: 4 Stellen — die Störung bei 0:34 mit dem
        höchsten Wert (LFE, 46 dB), dazu Bild 36289 (LFE), 58858 und 65480
        (Center), vom Anwender gehört: alle drei unauffällig. Eine von vier
        Meldungen berechtigt; Urteil des Anwenders: die Prüfung taugt so
        nicht. Die beiden tiefen Töne und die Löcher werden nicht gemeldet.
      - 05x08, X = 30 dB: 7 Stellen, keine davon Explosion, Schuss oder laute
        Szene; fünf liegen dicht beieinander im Center bei 0:37:38–0:37:41.
        Nicht gehört.
      - Der Knacks im Abspann und der leise Knacks bei 77493 sind nach dieser
        Kennzahl keine Ausreißer nach laut (Pegel dort nicht über der
        Umgebung); sie findet nur die Abbruch-Suche.
      - Stand je Kennzahl auf 02x06 (bestätigte Störungen: 0:34, Knacks im
        Abspann 24238, leiser Knacks 77493): LFE-Scan mit Längengrenze 0,5 s
        1 Meldung, 1 echt (0:34); Abbruch-Suche über alle Kanäle 3 Meldungen,
        2 echt (24238, 77493); Ausreißer nach laut je Kanal 4 Meldungen,
        1 echt (0:34). Keine einzelne Kennzahl findet alle drei.
      - Fremde Verfahren, am Center von 02x06 gemessen (2026-10-04): der
        Knacks-Entferner von ffmpeg (`adeclick`, Vorgaben) verändert 3992
        Stellen der Sendung, die Knackse 24238 und 77493 gleichauf mit
        unauffälligen Stellen. Drei Sucher aus Essentia (MTG, AGPL-3.0,
        `src/algorithms/audioproblems/`), als eigener Nachbau mit ihren
        Vorgabewerten — Treue zum Original nicht geprüft: der
        DiscontinuityDetector meldet keine unserer Stellen (170 andere), der
        ClickDetector meldet 490 Stellen, vorn zwei unauffällige Löcher
        (22213, 64477), 77493 auf Rang 8, die Störung bei 0:34 gar nicht; der
        NoiseBurstDetector meldet über 7000 Stellen. Ein Python-Paket von
        Essentia gibt es für Python 3.14 nicht.
      - Nicht trennscharf (gleicher Tag): dieselbe Kennzahl auf allen Kanälen
        zusammen (Störung 0:34 bei 15 dB, 169 Stellen gleichauf) und auf der
        Änderung von Sample zu Sample (24 dB, rund 100 gleichauf); Sprunghöhe
        gegen die übliche Bewegung davor und danach (Tausende Stellen).
    - Weitere Urteile des Anwenders auf 02x06 (2026-10-04): Bild 67561
      Störung, anhören (Einsatz mit kleiner Kerbe 6 ms davor; von keiner
      Kennzahl gezielt gefunden); 90068 und 59056 normale Einsätze.
    - Kennzahlen, die nicht trennen (gleicher Versuch): Vorhersagefehler je
      43-ms-Block (Knacks Rang 5, Störung 0:34 Rang 206 von 4925; vorn liegen
      Einsätze aus der Stille) und stehender Sprung zwischen zwei Samples
      (Knacks Rang 1, Störung 0:34 unter mehr als 100 gleich hohen).

- **Neu kodierte AC3-Rahmen passen zu ihren kopierten Nachbarn** → **DONE
  (2026-10-02, Zweig `fix/ac3-reencode-alignment`)**. Betraf Tonreparatur
  und acmod-Normalisierung. Gemessen an einer DVB-Aufnahme (448 kbit/s,
  `dialnorm` −23, mit Kompressionswörtern) und an erzeugtem Material.
  - **Vorher** (32 reparierte Rahmen, Vergleich je Rahmen und Kanal gegen
    die Quelle): Ton 256 Samples zu spät (Verzögerung des AC3-Encoders,
    Kreuzkorrelation 1,0); am Anfang ein Einbruch, am Ende fehlten 256
    Samples, die Ausblendung der maskierten Kanäle lag 256 Samples zu
    spät, die Einblendung fiel weg; `dialnorm` −31 statt −23 (+8,0 dB bei
    Abspielern, die `dialnorm` anwenden — nachgestellt mit
    `-target_level -31`); Kompression fest im Ton (+1,2…+1,7 dB ohne
    Kompression im Abspieler, also in mpv und der Vorschau); weitere
    Kopffelder auf Encoder-Vorgabe.
  - **Entscheide des Anwenders:** alle drei beheben; ohne Kompression
    dekodieren (`drc_scale` 0), weil der Encoder keine Kompressionswörter
    schreiben kann; alle Kopffelder übernehmen.
  - **Umbau:** eine Einheit `TTAc3Reencoder` für beide Stellen (vorher zwei
    Ketten Dekodieren → Umkanalieren → Kodieren). Ausrichtung: je Lauf
    1280 Null-Samples Vorlauf, erstes Paket verwerfen, 256 Samples Vorgriff
    auf den Folgerahmen. Der Schnitt hält einen Rahmen zurück, bis sein
    Ersatz fertig ist; scheitert das Neu-Kodieren, geht der Originalrahmen
    hinaus (vorher: Lücke).
  - **Nachher**, Gate `ac3_reencode` (63 Prüfungen, davon 24 auf dem alten
    Stand rot): Versatz 0; Ränder 34 und 42 dB unter dem Signal; Blenden an
    der Bereichsgrenze; Kopffelder gleich. Echte Aufnahme
    (`gate_ac3_reencode_real.sh`): Versatz −256 → 0; Pegel ohne Kompression
    2,40 → 0,08 dB (5.1) und 5,44 → 0,00 dB (Stereo); Kopffelder gleich.
    Unveränderte Pfade: Schnitt-Identität auf fünf Fixtures gleich,
    `test_audiocutter_paths` Stream-Kopie/Tabelle/Abbruch byte-gleich.
  - **Kopffeld-Regel:** ein Feld wird nur übernommen, wenn es im Layout des
    Quellrahmens etwas bedeutet — echte Stereo-Rahmen tragen erweiterte
    Mischpegel (`xbsi1`) mit lauter Nullen, die als „Center +3 dB" gelesen
    würden.
  - Fallen: (1) Codec-Optionen als Zeichenketten scheitern unter deutscher
    Zahlen-Locale — `"0.707"` liest `strtod` als 0, der Encoder öffnet
    nicht; das Gate (Fall L1) fand es, jetzt `av_opt_set_double`.
    (2) Der AC3-Decoder füllt Mantissen ohne Bits mit Rauschen aus einem
    laufenden Generator: gleiche Rahmen dekodieren je nach Vorgeschichte
    10–17 dB unter dem Signal verschieden; für Vergleiche `cons_noisegen`.
    (3) Rosa Rauschen über die volle Bandbreite kodiert bei 448 kbit/s so
    schlecht (Fehler 12 dB unter dem Signal), dass keine Naht messbar ist;
    das Gate nimmt es bei 1,5 kHz tiefpassgefiltert. (4) Prüfmeldungen der
    Form `check(f(&err), "…" + err)` lesen `err` vor dem Aufruf.
  - **Widerlegt: „der acmod-Pfad braucht einen Decoder-Warmlauf".** Die
    Spec führte den kalten Decoder-Start am Laufanfang als vierte Abweichung
    (aus dem Code gelesen). Gemessen: Der Sprung an einen Segmentanfang auf
    dem Rahmenraster landet genau auf dem ersten Rahmen, der Decoder startet
    dort also weiterhin kalt — und das Ersatzpaket ist trotzdem dasselbe:
    erzeugtes Material 4 von 4 byte-gleich, DVB-Aufnahme an 12 Rahmen mit
    kurzem Block 11 byte-gleich, Fehler der ersten 256 Samples in allen 16
    Fällen gleich. Ein kalt dekodierter Rahmenanfang ist genau der Anteil
    des Signals, den der erste Block des Encoders sieht. Kein Umbau; die
    Kommentare sagen jetzt, was gemessen ist.

- **Audit-Lauf 11: Lese-Hypothesen der Karte `audio-es-input.md`** → **DONE
  (2026-09-26, Zweig `cleanup/code-audit-run11`)**. Gemessen mit einer
  Wegwerf-Sonde (Typerkennung, Kopfliste, `planAudioCut` + `TTAudioCutter::cut`,
  Worker-Marker) auf synthetischem ffmpeg-Material, bevor gebaut wurde.
  - **H1** 44,1-kHz-Raster: Kopf 0 = 26,083 ms (626 Byte, ohne Padding),
    richtig 26,122 ms. Nicht der vermutete Fehler proportional zur Länge,
    sondern ~20 ms pro behaltenem Segment: 10 Segmente über 1 h → 3044,937 s
    Ton für 3045,135 s Video (−198 ms), Plan/Drift-Spalte −10 ms; 48 kHz
    +9 ms wie geplant. Jetzt `frame_time` = Samples / Abtastrate (MPEG und
    AC3) → +11 ms, Plan = Ergebnis.
  - **H5** MPEG-2/2.5 Layer I/II mit halber Rahmenlänge: 24-kHz-MP2 wurde
    dadurch schon bei der Erkennung abgelehnt (nicht, wie vermutet, eine
    falsche Liste). Jetzt Samples je Layer nach Norm.
  - **H3** ungültiger MPEG-Kopf bei 2:00 → Liste endete dort (5000 von
    25 000), Längenspalte 1:59,976. Der Schnitt (libav) war nicht betroffen.
    Jetzt überspringen + eine Sammelwarnung; 2498 von 2500 (ein Rahmen geht
    beim Neuaufsetzen zusätzlich verloren).
  - **H2** breiter als vermutet: `.eac3`, `.aac`, `.m4a` werden sauber als
    „Unsupported audio type“ abgelehnt, aber Dialog (dazu `.dts`) und
    automatische Suche (`.aac`) boten sie an; CLAUDE.md nannte `.aac` als
    Eingabe. User-Entscheid: angleichen, `TTAVTypes::readableAudioSuffixes`
    (mpa, mp2, mp3, ac3) als eine Liste für beide; AAC/E-AC3/DTS als TODO.
  - **H4** Tonwechsel-Marker: 3 Extra-Bilder davor → 3 Bilder zu früh (751
    statt 754); 44,1-kHz-AC3 → 48,8 s zu früh bei 10:00 (13 782 statt
    15 002). Stille-Marker ignorierten Extra-Bilder ebenso. User-Entscheid:
    beide über `videoFrameForTime`. Dabei gefunden: `abs_frame_time` als
    `float`-Summe lag nach 10 min bei 34,83-ms-Rahmen 80 ms daneben → `double`.
  - **H6** (Verträglichkeit nur am ersten Rahmen) nur im Code belegt, per
    User-Entscheid belassen; steht als Vertrag in der Karte.
  - Gate `audio_es_input` (15 Prüfungen, Material per ffmpeg): auf dem alten
    Stand 7 von 13 rot (die 48-kHz-Kontrollen grün); die H4-Prüfungen per
    Gegenprobe mit den alten Formeln rot (15 000 / 13 782 / 500).
  - Umbau (118 nie beurteilte Kandidaten, fast alles cppcheck-Stil im alten
    TTCut-Code): C1 tote Felder/Funktionen, C2 mechanisch (`override`,
    `explicit`, Initialisierung, Casts, `const`), C3 `streamLengthTime` und
    die Ratentexte in die Basisklassen, C4 (aus dem Neuscan) statisches
    `parseAudioHeader` statt Wegwerf-Stream je Sync-Kandidat. Gate für jeden
    Batch: Ausgabe aller Kopfwerte und -texte auf neun Dateien (tux_test.ac3,
    MP2 48/44,1/24 kHz, AC3 48/44,1 kHz, kaputter MP2- und AC3-Kopf, MP3)
    vorher/nachher gleich. 97 umgebaut, 19 + 5 deliberate, 4 → neues P10
    (gemeinsamer Kopflisten-Lauf). Store
    `docs/code-audit/build-verdicts-2026-09-26-run11.py`.
  - Messfalle: Sonde ohne ihren CMake-Eintrag gebaut → alte Binärdatei, das
    „gleich“ war wertlos; der Vergleich prüft seitdem, ob die Sonde neuer
    ist als die Quellen.

- **Audit-Lauf 10: Lese-Hypothesen der Karte `audio-repair.md`** → **DONE
  (2026-09-26, Zweig `cleanup/code-audit-run10`)**. Gemessen mit Wegwerf-Sonden
  (Tux H.264 + `tux_test.ac3`) und im echten Hauptfenster, bevor gebaut wurde.
  - **H1** Reparatur über eine Vorschau-Fenstergrenze: `preview_001.mkv` ohne
    Tonspur, Grund nur im Log; der Endschnitt mit derselben Reparatur gelang.
    User-Entscheid: überall lockern. Eine Reparatur darf über ihre Fenster
    hinausragen (der Schnitt schreibt nur Rahmen im Fenster); nur Fenster mit
    verschiedenem Ziel-acmod lassen die Spur scheitern, mit neuer Meldung.
    Gate `repair_window_edge` (Clip behält Ton; Schnittkante durch die
    Reparatur ersetzt genau die geschriebenen Rahmen 150–157), dazu
    `audiorepair_cut` (gleiche Ziele → Erfolg, 5.1 + Stereo → neue Meldung).
  - **H2** gelöschter Marker: danach 0 Marker, gespeichertes Projekt 1×
    `<Repair>`, 0× `<StreamPoint>` — Reparatur unsichtbar, weiter angewandt.
    User-Entscheid: Rückfrage, dann beides entfernen (auch „Alle löschen“).
    `TTAudioRepairDialog::repairIndexForMarker` ist jetzt die eine Verbindung
    Marker ↔ Reparatur. Gate `marker_delete_repair`.
  - **H3** `accept` prüfte nur Ende ≥ Anfang. Jetzt: mindestens ein Kanal und
    ein Probe-Bau der Tabelle in der Quell-Belegung; Fehler → Meldung, Dialog
    bleibt offen. Dabei fiel auf, dass die Fälle 1/2 von `repairdialog_model`
    selbst eine nie baubare C+LFE-Reparatur über den Wechsel 938/939 speicherten.
  - **H4** `videoFrameForTime` nach zwei Runden abgebrochen: bei fünf
    Extra-Bildern in Folge Marker auf 103 statt 106. Jetzt bis stabil
    (höchstens Listengröße). Gate `anomalyscan` (drei neue Fälle).
  - **H8 (neu beim Bauen des H3-Gates)** `buildRepairTable` kodierte mit der
    Bitrate des ersten Rahmens; `tux_test.ac3` wechselt Stereo 192 / 5.1
    384 kbit/s (Rahmen 0–938, 939–1877, 1878–2972, 2973–3754) → jede Reparatur
    in einem Block anderer Bitrate scheiterte mit „encoded replacement frame
    size mismatch“. Jetzt Bitrate aus der Rahmengröße (`bytes · 8 · rate /
    1536`). Gate `audiorepair` (zwei 5.1-Fälle, auf altem Stand rot).
  - Nicht behoben: **H5** (Probehören gegen Schnitt bei abweichendem
    Ziel-acmod) nicht gemessen, fehlendes Material; **H6** (Lade-Prüfung setzt
    CBR über die ganze Datei voraus) auf echtem Material nicht aufgetreten
    (140 654 Pakete, alle 1792 Byte); **H7** (Rahmennummer aus der Paketzeit)
    widerlegt — Test- und echtes Material beginnen bei PTS 0, ohne Lücken.
  - Umbau C1–C3 (51 nie beurteilte Kandidaten: 17 umgebaut, 4 → P9,
    28 deliberate, 2 Konventionsdateien in die Ausnahmeliste): Paket-Helfer
    von `TTAudioCutter` `static`, gemeinsamer Schreibschritt
    `writeOnOutputTimeline` (`test_audiocutter_paths` byteidentisch);
    `buildRepairTable` mit einem `qScopeGuard` (313 → 258 Zeilen, Komplexität
    95 → 83; zehn Fälle vorher/nachher gleiche Tabellen-MD5 und Fehlertexte).
    Store `docs/code-audit/build-verdicts-2026-09-26-run10.py`.
  - Jeder Fix: Gate auf dem alten Stand rot, auf dem neuen grün.
  - Messfalle: `run-gates --no-build` nach einem Stash-A/B führt die ALTE
    Binärdatei aus — das Ziel neu bauen.

- **Doppelte Mehrheits-acmod-Logik** → **ERLEDIGT** (2026-09-11, Branch
  `refactor/acmod-majority-shared`)
  - Zwei Implementierungen derselben Mehrheitsauswahl: `TTAudioCutter::
    analyzeAcmod()` (Syncword-Dateiscan ab Byte 0 je Segment, fest 32 ms/
    Frame, Ziel-acmod der Normalisierung) und `TTCutTreeView::
    updateAcmodIcon()` (Header-Liste, echtes `frame_time`, letzte 100 Frames
    nur ab 200 Frames Segmentlänge; Hinweis-Spalte). Jetzt eine Funktion
    `ttAnalyzeAcmodWindow()` in `avstream/ttac3acmod.{h,cpp}` auf der
    Header-Liste für beide; der Dateiscan ist entfernt.
  - **Zwei Semantik-Entscheidungen, beide gemessen:** Fensterende
    `floor(cutOut/dur) − 1` wie der Dateiscan (ein Frame mehr kippt in
    [16,11 s, 22,11 s) eine 94:93-Mehrheit in ein Unentschieden); Stichprobe
    erste + letzte 100 Frames, jeder Frame einmal (Fenster unter 200 Frames
    ganz).
  - **Fehler im alten Dateiscan gefunden:** bei Fenstern unter 100 Frames
    begann seine Cut-Out-Stichprobe vor dem Cut-In — „cutInAcmod" war der
    Frame `cutOut − 100`, die Mehrheit zählte Frames außerhalb des Fensters
    (mixed5.ac3, [8,41 s, 8,91 s) mitten im 5.1-Lauf: `in=2`). Die neue
    Funktion liefert dort 7/7/7. Für die Normalisierung hieß das: ein
    kurzes Segment konnte auf den acmod seiner Umgebung statt seines
    eigenen Inhalts normalisiert werden.
  - Tree-View: `burstHint()`/`acmodHint()` liefern `{Text, Tooltip}`,
    `updateHintColumn()` komponiert (Burst zuerst, „ + ", Warn-Icon bei
    Burst, Info-Icon bei reinem Formatwechsel) und schreibt die Zelle
    einmal; kein Rücklesen aus dem Widget mehr.
  - Gates: `tools/diag/test_acmod_majority` (alter Dateiscan als Referenz im
    Harness; synthetisches AC3 mit fünf acmod-Läufen, 768 Fenster, davon 520
    ab 100 Frames verglichen: **0 Abweichungen** in main/in/out; kurze
    Fenster ausgewiesen und die Referenz dort als falsch belegt);
    `gate_cut_identity.sh` fünf Fixtures **byte-identisch**; Vollbau und
    diag-Ziele sauber. Die Hinweis-Spalte selbst ist nicht per Harness
    geprüft (Bau + Sichtung der Komposition).
  - Rezept für das Material: fünf `ffmpeg -f lavfi sine … -c:a ac3 -b:a 448k`
    Stücke (stereo 8 s, 5.1 4 s, stereo 6 s, 5.1 3 s, stereo 9 s) als ES
    konkateniert (`2x250,7x125,2x188,7x94,2x282` Frames).

- **`TTAudioCutter::cut` stürzte bei wechselnden Ziel-acmods zwischen
  Segmenten ab** → **GELÖST (2026-09-05)**. Gefunden beim Bau des Gates
  `tools/diag/test_audiocutter_paths` (Code-Audit Batch E): mit
  `normalizeAcmod` und `targetAcmods = {2, 2, 7}` auf einer
  Stereo/5.1/Stereo-Quelle SIGSEGV in `swr_convert`. Ursache: Encoder und
  Resampler wurden beim ersten umzukodierenden Frame angelegt (Ziel-Layout
  bzw. Eingangs-Layout dieses Frames) und für den ganzen Lauf behalten; ein
  späteres Segment mit anderem Ziel schob Stereo-Frames durch einen
  Resampler mit sechs Eingangsebenen. Fix: `ensureAc3Codecs` legt den
  Encoder neu an, wenn sich das Ziel-Layout ändert; `writeReencodedPacket`
  den Resampler, wenn Layout, Format oder Rate des dekodierten Frames von
  der eingerichteten Signatur abweichen. Beleg: Harness-Lauf B3 (`{2,2,7}`)
  läuft durch, acmod-Folge der Ausgabe `2x264,7x139` (Segmente 1+2 stereo,
  Segment 3 5.1, Zahlen passen zu Lauf A); die fünf anderen Läufe sind
  byteidentisch zum Stand vor dem Fix; `gate_cut_identity.sh` identisch.

- **Toter Audio-Schnittpfad über `TTAVStream::cut()`** → **ENTFERNT
  (Dead-Code-Audit 2026-09-02)**. Fund vom 2026-08-31 beim
  Randmeldungs-Vorhaben: `TTMPEGAudioStream::cut()` und
  `TTAC3AudioStream::cut()` überschrieben die rein virtuelle
  `TTAVStream::cut()` und riefen als einzige `copySegment()` auf, aufgerufen
  wurde aber keine der beiden. Hierarchie-Trace im Audit: vier
  `cut(...)`-Aufrufstellen (`ttmpeg2videostream.cpp`, `ttcutvideotask.cpp`,
  `ttavdata.cpp` für Untertitel, Harness `test_mpeg2_cutout.cpp`) mit den
  statischen Empfängertypen `TTMpeg2VideoStream*`, `TTVideoStream*` und
  `TTSubtitleStream*`; Audio hängt in einem getrennten Teilbaum unter
  `TTAVStream` und ist über keinen davon erreichbar. Der Audio-Schnitt läuft
  seit dem libav-Umbau über `TTFFmpegWrapper::cutAudioStream()`.
  - Umbau: `cut()` ist aus `TTAVStream` heraus und als rein virtuelle
    Methode in `TTVideoStream` und `TTSubtitleStream` gewandert; die
    Audioklassen bleiben ohne `cut()` instanziierbar. `copySegment()` bleibt
    (Aufrufer `TTMpeg2VideoStream::checkIFrameSequence()`).
  - Mitgenommener Hinweis: `copySegment()` wertet den Rückgabewert von
    `readByte()` nicht aus und schreibt immer die volle angeforderte Länge.
    Über den verbliebenen Video-Aufruf unerreichbar (beide Adressen sind
    Header-Offsets aus der Liste und liegen per Konstruktion in der Datei);
    über den toten Audio-Weg wäre es ein echter Defekt gewesen.

- **Burst-Erkennung: behobene Defekte** → **DONE** (Detailtexte 2026-08-23 aus
  `docs/code-map/burst-detection.md` hierher verschoben — die Map führt nur noch
  den aktuellen Zustand)

  - **Absoluter statt kontextrelativer Filter** (`48cf828`, empirisch belegt
    2026-07-04): Der frühere ABSOLUTE Filter (Default −30) verwarf reale
    DVB-Bursts (−37,5/−36,5/−27,3 dB bei −79…−87 dB Kontext = 50-dB-Sprung),
    die Skala war kontraintuitiv (−1 = unempfindlichste Stellung), und es gab
    keinen Listen-Refresh bei Threshold-Änderung. Alle drei durch
    kontextrelativen Filter + `refreshBurstIcons` ersetzt; alter Key
    `BurstThresholdDb/` im Orphan-Cleanup.

  - **acmod-Zusatz ging nach dem Settings-Dialog verloren** (`666ed08`):
    `refreshBurstIcons()` rief `updateAcmodIcon` nicht → der acmod-Zusatz in
    Spalte 5 verschwand nach jedem Schließen des Settings-Dialogs (auch bei
    „Abbrechen"), bis der Cut neu angelegt/aktualisiert wurde. GUI-verifiziert
    mit einem Cut über beide acmod-Wechsel von `TEST_deu.ac3` (2075/15624),
    bewusst ohne Burst an den Grenzen: Spalte 5 trug nur „AC3 start+end" und
    wurde komplett leer. Behoben durch `updateHintColumn()` als einzigen Eingang.

  - **Doppelte Relativschwelle** (`a7d1c0e`): `applyBurstDeltaFilter` prüfte die
    Relativschwelle ein zweites Mal, die der Detektor bereits hartcodiert
    (20 dB) enthielt — ein Filter kann nur abweisen, also war jeder Wert < 20
    wirkungslos. Schwelle seither Parameter im Detektor, der Nachfilter entfiel.

  - **Burst-Darstellung im Preview-Dialog dreifach offen codiert**
    (`80a8460f`/`7310407d`): die Beschriftung des Shift-Knopfs stand an drei
    Stellen, sein Icon dagegen nur im Konstruktor — ein Cut-**In**-Burst zeigte
    deshalb „1 Frame" neben einem **Links**-Pfeil. Ebenso stand derselbe
    Stylesheet-String dreimal, plus ein Farb-Reset, der nur eine frühere grüne
    Meldung rückgängig machte. Seither besitzt `configureBurstShiftButton(isCutOut)`
    Beschriftung, Icon und Tooltip.

  - **Final-Warndialog doppelt** (`27f8f29`): audio-only-Pfad und Normalpfad
    waren nahezu identisch; beide seither in `confirmBurstWarnings()`
    konsolidiert, mit GUI/headless-Verzweigung über `mNonInteractive`.

  - **Tote Felder `AcmodInfo::cutInChangeTime`/`cutOutChangeTime`** (2026-07-12,
    `f4d4e66`): nie berechnet, nirgends gelesen — auf User-Entscheid ersatzlos
    entfernt, denn für den Anwendungsfall zählt nur, ob am Schnittpunkt ein
    Burst liegt, nicht wo der Formatwechsel ist. Falls die Angabe „Distanz des
    Formatwechsels zur Schnittgrenze" je gewünscht wird: über die
    `TTAudioHeaderList` ohne File-I/O berechenbar (das war die ursprüngliche
    Idee hinter den Feldern).

- **Manual audio delay/offset per track** → **DONE** (v0.66.0)

- **Schnittliste "Audio-Versatz" Spalte überarbeiten** → **DONE** (v0.66.0)
  - Zeigt seither den aufgelaufenen Versatz an den Audio-Frame-Grenzen je
    Schnitt, berechnet während der Vorschau. Spaltenbezeichnung in der
    Oberfläche: „Audio-Drift".

- **Audio-Drift Minimierung durch optimierte Rundungsstrategie** → **DONE**
  - `TTAVData::planAudioCut()` in `data/ttavdata.cpp` snappt pro Segment auf
    Audio-Frame-Grenzen mit Feed-Forward-Kompensation des akkumulierten Drift
  - Drift bleibt steady-state ±½ Audio-Frame statt monoton zu wachsen
  - Alle drei Sites (MPEG-2 final, H.264 final, Preview) und Drift-Anzeige
    nutzen denselben Plan
  - Tote Funktionen `getStartIndex`/`getEndIndex` und `TTCutAudioTask` entfernt

- **Tonanomalie-Erkennung und -Reparatur (AC3 5.1)** → **DONE (2026-08-19,
  branch `feature/audio-anomaly-repair`)**. Spec:
  `docs/superpowers/specs/2026-08-19-audio-anomaly-repair-design.md`.
  Automatischer Hintergrund-Scan nach CRC-gültigen Zuspielfehlern
  (Center-Burst + LFE-Puls in sonst LFE-stillem Material), Reparatur-Dialog
  mit Vorher/Nachher-Probehören, zerstörungsfreie Anwendung im Schnittpfad
  über eine Ersatzframe-Tabelle (`extern/ttaudiorepair.{h,cpp}`) und
  `.ttcut`-Persistenz (`<Repair>`-Element, Lade-Validierung deaktiviert statt
  löscht Einträge hinter dem Dateiende).
  - **Kalibrier-Ergebnis** (Prototyp-Lauf über den 5.1-AC3-Korpus, Referenzfall
    ProSieben 02x06 „Das Vermächtnis"): Schwellen LFE-RMS −55 dBFS,
    Kontrastfaktor 4,0 (Center-Diff-Sprung gegen lokalen Median),
    LFE-Nullanteil-Vorbedingung 99 %, Mindest-Peak −22 dBFS. Am Korpusfall
    gefunden: beide user-bestätigten Defekte (Video-Frame ~51120
    Center-Burst/LFE-Puls, ~24221 Abspann-Knacks) plus 1 Fehlalarm.
    Feinsegmentierung meldet 8 AC3-Frames (256 ms) statt der 39 Frames
    (1,2 s) der rohen LFE-Aktivinsel — sie schneidet den unhörbaren
    Abklingschwanz heraus, siehe nächster Punkt.
  - **Korrigierte Falschmessung:** die ursprünglich notierten „1,2 s
    Störung" waren der unhörbare LFE-Abklingschwanz bis rund −90 dBFS
    (Mess-Schwelle beim ersten Prototyp lag bei 1e-6 ≈ −120 dBFS und zählte
    ihn mit); User-Verifikation in Audacity ergab eine echte Störungsdauer
    von ~110 ms. Die Feinsegmentierung (Komponente 1, Schritt 4 der Spec)
    wurde genau deshalb ergänzt: sie markiert die tatsächlichen
    Burst-Blöcke (Center-Diff-Kontrast ODER LFE über Lautschwelle, ±1
    AC3-Frame Marge), nicht die gesamte LFE-Aktivinsel.
  - **Messfalle AC3-Overlap-Verzögerung** (Task-4-Review-Erkenntnis): der
    AC3-Decoder überlappt aufeinanderfolgende MDCT-Blöcke (256 Samples,
    ~5,3 ms bei 48 kHz); eine Messung direkt am dekodierten PCM ohne diesen
    Versatz zu berücksichtigen, sieht am Rand eines Ersatzbereichs den
    Einblend-Fade der Nachbarframes und hält ihn für ein Leck der
    Reparatur in eine unberührte Spur — genau dieser Fehler passierte
    einmal während der Entwicklung. Am Ende des E2E-Gates (unten) sichtbar:
    die AC3-Bytes sind außerhalb des Reparaturbereichs exakt identisch,
    das dekodierte PCM im allerersten Frame danach zeigt trotzdem eine
    Differenz von <0,1 dB — Überlappungseffekt aus dem geänderten
    Vorgängerframe, keine Content-Abweichung.
  - **Ende-zu-Ende-Gate** (`--auto-cut`, isoliertes `XDG_CONFIG_HOME`,
    Projekt `02x06_-_Das_Vermächtnis.ttcut`, Cut 0 = Video-Frame
    24240–51244, Repair-Eintrag AC3-Frames 63894–63901/Channels
    12(C+LFE)/silence-fade): Ausgabe-AC3 exakt 8 Frames Differenz zum
    Referenzlauf ohne `<Repair>` (Paket-MD5 über alle 77987 Frames,
    Ausgabe-Frames 33594–33601 — passt zur Eingabe-Frame-Zahl 8), alle
    übrigen 77979 Frames MD5-identisch. Im Reparaturfenster: LFE-Peak
    −8,88 dBFS → −93,04 dBFS (RMS −25,91 → −116,57 dBFS, praktisch
    digital null), Center-Burst-Peak −2,76 dBFS → −22,25 dBFS (RMS −21,06
    → −46,25 dBFS). Der Restwert von −22,25 dBFS Peak / −46,25 dBFS RMS ist
    NICHT unvollständige Maskierung, sondern die 5-ms-Raised-Cosine-
    Ausblendung am Fensteranfang (voller Pegel bis 0 über die ersten 240
    Samples bei 48 kHz, siehe `applyMaskAndFade` in
    `extern/ttaudiorepair.cpp`) — die über das ganze Fenster gemittelte
    Peak/RMS-Messung zieht diesen kurzen Übergang mit rein. Unabhängig
    nachgemessen: der echte Burst-Peak (Sample-Offset 9652 im Fenster, außerhalb
    der Fade-Flanke) liegt im reparierten Ergebnis bei ~1e-6 ≈ −120 dBFS.
    Segmentnaht unverändert (im MD5-Vergleich enthalten,
    keine weitere Abweichung außerhalb des Reparaturfensters).
  - Tests: `tools/diag/test_audiorepair_persist` (Rundlauf, Reorder-/
    Remove-Regression, Lade-Validierung — Fälle 6 und 7), Scanner- und
    Ersatzframe-Harnesses aus den Vortasks.
  - **Final-Review-Welle (2026-08-20)** — die Fassung, die tatsächlich
    benutzbar ist:
    - **Dialog schloss sich beim ersten „Play"** (Critical): das
      `TTMpvRenderWidget` (ein `QOpenGLWidget`) wurde erst beim Klick ins
      Layout gehängt; Qt erzeugt dafür das native Fenster neu und ruft intern
      `hide()`, und `QDialogPrivate::hide_helper()` beendet die laufende
      `exec()`-Schleife bei JEDEM `hide()`. Ergebnis: `exec()` kehrte mitten
      im Klick mit Rejected zurück, das Stack-Objekt wurde zerstört, während
      mpv lud. Behoben, indem der Player wie in `TTCutPreview` im Konstruktor
      gebaut wird — außer unter `QT_QPA_PLATFORM=offscreen`, wo mpv keinen
      GL-Kontext bekommt (der Grund für die ursprüngliche Faulheit bleibt so
      erhalten). Beleg: `tools/diag/test_repairdialog_mpv_lifecycle` fährt
      jetzt `dlg.exec()` (vorher `show()` + `QApplication::exec()`, was das
      Problem umging statt es zu zeigen) und schlägt fehl, wenn `exec()` vor
      dem dritten Play-Klick zurückkehrt.
    - **Auslösung wie im Brainstorming entschieden**: der Scan hing nur an
      der Landezonen-Analyse, obwohl Spec und CHANGELOG „automatisch nach dem
      Laden" sagten. Jetzt startet er automatisch, sobald Video und Tonspuren
      geladen sind (`TTCutMainWindow::maybeStartAutoAnomalyScan()`, über
      `onAVDataReloaded()` mit Null-Timer). Messfalle dabei: beim
      **Projekt**-Laden feuert der Pool-Exit `avDataReloaded()` VOR
      `TTAVData::onReadProjectFileFinished()`, das die gespeicherten Marker
      zurückholt — der Scan lief also los, bevor die Marker da waren, und
      hätte sie verdoppelt (im Log nachgemessen, nicht vermutet). Deshalb die
      Sperre `mProjectLoadInProgress` plus Nachlauf in
      `onOpenProjectFileFinished()`.
    - **Schwellen im GUI**: die fünf Werte stehen jetzt in der
      Landezonen-Einstellungsseite (`gui/ttcutsettingsstreampoints.cpp`,
      inkl. `resetToDefaults()`), vorher waren es reine QSettings-Schlüssel.
    - **Frame-Genauigkeit im Rundlauf**: `TTStreamPoint` trägt den
      AC3-Bereich des Fundes direkt (`audioFrameFrom()`/`audioFrameTo()`,
      beide inklusiv, optional auch in der `.ttcut`-Datei). Vorher rechnete
      der Dialog aus Videoframe + Dauer zurück — drei Quantisierungen
      (40 ms-Videoraster gegen 32 ms-Tonraster, Dauer exklusiv gegen
      `frameTo()` inklusiv, Dauer auf 2 Nachkommastellen gerundet) ergaben bis
      zu ±1 AC3-Frame. Konvention in beiden Headern festgeschrieben; der
      Rundlauf-Testfall in `test_repairdialog_model` prüft exakt (und den
      Altprojekt-Weg auf ±1).
    - **Toter Regressionstest** (I1): der acmod-Wechsel-Fall hing an einer
      Korpusdatei, die es nicht mehr gibt ⇒ SKIP, und das Programm meldete
      trotzdem ALL PASS. Fixture jetzt synthetisch
      (`tools/diag/make_acmod_change_sample.sh`, 5.1- und 2.0-Abschnitt bei
      GLEICHER Bitrate, damit die CBR-Prüfung nicht vorher zuschlägt), und ein
      SKIP kann sich nicht mehr als Erfolg tarnen (Exit 3, „NOT VERIFIED").
    - Kleinkram mit Belegen: EOF-Bereich wird nicht mehr als
      „implementation bug" gemeldet; Lade-Validierung fängt das abgeschnittene
      letzte Frame (`(frameTo+1)*frameBytes > size`) sowie negative/verdrehte
      Bereiche; Abtastrate ≠ 48 kHz bricht den Scan ab statt falsch zu
      rechnen; die Segmentgrenzen-Meldung erreicht über
      `TTAVData::audioCutFailureReasons()` den Nutzer; vorbestehender
      Linkfehler von `test_startcode_scan` (fehlendes `ttexception.cpp`)
      behoben, damit `cmake --build build --target diag` überhaupt durchläuft.

### Projektdatei

- **Der Projektlader umging die Verträglichkeitsprüfung zweier Videos**
  → **ERLEDIGT (2026-09-23)**, Zweig `fix/project-cut-compatibility`
  (TODO Medium, Befund 5 aus Code-Audit Lauf 6).
  - War: `parseCutSection` hängt die Schnitte an, während die Streams noch
    öffnen, also ohne `TTAVData::appendCutEntry` und dessen `canCutWith`.
    Gemessen vor dem Fix: ein `.ttcut` mit `tux_mpeg2_576i_pal_test.m2v` und
    `tux_h264_1080p_progressive_test.264` (je Schnitt 100–300) lud;
    `--auto-cut` schnitt beide Einträge über den MPEG-2-Weg (Eintrag 0
    entscheidet), der H.264-Eintrag scheiterte mit „H.264 stream cut() is a
    deprecated stub", übrig blieben eine `mixed.h264` mit 201 MPEG-2-Bildern
    und die MP2 — keine MKV, Exit-Code 0.
  - Fix: `TTAVData::onReadProjectFileFinished` prüft zuerst
    (`findIncompatibleVideos`) jeden Schnitt jedes Videos mit `canCutWith`
    gegen alle geladenen Videos — dieselbe Regel wie `appendCutEntry`. Bei
    einer Ablehnung: Logzeile mit beiden Dateien und Grund, Warnung in der
    Oberfläche (nicht bei `--auto-cut`), Abbruch über
    `endAbortedProjectLoad` → `closeProject` (Nutzerentscheid: Laden
    ablehnen, nicht Schnitte verwerfen).
  - Gate `project_incompatible` (Tux-Stufe): MPEG-2 gegen H.264 mit
    gleicher Bildrate (per `.info` auf 25 fps gesetzt), damit wirklich die
    Codec-Prüfung greift; Gegenprobe zwei verträgliche MPEG-2-Videos →
    MKV. Gegen den alten Code rot (keine Ablehnung), mit Fix grün.
  - Nebenbefunde: `--auto-cut` endet auch bei gescheitertem Schnitt oder
    nicht geladenem Projekt mit Exit 0 (als Nächstes beauftragt); der
    MPEG-2-Parser liest 50 fps als 25 fps (→ `TODO.md`).

- **Projekt mit fehlender Videodatei blieb halb geladen und „geändert“** →
  **ERLEDIGT (2026-09-24)**, Zweig `fix/missing-video-project` (Befund
  2026-09-23 beim Gate `autocut_exit`).
  - Gemessen in der Oberfläche (offscreen, `test_project_missing_video`):
    nach dem gescheiterten Laden Titel mit `*`, der Schnitt aus der
    Projektdatei in der Schnittliste, beim Schließen „Änderungen speichern?“
    — und kein Hinweis an den Benutzer, der Grund stand nur im Log.
  - Ursache genauer als im TODO vermutet: das Element aus
    `doOpenVideoStream` kommt erst in `onOpenVideoFinished` in `mpAVList`.
    Öffnet das Video nicht, bleibt es verwaist (nie freigegeben), seine
    Schnitte stehen im globalen Spiegel, und `onAVItemChanged(nullptr)`
    sieht keine Änderung.
  - Fix: `mPendingVideoItems` in `TTAVData`, freigegeben in
    `endAbortedProjectLoad`; `onOpenProjectFileAborted` schließt das Projekt
    immer; Dialog „Project Not Loaded“ mit dem Grund (nicht bei
    `--auto-cut`); Text „file %1 does not exists!“ → „does not exist“.
    Die Wache in `endAutoCut` bleibt (ob ein fertiger Schnitt das Projekt
    als geändert markiert, ist ungemessen), nur ihr Kommentar ist angepasst.
  - Gate `project_missing_video` (vorher 3 FAIL, jetzt grün); Negativprobe:
    alter Fensterteil → FAIL bei Titel und Schließen-Frage. Übersetzung per
    `lupdate` (auch die offenen Texte aus Code-Audit Lauf 7), 863/863.
- **Schnitt-Ausgang „Cancelled“ und `--auto-cut`** → **ERLEDIGT (2026-09-24,
  gemessen, kein Code-Wächter)**, Zweig `fix/cancelled-outcome-comment`
  (Befund 2026-09-23).
  - Frage: landen echte Fehler noch als *Cancelled* (kein `cutFinished()` →
    `--auto-cut` wartet ewig)? Der Kommentar in `finishCutOperation`
    behauptete das und verwies auf einen TODO-Eintrag, den es nicht gab.
  - Gemessen per `--auto-cut`: MPEG-2 → MKV/MPG und H.264 in einen
    schreibgeschützten Ordner — Exit 1 nach 1 s (MPEG-2 scheitert schon in der
    Tonphase, H.264 in `onH26xCutFinished`); MPEG-2 mit blockiertem
    Video-ES-Pfad, also Fehler **im** Pool-Task → `onCutAborted` → *Failed*
    („The cut could not be completed: … Is a directory“), Exit 1. Seit
    `0bd07c93` trägt `lastFailureMessage()` den Grund; der Kommentar war
    überholt.
  - *Cancelled* setzt `onUserAbortRequest()` voraus (alle `TTAbortException`
    der Schnittwege hängen an Abbruch-Flags), und das erreicht nur der
    Abbrechen-Weg des Fortschrittsdialogs; „Cut result discarded“ kehrt
    headless vorher mit „behalten“ zurück. Unter `--auto-cut` unerreichbar.
    Negativprobe: `onCutAborted` fest auf *Cancelled* gestellt → `--auto-cut`
    hängt (Timeout nach 40 s) — das Risiko war real, der Weg dorthin gibt es
    headless nicht. Nach der Regel „Repro vor Code“ kein Wächter.
  - Umgesetzt: Kommentar in `finishCutOperation` korrigiert (auch die
    veralteten Zeilenangaben im Folgeabsatz); Gate `autocut_exit` um den Fall
    „Fehler im Video-Task“ erweitert (Exit 1, als *failed* geloggt).
- **14 Gate-Harnesses gehörten nicht zum Target `diag`** → **ERLEDIGT
  (2026-09-24)**, Zweig `fix/diag-target-complete` (Befund aus Code-Audit
  Lauf 7).
  - War: CLAUDE.md sagt, `cmake --build build --target diag` baue alles;
    14 Programme der Gate-Tabelle standen weder in `diag` noch in
    `diag-abort`. `run-gates.sh` baut sie selbst, ein `diag`-Bau mit
    anschließendem `--no-build` oder direktem Aufruf ließ aber eine alte
    Binärdatei laufen — in Lauf 7 zweimal passiert.
  - Fix: die 14 Namen in der Liste von `diag`; neues Gate
    `diag_target_complete` vergleicht die Gate-Tabelle mit `diag` +
    `diag-abort` (vorher: FAIL mit genau den 14 Namen; Negativprobe: ein
    Name entfernt → FAIL mit diesem Namen).
  - Geprüft: die 14 Binärdateien gelöscht, `--target diag` gebaut — alle 14
    wieder da.
- **MPEG-2: Bildraten ausser 24, 25 und 30 fps wurden als 25 fps gelesen**
  → **ERLEDIGT (2026-09-24)**, Zweig `fix/mpeg2-frame-rate` (Befund
  2026-09-23 beim Gate `project_incompatible`).
  - War: `TTSequenceHeader::frameRateValue` kannte nur `frame_rate_code` 2, 3
    und 5; 1, 4, 6, 7 und 8 lieferten 25 fps — Code 4 (29,97) sogar ohne
    Logmeldung, weil 4 im geprüften Bereich 2–5 lag.
  - Gemessen vor dem Fix (`tux_mpeg2_720p_test`, 50 fps, Schnitt 100–599 =
    500 Frames = 10 s): MKV mit 20 s Video (halbe Geschwindigkeit) und 20 s
    Ton, Tonausschnitt aus der Keep-Liste 4–24 s statt 2–12 s; 41 ×
    „assume 25 fps“ im Log.
  - Fix: Tabelle 6-4 aus ISO 13818-2 vollständig mit exakten NTSC-Werten;
    `frame_rate_extension` bleibt unberücksichtigt (in Main Profile 0). Mit
    erledigt: der GOP-Zweig `fps > 48` in `TTTranscodeProvider::initEncoder`
    stand hinter `fps > 28` und war unerreichbar; 50/60-fps-Material bekommt
    beim Neucodieren jetzt GOP 30 statt 18 (kein Gate — die neu codierten
    Stücke an Schnittstellen sind kürzer als eine GOP).
  - Gates: `mpeg2_framerate` (acht synthetische ES, ein Code je Datei: vorher
    5 von 8 falsch) und `mpeg2_framerate_cut` (720p50-Schnitt: vorher 19,96 s
    Video, jetzt 9,98 s; Ton 9,98 s). Ob der Neucodierer vorher mit 25 fps
    Sequenzköpfe mit falschem Code geschrieben hat, wurde nicht gemessen (im
    gemessenen Schnitt trugen alle zehn Sequenzköpfe Code 6).
- **Code-Audit Lauf 7: Ausgabe (Mux)** → **ERLEDIGT (2026-09-24)**, Zweig
  `cleanup/code-audit-run7`. Umfang waren die 21 Quelldateien von
  `docs/code-map/output-mux.md` (Fahrplan-Schritt 10); 130 nie beurteilte
  Kandidaten (89 consolidate, 35 deliberate, 6 documented), zwei
  Sonnet-Klassifizierer, Urteile in
  `docs/code-audit/build-verdicts-2026-09-24-run7.py`. 70 consolidate
  umgesetzt, 19 offen (davon 8 per User-Entscheid als Batch B7
  zurückgestellt: `TTESInfo`-Einleseklone, `ttencodernames.h`,
  Zeitformatierer).
  - **Die neun Lese-Hypothesen der Karte, gemessen:** H1 Millisekunden-
    Rundung — bestätigt: 29,97 fps −659 ms/min (−1,10 %), 23,976 fps +0,70 %,
    25 fps exakt (synthetische ES, `test_mkvmux`; erste Messung falsch, weil
    `atof("29.97")` unter `de_DE` 29 ergab). H2 MPG-Ziel — bestätigt: Ziel f3
    byteidentisch zu f8, 124 NAV-Pakete; `mplex -f3` von Hand 0. H3 —
    bestätigt: 3 Tonspuren übergeben, 1 im MKV, `mux()` true. H4 — bestätigt:
    `chapters.txt` des Users nach dem Schnitt weg. H5 — bestätigt: mplex-Zeile
    für eine `.mkv`, Shebang in Zeile 2. H6, H7 aus dem Code eindeutig
    (Entscheid H7 durch den User: vor dem MKA-Mux abbrechen, Löschen nach
    `workingMuxDeleteES`). H8 — bestätigt: zwei 60-s-Spuren als Blöcke 0–50 s,
    nur die letzten 10 s verschränkt (`max_interleave_delta`), Inhalt
    bitgleich. H9 per grep. Messprotokoll lag in
    `CLAUDE_TMP/TTCut-ng/code-audit-run7/messungen.md` [gelöscht 2026-10-11].
  - **Batches:** B5+B6 mechanisch und tot (`IMuxProvider`,
    `mVideoSyncOffsetMs`, ungenutzte mplex-Hashes, veraltete Kommentare,
    zwei deutsche Texte ohne `tr()`); B1 `TTMkvVideoOptions` statt fünf
    Settern an vier Stellen; B2 VCL-Suche (vier Kopien,
    `TTNaluParser::findH264SlicePayload`), `prepareEsVideoPacket`, gemeinsamer
    Aus-/Eingang von `mux()`/`muxAudioOnly()`; B3 H.26x löscht ES über
    `ttRemoveElementaryStreams`; B4 `abortIfEngineAborted`,
    `forwardProgressOf`, `audioTrackProgress` in `TTAbortableTask`. Fixes
    A1–A8 je mit Gate: `mkv_framerate`, `mplex_target`, `mkvmux_inputs`,
    `chapter_file`, `mux_script`, `previewcut_muxfail(_mpeg2)` +
    `preview_clip_*`-Erweiterung, `partial_track`-Erweiterung,
    `mka_interleave`; A3, A6, A7 mit Negativprobe.
  - **Verhaltensneutral belegt:** `gate_cut_identity.sh` nach jedem Batch
    identisch auf allen fünf Fixtures (25/50 fps — A1 ändert dort nichts),
    Harness-Suite von `gate_refactor_identity.sh` ref7 == b4 == a8.
  - **Korrektur an der Karte:** die Wiedergabe fällt bei verworfenen
    RASL-Plätzen nicht auf lineare PTS zurück, sie parkt sie hinter dem
    letzten echten Platz (der Code-Kommentar sagte es falsch, die Karte
    übernahm es).
  - **Messfallen dieses Laufs:** (1) `test_mkvmux`, `test_partial_track`
    und 14 weitere Gate-Harnesses gehören nicht zum Target `diag` — nach
    `cmake --build build --target diag` lief zweimal eine alte Binärdatei
    (erst der Rot-Lauf nach dem Fix, dann das A7-Gate). Die beiden jetzt
    benutzten sind nachgetragen, der Rest steht in `TODO.md`. (2) awk kennt
    `exp` als Funktion — als Variablenname ein Syntaxfehler, der das Gate
    schon im Rot-Lauf verdarb.
  - **Offen:** die neuen `tr()`-Texte (Muxer-Seite, Vorschau-Mux) kommen mit
    dem `lupdate` des nächsten Releases.
- **Code-Audit Lauf 6: Schnitt bearbeiten und starten** → **ERLEDIGT
  (2026-09-14)**, Zweig `cleanup/code-audit-run6`, sechs Batches. Umfang
  waren die 21 Quelldateien von `docs/code-map/cut-edit-and-start.md`;
  27 nie beurteilte Kandidaten (9 consolidate, 18 deliberate), zwei
  Sonnet-Klassifizierer, Urteile in
  `docs/code-audit/build-verdicts-2026-09-14-run6.py`.
  - **Was die fünf Lese-Befunde der Karte bei der Messung ergaben:**
    `checkCut` prüfte nichts — bestätigt: eine Probe hängte `(500, 100)`
    und `(-7, 1000000)` an, der umgedrehte Bereich meldete 401 Frames
    Länge; erreichbar über den Projekt-Lader, der `appendCutEntry` direkt
    ruft. `TTCutList::remove` ohne `indexOf`-Wache — bestätigt als
    Indexfehler, aber **kein erreichbarer Weg gefunden**, deshalb als
    Härtung gebaut und so benannt. `editCutData` — bestätigt und größer:
    LSan meldete zwei Lecks, eines beim zweiten Bearbeiten, eines weil der
    Destruktor fehlte. Auftragsliste ohne Eigentümer — bestätigt, aber nur
    für den GUI-Weg: `--auto-cut` reicht die globale Liste durch.
    „Codec aus zwei Quellen" — **größtenteils widerlegt**: `canCutWith`
    weist einen abweichenden Stream-Typ ab; die Lücke ist wieder der
    Projekt-Lader, also dieselbe wie Befund 1.
  - **Neu und nicht aus der Karte:** die MPEG-2-Prüfung in `canCutWith`
    las beide Seiten jedes Vergleichs aus `video2` an derselben Position —
    jeder Vergleich prüfte einen Wert gegen sich selbst, keine der drei
    `throw`-Zeilen war erreichbar. Die Schleife darum lief `cutCount()`-mal
    über konstante Werte, ihr `(void)i; // Loop index used implicitly`
    behauptete eine Nutzung, die es nicht gab. Linke Seite jetzt `video1`
    an dessen **eigenen** Cut-Positionen (`cutIn`/`cutOut` gehören zu
    `video2`), Entscheid des Users unter drei vorgelegten Varianten.
  - **Batches**, beim Squash alle in `91e088ff` zusammengefasst: A checkCut
    prüft und der Lader überspringt statt abzubrechen; B canCutWith;
    C Eigentum für Bearbeiten-Kopie und Auftragsliste; D `onEditCutOut` +
    `cutOutUpdated` + `TTAVItem::removeMarker` (kein Aufrufer seit dem ersten
    Commit); E `currentCutIndex()`, `override`, `explicit`; F Wache in
    `remove`.
  - **Gates:** `run-gates.sh` 84 → 86 PASS, 0 FAIL; neu
    `tools/diag/test_cut_range_check` und
    `tools/diag/test_cut_job_ownership`, beide mit Negativprobe. Das
    Ownership-Gate beobachtet `QObject::destroyed` statt Speicher, weil die
    Diag-Harnesses ohne Sanitizer gebaut werden. Der Screenshot-Lauf fiel
    zunächst aus (NAS offline) und wurde am selben Tag nachgeholt: 19 von 21
    Bildern byteidentisch zum Stand vor dem Lauf (`bb64810c`), die zwei
    Schnitt-Dialog-Bilder unterscheiden sich in der Plattenplatz-Ziffer
    („30G frei" gegen „31G frei"), die auch zwischen zwei Läufen desselben
    Baums wechselt.
  - **Zwei Messfallen dieses Laufs:** (1) Eine Gate-Prüfung „die zwei
    Auftragslisten sind verschiedene Objekte" misst den Allokator, nicht
    das Verhalten — die erste wird freigegeben, bevor die zweite entsteht,
    Adressgleichheit ist normal. (2) Eine Negativprobe per `git stash`
    entfernt auch die CMake-Registrierung eines neuen Harnesses; der Build
    schlägt still fehl und die alte Binärdatei meldet grün. Nur die
    geänderten Quelldateien zurücksetzen.
  - **Kein Gate für Batch B:** die Prüfung braucht zwei MPEG-2-Fixtures,
    die sich **nur** in der Bildgröße unterscheiden; die beiden im Repo
    unterscheiden sich auch in der Bildrate (25 gegen 50), wo die frühere
    Bildraten-Prüfung zuerst wirft. Ein darauf gebautes Gate hätte etwas
    anderes gemessen als behauptet.
  - **Nachgereicht (Batches A2 und A3, ebenfalls in `91e088ff`):** `updateCutEntry` war
    der zweite, ungeprüfte Schreibweg mit sechs Aufrufern. `checkCut` ist in
    `isValidCut()` (entscheidet, nennt den Grund) und `checkCut()` (wirft
    weiterhin) geteilt; `updateCutEntry` verwirft und meldet ins Log, weil
    seine Aufrufer Qt-Slots sind und eine entkommende Ausnahme die Anwendung
    beendet. Weil ein Verwerfen nur im Log dem Benutzer das Bild
    weiterlaufen lässt, während die Liste stehen bleibt, halten die drei
    Gesten jetzt vorher an: der Cut-Out-Rahmen am Cut-In, der aktuelle
    Frame am Cut-Out, die Burst-Verschiebung bei einem Ein-Frame-Schnitt
    mit sichtbarer Meldung im Vorschau-Dialog. Sichttest der Anschläge
    steht aus.
  - **Regression am selben Tag gemeldet und behoben (`26bdfcc2`):** Der
    Batch-B-Umbau ließ das Anlegen eines Schnitts in einer EINZELNEN Datei
    mit „Videodateien … müssen das gleiche Seitenverhältnis aufweisen"
    scheitern. `TTAVData::appendCutEntry` läuft über die ganze AV-Liste, prüft
    das Item also auch gegen sich selbst; solange beide Seiten an derselben
    Position lasen, war das folgenlos. Seit die linke Seite an den eigenen
    Cut-Positionen liest, vergleicht ein Selbsttest zwei verschiedene Stellen
    derselben Datei — und eine DVB-Aufnahme mit wechselndem Seitenverhältnis
    fällt sofort durch. `canCutWith` kehrt jetzt sofort zurück, wenn es sich
    selbst bekommt. **Die Behauptung im Batch-B-Commit, ein einzelnes Video
    sei nicht betroffen, war ungeprüft** — genau der Fall, für den mangels
    passender Fixtures kein Gate gebaut worden war. Gate jetzt: der
    Selbstvergleich in `test_cut_range_check`.
  - **Offen geblieben:** die Codec-Lücke von Befund 5 (der Projekt-Lader
    umgeht `canCutWith`). Die Vorschau-Klone zwischen
    `data/ttcutpreviewtask.cpp` und `gui/ttcutpreview.cpp` (fünf
    Fragmente, darunter zweimal die MKV-Mux-Konfiguration) waren als
    Batch G zurückgestellt — erledigt 2026-09-21, eigener Eintrag unter
    „Werkzeuge und Infrastruktur".

- **Projektdatei-Endung: .prj → .ttcut** → **DONE** (v0.63.0)
  - Neue Dateien: `.ttcut`, bestehende `.prj` behalten Endung
  - File-Dialog Filter: `"TTCut Project (*.ttcut);;Legacy Project (*.prj)"`

- **Projektdatei: Fehlende Einstellungen speichern** → **DONE** (v0.66.0)
  - Ausgabepfad, Dateiname, Suffix-Option, Mux-Settings, Encoder-Settings werden
    jetzt in `<Settings>`-Sektion der `.ttcut` Datei gespeichert
  - Beim Laden: Override der TTCut-Globals, beim Schließen: Restore aus QSettings
  - Codec-spezifisches Encoder-Mapping basierend auf Video-Typ
  - Rückwärtskompatibel: alte .ttcut Dateien ohne Settings-Sektion laden normal

- **Dirty-Tracking: "Neues Projekt" Warnung nur bei echten Änderungen** → Completed (v0.62.1)

### Werkzeuge und Infrastruktur

- **Belege gehören nicht nach `CLAUDE_TMP`** (2026-08-23) → **DONE
  (2026-11-30, Zweig `feature/file-layout-4-evidence`)**. Die Regel, die
  seither gilt:
  - Was eine getrackte Datei, das Gedächtnis oder `TODO.md` als Beleg nennt,
    liegt ab seiner Entstehung in `$TTCUT_EVIDENCE` (`tools/paths.sh`), oder
    seine Zahlen stehen im Text.
  - Ist das NAS bei der Entstehung aus, wartet der Beleg in
    `$TTCUT_WORK/evidence-pending`; `run-gates.sh` meldet den Ordner am Ende
    jedes Laufs, der bis zu den Urteilen kommt, solange etwas darin liegt
    (Gate `paths`). Dieser Ordner kann in `CLAUDE_TMP` liegen (so auf dem
    Entwicklungsrechner); abgesehen davon ist `CLAUDE_TMP` Wegwerfplatz, und
    gelöscht wird auch dort nur namentlich.

  Durchgang 2026-11-30 durch `CLAUDE_TMP/TTCut-ng` (99 Einträge) mit dem
  Anwender in drei Blöcken. Kopiert nach `$TTCUT_EVIDENCE/claude-tmp/`: 329,
  1044 und 23 Dateien (501,9 + 56,2 + 6,7 MB), je per `cmp` und
  am Seitencache vorbei gegen eine SHA-256-Liste gelesen, 0 Abweichungen; die
  Listen liegen als `SHA256-claude-tmp-block{1,2,3}` daneben. Gelöscht wurde
  nur namentlich nach Freigabe, zuletzt auch die Originale der Belege (die
  der Blöcke 1 und 2 nach erneutem Lesen aller 1373 Kopien am Seitencache
  vorbei, 0 Abweichungen): die NAS ist die einzige Kopie. Geblieben sind
  `anomaly-real`, `av-sync-real` und `demux-shift`, mit deren Pfaden Gates
  und Skripte arbeiten, und die Arbeitsdateien der Gates.
  `noinfo-test/{A,B}/tux.264` sind Links auf den alten Ort des Testvideos und
  gehen ins Leere; das Video liegt in `$TTCUT_VIDEOS`. Verweise auf früher
  Verlorenes sind gekennzeichnet; die Standardpfade in
  `docs/code-audit/build-verdicts-*.py` blieben unverändert (Archiv, der Pfad
  ist das erste Argument). `defect_slice.ts` fehlt weiterhin (TODO,
  `gate_audiofix.sh` Check 18).

  Der Eintrag, wie er in `TODO.md` stand:

  Beim Sitzungsabschluss gemessen: von 42 Pfaden, auf die
  `TODO.md`, `docs/` und das Gedächtnis in `/usr/local/src/CLAUDE_TMP/TTCut-ng/`
  verweisen, existierten **41 nicht mehr** — vernichtet beim Purge am
  2026-08-16. Das Verzeichnis ist von der Sicherung ausgeschlossen
  (`excludes-root.txt`), überlebt also weder ein `rm -rf` noch einen
  Plattenverlust.

  71 der 76 einzelnen Verweise waren bereits als verloren gekennzeichnet; die
  restlichen fünf sind es seit heute. Gerettet wurde dabei das einzige noch
  lebende Stück: `av_sync_check/measure_sync.py` liegt jetzt als
  `tools/diag/measure_av_sync.py` im Repo.

  **Offen ist die Regel dahinter**: Messwerkzeuge, Baselines und Repro-Material,
  auf die TODO oder Memory verweisen, müssen beim Entstehen an einen gesicherten
  Ort — ins Repo oder unter `/home/` —, nicht ins Temp-Verzeichnis. Solange das
  nicht festgelegt ist, wiederholt sich der Verlust beim nächsten Aufräumen.

  **Aufgeräumt am 2026-10-11 auf Wunsch des Anwenders** (nach dem Release
  v0.86.0): gelöscht wurden 101 Einträge ohne jeden Verweis, die Gate-Läufe
  vom Vortag, 13 Bildschirmfotos und die folgenden 39 Einträge, die nur noch
  `docs/completed-work.md` oder ein Skript unter `docs/code-audit/` als
  Fundort nannte — Verweise dorthin zeigen seither ins Leere, die Befunde
  selbst stehen in `docs/completed-work.md`:
  `abgleich168`, `check.qm`, `code-audit-2026-09-05`,
  `code-audit-2026-09-05-demux`, `code-audit-2026-09-12`,
  `code-audit-2026-09-12-review`, `code-audit-2026-09-13`,
  `code-audit-2026-09-13b`, `code-audit-2026-09-13c`,
  `code-audit-2026-09-13-review`, `code-audit-backlog1c`,
  `code-audit-backlog1d`, `code-audit-reconcile1`, `code-audit-reconcile2`,
  `code-audit-run12`, `code-audit-run12b`, `code-audit-run13`,
  `code-audit-run13b`, `code-audit-run14`, `code-audit-run14c`,
  `code-audit-run5`, `code-audit-run5b`, `code-audit-run5-review`,
  `code-audit-run6`, `code-audit-run6b`, `code-audit-run7`,
  `code-audit-run7c`, `code-audit-run8`, `code-audit-run8c`,
  `code-audit-run9`, `code-audit-run9c`, `code-audit-run9d`,
  `demux-framerate-ab`, `demux-zonesync-tests`, `donorfill-app-work`,
  `donorfill-xdg`, `fadeout`, `novui-block.sh`, `rule-wire`.
  Der jüngste Scan des Code-Audits (`code-audit-run18`, Eingabe `--previous`
  des nächsten Laufs) und die Hörproben (`hoerproben`) sind geblieben.

- **Ein Lauf ohne Fenster schrieb in die Einstellungen des Anwenders** →
  **DONE (2026-10-14, Zweig `fix/headless-settings-readonly`)**, Spec
  `docs/superpowers/specs/2026-10-14-headless-settings-readonly-design.md`.
  - Gefunden 2026-10-11 (sieben Läufe von `acm-cut.sh` hatten drei
    Verzeichnisschlüssel und `RecentFiles` der echten `TTCut-ng.conf`
    verstellt). Nachgemessen am 2026-10-14 auf einer Kopie seiner Datei,
    master `c242e33e`, ein `--auto-cut` über das Tux-H.264-Video (100–399):
    16 geänderte Zeilen — Hauptfenster nicht mehr maximiert,
    `Encoder\EncoderCodec` 0 → 1, `LastDirPath`, `CutOptions\DirPath`,
    `Muxer\MuxOutputDir`, `RecentFiles`, `videok/h264` 21,7 → 3015 (das
    Verhältnis Neu-Kodieren zu Kopieren, mit dem Smart Cut am Anfang des
    nächsten Schnitts seinen Prozentwert gewichtet; jeder erfolgreiche
    Schnitt schreibt es neu).
    Auch ein gescheiterter Lauf änderte Fenster, Codec, Verzeichnis und
    `RecentFiles`.
  - Schreiber (gelesen): `TTSettings::save()` und Fenstergeometrie in
    `closeEvent` (über `QApplication::quit()` in `endAutoCut`, gewollt wegen
    `closeProject()`), `TTCalibrationStore::setFactor`, Zeitsprung- und
    Einstellungsdialog.
  - Änderung: `main()` wertet die Befehlszeile vor dem ersten
    `TTSettings::instance()` aus; bei `--auto-cut` mit `--project` und bei
    `--screenshots` kopiert es die Einstellungsdatei in ein `QTemporaryDir`
    und lenkt `QSettings::setPath` (nativ und INI) dorthin. Gelesen wird wie
    bisher, geschrieben in die Kopie. Lässt sich die Kopie nicht anlegen,
    endet der Lauf mit 1. Verworfen: ein Schalter an jedem Schreiber;
    `XDG_CONFIG_HOME` in den zwei Wrappern.
  - Belege: Gate `headless_settings` (Datei Byte für Byte gleich, Log am
    gespeicherten `LogFilePath` = Kopie gelesen) am alten Stand rot, danach
    grün; `autocut_exit` grün; `tools/ttcut-screenshots.sh` (beide
    Durchgänge, 24 Bilder) mit einer Kopie seiner Einstellungen: Datei
    unverändert. Den Screenshot-Lauf vor der Änderung habe ich nicht
    gemessen; er endet über denselben `closeEvent`.
  - Folge: Die Fortschritts-Kalibrierung lernt aus Läufen ohne Fenster
    nichts mehr. Nicht Teil davon: die Log-Rotation in `XDG_CACHE_HOME`.

- **Kleinkram aus den Lesebefunden und der Durchsicht** → **DONE
  (2026-10-14, Zweig `chore/small-findings`)**.
  - Veraltete Kommentare berichtigt, jeder am heutigen Code gegengelesen:
    `TTException(caller, line, msg)` schreibt `errorMsg`, nicht `fatalMsg`
    (`ttcutvideotask.cpp`, `ttcutpreviewtask.cpp`); die Rückfall-Engine der
    Vorschau ist um `smartCutFrames()` herum veröffentlicht, nur
    `initialize()` nicht; `ttClusterIndices` statt der gelöschten
    `emitCluster`/`emitGapCluster`; der Finished-Wert in
    `TTH26xVideoStream::createHeaderList` geht in keinen Prozentwert ein
    (der Pool setzt eine fertige Aufgabe auf ihren Start-Wert); ein leerer
    `calibKey` kommt heute nur bei einer Tondatei ohne Endung vor
    (`ttprogressestimator.cpp` und `.h`); `TTAccessUnit::index` ist die
    Dekodierreihenfolge; Funktionsnamen statt Zeilennummern für die
    `mAbort`-Prüfungen in `ttmpeg2videostream.cpp`; „three cases" in
    `test_abort_after_finish`; `test_pillarbox` benutzt eine eigene Kopie
    des früheren `isPillarboxFrame`-Tests, nicht `classifyAspectSample`
    (nicht miteinander verglichen); `Muxer\OutputContainer` liest und
    schreibt niemand mehr; der deutsche Kommentar in `ttmessagelogger.cpp`
    auf Englisch und mit der heutigen Zahl der `load()`-Aufrufe;
    `currentCutIndex`; in `ttcut-quality-check.py` „Klick" = Pegelsprung
    nach oben oder unten, `total_aus` liest niemand (PAFF behandelt
    `main()` über `extra_frames_are_raw_aus`).
  - Signal `TTCutFrameNavigation::setCutIn` entfernt: sein einziger
    Empfänger war ein leerer Platzhalter in `TTCurrentFrame`, den
    `7e3a2d21` (2026-05-02) mit der Verbindung entfernt hat.
  - `_parse_fraction` in `ttcut-demux`: eine Zahl ohne `/` bekommt den
    Nenner 1 (vorher `50` → `50/50`; heute unerreichbar, `ffprobe` schreibt
    `N/D`). Gate `demux_framerate`: neuer Fall „plain number", vorher rot.
  - `test_mpeg2order` schreibt in ein eigenes `QTemporaryDir` statt unter
    festen Namen nach `/tmp` (zwei gleichzeitige Läufe teilten sich die
    Dateien).
  - Nicht geändert: `docs/code-audit/build-verdicts.py:82` nennt die
    gelöschten `detect_*_gaps_multifile`. Die Datei ist laut ihrem Kopf die
    Herkunftsaufzeichnung der Urteilsdatei vom 2026-09-03 und bildet sie
    Byte für Byte nach; der Verweis ist für diesen Stand richtig.
  - Screenshot-Lauf: Schritt 16 von `runScreenshotMode` kopierte das
    Hauptfenster-Bild bei jedem vollen Lauf nach `docs/MainWindow.png`
    (versioniert), offscreen ein helles Bild. Gestrichen; das README-Bild
    übernimmt der Release-Skill (Schritt 5.5) bewusst aus dem Wiki. Gate
    `screenshots_repair` macht jetzt auch einen vollen Lauf und prüft die
    Datei (vorher rot, Bytes danach zurückgelegt). Warum hell: unter
    `offscreen` lädt Qt kein Plattform-Thema (gemessen mit einem
    Prüfprogramm: Fusion, Fenster `#efefef`; Wayland/xcb: Breeze, `#202326`);
    mit `QT_QPA_PLATFORMTHEME=kde` dunkel, Helligkeit aller 24 Bilder wie im
    Wiki, einige Fensterteile verschieden hoch (nicht untersucht).
  - Am selben Tag nachgezogen (Zweig `chore/small-findings-2`): die
    Deklaration `TTEncodeParameter::print` ohne Definition und ohne Aufrufer
    entfernt; `ttcut-quality-check.py` liest `es_total_aus` nicht mehr (der
    Wert landete in `total_aus`, das niemand benutzte); der Release-Skill
    (Repo `claude-skills`) wertet in Schritt 5 die Warnungszeile des
    Gate-Läufers aus.

- **18 Bauwarnungen in sieben Prüfprogrammen; der Gate-Läufer nennt die
  Warnungszahl** → **DONE (2026-10-13, Zweig `fix/h26x-au-without-slice`)**.
  - Gefunden, als das Bauverzeichnis an dem Tag ganz neu übersetzt wurde:
    13-mal ein ignoriertes Ergebnis von `QFile::open` /
    `QTemporaryFile::open`, 4-mal `%d` mit `qsizetype`, ein Kommentar mit
    `\` am Zeilenende — in `test_audio_es_input`, `test_audio_order_reset`,
    `test_framerate_hint`, `test_h26x_framerate`, `test_mpeg2order`,
    `test_segshape`, `test_subtitle_core`. Compiler und Qt waren seit dem
    2026-09-23 unverändert; seit wann die Warnungen bestanden, ist nicht
    gemessen.
  - Warum unbemerkt: der Bau ist inkrementell, eine nicht neu übersetzte
    Datei wiederholt ihre Warnungen nicht; und der Release-Vollbau
    (`cmake --build build`) enthält die Prüfprogramme nicht — die übersetzt
    erst `run-gates.sh`, dessen Bauprotokoll niemand auswertete.
  - Behoben: ein gescheitertes Öffnen lässt das Prüfprogramm mit einer
    Meldung scheitern statt mit leeren Daten weiterzulaufen; die Formate
    bekommen `int`. Vollständiger Neubau (`all` + `diag`, 1174 Schritte):
    0 Warnungen.
  - `run-gates.sh` gibt nach dem Bau und unter der Urteilszeile aus:
    „build: N compiler warnings in M files compiled in this run". Ausprobiert
    mit einer absichtlichen Warnung (1 in 1), ohne (0 in 1), ohne Änderung
    (0 in 0) und mit `--no-build` („skipped"). Der Rückgabewert bleibt davon
    unberührt.

- **Gate-Läufer: ein Gate je Programm** → **DONE (2026-10-10, branch
  `chore/one-gate-per-program`)**. The gate table had grown to 150 rows; 36
  of them were one of several ways to run the same program (the abort
  matrices, `test_logging`, `test_project_roundtrip`, …). The user's
  complaint was the length of the list („Die Länge der Liste, ein Gate je
  Programm"), not the run time (about 400 s for all gates, most of it in
  some 20 of them).
  - **Now:** 126 rows. Eleven gates are `cases <limit> <case>…`: every
    former gate of such a program is a function `case_<name>` and runs as
    before — a process of its own with its own work directory, home,
    settings and time limit. All cases run; the gate reports the worst
    outcome and its log one `=== case <name>: <verdict>` line per case.
  - **Kept apart on purpose:** `encode_tempdir` (a script of its own that
    only uses `test_mpeg2cut_abort`), and `framerate_assumed` /
    `h26x_framerate` (one program, but one runs without video material and
    belongs to the quick tier).
  - **Evidence:** gate `cases_verdict` (pass, fail, missing prerequisite,
    timeout; the case behind a failed or timed-out one still runs) — it
    failed first on a relative `$0` after the gate's `cd` into its work
    directory. The eleven gates: 36 case verdicts, all PASS, as the 36
    single gates before.
- **`--auto-cut` meldete jeden Lauf mit Exit 0** → **ERLEDIGT
  (2026-09-23)**, Zweig `fix/autocut-exit-code` (Nebenbefund aus dem
  Projektlader-Fix, User: „Exit-Code als Nächstes separat").
  - Gemessen vor dem Fix: gescheiterter Schnitt (Ausgabeverzeichnis ohne
    Schreibrecht, „Audio cut failed for track 1", nichts geschrieben),
    Projekt ohne Schnitte und abgelehntes Mischprojekt endeten mit Exit 0;
    nur die falsche Endung gab 1 (über `QApplication::exit`).
  - Erster Ansatz `QApplication::exit(code)` verworfen, gemessen: dann läuft
    `closeEvent` nicht — Konfiguration 4 statt 89 Zeilen, und vor allem
    fehlt `closeProject` (Stream-Point-Tasks stoppen, auf den globalen Pool
    warten, bevor abgebaut wird). Jetzt: `endAutoCut(code)` merkt den Code,
    `quit()` wie bisher, `main()` gibt `headlessExitCode()` zurück.
  - Dabei gefunden und headless umgangen: fehlende Videodatei → Element
    bleibt geladen und „geändert", `quit()` hing im Speichern-Dialog von
    `closeEvent` (gdb). `endAutoCut` setzt das Flag zurück; die Wurzel
    (`onAVItemChanged` überspringt `closeProject`) steht in `TODO.md`.
  - Gate `autocut_exit` (Tux-Stufe): vollständiger Schnitt 0, ohne Schnitte
    1, schreibgeschütztes Verzeichnis 1, fehlende Datei 1 — vor dem Fix rot;
    `project_incompatible` und `aspect_autocut` prüfen ihren Exit-Code mit.

- **Vorschau-Neubau trug den AC3-Formatwechsel weiter und verlor den Spur-Delay
  („Option A")** → **ERLEDIGT** (2026-09-22, Branch `feature/preview-audio-consolidation`)
  - Nach einer Kantenverschiebung in der Vorschau baute der Dialog den Clip mit
    dem 3-Arg-`TTAudioCutter::cut` neu — ohne Rasterung, acmod-Vereinheitlichung
    und Spur-Delay —, während die Vorschau-Task den Schnitt plante. Gemessen:
    Clip der Task 251 Rahmen ohne Formatwechsel, Neubau 250 Rahmen mit **zwei**
    Wechseln, fertige MKV 626 Rahmen ohne. Beide Wege gehen jetzt über
    `buildVideoKeepList` + `cutAudioTracks` wie jeder Endschnitt-Produzent; die
    Task hatte `planAudioCut`, Delay und acmod-Ziele ebenfalls von Hand
    nachgebaut und verliert das mit.
  - **Die Task-Ausgabe ist byte-unverändert** — progressiv, MBAFF, PAFF und
    HEVC je Ton-ES byte-gleich, Video-Paketliste gleich. Grund: die
    Extra-Frame-Korrektur ist auf allem verfügbaren Material ein No-op, weil
    `loadExtraFrameIndices` bei H.26x nur echte Doppel-PTS-Defekte aufnimmt und
    legitime PAFF-Feldpaare ausdrücklich ausschließt. Die Frage nach einer
    strukturabhängigen Regression (MBAFF/PAFF) beantwortet sich damit: die
    Korrektur hängt nicht an der Feldkodierung.
  - **Zwei Messfallen**, beide erst beim Messen aufgefallen und in
    `audio-cut-timing.md` als Fallstricke hinterlegt: ein Spur-Delay lässt sich
    auf einem Dauerton nicht nachweisen (gleiche AC3-Rahmen, ein
    Ganzrahmen-Versatz kopiert dieselben Bytes — 200 ms ließen die Tux-Fixture
    byte-gleich; mit Rauschen wirkt er nachweislich auf beiden Seiten); und ein
    Vorschau-Clip darf an der **Segmentnaht** das Layout wechseln, weil
    `computeTargetAcmods` je Segment auf dessen Mehrheit vereinheitlicht.
  - **Der eigens demuxte Defekt-Fall brachte etwas anderes als gedacht.**
    `ZDFneo-HD-The-Rookie-07x11` von der NAS (6,5 GB) hat **keine**
    `es_doubled_pts_aus` in der `.info` — sein Defekt sind fehlende, nicht
    verdoppelte Frames, die Extra-Frame-Korrektur greift also auch dort nicht.
    Dafür hat seine AC3-Spur **14 acmod-Wechsel**: echtes Material für den
    behobenen Defekt. Gate darauf: 271 Tonpakete, Nutzdaten identisch, 2
    Layout-Läufe über 2 Segmente.
  - **Gate verschärft**: `preview_clip_h264`/`preview_clip_mpeg2` vergleichen
    jetzt Paketzahl und Nutzdaten exakt (die alten zwei Rahmen Toleranz gab es
    nur, um Option A durchzulassen) und prüfen die Kanalfolge **je dekodiertem
    Rahmen** statt aus `codecpar` — die Lücke, durch die der Defekt am
    2026-09-21 unbemerkt blieb. Das H.264-Gate läuft seither auf erzeugtem
    Rauschen (`make_noise_ac3`), weil auf gleichförmigem Ton keine
    Zeitverschiebung sichtbar wäre. Gegenprobe mit wieder eingebautem altem
    Verhalten: FAIL bei 271 gegen 269 Tonpaketen.
  - Voller Gate-Lauf: 93 PASS, 0 FAIL.

- **Zwei Vorschau-Pipelines teilten fünf Fragmente (Code-Audit Lauf 6,
  „Batch G")** → **ERLEDIGT** (2026-09-21, Branch `feature/preview-clip-shared`)
  - `TTCutPreviewTask` baut die Vorschau-Clips für alle Schnitte, `TTCutPreview`
    baut EINEN Clip neu, wenn der Nutzer eine Schnittkante bewegt (Burst-
    Verschiebung, Seitenverhältnis-Sprung). Beide bleiben; gemeinsam sind jetzt
    Temp-Aufräumen, Quellauflösung aus Eintrag 0, Segment-Indexrechnung,
    Encoder-Aufbau und die MKV-Mux-Konfiguration — als freie Funktionen in
    `data/ttpreviewclip.{h,cpp}`.
  - **Zwei Gleichwertigkeiten vorher belegt, nicht angenommen:**
    `TTESSmartCut::cleanup()` löscht `mPresetOverride` nicht und der Wert wird
    erst beim Encoder-Aufbau gelesen — die geteilte Engine setzte das Preset
    nach `initialize()`, die beiden anderen Stellen davor, beides gleichwertig.
    Und eine Mux-Funktion reicht für beide Codecs: `mIsPAFF` startet `false`,
    die Basisklasse liefert `isPAFF() == false` und `paffLog2MaxFrameNum() == 4`
    — genau die Vorgabewerte von `setIsPAFF()`, und eine leere Display-Order ist
    ebenfalls der Vorgabewert.
  - **Der Neubau musste aus dem Dialog heraus**, sonst bliebe er ungeprüft:
    `TTCutPreview` baut einen `TTMpvWrapper` und braucht einen GL-Kontext
    (`test_preview_then_cut.cpp` verweigert deshalb den Offscreen-Betrieb).
    Die Ablaufsteuerung liegt jetzt als `ttRebuildMpeg2PreviewClip` /
    `ttRebuildSmartCutPreviewClip` im selben Modul; im Dialog bleibt nur die
    Zuordnung Stufe → Fortschrittstext (die Strings dort zu lassen hält ihren
    Übersetzungskontext und damit die `.ts`-Einträge gültig).
  - **Gate** `preview_clip_h264` / `preview_clip_mpeg2`
    (`tools/diag/test_preview_clip.cpp`): ein Lauf erzeugt beide Seiten selbst —
    erst die echte Task über `doCutPreview()`, dann der Neubau desselben Clips —
    und hält sie gegeneinander. Keine hinterlegte Referenz. Gegenprobe: mit
    absichtlich weggelassener Display-Reihenfolge im Neubau schlägt das Gate bei
    Videopaket 1 fehl (PTS 100 statt 20).
  - **Verhaltensgleichheit der Task belegt** (Stufe 2 fasste sie an): Paketliste
    (pts, dts, size, flags) des Übergangsclips vor/nach dem Umbau identisch auf
    H.264, HEVC und MPEG-2; roher ES-Auszug zusätzlich byte-identisch für Video
    und Ton bei H.264 und HEVC. MPEG-2-Nutzdaten ausgenommen — jener
    Neucodierer läuft mit `thread_count = 0` und ist von Lauf zu Lauf nicht
    reproduzierbar (eigener TODO-Eintrag).
  - **Nicht angefasst:** der Tonschnitt. Der Neubau nutzt weiter den
    3-Arg-`TTAudioCutter::cut` (ohne Rasterung, acmod-Normalisierung und
    Spur-Delay), die Task plant ihn — „Option A" in
    `docs/code-map/audio-cut-timing.md`. Das Gate misst den Abstand (gemessen:
    ein Tonrahmen bei H.26x, null bei MPEG-2) und lässt bis zwei zu, statt die
    Abweichung wegzudefinieren.
  - Karten nachgezogen: `burst-detection.md` (Redundanz-Abschnitt),
    `audio-cut-timing.md` (Option A, Produzentenlisten), `frame-order.md`.
  - Voller Gate-Lauf: 92 PASS, 0 FAIL.

- **`gate_pool_crossthread.sh` baute noch gegen Qt5** → **GEFIXT**
  (2026-09-10, Branch `fix/gate-pool-crossthread-qt6`)
  - Das Gate holte moc aus `pkg-config --variable=host_bins Qt5Core` und
    baute mit `Qt5Core`/`Qt5Widgets`; es prüfte `startNested()` damit gegen
    die Qt5-`QList`, nicht gegen die Qt6-Implementierung des gebauten Binaries.
  - moc-Pfad-Entscheidung: `pkg-config --variable=libexecdir Qt6Core` liefert
    `/usr/lib/qt6/libexec` (unter `/usr/lib/qt6/bin` gibt es kein moc) — kein
    Hardcode nötig.
  - **Nebenbefund Qt5-Baseline:** die Vor-Fix-Form (`queued`) stürzte unter
    ThreadSanitizer wie erwartet mit SEGV ab, der Prozess drehte danach aber
    endlos weiter (11 min Laufzeit, 9 min System-Zeit, ein Pool-Thread bei
    100 %; kein ptrace möglich, `ptrace_scope=1`). Das Gate kam nur nach
    Handabbruch des Prozesses zum Urteil (queued 4 Queue-Befunde, nested 0,
    PASS). Deshalb hat jeder Lauf jetzt einen Zeitwächter (`timeout -s KILL`,
    dritter Parameter, Standard 300 s); die bis dahin geschriebenen Befunde
    reichen für das Urteil.
  - Qt6-Ergebnis: **PASS in 8 s**, queued 49 Berichte / **11 zur
    `mTaskQueue`** (Qt6-Frames `QList<TTThreadTask*>::size`,
    `QPodArrayOps<TTThreadTask*>::emplace`, `QArrayDataPointer`), nested 36 /
    0, kein Absturz, kein Hänger — der Filter des Gates erkennt die
    Qt6-Container-Frames ohne Anpassung.
  - Die Bauanleitungen in den Headern von `test_pool_crossthread.cpp` und
    `test_task_cleanup_order.cpp` sind auf Qt6 nachgezogen; die
    ASAN-Anleitung wurde nachvollzogen: baut, `PASS (5 runs, 0 cleanUp calls
    on a destroyed object)`.

- **`tools/diag/test_leadingclass` schlug fehl (5 FAIL)** → **GEFIXT**
  (2026-09-10, Branch `fix/test-leadingclass-codec-id`)
  - Der Harness hartcodierte `AV_CODEC_ID_HEVC = 173`. Gemessen: libavcodec 62
    (FFmpeg 8, `ffmpeg-dmo-8.1.2`) hat 173, die installierte libavcodec 63
    (FFmpeg 9.0.1) hat 172. Der Classifier bekam damit eine fremde Codec-ID,
    `mIsHevc` blieb false, und genau die fünf Fälle mit erwarteter
    RASL-Verwerfung meldeten `got=0 want=1`. Der TODO-Eintrag sprach von 6
    FAIL, es waren 5 (alle `want=true`-Fälle). Der Harness war beim Schreiben
    (2026-06-21, `455f9f3d`) korrekt; der FFmpeg-9-Wechsel hat ihn entwertet.
  - Der Produktivcode ist nicht betroffen (nutzt die Enum-Konstante). Der
    Annex-B-Walker und `classifyPacket()` waren nie schuld — die im TODO
    vermutete Kunstpaket-Schwäche existiert nicht.
  - Fix: `<libavcodec/codec_id.h>` einbinden und die Enum-Konstanten nutzen;
    keine weitere hartcodierte Codec-ID im Baum (grep).
  - Beleg: 14 PASS, `ALL PASS`, rc=0.

- **`make_test_video.sh mpeg2` scheiterte am PAL-Encode (`-top 1`)** → **GEFIXT**
  (2026-09-10, Branch `fix/make-test-video-tff`)
  - ffmpeg 9.0.1 lehnt `-top 1` als Ausgabeoption ab (rc=234, „Codec AVOption
    top (top field first) is not a encoding option"); `-top` ist nur noch eine
    Decoder-Option (`ffmpeg -h full`: Flag `.D.V`). Wegen `set -e` fielen
    danach auch 720p, Fieldpic und Multifile aus.
  - **Der im TODO vermutete Ersatz `-field_order tt` ist wirkungslos** (gemessen:
    `top_field_first=0` im Bitstream, wie ganz ohne Option). Der
    mpeg2video-Encoder nimmt das Bit vom Frame-Flag, nicht vom Codec-Kontext.
  - Fix: `encode_variant` nimmt optional `--vf <Kette>` nach dem Label und hängt
    sie vor `[outv]` an den gemeinsamen Filtergraphen; die beiden 576i-PAL-
    Varianten übergeben `--vf setfield=tff`, `-flags +ilme+ildct` bleibt.
  - Belege: `mpeg2`-Lauf rc=0, alle vier Varianten erzeugt. Bild-Flags der neuen
    PAL-, Fieldpic- und 720p-Dateien (`trace_headers`, erste 4 s:
    `top_field_first`, `progressive_sequence`, `picture_structure`,
    `frame_pred_frame_dct`, `progressive_frame`, `picture_coding_type`)
    identisch zu den Cache-Dateien vom Mai; PAL und Fieldpic zudem gleich groß
    (82 825 328 / 84 533 715 Bytes). Die Duplicate-PAL-Variante, isoliert
    erzeugt, ist **byte-identisch** zur Datei vom 2026-05-10 (`cmp`).
  - Messfalle: das isolierte Erzeugen über ein Hilfsskript im Scratchpad
    schreibt nach `<Hilfsskript-Pfad>/cache`, weil `OUTDIR` aus
    `BASH_SOURCE` abgeleitet wird — die Prüfung muss die dortige Datei lesen,
    nicht die im echten Cache.

- **Paketbau kopierte 1,9 GB Ballast pro Release** → **GEFIXT** (2026-08-31,
  Branch `fix/package-build-excludes`)
  - Ein Bauverzeichnis belegte 2,4 GB, das erzeugte `.deb` 1,2 MB. Anteile am
    v0.82.6-Verzeichnis: `tools/diag/` 1,7 GB (~80 Harnesses à ~60 MB, jeder
    linkt `ttcut-core` statisch mit Debug-Symbolen), `build-asan/` 206 MB,
    `build-deb/` 438 MB (berechtigt).
  - Ursache: `rsync -a` kopiert den **Arbeitsbaum, nicht den git-Index**.
    Gitignoriertes ist in `git status` unsichtbar und wird trotzdem kopiert.
    Der Ballast wird vom Paket nie gebraucht und blieb in jedem zur
    Rollback-Sicherung behaltenen Bauverzeichnis liegen.
  - **Falle 1:** `tools/diag/` ganz auszuschliessen zerbricht den Bau —
    `CMakeLists.txt` macht `add_subdirectory(tools/diag)`, die CMake-Konfiguration
    scheitert (gemessen: `EXIT=2`). Nur die Binaries dürfen weg, die Quellen
    müssen bleiben; die `--include`-Regeln stehen deshalb vor den `--exclude`-Regeln
    (rsync nimmt die erste passende).
  - **Falle 2:** `--filter=':- .gitignore'` wäre die elegante Lösung und ein
    stiller Schaden. Die Datei listet auch `trans/*.qm`, und **nichts im Bau
    erzeugt die neu** (kein `lrelease` im CMakeLists) — sie wird aus dem
    Quellbaum ins Paket kopiert. Die deutsche Übersetzung wäre verschwunden,
    ohne dass der Bau fehlschlägt.
  - Belege: Bauverzeichnis 2,4 GB → **498 MB**; Paketinhalt gegen die vorher
    gesicherte Referenz verglichen — 27 Einträge identisch in Pfad, Rechten und
    Eigentümer, einziger Unterschied der `dch`-Zeitstempel in
    `changelog.Debian.gz` (5 Bytes); `Installed-Size` und `Depends` identisch;
    `ttcut-ng_de_DE.qm` mit denselben 138606 Bytes und 1652 Strings im Paket.


- **Voller TODO-Abgleich nachgeholt** → **ERLEDIGT (2026-08-24, Release
  v0.82.2)**. Beim Release v0.82.1 war der Abgleich nach Skill-Step 4.5 auf
  die von jenem Release berührten Bereiche eingegrenzt worden
  (`ttcut-demux`, Lückenerkennung, Fortschritt) statt auf alle 45 Einträge.
  Die Begründung deckte nicht ab, was durch **frühere** Refactors
  miterledigt wurde, ohne dass es jemand nachtrug.
  Nachgeholt: alle 45 Einträge einzeln gegen den Code geprüft (nicht gegen
  `git log`, weil ein Eintrag auch durch einen alten Refactor erledigt sein
  kann). Ergebnis: 1 erledigt, 9 teilweise, 33 offen, 2 veraltete
  Referenzen. Vollständiger Bericht:
  `docs/superpowers/release-v0.82.2/todo-abgleich-v0.82.2.md` (gitignored,
  aber auf gesicherter Platte — CLAUDE_TMP ist es nicht).
  Die zwei veralteten Referenzen waren: der MP3/AAC-Warntext sitzt seit dem
  Task-Pool-Umbau in `data/ttaudioonlycuttask.cpp` statt in
  `TTAVData::doAudioOnlyCut`, und der PTS-Umlauf-Eintrag beschrieb
  `detect_segment_boundaries` weiter im Präsens, obwohl der
  Störzonen-Umbau die Funktion entfernt hatte.

- **Code-Audit (Struktur/DRY/Konventionen), erster Lauf** → **ERLEDIGT
  2026-09-03** (Branch `cleanup/code-audit-2026-09-03`, Skill `code-audit`).
  Sechs Batches, 106 Dateien, +2783/−2902 Zeilen: mechanische Befunde
  (explicit/override/const, Initialisierer, tote Felder), acht gemeinsame
  Helfer statt Kopien (`logHeaderListCreated`, `parseEsRangeList`,
  `removeEmulationPrevention`/`findStartCodePayload`, `videoCodecIdFor`,
  `addTextElement`, `runDirectedSearch`, `tttreeviewutil.h`, Bash-Sonden
  in ttcut-demux), Modulgrenzen (ttcutparameter nach avstream, ttframeinfo.h
  statt Decoder-Header in extern), Headless-Modi und Konstruktor von
  TTCutMainWindow aufgeteilt, `TTNaluParser::mergeFieldPairsPAFF`,
  `docs/conventions.md` mit neun gemessenen Regeln, letzte Tab-Dateien
  expandiert. Gates: Schnitt paket- und hash-identisch zur Referenz auf fünf
  Tux-Fixtures (MPEG-2, H.264 progressiv/PAFF/MBAFF, HEVC), 21 Screenshots
  byteidentisch, ES-Ausgabe von ttcut-demux und Werkzeugausgaben
  byteidentisch; neuer Harness `tools/diag/test_directed_search` (alter und
  neuer Stand identisch). Bewusst nicht gemacht: `TTItemListStorage<T>` für
  die vier Listenklassen — sie unterscheiden sich genau in der
  Signal-Semantik, die eine Schablone verstecken würde. Urteile in
  `docs/code-audit/verdicts.tsv` (358 Zeilen); offen als eigene Projekte:
  Modul-Zyklus, TTFFmpegWrapper-Aufteilung, TTCutMainWindow-Rest,
  `bitRateString()`-Hiding-Defekt. Scanner-Fallen dieses Laufs (cppcheck
  ohne `--library=qt`, Harness-printf als „Mehrheit", Definitions-Regex auf
  qualifizierte Aufrufe) sind im Skill behoben.
- **Code-Audit, dritter Lauf (nach Karte)** → **ERLEDIGT 2026-09-13**
  (Fahrplan Schritt 3; gemergt und gepusht als `0edf34f2`, `9e5511f0`,
  `76bbae80`). Erster Lauf nach der Regel „Karte vor Audit": der Scan vom
  2026-09-05 (2211 Kandidaten) auf die 68 Quelldateien der Karten
  Einstellungen, Stream öffnen/Projekt laden, Wiedergabe und
  Erkennung/Suche gefiltert; sechs Sonnet-Klassifizierer je Modul, 545
  Urteile (277 consolidate, 244 deliberate, 24 documented), 30
  Layer-3-Rulings, die sechs Vertragsbefunde der Karten im Code belegt und
  vom User entschieden. Acht Batches, je ein Commit mit Gate:
  A Werkzeug-Einzeiler (`1441c142`); B `.info`-Helfer
  `TTESInfo::timingForVideo` (`9191a46a`); C Einstellungen-Working-Set
  (`7bfd4a3b`: `syncWorkingSetToCodec`/`encoderDefaultsFor`, Namenstabellen
  `common/ttencodernames.h`, `OutputContainer` entfernt; Befund 1 behoben —
  die Muxer-Seite schreibt nicht mehr live und Abbrechen speichert nicht,
  Gate `test_settings_cancel`); D TTAVData (`cc85a6c8`: `setCurrentAVItem`,
  Abbruch-Slots der Öffnen-Tasks verbunden — eine fehlgeschlagene Spur wird
  gemeldet, das Projekt gilt als geladen, Pool-Semantik unverändert
  (Befunde 3+4, Gate `test_open_track_failure`), `ttClusterIndices`,
  `TTCutList::frameRanges`, `ttRemoveElementaryStreams`,
  `writeTrackSection`, Pool-/Task-Helfer; Gate `test_project_roundtrip`);
  E Wiedergabe (`3504eb3e`: `ttCountBelow`/`extrasBefore`/
  `streamIndexForDisplayIndex`, Befund 5 behoben — die Live-Position trägt
  die Feldbild-Korrektur der Stop-Position; Befund 6 war ein falscher
  Kommentar; Gate `extra_index_rank` auf dem Feldbild-Fixture); F Decoder +
  Suche (`5a7601a0`: `seekAndSkipToAU`, `decodeFrameForAnalysis`,
  `TTCentreBand`, `adoptOrBuildFrameIndex`, `parseH264SpsBasics`/
  `parseH264SliceFieldInfo`, `openFirstAudioStream`; `test_frameindex_dump`
  byteidentisch auf acht Fixtures); G Hauptfenster (`026aa9fb`:
  `launchDirectedSearch`, `pickFileAndRememberDir`, `ensureProgressBar`,
  `ttThemedIcon` an 51 Stellen, `waitForProjectLoad` statt des festen
  2-s-Schlafs); H Einrückung `ttcutmainwindow_headless.cpp` (`8788b25f`).
  Gates je Batch: `run-gates.sh` 73 → 78 PASS (fünf neue Gates),
  `gate_cut_identity.sh` fünf Fixtures paket- und hash-identisch,
  Refactor-Suiten harness/cutter/mpv ref == cand, 21 Screenshots
  byteidentisch bis auf den englischen mplex-Zieltext der Muxer-Seite
  (gewollt) und die Plattenplatz-Ziffern des Schnittdialogs. Befund 2
  (Override überlebt Video B gleichen Codecs) als gewollt in der Karte.
  Store `docs/code-audit/build-verdicts-2026-09-12.py`: 203 consolidate als
  erledigt markiert (die Zeilen wurden von den Batches umgebaut), 74 offen
  — darunter die 14 Größen-Funde, `previewSegmentIndices`/`showPlayState`/
  das MKV-Provider-Setup der Vorschau, die `TTCutProjectData`-Parser und
  bewusst `runDetectionPhase` (fünf Parameter für fünf Zeilen). Vier Karten
  aktualisiert, Karten-Korrektur `centreMeanLuma` (teilt nur die
  Schrittweite). Beobachtet, nicht geändert: fehlgeschlagenes VIDEO + gute
  Spur zuletzt → Projekt „finished" mit null Items (Pool-Exit-Route).
  Offen: Sichttest Wiedergabe (MPEG-2 mit Feldbildern, H.264) durch den
  User, Merge nach `master`, lupdate für die neuen tr()-Strings im
  Release-Skill. Fallen des Laufs: Batch-Dateilisten nie aus `git status`
  ableiten (Batches überlappen in `ttavdata.cpp`); `cmake --build build
  --target diag` baut nicht jeden Harness (`test_extra_index_rank` fehlte in
  der DEPENDS-Liste, ein alter Harness lief zuerst); ein Gate auf Material
  ohne Feldpaare ist leer — der Harness liefert dafür SKIP=77.
- **Code-Audit, vierter Lauf (nach Karte `stream-points.md`)** → **ERLEDIGT
  2026-09-13** (Fahrplan Schritt 5; gemergt und gepusht als `11102883`,
  `f3407532`, `c887becd`). Scan vom 2026-09-13 auf die 26 Quelldateien der
  Landezonen-Karte gefiltert (257 Kandidaten im Scope, 55 nie beurteilt),
  zwei Sonnet-Klassifizierer (data, gui), 55 Urteile (15 consolidate, 31
  deliberate, 9 documented), 12 Layer-3-Rulings; die vier Lese-Befunde der
  Karte im Code belegt. Fünf Batches, je ein Commit mit Gate: A Mechanik
  (`3ce254f4`: `explicit`, `static`, `const`, Key_B/Key_F-Fallthrough,
  `tr("Marker (manual)")` statt des deutschen Literals); B Analyse-Start und
  Logo-Lader (`f2198216`: `startAnalysisTask` verdrahtet `finished`/`aborted`
  an den Zähler **und** an `deleteLater` — die beiden Stream-Point-Worker
  lebten bis dahin nach jeder Analyse weiter; `onPointsDetected` statt zwei
  identischer Slots; `createAnalysisWrapper`; ein markad-Lader
  `loadMarkadLogoProfile` für Dateidialog, Projekt und Autoload, MPEG-2
  dekodiert weiter über das Vorschaufenster; Statustext „could not be
  loaded" statt „verified"); C Daten (`613a132b`:
  `TTAVItem::findAudioRepairOverlapping`, `applyPending` für Sprache/Delay
  frisch geöffneter Spuren, `TTCutList::isH26xCut`); D Navigation
  (`91dba022`: `wireSearch`/`startSearch`/`setSearchRunning` für die drei
  gerichteten Suchen, neun Slots und drei statische Setter weg; Wegwerf-
  Prüfprogramm belegte Signal-Argumente, Abbruch-Signale, Sperre und
  Laufzustand); E Zeitspalte (`0400b9a0`:
  `TTStreamPointModel::setExtraFrameIndices`, Anzeige = (Index − Extras
  davor) / fps wie Navigation und Schnittliste; Gate
  `test_streampoint_model_time`). Gates je Batch: `run-gates.sh` 78 → 80
  PASS (`analysis_task_lifetime`, `streampoint_model_time`),
  `gate_cut_identity.sh` fünf Fixtures identisch, Refactor-Suiten
  harness/cutter/mpv ref4 == Batch, 21 Screenshots byteidentisch bis auf
  die Plattenplatz-Ziffern des Schnittdialogs. Rescan nach dem Umbau: 12 neu
  im Scope — zehn Verdrahtungs-Idiome mit geänderter Standortzahl, das
  `applyPending`-Paar (konsolidierte Form), ein cppcheck-Fund (`vs` nur noch
  Nullprüfung, behoben); zweiter Rescan
  brachte einen aufgeschobenen Kandidaten nach (setTabData-Idiom dreier
  Einstellungsseiten, deliberate), der dritte keinen mehr — konvergiert. Store
  `docs/code-audit/build-verdicts-2026-09-13.py` (67 Zeilen, alle 15
  consolidate erledigt). Karten: `stream-points.md` (vier Kandidaten
  erledigt, drei Pitfalls ersetzt, neuer Pitfall „unbekannter `<Type>` wird
  `ManualMarker`"), `detection-and-search.md`,
  `stream-open-project-load.md` (Slot-Name), `playback.md` und
  `settings-state.md` per Symbol-Grep geprüft, alle fünf auf HEAD
  gestempelt. Belege, die den Gate-Apparat änderten: LeakSanitizer sieht
  das Worker-Leck NICHT (Signalverbindungen halten die Objekte erreichbar)
  — der Harness treibt die echte Methode mit einem endenden und einem
  abbrechenden Dummy-Task und schlägt ohne die `deleteLater`-Zeilen fehl
  (gegengeprüft); `gate_refactor_identity.sh` isoliert seit `60af547d`
  `XDG_CONFIG_HOME`/`XDG_CACHE_HOME` (eine Nutzer-Einstellung cabac=0→1
  brach den Vergleich) und maskiert seit `f6733f06` die libx264-Statistik
  des Falls `previewcut_video`, dessen Abbruch mitten im Encode landet
  (P:10/11/13 auf demselben Baum). Nicht erklärt: ein Screenshot-Lauf
  zeigte das Statuslabel des Marker-Widgets unübersetzt („Analysis
  running..."), der Wiederholungslauf war byteidentisch zur Referenz; Batch
  B berührt weder das Widget noch `trans/`. Offen: lupdate für die neuen
  tr()-Strings im Release-Skill.
- **Code-Audit, fünfter Lauf (nach Karte `project-lifecycle.md`)** → **ERLEDIGT
  2026-09-13** (Fahrplan Schritt 7; gemergt und gepusht als `1e4fdcac`,
  `d180146d`, `40ee2563`). Scan auf die 12 Quelldateien der Projekt-Lebenszyklus-Karte
  gefiltert (240 Kandidaten im Scope, davon 26 nie beurteilt, 30 aus früheren
  Läufen offen), drei Sonnet-Klassifizierer (common, data, gui), 26 Urteile
  (2 consolidate, 18 deliberate, 6 documented), beide Karten-Redundanzen und
  alle vier Vertragsbefunde im Code bewiesen. Vier Batches, je ein Commit mit
  Gate: A ungenutzter Getter `TTSettings::audioOnlyFormat` (`fc4dd533`; jeder
  Leser nimmt die Working-Set-Variante); B Hauptfenster (`ea7f763a`:
  `startDetectorTask<Task>` für die vier Detektor-Starts, `askProjectFileName()`
  für beide Speichern-Aktionen — ein abgebrochenes „Speichern unter" löscht das
  Speicherziel nicht mehr —, `recentFilesChanged` ans Menü statt des Laufs über
  alle Fenster); C Ladekette (`01c6116f`: `deserializeAVDataItem` meldet, wie
  viele `<Video>` einen Task gestartet haben, bei null beendet `readProjectFile`
  den Ladevorgang selbst; vorher blieb das Lade-Flag für den Rest der Sitzung
  gesetzt und blockierte den Anomalie-Scan); D Beenden (`5e47997b`: `onFileExit`
  ist nur noch `close()`, `onFileSave` meldet, ob geschrieben wurde, und der
  Beenden-Dialog hält das Fenster offen, wenn nichts geschrieben wurde). Gates:
  `run-gates.sh` 80 → 84 PASS (`project_load_rejected`, `exit_cancel`,
  `exit_discard`, `exit_savefail`), `gate_cut_identity.sh` fünf Fixtures
  identisch, Refactor-Suiten harness/cutter/mpv == ref5, 21 Screenshots
  byteidentisch bis auf die Plattenplatz-Ziffern. Rescans nach dem Umbau: 16 neu
  im Scope (Idiom-Klassen mit geänderter Standortzahl plus drei echte neue
  Formen, davon zwei offen: die drei Parse-Wächter in `TTCutProjectData` — am
  2026-09-14 mit `3c888bf1` geschlossen: `parseSectionHeader` trägt Knotenzahl,
  `<Order>` und den über `resolveProjectPath` geprüften `<Name>` für alle drei
  Sektionen, der Sektionsname reist als Parameter mit, damit die Meldungen
  wortgleich bleiben; `test_project_load_rejected` fährt seither auch die
  `<Audio>`/`<Subtitle>`-Wächter, material-frei über ein `<Video>` mit
  wohlgeformtem, aber nicht vorhandenem Pfad), der zweite Rescan keiner mehr. Store
  `docs/code-audit/build-verdicts-2026-09-13-run5.py`. Sechs Karten geprüft,
  aktualisiert und gestempelt. **Zwei Messkorrekturen dieses Laufs:** (1) Befund
  C3 „Menü-Beenden beendet trotz Cancel" stimmt für Qt 6.10.2 nicht — ein
  15-Zeilen-Programm zeigt, dass `qApp->quit()` selbst ein `closeEvent` auf die
  offenen Fenster schickt und die Schleife weiterläuft; die alte Fassung fragte
  bei Cancel also zweimal. Der echte Datenverlust lag im Zweig „Speichern": ein
  abgebrochener Dateidialog schrieb nichts, das Fenster schloss trotzdem.
  (2) Der neue Harness `test_project_load_rejected` stürzte im ersten Lauf ab und
  legte damit einen vorbestehenden Defekt offen: `TTAVData::mpProjectData` war
  nie initialisiert (der alte Code löschte den Zeiger nie, deshalb fiel es nicht
  auf). Gate-Infrastruktur: `gate_refactor_identity.sh` maskiert jetzt die
  Zeitrace-Zeilen der beiden abbrechenden Vorschau-Fälle (zwei Läufe desselben
  Baums unterschieden sich dort), und der Screenshot-Vergleich nimmt eine
  abweichende Aufnahme ein zweites Mal auf, bevor er sie meldet — das
  unübersetzte Statuslabel trat je einmal in Lauf 4 und 5 auf und war in 11
  Wiederholungen nicht reproduzierbar (Ursache offen).
- **Dead-Code-Audit — zwei Läufe** → **Erstlauf 2026-07-12, zweiter Lauf
  2026-08-02 (v0.78.0)**
  - **Erstlauf** (Branch `cleanup/dead-code-audit`): ~2.185 Zeilen in den
    Batches A–K entfernt, Runde-2/3-Rescan bis Konvergenz, `--auto-cut`-QC
    bit-identisch zu master (161.844 Pakete). Beispiel-Altfund: `TTCutAudioTask`
    stand nach der v0.60.0-libav-Migration vom 2026-02-21 noch rund zwei Monate,
    bis `f2c4412` am 2026-04-25.
  - **Zweiter Lauf** (Branch `cleanup/dead-code-audit-2026-08`, gemergt
    `99fddc6c`): 677 Zeilen und 16 Bilddateien in neun einzeln geprüften
    Schritten. Größter Fund `TTProcessForm` — in jeden Build kompiliert, nie
    instanziiert, Zeiger dauerhaft null, zwei von drei Methoden auf
    Doc-Kommentare geschrumpft; der Linker verwarf sogar das moc-Metaobjekt.
    Dazu sechs nie geworfene Exception-Klassen, `TTH264PPS`/`TTH265PPS`, drei
    vom Linker verworfene Methoden, 13 Ressourceneinträge und zwei Includes
    (einer davon erst in Runde 2 transitiv tot geworden).
  - **Zwei Werkzeug-Funde wogen schwerer als die Zeilen.**
    (1) `avstream/ttac3audioheader.h` war ISO-8859 kodiert — ein einziges `ü`
    in einem Kommentar —, weshalb `grep` die Datei als binär überspringt und
    **jedes „null Referenzen"-Urteil zunächst über einem Baum ohne diese Datei
    fiel**. Aufgefallen erst, als eine Klasse „nirgends definiert" schien,
    obwohl das Projekt sie baut. Seither UTF-8 (`a2705aba`), einzige
    Nicht-UTF-8-Quelle im Projekt.
    (2) Der eingelagerte ffmpeg-Quellbaum im Projektwurzelverzeichnis lieferte
    699 der 780 Rohkandidaten; er liegt jetzt unter `/usr/local/src/`.
  - **Falsch-Positive, die keine sind:** `tools/diag/*` hat ein eigenes
    Build-Target (`make diag`) und ist damit lebendig — ebenso Methoden, die nur
    von dort aufgerufen werden. Basisklassen kann der Linker nicht verwerfen,
    ein `gc-sections`-Treffer auf eine *virtuelle* Methode beweist also nichts.
  - **Prüfverfahren:** jeder Batch mit gewischtem Build-Verzeichnis gebaut
    (`make clean` genügt nicht — eine überlebende `obj/*.o` kann ein
    falsch-grünes Binary linken), Scanner bis zur Konvergenz (Runde 3 ohne neue
    Funde), Abschluss-Gate `--auto-cut` paketweise bit-identisch zu master
    (1202 Video-, 2003 Audiopakete). Wiederkehrender Lauf: Skill
    `dead-code-audit`.
  - Bereits im Erstlauf miterledigt: veraltete Doc-Kommentare zu `isBlackAt`
    (`73acdf0`), die verwaiste statische `histogramDifference`-Kopie in
    `ttmpeg2window2.cpp` (`17b2ca99`, v0.75.0) und die toten
    `AcmodInfo::cutInChangeTime`/`cutOutChangeTime` (`f4d4e66`; Umsetzungsweg
    oben unter „Burst-Erkennung: behobene Defekte“). **Offen geblieben** ist
    allein die doppelte Mehrheits-acmod-Logik — steht in `TODO.md`.

- **Security Audit Findings beheben** → **25/25 FIXED** (2026-03-28, commits aea1809 + 66eacb2)
  - Siehe [docs/security-audit-2026-03-02.md](docs/security-audit-2026-03-02.md) für alle Findings

- **Code-Review-Follow-ups Redundanz-Branch** → **DONE (2026-07-25,
  branch `refactor/code-review-followups`)**
  - ~~Alle-Spuren-Überladung für `cutAudioTracks`~~ → `4c56d9d9`: Convenience-
    Überladung baut die All-Tracks-Liste und leitet weiter; Boilerplate an 3
    Stellen (doMpeg2Cut/doH264Cut/doAudioOnlyCut) entfernt. Verhaltensneutral.
  - ~~`outPath`-Lambda-Seiteneffekte (Datei-Löschen, statusReport)~~ → `6026f0ab`:
    `outPath` ist überall reine Pfad-Funktion; die Stale-Output-Löschung ist im
    Helfer zentralisiert (einheitlich mit Warn-Log), Fortschritt via neuem
    optionalem `beforeCut`-Hook. Audio-Ausgabe unverändert, nur Diagnose-Logs
    vereinheitlicht (nicht bit-identisch — bewusste Vereinheitlichung).
  - ~~`tools/diag/Makefile` Glob gegen alle obj/*.o~~ → `202160b7`: Kopplung
    `TTMpeg2VideoStream`↔GUI/mpv ist **nicht real** (per Archiv-Link-Map belegt:
    22 interne Objekte, 0 GUI/mpv). Glob durch kuratierte Liste ersetzt,
    Qt5Widgets/Xml/Network/OpenGL/mpv aus den pkg-Libs entfernt; neue GUI/mpv-
    Abhängigkeit im Cut-Pfad bricht jetzt hier den Link statt still absorbiert.

- **Systemanforderungen dokumentieren** → **DONE (2026-07-31, `7f88d484` +
  Wiki `9b3d915`, v0.77.0)**
  - README und `Installation.md` haben jetzt eine Anforderungstabelle
    (Betriebssystem, Architektur, Qt, libav, libmpeg2, Grafik) plus einen
    Absatz zum Plattenplatz.
  - Dabei zwei echte Fehler gefunden, keine reine Fleißarbeit: in der
    Installationszeile fehlten `libqt5opengl5-dev` (`QT += opengl`) und
    `libmpv-dev` (`PKGCONFIG += mpv`) — ohne die bricht schon `qmake` ab;
    `debian/control` führte beide korrekt, nur die Doku hing hinterher. libmpv
    stand außerdem noch unter „optional: Video-Vorschau", obwohl es seit
    v0.71.0 fest gelinkt ist. Raus flog die Behauptung, Wayland brauche
    `QT_QPA_PLATFORM=xcb`.
  - **Der TODO-Vorgabe „Architektur (x86_64)" wurde bewusst nicht gefolgt:**
    `debian/control` deklariert `linux-any`, und im Quelltext gibt es weder
    Intrinsics noch `__x86_64__`-Zweige. Dokumentiert ist daher „getestet wird
    auf x86_64", nicht „erfordert". Die libav-Untergrenze 5.1 hängt an
    `AVChannelLayout`.
  - **Nicht gemessen, sondern hergeleitet:** die Platzangabe (Faustregel
    Zweieinhalbfaches der Aufnahme) folgt aus der Pipeline —
    `createTempMkvForPlayback` übergibt die vollen Dateipfade, muxt also den
    ganzen Strom, keinen Ausschnitt. Eine echte Speichermessung an großem
    Material steht aus.

- **ttcut-ng-Kommandozeilenoptionen im Wiki dokumentieren** → **DONE** (Quickstart.md, 2026-06-03)
  - Nutzerrelevante Optionen (`<datei>`, `--project`, `--help`) als Abschnitt
    in `Quickstart.md` dokumentiert; Entwickler-/QC-Flags (`--screenshots`,
    `--auto-cut`) bewusst als intern gekennzeichnet. Erster Fund des neuen
    `wiki-audit`-Skills.

- **Fresh-Open-Dialoge ohne `mNonInteractive`-Guard** → **KEIN DEFEKT
  (nachgemessen 2026-07-31)**
  - Behauptung war: `showExtraFrameClusterDialog` (`data/ttavdata.cpp:724`)
    ruft `msgBox.exec()` ungeschützt und blockiert damit einen headless
    Fresh-Open. Beim Nachsehen fand sich ein **zweiter** ungeschützter Dialog
    direkt in `openAVStreams` (`:457`, „Import as Stream Points").
  - Beide hängen am Fresh-Open, wenn auch verschieden: der Regionen-Dialog
    steht in `openAVStreams` selbst, der Cluster-Dialog läuft erst in
    `onOpenVideoFinished` (`:749`) — der Frame-Index existiert vorher nicht —
    und nur für Items, die `openAVStreams` in `mpPendingExtraFrameDialog`
    markiert hat (`:422`), weshalb ein Projekt-Reload stumm bleibt.
  - Der Guard wäre trotzdem wirkungslos: `openAVStreams` hat genau einen
    Aufrufer (`onReadVideoStream`, `gui/ttcutmainwindow.cpp:705`), erreichbar
    aus dem Menü und über ein positionales CLI-Argument
    (`gui/ttcutmain.cpp:222`). `setNonInteractive(true)` steht genau einmal im
    Baum (`runAutoCutMode`, `ttcutmainwindow.cpp:1424`), und dieser Modus
    verlangt `--project` (`ttcutmain.cpp:189`), lädt also über
    `openProjectFile`. Auf dem Pfad mit den Dialogen ist `mNonInteractive`
    damit immer `false`. `--screenshots` setzt das Flag gar nicht, lädt aber
    ebenfalls über ein Projekt.
  - Ein headless Fresh-Open müsste erst gebaut werden. Der naheliegende Weg —
    `--auto-cut` ohne `--project`, mit positionaler Videodatei — ist am
    2026-07-31 als sinnlos verworfen worden. Ohne diesen Modus gibt es nichts
    zu schützen; kämen die Dialoge je auf einen headless Pfad, wären **beide**
    zu behandeln, beim Regionen-Dialog zusätzlich mit der Festlegung, welcher
    Zweig ohne Nutzer gilt.
  - Herkunft: Task 6 des `demux-defect-repair`-Feature-Ledgers
    (`docs/superpowers/sdd/progress.md`).

- **qmake → CMake-Migration (Ninja)** → **DONE (2026-08-02, branch
  `feature/cmake-migration`)**
  - Bausystem vollständig auf CMake (Ninja-Backend) umgestellt:
    `qmake ttcut-ng.pro && make` → `cmake -B build -G Ninja && cmake --build
    build`, Binary jetzt `build/ttcut-ng`. Alle qmake-Bauartefakte (`.pro`,
    `moc/`, `ui_h/`, `obj/`, `res/`) entfernt; `compile_commands.json`
    entsteht ab jetzt automatisch bei jedem Konfigurationslauf (kein `bear`
    mehr nötig).
  - Qt6-Veraltungs-Gate `QT_DISABLE_DEPRECATED_BEFORE=0x060000` scharf
    geschaltet, **null Codeänderungen nötig** — der Qt5-Build kompiliert
    unverändert durch. Schließt Schritt 2 („Veraltungs-Gate im Qt5-Build
    einschalten") des Qt6-Migrationsplans in `TODO.md`.
  - `tools/diag/`: die pro-Test kuratierten Quelllisten aus dem alten
    Makefile wurden 1:1 in CMake-Ziele übernommen (bewusst keine gemeinsame
    Archiv-Library — jede neue GUI/mpv-Abhängigkeit im Cut-Pfad soll als
    Linker-Fehler auffallen, nicht still durchgereicht werden). Die Guard-
    Absicht bewährte sich dabei einmal real: `common/ttthreadtask.h` erreichte
    zuvor `gui/ttprogressbar.h` → `QDialog` → `ui_ttprogressform.h`; dieser
    Include-Pfad existiert inzwischen nicht mehr, wodurch die bisherigen
    Handbau-Kommentare in `tools/diag/test_task_cleanup_order.cpp` und
    `tools/diag/test_pool_crossthread.cpp` eine falsche Begründung nannten
    (korrigiert im selben Zug wie die übrigen toten Pfade `-I../../moc`).
  - QC-Beleg: A/B byte-identisch für ES + Audio (H.264-Tux-Testvideo,
    395-Paket-PTS/DTS-Liste identisch vor/nach der Migration).
  - Debian-Paket gebaut und geprüft (`build-package.sh` → `dpkg-buildpackage`).
  - Belege: `.superpowers/sdd/2026-08-02-cmake-migration/` (Task-Briefs/
    -Reports, Review-Diffs), `final-fix-report.md` für die abschließende
    Fix-Welle.

- **Qt5 → Qt6-Migration** → **DONE (2026-08-04, branch
  `feature/qt6-migration`)**
  - **Ausgangslage (gemessen 2026-08-02, 210 Quelldateien + 26 `.ui`):** keiner
    der üblichen Qt6-Blocker im Code (kein `QRegExp`, `QTextCodec`,
    `QDesktopWidget`, `QGLWidget`, `QLinkedList`/`QStringRef`, `setMargin()`,
    `toSet()`/`fromList()`, `qSort`, keine High-DPI-Attribute). C++17 stand
    bereits in `CMakeLists.txt`.
  - **Schritt 1 — Rückfallpunkt:** Tag `qt5-final` auf dem letzten Qt5-Stand
    (v0.79.0) gesetzt und gepusht, bevor der erste Qt6-Commit fiel.
  - **Schritt 2 — Risiko libmpv-Render-Backend zuerst geprüft:** in der
    Machbarkeitsprobe (2026-08-03) lief die Wiedergabe im Qt6-Probe-Binary
    unverändert (User-abgenommen, Wayland nativ) — der
    `QOpenGLWidget`-Umbau in Qt6 verträgt sich mit dem mpv-Render-Kontext.
  - **Schritt 3 — Machbarkeitsprobe:** Configure inkl. AUTOMOC/AUTOUIC aller
    26 `.ui` auf Anhieb grün (Qt 6.10.2, zusätzliche Komponente
    `OpenGLWidgets`). 52 Build-Fehler kollabierten auf drei Einzeiler
    (`QStringList`-Forward-Declaration → `<QtContainerFwd>`,
    `QVariant::type()` → `typeId()`, `QLibraryInfo::location()` → `path()`).
  - **Schritt 4 — Umsetzung, fünf Commits:**
    - `63103ea2` — Cast der codec_id für `av_parser_init` (vorbestehender
      Clean-Build-Bruch mit neuerem libavcodec, unabhängig von Qt6).
    - `6c5a747b` — Umstellung auf Qt6: `find_package(Qt6 6.7 REQUIRED
      COMPONENTS Core Widgets Gui Xml OpenGL OpenGLWidgets)`, `QT +=
      network` entfernt (ungenutzt), die drei Einzeiler aus der
      Machbarkeitsprobe.
    - `b1e65bcf` — Veraltungs-Gate von `0x060000` auf `0x060700` angehoben
      und alles gefixt, was der höhere Gate als Fehler/Warnung markierte:
      4× `QCheckBox::stateChanged` → `checkStateChanged` (Slots auf
      `Qt::CheckState` umgestellt: `ttcutsettingslogging`,
      `ttcutsettingsencoder`, `ttcutsettingsmuxer`, `ttprogressbar`);
      `data/ttavdata.cpp` — der Audio-Burst-Warndialog von der entfernten
      `QMessageBox::warning(parent, title, text, button0Text,
      button1Text)`-Überladung auf die `QMessageBox`-Instanz +
      `addButton(..., role)`-API portiert, mit bewusster
      Verhaltensänderung: Esc schließt den Dialog jetzt als Cancel
      (RejectRole) statt (wie vorher über die alte Überladung, Esc → −1 →
      `ret != 1` → „Cut anyway") den gewarnten Schnitt lautlos zu starten;
      `extern/ttmplexprovider.cpp` — `QFile::open()` ist jetzt
      `[[nodiscard]]`, `writeMuxScript()` prüft das Ergebnis und
      loggt+returned bei Fehlschlag; `QMouseEvent::pos()` →
      `position().toPoint()` (`mpeg2window/ttmpeg2window2.cpp`,
      `gui/ttcurrentframe.cpp`); zusätzlich, außerhalb der ursprünglichen
      Liste, `QLabel::pixmap(Qt::ReturnByValue)` entfernt (Qt6 liefert
      `pixmap()` bereits by value). **Verbleibender Diagnose-Hinweis (als
      G1-Ausnahme akzeptiert, Spec C.5):** GCC-15
      `-Wsfinae-incomplete=1`-Note für `TTAVItem` (`data/ttavlist.h`), eine
      Folge von AUTOMOCs `mocs_compilation.cpp`-Konkatenationsreihenfolge
      (Vorwärtsdeklaration vor der vollständigen Definition in einer
      früheren moc-Übersetzungseinheit) — kein lokales Include-Problem,
      Fix würde CMakeLists.txt-Quelllistenreihenfolge zur Beeinflussung von
      AUTOMOC-Internals ausnutzen, außerhalb des Scopes.
    - `0cef32ba` — Übersetzungen mit den Qt6-`lupdate`/`lrelease`-Werkzeugen
      aufgefrischt.
    - `408586e5` — Debian-Paket auf Qt6 umgestellt (`debian/control`:
      `qtbase5-dev`/`qttools5-dev-tools` → `qt6-base-dev`/`qt6-l10n-tools`;
      `debian/rules` entsprechend angepasst).
  - **QC-Gate: PASS 3/3** (2026-08-04, `qc-qt6.sh`, Log
    `/usr/local/src/CLAUDE_TMP/TTCut-ng/qt6-qc/qc-result-20260804.log` [Material verloren 2026-08-16]) —
    Kandidat (Qt6-Binary) gegen den `qt5-final`-Baseline-Binary, je Codec
    Dauer/Paketzahlen identisch und Video- **und** Audio-Paketlisten
    bit-identisch:
    - H.264: 301 Video-, 94 Audiopakete, BIT-IDENTISCH.
    - MPEG-2: 1202 Video-, 2003 Audiopakete, BIT-IDENTISCH.
    - HEVC: 1162 Video-, 726 Audiopakete, BIT-IDENTISCH.
  - **Warum sich der Sprung über die reine Versionsanhebung hinaus lohnen
    sollte — Ergebnis negativ:** Qt6 spricht `wp_fractional_scale`, Qt5
    nicht; das war die Hypothese zum KWin-Anzeigefehler unter „Known
    Limitations" in `TODO.md`. **Widerlegt in der Machbarkeitsprobe
    (2026-08-03):** das Qt6-Probe-Binary bindet
    `wp_fractional_scale_manager_v1` nachweislich (WAYLAND_DEBUG-Mitschnitt)
    — der Fehler tritt trotzdem auf. Ausgeschlossen ist damit nur die
    Hypothese „Ursache im Qt5-Skalierungspfad"; die Zuordnung KWin vs.
    TTCut-spezifischer Auslöser bleibt offen (weiter unter „Known
    Limitations" in `TODO.md`, nicht Teil dieser Migration).
  - **Nebenbefund aus der Machbarkeitsprobe:** Standbild und mpv-Play-Bild
    stellen 4:3-Material auf dem Qt6-Probe-Binary unterschiedlich dar (Qt5
    zeigt es ebenfalls, nur anders gelagert) — als eigener Low-Priority-Punkt
    in `TODO.md` weitergeführt, kein Migrations-Blocker.
  - **Bauverfahren:** CMake war bereits durch die qmake→CMake-Migration
    (siehe oben) entschieden; die Qt6-Migration hat kein neues Bausystem
    gebraucht, nur `find_package(Qt6 ...)` in der bestehenden
    `CMakeLists.txt`.
  - Belege: `.superpowers/sdd/2026-08-03-qt6-migration/` (Task-Briefs
    /-Reports je Schritt), QC-Werkzeug und -Log unter
    `/usr/local/src/CLAUDE_TMP/TTCut-ng/qt6-qc/` [Material verloren 2026-08-16].

- **Subagent-Driven Development: Build-Permissions für Subagents** → **Konfiguriert 2026-05-19**
  - `.claude/settings.local.json` (lokal, gitignored) erweitert um `Bash(make:*)`,
    `Bash(make clean:*)`, `Bash(qmake:*)`, `Bash(bear -- make:*)`, `Bash(lrelease:*)`.
  - `Bash(bear:*)` und `Bash(lupdate:*)` waren bereits drin.
  - Bei nächstem Subagent-Driven-Run verifizieren ob ausreichend.

- **Acht Karten ganz am Code gelesen (erste Stufe der vollen Kartenprüfung)** →
  **ERLEDIGT (2026-10-11)**, Zweig `docs/map-full-check`.
  - Anlass: vor v0.86.0 waren alle 29 Karten frisch gestempelt, aber nur an
    den Stellen geprüft, die eine Änderung berührt hatte; drei alte
    Fehlaussagen waren dabei nur zufällig aufgefallen.
  - Vorgehen: je Karte ein Agent mit dem Auftrag, jede Zeile der
    Kantentabelle, jede Diagrammkante, jeden Vertrag, jeden Fallstrick und
    jeden Redundanz-Eintrag an der genannten Funktion zu lesen. Messwerte
    und datierte Urteile waren ausgenommen (am Code nicht prüfbar). Jede
    Berichtigung wurde danach in der Hauptsitzung am Code gegengelesen; keine
    musste zurückgenommen werden. Kontrolle: alle acht Diagramme rendern,
    alle Tabellenzeilen haben die Spaltenzahl ihrer Tabelle, keine
    Zeilennummern.
  - Karten: `smart-cut`, `project-lifecycle`, `audio-cut-timing`,
    `progress-reporting`, `detection-and-search`, `frame-order`, `mpeg2-cut`,
    `ttcut-demux`. Jede hatte Fehlaussagen; von den Agenten als Berichtigung
    gezählt: 15 (`project-lifecycle`), 9 (`audio-cut-timing`), 18
    (`smart-cut`), 25 (`progress-reporting`), 13 (`detection-and-search`),
    26 (`ttcut-demux`); `mpeg2-cut` 11 von 24 Tabellenzeilen und 4
    Verträge, `frame-order` 18 von 26 Tabellenzeilen und 11 von 16
    Verträgen.
  - Die gewichtigsten Fehlaussagen, die der Code widerlegt:
    - `frame-order`: viele Zeilen nannten den Navigationsindex für H.26x
      „DECODE order“ — er ist für alle Codecs eine Anzeigeposition
      (`TTH26xVideoStream::createIndexList`, `sortDisplayOrder`); die Kante
      `onSetCutIn` → `TTCurrentFrame` gibt es nicht (`setCutIn` hat keinen
      Empfänger).
    - `smart-cut`: MMCO-Neutralisierung nur für PAFF (`isPAFF() ? 32 : 0`),
      nicht für den ganzen Unification-Zweig; `forced-idr` wird nur im
      H.264-Zweig von `setupEncoder` gesetzt; Abbruch-Abfrage an 7 Stellen,
      nicht 8; `selectFramesByDisplayOrder` deckelt zusätzlich bei
      `au < streamCopyLimit`.
    - `progress-reporting`: `TTThreadTask::onStatusReport` teilt nicht durch
      `mTotalSteps`; die Restzeit wird nur bei `Step` gesetzt;
      `TTCutVideoTask::onUserAbort` ruft `setAbort(true)`.
    - `mpeg2-cut`: `checkIFrameSequence` sucht vorwärts nach dem nächsten
      Sequenzkopf und kopiert bis zum Kopf danach; `encode.avi` wird
      nirgends geschrieben; der Abschluss läuft über `finishMpeg2Cut`.
    - `ttcut-demux`: TTCut-ng bündelt Tonlücken mit der Einstellung
      `extraFrameClusterGapSec` (Vorgabe 5 s), nicht mit 2×fps;
      `first_video_pts` ist `SLOT_V0`, sobald die Slot-Tabelle steht;
      neun genannte Funktionen und Gates gab es seit der Slot-Regel nicht
      mehr.
    - `project-lifecycle`: `closeProject` hat fünf Aufrufer, nicht vier;
      `sortMarkerByOrder` gibt es nicht; `readXml` behandelt ein erstes
      Element, das nicht `Version` heißt, anders als beschrieben.
  - Nebenergebnis für `CLAUDE.md` (zwei Aussagen berichtigt): `forced-idr=1`
    setzt `setupEncoder` nur für libx264. Für H.265 gemessen
    (`tools/diag/test_smartcut_seam` auf `tux_hevc4k_cra_test.265`,
    Schnitt 37–283 und 37–291, libx265 4.3): das erste Bild des neu
    kodierten Endstücks ist `IDR_N_LP` (NAL-Typ 20), davor steht das EOB;
    am Anfang steht ein CRA, weil die RASL-erhaltende Naht das IDR des
    Encoders mit Absicht herabstuft (`rewriteHevcEncoderPacket`). Nicht
    gemessen: der H.265-Anfang ohne diese Naht (Standardweg). Und
    `seekToFrame()` springt nur außerhalb des Suchmodus (`mSearchMode`) auf
    das Schlüsselbild davor.
  - Aus den Karten herausgenommene Passagen über behobene Fehler
    (wörtlich; in der Karte steht jetzt das heutige Verhalten):
  - `docs/code-map/project-lifecycle.md`:
    - Zeile `onFileSaveAs` → `onFileSave`: „until `ea7f763a` the empty dialog result was assigned and a project that had a save target lost it.“
    - Zeile `onOpenProjectFileFinished` → recent list: „that is the whole refresh since `ea7f763a` (before, `insertRecentFile` walked `QApplication::topLevelWidgets()` and the signal had no receiver).“
    - Fallstrick „A project that starts no video ends as aborted“ (`01c6116f`): „Before that the load stayed open for the rest of the session and the `TTCutProjectData` object was left behind — `readProjectFile` deletes a previous one now, which needed `mpProjectData` to be initialised at all (it was not).“
  - `docs/code-map/mpeg2-cut.md`:
    - Zeile `encodePart` → Temp-Dateien: „Until 2026-08-12 both names sat directly in the shared directory and the cleanup deleted every `encode.*` it found — a concurrent instance's files included. Reading back a foreign file yielded a header list without a sequence header and killed the process;“
    - Fallstrick „`encodePart()` temp files“: „A hardcoded basename `encode.*` directly in the shared `TTSettings::tempDirPath()`, cleaned up by a glob that deleted every `encode.*` it found. Live, not latent: a second concurrent *process* (a second harness, a second TTCut-ng window) sharing the same temp dir collided — not same-process threading, which the old wording wrongly cited as the mitigation.“
    - Zeile `onCutFinished` → `cutFinished` (`9da00f13`): „Until `9da00f13` the `emit` was missing entirely, so MPEG-2 cuts showed no completion dialog and a headless run never terminated.“
    - dieselbe Zeile: „reading `mpCutList->at(0)` when it is empty would be an out-of-range `QList::at()` (`Q_ASSERT`-abort in debug, UB in release).“
    - Zeile `encodePart` → `TTTranscodeProvider`: „since 2026-09-24 (before, everything but 24/25/30 fps read as 25)“
    - Absatz zur Feldbild-Kodierung, Verbraucher-Reihenfolge: „`.info` is tried first and the parser list was only a fallback when `.info` was empty.“
  - `docs/code-map/smart-cut.md`:
    - Fallstrick „Who owns the engine“: „**Fixed (`bf6fd1dd`, 2026-08-12):** `operation()` must not clear-then-delete the shared engine at three separate call sites (init failure, catch, end of function) and had a fourth exit — the loop-top `isAborted()` throw — with none, leaking the engine and every decoded frame it held on a cancel landing *between* two preview clips (measured ~535 MB). Fixed by moving the clear-then-delete order into one `releaseEngine` lambda and covering every exit with a `qScopeGuard` (`engineGuard`); the explicit calls at the init-failure branch and at the end of the function are now idempotent no-ops once the guard has already run. `TTCutPreviewTask` also gained a destructor releasing `cutVideoTask` and `mpPreviewCutList`, neither of which had an owner before.“
    - Fallstrick „`av_packet_alloc` failure“ (`851e2286`, 2026-08-15): „an allocation failure must not `break` out of the per-AU/per-frame loop; the function then fell through to its normal drain-and-`return true` path, silently truncating the segment while still reporting success. Both call sites now `setError(...)` and `return false` instead — the same shape `flushEncoder`'s own `av_packet_alloc` check already had.“
  - `docs/code-map/progress-reporting.md`:
    - Zeile Abbruch (`TTCutVideoTask::onUserAbort`): „a cut list with one long entry was effectively unabortable until `1f372cca`.“
  - `docs/code-map/frame-order.md`:
    - Fallstrick `skipCurrentFrame`: „Pitfall this replaces: the prior version dropped the packet on send-EAGAIN instead of retaining it, so under a B-hierarchy the decoder's output queue never drained via the correct API sequence — every remaining packet in the file was read and dropped one by one, the skip-loop's target decode-order tag never appeared, and one `decodeFrame()` call degraded into a full-file read-and-discard (measured: minutes on UHD HEVC).“
    - Fallstrick `seekAndSkipToAU`: „**Pitfall this replaces (fixed `8582c27d`, 2026-09-11):** before this fix, `decodeFrameYUV` ran its own separate inline skip loop bounded only by `mBundle.index.size()` (the whole file) with no cancel poll at all — the same "full decode to EOF" failure class the `skipCurrentFrame()` EAGAIN fix above addresses, but reachable specifically through the frame-search path (`TTFrameSearchTask`, `TTSearchTask`, both outside this map's `sources:`), and on that path uncancellable mid-decode until the search tasks' abort flags were wired in as cancel tokens (`f61baed4`, same date). `decodeFrame` itself already had the tight bound at `base_commit`, just not yet factored into a function shared with `decodeFrameYUV`.“
    - Fallstrick `moveToNextPIFrame`/`moveToPrevPIFrame`: „Pitfall (pre-v0.72.2): a plain `min` let the `-1` sentinel win every comparison, so standing on the **last I-frame** (no further I → `pos_i == -1`) yielded `-1`, and the return guard `(index >= 0) ? … : current_index` left the position unchanged — the P button did nothing even though P-frames still followed. `moveToPrevPIFrame`'s `max` was already immune (−1 loses a max) but was made explicit for symmetry.“
    - Vertrag `TTVideoIndexList` (H.26x): „(Corrected 2026-09-04: this row claimed `displayOrder(i) == i` with no POC reordering — that has been false since navigation went display-order in `7f494e0`.)“
    - Vorbehalt zu `deliveredDecodeIndex`: „(observed ±2 at non-GOP-boundary indices). Not a reliable absolute cross-component reference on its own.“
    - Abschnitt „Fix direction (decided 2026-06-08)“: „The blocker is that H.26x has **no display-order source** (POC absent); obtaining it (implement POC vs. a decode-pass ground-truth vs. hybrid) is the open design decision.“
    - Redundanz 3: „(binary-search into `mpeg2vs->extraIndices()`). Same logic, duplicated. Consolidation candidate: a method on `TTMpeg2VideoStream` that converts between raw index“
    - Redundanz 1: „**Correction (2026-08-28):** the claim that the search sub-decoders adopted "via the same mechanism" was wrong — they, the quick-jump worker and the two analysis wrappers all called `setFrameIndex()` with“
  - `docs/code-map/ttcut-demux.md`:
    - Zeile PROBE: „Until `fix/frame-rate-source` the reference was the ES `avg_frame_rate`, which for a raw ES is always the raw demuxer default 25 (right for 25i by coincidence; 29.97i PAFF would have kept 59.94).“
    - Zeile CONTAINER: „Since `d7a046b` used only as a **seek hint** for the end-window probe, no longer as the duration.“
    - Zeile REPAIR: „The remux is the run's first long call and used to report nothing while it ran: `progress_set 0` stood above it and `progress_set 10` only after it returned, so a supervising wrapper showed 0 % for the whole phase.“
    - Zeile Count-check: „which silently failed bash's integer test — the check was a no-op for every MPEG-2 run until the comma was stripped.“
    - Zeile `corrupt_frame_ranges`: „a real recording had ffmpeg log post-wrap ticks that, subtracted naively, went massively negative and were silently dropped by an `f < 0` filter, losing 69 real corrupt-packet lines“
    - Fallstrick „Holes come from sorted PTS“: „The DTS-jump detection it replaced took the PTS difference of the packets around the jump as the loss (05x06: 380 ms against 460 ms really missing, Tatort 2340 against 2500), which is what put the audio off behind a damage zone.“
    - Zeile `audio_gap_frames`: „the former's local inline clustering (`emitGapCluster`) is gone;“
    - Redundanz 6: „(Of these, `_splice_gap_step_or_warn`, `_emit_segment`, `progress_set_repair`, `_probe_segment_timing` and both gates left with the slot rule on 2026-10-08.)“
    - Abschnitt „Reporting defects — FIXED 2026-07-12“: „**Duration/frame-count/drift/padding chain** (`f85b237` + `d7a046b`): `VIDEO_DURATION` is now the video PTS span (start_time to last PTS + one frame), not the container span. Frame count, padding target and drift are derived correctly; verified on Futurama (3419800 ms = 85495 frames, exact).“
    - derselbe Abschnitt: „**Warning wording** (`f85b237`): grid-method hits are labelled "N pictures with doubled PTS (field-picture pairs or TS corruption)".“
    - derselbe Abschnitt: „**GUI "Defekt:" mislabel** (`fc2a573`): the cluster dialog now confirms field pairs against the MPEG-2 parser and labels them "Feldpaare:"; the classification runs in `onOpenVideoFinished` where the parser list exists. All-confirmed field-pair sets import silently (no dialog).“
  - Offen geblieben, bewusst nicht in dieser Stufe:
    - In fünf der acht Karten (`mpeg2-cut`, `detection-and-search`,
      `frame-order`, `progress-reporting`, `ttcut-demux`) haben einzelne
      Diagrammkanten keine eigene Tabellenzeile; in `audio-cut-timing` fehlt
      im Diagramm die Kante KEEP → ACMOD (`computeTargetAcmods` liest
      `plan.keepList`). Bestand, nicht durch die Prüfung entstanden.
    - Passagen über behobene Fehler, die Messwerte oder datierte Urteile
      enthalten, stehen weiter in den Karten (u. a. `getCutEndObject` in
      `mpeg2-cut`, Defekt A/B/E in `smart-cut`, „Root cause & knot“ in
      `frame-order`).
    - Die übrigen 21 Karten: zweite Stufe, nächster Eintrag.

- **Die übrigen 21 Karten ganz am Code gelesen (zweite Stufe)** →
  **ERLEDIGT (2026-10-11)**, Zweig `docs/map-full-check-2`.
  - Vorgehen wie in der ersten Stufe (Eintrag darüber), elf Agenten, jede
    Berichtigung in der Hauptsitzung am Code gegengelesen, keine
    zurückgenommen. Alle 29 Karten sind damit einmal ganz gelesen.
  - 126 Berichtigungen in 21 Karten, je Karte zwischen 1 und 20 (die
    Zahlen stehen im `INDEX.md`). Deutlich weniger als in der ersten Stufe,
    die mit den größten und den drei zufällig aufgefallenen Karten begann.
  - Die gewichtigsten Fehlaussagen, die der Code widerlegt:
    - `stream-open-project-load` (und der Index): „der Pool erfährt das
      Ende zuerst“ — der Fertig-Handler hängt am `finished(item, …)` aus
      `operation()`, der Pool am `finished(this)`, das `TTThreadTask::run`
      erst danach sendet; beide laufen queued, der Handler also zuerst
      (gelesen, nicht gemessen). `markerDataReloaded` gibt es nicht.
    - `stream-points`: „Set Cut-In/Cut-Out“ am Marker wendet die
      `isCutInPoint`-Regel nicht an; die Regel schaltet nur die Knöpfe.
    - `cut-edit-and-start`: sechs Funktionen rufen `updateCutEntry` an
      `TTAVData` vorbei, nicht eine; `TTCutVideoTask` nimmt je Eintrag
      dessen eigenen Strom, nicht den von Eintrag 0; `updateCutEntry`
      prüft selbst mit `isValidCut`.
    - `settings-state`: H.264/H.265 muxt immer MKV und liest weder
      `workingOutputContainer` noch `workingMuxMode`; `cutVideoName` trägt
      nur nach einem MKV-Schnitt einen Containernamen; der Vertrag des
      Einstellungsdialogs (nichts vor OK) gilt, die Karte nannte ihn
      gebrochen.
    - `quick-jump`: die Worker löscht niemand (die Karte nannte
      Autodelete); Intervall 0 ist die ungefilterte Liste, nicht 1.
    - `playback`: die laufende Position geht wie die Stopp-Position durch
      `displayToStreamIndex`; ein Fehlerende sendet auch
      `playbackFinished`.
    - `audio-repair`: ein gescheiterter Tonschnitt lässt den Schnitt über
      die Spurzahl-Prüfung in drei Funktionen scheitern, nicht über
      `mRequireAllInputs`.
    - `cut-preview`: die clip-eigene Engine ist um `smartCutFrames` herum
      angemeldet (abbrechbar), nur ihr `initialize` nicht.
    - `quality-check`: die Klick-Regel nimmt den Betrag (ein Einbruch
      zählt auch); der Skill `verify-smartcut` ruft das Werkzeug nicht.
  - Aus den Karten herausgenommene Passagen über behobene Fehler
    (wörtlich; in der Karte steht jetzt das heutige Verhalten):
  - `docs/code-map/mpeg2-decoder.md`:
    - Zeile `LIB` → `FI`: „Until audit run 13 this was one file-scope static shared by every instance and thread.“
  - `docs/code-map/playback.md`:
    - Fallstrick `TTCurrentFrame::onPlaybackPositionChanged`: „until `3504eb3e` assumed one displayed frame per `1/fps` of mpv time, so on MPEG-2 field-picture material the live index drifted by the number of extras before the position while `onPlaybackFinished` corrected it (finding 5, ruled and fixed: both go through `displayToStreamIndex`).“
    - Zeile `WR` → `POS` → `SLIDER`: „The comment in `onPlaybackPositionChanged` used to say "no cut-position write"; ruled 2026-09-12 (finding 6): the behaviour is right, the comment was wrong and says so since `3504eb3e`.“
  - `docs/code-map/quick-jump.md`:
    - Fallstrick „An index without its metadata“: „This defect was fixed once in July 2026 for the adopters of the stream's bundle and returned through the quick-jump path, which pulled the index directly. `TTFrameIndexBundle` exists so it cannot return a third time: since 2026-09-04 `setFrameIndex(bundle)` is the wrapper's only entry point and stores the bundle whole.“
  - `docs/code-map/stream-points.md`:
    - Fallstrick zur Bilddomäne: „Until `0400b9a0` the column showed `frameIndex / fps` and ran ahead on field-picture material (`docs/completed-work.md`, audit run 4).“
    - Fallstrick zur Lebensdauer der Aufgaben: „the two stream-point workers did, one per analysis, until `f2198216`“
  - `docs/code-map/settings-state.md`:
    - Zeile `DEF` → `WORK`: „(the 2026-08-16 defect: a fresh config cut MPEG-2 to MKV because the legacy global key was used)“
    - Zeile `SDLG` → `DEF`: „`TTCutSettingsMuxer::onMkvChaptersChanged` wrote `setMkvCreateChapters` on every toggle until `7bfd4a3b`; now it only enables the interval spin box“
    - Zeile `DEF` → `QS`: „until `7bfd4a3b` it saved after Cancel as well“
    - dieselbe Zeile: „moved there on 2026-08-18 because `closeProject`'s `load()` used to revert unsaved dialog edits“
    - Zeile `WORK` → `PIPE`: „it was ignored before code-audit run 7, every MPG got `-f8`“
    - Zeile `HEAD`: „Until 2026-09-19 it set only `cutDirPath` and the bare base name: the codec-default muxer ran (mplex for MPEG-2), the ES had no extension and the `.mpg` went to `muxOutputPath` = home.“
    - Absatz unter der Wertklassen-Tabelle: „The legacy key `Muxer\OutputContainer` is gone since `7bfd4a3b`“
    - Fallstrick `TTSettingsDialog`: „is broken by the muxer page's live `setMkvCreateChapters`; combined with `openSettingsDialog` saving unconditionally after `exec()`, a toggled-then-cancelled checkbox reaches disk.“
  - `docs/code-map/stream-open-project-load.md`:
    - Zeile `PRF`, Abbruch: „**only if an item was current**: `onAVItemChanged` returns at once for `avItem == mpCurrentAVDataItem`, so when no video of the project ever opened (missing file), the created item, its cuts and the modified flag stay behind (measured 2026-09-23; open, `TODO.md`)“
    - Zeile `PRF`: „(the first video; since `cc85a6c8` also stored — before, `mpCurrentAVItem` kept whatever `onOpenVideoFinished` set last)“
    - Zeile `CLI` (headless) → wait: „Until then they polled `avCount() > 0` (video appended) and slept a fixed 2 s for the audio tasks.“
    - Fallstrick „Headless wait“: „until `026aa9fb` the 2 s audio sleep was a guess, not a contract (a slow NAS or a large AC3 header scan could exceed it and the cut ran with fewer tracks than the project lists); `waitForProjectLoad` waits for the load chain itself. Screenshot gate: all 21 images unchanged by the switch.“
  - `docs/code-map/burst-detection.md`:
    - Zeile `MOVE` → `PREV`/`APREV`: „stand bis 2026-09-19 in `regeneratePreviewClip` und hätte nach einem Formatsprung einen nie vorhandenen Burst für behoben erklärt“
    - Zeile `CUTRUN` → `FINAL`: „vor `27f8f29` existierte der Burst-Dialog dort doppelt“
    - dieselbe Zeile: „(bis 2026-09-19 stieg die Funktion für die ganze Liste aus, wenn der **erste** Schnitt kein Audio hatte)“
    - Redundanz „acmod-Mehrheitslogik doppelt“: „Der alte Dateiscan hatte bei Fenstern < 100 Frames einen echten Fehler: sein Cut-Out-Samplebereich begann vor dem Cut-In, sodass Cut-In-acmod und Mehrheit teils von außerhalb des Fensters stammten und ein kurzes Segment auf die Nachbarschaft statt auf sich selbst normalisiert werden konnte — mit der gemeinsamen Funktion behoben (7/7/7 statt fehlerhaft, Kurzfenster-Testfall).“
  - `docs/code-map/cut-edit-and-start.md`: der ganze Abschnitt „Findings of audit run 6“:

        1. **`checkCut` validates nothing — confirmed, reachable.** A probe appends
           `(500, 100)` and `(-7, 1000000)`; both are accepted and the inverted range
           reports a length of 401 frames. The reachable route is the project loader:
           `TTCutProjectData::parseCutSection` calls `avItem->appendCutEntry` directly,
           bypassing `TTAVData::appendCutEntry` and therefore `canCutWith`. The VDR
           import in `data/ttavdata.cpp` already rebuilt the missing check locally
           (`cutIn >= 0 && cutOut > cutIn`, capped at `frameCount - 1`).
        2. **`TTCutList::remove` without the guard — confirmed, no route found.** A
           foreign item produces `QList::operator[]: index out of range` (a silent
           bad access in a build without active asserts). No reachable route: the
           global list holds copies carrying the same UUID and the same
           `mpAVDataItem`, and `onRemoveCutItem` always hands the entry to the item
           whose list holds it. Hardening, not a defect.
        3. **The job list has no owner — confirmed for the GUI route only.** The
           headless route passes `mpAVData->cutList()` (the global list, not a `new`
           one), so `--auto-cut` never leaks. Only `cutListFromSelection`'s five
           callers do.
        4. **`editCutData` — confirmed, larger than the read suggested.**
           LeakSanitizer reports two 40-byte leaks from `onEditCut`: one when the
           second edit overwrites the pointer, one because the destructor does not
           free it either. A single unfinished edit already leaks.
        5. **Codec from two sources — largely disproved.** `canCutWith` rejects a
           differing stream type, so the encoder codec (from the current item) and
           the dispatch (from entry 0) cannot disagree as long as every entry came
           through `TTAVData::appendCutEntry`. The project loader bypassed that; a
           project naming two videos of different codecs loaded — closed since,
           see `docs/completed-work.md`.
        6. **New in run 6:** the `canCutWith` MPEG-2 loop compared `video2` with
           itself, so its aspect-ratio and picture-size tests could never fail.

        The batches of the run fixed 1, 2, 4 and 6 and hardened 3. Finding 1 took
        three of them: the appending path first, then `updateCutEntry` as the
        other way in, then the three gestures that could reach the limit, which
        now stop at the other end of the range. The codec hole of finding 5 was
        closed afterwards (the loader checks with `canCutWith` once the streams are
        in); the preview clones were held back as batch G. Details and evidence:
        `docs/completed-work.md`.


## Funktionsverzeichnis

Kurzfassung ausgelieferter Funktionen, neueste zuerst. Ausführlich zu den
Punkten, die oben einen eigenen Abschnitt haben, steht es dort.

- [x] Track names and MKV flags (2026-11-07, v0.87.0) — per audio/subtitle
      track a name plus Original, visually impaired (audio), hearing
      impaired and forced (subtitle) in the track lists, saved as
      `<TrackName>`/`<TrackFlags>`, written by `TTMkvMergeProvider::
      applyTrackProps` on every cut path. Prefill: `mis` → visually
      impaired + `deu`, `qks` → hearing impaired + `deu`, `.info`
      `sub_N_hearing_impaired=1` (ttcut-demux, DVB disposition) → hearing
      impaired; never Original/forced. Evidence for `qks` and the audio
      hearing-impaired column: 5 corpus recordings with `qks` carry EPG
      `X 2 41 deu Klare Sprache` (EN 300 468 component_type 0x41), RFC 9559
      FlagHearingImpaired applies to any track type. Track edits, moves and
      removals mark the project modified. Gates `track_props`,
      `track_persist`, `track_gui` (M1/M2), `mkvmux_trackprops`,
      `trackprops_autocut`, `demux_sub_hi`, `esinfo`. Maps
      `track-management.md`, `output-mux.md`, `project-lifecycle.md`.
- [x] New logo (2026-10-25, v0.86.5) — film strip with scissors and Tux,
      simplified drawing for 16-32 px, window icon and About dialog, hicolor
      icons in the package; gates `logo` and `app_icon`. See "Logo für
      TTCut-ng" under GUI und Wiedergabe.
- [x] A marker jump lands on the marker itself — `onStreamPointJump` went
      through `onVideoSliderChanged`, whose second argument is a FRAME TYPE,
      not a speed switch, so with FastSlider on (the default) every jump
      searched forward to the next I frame. Marker 7045 landed on 7050, and
      three error markers of one defect all ended up on the same picture.
      Harnesses `tools/diag/test_mpeg2_seek.cpp` (navigation + decoder answer
      per position) and `tools/diag/test_window_jump.cpp` (one layer up: drives
      `TTMPEG2Window2` headless as `TTCurrentFrame::onGotoFrame` does and
      checksums the pixmap the widget actually shows). The second one also
      cleared the widget of the *remaining* "picture stays" report — that turned
      out to be a KWin repaint fault under fractional scaling, not TTCut.
- [x] Aspect markers are reported in display order — `TTStreamPointVideoWorker`
      handed out a `picture_start_code` counter (bitstream order) while
      navigation works with the rank in the display-sorted index list. Measured
      off by +2 on all 626 TELE5 markers and by up to +6 on 268 of 350 Comedy
      Central ones; RTLZWEI was correct only by accident (closed GOPs).
      Computing `base_number + temporal_reference` would be wrong too, because
      field-picture pairs make rank and display_order value diverge — the
      position is now looked up in the sorted list.
      Harness `tools/diag/test_streampoint_order.cpp`
- [x] Task pool: nested tasks no longer touch the queue from a worker thread —
      `TTThreadTaskPool::startNested()` runs a sub-task synchronously with the
      same signal wiring, so `mTaskQueue` stays confined to the pool's own
      thread (TSAN showed data races plus a SEGV on the old path; `start()`
      now asserts the thread). Callers: `TTCutVideoTask`, `TTCutPreviewTask`.
      Harness `tools/diag/test_pool_crossthread.cpp` + `gate_pool_crossthread.sh`
- [x] H.264 open-GOP cold-start leading-picture alignment: non-IDR-I streams (`I B B B P`) no longer hang on load; map/still/search/cut match ffmpeg decoder (v0.72.1)
- [x] Frame-accurate H.264/H.265 cut-in and cut-out (TTDisplayOrderMap display↔decode, tail-GOP re-encode) (v0.72.0)
- [x] HEVC RASL leading-picture alignment: frame count/numbers match ffmpeg/mpv decoder (v0.72.0)
- [x] Display-PTS for smart-cut output MKV (H.264/H.265 + MPEG-2 temporal_reference) and playback temp MKV (v0.72.0)
- [x] Context-relative audio-burst detection with configurable threshold (burstMinDeltaDb) + cut-list refresh (v0.72.0)
- [x] H.264/H.265 Smart Cut support (TTESSmartCut)
- [x] SRT subtitle support
- [x] Replace mplayer with mpv for preview
- [x] Replace transcode with ffmpeg for MPEG-2 encoding
- [x] Connect encoder UI settings to actual encoders
- [x] MKV output via libav matroska muxer (originally mkvmerge, migrated to libav in v0.60.0)
- [x] MKV chapter marks support
- [x] A/V sync offset support for demuxed streams
- [x] New GUI layout with TreeView widgets and multi-input-stream support
- [x] Batch muxing via mux script generation
- [x] Preview: Next/Previous cut navigation buttons
- [x] Current Frame: Play button with audio (via mpv)
- [x] Preview: stay on the last frame at the end; Forward and the cut selector
      start playback, Back is two-stage and always shows a still (start of the
      current clip, then the previous cut)
- [x] Preview: fix the missing mpv render context that left the video frame
      black — initPreview() loaded before exec(), so the render widget had
      never been painted ("No render context set", vo/libmpv broken for the
      whole session). Pre-existing, until now masked by the reload at end of
      playback
- [x] User warning when clicking "New Project"
- [x] Keyboard shortcuts (j/k for frame, g/G for home/end, [ ] for cut-in/out)
- [x] Warning if audio and video length differ
- [x] ttcut-demux: Audio trim at start for A/V offset correction
- [x] ttcut-demux: Audio padding at end (like ProjectX) - reduces drift from 372ms to 8ms
- [x] ttcut-demux: Duration mismatch detection and reporting in .info file
- [x] Preview widget: Corrected button order (Zurück/Start/Vor)
- [x] Fix thread-pool completion race condition (processEvents from worker threads → deadlock)
- [x] Fix AC3 parser infinite loop on E-AC3 streams (bsid > 10 detection + zero frame length guard)
- [x] ttcut-demux: E-AC3 streams get `.eac3` extension (was incorrectly mapped to `.ac3`)
- [x] Replace mkvmerge CLI with libav matroska muxer (v0.60.0)
- [x] Replace ffmpeg CLI audio cutting with libav stream-copy (v0.60.0)
- [x] Remove macOS support code (v0.60.0)
- [x] Remove 1,882 lines dead code from ttffmpegwrapper.cpp (v0.60.0)
- [x] Audio boundary burst detection with shift-button in preview (v0.59.0)
- [x] Audio quality fixes: click false positive, off-by-one duration, bitrate autodetect (v0.58.0)
- [x] Fix H.264 Smart Cut inter-segment stutter via forced-idr (v0.61.0)
- [x] Fix preview stutter by preferring IDR keyframes for preview clip start (v0.61.0)
- [x] Restore CutIn/CutOut editing and burst detection in navigation buttons (v0.61.0)
- [x] Fix frame position sync between slider and navigation buttons (v0.61.1)
- [x] Fix shared videoStream position corruption in navigation and cut points (v0.61.2)
- [x] Separate navigation from auto-save in CurrentFrame widget (v0.61.3)
- [x] Fix Smart Cut segment boundary stutter for B-frame reorder crossing — Case A/B (v0.61.4)
- [x] Fix CutOut frame display for last cut entry — H.264 EOF drain (v0.61.4)
- [x] VDR multi-file support in ttcut-demux — auto-detect, concat protocol, `-n` parameter
- [x] VDR demux example script (`tools/vdr-demux-example.sh`)
- [x] Replace transcode CLI with libavcodec API for MPEG-2 encoding (TTTranscodeProvider)
- [x] H.264/H.265 A/V Sync in ttcut-demux: audio trim, padding, duration mismatch, bitrate autodetect, VDR multi-file
- [x] Zeitsprung (Quick Jump) thumbnail browser dialog with interval filter (v0.61.7)
- [x] Stream Point Detection: Landezonen widget with black frame, silence, audio format change, scene change detection via libavfilter; cut pair auto-derivation; .prj persistence (v0.62.0)
- [x] Security audit: all 25 findings fixed (v0.63.0)
- [x] German translations (de_DE): all 165 strings, Q_OBJECT standardization (v0.62.0)
- [x] Screenshot automation: `--screenshots` CLI mode with test media generation
- [x] MPEG-2 extra-frame correction for A/V sync and quality-check (v0.63.0)
- [x] Remove redundant F-buttons from navigation widget, add frame-type labels (I, P/I, B/P/I)
- [x] Remove redundant "Set Cut-Out" from cut list context menu, reorder entries
- [x] Logo detection: markad PGM import and manual ROI selection with Sobel edge profiling
- [x] Logo profile persistence in project file (.ttcut)
- [x] Pillarbox detection: 4:3 in 16:9 with 10s hysteresis (all codecs, I-frame analysis)
- [x] Progress dialog for Landezonen analysis
- [x] TTESInfo: parse per-track audio_N_trimmed_ms and first_pts from .info (v0.66.0)
- [x] Fix audio list UI not refreshed after locale-based sorting (v0.66.0)
- [x] Audio language preference list (replaces hardcoded system-locale sort, accepts 2/3-letter codes with alias normalization) (v0.66.0)
- [x] Replace deprecated qSort() with std::sort() in TTSubtitleHeaderList
- [x] Suffix-Checkbox im Cut-Dialog reagiert live auf Toggle (updateOutputFilename slot)
- [x] Remove inactive UI elements: Chapters tabs (spumux-legacy), Configure Muxer button, hidden videoFileInfo widget
- [x] Settings-Dialog Sidebar (7 Kategorien: Navigation, Suche & Preview, Audio & Sprache, Encoder, Multiplexen, Pfade, Logging) — Allgemein-Tab und Files-Tab aufgeteilt (v0.70.0)
- [x] Cut-Dialog 2-Tab Reorg (Schnitt + Encoder), Container-Wahl in gbOutput (v0.70.0)
- [x] Persistent/transient Trennung für Encoder + Mux/Audio: Cut-Dialog überschreibt App-Defaults nicht mehr; working* Variants für 7 Mux/Audio-Settings; .ttcut serialisiert working set (v0.70.0)
- [x] 'Reset to defaults' Buttons in 6 Settings-Tabs + Cut-Dialog (v0.70.0)
