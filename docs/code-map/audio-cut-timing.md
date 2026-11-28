---
base_commit: 59e7d64d802a1e29111ec7956ff891485d1f6966
last_verified: 2026-11-07
sources:
  - data/ttavdata.cpp
  - data/ttavdata.h
  - data/ttcutpreviewtask.cpp
  - data/ttcutpreviewtask.h
  - gui/ttcutpreview.cpp
  - data/ttpreviewclip.cpp
  - gui/ttcuttreeview.cpp
  - gui/ttcuttreeview.h
  - gui/ttcutmainwindow.cpp
  - avstream/ttesinfo.h
  - avstream/ttesinfo.cpp
  - data/tth26xcuttask.cpp
  - data/tth26xcuttask.h
  - data/ttaudioonlycuttask.cpp
  - data/ttaudioonlycuttask.h
  - data/ttabortabletask.cpp
  - data/ttabortabletask.h
  - extern/ttaudiorepair.h
  - extern/ttaudiorepair.cpp
  - extern/ttaudiorepairitem.h
  - data/ttavlist.cpp
  - extern/ttaudiocutter.h
  - extern/ttaudiocutter.cpp
  - extern/ttac3reencoder.h
  - extern/ttac3reencoder.cpp
  - avstream/ttac3acmod.h
  - avstream/ttac3acmod.cpp
  - avstream/ttcommon.h
  - avstream/ttmpeg2videostream.cpp
  - avstream/ttsrtsubtitlestream.cpp
  - data/ttaudiolist.cpp
  - tools/ttcut-demux/ttcut-demux
---

# Audio-Cut-Zeitkette (video-frame-index → audio-frame-aligned cut)

Wie ein Schnitt in **Video-Frame-Indizes** (Anzeige-Ordnung) zu einem
**tonrasteralignierten** Audio-Schnitt wird: Extra-Frame-Korrektur → Delay →
Raster-Snapping mit Feed-Forward-Drift → Einzeldurchlauf-Schnitt mit
fortlaufendem PTS und optionaler AC3-acmod-Umkodierung. Diese Kette hat uns beim
Benders-Burst 273 Frames ≈ 11 s verschoben (korrekt, weil Schnitt **und**
Burst-Prüfung dieselbe Formel nutzen — siehe `burst-detection.md`).

**Nicht** Teil dieser Karte: die Video-Schnitt-Semantik selbst (MPEG-2 →
`mpeg2-cut.md`, H.264/H.265 → `smart-cut.md`), die Burst-Erkennung
(`burst-detection.md`), die Anzeige-/Decode-Ordnung (`frame-order.md`).

## Diagramm

Durchgezogen = Datenfluss (Produzent → Konsument). Gestrichelt = Auslöser.

Seit `7849f66` ist die Spine `VKL → PLAN → KEEP → CUT` **einmal** in
`TTAVData::cutAudioTracks` implementiert (VKL via `buildVideoKeepList`); `PROD` sind
nur noch die Aufrufer, die Keep-List-Quelle + Ausgabe-Lambdas liefern. Seit
2026-09-22 gehören auch die beiden H.26x-Vorschauwege dazu (Option A erledigt). Die
Kanten-Semantik unten gilt unverändert (siehe Redundanz-Abschnitt).

Seit der Task-Pool-Umstellung (H.26x- und Audio-Only-Endschnitt laufen als
eigene `TTThreadTask`-Klassen) sind zwei der `PROD`-Aufrufer nicht mehr
`TTAVData::doH264Cut`/`doAudioOnlyCut` selbst — die bauen nur noch `VKL`
(via `buildVideoKeepList`, GUI-Thread) und reichen sie per Wertkopie
(`TTH26xCutParams::keepList` / `TTAudioOnlyCutParams::videoKeepList`) an
`TTH26xCutTask::runCut` bzw. `TTAudioOnlyCutTask::runAudioCut` weiter, die
dann auf einem Pool-Worker-Thread `cutAudioTracks` aufrufen. `onDoCut`
(MPEG-2) bleibt die einzige Stelle, die `VKL` UND den `cutAudioTracks`-Aufruf
synchron im GUI-Thread hält.

```mermaid
flowchart TD
  INFO[".info esDoubledPtsAus()<br/>+ esTotalAus() (raw-AU-Raum)"]
  MP2X["MPEG-2 parser<br/>extraIndices()"]
  EXTRA["mExtraFrameIndices"]
  CEFB["countExtraFramesBefore"]
  PROD["Producers (7 call sites)<br/>onDoCut (GUI-Thread, MPEG-2) ·<br/>TTH26xCutTask::runCut (Worker) ·<br/>TTAudioOnlyCutTask::runAudioCut (Worker) ·<br/>TTCutPreviewTask (Segmentschleife + createH264PreviewClip) ·<br/>ttRebuildMpeg2PreviewClip · ttRebuildSmartCutPreviewClip"]
  VKL["videoKeepList<br/>(sec, extra-corrected)"]
  DELAY["wirksamer Delay je Spur<br/>getDelayMs + .info start_offset<br/>(TTESInfo::effectiveAudioDelayMs)"]
  PLAN["planAudioCut"]
  KEEP["keepList<br/>(audio-frame-aligned)"]
  ACMOD["targetAcmods<br/>(AC3 only)"]
  REPAIR["repair table (per track)<br/>TTAudioRepair::buildRepairTable"]
  CUT["TTAudioCutter::cut"]
  OUT["cut audio file<br/>→ mux list / preview"]
  DRIFT["drifts (ms/segment)"]
  COL4["cut list drift column"]

  INFO --> EXTRA
  MP2X --> EXTRA
  EXTRA --> CEFB
  CEFB --> VKL
  PROD --> VKL
  DELAY --> PLAN
  VKL --> PLAN
  PLAN --> KEEP
  PLAN --> DRIFT
  KEEP --> CUT
  ACMOD --> CUT
  ACMOD --> REPAIR
  REPAIR --> CUT
  CUT --> OUT
  DRIFT --> COL4
```

