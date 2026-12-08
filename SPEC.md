# AMEN-1 – Produkt-Spezifikation

> Custom-Firmware für den M-VAVE FM-1 (Pink/Lila-Edition).
> Eine Pocket-Box zum **Drums programmieren** und **mit Synths und Bass spielen**, gemacht für **Drum & Bass und Hip-Hop**.
> Die Ergebnisse werden gesampelt (SP-404 MKII, Ableton). AMEN-1 ist ein Instrument, keine DAW.
> **Die Optik ist ein Kernfeature und kein Extra.**

---

## 1. Vision in einem Satz

Ein OP-1-artiges Instrument im Taschenformat: Kit oder Sound wählen, mit vier farbcodierten Knöpfen formen, Effekte drauf, alles wunderschön animiert. Dazu Drum-Sounds, die sich wie die echten Maschinen (808, 909 …) anfühlen und tunen lassen.

## 2. Zielnutzer

- Hobby-Producer (Ableton Live 12, Push 2, SP-404 MKII mit DOOM OS), Genres DnB (Liquid) und Hip-Hop (Boom Bap, Lo-Fi).
- Spielt Gitarre und Bass, aber kaum Klavier. Darum sind **Scale-Lock und Chord-Modus wichtig**.
- Kein Firmware-Entwickler. Das ganze Projekt wird mit Claude Code gebaut.

## 3. Hardware (bitte im Upstream-Code verifizieren)

- M-VAVE FM-1, **alter Flash-Chip (0x856014)**. Der neue Chip (0xB36014) soll trotzdem unterstützt oder zumindest sauber erkannt werden.
- 240×240-Farbdisplay, 27 Tasten (weiß und schwarz, mit LEDs), 4 Drehregler, Tasten wie SELECT / ALGORITHM / PRESETS / OCT− / OCT+ usw.
- Prozessor mit 2 Kernen, ca. 240 MHz, wenig RAM, Sample-RAM nur wenige KB/MB.
- USB-C (MIDI, Audio), TRS-MIDI-In, Line/Kopfhörer-Out, interner Lautsprecher.
- Die genaue Tasten- und Knopfbelegung kommt aus dem Upstream-Code (X0X/Felucca). Die Belegung unten ist die **Absicht** und darf an die echte Hardware angepasst werden.

## 4. Basis

- **Fork von X0X** (`github.com/charlesvestal/fm1-x0x`, GPL-3.0). Das ist ein Felucca-Fork mit 808-, 909- und 303-Engines, Breaks, Sequencer, Web-Installer, Safe Mode und Zwei-Kern-Erkennung.
- Engines und Effekte dürfen aus **Felucca** (`github.com/hugelton/Felucca`, GPL-3.0) übernommen werden: ANALOG, FM6, PHASE, LOFI, DRUM, Reverb, Delay, Chorus, Distortion, Limiter, USB-Audio usw.
- Andere GPL-Firmwares (SLOOP, Hortator, h1 …) dürfen als Code-Quelle dienen, wenn die Lizenz passt und Credits gesetzt werden.
- **Nur als visuelle Inspiration, ohne Code- oder Asset-Übernahme:** Teenage Engineering OP-1 (Hauptreferenz), dazu OP-Z/OP-XY und Baud Girl FM-1+VA (Closed Source). Keine extrahierten TE-Grafiken, -Daten oder -Sounds.

## 5. Bedienkonzept: zwei Hauptmodi

Umschalten per Moduswechsel-Taste, mit animiertem Übergang.

### 5.1 DRUM-Modus

**Ansichten:**

1. **KIT**: Kit wählen, Pads anspielen (die Tasten sind die Pads), Sound-Parameter
2. **SEQ**: 16-Step-Sequencer, die Tasten sind die Steps
3. **MIX**: Level, Pan, Mute und Solo pro Voice

**Kits** (synthetisiert, damit tunebar und RAM-schonend; Samples optional):
| Kit | Charakter |
|---|---|
| 808 | Langer Kick mit Tune und Decay, Snare, Clap, Hats, Cowbell, Toms, Rim |
| 909 | Punchiger Kick, Snare mit Snappy-Anteil, Clap, Hats, Ride/Crash |
| 707 | Knackig und trocken |
| 606 | Leichte Hats, kleine Kicks |
| BOOM BAP | Staubig, 12-Bit- bzw. SP-1200-Charakter, fette Snare, swingend |
| DNB | Kurzer, tighter Kick, heller Crack-Snare, Rim, Shaker, Ride |
| LOFI | Weich, gefiltert, Vinyl-Rauschen |
| BREAKS | Loops aus User-Slots (X0X-Break-Tool BR1, BR2 …). **Keine** urheberrechtlich geschützten Breaks mitliefern, der Nutzer lädt eigene. |

