# Review of the whole tree, 2026-12-30

The tree is read in six batches, each by readers that change nothing, and the findings are then checked against
the code, fixed, built and run. A batch's reports are here as they were written; this page says what became of
each finding. Line numbers in the reports are those of the day they were written.

| Batch | What | Reports | State |
|---|---|---|---|
| 1 | kernel, HAL, loader, firmware | [`batch1-kernel.md`](batch1-kernel.md), [`batch1-hal-boot.md`](batch1-hal-boot.md) | fixed in part, see below |
| 2 | drivers | [`batch2-drivers.md`](batch2-drivers.md) | fixed in part, see below |
| 3 | build system, scripts, tools | [`batch3-build.md`](batch3-build.md) | fixed in part, see below |
| 4 | user mode base: ntdll, kernel32, WOW64, C run-time, setup | [`batch4-usermode-base.md`](batch4-usermode-base.md) | fixed in part, see below |
| 5 | the rest of user mode | [`batch5a-windows-com.md`](batch5a-windows-com.md), [`batch5b-net-admin.md`](batch5b-net-admin.md), [`batch5c-complus.md`](batch5c-complus.md), [`batch5d-gdiplus-rest.md`](batch5d-gdiplus-rest.md) | fixed in part, see below |
| 6 | the port's part of third_party, sdk, apps, docs | [`batch6-thirdparty-sdk-docs.md`](batch6-thirdparty-sdk-docs.md) | fixed in part, see below |

**Where it stands (2026-12-31):** every batch has been read, checked against the code, fixed in part, built for
both ports and run in QEMU; nothing has run on a board, and the one full build of both ports is still to come.
The tables below give the state of every finding: "fixed" with where and how it was checked, "open" with
why. What is open and matters is also in `GAPS.md`. Commits, oldest first: batch 1 `dbbea871`, `ca326ebd`;
batch 2 `dea9e44e`; batch 3 `9409bcf3`, `2787de2c`; batch 4 `898b74f9`; batch 5 `ab314cd2`; the C++ exception
handler `f028f20b`; the build cache and the static run-time `47b9d2d7`; 5d `cd271034`; 5c `b7da1134`;
batch 6 `dc1c05f1`; Wine, the XML libraries and COM+ firing `b6d2ce9b`; the last COM+ mediums `e369ff21`.

Part B of each report is about what a further processor (RISC-V 64 first; MIPS, Alpha, PowerPC perhaps) would
meet. Nothing of it is done yet; it is the list to work from when that port begins.

## Batch 1

Fixed in two passes (commits of 2026-12-30). Built for both ports with no failure. Run in QEMU on the installed
disks of 2026-12-30 with the new kernel, HAL, loader and boot video driver put in, and the new firmware:

- 32 bits (raspi3b): desktop, four processors, `tools/tests/traptest.c` passes `teb`, `bkpt`, `xn`, `probe`,
  `clock`; F8, then Enter on a safe mode entry, starts safe mode.
- ARM64 (virt, UEFI): desktop, power-off through the firmware, `traptest` passes `teb`, `bkpt`, `probe`, `clock`.
  On the kernel of before, `traptest teb` says the kernel wrote where the program's register pointed.
- Both disks on the emulated Pi 4 with 2 GB and the card on the EMMC2 (the `[pi4]` section of config.txt, the
  GIC, memory above 1 GB): the Welcome screen.

