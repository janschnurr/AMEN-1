# Erstes Flashen: Backup, X0X installieren, Rückweg

Diese Anleitung gilt für den ersten Test (M0): das **unveränderte X0X** auf den FM-1 bringen und
wieder zurück zur offiziellen M-VAVE-Firmware. Du brauchst Chrome oder Edge und ein
USB-C-**Datenkabel** (nicht nur Ladekabel).

## A. Backup (vorher, 5 Minuten)

1. Leg auf deinem Rechner einen Ordner `FM-1-Backup` an.
2. Lade dort **beide** offiziellen Firmware-Dateien hinein (Links stehen auch auf der
   Installer-Seite unten bei „Back to the stock firmware“):
   - V16: <https://yms-file-store.oss-cn-hongkong.aliyuncs.com/software/firmware/FM-1.fwsc> →
     umbenennen in `FM-1-V16.fwsc`
   - V15: <https://web.archive.org/web/20261009203224id_/https://yms-file-store.oss-cn-hongkong.aliyuncs.com/software/firmware/FM-1.fwsc>
     → umbenennen in `FM-1-V15.fwsc`
3. Optional, als Plan B: M-VAVEs eigenes Update-Programm **M-UPGRADE** (m-vave.com → Downloads →
   PC Software) herunterladen und in denselben Ordner legen.
4. Falls du auf dem FM-1 eigene Presets/Einstellungen hast, die dir wichtig sind: notier sie dir.
   X0X und später AMEN-1 nutzen denselben Speicherbereich für ihre eigenen Daten.

Warum zwei Dateien? Der FM-1 nimmt nur die Version an, deren Bootloader schon drauf ist. Welche
das ist, merkt der Installer selbst und sagt es dir. Du musst es vorher nicht wissen.

## B. X0X installieren

1. FM-1 per USB an den Rechner, einschalten.
2. In Chrome/Edge öffnen: <https://charlesvestal.github.io/fm1-x0x/install/>
3. Auf **Install** klicken, im Browser-Dialog den FM-1 auswählen und MIDI-Zugriff erlauben.
4. **Nicht abstecken, Rechner nicht schlafen lassen**, bis der Installer fertig meldet.
5. Der FM-1 startet neu in X0X. Kurzer Funktionstest:
   - Schwarze Taste 1 drücken → Kick ist zu hören
   - Weiße Tasten 1, 5, 9, 13 drücken, dann **PLAY** → Kick auf jeder Viertel
   - Einen der 4 Knöpfe drehen → Wert unten im Display ändert sich
6. Schreib mir: „X0X läuft“ (oder was nicht klappt, gern mit Foto vom Display).

## C. Zurück zur offiziellen Firmware

1. Gleiche Installer-Seite öffnen, ganz nach unten zu **„Back to the stock firmware“**.
2. Bei „Choose the file you downloaded“ die Datei `FM-1-V16.fwsc` auswählen.
3. **Install the stock firmware** drücken, warten bis „Done“.
4. Meldet die Seite „Nothing was written … choose the other file“: Das ist harmlos. Dann
   `FM-1-V15.fwsc` wählen und nochmal drücken.
5. Der FM-1 startet mit der M-VAVE-Firmware. Danach kannst du X0X (bzw. später AMEN-1) jederzeit
   wieder über Teil B installieren.

## D. Notfall

- **X0X stürzt beim Start zweimal ab** → es startet automatisch im **SAFE MODE** (kein Ton, aber
  USB geht). Dann einfach Teil B (neu installieren) oder Teil C (zurück) ausführen.
- **Taste klemmt/Knopf falsch** → OCT− und OCT+ beim Einschalten halten = Kalibrierung.
- **Update-Modus von Hand**: OCT− und OCT+ fünf Sekunden halten (Countdown; vorher loslassen =
  Abbruch).
- **Display bleibt schwarz, nur die rote Ladelampe** (z. B. Kabel beim Flashen gezogen): Der Chip
  ist dann im eigenen Update-Modus („WL80UBOOT“). Den sieht kein Web-Installer. **Nichts weiter
  probieren und mir Bescheid geben.** Das X0X-Rettungsskript (`tools/fm1_rescue.py`) holt den
  FM-1 von Mac oder Linux aus zurück. Bei dir unter Windows geht das über WSL mit `usbipd-win`;
  ich führe dich dann Schritt für Schritt durch. Das Skript sichert zuerst den ganzen Speicher und
  schreibt nie den Bootloader.
- **Letzter Ausweg**, wenn der FM-1 gar nicht mehr am USB auftaucht:
  [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) (kleine RP2040-Platine an
  den USB-Leitungen).

Firmware installieren geschieht auf eigenes Risiko. X0X ist aber so gebaut, dass man schwer
hängen bleibt: Bootloader und Gerätedaten werden nie überschrieben.