## Kanten-Semantik (eine Zeile pro Grenze)

| von → nach | Daten / Reihenfolge / Invariante |
|---|---|
| `INFO → EXTRA` | H.264/H.265: `.info`-Felder `es_total_aus` + `es_doubled_pts_aus` → `mExtraFrameIndices`, über den gemeinsamen Helfer `loadExtraFrameIndices(target, esInfo, vStream)` (no-op, falls `target` schon gefüllt). **Der Altschlüssel `es_extra_frames` wird bewusst NICHT gelesen** — seine Nummerierung war mehrdeutig. Die Kandidaten sind **roh-AU-nummeriert** (ein AU je PES-Paket, PAFF-Felder getrennt) und werden über die raw→merged-Karte in den Anzeigeraum übersetzt (siehe `frame-order.md`); Vorbedingung ist `es_total_aus == rawAuCount()`, sonst werden sie verworfen und gewarnt. Kollabierte zweite Felder und Positionen ohne Anzeigeplatz fallen dabei heraus, nur echte Defekte bleiben übrig. Für MPEG-2 nur Fallback, wenn der Parser keine Feldpaare liefert. Aufsteigend sortiert. Geladen **ausschließlich in `onOpenVideoFinished`** (nicht mehr im synchronen `openAVStreams` — der Parser-Index ist dort noch leer, siehe `fc2a573`) und erneut im MPEG-2-Zweig von `onDoCut`, falls leer. |
| `MP2X → EXTRA` | Für MPEG-2 hat der Bitstream-Parser **Vorrang vor `.info`**: `loadExtraFrameIndices` bevorzugt `TTMpeg2VideoStream::extraIndices()` (Anzeige-Index-Raum, Feldbild-Zweiteinträge, siehe `mpeg2-cut.md`) vor den `.info`-Kandidaten (Roh-AU-Raum, PTS-Heuristik). **Die beiden Räume fallen bei MPEG-2 zusammen** (gemessen 2026-07-26 an Comedy Central SD576i25, 1,29 GB TS: `ttcut-pts-analyze`s `doubled_pts_aus` und `extraIndices()` sind elementweise identisch — 150 Positionen, 444…74288). Der Vorrang ist also eine **Verlässlichkeits**-, keine Raum-Entscheidung: der Bitstream-Parser liest die Feldbild-Struktur direkt, die `.info`-Kandidaten stammen aus einer PTS-Heuristik. Bei H.264-PAFF fallen die Räume dagegen auseinander (jedes Halbbild eine eigene AU) — dort greift die raw→merged-Übersetzung. Die MPEG-2-Parser-Bevorzugung sitzt in `loadExtraFrameIndices` selbst (nicht mehr als reiner Nur-wenn-leer-Fallback). |
| `EXTRA → CEFB` | Sortierte Extra-Index-Liste; `countExtraFramesBefore(idx)` delegiert an die gemeinsame `ttCountBelow(ascending, idx)` (`avstream/ttcommon.h`, `std::lower_bound`) — dieselbe Implementierung wie `TTMpeg2VideoStream::extrasBefore()` (`mpeg2-cut.md`). Zählt die Einträge `< idx`. Invariante: Liste aufsteigend sortiert. |
| `CEFB → VKL` | Extra-Anzahl `N`; Zeit = `(index − N)/fps`. Cut-Out nutzt `index+1` (Grenze **hinter** den letzten behaltenen Frame). Bildet den aufgeblähten Anzeige-Index auf echte Audiozeit ab. |
| `PROD → VKL` | Alle Final-Cut-Produzenten bauen die (start,end)-Sekundenliste **einheitlich** über `buildVideoKeepList`, ohne Delay. `TTAVData::onDoCut` (MPEG-2) baut `VKL` und ruft `cutAudioTracks` im selben Funktionskörper, synchron im GUI-Thread, noch bevor der Pool für die Video-Task startet. `TTAVData::doH264Cut`/`doAudioOnlyCut` bauen `VKL` ebenfalls im GUI-Thread, reichen sie aber nur noch als Wertkopie in `TTH26xCutParams`/`TTAudioOnlyCutParams` weiter — der eigentliche `cutAudioTracks`-Aufruf sitzt in `TTH26xCutTask::runCut` (`data/tth26xcuttask.cpp`) bzw. `TTAudioOnlyCutTask::runAudioCut` (`data/ttaudioonlycuttask.cpp`), beide auf einem Pool-Worker-Thread. Seit 2026-09-22 gilt das für **alle** Produzenten: die beiden Vorschau-Pfade (`TTCutPreviewTask::createH264PreviewClip`, `ttRebuildSmartCutPreviewClip`) bauten ihre Liste bis dahin roh ohne Extra-Korrektur und rufen jetzt ebenfalls `buildVideoKeepList` + `cutAudioTracks` (Option A, siehe Redundanz-Abschnitt). `TTCutPreviewTask`s MPEG-2-Segment-Zweig und `ttRebuildMpeg2PreviewClip` taten das schon vorher. `TTH26xCutTask::runCut` ändert die übergebene Liste vor dem `cutAudioTracks`-Aufruf noch: weicht der tatsächliche Smart-Cut-Ausgabebereich (`actualOutputFrameRanges`) im Anfang ab (B-Frame-Reorder-Verschiebung), wird `keepList[i].first` auf den tatsächlichen Anfang gesetzt; sonst bleibt die Liste unverändert. |
| `DELAY → PLAN` | **Wirksamer** Delay in ms = Benutzer-Delay (`TTAudioItem::getDelayMs`) + Startversatz der Tondatei aus der `.info` (`audio_N_start_offset_ms`, über `TTESInfo::effectiveAudioDelayMs(userDelay, Videopfad, Tonpfad)`, Zuordnung über den Dateinamen; 0 ohne `.info` oder ohne Schlüssel). Der Startversatz ist der Rest unter einem Tonrahmen, den `ttcut-demux` nicht schneiden kann (Slot-Regel, `ttcut-demux.md`); gleiches Vorzeichen wie der Delay. Als `delaySec` von den Segmentzeiten **subtrahiert** (mkvmerge-Konvention: positiv = Spur spielt später, Quellfenster rückt früher). Pro Tonspur eigener Wert; beide Aufrufer (`cutAudioTracks`, Drift-Spalte in `onCutPreviewFinished`) rechnen ihn gleich. Drehfeld und Projektdatei zeigen weiter nur den Benutzerwert. Derselbe Startversatz fließt außerdem in die erwartete Verschiebung der Reparaturart donor-fill (`TTAVItem::expectedDonorShift`, Versatz der reparierten Spur minus Versatz der Spenderspur) — nur Planung der Reparatur, nicht der Schnittzeit. Gemessen 2026-10-08 (05x08, Bilder 500–2000, `av_chain_check.py`): ohne den Versatz MP2 −20 / AC3 −4 ms, mit ihm +4 / −4 ms. |
| `VKL → PLAN` | (start,end) Sekunden je Segment, extra-korrigiert, **noch ohne Delay**. Kontrakt: bereits anzeige-/B-Frame-korrekt — `planAudioCut` verschiebt nur, prüft nicht. |
| `PLAN → KEEP` | (start,end) auf das **Audio-Frame-Raster** gerundet (Vielfache der Frame-Dauer = `frame_time` von Kopf 0, Samples / Abtastrate: MP2@48k = 24 ms, AC3@48k = 32 ms, MP2@44,1k = 26,122 ms — audio-es-input.md). Feed-Forward: `numFrames` je Segment so gewählt, dass die kumulierte Audiolänge der Videolänge folgt. |
| `PLAN → DRIFT` | Kumulierter A/V-Versatz in ms nach jedem Segment (Audiolänge − Videolänge, Summe aller vorherigen). Im eingeschwungenen Zustand ±½ Audioframe. |
| `KEEP → CUT` | Rasteralignierte (start,end). `TTAudioCutter::cut` behält nur Frames, die **komplett** ins Segment passen (`pktTime + frameDur > endTime` → stop) → verliert ≤1 Frame je Segmentende; genau das kompensiert `planAudioCut` per `numFrames`. `TTAudioCutter::cut` hat zwei neue optionale Parameter, beide von `cutAudioTracks` durchgereicht: `progressCb(int percent)` (0..100, aus geschriebener Sekundenmenge / `totalKeepSec`, nur bei Wertänderung, garantiert 100 am Ende außer bei Abbruch) und `shouldAbort()` (im Paket-Lesezyklus jedes Segments gepollt; bei `true` wird `mLastError = "aborted by user"` gesetzt, kein `setError()`-Log auf Warn-Ebene, Funktion räumt regulär auf und liefert `false`). Ein Abbruch ist damit von einem echten Fehler nur über die Textkonstante unterscheidbar (`TTAudioCutter::lastError()`). |
| `ACMOD → CUT` | Ziel-`acmod` pro Segment (nur AC3): `TTAVData::computeTargetAcmods` ruft pro geplantem Fenster `ttAnalyzeAcmodWindow(stream, start, end)` (`avstream/ttac3acmod.cpp`, seit `ada97fd2`) — dieselbe Funktion, die auch die Hinweis-Spalte der Schnittliste speist (`burst-detection.md`, Kante `HDR → ACMOD`). Arbeitet auf der In-Memory-`TTAudioHeaderList`; der frühere `TTAudioCutter::analyzeAcmod`-Dateiscan (Sync-Word, feste 32-ms-Frame) ist entfernt. Frames mit abweichendem `acmod` laufen durch `TTAc3Reencoder` (dekodiert ohne Dynamikkompression, umkanaliert, mit den Kopffeldern des Quellrahmens neu kodiert, Ton an derselben Stelle); sonst Stream-Copy. Der Schnitt reicht dafür **jedes** Paket eines Segments mit Ziel-acmod an die Einheit (auch das erste hinter dem Segment: der Vorgriff für den letzten Ersatzrahmen; Pakete vor dem Segmentanfang gäbe es als Warmlauf, der Sprung landet aber auf dem ersten Rahmen — ein kalter Decoder-Start liefert denselben Ersatz, gemessen), hält einen Rahmen zurück, bis sein Ersatz einen Rahmen später fertig ist, und schreibt ihn dann vor dem laufenden Paket. Scheitert das Neu-Kodieren, geht der Originalrahmen mit einer Warnung hinaus. |
| `ACMOD → REPAIR` / `REPAIR → CUT` | `cutAudioTracks` baut die Tabelle **nach** `computeTargetAcmods`, pro Spur und AC3 only: je aktiviertem `TTAudioRepairItem` (`isEnabled()`, `trackIndex() == idx`) ein Aufruf `TTAudioRepair::buildRepairTable(stream->filePath(), item, targetAcmod, &err, donorFile)`, gemergt in eine `FrameTable`. Drei Reparaturarten (`silence-fade`, `fade-out`, `donor-fill`) laufen durch dieselbe Funktion; `donorFile` ist der fünfte Parameter und nur für `donor-fill` belegt: `cutAudioTracks` setzt ihn auf `filePath()` der Spenderspur (`item.donorTrack()`, nur wenn der Index in `0..audioCount()-1` liegt und die Spur einen Stream hat), sonst bleibt er leer — `buildRepairTable` meldet dann „donor fill: no donor track given" und die Spur gilt als `repairFailed`. Die anderen Arten ignorieren ihn. `targetAcmod` ist der gemeinsame Ziel-acmod **aller Keep-Segmente**, die der Item-Bereich berührt; das Item darf über den Rand seiner Fenster hinausragen — `TTAudioCutter::cut` schlägt nur Rahmen nach, die es schreibt, also nur solche innerhalb eines Fensters. In `TTAudioCutter::cut` sitzt der Lookup **vor** der acmod-Prüfung im Paket-Loop: Frame-Nr. = Paketzeit / Rahmendauer des Eingangsstroms (`frameDurSec`, bei AC3@48k 32 ms) gerundet → `repairTable->constFind(frameNo)` → Treffer schreibt die Ersatzbytes mit dem laufenden PTS-Offset (`writeBytesPacket`, Zähler `repairedFrames`) statt des Quellpakets; `needsReencode` ist bei einem Treffer immer `false`, der Ersatzrahmen läuft also nie durch den acmod-Neukodierer als zu ersetzender Rahmen (bei aktiver Einheit wird das Paket dennoch mit `needsReencode = false` an sie gereicht, damit der Rahmen-Ablauf lückenlos bleibt). Kein Treffer fällt in die normale Stream-Copy/Reencode-Logik. **Fehlerpfad = Spur-Abbruch, nicht Gesamtabbruch:** `buildRepairTable`-Fehler (Encoder fehlt, Decode-Fehler, Quell-acmod wechselt innerhalb des Item-Bereichs) setzt `repairFailed`; die Spur wird **vor** `TTAudioCutter::cut` übersprungen (`onCut(idx, outFile, lang, false); continue`) — dieselbe Teilfehlschlag-Meldung wie ein normaler Spurfehler, kein Byte dieser Spur wird geschrieben. **Ein Item-Bereich, der Fenster mit verschiedenem Ziel-acmod berührt** (nur beim Normalisieren möglich, `mixedTargets`), zählt ebenso als `repairFailed` (Meldung „repair range … reaches into cut segments with different channel layouts"); ein Item, dessen Bereich in **keinem** Fenster liegt (weggeschnitten), wird still übersprungen — `TTAudioCutter::cut` hätte diese Frames ohnehin nie geschrieben. Ein OOM bei der Ersatzpaket-Allokation fällt auf das unreparierte Originalpaket zurück (geloggte Warnung), statt eine Lücke zu schreiben. **Ergänzt 2026-08-20 (Final-Review):** ein DEAKTIVIERTES Item (`isEnabled() == false`: durch die Lade-Validierung, oder ein donor-fill, dessen Spenderspur fehlt bzw. nicht passt, `TTAVItem::resolveLoadedRepairs`) wird übersprungen, mit einer Warnzeile pro Item; und jeder Spur-Fehlschlag legt seinen Grund in `TTAVData::audioCutFailureReasons()` ab, aus der die Teilfehlschlag-Meldung der drei Schnittpfade (MPEG-2 `onDoCut`, `TTH26xCutTask`, `TTAudioOnlyCutTask`) ihren Text zieht — die handlungsanweisende Meldung zu den verschiedenen Kanalbelegungen erscheint in der Oberfläche, nicht nur im Log. **Bilanz der Reparaturen:** hat eine Spur Items (angewendet, `outside the cut` = in keinem Fenster, `disabled`) und der Schnitt der Spur gelingt, legt `cutAudioTracks` eine Zeile in `TTAVData::audioRepairNotes()` (Zahl angewendeter Items, ersetzte Rahmen aus `TTAudioCutter::repairedFrames()`, plus die beiden Nebenzähler) und loggt sie; `TTCutMainWindow::onCutFinished` hängt die Zeilen an das Abschlussfenster (Video- und Nur-Ton-Schnitt). Die Liste wird zu Beginn jedes `cutAudioTracks`-Aufrufs geleert. |
| `CUT → OUT` | Einzeldurchlauf über alle Segmente. Fortlaufender PTS-Versatz (`ptsOffset = nextOutputPts − pkt->pts` je Segmentanfang) macht die Ausgabe lückenlos (entfernt die Zwischensegment-Lücke). Ausgabeformat aus Dateiendung. |
| `DRIFT → COL4` | Drift-ms pro Schnitt → Cut-Listen-Spalte 4 (`TTCutTreeView::onAudioDriftUpdated`, setzt Spalte 4, Zeile i = Eintrag i). Der Slot hängt an **einem** Signal, `TTAVData::cutAudioDriftCalculated`, und das nur zwischen `TTCutMainWindow::onCutPreview` (connect) und `onCutPreviewFinished` (disconnect). Gesendet wird es von `TTAVData::onCutPreviewFinished` — Drift über **alle** Schnitte des Projekts, egal welche die Vorschau zeigte — und vom reinen Tonschnitt (`onAudioOnlyCutFinished`); dessen Werte erreichen die Spalte außerhalb eines Vorschau-Fensters nicht. Nur Track 0. Details und offene Fragen: [cut-preview.md](cut-preview.md). |

