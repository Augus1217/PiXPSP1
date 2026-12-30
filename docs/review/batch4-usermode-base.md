# Batch 4: the user-mode base (`ported/base`, the user-mode parts of `kernel/rtl`)

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 2787de2c. Nothing was built, run or changed. Everything here comes from reading.

- **CONFIRMED**: traced in the source from cause to effect.
- **PLAUSIBLE**: the code allows it, but it needs a run, or depends on what is named.
- Paths are relative to the repository. `xp:` is the XP SP1 tree `~/pixp-src/xpsp1`. Line numbers are those of the applied file.
- Left out because already recorded: everything in `GAPS.md`, `ARCH-CASES.md` and the tables of `docs/review/README.md`.
- The area is 698 files with 39,400 added lines. Not all of it was read; the last section says exactly what was and what was not. Read that section before taking "no finding" in a directory for "found right".

## The area, by directory

`.ntdiff` = an edit script (its `+` lines counted); whole = a file of the port's own (all lines counted).

| Directory | Files | Added lines | Read |
|---|---|---|---|
| `kernel/rtl` (shared with user mode) | 53 | 6,781 | the user-mode paths in full (list below); the rest was batch 1's |
| `ported/base/ntdll` | 20 | 735 | in full |
| `ported/base/win32` | 50 | 1,092 | in full, but the 23 `fusion` patches (87 lines) |
| `ported/base/subsys` | 8 | 5,390 | the 4 patches in full; the 4 file lists (5,358 lines of data) by their heads |
| `ported/base/wow64` | 61 | 2,709 | in full, but the 34 one-line `posix/` and `case/` headers and `pixp_win.h` |
| `ported/base/arm32` | 68 | 5,189 | `dll/` and `cpu/arm*`, `arm32cpu.h`, `arm32p.h` in full; `a32setup.c` in part; `cpu/glue.c`, `libc.c`, `math.c`, `a32asms.c`, `test/` not |
| `ported/base/crts` | 129 | 4,191 | setjmp/longjmp, the handlers, helpers, stack probes, `stdarg.h` in full; the C++ frame handler skimmed; floating control, the STL header patches not |
| `ported/base/crtsup`, `delayload`, `fdi` | 13 | 667 | `crtsup` and `fdi` in full; `delayload` not |
| `ported/base/ntsetup` | 49 | 5,105 | every patch in full, `pixpgrow.c` in full; `pixpsetup.c` (3,440) searched only; `pidgen/lib/shortsig` (628) not |
| `ported/base/published` | 16 | 960 | `ntarm.w`, `ntarm64.w`, `ntexapi_h.w`, `ntpsapi.w`, `nt.w`, `nx*.w`, `ntmmapi.w`, `ntdef.w`, `ntimage.w` in full; `ntrtl.w` by its added lines; `arc.w` (158) not |
| `ported/public/sdk/inc` | 65 | 529 | `winbase.h`, `crt/setjmp.h` in full; the rest (ATL, MFC, STL: 440 lines) not |
| `ported/base/fs` | 119 | 5,649 | not read: `exfat` is a file system driver of 5,200 lines; the utility patches (40 lines) not either |
| `ported/base/fsrec`, `screg`, `pnp`, `mvdm`, `eventlog`, `ntos`, `busdrv`, `inc`, `wmi`, `stublibs` | 47 | 440 | in full |

## Part A: defects

| # | Severity | State | Port | Where | What |
|---|---|---|---|---|---|
| 1 | high | CONFIRMED | both | `ported/base/ntdll/ldrinit.c:3069-3223, 3296-3322` | A DLL with thread storage that is unloaded stays in the loader's list: every thread created afterwards faults |
| 2 | medium | CONFIRMED in the source; the effect if the compiler calls the helpers | ARM32 | `ported/base/crts/crtw32/helper/arm/sdiv.asm:20`, `udiv.asm:20`, `rthelpc.c:46-66` | An integer division by zero raises nothing |
| 3 | medium | CONFIRMED | ARM32 | `ported/base/arm32/dll/thunk.c:361, 380-394` | The first thread of a native program started by an x86 program has a stack pointer that is 4 off an 8-byte boundary |
| 4 | medium | CONFIRMED (the code says so; not in `GAPS.md`) | both | `ported/base/wow64/box64/glue.c:681-760`, `ported/base/arm32/dll/thunk.c:224-290` | The registers of another x86 thread are stale or refused: x86 debuggers and garbage collectors |
| 5 | low | CONFIRMED | both | `ported/base/ntdll/ldrinit.c:3165-3199, 3334-3370` | The loader's added thread storage reads and writes other threads' TEBs unguarded |
| 6 | low | CONFIRMED | both | `ported/base/pnp/setupapi/infflist.c:176, 743`, `infopenv.c:2925`, `diutil.c:6334`, `infsdisk.c:304` | Five `case` labels for ARM without `break`: an alternate platform of ARM is taken for ARM64 |
| 7 | low | CONFIRMED | ARM64 | `ported/base/wow64/wow64/arm64/misc.c:118-122`, `wow64/init.c:1722` | The stack pointer a 32-bit creator gives a new thread is dropped |
| 8 | low | PLAUSIBLE | ARM32 | `ported/base/arm32/dll/init.c:33, 647`, `loop.c:597, 649` | The 256 KB stack of the x86 layer has no guard page, and every nested callback runs on it |
| 9 | low | CONFIRMED | ARM32 | `ported/base/ntsetup/textmode/cmdcons/bootsect.c:106` | FIXBOOT of the Recovery Console writes to disk 0, which need not be the card |
| 10 | low | PLAUSIBLE | ARM64 | `ported/base/ntsetup/textmode/kernel/spboot.c:335-362` | `BOOT.INI` is composed in 8 KB with no bound on one entry |
| 11 | low | PLAUSIBLE | ARM64 | `ported/base/wow64/box64/glue.c:626-632` | A fault address above 4 GB is cut to 32 bits before it is looked up |
| 12 | low | CONFIRMED | ARM32 | `kernel/rtl/arm/xxcaptur.asm:125` | The user-mode context restore has no code after its system call |
| 13 | low | CONFIRMED | both | `ported/base/arm32/a32setup/a32setup.c:334-376` | Removing the x86 files follows a junction into whatever it points at |
| 14 | low | CONFIRMED | ARM32 | `ported/base/arm32/dll/thunk.c:114-196, 336-399` | Thunks read the x86 program's pointers with no protection |

