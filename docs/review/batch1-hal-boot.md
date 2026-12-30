# Batch 1, part 2: `hal/`, `boot/`, `arcfw/`

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 65f440e9. Nothing was built, run or changed. **CONFIRMED** means traced in the source from cause to effect; **PLAUSIBLE** means the code allows it but it depends on hardware or firmware, or needs a run. Line numbers are of the applied file.

Left out because they are already recorded: everything in `GAPS.md`, and A1-A5 and B1-B9 of `docs/REVIEW-KERNEL-HAL.md`.

## The question about F8 and Enter: answered

**CONFIRMED by reading.** The USB keyboard sends a line feed for Enter and the 32-bit loader accepts only a carriage return.

1. `arcfw/arm/jxkbd.c:155-158`: usage 0x28 (Enter) is entry 36 of `NormalLookup` and `ShiftedLookup`, which is `'\n'` (0x0A).
2. `boot/lib/arm/armcons.c:88`, `BlGetKey`: only `'\r'` becomes `ENTER_KEY` (0x000D). 0x0A goes to `default: return Byte`.
3. `boot/bldr/advboot.c:875`: the loop of the advanced menu ends only on `ENTER_KEY`.

The arrows and Esc have cases of their own, so they work. The ARM64 port met the same thing and translates it (`arcfw/arm64/fwefi.c:1597`).

**Fix:** `case '\n':` beside `case '\r':` in `BlGetKey`. Do not change `jxkbd.c`: the firmware's own menu and the ARC programs take the line feed. The same function serves the setup loader, so its prompts gain too. A serial terminal that sends CR should already work; not tried.

Beside it: the Enter key of the keypad (usage 0x58) is above `KEY_SLASH` and is dropped by `jxkbd.c`, in the firmware and in both loaders.

## Part A: defects

No defect was found that breaks every start of a supported machine. The table is in order of severity; details follow for the medium ones.

| # | Severity | State | Where | What |
|---|---|---|---|---|
| 1 | medium | code CONFIRMED, drive-dependent | `arcfw/arm/nvme.c:437-462` `NvmeDiskSectors` | Transfers of up to 1 MB without asking the drive for its limit (MDTS) |
| 2 | medium | PLAUSIBLE | `arcfw/arm/nvme.c:189-210` `NvmeSubmit` | No memory barrier before the doorbell or after the completion |
| 3 | medium | PLAUSIBLE | `hal/halarm64/halasm.asm:418` `HalpProcessorStart` | A second processor entered at EL2 on a GICv3 has no `ICC_SRE_EL2` set |
| 4 | medium/low | CONFIRMED | `boot/bldr/arm64/initarm64.c:395` `BlpTruncateMemory` | `/MAXMEM` takes the loader's own free memory away |
| 5 | medium/low | PLAUSIBLE | `hal/halarm64/halfw.c:85, 334-349`, `halmp.c:138` | Large runtime regions of the firmware leave one processor and no clock |
| 6 | medium/low | PLAUSIBLE | `hal/halarm64/jxhwsup.c:349` `IoFlushAdapterBuffers` | Does nothing on the Pi, whose DMA is not coherent |
| 7 | low | CONFIRMED | `arcfw/arm/pcie.c:841` with `fwp.h:578` | The probe of the Pi 5 connector reads RAM, not the root complex |
| 8 | low | CONFIRMED | `arcfw/arm/jxboot.c:66-95, 379-395` | Environment value longer than its 128-byte buffer |
| 9 | low | CONFIRMED | `arcfw/arm/sdcard.c:1219-1247` `SdDiskSectors` | No retry of a failed card transfer |
| 10-31 | low | see below | | |

### 1. NVMe: the drive's largest transfer is not looked at (`arcfw/arm/nvme.c:437`)

`NvmeDiskInitialize` identifies namespace 1 but never the controller, so it does not know MDTS. `NvmeDiskSectors` sends up to 256 pages (1 MB) in one command, and `fwefi.c:898` hands it reads of up to 1 MB.