## Annahmen & Kontrakte

- **`planAudioCut`** setzt voraus, dass `videoKeepList` schon extra-korrigiert und
  (für H.264/H.265) B-Frame-korrigiert ist. Es zieht nur den Delay ab
  (mkvmerge-Konvention) und snappt aufs Raster — es prüft die Eingabe nicht. Eine unkorrigierte Zeit landet direkt
  im Ton, ohne Warnung.
- **`TTAudioCutter::cut`** setzt rasteralignierte Grenzen voraus (garantiert `planAudioCut`).
  Seine „komplett passen"-Regel verwirft ≤1 Frame je Segmentende; die
  `numFrames`-Wahl in `planAudioCut` ist genau darauf ausgelegt.
- **`countExtraFramesBefore`** setzt `mExtraFrameIndices` aufsteigend sortiert voraus
  (Binärsuche).
- **`cutAudioTracks`** prüft `trackIndices` gegen `avItem->audioCount()`,
  bevor es `audioStreamAt`/`audioListItemAt` aufruft (beide asserten bei einem
  Index außerhalb des Bereichs). Ein außerhalb liegender Index wird geloggt und
  übersprungen statt die App abstürzen zu lassen — relevant, weil `cutAudioTracks`
  public ist und Aufrufer veraltete Indizes reichen könnten.