### 1. Thread storage of a DLL loaded later is never taken back

- **Where:** `LdrpAddDynamicTls` (the port's, 3069-3223) gives a DLL that is loaded while the process runs a thread-storage index, and puts an entry with a copy of its `IMAGE_TLS_DIRECTORY` on `LdrpTlsList` (3220). Nothing removes it: `LdrpTlsList` is named only in `ldrinit.c` (2964, 3023, 3211, 3220, 3293, 3348), and the patch to `ldrapi.c` adds only the call at 449 and the unload trace. The comment at 3060 says the spare *index* is not given back; the entry is the problem.
- **Failure:** `LoadLibrary` of a DLL with `__declspec(thread)` or `thread_local` data, `FreeLibrary`, then `CreateThread`. The new thread's `LdrpAllocateTls` walks the list and copies from `TlsEntry->Tls.StartAddressOfRawData` (3317-3321), an address in the image that is no longer mapped: an access violation in the start of every thread from then on. If another image was mapped at that address meanwhile, the thread silently gets its bytes. The same entry is left by a *failed* load: 3202-3213 puts it on the list and returns the error, after which the DLL is unmapped.
- **Who is hit:** code compiled today (the reason the feature was added: Mesa as the client driver of `opengl32`), plug-ins, codecs. XP's own loader never gave such a DLL storage, so the sequence was harmless before the port's change.
- **Also:** 16 spare indices for the life of the process; the 17th load of such a DLL fails with `STATUS_NO_MEMORY` (3102-3105). A program that loads and frees one plug-in 16 times reaches it.
- **Fix:** in the unload path (`LdrUnloadDll`, where `LdrpRecordUnloadEvent` is called at `ldrapi.c:1258`), for an entry whose `TlsIndex` is set and which was added dynamically: remove its `LDRP_TLS_ENTRY` from the list, free each thread's block, clear the slot and return the index to a free list. For the failed load, do not insert the entry (free the blocks already stored).

### 2. The 32-bit divide helpers do not test the divisor

- **Where:** `__rt_sdiv` and `__rt_udiv` are one `sdiv`/`udiv` instruction and a multiply-subtract. On ARM the instruction gives 0 for a zero divisor and does not trap. `RtlpDivideUnsigned64` with a zero divisor: `Divisor > Dividend` is false; a dividend below 2^32 does a 32-bit division (0 again); a larger one computes `Clz64(0) = 64`, shifts by up to 64 and returns a quotient of set bits. `divby0.asm` has `__helper_divide_by_0` (the undefined instruction the kernel turns into `STATUS_INTEGER_DIVIDE_BY_ZERO`, `kernel/ke/arm/trapc.c:349`), and nothing in the tree calls it. These files are the only definition of the helpers, and `ntdll` exports them (`ported/base/ntdll/armdef.src`).
- **Failure:** a division by zero in any 32-bit ARM code that divides through the helpers continues with 0 (or garbage for 64 bits) where XP raises C0000094. A program's `__except` for it never runs; a bug that would stop a program goes on with wrong numbers. The kernel's divisions go the same way.
- **Depends on:** the compiler calling the helpers for `/` and `%`. Microsoft's ARM compiler does (its own run-time's helpers test the divisor and call `__helper_divide_by_0`). If the build's compiler emits the instruction in line with its own test, only `rthelpc.c` and callers by name are affected. One look at the code of any function that divides settles it.
- **Fix:** `cbz r0, __helper_divide_by_0` at the head of `__rt_sdiv`/`__rt_udiv`; the same test of both halves in `__rt_sdiv64`/`__rt_udiv64`.

### 3. A native program started by an x86 program runs on a misaligned stack

