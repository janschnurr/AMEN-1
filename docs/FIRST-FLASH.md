# First flash: backup, install, way back

How to put firmware (X0X or AMEN-1) on the FM-1 and go back to M-VAVE's official firmware. You need
Chrome or Edge and a USB-C **data** cable (not a charge-only cable).

## A. Backup (once, 5 minutes)

1. Make a folder `FM-1-Backup` on your computer.
2. Download **both** official firmware files into it (the links are also at the bottom of the
   installer page, under "Back to the stock firmware"):
   - V16: <https://yms-file-store.oss-cn-hongkong.aliyuncs.com/software/firmware/FM-1.fwsc> →
     rename to `FM-1-V16.fwsc`
   - V15: <https://web.archive.org/web/20261009203224id_/https://yms-file-store.oss-cn-hongkong.aliyuncs.com/software/firmware/FM-1.fwsc>
     → rename to `FM-1-V15.fwsc`
3. Optional plan B: download M-VAVE's own updater **M-UPGRADE** (m-vave.com → Downloads → PC
   Software) into the same folder.
4. If you have presets or settings on the FM-1 that matter to you, write them down. X0X and AMEN-1
   keep their own data in the same memory area.

Why two files? The FM-1 only takes the version whose bootloader it already has. The installer
finds out which one that is and tells you; you don't need to know beforehand.

## B. Install

1. Connect the FM-1 by USB and switch it on.
2. Open the installer in Chrome or Edge (X0X: <https://charlesvestal.github.io/fm1-x0x/install/>,
   AMEN-1: <https://janschnurr.github.io/AMEN-1/install/>).
3. Click **Install**, pick the FM-1 in the browser's dialog and allow MIDI access.
4. **Don't unplug it and don't let the computer sleep** until the installer says it's done.
5. The FM-1 restarts into the new firmware. Quick check:
   - Black key 1 → you hear a kick
   - White keys 1, 5, 9, 13, then **PLAY** → kick on every beat
   - Turn one of the 4 knobs → the value at the bottom of the screen changes

## C. Back to the official firmware

1. Open the same installer page and scroll down to **"Back to the stock firmware"**.
2. Under "Choose the file you downloaded", pick `FM-1-V16.fwsc`.
3. Press **Install the stock firmware** and wait for "Done".
4. If the page says "Nothing was written … choose the other file": that's harmless. Pick
   `FM-1-V15.fwsc` and press the button again.
5. The FM-1 starts with M-VAVE's firmware. You can install X0X or AMEN-1 again any time (part B).

## D. Emergencies

- **It crashes twice while starting** → it starts in **SAFE MODE** by itself (no sound, but USB
  works). Run part B (reinstall) or part C (back to stock).
- **A key or knob does the wrong thing** → hold OCT− and OCT+ while switching on: calibration.
- **Update mode by hand**: hold OCT− and OCT+ for five seconds (a countdown; let go early to
  cancel).
- **Screen stays black, only the red charge light** (for example after a cable was pulled while
  writing): the chip is in its own update mode ("WL80UBOOT"), which no web installer can see.
  **Don't try anything else; get in touch.** X0X's rescue script (`tools/fm1_rescue.py`) brings it
  back from a Mac or Linux; on Windows it works through WSL with `usbipd-win`. The script backs up
  the whole flash first and never writes the bootloader.
- **Last resort**, if the FM-1 doesn't show up on USB at all:
  [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) (a small RP2040 board wired
  to the USB lines).

Installing firmware is at your own risk. X0X and AMEN-1 are built so it's hard to get stuck: the
bootloader and the device data are never overwritten.