- **Failure:** a drive that allows 128, 256 or 512 KB answers a longer read with "invalid field". The firmware returns `EIO` and the loader cannot read a large file such as the kernel. The menu, the partition table and small files still work, so it looks like a damaged file.
- QEMU's default limit is 512 KB, so a contiguous read of 1 MB in the emulated Pi 5 should show it (not run).
- Windows' own driver stops at 128 KB (`drivers/pixpnvme/pixpnvme.c:174`).
- **Fix:** Identify Controller (CNS 1), byte 77; limit = 4096 << MDTS, scaled by CAP.MPSMIN, 0 meaning no limit. Or simply cap `Pages` at 32.

### 2. NVMe: no barriers (`arcfw/arm/nvme.c:189`)

The command is stored in Normal non-cacheable memory (`arm64/mmu.c`, `PTE_NORMAL_NC`) and the doorbell is Device memory. ARMv8 does not order the two without a barrier.

- **Failure:** the drive can fetch the old contents of the queue entry: a wrong or repeated command, a time-out, and with *Copy this card to the NVMe drive* possibly a write to the wrong place. On the way back, the data may be read before the completion that announces them.
- The neighbours do this right: `mailbox.c:151` and `drivers/bcmusb/xhci.c:55`. QEMU will not show it, and `nvme.c` says it has not run on a board.
- **Fix:** `__dsb(_ARM_BARRIER_SY)` before the doorbell and after the phase bit is seen; make the pointer to the completion `volatile`.
- Also: after a time-out the late completion is taken for that of the next command, as the command identifier is not compared (line 201).

### 3. Second processor on GICv3 from EL2 (`hal/halarm64/halasm.asm:418`)

The loader sets `ICC_SRE_EL2` for the boot processor (`boot/efi/arm64/miscs.asm:148-159`). The same code for the others, which PSCI starts at EL2 when the firmware runs there, does not (nor `HSTR_EL2`).

- **Failure:** the first access to an `ICC_` register at EL1 traps to an EL2 with no vectors, and the processor hangs.
- Not reached by the supported targets: the Pis have a GICv2, and guests are entered at EL1. It matters for a real UEFI machine or nested virtualization. QEMU probably hard-wires these bits and would not show it (from memory, not checked).
- **Fix:** the same block as in `miscs.asm`.

### 4. `/MAXMEM` on ARM64 (`boot/bldr/arm64/initarm64.c:395`)

Memory is kept from the lowest address up and all the rest becomes `MemoryFirmwarePermanent`. The loader's arena is taken at the *highest* address below 4 GB (`boot/efi/arm64/memory.c:452`), and `BlUsableBase`/`BlUsableLimit` confine every allocation to it.

- **Failure:** `/MAXMEM=512` on a machine with 2 GB: the arena is above the boundary, its free part is taken away, and the next allocation fails with out of memory.
- **Fix:** leave descriptors between `BlUsableBase` and `BlUsableLimit` alone, and count them first.

### 5. Runtime regions of the firmware (`hal/halarm64/halfw.c`)

The identity map has 128 table pages (`HAL_TABLE_PAGES`) and uses 4 KB entries, enough for about 200 MB.

- **Failure:** firmware with runtime device regions beyond that (a PCI configuration window of 256 MB marked runtime is enough) fills the pool. `HalpInitializeFirmwareCalls` fails with the pages used up, and `HalpCreateIdentityTable` in `HalStartNextProcessor` then has none: no firmware clock **and only one processor**, with no message.
- **Fix:** 2 MB blocks where aligned; and give the pages back on failure, or reserve those for processor start.

### 6. DMA reads on the Pi, ARM64 (`hal/halarm64/jxhwsup.c:349, 498`)

This is the ARM64 twin of B6 of `REVIEW-KERNEL-HAL.md`: after a transfer from a device nothing is invalidated, so lines the processor fetched ahead stay stale. `HalAllocateCommonBuffer` also gives a cached buffer when the driver says `CacheEnabled`, although the board is not coherent.

