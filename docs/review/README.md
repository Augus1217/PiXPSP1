# Review of the whole tree, 2026-12-30

The tree is read in six batches, each by readers that change nothing, and the findings are then checked against
the code, fixed, built and run. A batch's reports are here as they were written; this page says what became of
each finding. Line numbers in the reports are those of the day they were written.

| Batch | What | Reports | State |
|---|---|---|---|
| 1 | kernel, HAL, loader, firmware | [`batch1-kernel.md`](batch1-kernel.md), [`batch1-hal-boot.md`](batch1-hal-boot.md) | fixed in part, see below |
| 2 | drivers | `~/pixp-build/logs/review/batch2-drivers.md` until its fixes are in | read: 35 findings, fixes begun |
| 3 | build system, scripts, tools | | not begun |
| 4 | user mode base: ntdll, kernel32, WOW64, C run-time, setup | | not begun |
| 5 | the rest of user mode | | not begun |
| 6 | the port's part of third_party, sdk, apps, docs | | not begun |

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

A third pass the same day: the whole kernel and both HALs built anew with `-volatile:ms`, the last serial waits
bounded; both ports run again (desktop, four processors, `traptest`).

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
| 9 | Non-blocking queue: loads not ordered | fixed: a barrier after each (`ex/nbqueue.c`), and the kernel and both HALs are built with `-volatile:ms` (`build/make-xplib.sh`), which orders every volatile access as the compilers XP was written for did (B5 of `../REVIEW-KERNEL-HAL.md`) |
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
| 23, 29 | `IoMapTransfer`: a shortened length without scatter/gather; a page above 1 GB on the 32-bit internal bus | **open**, to be done with batch 2: map registers with buffers below the limit, the entry "bounce buffers" of `GAPS.md`. (Batch 2 found that on a board the SCSI port driver asks for these addresses only with the `SDDMA` option; in QEMU always) |