- **`outPath` ist eine reine Pfadfunktion.** Frühere Fassungen löschten
  einzelne Aufrufer-Lambdas eine vorhandene Vorgänger-Ausgabe und meldeten
  Fortschritt aus dem Pfad-Lambda heraus. Beides ist jetzt in `cutAudioTracks`
  zentralisiert: die Stale-Output-Löschung läuft für alle Aufrufer gleich (mit
  einheitlichem Log auf `info`-Ebene), Fortschritt/UI läuft über den neuen,
  optionalen `beforeCut(trackIdx)`-Hook, der unmittelbar vor dem Schnitt der
  Spur feuert. Reihenfolge-Kontrakt: Plan → `outPath` → Löschung → `beforeCut`
  → `computeTargetAcmods` → `TTAudioCutter::cut` → `onCut`. Ein Aufrufer, der in
  `outPath` wieder Seiteneffekte legt, läuft ihnen damit voraus.
- **Synchron mit der Burst-Prüfung:** `detectCutOutBurst`/`detectCutInBurst`
  (`data/ttavdata.cpp`) nutzen dieselbe Grenzformel `(index[+1] − extra)/fps`.
  Ändert sich die Korrektur hier, muss sie dort mitgehen (siehe `burst-detection.md`).
- **MPEG-2-Endschnitt cuttet Audio+Untertitel VOR der Video-Pool-Task.**
  `TTAVData::onDoCut` (MPEG-2-Zweig) ruft `cutAudioTracks` und danach
  `TTAVData::cutSubtitleTracks` synchron im GUI-Thread auf, **bevor**
  `mpThreadTaskPool->start(cutVideoTask)` läuft. Der Pool hat während dieser Phase noch nichts zu canceln;
  `onUserAbortRequest()` setzt stattdessen `mSyncPhaseAbort`
  (`std::atomic<bool>`), das die `shouldAbort`-Prädikate von `cutAudioTracks`
  und die Prüfung direkt nach dem `cutSubtitleTracks`-Aufruf pollen. Ein
  Abbruch in dieser Phase räumt `mCutProducedFiles` auf und meldet
  `finishCutOperation(CutOutcome::Cancelled, ...)`, ohne dass Pool-Start,
  `onCutFinished` oder `onCutAborted` je erreicht werden. `doH264Cut`
  (`TTH26xCutTask::runCut`) hat dieselbe Reihenfolge (Audio **und**
  Untertitel vor dem Mux, als Teil derselben Pool-Task — belegt durch den
  `cutAudioTracks`-Aufruf gefolgt vom `cutSubtitleTracks`-Aufruf in
  `TTH26xCutTask::runCut`). `doAudioOnlyCut`
  (`TTAudioOnlyCutTask::runAudioCut`) cuttet dagegen **nur** Audio — die
  Klasse ruft `cutSubtitleTracks` an keiner Stelle auf. Beide Ausgabeformen
  (Original-ES-Dateien je Spur, oder gemuxt in eine `.mka` über
  `TTMkvMergeProvider::muxAudioOnly`) tragen keine Untertitelspur.