- The port's own drivers do their own maintenance (`genet.c`, `bcmemmc.c`), so only a third-party driver is hit.
- **Fix:** invalidate in `IoFlushAdapterBuffers` for reads when `HalpRaspberryPi`; decide about `CacheEnabled` with `genet.c` in mind, which asks for cached memory and flushes it itself.

### Low severity

**Firmware (`arcfw`)**

7. `arm/pcie.c:841`: `FwProbeRead` takes a `ULONG`, and `arm64/fwtrap.asm` clears the upper half too (`mov w0, w0`). The address 0x10_00110000 + 0x4068 becomes 0x00114068, which is RAM, so the probe always succeeds. A machine without that root complex takes an exception at the first real access instead of "no root complex". Fix: `ULONG_PTR`, and drop the `mov`. CONFIRMED.
8. `arm/jxboot.c:79, 95`: `FwGetEnvironmentVariable` returns up to 255 characters; `FwGetVariableSegment` copies a segment into 128-byte buffers on the stack (`OsloadOptions`, `LoadIdentifier` ...), which already hold the name. `BootChoices[5][128]` adds "Start " in front. A long `OSLOADOPTIONS`, which Windows can set through the HAL, overwrites the stack of the boot menu at every start, and the value is on the card. The Jazz source has the same sizes. Fix: pass the size and cut. CONFIRMED.
9. `arm/sdcard.c:1219`: one CRC error or time-out is `EIO` for the whole read, up to a megabyte or more, and a start fails. The controller is already recovered by then. Fix: three tries, then smaller pieces. CONFIRMED.
10. `arm/sdcard.c:733`: the block count is shifted into 16 bits without a limit, so a single read of 32 MB or more from the EMMC is cut. Only an ARC program reading that much at once gets there; the EFI side splits at 1 MB. CONFIRMED.
11. `arm/sdcard.c:1766-1848`: a chain of extended partitions that points at itself is followed for ever. Fix: a limit. The Microsoft code it comes from is the same. CONFIRMED.
12. `arm/config.c:1826-1914` `FwCrashDumpRequested`: sections of `config.txt` such as `[pi4]` are honoured only for the frame buffer keys on a Pi 5. `total_mem`, `crash_dump`, `sd_mode` and `wifi_*` inside a section for another board apply on every board. CONFIRMED.
13. `arm/config.c:580-637, 1839-1853`: the wireless password goes into the configuration data of the controller, which the kernel writes under `HKLM\HARDWARE\DESCRIPTION`, readable by every user. PLAUSIBLE (the key's access list was not checked); `config.txt` may be as readable.
14. `arm/jxmemory.c:28` and `fwp.h` (`FW_MEMORY_TABLE_SIZE` 24): `FwpAddDescriptor` does not check the table. A Pi 5 device tree with eight memory ranges, each cut by the frame buffer or the PCI window, plus two per program, comes near it. Fix: a check. PLAUSIBLE.
15. `arm/mailbox.c:148-156`: waits without limit on every board but the Pi 5. A VideoCore that does not answer stops the start with no message. Same kind: `jxserial.c` `SerialBootWrite` and `SerialBootSetup`. PLAUSIBLE.
16. `arm64/fwefi.c:373`: `AllocateMaxAddress` with the highest possible address overflows to a limit of 0 and fails. The port's loader does not ask that. CONFIRMED.

**ARM64 HAL (`hal/halarm64`)**

17. `halpnp.c:823-888` `HalpTranslatePciRequirements`: a pin without a route keeps the range from 0, which includes the processors' own interrupts 0-31. Fix: refuse it, or start at 32. PLAUSIBLE.
18. `halpci.c:1573-1586` `HalpAmlRouting`: the length of an inner package is not checked against its own header; up to 9 bytes past the table are read. CONFIRMED.
19. `halpci.c:1212-1216` `HalpPciScanWindows`: ones are written to the BARs with memory decoding on, the display's included. PLAUSIBLE.
20. `halbcm.c` with `halmp.c:173, 212`: the per-core block is indexed with `PCR->Number`, but only processors that started are numbered. If a core of a Pi 3 does not start, the next ones use the wrong mailbox. The 32-bit `hal/halarm/initsys.c:249-271` does the opposite and leaves a hole in `KiProcessorBlock`. PLAUSIBLE.
21. `halint.c:543-546, 687`: the redistributor range is cut to 256 KB for each processor, a FALSE of `HalpGicPrivateInitialize` is ignored, and `HalpGicPrivate` is then NULL. Only the first range is used, and software interrupts ignore an Aff0 of 16 or more. PLAUSIBLE.
22. `armdma.c:203-216` against `292-327`: an MDL of length zero is not counted but gets an element when the list is built. PLAUSIBLE.
23. `jxhwsup.c:272` `IoMapTransfer`: a bus master without scatter/gather gets a shortened length. PLAUSIBLE (beside the bounce buffer entry of GAPS).
24. `halacpi.c:540`: of the FADT's boot flags only the one for HVC is read, not the one that says there is PSCI. CONFIRMED.
25. `halacpi.c:698-704`: waits without limit for the serial port to drain, except on the Pi 5. Same on 32 bits (`halarm/jxdisp.c`, `halarm/jxport.c`) and in `boot/kdcom/armkdcom.c:198`. PLAUSIBLE.
26. `halclock.c:280` `HalSetTimeIncrement`: ignores the request, 10 ms always; the 32-bit HAL has it. Multimedia timers are coarser on ARM64. CONFIRMED.
27. `halrpi.c:453-461`: a processor that leaves the firmware after the second it is waited for still runs, although FALSE was returned. PLAUSIBLE.
28. `halfan.c:260-268`: the comment promises a check for an RP1 that does not answer; there is none. `halmisc.c:278-282`: every routine but power-down resets, `HalHaltRoutine` too. CONFIRMED.

**32-bit HAL and loader**

29. `hal/halarm/jxhwsup.c:319` `IoMapTransfer`: for an adapter on the internal bus a page at or above 1 GB (Pi 4) is or-ed with 0xC0000000 and names another page below it: silent DMA to the wrong memory. **Latent:** of the drivers in the tree none maps a caller's pages this way on a Pi 4 (`bcmemmc` builds its own list with a bounce buffer, the others use common buffers, which the HAL keeps below 1 GB). Fix: refuse such a page, or a bounce buffer. CONFIRMED as arithmetic.
30. `boot/bootvid/armvid.c:416-421`, and `hal/halarm64/haldisp.c:215`: a firmware that reports a frame buffer *size* over 60 MB (all of its video memory) gets no boot screen and no blue screen text, though the mode needs far less. Fix: map the size of the mode. PLAUSIBLE.
31. `hal/halarm/jxenvirv.c:347-380` and `arcfw/arm/jxenvir.c` `FwEnvironmentChange`: the old value is removed before the new one is found not to fit, so it is lost. CONFIRMED.

A limit rather than a defect: `boot/efi/arm64/efidisk.c:123` leaves out disks of blocks other than 512 bytes, so a UEFI machine with a 4K-native drive finds no disk. The port's own firmware presents such drives as 512.

## Part B: portability to a third architecture

RISC-V 64 (UEFI, or U-Boot with a device tree) is the case in mind. **AC** says whether `ARCH-CASES.md` has the row: yes, part or no.

### (a) HAL

The 64-bit HAL is about 11,800 lines. Lines shared in runs of three or more with the 32-bit file: `armdma.c` nearly all, `jxhwsup.c` 72%, `haldisp.c` 61%, `halpnp.c` 53%, `halint.c` 20%, `halbcm.c` 15%.

| Where | What is there | What a new architecture has to do | AC |
|---|---|---|---|
| **Processor** | | | |
| `halarm64/halasm.asm` (all but `HalpVmwareCall`) | Cache by set and way, TLB, start of a processor from EL2/EL1 | Write new: `fence.i`, `sfence.vma`, Zicbom or none; entry from SBI HSM | no |
| `halarm64/halacpi.c:103` `HalpMapPages`, `:37` `PTE_BASE` | Page table entries written by hand, self-map address repeated | Use a macro of the architecture's header | no |
| `halarm64/halfw.c` identity tables | Page tables for calls of the EFI runtime | Only the table writer; the calls are generic | no |
| `halarm64/halmp.c` | Start block with TTBR, TCR, MAIR, SCTLR; PSCI `CPU_ON` | Same shape with `satp`; SBI `hart_start` | no |
| `halarm64/halclock.c`, `halarm/clock.c` | Generic timer registers, its interrupt a GIC PPI | `time` and `stimecmp` or SBI; the timer is not an interrupt of the controller | no |
| `halarm/j4cache.asm`, `xxintsup.asm`, `j4flshio.c` | The same for ARMv7 | Not needed for RISC-V; the model for MIPS and PowerPC | no |
| **Platform** | | | |
| `halarm64/halint.c` (950) | GICv2/v3, and the generic level, mask and request logic in the same file | Split: the logic is written three times (`halint.c`, `halbcm.c`, `halarm/sysint.c`). PLIC, APLIC, IMSIC behind an interface | part (`:218`) |
| `halarm64/halbcm.c`, `halrpi.c`, `halfan.c`; `halarm/sysint.c`, `pcibus.c`, `jxusage.c`, `jxtime.c`, `jxreturn.c`, `machdep.h` | Raspberry Pi | Nothing: leave out | no |
| `halarm64/halvmw.c` | VMware's backdoor | Leave out | no |
| `halarm64/halacpi.c` output, `:52-54`; `halarm/jxport.c` | PL011 only | 16550 behind the same few functions (QEMU riscv `virt`) | no |
| `halarm64/halmisc.c:29`, `halmp.c:37` | PSCI over SMC or HVC | SBI SRST and HSM; a small "firmware calls" interface | no |
| `halarm64/halpci.c:145-163` | BCM2711 and BCM2712 root complexes | Leave out; QEMU's ECAM is the generic path | no |
| **Neither: shareable as it is or nearly** | | | |
| `armdma.c` (both), most of `jxhwsup.c` | Scatter/gather, common buffers, adapters | One copy. The fix of the chained MDL is in one copy only today | no |
| `halpnp.c` but the Pi's children; `halarm/armpnp.c` | HAL bus driver, PCI root, translators | Share; INF names out (`:204`) | part (`:128`) |
| `halpci.c`: ECAM, windows, AML routing | Generic ACPI PCI | Share | part |
| `haldisp.c`, clock in memory `halrpi.c:210-346`, runtime time calls of `halfw.c`, ACPI table walk | Generic | Share | no |
| `halarm/jxenvirv.c`, `jxbeep.c`, `pcisup.c` | ARC environment on the disk, generic PCI | Share for any port on ARC firmware | no |
| **Assumptions inside shareable code** | | | |
| `halp.h:117, 505-529`; `halpci.c:108` | 224 interrupt places, `UCHAR` route table, two fixed slot translations | The PLIC has up to 1023 sources, AIA uses messages: a table from source to vector | no |
| `halint.c:85`, `halpci.c` (`32 + n`) | Interrupts below 32 are the processors' own | Not so on a PLIC: take it out of shared code | no |
| `halint.c`, `halpnp.c` | Device interrupts go to processor 0, affinity 1 | Same start is fine; name it | no |
| `halrpi.c:126-157`, `halarm/initsys.c:102` | The board is known by the processor's part number | Device tree `compatible`, or ACPI | no |
| `halpci.c:80` | OEM "BOCHS " means QEMU's ARM `virt`, with its windows and interrupt | **QEMU's riscv `virt` has the same OEM name and other addresses: it would match and be wrong.** Test the architecture too, or use only the AML | no |
| `jxhwsup.c:474, 57` | Common buffers below 4 GB (1 GB on a Pi) | Boards whose memory starts above 4 GB get none | no |
| whole HAL | ACPI or a Pi; no reader of a device tree | One is needed for U-Boot boards. The only parser is `arcfw/arm/jxmemory.c:89-190` (memory nodes) | no |
| `hal.src` `_ARM_` block | Cache and page routines of a RISC HAL | A name for "RISC HAL", not for ARM | no |

### (b) Loader

| Where | What is there | What a new architecture has to do | AC |
|---|---|---|---|
| `boot/efi/arm64/miscs.asm` | EL2 to EL1, cache, entry, jump to the kernel | Write new | yes |
| `boot/efi/arm64/memory.c` | Entry format, TCR and MAIR, self-map; and generic: the arena (`:440-470`), `BlArm64MemoryType` (`:500`), range insertion and descriptors (`:579-744`) | About a third is the processor's; move the rest up | yes |
| `boot/efi/arm64/ntsetup.c` | Frame buffer, stacks, memory map, `ExitBootServices` (`:437`): generic. `PdrPage` (`:345`): not | Share all but the hand-over of the tables | part |
| `boot/efi/arm64/efidisk.c`, `miscc.c`, `stubs.c`, `fwtree.c` | Generic UEFI (`fwtree.c` for the port's own firmware) | Share. All names begin `BlArm64`, and results go to `u.Arm64` | part |
| `bldr/arm64/initarm64.c:214`, `setup/arm64/initarm64.c:38`, `setup/arm64/arm64dtect.c` | Generic but for two file names (`BOOTAA64.EFI`, `\arm64\setupldr.efi`) | Two defines | no |
| About 15 files: `osloader.c:46`, `advboot.c:28`, `regboot.c:43`, `ramdisk.c:34`, `blcache.c:37`, `arcdisk.c:34`, `setup.c:38`, `decomp.c:32`, `arcdisp.c:33`, `biosdrv.c:29`, `entry.c:21`, `exp.c:25`, `envvar.c:26`, `input.c:18`, `port.c:28` | `#if _ARM64_ #include "bldrarm64.h"` / `"bootarm64.h"` | One header name found through the include path | part (`:96`) |
| `boot/efi/arm64/memory.c:452` | The arena must be below 4 GB | Boards with no memory there cannot start | no |
| `memory.c:709`, `ntsetup.c:184` | Page numbers of 32 bits | Fine to 16 TB; a machine with memory above that loses it silently | no |
| `boot/inc/arctable.h`, `bldrarm.h` | The records of the ARC tree and the console keys, written down | Reuse | no |
| `boot/efi/biosdrv.c:4133`, `arcfw/arm64/fwefi.c:691` | The disk protocol of the port, defined twice | Into `arctable.h` | no |
| `boot/kdcom/armkdcom.c` | PL011 | A 16550 in memory; the package of the PC driver is near | yes |
| `boot/bootvid/armvid.c` | A plain 32-bit linear frame buffer driver under an ARM name | Rename; take the block from a neutral member | yes |

**A new architecture as a directory?** Not today. It needs its own directories and edits of about 25 shared files. The table under (d) says which.

### (c) Firmware `arcfw`

| Where | What is there | What a new architecture has to do | AC |
|---|---|---|---|
| ARC proper: `fwio.c`, `fwload.c`, `fwprint.c`, `fwusa.c`, `jxenvir.c`, `jxboot.c`, `jxdisp.c` (from the character console down), `jxmemory.c` (lists), `fwtime.c`, `init.c`, `config.c:1283-1589`, `arcdos` | Portable C | Reuse for a board without UEFI | no |
| Raspberry Pi: `mailbox.c`, `sdcard.c`, `pcie.c`, `usb.c`, `jxserial.c`, `jxreboot.c`, the rest of `config.c`, `InitializeVideoCore` in `jxdisp.c`, `FwpAddBcm2711Memory` in `jxmemory.c` | Addresses of the BCM parts | Not needed | no |
| Generic with one board's address: `nvme.c:43` (`NVME_REGISTERS`) | NVMe behind 0x1B_00000000 | A base passed in | no |
| Processor: `arm/start.asm`, `fwtrap.asm`, `mmu.c`, `main.c` and the `arm64` ones | Entry, MMU, exceptions | Write new | no |
| `arm64/fwefi.c` (2532 lines) | A small EFI on top of ARC firmware. Processor in three places: the machine type, `EFI_PAGE`, `FwpTransfer` | Reusable for any board without UEFI. For RISC-V, U-Boot has EFI already | no |
| `arm/fwp.h:34-44` with `arm64/fwarm64.h` | The differences of the two processors by one set of names | **The best model in the port for a third processor** | no |
| `fwarm64.h` (`FW_KSEG0_BASE`), `fwload.c`, `fwefi.c` (`FwpTransfer`) | ARC addresses are 32 bits: everything the firmware gives is below 4 GB | Boards with memory above 4 GB only need another interface | no |

**Is the interface a contract?** Partly.
- Written down: the ARC tree table (`arctable.h`), the console keys (`bldrarm.h`), the configuration data structures (`arc.w`).
- Only in code and comments: the system block at 0x1000 with the restart blocks in the same page (`init.c`, `halrpi.c:356-429`); the state of a waiting processor (translation on, caches off: `halasm.asm:451`); interrupt numbers as the HAL counts them in the PCI interrupt line (`pcie.c:604` against `HAL_PI5_PCIE1_SLOT` in `halp.h`); PCI windows (`pcie.c:97` against `halpci.c:150`, equal by care alone); the identifiers of the tree components by which drivers are chosen; load options such as `CRASHDUMP` and `LIGHTS=STOP`.
- A single header and one page of text would do.

### (d) Conditionals that name ARM and mean something else

| Where | Says | Means | AC |
|---|---|---|---|
| `osloader.c:207, 1174`; `regboot.c:384`; `bldr.h:138, 1308, 1713`; `netboot.h:103`; `bootlib.h:107`; `blres.c:75, 133, 155`; `setup.c:54, 268, 562, 3598` | `_IA64_ \|\| _ARM64_` | Started by EFI, or 64 bits: two different things under one test | yes, as cases |
| `osloader.c:1151`, `setup.c:540, 692, 1007` | `_ARM_` | Started by ARC firmware, no `SuMain` | part |
| `osloader.c:2984` | `_ARM64_` | How the kernel is entered: a hook | no |
| `arctree.c:377, 629, 810, 896`; `sumain.c:320` | `_ARM64_` | Name of the machine; ACPI may be missing; no old devices; the ARC tree table is present | part |
| `biosdrv.c:2427`, `entry.c:225` | `!_ARM64_` | Disks by device path types (IA64) or any disk (all others): `efidisk.c` should be the rule | yes |
| `sumain.c:604` | `_ARM64_` | No SAL or PAL | yes |
| `blmemory.c:30, 97` | `_ARM64_`, `_ARM_` | Loader limits: numbers of the architecture | yes |
| `bldr/sources.inc:42, 64`, `setup/sources.inc:69`, `lib/sources.inc:89`, `efi/sources.inc:63` | `$(IA64) \|\| $(ARM64)`, `$(ARM32)`, `!$(ARM)` | EFI; BOOT.INI menu; headers from `..\ia64` | part |
| `bootvid/sources.inc:16`, `kdcom/sources:23` | `$(ARM) \|\| $(ARM64)` | A linear frame buffer; a serial port in memory | yes |
| `kdcom/armkdcom.c` inside | `_ARM64_` | The port is given and mapped by the HAL | yes |
| `haldtect.c:88`, `setup.c:144-146, 1043`, `ramdisk.c:2195`, `netboot.c:43` | `_ARM64_` | Directory, HAL name and machine number of the architecture: defines | no |
| `arcfw/arm/*.c` (`_ARM64_` around Pi 5 code) | `_ARM64_` | "May be a BCM2712" | no |

### (e) Byte order, alignment, page size, width

| Where | What is there | What a new architecture has to do | AC |
|---|---|---|---|
| `halacpi.c`, `halpci.c` AML walk, `efidisk.c`, `fwefi.c:1109-1113`, `jxmemory.c`, `nvme.c`, `sdcard.c:1740` | Tables of ACPI, MBR, NVMe read as little-endian numbers | RISC-V: nothing. Big-endian MIPS or PowerPC: every one of them. Only `SdGrowGet` and `FwpTreeLong` read by bytes | no |
| `halacpi.c`, `halpci.c` | Unaligned reads through `UNALIGNED` casts | Works where the compiler obeys it. RISC-V: slow or trapping without it, so the casts must stay complete | no |
| `memory.c:91`, PDI and PTI shifts; `fwefi.c:77`; `nvme.c:90` | Pages of 4 KB, 9 bits a level | RISC-V Sv39/Sv48: the same. MIPS and Alpha: not | part (`:157`) |
| `arm64/mmu.c`, `memory.c` | Three or four levels, 47-bit halves | Sv39 has 39 bits: `KSEG0_BASE`, the 128 MB HAL range and the self-map must be placed anew | part (`:199`) |
| `nvme.c`, `xhci.c`, `mailbox.c`, HAL | Order by `__dsb` and `__dmb` written out | One name for each kind of barrier: RISC-V needs `fence` between memory and device (iorw), as weak as ARM | no |

### What would save the most work for RISC-V 64

1. **A shared UEFI directory for the loader** (`boot/efi/uefi`): `efidisk.c`, most of `ntsetup.c`, the arena and the descriptors of `memory.c`, `miscc.c`, and both `initarm64.c`, with neutral names. What remains for an architecture is `miscs.asm`, the table writer and a few defines: about 700 lines instead of 2,500.
2. **Property macros and one header name** in the shared loader sources: "EFI firmware", "ARC firmware", "64 bits", "may lack ACPI", and one `bldrarch.h`. Then an architecture is a directory, not 25 edits.
3. **Split the interrupt code**: one file with levels, masks, pending requests and vectors (now written three times) over a small controller interface (find, enable, acknowledge, end, send). The GIC, the BCM2836 and then the PLIC or AIA are behind it. Replace the 224 fixed places by a table in the same step.
4. **A common HAL directory** for `armdma.c`, `jxhwsup.c`, the generic parts of `halpnp.c` and `halpci.c`, `haldisp.c`, the runtime clock and the ACPI walk: about 5,000 lines that then exist once. Take the "BOCHS " entry out of the generic path.
5. **Three small platform interfaces**: serial port (PL011, 16550) for the HAL and kdcom, firmware calls (PSCI, SBI), and a device tree reader made from the one in `jxmemory.c`.

RISC-V on QEMU `virt` with EDK2 and ACPI needs 1 to 4 and the first two of 5. The device tree is needed only for U-Boot boards.

## What was read

**Completely**, every whole file and every added line of every `.ntdiff`:
- `hal/`: `hal.src`, `halarm`, `halarm64`.
- `boot/`: `bldr`, `efi`, `inc`, `kdcom`, `lib`, `setup`, `tftplib`, `bootvid`, with their sources files.
- `arcfw/`: `arm`, `arm64`, and the added lines of `arcdos`.

**Limits**
- `arcfw/arcdos/arcdos.c` has no applied file beside its `.ntdiff`; its 23 added lines were read without the original around them.
- Lines copied from the source trees were looked at only where added code depends on them.
- The kernel's side of the interfaces was read only where a finding needed it; `kernel/` is the other half of this batch. `drivers/` was searched, not reviewed.
- Nothing was run. The findings most worth a run: 1 (emulated Pi 5, one contiguous read of 1 MB), 4 (`/MAXMEM=512` with 2 GB), and the F8 fix.
