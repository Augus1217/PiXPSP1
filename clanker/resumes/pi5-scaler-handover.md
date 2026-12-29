# Hand-over: screen sizes on the Raspberry Pi 5 (the scaler)

Written 2026-12-28 for whoever picks this up next. Read it top to bottom once; everything a fresh session
needs is here or named here.

## The task

On a Raspberry Pi 5, PiXPSP1 (Windows XP SP1, ARM64 port) runs only at the size the Pi's boot firmware
picked for the monitor, 1920x1080 on the user's board. `framebuffer_width` / `framebuffer_height` of
`config.txt` have no effect there, and Display Properties offers no other size. The user's monitor shows
1920x1080 but with the wrong proportions, so they want other sizes (1280x1024 first) to fill the screen.

Make a smaller desktop fill the screen on the Pi 5 by programming the BCM2712's scaler (the HVS)
ourselves, leaving the HDMI signal the boot firmware set up alone. Done means:

1. `framebuffer_width=1280` / `framebuffer_height=1024` in `config.txt` gives a full-screen 1280x1024
   picture in the firmware's blue menu, text setup and Windows on the user's Pi 5.
2. Display Properties on the Pi 5 lists the standard sizes up to the monitor's and switching works.
3. The Pi 4, Pi 400 and the virtual machines behave as before.

A fallback if the scaler will not cooperate: accept what the Pi already grants (see below), a smaller
desktop drawn unscaled inside the 1920x1080 picture. The user knows this option and prefers the scaler.

## What is known (measured on the user's Pi 5, 2026-12-28)

The firmware's own log from the board, with `framebuffer_width=1280`, `framebuffer_height=1024`:

```
Pi 5: firmware 1920x1080, config.txt framebuffer 1280x1024
Pi 5: FB 1280x1024 depth 32 pitch 7680 order 0 base 3f400000 size 8294400
Pi 5: original framebuffer layout retained
Pi 5: retrying firmware display size
Pi 5: FB 1920x1080 depth 32 pitch 7680 order 0 base 3f400000 size 8294400
```

- The Pi offers 1920x1080 (GET_PHYSICAL_SIZE).
- Asked for 1280x1024 over the mailbox, it answers 1280x1024 but keeps the 1920x1080 buffer: pitch 7680
  (1920 * 4), size 8294400 (1920 * 1080 * 4), same base. It does not rescale; the scan-out is unchanged.
- Our firmware detects exactly that (`FwPi5RetainedFrame`, `arcfw/arm/config.c`) and falls back to the
  Pi's size (`FwInitializePi5Display`, same file). That fallback is deliberate; without it the picture
  was wrong in earlier tests.
- On the Pi 4 and 400 the GPU firmware (`start4.elf`) stays resident and scales any size to the
  monitor's signal. On the Pi 5 there is no such service: the boot firmware sets one mode and leaves.
- Also seen in that log and not looked into: `Processor clock: 1500 MHz` (a Pi 5 normally runs 2400).

## Where the code is

| What | Where |
|---|---|
| Firmware display set-up (mailbox frame buffer, Pi 5 branches) | `arcfw/arm/jxdisp.c` (an overlay: `arcfw/arm/jxdisp.c.ntdiff`), around `FwPi5DisplaySize` and `FwPi5RetainedFrame` calls |
| Pi 5 size choice, retained-frame test, fallback, config.txt parsing | `arcfw/arm/config.c` (`FwPi5DisplaySize`, `FwPi5RetainedFrame`, `FwInitializePi5Display`, `FwCrashDumpRequested`) |
| Windows display miniport: mode list, mode set over the mailbox | `drivers/bcmvideo/bcmvideo.c` (overlay `.ntdiff`), `drivers/bcmvideo/mailbox.c`; the list is the boot mode plus `BcmStandardSizes` not larger than it, only when the mailbox opens |
| EFI loader's view of the frame buffer (GOP) on ARM64 | `arcfw/arm64/fwefi.c` |
| Linux references already on disk | `~/pixp-src/ref-pi5/` (`vc4_hdmi.c`, `vc4_regs.h`, `vc4_hdmi_regs.h`, `bcm2712.dtsi`, `bcm2712-rpi-5-b.dts`, `rp1.dtsi`, `pinctrl-rp1.c`, `clk-rp1.c`) |
| Linux files still to fetch | `drivers/gpu/drm/vc4/vc4_hvs.c`, `vc4_plane.c`, `vc4_crtc.c`, `vc4_drv.h` from the Raspberry Pi kernel (rpi-6.6.y or later): the BCM2712 scaler is "HVS generation 6", its display list and registers differ from the Pi 4's generation 5 |

Files with a `.ntdiff` beside them are overlays on a Microsoft source file: edit with
`bash scripts/build/nd.sh begin FILE`, then `bash scripts/build/nd.sh end FILE`, and run
`perl tools/srcaudit.pl audit ~/pixp-build/ntroot FILE.ntdiff` before committing. No Microsoft source file
may be tracked in the repository (it is public).