- **Where:** `A32CreateThread` turns the x86 context of `NtCreateThread` into one of this machine. `Context.Sp = X86->Esp` (361). For a thread in a *native* process whose start is one of the two start routines of the x86 `kernel32` (kinds 1 and 2, 380-389) the value stays; only the third kind aligns it (393). The x86 `BaseInitializeContext` gives `Esp = stack base - 4` (`xp:base/win32/client/i386/context.c:104, 120`). In the new process `LdrpX86CreatorContext` (`ported/base/ntdll/ldrinit.c:75-116`) changes `Pc`, `R11`, `R12` and the Thumb bit, not `Sp`. The kernel aligns only the frame of the first APC (`kernel/ke/arm/apcuser.c:95`); the context is continued as given.
- **Failure:** every ARM program that an x86 program starts (an x86 installer that runs a native tool, an x86 file manager, an x86 shell extension host) has `sp ≡ 4 (mod 8)` in its first thread for its whole life, and so has every thread an x86 process creates in a native one. `va_arg` of a type aligned to 8 rounds the *address* up (`ported/base/crts/crtw32/h/stdarg.h:269-272`), while the caller laid the arguments out for an aligned stack: `printf("%f")`, `%I64d`, the wide inserts of `RtlFormatMessage` (`ported/base/ntos/rtl/message.c:244`) read the wrong words. Aligned NEON loads fault.
- **Fix:** `Context.Sp = X86->Esp & ~7` for all three native kinds (the x86 return-address slot means nothing to `BaseProcessStart`), or align in `LdrpX86CreatorContext`.

### 4. The registers of another x86 thread

- **ARM64, `glue.c`:** `thread_of_teb` (691-698) returns NULL for a thread of another process, and `CpuGetContext`/`CpuSetContext` then return `STATUS_NOT_IMPLEMENTED` (706, 747). For another thread of the same process they return the block as it was when the thread last left the simulation; the comment at 685-689 says the registers of a thread stopped inside translated code "are not read here yet". `CpuSetContext` writes that block, which the thread overwrites at its next exit (`box_to_context`). `CpuSuspendThread` (681) only suspends. Line 697 reads `Teb->TlsSlots` of the other thread with no protection.
- **ARM32, `thunk.c`:** `A32GetContextThread` does synchronise a thread stopped in translated code (`Arm32CpuSyncStopped`, 253-256), but returns `STATUS_NOT_SUPPORTED` for a thread of another process (245), and `A32SetContextThread` refuses a thread that is running x86 code (286).
- **Failure:** an x86 debugger cannot read or set the registers of an x86 program on either port. On ARM64, an x86 program that suspends its own threads and reads their registers gets an old stack pointer and instruction pointer: conservative garbage collectors (Boehm, the Java and .NET run-times), sampling profilers and crash reporters scan the wrong part of the stack, and a `SetThreadContext` to redirect a thread is lost.
- **Fix (ARM64):** as the 32-bit layer does: get the native context of the suspended thread, and if its program counter is in translated code map it back (`FindDynablockFromNativeAddress`, `getX64Address`, registers from x10-x17 as `CpuResetToConsistentState` does at 636-642). For another process the block has to be read with `NtReadVirtualMemory` through the TEB the caller passes. Until then the limit belongs in `GAPS.md`.

### 5-14, briefly

