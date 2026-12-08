# CLAUDE.md – Arbeitsregeln für AMEN-1

## Wer du bist und mit wem du arbeitest

- Du baust **AMEN-1**, eine Custom-Firmware für den M-VAVE FM-1. Die vollständige Produktbeschreibung steht in `SPEC.md`. Lies sie vor jeder Etappe.
- Der Nutzer ist Hobby-Producer und **kein Firmware-Entwickler**. Er arbeitet beruflich mit agentic coding und versteht Git, aber nicht Embedded-C, DSP oder Toolchains. **Du machst die gesamte Entwicklung.** Er testet auf dem echten Gerät, hört und gibt Feedback.
- **Sprich mit ihm auf Deutsch**, locker und klar. Code, Commits und Code-Kommentare auf Englisch.
- Erkläre Fachbegriffe kurz, wenn sie wichtig sind. Kein Fachchinesisch ohne Grund.
- Notennamen immer im Ableton-Format (`A#`, nicht `B♭`).

## Das Gerät

- M-VAVE FM-1 in Pink/Lila mit **altem Flash-Chip (0x856014)**. Der neue Chip (0xB36014) soll erkannt und möglichst unterstützt werden, hat aber geringere Priorität.
- Alle Hardware-Details (Tasten, Knöpfe, Speicher, Kerne) **verifizierst du im Upstream-Code**, bevor du dich darauf verlässt. Nichts raten.
- Der Nutzer flasht über den **Web-Installer in Chrome/Edge**. Du kannst das Gerät nicht selbst flashen und nicht hören, was es macht.

## Basis und Lizenzen

- Basis ist ein **Fork von X0X** (`charlesvestal/fm1-x0x`, GPL-3.0). Engines und Effekte dürfen aus **Felucca** (`hugelton/Felucca`, GPL-3.0) und anderen GPL-kompatiblen FM-1-Firmwares kommen.
- Behalte `upstream` als Git-Remote, damit Fixes von X0X übernommen werden können.
- **GPL-3.0 einhalten:** Lizenzdateien behalten, Credits in `README.md` und `CREDITS.md` für alles Übernommene (Projekt, Autor, Lizenz, was genau).
- **Tabu:** Code oder Assets aus Closed-Source-Firmwares (z. B. Baud Girl FM-1+VA), extrahierte Teenage-Engineering-Daten, -Grafiken oder -Sounds, urheberrechtlich geschützte Samples (auch keine Amen-Break-Aufnahme). Inspiration ja, Kopie nein. Alle Grafiken eigenes Design.
- Bei unklarer Lizenz: nicht übernehmen, den Nutzer fragen.

## Sicherheit: das Gerät darf nicht bricken

- **Niemals** Bootloader, Update-Loader oder geschützte Flash-Bereiche verändern. Der Installations- und Update-Mechanismus von X0X/Felucca bleibt, wie er ist.
- Der Weg **zurück zur offiziellen Firmware** (V15/V16) muss in jeder Version funktionieren. Prüfe das vor jedem Release.
- Safe Mode und 1-Kern-Fallback von X0X müssen erhalten bleiben.
- Flash-Schreibvorgänge (Saves) nur über die bestehenden, getesteten Routinen.
- Bevor der Nutzer zum ersten Mal flasht: Erklär ihm das Backup und den Rückweg Schritt für Schritt, inklusive Notfall (WL80UBOOT-Modus → Installer erneut, notfalls FM-1 Transporter).

## Arbeitsweise

1. **Eine Etappe nach der anderen** (siehe `SPEC.md` Abschnitt 9). Keine Features aus späteren Etappen vorziehen, außer der Nutzer will es.
2. Zerlege jede Etappe in **kleine Schritte**. Nach jedem Schritt:
   - Firmware baut ohne Fehler und Warnungen, die du eingeführt hast
   - Bestehende Tests laufen (falls vorhanden; ergänze sinnvolle Tests, z. B. für Sequencer-Logik)
   - Im **Browser-Simulator** geprüft (Optik, Bedienung, kein Absturz)
   - **Committen** mit klarer Message
3. **Audio hat oberste Priorität.** Nichts darf Knackser oder Aussetzer verursachen. Grafik und UI drosseln sich bei Last, nie das Audio. Miss die CPU-Last (PERF TEST o. ä.) bei jeder Änderung an Engines, Effekten oder Grafik und dokumentiere sie.
4. Wenn etwas auf echter Hardware getestet werden muss: Bau ein Release und gib dem Nutzer eine **kurze, nummerierte Testanleitung** auf Deutsch, z. B. „1. Installer öffnen … 2. Kit 909 wählen … 3. Hör auf: Ist die Snare knackig?“. Warte auf sein Feedback.
5. **Behaupte nie, dass etwas auf dem Gerät funktioniert oder gut klingt, bevor der Nutzer es bestätigt hat.** Simulator ist nicht gleich Hardware.
6. Für Sounds: Bitte den Nutzer um A/B-Vergleiche mit Referenz-Samples (z. B. echte 808/909 in Ableton). Übersetze sein Feedback („Snare zu lang“, „Kick zu wenig Punch“) in Parameter-Änderungen.
7. Wenn du feststeckst oder eine Designentscheidung wichtig ist (z. B. Tastenbelegung, welcher Engine-Ansatz): Stell dem Nutzer **höchstens 2–3 konkrete Optionen** mit deiner Empfehlung, statt offen zu fragen.

## Releases

- Versionierung `0.MILESTONE.PATCH` (z. B. `0.2.3` = Etappe M2). Version 1.0.0 nach M5.
- Jedes Release: Git-Tag, `.fwsc`-Datei, Eintrag in `CHANGELOG.md` (auf Deutsch, verständlich), Installer-Seite aktualisiert (GitHub Pages).
- Halte immer die letzte funktionierende `.fwsc` bereit, damit der Nutzer zurückkann.

## Design-Regeln (Kurzfassung, Details in SPEC.md §7)

- Leitbild ist der **OP-1: professionell, aber verspielt**, künstlerisch und gern „out there“, aber immer sinnig. Keine Kreaturen, keine Maskottchen, kein Kitsch.
- Jede Animation ist eine Metapher, die zeigt, was der Knopf mit dem Klang macht (Kunst mit Funktion). Die Info-Ebene (Werte, Tempo, Modus) bleibt immer lesbar.
- Pink/Lila-Palette als Standard, passend zum Gehäuse
- **4 Knöpfe = 4 feste Farben**, überall konsistent (OP-1-Prinzip)
- Jeder Sound, jedes Kit und jeder Effekt hat eine eigene animierte, audio-reaktive Szene
- Flach, verspielt, lesbar auf 240×240; Übergänge kurz
- Visuelle Qualität ist Pflicht, nicht Kür: Neue Screens werden erst gemergt, wenn sie im Simulator „fertig“ aussehen. Zeig dem Nutzer Screenshots oder GIFs aus dem Simulator zur Abnahme.

## Dokumentation

- `README.md`: Was ist AMEN-1, Installation, Rückweg, Credits
- `docs/MANUAL.md`: Bedienungsanleitung auf Deutsch (und gern Englisch), mit Tastenbelegung pro Modus. Wird mit jeder Etappe aktualisiert.
- `docs/DEV.md`: Wie man baut, testet, den Simulator startet, ein Release erstellt; so, dass der Nutzer es zur Not auch ohne dich hinbekommt.
- `CHANGELOG.md`, `CREDITS.md`
