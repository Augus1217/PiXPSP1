# Hardware test plan for the build after the review (2026-12-31)

What the review changed was built for both ports and run in QEMU. Nothing of it has run on a board. The
ARM64 cards are made; the 32-bit build is still running (state at the end). This is
what to try on hardware, in the order of what would hurt most if it were wrong. The cards and the folder of
test programs are named at the end.

For each step: what to do, what is right, and what to send back when it is not.

## 0. Before anything

- Keep the card you last tested and know to be good. These cards are new builds of everything.
- 16-bit OpenGL windows on the Pi 4 and a few more are known to be open (`GAPS.md`); they are not part of
  this plan. The Pi 5 with devices on both USB controllers is in section 8, for the second card.

## 1. Does it start and install (every board you have)

The kernel, both HALs, the loader and the firmware were changed in batch 1 and 2, and one of those changes
did not start on a Cortex-A72 until it was corrected. The emulated Pi 4 starts; a real one is the proof.

| Board | Card | Right |
|---|---|---|
| Pi 4 or Pi 400, 64-bit | ARM64 | blue menu, text setup, GUI setup with its questions, Welcome, desktop |
| Pi 5, 64-bit | ARM64 | the same; from the SD card, and from NVMe if you have one (see 3) |
| Pi 4 or Pi 400, 32-bit | 32-bit | the same |
| Pi 3 or Pi 2, 32-bit | 32-bit | the same |
| VMware Fusion / UTM | ARM64 (VMDK or qcow2) | the same |