- **`cutAudioTracks` hat jetzt einen Untertitel-Zwilling: `TTAVData::
  cutSubtitleTracks`** (All-Tracks- und Track-Index-Überladung, gleiches
  Callback-Schema `outPath`/`onCut`). Er teilt sich **dieselbe** `VKL`
  mit `cutAudioTracks`. Er wendet den Per-Track-Delay an
  (`TTSubtitleItem::getDelayMs`, mkvmerge-Konvention wie beim Audio):
  das Quellfenster je Segment wird um den Delay nach **früher** verschoben
  (`startMs/endMs − delayMs`); der bestehende `offsett`-Anker in
  `TTSrtSubtitleStream::cut` (Ausgabezeit = Quellzeit − Fensterstart + Ausgabeposition des Segments, `cp->getCutInIndex()`; 0 beim ersten Segment)
  backt den Versatz damit in die geschriebenen Zeitstempel ein. Ein
  negativer `startMs` ist zulässig (`searchTimeIndex` läuft linear ab dem
  ersten Eintrag). Er bleibt synchron (kein Pool, kein
  `shouldAbort`-Parameter) und schreibt keinen MPEG-2-Sequence-End-Trailer
  (`TTCutParameter::lastCall()` wird bewusst nicht aufgerufen). Ein
  Schnitt, dessen Segmente alle keine Untertiteleinträge haben, ergibt eine 0-Byte-Datei; die wird
  gelöscht und mit `ok=false` gemeldet (mpv bricht sonst mit "Can not open
  external file" ab — `gui/ttcutpreview.cpp::onCutSelectionChanged` prüft
  seither zusätzlich `size() > 0` vor dem `--sub-file`). Alle vier
  Vorschau-Pfade (`TTCutPreviewTask`-Segmentschleife,
  `TTCutPreviewTask::createH264PreviewClip`, `ttRebuildMpeg2PreviewClip` und
  `ttRebuildSmartCutPreviewClip` — seit 2026-11-28 alle über den gemeinsamen
  Schluss `ttFinishPreviewClip` in `data/ttpreviewclip.cpp`) rufen `cutSubtitleTracks` nur mit
  Track-Index `{0}` auf — die Vorschau schneidet immer nur die erste
  Untertitelspur, unabhängig vom Codec. Der MPEG-2- und der H.26x-Endschnitt
  (`onDoCut`, `TTH26xCutTask::runCut`) rufen dagegen die All-Tracks-Überladung
  auf und schneiden jede Spur.