## How Linux does it, and the shortcut

Linux drives everything itself: EDID over DDC, HDMI transmitter and pixel valve timing, and the HVS,
which composes planes from a display list and scales them. The shortcut is to keep the boot firmware's
HDMI mode and timing and change only the HVS display list entry of the one plane: source size 1280x1024
(or whatever is asked), destination the full 1920x1080 output, with the scaling filter set up. Read the
live display list first (the HVS registers and the list the boot firmware left) and change as little of
it as possible. `vc4_plane.c` shows how a scaled plane's list words are built for generation 6;
`vc4_hvs.c` has the register offsets, the filter kernel upload and the BCM2712 register block address
(check `bcm2712.dtsi`: `hvs@...`).

Suggested order:

1. In the firmware, dump the HVS state the boot firmware left (control registers, the active display
   list words) into the log; read it from the board.
2. Decode it against `vc4_plane.c` and confirm it describes one unscaled 1920x1080 XRGB plane.
3. Write a new list for a scaled plane and switch to it; first for one fixed size, in the firmware only.
4. Make it follow `config.txt`, then give `bcmvideo` the same routine for mode changes in Windows and
   let its mode list be built on the Pi 5.
5. Remove the retained-frame fallback only where the scaler path took over.

## Working with the user's board

The emulators do not model the HVS: this is testable only on the user's Pi 5.

- **Firmware log without a serial cable:** `fw_log=1` in `config.txt` writes everything the firmware
  printed up to its menu into `FWLOG.TXT` on the card's FAT volume (written in place; the card must have
  the 32768-byte file, new cards do). Use `FwPrint` for anything you want to see.
- **Remote access:** the board was at 192.168.99.80 (Wi-Fi), account `claude` with an empty password,
  Remote Desktop on. Windows file sharing refuses an empty password, so files move through the Remote
  Desktop client's redirected folder:
  - container `pi5rdp` (image `pixp-rdptest-u`): `rdesktop` with `~/pixp-build/tmp/pirdp/x` as
    `\\tsclient\x`; started as in `~/pixp-build/scratch/pi5/pirdp.sh`, reconnect with
    `docker exec pi5rdp bash /t/rd.sh -r disk:x=/shots/x`;
  - `~/pixp-build/scratch/pi5/p5cmd.sh 'COMMAND' [SECONDS]` types COMMAND into Start > Run; write a
    `.cmd` into the shared folder and run `cmd /c \\tsclient\x\NAME.cmd` with its output redirected to
    `\\tsclient\x\...`;
  - `echo x=1>> file` in a batch file loses the `1` (it is read as a handle): write `echo x=1 >> file`.
  - The session is the user's own (same account): open windows of theirs can block a restart, and the
    two of you take the screen from each other. Wait for the port to go down and come back before
    reconnecting after `shutdown -r`.
- **Changing the firmware on the board:** copy `~/pixp-build/work64/RASPI/obj/arcfw64.bin` to
  `C:\arcfw64.bin` (C: is the card's FAT volume, Windows is on D:). Keep the previous file beside it;
  `C:\arcfw64.old` is the firmware of card 71. A firmware that does not start means the user must rename
  the file on another computer: tell them before each swap.
- **Changing a driver on the board:** copy to `D:\WINDOWS\system32\dllcache` first, then to
  `system32\drivers` (file protection restores from the cache), then restart.
- Tell the user before every change to their board and before every restart.

## Building

One build at a time, from the working tree:

```
bash build/pixp.sh -p arm64 sync                  # repo -> build tree (a single component build does not do it)
bash build/pixp.sh -p arm64 firmware              # arcfw64.bin
bash build/pixp.sh -p arm64 sync drivers          # the port's drivers (bcmvideo.sys)
bash build/pixp.sh -p arm64 card verify           # the card image, checked against the manifest
```

The card is `~/pixp-build/pixp64-pi-setup-card.img`; cards are packaged with the newest
`~/pixp-build/scratch/deliver64*-1228.sh` as a model (image, VMDK, key-stripped copy; the image with the
product key never leaves the user's disks, and the key is never read or printed). Last packaged: ARM64
card 73, 32-bit card 106. Neither has `fw_log`; the next cards do.

## Standing rules that matter here

- The user's memory file index is loaded each session; follow it (report each step, helper scripts in
  `~/pixp-build/scratch`, logs in `~/pixp-build/logs`, at most two emulators, commit and push at
  milestones after `git pull --rebase`).
- Diagnostics for a board go on the blue menu or into `FWLOG.TXT`, not into start-up lines that flash by.
- No GPL code in the port's own binaries: Linux's vc4 driver is a reference for register layouts and
  sequences, not a source to copy from.
- The repository is public: no Microsoft source, no binaries built from it.
