# Review of the whole tree, 2026-12-30

The tree is read in six batches, each by readers that change nothing, and the findings are then checked against
the code, fixed, built and run. A batch's reports are here as they were written; this page says what became of
each finding. Line numbers in the reports are those of the day they were written.

| Batch | What | Reports | State |
|---|---|---|---|
| 1 | kernel, HAL, loader, firmware | [`batch1-kernel.md`](batch1-kernel.md), [`batch1-hal-boot.md`](batch1-hal-boot.md) | fixed in part, see below |
| 2 | drivers | | not begun |
| 3 | build system, scripts, tools | | not begun |
| 4 | user mode base: ntdll, kernel32, WOW64, C run-time, setup | | not begun |
| 5 | the rest of user mode | | not begun |
| 6 | the port's part of third_party, sdk, apps, docs | | not begun |

Part B of each report is about what a further processor (RISC-V 64 first; MIPS, Alpha, PowerPC perhaps) would
meet. Nothing of it is done yet; it is the list to work from when that port begins.

## Batch 1

Built for both ports with no failure. Run in QEMU on the installed disks of 2026-12-30 with the new kernel, HAL
and loader put in: both reach the desktop, and `tools/tests/traptest.c` passes (32 bits: `teb`, `bkpt`, `xn`,
`probe`; ARM64: `teb`, `bkpt`, `probe`). On the kernel of before, `traptest teb` says the kernel wrote where
the program's register pointed (ARM64; the others were not run on the old kernels, since two of them stop or hold
the system). F8, then Enter on a safe mode entry, starts safe mode on 32 bits. **Not run:** anything on a board;
the firmware changes (NVMe, the probe, the boot menu's buffers) and `/MAXMEM`; the second processor on a GICv3
entered at EL2, which no rig has.

### Kernel

| # | Finding | State |
|---|---|---|
| 1 | The TEB register is the program's to write and the kernel read it | fixed: reloaded from the PCR on every entry from user mode (`ke/arm/trap.asm`, `ke/arm64/trap.asm`); shown by `traptest teb` |
| 2 | ARM64 SLIST push: the link is not ordered before the head | fixed: a store barrier before the exchange (`rtl/arm64/slist.asm`). Cannot be shown in QEMU |
| 3 | ARM64: walk entries survive the freeing of a page-table page | fixed: an address in the page tables' own mapping flushes the whole address space (`ke/arm64/miscs.asm`). Cannot be shown in QEMU |
| 4 | Context restore reads its record from below the stack pointer | fixed on both ports (`rtl/arm64/capture.asm`, `rtl/arm/xxcaptur.asm`); `traptest probe` runs the path 200,000 times, which is a regression run and not a proof |
| 5 | Copy-on-write of a code page reaches no cache | fixed: the new page is swept by its own address (`mm/wrtfault.c`, `mm/pagfault.c`). Cannot be shown in QEMU |
| 6 | ARM64: time read whole and written in halves | fixed (`ke/arm64/clock.c`). `KeSetSystemTime` (`ke/miscc.c:408`) still writes halves: **open** |
| 7 | 32 bits: breakpoint word read without protection | fixed (`ke/arm/trapc.c`); `traptest bkpt` |
| 8 | 32 bits: a no-execute fault refilled without end | fixed (`ke/arm/tbarm.c`, `trap.asm`); `traptest xn` |
| 9 | Non-blocking queue: loads not ordered | fixed: a barrier after each (`ex/nbqueue.c`). The build option `/volatile:iso` for all of the kernel is **open** (B5 of `../REVIEW-KERNEL-HAL.md`) |
| 10 | 32 bits: exclusive access continues across an exception | fixed: `clrex` on every return (`ke/arm/trap.asm`) |
| 14 | `RtlLargeIntegerDivide` divided signed | fixed (`rtl/arm/largeint.c`) |
| 15 | ARM64: `ExRaiseStatus` pageable | fixed (`ex/arm64/raisests.c`) |
| 11 | A user-mode callout copies a service frame that was made a full one | **open** |
| 12 | The TEB read at a win32k call has no recovery | **open** |
| 13 | Kernel values left in volatile floating registers and in contexts; the thread's address readable by programs | **open** |
| 16 | ARM64: no invalid entry between two valid ones (break before make) | **open** |
| 17 | Cache geometry with FEAT_CCIDX | **open**; no supported processor has it |

Found on the way: an ARM64 program can execute any page it can read (the port has no no-execute for user pages,
as XP SP1 has none on an x86). Not a finding of the review and not changed.

### HAL, loader, firmware

| # | Finding | State |
|---|---|---|
| F8 | 32-bit loader: Enter does nothing in the advanced options menu | fixed (`boot/lib/arm/armcons.c`); run in QEMU |
| 1 | NVMe: transfers of 1 MB without asking the drive's limit | fixed: 128 KB a command (`arcfw/arm/nvme.c`); not run |
| 2 | NVMe: no barriers | fixed; not run. A late completion after a time-out is still taken for the next command's: **open** |
| 3 | A second processor on GICv3 entered at EL2 | fixed (`hal/halarm64/halasm.asm`); no rig enters there |
| 4 | `/MAXMEM` on ARM64 takes the loader's memory | fixed (`boot/bldr/arm64/initarm64.c`); not run |
| 7 | The Pi 5 connector probe reads RAM | fixed (`arcfw/arm/fwp.h`, `arcfw/arm64/fwtrap.asm`); not run |
| 8 | An environment value longer than the boot menu's buffers | fixed (`arcfw/arm/jxboot.c`); not run |
| 5, 6, 9-31 | The rest | **open**, as the report has them |