- **Teilfehlschlag-Prüfung existiert jetzt an drei Stellen**, nicht nur
  einer: `TTAVData::onDoCut` (MPEG-2, GUI-Thread), `TTH26xCutTask::runCut`
  (`data/tth26xcuttask.cpp`, Worker-Thread) und `TTAudioOnlyCutTask::
  runAudioCut` (`data/ttaudioonlycuttask.cpp`, Worker-Thread) zählen die
  `ok==true`-Callbacks von `cutAudioTracks` und vergleichen sie gegen
  `avItem->audioCount()` — `cutAudioTracks` selbst überspringt eine
  fehlgeschlagene Spur ohne Fehlerrückgabe (Log-Eintrag plus Grund in
  `audioCutFailureReasons()`, sonst kein Rückgabewert dafür).
  MPEG-2 und H.26x brechen **vor** dem Mux mit derselben Meldung
  "Only %1 of %2 audio track(s) could be cut - the finished streams were
  kept." ab, gefolgt von den Spurgründen aus `audioCutFailureReasons()` (ohne
  Gründe: "See the log for the reason.") (MPEG-2 über
  `finishCutOperation(CutOutcome::Failed, ...)` und `delete cutVideoTask`,
  H.26x über `TTThreadTask::fail(...)` + `return`); der Audio-Only-Pfad
  benutzt denselben Zähl-Ansatz, aber eine eigene Meldung ("Only %1 of %2
  audio track(s) could be cut", kürzer, ohne den Nachsatz, aber ebenfalls mit den
  angehängten Spurgründen) über
  `mError`/`mExitMessage`, die `onAudioOnlyCutFinished` an
  `finishCutOperation(CutOutcome::Failed, ...)` weiterreicht. In allen drei
  Fällen bleiben die bereits fertigen Track-Dateien für einen erneuten
  Versuch liegen (kein Aufräumen bei einem echten Fehler).

## Bekannte Fallstricke

- **acmod-Normalisierung: was ein neu kodierter Rahmen mit seinem Quellrahmen
  teilt** (Gate `ac3_reencode`): Kopffelder, Lage des Tons (Versatz 0) und
  den Pegel bei Dekodierung ohne Kompression. Nicht geteilt wird das
  Kompressionswort — ein Abspieler mit Dynamikkompression gibt den neu
  kodierten Teil ohne sie wieder (`TODO.md`). Der Rückfall „Originalrahmen
  bei Fehlschlag" ist nur an der Einheit getestet: libav verschleiert
  Dekodierfehler, keine Eingabe erreicht ihn im Schnitt verlässlich.

- **Ein Delay lässt sich auf gleichförmigem Material nicht nachweisen.** Ein
  Dauerton kodiert zu wiederkehrenden AC3-Rahmen; ein Versatz um ganze Rahmen
  kopiert dann dieselben Bytes. Gemessen 2026-09-22: ein Spur-Delay von 200 ms
  ließ den geschnittenen Ton der Tux-Fixture **byte-gleich** (deren AC3 liegt
  konstant bei −24 dB, bei 200 ms Versatz unterscheiden sich 4488 von 48000
  Abtastwerten). Wer eine Zeitverschiebung prüfen will, braucht Rauschen —
  `make_noise_ac3` in `run-gates.sh`.
