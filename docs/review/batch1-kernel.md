# Batch 1, part 1: `kernel/`

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 65f440e9. Nothing was built, run or changed. Everything here comes from reading.

- **CONFIRMED**: traced in the source (or against the architecture's rules) from cause to effect.
- **PLAUSIBLE**: the code allows it, but it needs a run, or hardware that shows it.
- Paths are relative to `kernel/` unless they start with another directory. `xp:` is the XP SP1 tree `~/pixp-src/xpsp1/base/ntos`. Line numbers are those of the applied file.
- Left out because already recorded: everything in `GAPS.md`, and A1-A5 and B1-B9 of `docs/REVIEW-KERNEL-HAL.md`. In the code read, A1, A3, A4, A5 and B1 are fixed. B2 (volatile NEON registers not saved on the 32-bit interrupt paths) and B5 (`/volatile:iso`) look unchanged; finding 9 is a concrete case of B5.

## Part A: defects

| # | Severity | State | Port | Where | What |
|---|---|---|---|---|---|
| 1 | high | CONFIRMED | both | `ke/arm64/trap.asm:117-162`, `inc/arm.h:1028` | The kernel trusts the TEB register, which user mode can write: arbitrary kernel write from any program |
| 2 | high | CONFIRMED by the rules, effect PLAUSIBLE | ARM64 | `rtl/arm64/slist.asm:195-204, 319-330` | A list entry is published with no store barrier |
| 3 | high | rule broken CONFIRMED, effect PLAUSIBLE | ARM64 | `ke/arm64/miscs.asm:387` | Freed page-table pages can still be walked |
| 4 | medium (rare, but any corruption) | CONFIRMED | both | `rtl/arm64/capture.asm:155-183`, `rtl/arm/xxcaptur.asm:148-152` | Context restored from below the stack pointer with interrupts on |
| 5 | medium | missing step CONFIRMED, effect PLAUSIBLE (boards only) | both | `mm/wrtfault.c:~197`, `mm/pagfault.c:~5567` | Copy-on-write of a code page is not made visible to instruction fetch |
| 6 | medium | CONFIRMED | ARM64 | `inc/arm64.h:1466, 1509`, `ke/arm64/clock.c:104-108, 118-122` | System and interrupt time can be read 429 s in the past |
| 7 | medium | CONFIRMED | ARM32 | `ke/arm/trapc.c:235` | A user breakpoint at the end of a page stops the machine |
| 8 | medium-low | CONFIRMED | ARM32 | `ke/arm/tbarm.c:905, 914-944, 964` | Executing a no-execute page loops for ever instead of faulting |
| 9 | medium-low | PLAUSIBLE | both | `ex/nbqueue.c:443-447` | Lock-free queue depends on load order it does not ask for |
| 10 | low | PLAUSIBLE | ARM32, Pi 2 (Cortex-A7) | `ke/arm/interlock.asm`, exception exits | No `clrex` on return from an exception |
| 11 | low | CONFIRMED | ARM64 | `ke/arm64/callout.asm:139-153` | Callback frame may load uninitialised floating registers |
| 12 | low | CONFIRMED | both | `ke/arm64/trap.asm:694-695`, `ke/arm/trap.asm:~621` | TEB read at a win32k call has no fault recovery |
| 13 | low | CONFIRMED | both | several | Kernel data left in registers and contexts given to user mode |
| 14 | low | CONFIRMED | ARM32 | `rtl/arm/largeint.c`, `RtlLargeIntegerDivide` | Signed division where NT's is unsigned |
| 15 | low | PLAUSIBLE | ARM64 | `ex/arm64/raisests.c:27-28` | `ExRaiseStatus` is pageable |
| 16 | low | PLAUSIBLE | both | `ke/arm64/tbarm64.c:157`, `ke/arm/tbarm.c:729` | Valid entry replaced by another valid one without break-before-make |
| 17 | low | PLAUSIBLE | ARM64 | `ke/arm64/kearm64.c:151-157` | Cache size register read in the old format only |

### 1. The kernel uses a TEB pointer that user mode controls

- **Where:** ARM64 `BUILD_TRAP_FRAME` (used by `KiUserSynchronous`, `KiUserInterrupt`) saves x18 and leaves it as user mode had it. x18 is set only on exit (`trap.asm:529`) and at a context switch (`miscs.asm:103`). `NtCurrentTeb()` in the kernel is `__getReg(18)` (`ported/base/published/nxarm64.w`). On ARM32 it is TPIDRURW (`ported/base/published/ntarm.w`), which user mode may write; the kernel writes it only at a thread switch.
- **Failure:** `NtUserCreateWindowStation` copies the caller's own string to `NtCurrentTeb()->StaticUnicodeBuffer` (`xp:../../windows/core/ntuser/kernel/ntstubs.c:1050`). A program that puts *target minus offset* in the register and makes the call (directly, not through user32) has its own bytes, up to `STATIC_UNICODE_BUFFER_LENGTH` characters, written to a kernel address it chose. That is a full elevation from a limited account. `RtlNtStatusToDosError` (`xp:rtl/error.c:69-73`) also writes a status through the same pointer. A `try` does not help: the address is valid.
- **Fix:** load x18 from the PCR (`PcTeb`) in `BUILD_TRAP_FRAME` when `$User == 1`. On ARM32 rewrite TPIDRURW from the PCR or thread on every entry from user mode, or make the kernel's `NtCurrentTeb()` read the thread's `Teb`. The second is cheaper but needs win32k and drivers rebuilt.

### 2. ARM64 SLIST push has no release ordering

- **Where:** `RtlpInterlockedPushEntrySList` / `ExpInterlockedPushEntrySList` store the link with `str x10, [x1]` (195) and publish with plain `ldxr`/`stxr` (201, 204). `InterlockedPushListSList` does the same (319, 327, 330). The only `dmb ish` comes after the publish. The 32-bit file has the barrier in the right place.
- **Failure:** processor A frees a pool block or IRP to a lookaside list; processor B pops it and reads `Next` before A's store is visible. B installs a stale `Next` as the list head: two owners of one block, or a wild pointer. Everything the pusher wrote in the entry is exposed the same way. Every lookaside list, the pool, the heap and the exported `InterlockedPushEntrySList` go through here.
- **Why it can be hidden:** x86-hosted QEMU normally keeps stores in order. Cortex-A72 and A76 and Apple processors may not.
- **Fix:** `stlxr` in place of `stxr` in both routines (or `dmb ish` before the `ldxr`).

### 3. ARM64 translation-walk entries survive the freeing of a page-table page

- **Where:** when MM deletes or trims a page-table page it flushes with the address the table has in the self map (`xp:mm/deleteva.c:536-575` takes `TempVa`, the flush is at 1109; also `wslist.c:3794, 3807`). `KiFlushSingleTb` turns that into one `tlbi vae1is` of the self-map address.
- **The rule:** x86's INVLPG drops all paging-structure cache entries. ARM's TLBI by address drops only those used to translate *that* address. The level 1 and 2 entries for the user range the table mapped stay valid until the next address-space switch on that processor (`vmalle1`).
- **Failure:** another thread of the process touches the range after the table page was reused. The walker reads the new contents as page-table entries: a wrong translation, or a spurious fault MM cannot explain.
- **Fix:** in `KeFlushSingleTb`/`KeFlushMultipleTb`, when the address lies between `PTE_BASE` and `PTE_TOP`, also invalidate the address the entry maps, at each level; or simply use `vmalle1is` for those, since they are rare. ARM32 is not affected: its hardware tables are the port's own.

### 4. Context restore reads its record from below the stack pointer

- **Where:** ARM64 sets `sp` at line 156 and loads x2-x28, fp, lr, x0 and x1 from the record at 157-182. ARM32 sets `sp` at 148 and loads r0-r11 at 151. In the kernel nothing masks interrupts around it.
- **Failure:** every kernel `__except` ends here, and the record then lies below `sp`, in the dead part of the stack. An interrupt in the window builds its frame downwards from the new `sp`. If its exit work goes deep enough (an APC, a DPC, a thread switch) it overwrites the record, and the handler continues with garbage in its preserved registers. The window is about 13 loads and the overlap needs roughly 1-2 KB of stack, so it is rare; the result is a random stop far from the cause. AMD64 avoids it with `iretq`.
- **Fix:** ARM64: load the new stack pointer into x16, restore everything else, then `mov sp, x16` and `br x17` (neither register is preserved across a call). ARM32: carry the new stack pointer in `lr`, load r0-r11, then `mov sp, lr` and pop r12, lr and pc from three words put there first.

### 5. Copy-on-write of a code page

- **Where:** `MiCopyOnWrite` and the session copy in `pagfault.c` copy the page with `RtlCopyMemory` through hyperspace and map it. No cache is cleaned. The only sweep in MM is `mm/sysload.c:1322`.
- **Failure:** a debugger sets a breakpoint, or a program patches a function. It flushes the few bytes it changed. The rest of the new page may still be dirty in the data cache, while instruction fetch reads the old contents of that physical page from L2 or memory: wrong instructions near the patch. Short-lived on a Cortex-A53/A72/A76, so it looks random. QEMU cannot show it. The loader's relocations matter less, since whole ranges are flushed there.
- **Fix:** after the copy, clean the new page to the point of unification and invalidate the instruction cache when the original entry was executable.

### 6. ARM64 time read whole, written in halves

- **Where:** `KiQuerySystemTime` and `KiQueryInterruptTime` load 64 bits at once. `KeUpdateSystemTime` stores `LowPart`, a barrier, then `High1Time`.
- **Failure:** at each carry of the low half (every 429 s) a processor that reads between the two stores gets a time 429 s too early. A wait set up with it expires at once or 429 s off. The window is a few nanoseconds.
- **Fix:** one 64-bit store of the low and first high part, as AMD64 does it.

### 7. ARM32 user breakpoint read without protection

`KiPrefetchAbortException` reads `*(PULONG)TrapFrame->Pc` for a debug event. A `bkpt` in the last halfword of a mapped page, with nothing mapped after it, makes the kernel read across the page end: an access violation in the trap handler, and a stop. Any program can do it on purpose. **Fix:** read a `USHORT`, inside a `try`.

### 8. ARM32 no-execute fault treated as a TB miss

For an instruction fetch `Write` is FALSE, because the fetch status register has no write bit. A permission fault (0x0F) on a page whose entry has `L2_XN` is therefore "filled" and returns TRUE: the shared user data page at 914-930, and uncached user mappings through 964-966. A program that jumps to 0x7FFE0000 aborts, is refilled and aborts again without end, taking the TB lock and broadcasting an invalidation each time, which slows all processors. **Fix:** tell `KiFillTb` that the access is a fetch, and return FALSE for a permission fault that is not a write.

### 9. The non-blocking queue

`ExRemoveHeadNBQueue` reads `Head`, `Tail`, then `Head->Next`, and rechecks only `Head`. The algorithm needs those loads in order. The accesses are `volatile`, but the build uses `/volatile:iso` (B5), so they are plain loads. An older `Tail` read before a newer `Head` hides that the tail lags; the node the tail still points to is then freed and reused, and the queue is linked into itself. MM's system PTE allocator uses these queues (`xp:mm/sysptes.c`). **Fix:** barriers after each load, or build `base/ntos` with `/volatile:ms`, which settles B5 as a class.

### 10-17, briefly

- **10.** Only `SwapContext` (`ke/arm/ctxsw.asm:464`) clears the exclusive monitor. The compare-fails path of `InterlockedCompareExchange` leaves it open. On ARMv7 (Pi 2) an interrupted `ldrex`/`strex` pair could then store over a lost update. ARMv8 cores clear it on every exception return. Fix: `clrex` on the exception exit.
- **11.** `KiCallUserMode` copies the service frame up to `TrV`. If the frame was made a full one (its `FaultStatus` changed by a set context), the exit loads 512 bytes of old kernel stack into user registers. Fix: write the service status into the new frame.
- **12.** x86 recovers from a fault at this read (`xp:ke/i386/trap.asm:1203, 5317`). The TEB cannot be freed by its program (its VAD is secured), so this needs a paging error: the port stops where x86 returns `STATUS_ACCESS_VIOLATION`. Fix: treat the address like the argument copy.
- **13.** Volatile floating registers keep kernel values after a system service on both ports (`ke/arm64/trap.asm:540-543`). On ARM32 a `NtContinue` without floating state loads uninitialised `VolatileD`. The CONTEXT put on the user stack has uninitialised debug registers (`ke/arm64/exceptn.c:313, 590`, `apcuser.c:61, 95`). The thread object's address is readable from user mode (TPIDRRO). Fix: zero them; keep the thread pointer in a register only the kernel reads.
- **14.** `xp:rtl/i386/divlarge.c` says both operands are unsigned. Values of 2^63 and up divide wrongly. Fix: cast to `ULONGLONG`.
- **15.** `ExRaiseException` and `ExRaiseStatus` are in section PAGE; the ARM32 and Alpha files leave them resident, and AMD64 names them to the run-time routines. A raise at DISPATCH_LEVEL while the page is out is a stop. Fix: drop the `alloc_text`, or define the names as AMD64's header does.
- **16.** The architecture asks for an invalid entry and a flush between two different valid ones. Without it a processor may briefly see either, or report a conflict abort. Only matters where the page changes, as in copy-on-write.
- **17.** With FEAT_CCIDX the fields have other positions, so the set/way sizes would be wrong. No processor of the Raspberry Pi has it.

### Not a defect of the code, but seen

- `ps/psdelete.c` is not applied in this checkout (only its `.ntdiff` is there); the build trees have it. The hash matches XP's file, so applying it again is enough.
- Read closely and found right: the ARM64 exit path, interrupt stacks, IRQL and spin lock routines, queued locks, packets to other processors, the idle swap, process id rollover, alignment emulation, both unwinders' code interpreters, `KiDispatchException`, `movemem.asm`, `xxmvmem.asm`, both checksums, the Thumb relocation, the new process information classes.

## Part B: portability

**The five changes that would save the most work for RISC-V 64**

1. **Name the property, not the processor.** Most of the 150-odd tests in `kernel/` mean one of six things: not x86; 64-bit; AMD64-style four-level page tables; software dirty bit; WOW64 above 4 GB; no PC hardware. Six macros in one header would replace them, and the next port sets them once.
2. **A shared directory for the C twins** (`ke/risc` or similar). About 5,400 lines of `ke/arm` are, in `ke/arm64`, the 32-bit file with a few lines changed (table below).
3. **Make ARM64's C the model for new processors.** `ctxswc.c`, `ipic.c`, `lockc.c`, `intsupc.c`, `mpipi.c` and `tbarm64.c` need only a handful of named operations (full/store barrier, instruction barrier, read/write PCR, send IPI, flush page/all). Without them a port starts from 3,800 lines of ARM32 assembly in `ke`.
4. **Parameterise the AMD64 page-table layout**: number of levels, address bits, self-map bases, the slot index. Sv48 fits the existing four-level code nearly unchanged. Sv39 (three levels) does not, and is all that some boards have.
5. **Move board code out of the kernel**: PL011 and BCM addresses, frame-buffer ranges, Pi 5 traces, ARM identification registers.

`Logged` says whether `ARCH-CASES.md` has the place. "Part" means the subject is there but not this place. The memory manager's cases are mostly **not** logged.

### Tests that mean "not x86"

| Where | What is there | What a new processor has to do | Logged |
|---|---|---|---|
| `inc/ex.h:392, 499`; `inc/hal.h:303` | Fast mutex and HAL functions as functions, not x86 fastcall | Join the list | yes (83, 85) |
| `inc/ke.h:2508` | `KeLowerIrql`/`KeRaiseIrql` as functions | Join | yes (84) |
| `ke/ki.h:233, 1067` | Declarations for machines that are not x86 | Join | no |
| `ke/bugcheck.c:57`; `inc/ntos.h:46-50`; `mm/mi.h:55-59`; `rtl/ntrtlp.h:44-48` | Header or program-counter selection; `#error` or silence otherwise | Add its case | part |
| `ke/apcsup.c:136-149` | Resume of an interrupted SLIST pop | Own labels, or nothing if the pop is one atomic operation | no |
| `ps/create.c:509-515`; `mm/mmfault.c:1053`; `io/iomgr/dumpctl.h:81-94`; `init/init.c:1430-1438` | Context register names, machine number | Own case | no |
| `mm/creasect.c:3782-3835` | Which image machines run, and which are run by emulation | `IMAGE_FILE_MACHINE_RISCV64`, plus its x86 emulator if any | part |
| `wmi/dataprov.c:148, 226`; `verifier/vfstack.c:56` | Lists that should be "every machine" / "x86 frames only" | Join; better `_X86_` alone in vfstack | no |
| `kd64/kdp.h:85-108`; `kd64/kddata.c:447` | Breakpoint type; layout checks skipped | Own breakpoint; checks once a debugger exists. Compressed instructions make it 2 bytes | no |
| `init/ntoskrnl.src:947-1082` | Large-integer exports: `!_WIN64 && !_ARM_` | Nothing on 64 bits; a 32-bit port joins | no |

### Tests that mean "64-bit"

| Where | What is there | What a new processor has to do | Logged |
|---|---|---|---|
| `inc/ex.h:672, 943, 1089`; `inc/io.h:2280, 2778`; `inc/ke.h:3518`; `ke/miscc.c:726` | 64-bit interlocked, packing, 64-bit tick count | Join; should be `_WIN64` | yes, but miscc.c |
| `init/ntoskrnl.src:104, 109, 128, 516` | Exports by the names of the 64-bit machines | Join | no |
| `ex/nbqueue.c:31, 86`; `mm/sysptes.c:92-305, 1720` | Pointer packed in **48 bits**, sign-extended | Good for Sv39/Sv48, not Sv57 | no |
| `rtl/arm64/slist.asm:26-30` | Pointer packed in **43 bits** (8 TB, kernel from 0xFFFFF800...) | Keep lists inside that range, or a 16-byte header | part (83) |
| `mm/mapcache.c:1679, 2136`; `mm/specpool.c:130` | `_WIN64 \|\| _ARM_`; `_X86_ \|\| _ARM_` | First: nothing. Second: a 32-bit port joins | no |
| `rtl/heappage.c:64-74` | Page size and alignment | Own case | yes (157) |

### Page tables and the TLB

| Where | What is there | What a new processor has to do | Logged |
|---|---|---|---|
| `inc/arm64.h:1905-1990` | 4 KB pages, 512 entries, 47-bit halves, four levels, self-map slot | Sv48: same shape. Sv39: new constants and three levels | no |
| `mm/session.c:36, 973, 1139, 1270, 1516, 1689, 1752, 1818, 2177, 2685`; `mm/procsup.c:34, 465, 553, 578`; `mm/crashdmp.c:339, 438, 577, 859`; `mm/mminit.c:456, 2121`; `mm/pagfault.c:4811` | `_AMD64_ \|\| _ARM64_` = "four-level tables in AMD64's layout" | Join for Sv48. IA64's three-level cases are the guide for Sv39 | no |
| `mm/crashdmp.c:351` | Reads TTBR0 for the dump | `satp`, or a named "get page root" | no |
| `mm/mi.h:3928`; `mm/wrtfault.c:275, 372`; `mm/debugsup.c:105, 127`; `mm/sysload.c:7135-7148` | Software dirty, accessed and write bits | Reusable as they are where hardware does not set A/D (Svade), and for software-loaded TLBs | no |
| `mm/session.c:2892`; `mm/sysload.c:2003` | `MM_PTE_EXECUTE` is not an "add execute" bit here | Decide by its own mask. RISC-V has a real X bit | yes (239) |
| `mm/iosup.c:4745, 4788, 4814` | Cache policy as an index in the entry | Svpbmt bits, or nothing at all on processors without it | no |
| `mm/mmfault.c:237`; `mm/sysload.c:6639`; `mm/procsup.c:733` | ARM32: no large pages, boot drivers in KSEG0, layout above the page window | 32-bit ports: MIPS shares KSEG0; others decide | part (197) |
| `mm/arm/miarm.h`; `ke/arm/tbarm.c` | R4000 entry format, tables filled by software | **The model for MIPS**, Alpha and PowerPC. The refill logic is general, the entry format is ARM's | no |
| `mm/arm64/miarm64.h` | AMD64's header, with the AArch64 entry and a 28-bit frame number | Write its own masks and entry; the rest carries over | no |
| `inc/ke.h:796, 3532` | Process ids (`KeNumberProcessIds`), wanted by ARM and Alpha only | RISC-V ASIDs may be zero bits wide: do as ARM64 and flush all | yes (84) |
| `ke/arm64/tbarm64.c`, `miscs.asm` | Broadcast TLB maintenance | RISC-V has no broadcast: `sfence.vma` by IPI or the firmware, so the packet path of `ke/arm64/ipic.c` is needed | no |

### Ordering, byte order, alignment

| Where | What is there | What a new processor has to do | Logged |
|---|---|---|---|
| `inc/ke.h:3234`; `inc/arm64.h:1543`; `inc/arm.h:1438` | `KeMemoryBarrier` as `__dmb(0xF)` | `fence rw,rw`. This is the place for named acquire/release forms | part (31) |
| `ke/arm64/clock.c`, `ctxswc.c`, `lockc.c`, `mpipi.c` | ARM barrier names in otherwise neutral C | Named macros | no |
| `rtl/arm64/interlck.asm`, `ke/arm/interlock.asm` | Load/store exclusive | RISC-V, MIPS, Alpha, PowerPC all have the pair. A **32-bit** machine without `ldrexd` has no 64-bit one, which `slist.asm`, `nbqueue.c` and the heap need | yes (154, 480) |
| `rtl/arm64/movemem.asm`; `po/arm64/xsum.c` | Unaligned loads taken for granted | Slow or trapping on many RISC-V boards: use ARM32's aligned forms | no |
| `ke/arm/alignem.c`; `ke/aligntrk.c:75` | Alignment emulation decodes Thumb; the tracker tests `_WIN64` correctly | Own decoder | no |
| `rtl/ldrreloc.c:101, 458, 620` | Thumb relocation; type 7 means two things | RISC-V relocations 5, 7 and 8 clash with other machines' numbers in the same way | no |
| `xsum`, `slist`, LPC message headers, `KSYSTEM_TIME` | Little-endian halves | A big-endian port has to visit each. NT never shipped one on these machines; run PowerPC and MIPS little-endian | no |

### Calling convention, unwinding, registers

| Where | What is there | What a new processor has to do | Logged |
|---|---|---|---|
| `rtl/arm64/vunwind.c`, `rtl/arm/vunwind.c`; `inc/ps.h:969`; `mm/sysload.c:302, 313, 7187, 7326` | Unwind codes of the ARM compilers; inverted function table | Own unwinder; format decided by the compiler used. The dispatcher `exdsptch.c` carries over | part |
| `rtl/arm64/stkwalk.c:245-350`, `rtl/arm/getcalr.c:192-295` | User stack walk: link register, then pairs at the frame pointer | RISC-V keeps the pair **below** its frame pointer (-16, -8), and compilers may omit it | part (305) |
| PCR in TPIDR_EL1, thread in TPIDRRO_EL0, TEB in x18 | Three registers | RISC-V has only `sscratch` for the kernel; `tp` holds the TEB in user mode and must be swapped on entry (see finding 1) | part (150) |
| `CONTROL_PC`: -4 on ARM64, -2 on ARM32 | Step back into the call | -2 with compressed instructions | no |
| `ke/arm*/services.stb`, `table.stb`; `ke/arm64/genarm64.c` | Service stubs, offsets from the C structures | Own stubs; the generator carries over and rules out drift | no |

### Boards, devices and diagnostics in the kernel

| Where | What is there | What a new processor has to do | Logged |
|---|---|---|---|
| `init/port.c:262-398, 446-459, 520` | PL011 driver at a BCM address, inside the kernel | A HAL or kdcom interface for the headless port | no |
| `ke/arm/tbarm.c:137-164, 1682-1726` | BCM2836/2711 addresses, frame-buffer range, a Cortex-A72 test | Belongs in the HAL or the loader block | no |
| `init/init.c:799-993, 1341-1367`; `ex/exinit.c:1326-1339`; `ps/psdelete.c.ntdiff`; `mm/arm64/initarm64.c:32-41` | Pi 5 traces keyed on part number 0xd0b, which is **any** Cortex-A76 | Remove, or one debug switch | no |
| `ke/procinfo.c:31-44` | ARM identification registers in a shared file | Split: shared logic, per-machine "describe caches" | no |
| `ke/arm/trap.asm:58`; `ke/kernldat.c:151` | Four processors fixed in the abort stacks and as the default | `MAXIMUM_PROCESSORS`; allocate the stacks | no |
| `io/pnpmgr/mapper.c:394`; `po/pidle.c:1095` | "No floppy drive"; "HAL has no idle handlers" | Join; better keyed on the machine than the processor | no |
| `config/arm64/initarm64.c` | Processors, frame buffer and firmware strings into the registry | The EFI display part (about half the file) carries over; only the identification does not | no |
| `inc/perf.h:132` | Cycle counter | `rdcycle` may be blocked in supervisor mode: use `rdtime` | yes (85) |

### Tests of `_ARM64_` that mean "WOW64 process whose 64-bit images lie above 4 GB"

`mm/addrsup.c:1323`, `mm/vadtree.c:580`, `mm/procsup.c:1300`. (`mm/procsup.c:25` and `944` are empty `_ARM64_` blocks: delete them.) A decision of this port, not of the processor. Any 64-bit port with x86 emulation wants the same. Not logged.

### ARM against ARM64: how much is a copy

Lines that differ, both sides counted, from `diff`:

| Nearly the same (candidates to share) | Lines | Differ |
|---|---|---|
| `ke/timindex.c`, `lpc/lpcmove.c` | 78, 70 | 0 |
| `ke/queuelock.c` | 698 | 4 |
| `ex/fmutex.c`, `kd64/kdcpuapi.c` | 215, 463 | 6 |
| `ke/callback.c`, `ke/intobj.c`, `ke/flush.c`, `ke/apcuser.c` | 237, 450, 712, 134 | 9, 14, 16, 17 |
| `ke/buserror.c`, `ke/clock.c`, `ke/mpipi.c` | 225, 340, 212 | 24, 28, 30 |
| `ke/initkr.c`, `ke/thredini.c`, `kd64/kdtrap.c`, `ex/intrlock.c` | 468, 294, 451, 209 | 36, 36, 44, 44 |
| `ke/dmpstate.c`, `ke/allproc.c`, `ke/exceptn.c` | 391, 430, 785 | 55, 115, 141 |

Really different: `trap.asm`, `trapc.c`, `callout.asm`, `miscs.asm`, `irql.asm`, all of `rtl`, the unwinders, `initarm*.c`, `miarm*.h`. Sizes: `ke` 12,900 against 11,200 lines, `rtl` 4,900 against 6,200, `mm` 4,000 against 6,000.

Source lists are one small `sources` file per component and machine (`rtl` needs five to six: `up`, `mp`, `user`, `userlib`, `boot`, `boot_dbg`). A new processor needs about fifteen.

### Alpha, MIPS and PowerPC in the tree

- XP's tree still has the Alpha kernel in `ke`, `mm`, `ex`, `ps`, `po`, `lpc` and `config` (with 64-bit `axp64` variants of the page tables and generator). It has **no** `rtl/alpha` and **no** `kd64/alpha`: those are in Windows 2000's tree. MIPS and PowerPC are gone from XP but have directories in `ke`, `mm`, `ex`, `ps`, `lpc`, `config` and `rtl` of both the Windows 2000 and NT 4 trees. Whether Windows 2000's still build was not checked. The nearest starting point for either is Windows 2000's.
- The port removed nothing of theirs. It extends the lists that name `_ALPHA_`, and **uses** `alpha/vdm.c`, `alpha/splocks.c`, `alpha/psldt.c` and `alpha/psvdm.c`, plus `amd64/wowinfo.c` and `ia64/kdcmsup.c`. Those files must keep building.
- Rot is Microsoft's: `sysptes.c`, `nbqueue.c`, `init.c` and `kddata.c` end in `#error` for Alpha, and the lock-free system PTE lists were never written for it.
- For a 32-bit port the 32-bit ARM files are the better start, since they are already the MIPS files brought to XP: software TLB, KSEG0, exception and exception-frame layout.

## What was read

**Read in full:** every added line of the 118 patches and every whole file under `inc`, `ke`, `mm`, `rtl`, `kd64`, `ex`, `ps`, `po`, `init`, `config`, `lpc`, `io`, `wmi`, `verifier`, and `makefil0`, with these exceptions:

- `ke/arm/genarm.c`: skimmed (assertions and size lines). It writes offsets from the C structures, so a mistake shows as a build error.
- Added blank lines, lone braces and comment-only lines of the patches were passed over quickly where the text is Microsoft's comment re-typed.
- The Microsoft code around the patches was read only where a finding depended on it.

**Could not be done here:** nothing was run, so no finding was reproduced. 2, 3, 5, 9 and 16 need a real board (or an ARM host) and cannot be shown in QEMU on this machine; 4 can be provoked by injecting an interrupt in the window; 1, 7 and 8 can be shown in QEMU with a small test program.