**Voices pro Kit:** mindestens Kick, Snare, Clap, Rim, Closed Hat, Open Hat, Ride/Cymbal, Perc/Tom. Gern 8–12.

**Parameter pro Voice** (4 Knöpfe = 4 Farben, siehe Designsystem):

- Seite 1: **TUNE · DECAY · TONE · DRIVE**
- Seite 2: **LEVEL · PAN · SNAP/NOISE (voice-spezifisch) · SEND (FX)**
- Die Werte sollen sich anfühlen wie an der echten Maschine, z. B. die 808-Kick mit langem Decay und Pitch-Sweep, die 909-Snare mit Tone- und Snappy-Regler.

**Sequencer:**

- 16 Steps pro Pattern (Option 32/64), 16 Patterns pro Projekt
- Pro Step: an/aus, **Velocity/Accent**, Ratchet/Flam, Probability, Nudge
- **Swing** global (50–75 %), Tempo 60–200 BPM, **Tap Tempo**
- Live-Record (über die Pads einspielen, quantisiert) und Step-Record
- Pattern kopieren, einfügen, löschen; Pattern-Wechsel am Pattern-Ende
- Metronom, Mute/Solo pro Voice
- Parameter-Locks pro Step (Goodie, ab M5)
- Vorlagen-Patterns: DnB 2-Step, Amen-artiger Groove (eigenes Pattern, kein Sample), Boom Bap, Halftime

### 5.2 SYNTH-Modus

**Ansichten:**

1. **PLAY**: frei spielen, mit großer Animation
2. **SOUND**: 4 Knöpfe formen den Klang, mehrere Seiten
3. **ARP/CHORD**: Arpeggiator, Chord-Modus, Scale-Lock

**Kuratierte Presets** (auf den Engines aus X0X/Felucca):
| Kategorie | Presets |
|---|---|
| BASS | SUB (Sinus), REESE (verstimmte Saws, für DnB), 808 BASS (Glide, Drive), ACID (303), FM BASS |
| KEYS | RHODES (FM6, DX7-Stil-EP), WURLI, SOUL ORGAN |
| PADS | WARM PAD, AIR PAD, STRINGS |
| LEAD/BELL | GLASS BELL (FM), PLUCK, SOFT LEAD |

- Pro Preset 4 Haupt-Makros, z. B. bei REESE: DETUNE · CUTOFF · RESO · GLIDE.
- Allgemein: Mono/Poly, Glide, Oktave, Velocity.
- **Scale-Lock:** Tonart und Skala wählen (Moll, Dorisch, Dur, Pentatonik …), dann gibt es keine falschen Töne.
- **Chord-Modus:** Eine Taste spielt einen ganzen Akkord. Chord-Sets in Moll mit m7, m9, maj7, maj9, 6/9 (Liquid-Vibe).
- **Arpeggiator:** Up, Down, Up/Down, Random; Rate synchron zum Tempo; Hold.
- Notennamen im **Ableton-Format** (`A#` statt `B♭`).

### 5.3 Drums im Hintergrund (ab M2)

Das zuletzt gespielte Drum-Pattern kann im SYNTH-Modus weiterlaufen, damit man Basslines zum Groove jammen kann. Wenn die CPU knapp wird, drosselt sich die Reverb-Qualität automatisch, der Audio-Thread darf aber nie aussetzen.

## 6. Effekte

Jeder Modus hat eine **FX-Kette mit 4 Slots**. Die Knöpfe steuern immer den gewählten Slot.

1. **FILTER**: LP, HP, BP, Resonanz, Cutoff (mit Sweep-Animation)
2. **COLOR**: Tape (Sättigung, Wow/Flutter), Bitcrush/Downsample (SP-1200/Lo-Fi), Drive
3. **DELAY**: Tempo-synchron (1/8, 1/8., 1/4 …), Feedback, Ping-Pong, Filter im Feedback
4. **SPACE**: Room, Hall, Spring, Size, Damp, Mix

**Dazu:**

- **PUMP**: Sidechain-artiges Ducken vom Kick (wichtig für DnB)
- Master-Limiter (immer an)
- Performance-FX (Goodie): Repeat/Stutter, Freeze, Filter-Throw, Tape-Stop

## 7. Designsystem (Fokus!)

**Ziel:** Wie der OP-1: **professionell, aber verspielt**. Künstlerisch und gern ein bisschen „out there“, aber immer sinnig. Jede Grafik hilft beim Verstehen und Bedienen. Man soll das Gerät herumzeigen wollen.

### 7.0 Gestaltungsprinzipien