- **Ein Vorschau-Clip darf an der Segmentnaht das Kanal-Layout wechseln.**
  `computeTargetAcmods` vereinheitlicht **je Segment** auf dessen Mehrheit, und
  ein Clip besteht aus zwei weit auseinanderliegenden Stücken der Aufnahme.
  Gemessen an ZDFneo Rookie 07x11: Cut-Out-Fenster 69 Stereo- gegen 56
  5.1-Rahmen (Mehrheit Stereo), Cut-In-Fenster durchgehend 5.1 — der Clip
  wechselt an der Naht, und das ist kein Fehler. Eine Prüfung darf höchstens
  einen Lauf **je Segment** verlangen, nicht Konstanz.

- **Die Extra-Korrektur kann die Grenze um Sekunden verschieben.** Gemessen am
  Benders-Beispiel (MPEG-2 SD, Comedy Central): 273 Extra-Frames vor dem Cut-Out
  → −10,9 s. Kein Fehler: Schnitt und Burst-Prüfung nutzen dieselbe Formel, sind
  also einig. Ein Konsument, der die Korrektur vergäße, läge Sekunden daneben.
- **Die Tonbilanz des Demuxers erreicht diese Kette NICHT.** `TTESInfo`
  parst pro Tonspur `audio_N_silence_ms` und `audio_N_removed_ms` nach
  `TTAudioTrackInfo::silenceMs`/`removedMs`, abrufbar über `audioSilenceMs(track)`
  / `audioRemovedMs(track)`. **In der App ruft diese Getter niemand auf** (Aufrufer im
  Baum sind nur die Diag-Harnesses `tools/diag/test_esinfo` und
  `tools/diag/test_esinfo_dump`). Das ist
  **kein Versehen in der Zeitkette**: `ttcut-demux` legt jeden Tonrahmen nach der
  Slot-Regel auf das Bild, das sein PTS nennt (`ttcut-demux.md`); die beiden
  Werte sind die Bilanz dieser Platzierung (`silence_ms` = geschriebene
  Stille-Rahmen an Anfang, in Löchern und am Ende; `removed_ms` = in
  Bildlücken verworfene Rahmen). Nach dem Demux laufen Bild und Ton also
  synchron; was unter einem Tonrahmen bleibt, steht in `audio_N_start_offset_ms`
  und wird angewendet (Kante `DELAY → PLAN`). Wer die Bilanz zusätzlich in die
  Zeitrechnung einbezieht, korrigiert zweimal. Marker gibt es für Stille-Einfügungen
  mitten in der Aufnahme (`audio_gap_frames` → „Audio-Gap: X–Y") und für
  Videoverlust (`es_missing_ranges` → „Videoverlust: X–Y … — Audio angepasst").
- **`mAudioGapIndices` ist NICHT Teil dieser Kette.** Diese zweite Liste
  (`.info audioGapFrames`, in `ttavdata.cpp` zu Clustern verarbeitet) dient nur der
  Defekt-Meldung und der Lücken-Markierung des Tonanomalie-Scans
  (`TTAVData::audioGapFrameRanges`), nicht der Cut-Zeitrechnung. `countExtraFramesBefore` liest allein
  `mExtraFrameIndices`. Nicht verwechseln.
- **Delay ist pro Track, Drift-Anzeige nur Track 0.** Bei unterschiedlichen
  Per-Track-Delays zeigt Spalte 4 nur die erste Spur. Wer Track 0 ist,
  bestimmt allein die initiale Ladesortierung (Projekt-Load:
  gespeicherte `<Order>`); danach ist die Reihenfolge user-kontrolliert —
  eine manuelle Umsortierung ändert damit auch die Drift-Anzeige-Spur.

## Redundanz / Konsolidierungskandidaten

- **AC3 dekodieren → umkanalieren → neu kodieren**
  - sites: `extern/ttac3reencoder.cpp:TTAc3Reencoder` (einzige Stelle; benutzt von `extern/ttaudiorepair.cpp:buildRepairTable` und `extern/ttaudiocutter.cpp:TTAudioCutter::cut`)
  - shared purpose: einen AC3-Rahmen so neu kodieren, dass er zwischen kopierten Nachbarn wie sein Quellrahmen spielt
  - status: consolidate → erledigt 2026-10-02 (vorher zwei Ketten, in `buildRepairTable` und im Schnitt)
- **`TTAudioCutter::cut`: Zustand und Schritte der einen Paketschleife**
  - sites: `extern/ttaudiocutter.cpp:CutSession`, `openCutSession`, `writeBytesPacket`, `writeStreamCopyPacket`, `writeOnOutputTimeline`
  - shared purpose: Container, Ausgabe-Zeitachse und Fortschritts-/`[DRIFT]`-Buchhaltung je Aufruf; „Paket ist im Muxer" ist `CutSession::notePacketWritten`
  - status: kept separate → eine Schleife, benannte Schritte; Gate `tools/diag/test_audiocutter_paths`
- **[KONSOLIDIERT `b28a7bd`..`7849f66`]** Die Producer bauen die Sequenz nicht mehr
  jeder selbst. `TTAVData::cutAudioTracks` ist die eine Implementierung von
  Spur-Schleife → `planAudioCut` → `targetAcmods` (AC3, interner
  `computeTargetAcmods`) → `TTAudioCutter::cut`; `TTAVData::buildVideoKeepList` ist die
  eine Stelle für `(index − extra)/fps` (löst zugleich die Audiozeit-Variante der in
  `frame-order.md` notierten Konvertierung). Migriert: `onDoCut`, `doH264Cut`,
  `doAudioOnlyCut` (Stage 1), der `TTCutPreviewTask`-Vollcut, die `TTCutPreview`-GUI-
  Vorschau und die Drift-only-Stelle — alle über `buildVideoKeepList`. `doH264Cut`
  baute die Keep-List anfangs noch mit eigenem `(index−extra)/fps`-Code (die 6. offene
  Kopie dieser Umrechnung);
  ruft auch sie `buildVideoKeepList` direkt auf, kein Sonderfall mehr. Die Producer
  liefern nur noch Keep-List-Quelle, `trackIndices` und Ausgabe-Lambdas.
  Seit `4c56d9d9` entfällt auch `trackIndices` im Regelfall: eine
  Convenience-Überladung von `cutAudioTracks` ohne `trackIndices` baut die
  All-Tracks-Liste selbst und leitet weiter — die `QList<int> tracks; for(...)
  tracks << i;`-Schleife ist an allen drei All-Tracks-Stellen
  (`onDoCut`/`doH264Cut`/`doAudioOnlyCut`) verschwunden. Verhaltensneutral;
  bei `avItem == nullptr` bleibt die Liste leer, was die Hauptüberladung
  ohnehin ablehnt.
  **Bit-identisch belegt** (Benders MP2 deu+eng, ServusTV AC3, `ffmpeg -c copy -f md5`
  vorher/nachher; nach dem Review-Fix erneut belegt: ServusTV H.264, Designermode H.265).
- **Nachzug (Stand 2026-08-15): `doH264Cut`/`doAudioOnlyCut` sind seither selbst
  keine `cutAudioTracks`-Aufrufer mehr.** Die Task-Pool-Umstellung auf eigene
  `TTThreadTask`-Klassen hat den Aufruf aus `TTAVData::doH264Cut` nach
  `TTH26xCutTask::runCut` (`data/tth26xcuttask.cpp`) und aus `doAudioOnlyCut`
  nach `TTAudioOnlyCutTask::runAudioCut` (`data/ttaudioonlycuttask.cpp`)
  verschoben — beide jetzt auf einem Pool-Worker-Thread statt im GUI-Thread.
  `buildVideoKeepList` bleibt in `doH264Cut`/`doAudioOnlyCut` (GUI-Thread) und
  wird per Wertkopie in die Task-Params gereicht. Zählung aktuell (verifiziert):
  **7** `cutAudioTracks`-Aufrufstellen — `onDoCut`, `TTH26xCutTask::runCut`,
  `TTAudioOnlyCutTask::runAudioCut`, `TTCutPreviewTask` (Segmentschleife und
  seit 2026-09-22 auch `createH264PreviewClip`), `ttRebuildMpeg2PreviewClip`,
  `ttRebuildSmartCutPreviewClip` — die Spine selbst
  (`TTAVData::cutAudioTracks`) ist unverändert die einzige Implementierung.
  Für Untertitel gilt seit derselben Umstellung dieselbe Konsolidierung über
  `TTAVData::cutSubtitleTracks`, das `TTCutSubtitleTask` ersetzt (siehe
  Kanten-Semantik `PROD → VKL` und Annahmen-Abschnitt oben).
- **Option A ERLEDIGT (2026-09-22).** Die zwei Vorschau-Pfade
  (`TTCutPreviewTask::createH264PreviewClip`, `ttRebuildSmartCutPreviewClip`)
  bauten ihre Keep-List von Hand ohne Extra-Frame-Korrektur, und der Neubau rief
  zusätzlich den 3-Arg-`TTAudioCutter::cut` — ohne Rasterung, acmod-
  Vereinheitlichung und Spur-Delay. Beide gehen jetzt über `buildVideoKeepList`
  + `cutAudioTracks` wie jeder Endschnitt-Produzent; die Zählung steht damit bei
  **7** Aufrufstellen. Begründung war der gemessene Defekt: ein neu gebauter Clip
  trug einen AC3-Formatwechsel, den der Clip der Task nicht trug, und verlor den
  eingestellten Spur-Delay.
  Belege: Task-Ausgabe vor/nach dem Umbau **byte-gleich** auf progressiv, MBAFF,
  PAFF und HEVC (die Extra-Frame-Korrektur ist auf allem verfügbaren Material ein
  No-op, weil `mExtraFrameIndices` bei H.26x nur echte Doppel-PTS-Defekte enthält
  und PAFF-Feldpaare ausdrücklich ausschließt); Neubau danach byte-gleich zur
  Task; Spur-Delay wirkt nachweislich auf beiden Seiten (auf Rauschmaterial
  gemessen — auf einem Dauerton nicht nachweisbar, siehe Pitfall).
  Gate `preview_clip` (Fälle `preview_clip_h264`/`preview_clip_mpeg2`) vergleicht seither Paketzahl,
  Nutzdaten und die Kanalfolge je Rahmen.