If a board stops before the desktop: a photograph of the screen, and which stage (rainbow, blue menu, "Setup
is loading files", the blue text setup, GUI setup, Welcome). A stop code with its four numbers is the most
useful thing there is.

On the blue menu, once: F8, then Enter on "Safe Mode". Right: safe mode starts (32-bit; Enter used to do
nothing there).

## 2. The test programs (every installed system)

Copy `review-tests-1231\arm` or `arm64` with `runtests.cmd` to the system, open a Command Prompt as an
administrator in that folder and run `runtests.cmd`. It writes `results.txt`.

Right: no line with WRONG or FAIL, and these counts of "ok":

| Program | What it shows | Right |
|---|---|---|
| `traptest teb` | the kernel no longer trusts the program's thread register (batch 1, high) | ok |
| `traptest bkpt`, `xn`, `probe`, `clock`, `div` | breakpoints, an execute fault on the shared page, the clock (100 x `Sleep(1)` is near 100 to 200 ms, not 1.5 s), divide by zero | ok each |
| `tlstest` | a DLL with thread-local data loaded after the program started (batch 4, high; it used to end the program) | `tlstest: ok` |
| `ehtest` | C++ exceptions: rethrow, nested catch, `__finally` once (5b, 3) | 31 lines ok |
| `estest` | COM+ Events: store, find, change, remove; a transient subscription; refusals (5c) | `estest: ok` |
| `ctest` | the kit's C run-time | `0 failed` |

Send `results.txt` if anything else comes out. On the Pi the clock test is the one most likely to differ from
the emulator.

## 3. Storage

- **SD card, default mode, Pi 4 and Pi 5:** copy a file of a few hundred MB to the card and back, compare
  (`fc /b`). The SD driver's waits and its recovery after an error were changed (batch 2).
- **Pi 5 with NVMe:** start from it and install to it. The firmware's NVMe code got a transfer limit and
  barriers (batch 1) and was never run. A stop while "Setup is loading files" would point here.
- **A second USB stick with the same serial number as the first**, if you have two identical ones: both
  plugged in. Right: both appear. Before: a stop 0xCA.
- **exFAT stick:** copy files to it, move a folder into another, safely remove, plug in again: no "needs to be
  checked". (Lock order, the list after a move, the flush before the clean mark.)
- **PiXP Disk Management:** open it, plug a USB stick in: the picture refreshes by itself. With the tool
  open, repartition the stick from `diskpart` in another window, then try to delete a partition in the tool
  without pressing Refresh. Right: it says the disk has changed and does nothing. **Use a stick with nothing
  on it.**

## 4. Display, sound, 3D (Pi 4)

- `ddtest d3d8hal 10` from the folder of test programs (or any Direct3D 8 game you used before): right is a picture as
  before and a frame rate not clearly lower. The Direct3D device now hands its OpenGL context over at every
  call, which cost about a tenth in the emulator's software OpenGL; on the board it is not measured. **A
  number of frames in 10 seconds from this card and from the last good card is what I need.**
- Any OpenGL program you used before (the 3D core's buffers got a limit and their lifetime was changed, batch
  2): start it twice at once, close one. Right: the other goes on.
- Sound plays; change the volume and the output device in Control Panel while it plays.
- A USB keyboard's Caps Lock and Num Lock lights follow the keys.

## 5. Network

- Wired: an address by DHCP, a page in Internet Explorer.
- Wireless, if the board has it and config.txt names a network: the same.
- Copy a large file to and from a share of another computer and compare.
- The Pi 4's Ethernet unplugged and plugged in again while copying: the copy stops with an error or goes on,
  the system does not hang.

## 6. Programs

- WordPad, Paint (open a JPEG: 16-bit colour paths of GDI+ changed), Internet Explorer on a page with script,
  Windows Media Player with a file, Help and Support Center, Computer Management.
- Open a `.zip` in Explorer, drag a file out, drag a folder in.
- `cscript` with any script of `\WINDOWS\system32` (`eventquery.vbs /?`): text comes out. A script with an
  error in it now prints the error with file and line where it printed nothing.
- **x86 programs** (both ports; the 32-bit one through Box86, the ARM64 one through WOW64): start the ones
  you used before. On ARM64: an x86 installer that uses Windows Installer (Office 2003 setup was the test
  before). The x86 side's ntdll and the Installer were rebuilt.
- The bundled programs of `\NT4APPS` and `\PIXPPORTS` start (they are as before, but they run on a new C
  run-time and a new exception handler): 7-Zip, Notepad++, FileZilla, one game.
- Remote Desktop into the system from another computer, and out of it.

## 7. Things that only show over time

- Leave it running an hour with a program open, then use it: no stop, the clock is right.
- Shut down from the Start menu: it powers off (ARM64) or says it is safe (32-bit), and the next start does
  not check the disk.
- Log off and on again as the limited user "User".

## What to send back

For each board: which card, how far it got, `results.txt`, and for anything wrong a photograph or the text.
If a board does not start at all, try the last good card on it once, to tell the build from the board.

## 8. The second card: the three changes the review had left open

Only on the cards named "deferred". They are the review build plus three changes that were written after it
and are on the branch `sp3-work-plus-review-deferred`. If something is wrong on a "deferred" card, try the
same step on the "review" card: that tells these three changes from everything else.

- **exFAT, making a file shorter:** on an exFAT stick, save a large file, then save a much smaller one over
  it under the same name (Notepad over a file of a few MB does it), and empty a file to nothing
  (`type nul > file`). Safely remove, plug in again. Right: the files have the new lengths, no "needs to be
  checked", and the free space came back. Then the same once more, pulling the stick out *without* safe
  removal right after the save: after the check the file is either the old or the new one, never a file
  whose length points at clusters that belong to another file.
- **Pi 5, the second USB controller:** a device in each of the four USB ports, one after another and then
  all at once (keyboard, mouse, a stick, a hub with something behind it). Right: every one works in every
  port. Before: a device on the other controller than the first one could answer for the wrong device.
- **Memory above what a device can address (the HAL's map registers):** these come into use by themselves
  on a Pi 4 or Pi 5 with 8 GB under the ARM64 card, on a virtual machine given 4 GB or more, and on a 32-bit
  Pi 4 with more than 1 GB. On such a machine everything of sections 3 and 5 is the test: copy large files
  to and from the SD card, a USB stick and a network share and compare them (`fc /b`). A wrong byte in a
  copied file, or a stop 0x2E, 0x7A or 0x77, would point here.
- **The DMA test driver** (`deferred-arm64\pixpdma.sys`, and `deferred-arm` when the 32-bit build is there):
  copy it to `C:\`, then as an administrator

      sc create pixpdma type= kernel binPath= C:\pixpdma.sys
      sc start pixpdma
      reg query HKLM\SYSTEM\CurrentControlSet\Services\pixpdma

  `sc start` always says the driver failed to start: it runs its tests and leaves. Right: the value
  `Failed` is 0. `Result` holds a line for each test; send it if `Failed` is not 0.
- The load option `DMABOUNCE` is for the emulators only. Do not put it in a board's boot options: the SD
  driver of the Pi does part of a transfer without DMA and does not work with it.

## The cards and the test programs

In `BigDisk/pixp-cards/`, each with a `.sha256` beside it. Both ARM64 cards ask setup's questions.

| Card | What it is |
|---|---|
| `pixp64-pi-setup-card.review-1231.img` | ARM64, the review branch (`sp3-work-plus-review`) |
| `pixp64-pi-setup-card.deferred-1231.img` | ARM64, the same plus the three changes of section 8 |
| `pixp64-pi-setup-card.sp3-handover-1230.img` | ARM64, the card of 2026-12-30 from before the whole-tree review: the last one handed over |

The 32-bit cards are not built yet; this table gets their names when they are.

The test programs are in `~/pixp-build/handover/review-tests-1231/`: `arm64` and `arm` with `runtests.cmd`
(section 2; `ddtest.exe` of section 4 is in the same folder), and `deferred-arm64` with the DMA test driver.