1. **Kunst mit Funktion:** Jede Szene ist eine künstlerische, überraschende Metapher, aber jeder Knopf verändert sie sichtbar und nachvollziehbar. Wer am Knopf dreht, versteht durchs Hinschauen, was mit dem Klang passiert.
2. **Professionelle Grundordnung:** Strenges Raster, klare Typografie, viel Freiraum, wenige Farben. Die Verspieltheit kommt aus Formen und Bewegung, nicht aus Chaos.
3. **Zwei Ebenen:** Eine **Kunst-Ebene** (die Szene) und darüber eine **Info-Ebene** (Parameterwerte, Tempo, Pattern, Modus), die immer lesbar bleibt.
4. **Mut zur Abstraktion:** Inspiriert von Bauhaus, Swiss Design und dem OP-1. Geometrische Kompositionen und unerwartete Bilder sind erwünscht, z. B. ein Filter als Landschaft oder ein Delay als Treppe ins Nichts, solange die Bedeutung erkennbar bleibt.
5. **Keine Maskottchen, keine Kreaturen, kein Kitsch.** Kein generischer Gamer- oder Neon-Look.
6. **Konsistenz:** Gleiche Bewegungssprache (Easing, Timing) und gleiche Formensprache in allen Szenen.

### 7.1 Farben, passend zum Pink/Lila-FM-1

- Hintergrund: sehr dunkles Aubergine/Violett, kein reines Schwarz
- Primär: Pink/Magenta (wie das Gehäuse)
- Sekundär: Lavendel/Flieder
- Akzente: ein kühler Kontrast (Mint oder Cyan) für aktive Zustände, Warm (Peach/Amber) für Warnungen
- **Knopf-Farbcodes (OP-1-Prinzip):** Jeder der 4 Knöpfe hat eine feste Farbe, z. B. Pink · Lavendel · Mint · Peach. Jeder Parameter wird überall in der Farbe seines Knopfs angezeigt. So weiß man immer sofort, welcher Knopf was macht.
- Weitere Paletten sind als Goodie erlaubt (z. B. eine helle „Paper“-Variante), in den Einstellungen umschaltbar. Pink/Lila bleibt der Standard.

### 7.2 Stil

- Flache Vektor-Formen, klare Geometrie, knackige Pixel-Fonts mit guter Lesbarkeit auf 240×240
- **Jeder Sound und jedes Kit hat eine eigene animierte Szene bzw. Metapher** (OP-1-Prinzip), die auf Audio (Hüllkurve, Pegel) und Knöpfe reagiert. Beispiele:
  - 808 KICK: eine Lautsprechermembran, die bei jedem Schlag ausschlägt; Decay = wie lange sie nachschwingt
  - 909: eine Reihe Lauflichter wie an der Originalmaschine
  - BOOM BAP: eine sich drehende Schallplatte mit Staub
  - REESE: zwei verstimmte Wellen, die sich umschlingen; Detune = wie weit sie auseinanderdriften
  - SUB: ein atmender Kreis
  - RHODES: schwingende Tines und Hämmer
  - PAD: langsam treibende Wolken
  - BELL: Glocke mit Ringwellen
  - DELAY: Echo-Ringe, die kleiner werden
  - SPACE: ein Raum, der mit Size größer wird
  - TAPE: zwei Bandspulen (eigenes Design, keine TE-Kopie)
  - FILTER: Filterkurve, die sich live verbiegt
- MIX-View: jede Voice als abstrakte geometrische Form (Kreis, Balken, Dreieck …), die auf ihre Trigger reagiert. Größe = Level, Position = Pan.
- Die Beispiele oben sind Startpunkte. Gern mutiger und künstlerischer interpretieren, solange Prinzip 1 (Kunst mit Funktion) erfüllt ist.
- Sequencer: Steps als farbige Blöcke, Velocity als Helligkeit oder Höhe, ein Lauflicht als Playhead
- **Boot-Animation** mit „AMEN-1“-Logo (eigenes Design)
- Animierte Übergänge zwischen Modi und Ansichten (kurz, < 250 ms)
- Die Tasten-LEDs spiegeln den Zustand (Steps, aktive Voice, Scale-Töne)

### 7.3 Technische Regeln für die Grafik

- **Audio hat immer Vorrang.** Grafik läuft mit niedrigerer Priorität bzw. auf dem Kern, der nicht das Audio rechnet. Bei Last wird die Framerate reduziert, nie das Audio.
- Ziel: 30 fps (mindestens 20) mit Dirty-Rectangles und Double-Buffering, wo möglich
- Alle Grafiken als Code bzw. Vektor oder kleine Sprites im eigenen Format; RAM-Budget im Blick
- Szenen werden im Browser-Simulator entwickelt und abgenommen, bevor sie auf die Hardware kommen.

## 8. Goodies (was andere Firmwares auch haben)