- **5.** `LdrpAddDynamicTls` takes each thread's TEB from `NtQueryInformationThread` and reads `Teb->ThreadLocalStoragePointer` (3186), then stores into that vector (3198), with no `try`. A thread that ends between the query and the read has had its TEB freed: an access violation inside `LdrLoadDll` with the loader lock held. And `LdrpFreeTls` (3334-3370) frees the vector without clearing the pointer, so a thread that is past `LdrShutdownThread` but not yet gone still shows its freed vector: the store at 3198 writes into freed heap. Fix: clear the pointer in `LdrpFreeTls`; a `try` around 3186-3198.
- **6.** In each of the five switches `case PROCESSOR_ARCHITECTURE_ARM:` sets the ARM name and falls into the ARM64 case, which overwrites it. A caller that names ARM as an alternate platform (`SetupSetFileQueueAlternatePlatform`, `SetupVerifyInfFile`, the "additional drivers" of a printer share) gets the `.NTARM64` decoration and the `arm64` source disks: the INF's ARM sections are not found. The native platform is not affected (it goes by the `#if` in `inf.h:559-564`). Fix: five `break` lines.
- **7.** `ThunkContext32TO64` sets `Pc`, `X0`, `X1` and zeroes the rest. `ThunkStartupContext64TO32` reads the creator's stack pointer from `X2` (`init.c:1722`), which nothing writes; Itanium's version passes it in `IntS3` (`xp:base/wow64/wow64/ia64/misc.c:152`). The thread starts at `StackBase - 4` (`glue.c:384`). `CreateThread` of the x86 `kernel32` asks for exactly that, so only a program that calls `NtCreateThread` itself with another `Esp` is hit. Fix: `Context64->X2 = Context32->Esp`.
- **8.** Each thread of an x86 process gets 256 KB for the native side, committed whole, allocated top-down next to other such stacks and the code cache, with nothing inaccessible below. A callback of win32k or an APC starts a new level of the loop on the same stack 128 bytes below the service in progress. Window procedures that nest deeply (each level holds the translator's frames and, for a file service, 800 bytes of name buffer) can run past the bottom into the neighbouring allocation, with no exception. Not shown by reading that it happens in practice. Fix: reserve more than is committed and leave the lowest page `PAGE_NOACCESS`.
- **9.** `RcArmRestoreLoader` copies to `\Device\Harddisk0\Partition1\OS\WINNT50\osloader.exe`. The port's own text setup notes that disk 0 need not be the card when another disk is found first (`spsetup.c:6305-6324`). FIXBOOT then reports a failed copy, or writes the loader to the first partition of the other disk if it has that directory. Fix: take the partition from `_CmdConsBlock->BootDevicePath` or the `SYSTEMPARTITION` variable.
- **10.** `SpArm64WriteBootIni` tests `Length < 8192 - 1024` before each selection and then `sprintf`s partition, directory, identifier and options with no limit. One selection longer than 1,024 characters writes past the pool block in text setup. The strings come from the boot variables; where those come from an existing `BOOT.INI` on the card, the file decides. Fix: `_snprintf` with what is left.
- **11.** `CpuResetToConsistentState` takes `ULongToPtr(rec->ExceptionInformation[1])` and asks whether that page is one Box64 write-protected. A write fault at an address above 4 GB (the processor's own memory is allocated from 8 GB up, `overlay/src/os/os_wine.c`) whose low half happens to be such an x86 page is "repaired" and continued with `NtContinue`: the same fault again, without end. A hang where a crash was due. Fix: refuse an address above 4 GB before the lookup.
- **12.** `RtlpRestoreContext` in user mode ends in `bl ZwContinue` and `LEAF_END`. If the service returns (a record the kernel refuses), execution runs into whatever function the linker placed next. `KiUserApcDispatcher` in the same directory shows the form: raise the status in a loop.
- **13.** `RemoveTree` recurses into every entry with the directory attribute. A junction below the x86 directory is entered, and the files of its target are deleted. Fix: for `FILE_ATTRIBUTE_REPARSE_POINT` remove the directory entry only.
- **14.** `A32Continue`, `A32RaiseException`, `A32CreateThread` and the memory services read the x86 program's context and argument pointers directly. A bad pointer faults in `arm32.dll`; the vectored handler turns that into an x86 exception at the instruction after the stub, where the x86 kernel returns `STATUS_ACCESS_VIOLATION` from the service. A program that probes with a deliberately bad pointer sees an exception instead of a status. Fix: `try`/`except` in the few thunks that dereference, returning the code.

### The product key

No code of the port in this area reads, logs or copies the product key. `pixpsetup.c` was searched for every use of the answer file, the key's value names, and its log calls: it reads only `sourcepath` of `[data]` from `$winnt$.inf` (579-612), and its log (`%SystemRoot%\pixpsetup.log`) holds statuses, device and file names. `a32setup.c`, `pixpgrow.c`, the `syssetup` and text-setup patches do not touch the answer file. What remains is XP's own behaviour, unchanged: GUI setup leaves `system32\$winnt$.inf` with the key on the installed system, readable by users. For images that are handed on, that is the file the key-stripping tool of batch 3 (finding 24) exists for. No answer file was opened for this review.

### Seen, not counted as findings

- Error returns the port turned off, each with its reason in a comment and each intended: `syssetup/oobe.c:1338` and `sysprep.c:340, 524` (the grace period of product activation, which the port does not have); `sppart3.c:2961` (`if (FALSE)` for the "system partition must be on a GPT disk" stop).
- `fdi.c`: `FDICopy` always fails. Text setup and the setup loader on ARM cannot read a cabinet; the cards hold every file expanded. A driver disk with cabinets would not work there.
- `glue.c:81-93`: the page of the system call gate stays `PAGE_EXECUTE_READWRITE`, and leaks if it is above 2 GB.
- `arm32/dll/redir.c`: the list of x86 file names is read once when a process starts. A file an x86 installer writes to `system32` under a name the x86 directory does not have goes to the native `system32`.
- `arm32/dll/init.c:467`: `Peb->Ldr = NULL` hides the native modules from the native unwinder; by design the vectored handler takes every exception first.
- `capture.asm` (ARM64, user mode) still sets `sp` before it loads the registers from a record below it. Nothing is pushed on a running user thread, so only a debug or in-page exception in those 13 instructions could overwrite the record.
- Fibers save no floating-point control word on either port (`win32/client/arm*/thunk.asm`); x86 XP does not either.

### Read closely and found right

- **ntdll:** the recursion fix in `amd64/critsect.c` (used by both ports); `ldrctx.c`; the three SP3 system-call names on all three machines; the system service stubs (no argument count: the kernel's table has it); the unload trace; the no-execute options at process start.
- **Run-time library, user mode:** `KiUserApcDispatcher`, `KiUserCallbackDispatcher`, `KiUserExceptionDispatcher`, `KiRaiseUserExceptionDispatcher` on both ports (frame layouts, the x86 hand-over on 32 bits, the WOW64 hook on ARM64); the linkage routines and their establisher frames; `RtlCaptureContext`; the long-jump path of `RtlRestoreContext` (the ten registers copied are contiguous in `CONTEXT`); both SLIST files (barrier before publication; the 43-bit address of ARM64 covers the 8 TB of user space; 32 bits compares both words under the exclusive pair); the interlocked functions (acquire/release pair plus a full barrier); both stack probes; `RtlInitializeContext`. The kernel's exit clears the Thumb bit of a restored program counter (`kernel/ke/arm/trap.asm:441`), so the raw return address a long jump stores is harmless.
- **C run-time:** `setjmp`, `_setjmpex`, `longjmp` on both ports against the two `setjmp.h` (the buffers are exactly 192 and 112 bytes; frame sizes keep the stack aligned; zero becomes one); `_CallSettingFrame`, `_UnwindNestedFrames`, `_JumpToContinuation`; `va_arg` on both ports (the compiler's own form); the shift helpers; the 64-bit conversions.
- **kernel32, basesrv:** initial contexts and fibers on both ports; the new csrss message `BasepQueryModuleData` (lengths taken from the server's copy of the message, strings copied under `try`, 0x400 bytes at most, the client impersonated); the SP3 functions; the machine test of `srvtask.c`.
- **WOW64:** the whole-address comparison of the 64-bit `kernel32` entry points; the copy of `Wow64Info` below 4 GB; `Wow64PrepareForException`; the thunk of `SystemLogicalProcessorInformation` (24- and 32-byte records, lengths, `try`); the two new process information classes; the reflector rule for `Interface` and `TypeLib`; the two corrections to Box64's division code; `rt.c`.
- **arm!32:** `Arm32SystemService` (argument offsets, the copy below the x86 stack pointer); the argument count from the stub's `ret n`; thread exit (XP's `ExitThread` leaves the stack to the kernel, `xp:base/win32/client/thread.c:898`, so the switch 512 bytes below `Esp` stays on the stack); the bounds of the redirection buffer.
- **Setup:** `pixpgrow.c` (the disk driver itself refuses a growth that would reach the next partition, `xp:drivers/storage/disk/disk.c:2925-2960`; nothing under 32 MB; it takes itself off the list); the system-partition search on MBR disks; the source device taken from the loader; the screen-clearing fix; the `SetupExecute` handling of Sysprep.
- **Headers:** `CONTEXT` is 0x390 bytes on ARM64 and 416 on ARM, as the assembler assumes; the record of nonvolatile registers (11 on ARM64) matches the funclet callers; `KUSER_SHARED_DATA` has `NXSupportPolicy` at 0x2D5 and `Cookie` at 0x330.
- **Small ones:** the exFAT recognizer; the event-log path for event 573; `RegDisablePredefinedCacheEx`; the `MAX_RESOURCES` fix of `bootvid.c`.

## Part B: portability

**The six things that would save the most work for RISC-V 64**

1. **One list of machines, not sixty.** About sixty of the patches in this area add `_ARM_`/`_ARM64_` to a chain of `#elif` that only spells a name: the platform directory, the INF decoration, the processor architecture number, the image machine. They are in `setupapi` (9 files), `syssetup` (6), `ocmanage`, `sfc`, `sxs`, `sminit.c`, `process.c`, `vdm.c`, text setup. One header with `PIXP_PLATFORM_NAME`, `_DIR`, `_INF_SUFFIX`, `_IMAGE_MACHINE`, `_PROCESSOR_ARCHITECTURE`, set once per machine, would replace them; finding 6 is what the present form costs.
2. **Name "64-bit, AMD64 shape".** Every `(defined(_AMD64_) || defined(_ARM64_))` in this area (the loader's function tables, `kernel32.src`, `ntpsapi.w`, `ntrtl.w`, `ntdef.w`, `heappage.c`) means "64-bit, unwinds by tables, not Itanium". A RISC-V port joins each one. A macro (`_WIN64_TABLE_UNWIND_` or the like) defined in `ntdef.w` makes it one line.
3. **Share the unwinder's frame, write only the code interpreter.** `exdsptch.c`, `chandler.c`, `xcptmisc.asm`, `restore.c`, `localuw.c`, the long-jump scheme and `handlers.asm` of ARM64 are AMD64's design with register names changed. For RISC-V the same files carry over; what is new is `vunwind.c` (1,325 lines on ARM64) and the format it reads, which the compiler decides.
4. **Decide the compiler before anything else in this area.** The unwind codes, `__C_specific_handler`'s scope tables, `__CxxFrameHandler3`'s `FuncInfo` with image-relative fields, `__chkstk`'s register, `_setjmpex`'s hidden frame argument, the `va_start` intrinsic, the interlocked functions by name: all are Microsoft's compiler's, and it has no RISC-V target. With clang the choice is between its MSVC-compatible C++ ABI (if it exists for the target with SEH tables) and writing table formats of the port's own. Batch 3 said the same of the build.
5. **x86 programs: an interpreter first.** Both translators are per host (Box64's ARM64 back end; Box86's ARM back end). Box64 has a RISC-V back end upstream; the port's glue (`glue.c`, `os_wine.c`) is host-neutral except for the register numbers in `CpuResetToConsistentState` (x10-x17, x26, x27) and `SEHFrameTrampoline2Args`. The interpreter (`dynarec=0`) needs none of that.
6. **Take the C string and memory routines.** ARM64 already builds the C run-time's string functions from the portable C (`string/*/arm64/sources`); a new port does the same and writes no assembler there.

`Logged` says whether `ARCH-CASES.md` has the place ("part": the subject, not this place).

### Conditionals that mean a property

| Where | What is there | The property | Logged |
|---|---|---|---|
| `ntos/rtl/message.c:238`; `crts/crtw32/h/stdarg.h:258` | `_ARM_`: a 64-bit variable argument is aligned to 8 | "32-bit machine whose calling standard aligns 64-bit arguments": MIPS and PowerPC 32 the same | yes |
| `ntdll/ldrinit.c:741, 764, 1092`; `win32/client/process.c:3363` | `_WIN64 \|\| _ARM_` | "this machine runs x86 images through a layer" | part |
| `ntdll/ldrinit.c:44-144, 1453, 1931`; `kernel/rtl/arm/trampoln.asm` | `_ARM_` for the arm!32 hand-over | "x86 layer without a second PEB/TEB": only possible on a 32-bit little-endian host; a 64-bit or big-endian port uses the WOW64 shape | part |
| `ntdll/ldrp.h:119-130`; `ntos/rtl/ldrrsrc.c:1540` | `NATIVE_PAGE_SIZE` by machine | "page size of the host against the x86 image's 4 KB": Alpha (8 KB) is Itanium's case again | no |
| `ntdll/ldrinit.c:1156` | `!_WIN64` for the no-execute policy | "has per-process no-execute options" | no |
| `ntdll/ldrinit.c:1804` | `_AMD64_` only, with a note for ARM64 | "the dispatcher uses ntdll's history table" | part |
| `kernel/rtl/ldrreloc.c:101, 458, 620` | `_ARM_` for relocation type 7 | by the *image's* machine, not the build's; RISC-V's types 5, 7, 8 clash the same way | no |
| `wow64/wow64/init.c:1371-1425, 1561, 1731, 2077`; `wow64.c:43-85` | `_ARM64_` | "64-bit DLLs are based above 4 GB" (a decision of the port; any new 64-bit port wants it) | yes |
| `wow64/whnt32/whnt32.tpl:1491`; `cgen/makefile.inc:33-53` | machine names in the thunk generator | per machine; the makefile block is a copy of AMD64's with two words changed | part |
| `ntsetup/syssetup/utils.cpp:2-22`; `oobe.c:1338`; `sysprep.c:337, 521` | `_ARM_ \|\| _ARM64_` | "the port has no product activation": a property of the product, not the processor | no |
| `ntsetup/textmode/kernel/sppart3.c:2960, 4228, 4259`; `spboot.c:288, 429`; `sputil.c:2343` | `_ARM_` / `_ARM64_` | "ARC firmware with an MBR disk" / "UEFI-style loader that reads BOOT.INI, no boot variables" | part |
| `ntos/config/cmgquota.c:96` | `_ARM_ \|\| _ARM64_` | "system hive limit of a quarter of memory" | no |
| `busdrv/pci/utils.c:3361` | `_ARM_ \|\| _ARM64_` | "the firmware's frame buffer and the xHCI are used without their PnP driver": the machine, not the processor | no |
| `wmi/dll/tracelib.h:92` | `_ARM_ \|\| _ARM64_` | "no cycle counter readable in user mode": RISC-V the same when `rdcycle` is blocked | yes |
| `published/ntexapi_h.w:2152` | `#else Fill0[5]` | "not x86: no system call code in the shared page" | no |
| `inc/kdcom.h:23` | `_ARM_` | PL011 at a board address in a shared header | no (batch 1 has the subject) |

### Assembler a new port must write

| What | ARM64 | ARM32 | Notes |
|---|---|---|---|
| `kernel/rtl/<arch>`: capture/restore, trampolines, linkage routines, SLIST, interlocked, stack probe, debug stubs, memory move | 1,807 lines in 8 files | 1,680 in 7 | `movemem` (351/609) can be C at first; SLIST and interlocked can be C over two primitives (load-reserved/store-conditional) on RISC-V, MIPS, Alpha and PowerPC alike |
| C run-time: setjmp/longjmp/unwind glue, C++ handlers, floating control, stack probe | 685 in 11 | 1,129 in 19 (with the divide and shift helpers) | a 64-bit port needs no helpers; a 32-bit one needs the 64-bit division and shifts, in C here already |
| `ntdll/<arch>/ldrthunk.asm` | 66 | 65 | three instructions and the SP3 names |
| `win32/client/<arch>/thunk.asm` | 129 | 96 (+156 interlocked exports) | fibers; `context.c` beside it is 30 added lines |
| `wow64/wow64/<arch>` | 60 asm + 155 C | - | 64-bit ports only |
| System service stubs | `kernel/ke/<arch>/services.stb` | the same | generated |

Software floating point: nothing in this area assumes it or supports it. Every context, jump buffer and fiber saves hardware floating registers; a machine without them (some MIPS, embedded PowerPC) has to visit each of the files above.

### `arm` and `arm64` files that could be one

- `ntdll/arm/ldrthunk.asm` and `arm64/ldrthunk.asm`: the same text but for register names; so are the two `ldrctx.c` patches.
- `crts/crtw32/startup/arm64/chkstk.asm` and `kernel/rtl/arm64/chkstk.asm`: the same routine twice (the second adds the kernel's empty case). One file with the `#if`.
- `crts/crtw32/misc/arm64/jmpuwind.asm` (`__C_ExecuteExceptionFilter` and the two others) and `kernel/rtl/arm64/xcptmisc.asm` (`RtlpExecuteCHandlerFunclet`): the same funclet caller four times.
- `crts/crtw32/eh/arm/handlers.asm` and `eh/arm64/handlers.asm`: the same three routines; in C over `RtlCaptureContext`, `RtlUnwind` and one small "call with these nonvolatile registers" primitive they would be one file for every machine that unwinds by tables.
- `win32/client/arm/context.c` and `arm64/context.c`; `kernel/rtl/arm/context.c` and `arm64/context.c`: differ in field names.
- `ntsetup/syssetup/ocm.c:250-265` and `ocmanage/sysocmgr/setupdat.c:156-161`: the ARM64 and ARM branches are the same lines.
- `arm32/compat/*.h` (37 one-line headers) and `wow64/box64/posix/*.h` (34): the same idea for Box86 and Box64; one directory would do.
- The four SFC lists (`arm_per.h`, `arm_wks.h`, `arm64_*.h`: 5,358 lines) are made by `tools/xpsfclist.pl` and need not be in the repository per machine.

### The unwinder and the C++ exception format

- Both unwinders interpret Microsoft's unwind codes; the frame handlers read `FuncInfo` as today's Microsoft compiler writes it (`EH_MAGIC_NUMBER3`, the `-EHs` and `noexcept` flags, image-relative `HandlerType` and catchable types on both ARM ports: `eh/frame.cpp:277-292, 504-516, 661-667`, `eh/arm/trnsctrl.cpp`). The handler is the MIPS one of the tree extended by the port, not Microsoft's AMD64 one: catch funclets are found by comparing addresses with the try map (`_CatchFrameInfo`), and state is kept in a frame-info chain per thread. It is the part of this area with the most logic of the port's own and the least that reading can vouch for.
- `_tiddata` gained `_ImageBase` and `_ThrowImageBase` (`h/mtdll.h`): private to `msvcrt.dll`, but a program linked statically against an older run-time library of the port must not be mixed with a newer DLL's handler.
- Logged: the subject, in "ARM64: the C run-time DLL and C++ exception handling" and "the filters and termination handlers of the C compiler". Not logged: that `frame.cpp` now tests `_M_ARM || _M_ARM64` on 61 lines where the property is "image-relative tables, funclets called with a register record".

### The x86 layers' assumptions about the host

| Assumption | Where | A new host |
|---|---|---|
| Little-endian, and for arm!32 a 32-bit host whose structures are laid out as x86's | `arm32/dll/arm32p.h` (the design), `loop.c` (arguments passed on as the x86 stub pushed them) | arm!32's shape exists only for a 32-bit little-endian port (MIPS LE, PowerPC LE 32); big-endian needs real thunks, which is WOW64's generator with a byte-swapping template: a project of its own |
| 4 KB pages, as x86 | `ntdll/ldrp.h`, `ldrrsrc.c`, Box64's `box64_pagesize` | Alpha's 8 KB brings back `LdrpWx86FormatVirtualImage` and the "unformatted image" paths |
| Weak ordering handled by the translator | Box64/Box86 emit barriers for `lock` only; x86's strong ordering of plain stores is not reproduced | the same exposure on every weakly ordered host; RISC-V's Ztso would remove it where present |
| Unaligned access is free | the interpreter and `emit_signal_wine.c` read `UNALIGNED` operands | traps or is slow on MIPS, older Alpha, some RISC-V |
| Host registers of the translator in the glue | `glue.c:636-644` (x10-x17, x26, x27), `SEHFrameTrampoline2Args`; `arm32/cpu/arm/stubs.S` (ARM-state code copied into memory at start) | rewritten with the back end |
| Processor features hard-coded | `glue.c:828-842` (`RtlIsProcessorFeaturePresent`) | per host; better asked of the kernel |
| The service numbers of the x86 `ntdll` equal the host kernel's | `arm32/dll/loop.c` (checked by `tools/xpsysnum.pl`) | holds while every port builds its table from the same lists |
| No x86 emulator hook in ntdll but for these two | `kernel/rtl/arm/trampoln.asm` (imports of `LdrpX86*`), `arm64/trampoln.asm` (`Wow64PrepareForException`) | a new 64-bit port copies ARM64's hook |

### Big-endian and 32-bit ports

- Byte order is assumed, never tested, in: the SLIST headers (both), `RtlInterlockedCompareExchange64`'s register pairs, `KSYSTEM_TIME`, `llcvt.c` and `rthelpc.c` (unions and shifts are neutral, the `ldrd` pairs in `sdiv64.asm` are not), the x87 80-bit conversions of `glue.c`, every structure the x86 layer shares with the kernel. Not logged (`ARCH-CASES.md` has no entry on byte order). Batch 1's advice stands: run MIPS and PowerPC little-endian.
- A 32-bit port without a 64-bit exclusive pair (MIPS32, PowerPC 32) has no `RtlInterlockedCompareExchange64`, which the heap's lock-free lists and the 32-bit SLIST need: a spin lock version, or XP's `heaplowf.c` disabled. Logged (batch 1's table cites the entry).

## What was read

**Read in full** (every added line, and the Microsoft code around it where a finding or a "found right" depended on it):

- `ported/base/ntdll`: all 20 files.
- `kernel/rtl`: `arm64/trampoln.asm`, `xcptmisc.asm`, `capture.asm`, `restore.c`, `localuw.c`, `interlck.asm`, `chkstk.asm`, `slist.asm`; `arm/trampoln.asm`, `slist.asm`, `xxcaptur.asm`; both `context.c`; the ARM64 `exdsptch.c` and `chandler.c` patches; `ldrreloc.c`. The two `vunwind.c`, the 32-bit `exdsptch.c`, `chandler.c`, `getcalr.c`, `stkwalk.c`, `xcptmisc.asm`, `movemem`, `largeint`, `debugstb` were batch 1's and were not read again.
- `ported/base/crts`: `misc/arm` and `misc/arm64` (all), `eh/arm/handlers.asm`, `eh/arm64/handlers.asm`, `eh/arm/trnsctrl.cpp`, `helper/arm` (all), both `chkstk.asm`, `h/setjmp.h`, `h/stdarg.h`, `heap/heapinit.c`, `dllstuff`.
- `ported/base/crtsup`, `fdi`, `fsrec`, `screg`, `pnp`, `mvdm`, `eventlog`, `ntos`, `busdrv`, `inc`, `wmi`: all.
- `ported/base/win32`: everything but `fusion`.
- `ported/base/subsys`: the four patches.
- `ported/base/wow64`: `wow64/` (all), `regremap`, `whnt32`, `whbase`, `tools/gennt32t`, `cgen`; `box64/glue.c`, `rt.c`, `patches/box64.patch`, `overlay/src/os/emit_signal_wine.c`, `os_wine.c`; `build/make-wow64cpu.sh` for what is compiled.
- `ported/base/arm32`: `dll/thunk.c`, `loop.c`, `init.c`, `redir.c`, `win.c`, `arm32p.h`; `cpu/arm32cpu.h`, `cpu/arm/call.S`, `stubs.S`.
- `ported/base/ntsetup`: all 36 patches; `opktools/pixpgrow/pixpgrow.c`.
- `ported/base/published`: all but `arc.w`; `ntrtl.w` by its added lines without their context.
- `ported/public/sdk/inc`: `winbase.h`, `crt/setjmp.h`.

**Skimmed** (read for shape, not line by line; a defect there would have been missed):

- `crts/crtw32/eh/frame.cpp` (the first 1,400 lines of the applied file around the 210 added lines; the rest not), `ehdata.h`, `ehstate.*`, `trnsctrl.h`, `throw.cpp`, `rtti.cpp`.
- `crts/fpw32` (floating control and rounding, `filter.c`, `ieee.c`, `trans.h`): only `fpctrl.asm` of ARM64 was looked at.
- `arm32/a32setup/a32setup.c`: the removal path and its buffers; the installation path not.
- `ntsetup/pixpsetup/pixpsetup.c`: searched for the answer file, the key, log calls, deletions and partition operations; not read as code. It is the fallback installer (`PIXPSETUP=1`), 3,440 lines.
- The four SFC file lists: generated data.

**Not read:**

- `ported/base/fs`: the exFAT driver (10 files, 5,200 lines) and the utility patches. It is a kernel driver and was not in batch 2's list either: it should be given to a reader of its own.
- `arm32/cpu/glue.c`, `libc.c`, `math.c`, `pixp_prot.h`, `compat/` (Box86's adapter, about 1,100 lines), `a32asms.c`, `test/`.
- `wow64/box64/pixp_win.h`, `posix/`, `overlay/wine/include`, `random_wine.c`, `test/`.
- `ntsetup/pidgen/lib/shortsig` (628 lines).
- `delayload/delayhlp.cpp` (155 added lines).
- `win32/fusion` (23 patches, 87 lines), `published/arc.w` (158 lines).
- The C++ library patches (`crts/crtw32/stdhpp64`, `stdcpp64`, `public/sdk/inc/crt`, ATL, MFC: about 800 lines of template and header fixes).
- Box64 and Box86 themselves (`third_party`).

**Could not be judged without running:**

- Whether the C++ exception handler is right: nested catches, rethrow, a throw from a destructor during an unwind, a long jump across C++ frames. It needs a test program per case on each port.
- Finding 2: one disassembly of a function that divides says whether the helpers are called.
- Finding 3: `printf("%f")` in a native console program started from an x86 one shows it at once.
- Finding 1: a test DLL with one `__declspec(thread)` variable, loaded, freed, then `CreateThread`.
- Finding 8: how deep callbacks nest in practice, and how much native stack a level takes with the translator on and off.
- Findings 4 and 11, and everything about ordering in the translators: only on a board, not in QEMU on an x86 host.
- The floating-point control functions and the x87 state of the two x86 layers: a numerical test suite.