**Not run:** anything on a board; the Pi 5 (NVMe in the firmware, the fan's check of the RP1, the probe);
`/MAXMEM`; a second processor on a GICv3 entered at EL2; a firmware without PSCI; a wireless adapter (the key's
protection); everything that needs real caches or a failing device (the reports say which).

One fix was taken out again after its run: a stop in the 32-bit `IoMapTransfer` for a page the internal bus
cannot address (finding 29) stopped the emulated Pi 4 at its first read of the card, because the SCSI port driver
asks for the addresses of every transfer and bcmemmc does not use them.

A third pass the same day: the whole kernel built anew with `-volatile:ms`, the last serial waits bounded; both
ports run again (desktop, four processors, `traptest`). **That pass, commit 1c98b5a2, does not start on a
Cortex-A72**, and so on no Pi 4 or 5: with the option every access of a volatile object is an ordered load or
store, which faults on an address that is not aligned, and the 64-bit system time of the shared page is at
offset 0x14. The emulated Pi 4 showed it (the "max" processor of the virt rig does not fault). Corrected in the
commit of batch 2: the system time is read and written with ordinary instructions (`inc/arm64.h`,
`ke/arm64/clock.c`, `ke/miscc.c`), and the option is for the kernel alone, not the HALs. Other accesses of this
kind, in paths the rigs do not reach, cannot be ruled out by reading; the Pi 4 model is the rig to run a kernel
on before it goes to a board.

With batch 2 also: the shared data page of a 32-bit program gives an access violation when it is executed,
whichever way its translation was filled (`ke/arm/trapc.c`, `tbarm.c`); `traptest xn` gave three different
results before, by the state of the translation.

Seen for batch 3: `scripts/build/lib.sh` reports no failure when `make-xplib.sh` ends on an error of the shell,
and once gave a library from its cache that lacked a source changed just before (ke, 2026-12-30 13:19).

### Kernel

| # | Finding | State |
|---|---|---|
| 1 | The TEB register is the program's to write and the kernel read it | fixed: reloaded from the PCR on every entry from user mode (`ke/arm/trap.asm`, `ke/arm64/trap.asm`); shown by `traptest teb` |
| 2 | ARM64 SLIST push: the link is not ordered before the head | fixed: a store barrier before the exchange (`rtl/arm64/slist.asm`). Cannot be shown in QEMU |
| 3 | ARM64: walk entries survive the freeing of a page-table page | fixed: an address in the page tables' own mapping flushes the whole address space (`ke/arm64/miscs.asm`). Cannot be shown in QEMU |
| 4 | Context restore reads its record from below the stack pointer | fixed on both ports (`rtl/arm64/capture.asm`, `rtl/arm/xxcaptur.asm`); `traptest probe` runs the path 200,000 times, which is a regression run and not a proof |
| 5 | Copy-on-write of a code page reaches no cache | fixed: the new page is swept by its own address (`mm/wrtfault.c`, `mm/pagfault.c`). Cannot be shown in QEMU |
| 6 | ARM64: time read whole and written in halves | fixed (`ke/arm64/clock.c`, and `KeSetSystemTime` in `ke/miscc.c`) |
| 7 | 32 bits: breakpoint word read without protection | fixed (`ke/arm/trapc.c`); `traptest bkpt` |
| 8 | 32 bits: a no-execute fault refilled without end | fixed (`ke/arm/tbarm.c`, `trap.asm`); `traptest xn` |
| 9 | Non-blocking queue: loads not ordered | fixed: a barrier after each (`ex/nbqueue.c`), and the kernel is built with `-volatile:ms` (`build/make-xplib.sh`), which orders every volatile access as the compilers XP was written for did (B5 of `../REVIEW-KERNEL-HAL.md`) |
| 10 | 32 bits: exclusive access continues across an exception | fixed: `clrex` on every return (`ke/arm/trap.asm`) |
| 11 | A user-mode callout copies a service frame that was made a full one | fixed: the new frame is marked a service frame (`ke/arm64/callout.asm`) |
| 12 | The TEB read at a win32k call has no recovery | fixed on both ports: a fault there completes the service with its status, as one of the argument copy does (`trap.asm`, `trapc.c`). Not run: it needs a paging error |
| 13 | Kernel values left in registers and contexts | fixed: volatile floating registers cleared at the exit of a service, saved at `NtContinue` and `NtRaiseException` on 32 bits, context records zeroed before they are filled. The thread's address stays readable by programs (the register the kernel keeps it in): accepted, XP gives the addresses of kernel objects to every user anyway (the handle list of `NtQuerySystemInformation`) |
| 14 | `RtlLargeIntegerDivide` divided signed | fixed (`rtl/arm/largeint.c`) |
| 15 | ARM64: `ExRaiseStatus` pageable | fixed (`ex/arm64/raisests.c`) |
| 16 | No invalid entry between two valid ones (break before make) | fixed for a program's page that changes (`ke/arm64/tbarm64.c`) and for the 32-bit tables (`ke/arm/tbarm.c`); system addresses on ARM64 are left as they were, since a fault may not be possible there |
| 17 | Cache geometry with FEAT_CCIDX | fixed (`ke/arm64/kearm64.c`); no supported processor has it, not run |

Found on the way: an ARM64 program can execute any page it can read (the port has no no-execute for user pages,
as XP SP1 has none on an x86). Not a finding of the review and not changed.

### HAL, loader, firmware

| # | Finding | State |
|---|---|---|
| F8 | 32-bit loader: Enter does nothing in the advanced options menu | fixed (`boot/lib/arm/armcons.c`), and the Enter of the keypad (`arcfw/arm/jxkbd.c`); run in QEMU |
| 1 | NVMe: transfers of 1 MB without asking the drive's limit | fixed: 128 KB a command (`arcfw/arm/nvme.c`); not run |
| 2 | NVMe: no barriers; a late completion taken for the next command's | fixed; not run |
| 3 | A second processor on GICv3 entered at EL2 | fixed (`hal/halarm64/halasm.asm`); no rig enters there |
| 4 | `/MAXMEM` on ARM64 takes the loader's memory | fixed (`boot/bldr/arm64/initarm64.c`); not run |
| 5 | Large runtime regions of the firmware use up the identity tables | fixed: blocks of 2 MB (`hal/halarm64/halfw.c`); the rig's firmware has small regions |
| 6 | Nothing invalidated after a device read on the Pi | fixed in both HALs: `IoFlushAdapterBuffers` flushes the buffer of a read. `CacheEnabled` common buffers are left as they are (`genet.c` asks for them and flushes itself) |
| 7 | The Pi 5 connector probe reads RAM | fixed (`arcfw/arm/fwp.h`, `arcfw/arm64/fwtrap.asm`); not run |
| 8 | An environment value longer than the boot menu's buffers | fixed (`arcfw/arm/jxboot.c`) |
| 9, 10 | SD card: no retry, block count not limited | fixed: three tries, then sector by sector; 16 MB a command (`arcfw/arm/sdcard.c`) |
| 11 | A chain of extended partitions that points at itself | fixed: 128 tables at most |
| 12 | Sections of config.txt for another board apply everywhere | fixed: `[piN]`, `[cmN]`, `[all]`, `[none]` are honoured for every key (`arcfw/arm/config.c`); run on raspi3b and raspi4b |
| 13 | The wireless password is readable in `HKLM\HARDWARE` | accepted (user, 2026-12-30): config.txt holds it on a FAT volume every user can read. A change to bcmwlan that restricted the key was taken out again |
| 14 | The firmware's memory table is not bounded | fixed: 48 entries and a check |
| 15, 25 | Waits without limit: mailbox, serial port | fixed in the firmware (`mailbox.c`, `jxserial.c`), both HALs (`halacpi.c`, `halarm/jxdisp.c`, `jxport.c`) and the setting of the debugger port's rate (`boot/kdcom/armkdcom.c`) |
| 16 | `AllocateMaxAddress` with the highest address | fixed (`arcfw/arm64/fwefi.c`) |
| 17 | A PCI pin without a route may be given a processor's own interrupt | fixed (`hal/halarm64/halpnp.c`) |
| 18 | AML routing: inner length not checked | fixed (`hal/halarm64/halpci.c`) |
| 19 | BARs sized with memory decoding on | fixed: decoding off while the size is read |
| 20 | Per-core registers by processor number | fixed on ARM64: by the core's own number (`halbcm.c`). 32 bits: processors after one that is not ready are not started, so the numbers have no hole (`hal/halarm/initsys.c`) |
| 21 | GIC redistributors | fixed: a processor without one stops with a message. **Open:** only the first range is used; software interrupts cannot reach a processor whose lowest affinity is 16 or more |
| 22 | An MDL of length zero in a scatter list | fixed (`hal/halarm64/armdma.c`) |
| 24 | The FADT flag that says there is PSCI is not read | fixed: no calls without it |
| 26 | `HalSetTimeIncrement` ignored on ARM64 | fixed: one to ten milliseconds; `traptest clock` |
| 27 | A processor that leaves the firmware after the wait | fixed: the request is taken back (`halrpi.c`); a small window stays |
| 28 | The fan's check of the RP1; a halt resets | fixed (`halfan.c`, `halmisc.c`); the check is not run, and the rig's RP1 model may read as absent |
| 30 | A frame buffer size over 60 MB gets no boot screen | fixed: the size of the mode is mapped (`bootvid/armvid.c`, `haldisp.c`) |
| 31 | An environment value that does not fit loses the old one | fixed in the firmware and the 32-bit HAL |
| 23, 29 | `IoMapTransfer`: a shortened length without scatter/gather; a page above 1 GB on the 32-bit internal bus | **fixed on the branch `sp3-work-plus-review-deferred`** (2026-12-31): map registers in both HALs (`armmap.c`): a pool of pages every bus master reaches, a register for each page a device does not reach and for all of a transfer in pieces of a device without scatter/gather, a queue when the pool has none. Adapters that reach all memory are as before. bcmemmc keeps its own buffer for the Pi 4's controller and says so to the 32-bit HAL. Test: load option `DMABOUNCE`, driver `pixpdma` |

## Batch 2: the drivers

35 findings (1 high, 8 medium, 26 low). Built for both ports with no failure. Run in QEMU with the new drivers
and firmware in the installed disks: both ports to the desktop on their usual rigs (raspi3b; virt), files
copied to and from each over the network and compared, and both on the emulated Pi 4 (the xHCI's keyboard,
the card on the EMMC2). **Not run:** anything on a board; the 3D core (no rig has one); a camera; a second
device with the same serial number; a failing card; NVMe on a Pi 5.

Two facts of the report correct batch 1: the SCSI port driver asks `IoMapTransfer` for the addresses of the SD
card's transfers only in QEMU and with the `SDDMA` option, not on a Pi 4 in its default mode; and on 64 bits
the "uncached extension" of a SCSI miniport that takes 64-bit addresses is cached memory.

| # | Finding | State |
|---|---|---|
| 1 | 3D: a buffer's pages freed while another process has them mapped (high) | fixed: the process of a view is referenced; a buffer freed from another process while that one lives is taken from the core and kept until the process has ended (`bcmv3d.c`). Not run |
| 2 | Pi 5: devices on the second RP1 USB controller get no device object | **fixed on the branch `sp3-work-plus-review-deferred`** (2026-12-31): the functions of the second controller are numbered behind those of the first, and each routine the bus driver calls takes the controller from the number |
| 3 | Control transfers cut at 1024 bytes | fixed in part: the transfer buffer and the child's copy of the configuration are a page (4096). A longer descriptor is still cut |
| 4 | HID indicator field taken from the device unchecked | fixed (`usbhost.c`, the firmware's too) |
| 5 | The same serial number twice: 0xCA | fixed: the later device is taken by its port (`usbbus.c`). Not run |
| 6 | A failed camera request sent again inside its own completion | fixed: not from inside the send (`pixpuvc.c`). Not run |
| 7 | NVMe: the flush after a read and buffers that share cache lines | fixed in part: the alignment asked for is 64 bytes. **Open:** a buffer that still comes unaligned goes through no buffer of the driver |
| 8 | NVMe: the zeroed queues never flushed | fixed (`pixpnvme.c`) |
| 9 | SDHCI: no stop command after a data error | fixed (`bcmemmc.c`). Not run with a failing card |
| 10 | Bulk packet count overflows with a full-speed device on the root port | fixed (`usbbus.c`) |
| 11 | A failed SD command waits its whole time-out | fixed (`HostWait`) |
| 12 | ARM64: crash dump page file sized from a wrong structure | fixed (`crashdmp.c`) |
| 14 | Older sound driver: user buffer not probed | fixed (`synth.c`) |
| 15 | The input DPC reads the callback twice | fixed (`bcmusb.c`) |
| 19 | Ethernet: timer not cancelled at halt, thread creation not checked | fixed (`bcmeth.c`) |
| 20 | Wireless: a length from the chip | fixed for the scan log (`chip.c`). **Open:** the Pi 5 block is used without a look at the mapped length |
| 21 | 3D: no limit, the self test, long jobs | fixed: a limit for all buffers together, the self test refused while buffers exist and its changes undone. **Open:** a job can hold the device for up to 30 s; one page table for all programs (as on Linux) |
| 24 | SD: a block number that wraps | fixed. **Open:** the card's re-initialisation at the level of the device |
| 26 | USB: a residual of the controller used unchecked | fixed (`xhci.c`). **Open:** what a failed start leaves allocated |
| 28 | Log file handles that are not kernel handles | fixed. **Open:** `HdmiStart` waits up to 200 ms at dispatch level when the display is gone |
| 35 | The Remote NDIS INF names no source; a stale comment | fixed (`pixprndis.inf`, `virtnone.inf`); not run |
| 13 | The sound settings thread rebuilds the output unguarded | **open** |
| 16 | A device replaced in the same slot within one scan keeps the old device object | **open** |
| 17 | xHCI: interrupt IN transfers limited to 64 bytes | **open** |
| 18 | ARM64: the VideoCore alias added in some places and not in others | **open**; no failure on a supported board |
| 22 | Shared folders: removing a folder that is not empty reports success | **open** |
| 23 | The camera INF names one device | **open** |
| 25 | USB bus: races at removal and at the stop of an isochronous pipe | **open** |
| 27 | Display: state after a remap that failed | **open** |
| 29, 30, 31 | AHCI, NVMe, e1000e: smaller things in the drivers of virtual machines | **open** |
| 32 | HD Audio: the timer's DPC and freed objects | **open**: the kernel of XP SP1 has no `KeFlushQueuedDpcs` |
| 33, 34 | Camera and shared folders: smaller things | **open** |

## Batch 3: the build system, the scripts, the tools

33 findings (5 high, 12 medium, 16 low), and the three things seen on 2026-12-30 traced to their causes. Fixed in
two passes. After the first the kernel, the loaders and the HALs of both ARM mirrors were built anew without the
cache through the corrected wrappers (which found one thing that had been hidden: the resources of the kernel's
`init` library never compiled; the image takes them from `make-xpkernel.sh`, so it is a note), and both ports
were run in QEMU. After the second the changed scripts were run for real on both mirrors: a library and a
driver through `lib.sh` (lock, quote check, sync, patches applied with their status, the stamp), a cached run,
a machine source of the kernel changed (built again, and its error returned), the kernels linked, the header
pass by its new signature. **Not run:** a full `pixp.sh all`, a card (`make-card.sh` and `manifest.py verify`
with their changes), the x86 mirror, the Mesa and IME scripts, the key-stripping tool, the pre-commit hook.

| # | Finding | State |
|---|---|---|
| 1 | The cache key leaves out sources in sibling directories | fixed: a component in a variant directory (`up`, `mp`, `daytona`, ...) is keyed on its whole parent (`build/make-xplib.sh`); cached lines say "(cached)". The other components of that kind get a new key and are built again by the next full build |
| 2 | `lib.sh` drops the status of the build | fixed: status kept and returned, "FAILED" in the result line, arguments checked |
| 3 | The kernels stage links stale libraries | fixed: `kernel.sh` stops before the link; its list has the two I/O libraries |
| 4 | An apostrophe in a quoted container script | fixed in part: `tools/quotecheck.pl` finds one, and `pixp.sh` and `lib.sh` run it (`pixp.sh` also `bash -n`) before anything is built. **Open:** the 41 blocks are still inside their scripts |
| 5 | A first build cannot follow the README | fixed in part: `build/FIRST-BUILD.md` has the inputs and the order, from the scripts, and the README and `pixp.sh` point to it. It was not run from an empty directory, and there is no `bootstrap` stage |
| 6 | Options and makefiles are not in the key | fixed in part: `-volatile:ms` is in the key of the kernel's components. **Open:** the rest |
| 7 | `.unresolved`, `.map`, `.pdb` shared by images of one base name | **open**: the new names would have to be given to every image of three trees and to five readers at once |
| 8 | Two sources for where a platform's tree is | fixed: the platform files and `manifest.py` take `PIXP_BUILD` of the environment or of `local.conf` |
| 9 | The sync never removes | fixed: what the sync before put there and the repository no longer has is removed (`scripts/common.sh`) |
| 10 | Failures of the patch tools are hidden | fixed: `nd.sh sync` has a status and `pixp_sync` says and stops; a script that cannot be applied ends the build (`build/msvc.sh`, `PIXP_NTDIFF_MISSING_OK=1` to go on). **Open:** `ntdiff.pl apply` decides by file times |
| 11 | The header pass is skipped by file times | fixed: by a list of the inputs' names, sizes and times, kept in the stamp (`build/xpgen.sh`). **Open:** the same test by time in seven other scripts |
| 12 | The card is verified by names | fixed in part: every copy onto the card is looked at and a failed one means no image (`make-card.sh`); `verify` fails on code, INFs and catalogs with no bytes, and an unreadable card is an error (`manifest.py`). Sizes are not compared with the tree |
| 13 | Exit 0 after a failed link | fixed: no image, or an image that did not get its version, ends `make-xplib.sh` with 1; Mesa and the IME likewise |
| 14 | One lock, many ways in | fixed: `lib.sh` and `make-card.sh` take the lock of `pixp.sh`. The sync still copies the repository as it is at that second, which the head of `lib.sh` now says |
| 15 | The owner's machine in the card | fixed in part: one line counts what is not on a card; two defaults on a named disk are gone (`xp-check.sh`, `depcheck.sh`). **Open:** the card does not fail for what is missing, the ARM64 card reads the 32-bit tree, the image's name in 63 places |
| 16 | What the audit misses | fixed in part: a copyright mark with no tree file fails it; the five applied files without an ignore entry have one; `scripts/hooks/pre-commit` checks staged files (to be switched on with `git config core.hooksPath scripts/hooks`). **Open:** renamed and UTF-16 files |
| 17 | A Terminal Services module that could not be signed goes on the card | fixed: no card |
| 19, 20 | An image without its version is "wrote"; a failed preprocessor gives a short export list | fixed (`make-xplib.sh`, `make-xpkernel.sh`) |
| 24 | The key-stripping tool says "no product key" for a line it cannot read | fixed: it stops and says the image was not changed |
| 28 | The emulator's pid file and a restart | fixed: only a process that is an emulator is stopped |
| 29 | Paths and a program name of one machine | fixed for the two named |
| 33, 34 | Heads of scripts; the trap test passes over unexpected exceptions | fixed for `lib.sh`, `kernel.sh` and `traptest.c` |
| 18, 21-23, 26, 27, 30-32 | Smaller ones | **open** |

## Batch 4: the user-mode base

14 findings (1 high, 3 medium, 10 low). Built for both ports; the rebuilt ntdll and the other changed files
put into the installed disks and run in QEMU (raspi3b; virt). Two new tests: `tools/tests/tlstest.c` (with
`tlsdll.c`) dies on the systems as they were, on both ports, and says "ok" with the new ntdll; `traptest div`
says "ok" before and after (the compiler tests the divisor itself, so finding 2 had no effect on compiled
code). **Not run:** the x86 side of WOW64 (its ntdll is not rebuilt yet), text setup, an x86 program that starts
a native one, a printer's additional drivers.

**Not read by this batch**, so nothing is known of them: the exFAT driver (`ported/base/fs`, 5,200 lines, a kernel
driver batch 2 did not cover either), `pixpsetup.c` as code (3,440 lines; searched for keys, logs, deletions and
partitions only), the Box86 adapter (`arm32/cpu`), `pidgen/lib/shortsig`, the `fusion` patches, and the C++
frame handler beyond a skim. They go to batch 5.

| # | Finding | State |
|---|---|---|
| 1 | Thread storage of a DLL that is unloaded stays in the loader's list (high) | fixed: the entry has a copy of the first values on the heap, is marked free at unload and taken over by the next such DLL (`ntdll/ldrinit.c`, `ldrapi.c`); `tlstest` |
| 2 | An integer division by zero raises nothing in the 32-bit helpers | fixed in the helpers (`crts/crtw32/helper/arm`); the compiler tests the divisor itself, `traptest div` |
| 3 | A native program started by an x86 program has a misaligned stack (32 bits) | fixed (`arm32/dll/thunk.c`); not run |
| 4 | The registers of another x86 thread are stale or refused | **open**: `GAPS.md` |
| 5 | The added thread storage reads and writes other threads' TEBs unguarded | fixed: inside a `try`, and a thread's pointer is cleared when its vector is freed |
| 6 | Five `case` labels for ARM without `break` in setupapi | fixed |
| 7 | The stack pointer a 32-bit creator gives a new thread is dropped (ARM64) | fixed (`wow64/arm64/misc.c`); not run |
| 10 | `BOOT.INI` composed with no bound on one entry | fixed (`spboot.c`); not run |
| 11 | A fault address above 4 GB cut to 32 bits | fixed (`wow64/box64/glue.c`); not run |
| 12 | The user-mode context restore has no code after its system call (32 bits) | fixed: the status is raised |
| 13 | Removing the x86 files follows a junction | fixed (`a32setup.c`); not run |
| 8 | The x86 layer's 256 KB stack has no guard page (32 bits) | **open** |
| 9 | FIXBOOT of the Recovery Console writes to disk 0 | **open** |
| 14 | Thunks of the 32-bit x86 layer read the program's pointers with no protection | **open** |

## Batch 5: the rest of user mode

Two readers, 36 findings (2 high, 9 medium, 25 low). Built for both ports. Run in QEMU with the changed files in
the installed disks: both to the desktop; `ddtest d3d8hal` on both (32 bits: no call failed; ARM64: the same two
pixel checks wrong with the Direct3D DLL of before and after, so not of this change; 93 frames in 6 seconds
after against 106 before in the emulator's software OpenGL, which is the price of giving the context up at
every entry and has not been measured on a board); the disk tool starts and shows its disks. **Not run:** the
disk tool's refusals (they need a disk that changes under it), an installation (the restriction of the test
roots is made by setup), an exFAT volume, a zip of more than 65,535 files, a COM+ subscription.

**Not read**, so nothing is known of them: the COM+ DLLs the port wrote from the CD's binaries
(`ported/com/complus`, 40,774 lines) and GDI+'s printer drivers and Uniscribe (about 19,600 lines) were
sampled; of the Installer `msi3*.cpp` and `execute.cpp`, six cipher files of `rsa32`, half of `pixpftp.c` and
`shadow.c`, and most of `hivesft.inx`.

### 5a: windows, COM, multimedia, shell, the SDK tools

| # | Finding | State |
|---|---|---|
| 1 | Disk Management writes by the scan of the last Refresh (high) | fixed: before anything is written the disk is read again and compared with what the window shows (size, kind of table, every entry); on a difference nothing is written and the window is brought up to date; a disk that comes or goes refreshes it (`pixpdisk.c`). Not run |
| 2 | New Partition on a disk without a table writes an MBR with no question | fixed: the question of the Initialize button |
| 3 | A backup reads mounted volumes with no flush or warning | fixed: the volumes are flushed and the user is told and asked. No lock: a volume in use cannot be locked |
| 4 | The Direct3D device's OpenGL context stays with the first thread | fixed: given up at the end of every entry, and an entry waits up to a fifth of a second for it (`pixpd3d`) |
| 5 | Mesa's standard streams computed with a 32-byte `FILE` on ARM64 | fixed (`xpcrt.c`); Mesa itself is not rebuilt yet |
| 6 | No check for more than 65,535 entries in a compressed folder | fixed: an error (`zip.cpp`) |
| 7 | COM+ Events builds its keys with unbounded `wcscat` | fixed: each part up to the length of a GUID (`espartitionutil.cpp`) |
| 8 | Delete takes the drive letter away before the table is written; a restore locks at most 8 volumes | fixed: the disk is compared first; more than 8 volumes are refused. **Open:** a layout that cannot be read is shown as "No partition table" |
| 13 | The table of 64 shader programs starts again and never deletes | fixed |
| 16 | `Plane26` in the registry writes past the table of 16 fallback fonts | fixed |
| 10 | NDR on 32-bit ARM: calls that do not come through the stubless proxy methods have their arguments where x86 has them | fixed for `NdrClientCall2` called by itself (the `[call_as]` proxies of MIDL, client stubs, the proxies of widl): the arguments are placed as for the stubless methods (`ndr20/cltcall.cxx`). It showed as `IStream::Seek` through a proxy failing with `RPC_X_NULL_REF_POINTER`, on any stream of another process. **Open:** a float or double by value in such a call, the asynchronous calls, the interceptors of `txf/callframe` |
| 9 | MFC Automation argument passing on ARM | **open** (plausible; needs a test program) |
| 11 | An ARM64 compile without `-D_ARM64_` is given `_AMD64_` by `windows.h` | **open**: changed and taken back, since third-party parts built without the define may count on it; to be tried with a full build |
| 12, 14, 15, 17-20 | Smaller ones | **open** (14, `CheckFullscreen`, is as SP3 has it) |

### 5b: networking, security, admin, and what batch 4 left

| # | Finding | State |
|---|---|---|
| 1 | The two test roots, whose keys are public, are roots for every purpose (high) | fixed for new installations: setup gives both the usages of their signers (code signing, driver and system component verification) and no other (`syssetup/cmdline.c`). **Open:** a system installed before keeps them unrestricted until it is installed again or the property is set by hand; not run |
| 2 | exFAT takes the volume lock after the file's | fixed: the file alone in the query path (`info.c`) |
| 3 | C++: frames below a catch are unwound a second time when the catch throws | fixed on both ports: a catch block is called through a frame that is the context of the function that caught, so a search or an unwind from the catch block goes to that function at once; a `throw;` raises the exception of the catch block anew from the frame that called the block, with its code and parameters (`frame.cpp`, `handlers.asm` of both, `_CallOnContext`). `ehtest` has the cases: 31 of 31 on both ports, 6 and 9 of them wrong before |
| 4 | exFAT: a walk of the volume can meet a freed entry after a move | fixed: a file moved to another directory goes to the end of the list |
| 6 | exFAT: the lock of a removal does not refuse an open | fixed |
| 7 | exFAT: the clean mark is written before the device is flushed | fixed. **Open:** a TexFAT volume on its second FAT |
| 14 | The port's ftp and nslookup: a name with a drive from the server, an unchecked length of an answer | fixed, and the two copies of the user's own arguments that had no bound (tftp's file name, nslookup's address) |
| 5 | exFAT: a truncation frees clusters before the entry stops naming them | **fixed on the branch `sp3-work-plus-review-deferred`** (2026-12-31): the entry is written with the new size first (`ExfSetFileSize`); a write of the entry that fails leaves the file as it was |
| 8 | `uncaught_exception()` always false | fixed: counted around the unwinds of the ARM ports |
| 9 | Leaving a catch inside a catch for the function at once | not a fault with this compiler: the inner block returns into the outer one (`ehtest`: both objects destroyed, two thousand times over) |
| - | Found with the test: on ARM64 a `try` block inside a catch block caught nothing, and the program ended (the handler took the order of try blocks in the map for that of the x86 compiler) | fixed: each try block is asked whether it belongs to the frame (`_TryBlockOfFrame`) |
| 10, 11 | Driver signing policy "Ignore"; the time service may set the clock by any amount | as intended: the port's drivers are signed with public keys and installed without a question, and a board has no clock of its own |
| 12 | A thread that existed before the feature controls were first asked has all of them off | as SP3 has it (compared on 2026-12-30) |
| 13, 15, 16 | RSA private key operations slow and not constant in time; the Box86 adapter; pixpsetup | **open** |

### 5d: what batch 5 only sampled (GDI+ printing and text, the Installer, the ciphers, setup files)

[`batch5d-gdiplus-rest.md`](batch5d-gdiplus-rest.md): 27 findings (1 high, 5 medium, 21 low). Built for both
ports. Run in QEMU: both to the desktop with the changed files; an archive opens in Explorer on both; on ARM64
an item with a name of 250 characters copied out of an archive gives "The filename or extension is too long"
where it wrote past a buffer before; `route print`. **Not run:** the fonts and palettes of findings 4 to 6 and
13 (they need crafted files), printing, the Installer's source list calls.

| # | Finding | State |
|---|---|---|
| 1 | Compressed folders: a long name in an archive written past a stack buffer when the item is copied out (high) | fixed: the length is checked before the path is made (`zipfldr.cpp`). Run on ARM64 |
| 2 | The Installer writes a user's own source list keys with the rights of the service | fixed: no elevation for a product the user installed for themself. Not run |
| 3 | 16-bit pixels locked as 565 and described to GDI as 555 | fixed: 555, as SP1's binary asks |
| 4, 5 | OpenType clusters that are not runs of neighbours write past the shaping buffers | fixed: every count is held against the arrays; such a run is not drawn |
| 6, 22 | Offsets of a font's GSUB table followed unchecked; `mort` read before its size | fixed: each offset against the size of the table |
| 7 | The AES tables published without a barrier | fixed |
| 10, 12 | An over-long registry name ends an enumeration (Installer, `route`) | fixed: passed over |
| 11 | `MsiSourceListSetInfo`: last used source without a kind; text of any length | fixed: refused |
| 13, 14, 15, 16 | A palette of more than 256 entries; a brush handle deleted twice; a mask strip of no width; more than 16 monitors | fixed |
| 23 | A lone surrogate indexes in front of the fallback table | fixed |
| 26 | Compressed folders: a list freed uninitialised; a cut temporary path taken for good | fixed. **Open:** the quadratic listing of a large directory |
| 27 | `pixpvmt`: a copy from the host that stops half way returns success | fixed |
| 8, 9 | The ciphers' speed; key material left on the stack | **open** |
| 17-21 | Printing: state not restored on error returns, leaks, two overflows not shown to be reachable | **open** |
| 24, 25 | `JSTF` offsets unchecked (reads); the Thai breaker's seven words in six places (a wrong break, as SP1) | **open** |

Found on the way: 238 components printed an "unbound variable" line from the build script (a helper asked with
no argument), which `scripts/build/lib.sh` has counted as a failure since batch 3; the helper now answers as it
did, without the line. `cscript` ends without a word when `CreateObject("Shell.Application")` fails (`GAPS.md`).

### 5c: COM+ (`ported/com/complus`), written anew from the CD's binaries

[`batch5c-complus.md`](batch5c-complus.md): 46 findings (6 high, 22 medium, 18 low), from all 162 files. The six
high ones are XP's own: its EventSystem service takes what a caller sends as checked, because the part of
`es.dll` that runs in the caller's process checks it, and a caller need not go through that part. The port's
service now checks for itself. **This departs from XP's binary**; every departure is marked "the port's" in the
source. Built for both ports. Run in QEMU on both: `tools/tests/estest.cpp` (a subscription stored, found,
changed and removed; a subscriber of 300 characters refused, and the subscription it was refused for still
there; a filter of 30 factors and one of 3,000 parentheses fail, and the service answers afterwards), 13 of
13; WordPad and Paint (MFC) start. **Not run:** a caller that talks to the service past `es.dll` (the attacks
themselves), a limited user, a parallel firing, a logon with per-user subscriptions; nothing of `clbcatq` and
`colbact`, which no card reaches yet.

Later the same day the test got a transient subscription (one whose subscriber is an object of the storing
program): 18 of 18 on both ports. On 32 bits it failed at first, with the es.dll of before the review as with
this one: the subscription was stored and not found. The cause was not in COM+: the subscriber comes back to
the program in a stream of the service, and `IStream::Seek` through a proxy failed on 32-bit ARM (finding 10 of
5a, fixed with this). With the es.dll of before, the whole test does not end on 32 bits: it stops in one of
the faults above.

| # | Finding | State |
|---|---|---|
| 1 | Any user has the service register any DLL for any CLSID (high) | fixed: only an administrator stores a new event class or has one registered with COM |
| 2 | Any user stores a subscription for the machine, with any owner (high) | fixed: the service applies the rules of the in-process part (not per user, or another owner: an administrator) |
| 3 | The service calls the caller's own object as LocalSystem (high, plausible) | fixed: the store routines call the service's own event system, not the object the caller passed, and a transient subscriber is asked at identify level |
| 4 | A store that is refused deletes the subscription (high) | fixed |
| 5 | One key name stops every query of the event system (high) | fixed: keys are held to the form of identifiers, and a scan passes over a key it cannot read |
| 6 | Strings of the store overrun stack buffers of whoever fires an event (high) | fixed: lengths checked where stored and where used |
| 7, 8 | Types and lengths of values, and enumerations, from the wire are not checked | fixed: one validation of the fields in both store routines; every table index bounded; the property bags checked for type, count and length (`row.cpp`) |
| 9 | The address list is allocated with x86 sizes on ARM64 | fixed |
| 12 | A short filter exhausts the memory or the stack of the service | fixed: 4 MB for a parse, 100 parentheses |
| 13 | Any user switches another user's subscriptions on and off | fixed: an administrator or the system; a logoff of a user that never logged on leaves no count behind |
| 16 | A malformed change notification | fixed: the key is checked at both entries and in the split, and the event and the arguments are released on every exit |
| 19 | Stored strings over 130 characters read back without a terminator | fixed |
| 20 | Six sources compiled without unwinding leave locks held after a caught exception | fixed for the eight locks (released in a `__finally`). **Open:** the three leaked strings; the files are still compiled without unwinding |
| 22 | Messages used as format strings | fixed |
| 23 | `comsvcs.dll`'s exports have the ordinals 1 to 8 | fixed: the CD's ordinals. **Open:** the sixteen exports that are missing (`GAPS.md`) |
| 24, 25 | A row's slots and the cache growth of the catalog tables (latent) | fixed |
| 31 | A string at some addresses taken for a resource number on ARM64 | fixed, and the same test in MFC (`mfc42/src/strcore.cpp`, `dlgcore.cpp`, `dlgprop.cpp`): one string in 65,536 above 4 GB came out empty there too |
| 10, 11 | Parallel firing uses a freed firing after a timeout; one enumerator for all firings of a method | fixed: an item holds its firing, and the firing the event class object; each firing walks an enumerator of its own. Built; not run with a parallel event class |
| 18 | A service thread that fails to start blocks all notifications | fixed: the wait ends with the thread too |
| 14 | One missing row stops the activation at logon and keeps the user's hive loaded | fixed: each subscription by itself, a row the machine's store lacks made from the user's at logon, the objects released whatever happened. Not run (it needs a logon with per-user subscriptions) |
| 15 | The first caller after a start chooses the registry key of the store | fixed: one store; another name is refused |
| 17 | One hung client blocks every store and removal of a subscription | fixed: a sink has ten seconds to answer, then its call is cancelled; after three in a row it is unadvised. Not run with a hung client |
| 21 | A row's lock held over calls to the client blocks the whole table | fixed for the calls (they go to the service's own object, see 3). **Open:** the user's hive is still loaded with the row locked |
| 26-28 | The load balancer's watcher and the partition cache (latent) | **open** |
| 29-46 but 31 | Low | **open** |