- **USB-Audio**: Class-Compliant Audio-Interface, Master-Out direkt in Ableton aufnehmen (aus Felucca übernehmen)
- **USB-MIDI** In/Out, **TRS-MIDI-In**, **MIDI-Clock** In/Out (Sync mit Ableton/SP), Start/Stop
- **MIDI-CC** für alle Knöpfe, MIDI-Learn, Program Change für Kits und Presets
- **Web-Editor** (Chrome/Edge, WebMIDI): Patterns, Kits, Presets, Samples hoch- und runterladen, Backup/Restore; Pattern als MIDI-Datei exportieren
- **Browser-Simulator** (WebAssembly) zum Ausprobieren ohne Gerät
- **Web-Installer** inkl. „Zurück zur offiziellen Firmware“
- **Safe Mode** bei Absturzschleifen; 1-Kern-Fallback (von X0X)
- **Autosave**, mehrere Projekt-Slots, User-Sample-Slots
- **Resampling** (Goodie): den Output in einen Sample-Slot aufnehmen und wieder als Sound nutzen
- Einstellungen: Palette, Helligkeit, MIDI-Kanal, Clock-Quelle, Tastatur-Velocity, Lautsprecher an/aus
- Performance-Anzeige (CPU), wie X0X' PERF TEST

## 9. Etappen (Milestones) mit Abnahmekriterien

Jede Etappe endet mit einem **getaggten Release (.fwsc)**, Changelog und einer **Testanleitung für den Nutzer**.

**M0 – Fundament**

- Fork baut reproduzierbar, Simulator läuft, das unveränderte X0X ist auf dem echten Gerät geflasht und funktioniert.
- Umbenennung auf AMEN-1 (Name, Firmware-Identität, Boot-Screen), Credits und Lizenzen vollständig
- Release-Pipeline: ein Befehl baut die `.fwsc`; der Installer liegt auf GitHub Pages
- Rückweg zur offiziellen Firmware getestet
- ✅ Abnahme: Nutzer flasht AMEN-1, sieht den neuen Boot-Screen, alles läuft wie X0X, und er kann zurück auf V15/V16.

**M1 – Designsystem und UI-Framework**

- Paletten (Pink/Lila als Standard), Fonts, Knopf-Farbsystem, Komponenten (Parameter-Anzeige, Listen, Step-Raster, Modus-Header)
- Boot-Animation, Moduswechsel mit Übergang
- Performance-Regel umgesetzt (Grafik drosselt, Audio nie)
- ✅ Abnahme: Im Simulator und auf dem Gerät sieht alles einheitlich und „mega“ aus, ohne Audio-Aussetzer bei laufendem Pattern.

**M2 – DRUM-Modus**

- Alle Kits aus 5.1, Voice-Parameter, Sequencer mit Velocity, Swing, Tap Tempo, Live- und Step-Record, Patterns kopieren, Vorlagen-Patterns
- Kit-Animationen in einer ersten Version
- ✅ Abnahme: Nutzer baut einen DnB-2-Step- und einen Boom-Bap-Beat, tunt die Kick wie an einer 808 und nimmt ihn per Line-Out oder USB-Audio auf.

**M3 – SYNTH-Modus**

- Alle Presets aus 5.2, Makros, Scale-Lock, Chord-Modus, Arpeggiator, Glide
- Drums laufen im Hintergrund weiter
- Sound-Animationen in einer ersten Version
- ✅ Abnahme: Nutzer spielt eine Reese-Bassline und Rhodes-Akkorde (z. B. D#m9 – F#maj9 – A#m11 – G#6) im Chord-Modus über den laufenden Drum-Loop.

**M4 – FX**

- 4-Slot-Kette pro Modus, PUMP, Limiter, FX-Animationen
- ✅ Abnahme: Filter-Sweep und Delay-Throw klingen sauber, die CPU bleibt im grünen Bereich.

**M5 – Visual Polish und Goodies**

- Alle Szenen künstlerisch ausgearbeitet, einheitliche Bewegungssprache, zusätzliche Paletten, LED-Feedback
- MIDI-Clock, CC-Map, Web-Editor-Anpassungen, Resampling, Performance-FX, Parameter-Locks
- ✅ Abnahme: Alles aus Abschnitt 8 funktioniert; Nutzer würde das Gerät stolz herumzeigen.

**M6 (optional) – „Alles auf einem Gerät“**

- Zweite Sequencer-Spur für Bass/Melodie (im SYNTH-Modus aufnehmen, mit dem Drum-Pattern zusammen abspielen)

## 10. Nicht-Ziele

- Keine DAW: keine Timeline, kein Song-Modus mit Arrangement (höchstens Pattern-Chaining als Goodie)
- Keine Bluetooth-Funktionen
- Keine urheberrechtlich geschützten Samples oder Grafiken