## Batch 6: the port's part of third_party, the kit, the programs, the documents

[`batch6-thirdparty-sdk-docs.md`](batch6-thirdparty-sdk-docs.md): 36 findings (none high, 15 medium, 21 low).
The kit was built for both ports and its C test run on both in QEMU (0 failed, with new cases for the formats
and the two math functions). The recipe runner's new form was tried in a script of its own. **Not run:** a
recipe with a broken hash, the old card scripts, the PowerShell side of the kit (no PowerShell here), anything
on a Pi 4, an x86 program through the changed division.

| # | Finding | State |
|---|---|---|
| 3 | A failed hash check or checkout in a program's recipe is ignored | fixed: each step runs in a shell whose status is tested (`build/apps-source.sh`) |
| 6, 7 | The kit's `sscanf("%hhx")` writes two bytes; `%zu`, `%td`, `%Id` are 32 bits on ARM64 | fixed (`sdk/crt/stdio.inl`), with tests |
| 8 | Refreshing the kit's definition files deletes them and stops half way | fixed: made beside the old set, which is replaced only on success. **Open (18):** the set itself is still that of 12-23 |
| 9 | `xpcc.sh` with a path outside the current directory writes nothing and says it did | fixed: refused, as is a name with a space |
| 12 | Three card scripts of the NT 4.0 port copy the `config.txt` template unprocessed | fixed: they take the 32-bit lines. Not run; `make-card.sh` is the card script |
| 13 | Release recipes take the newest release; a missing hash passes in silence | fixed in part: said when a file has no hash. **Open:** tags and hashes pinned in the recipes |
| 21 | `cbrt(64)` is not 4, `log2` of some powers of two not whole | fixed, with a test |
| 25 | Box86: `idiv` raises an error for the smallest quotient | fixed in the overlay file; not run |
| 26, 28, 30, 31, 35, 36 | Statements in `GPL-COMPONENTS.txt`, `GAPS.md`, `ARM32.md`, `ARM64.md`, `ARCH-CASES.md`, `sdk/README.md`, `README.md` that were no longer true | corrected in part: the ones named in the findings' first lines. **Open:** the history in `ARM64.md`, the vendored trees in `sources.lock` |
| 1, 2 | The Wine patches do not reproduce the vendored tree; four modules (`hlink`, `qcap`, `qdvd`, `msscript.ocx`) are built from outside the repository, without the loader-lock fix of 12-30 | fixed: the four and their two libraries are in `third_party/wine`; the changes that were in no patch are seven new patches, the two that did not apply are what of them does, and `patches/series` orders all 37; `tools/wine-check.sh` compares a tree of Wine 11.0 with the patches against the repository (950 files, equal); a patch that does not apply ends a build. All modules built again on both ports; scripts through `jscript`, `msxml3`, `scrrun` and the Script Control run on both |
| 4, 5 | GPL programs on the cards that `GPL-COMPONENTS.txt` does not name (NTLDD, NTLDDGUI, the VNC client); the source named for the ARM64 GPL games is not what they were built from | 4 fixed by a decision made without the user (2026-12-31, to be confirmed): the three stay and are listed with repository and commit, as the other GPL programs of the cards are. **Open:** 5, the forks and commits of the ARM64 games |
| 10, 16, 17 | Pi 4 OpenGL: a 16-bit window drawn as 32-bit; an uncovered window; unlocked tables | **open**: needs a Pi 4 |
| 11 | libxslt 1.1.43 and libxml2 2.12.10 behind `msxml3.dll` lack public security fixes | fixed in part: CVE-2025-6021 (`xmlBuildQName`) and CVE-2025-7424 (`document('')`, libxslt 1.1.44's change carried over by hand) as patches of the series; a stylesheet that reads itself runs on both ports. CVE-2025-11731 is in libexslt, which Wine does not have. **Open:** CVE-2025-7425, whose mitigation is written for a libxml2 newer than Wine's |
| 14, 15, 19 | The kit's PowerShell scripts under PowerShell 5.1 | **open**: needs a Windows machine |
| 24 | A text stream freed on a read error while the script holds it (Wine's) | fixed, in `scrrun-textstream-pipes-drives.patch` |
| 20, 22, 23 | The kit's 64-bit file positions on text streams; a format retried to 32 MB; smaller holes | **open** |
| 27, 29, 32, 33, 34 | Other stale documents (`apps/README.md`, `MISSING-COMPONENTS.md`, `docs/APPS64.md`, old plans, names of files that are gone) | **open** |

## Found and fixed outside the reports

Things the fixing itself turned up, which no report has:

| What | State |
|---|---|
| A DLL was not linked again when only a library named in an included file had changed (197 components name their libraries so; `msvcrt.dll` after its exception library) | fixed: `tools/srclibs.pl` reads the included files for the cache of `make-xplib.sh` |
| The ARM64 static run-time (`libcmt.lib`, `libc.lib`: 36 components) was in no build list | fixed: in `build/xp-components.lst`, left out on 32 bits. **Open:** the 32-bit static run-time is the NT 4.0 build's and has the C++ handler of before |
| On ARM64 a `try` block inside a catch block caught nothing and the program ended | fixed with finding 3 of 5b; `sdktools/ehtest` has 31 cases, all right on both ports |
| 238 components printed an "unbound variable" line that `scripts/build/lib.sh` counts as a failure | fixed (`inview` of `make-xplib.sh`) |
| No module of Wine built in the ARM64 mirror after batch 3 made a missing base of an edit script an error: the container of `make-winelib.sh` did not have the base trees | fixed |
| `ftp.exe` of ARM64 had not been built since 12-10: a stale owner record refused it, and the old wrapper hid the refusal | built; the wrapper reports it since batch 3 |
| The same 16-bit test of a pointer as COM+'s `CString` (5c, 31) in MFC: one string in 65,536 above 4 GB came out empty on ARM64 | fixed (`mfc42/src/strcore.cpp`, `dlgcore.cpp`, `dlgprop.cpp`) |
| `cscript` ends without a word when a script fails | fixed: Wine's hosts had a stub for the error callback; `cscript` writes "file(line, char) source: description" to the error stream, `wscript` shows a box (`wscript-script-error.patch`). **Open:** `CreateObject("Shell.Application")` itself fails (`GAPS.md`) |
| `mmc` with a console file that is not there gives another message on each port | **open** (`GAPS.md`) |
| A transient subscription of COM+ Events was stored and not found on 32 bits | fixed: it was `IStream::Seek` through a proxy (5a, 10) |
