# Batch 5a: windows, com, multimedia, shell, enduser, printscan, sdktools, public

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 898b74f9. Nothing was built, run or changed. Everything here comes from reading.

- **CONFIRMED**: traced in the source from cause to effect.
- **PLAUSIBLE**: the code allows it, but it needs a run, or depends on what is named.
- Paths are relative to the repository. `xp:` is the XP SP1 tree `~/pixp-src/xpsp1`. Line numbers are those of the applied file.
- Left out because already recorded: everything in `GAPS.md`, `ARCH-CASES.md` and the tables of `docs/review/README.md`.
- The area is 1,187 files: 853 edit scripts with 20,566 added lines, and 334 whole files with 99,403 lines. **It was not all read.** About 58,000 lines of the whole files are two reconstructions that were only sampled (the COM+ DLLs, the GDI+ printer drivers and its Uniscribe). The last section says exactly what was read; read it before taking "no finding" in a directory for "found right". One reader did this batch: a second session for the GDI+ part could not be started from here.

## The area, by directory

`.ntdiff` = an edit script (its `+` lines counted); whole = a file of the port's own (all lines counted).

| Directory | Edit scripts | Added lines | Whole files | Lines | Read |
|---|---|---|---|---|---|
| `ported/windows/core` (win32k, GDI, USER, console, WOW64 thunks) | 43 | 610 | 10 | 244 | in full |
| `ported/windows/advcore/gdiplus` | 22 | 1,870 | 31 | 17,797 | the small patches in full; `driverprint.cpp.ntdiff` (1,789) and the 31 whole files sampled (see the end) |
| `ported/windows` other (duser, ctf, oleacc, richedit, apphelp, feime) | 25 | 246 | 0 | 0 | in full (oleacc's 180 lines are `typename` and `&Class::member`) |
| `ported/com/rpc`, `com/ole32`, `com/inc` | 62 | 692 | 12 | 10,797 | patches in full; `armargs.cxx`, `arm64args.cxx`, `syssd.cxx` in full; the six assembler files in full but for their tables |
| `ported/com/complus` | 24 | 334 | 146 | 40,774 | patches in full; whole files sampled (see the end) |
| `ported/multimedia` | 86 | 794 | 53 | 13,519 | patches in full; `pixpd3d` (3,826), the MPEG codec (2,350), `ddhel.c`, `helblt.c`, `quartz.cpp`, `xpsync.c`, `xpprintf.c` in full; `junction.c`, `xpcrt.c`, `teximage.cpp` in part; the rest of `d3dx8` not |
| `ported/shell` | 109 | 410 | 16 | 1,776 | patches in full; `zip.cpp`, `zip.h`, `sp3.cpp` in full; `zipfldr.cpp` in part |
| `ported/enduser` | 311 | 14,834 | 10 | 829 | see below |
| `ported/printscan` | 14 | 67 | 1 | 205 | in full |
| `ported/sdktools` | 60 | 102 | 55 | 13,462 | patches in full; `pixpdisk.c` in full but its painting; `pixpperf.c`, `pixpcat.c`, `myfault` in full; `pixpvmt.c`, `pixptemp.c` in part; the test programs (5,500 lines) not |
| `ported/public` | 97 | 607 | 0 | 0 | in full |

**What the 51,000 lines of `ported/com` are.** None is generated and none is taken from another project.

- 40,774 lines are COM+ DLLs **the port wrote from the x86 binaries of the XP SP1 CD**, because no tree has their source: the event system `es.dll` (`complus/es`, 21,600 lines), the partition and pool activators `colbact.dll` (4,600), the Simple Tables of `clbcatq.dll` (`sdtfst`, `sdtclb`, `sdtfxd`, `sltshp`, `stdispenser`, 5,500), the error log and stack walk of `util.lib` (2,200), `comsvcs.dll` (its DLL entry and registration only), `comres`, the interface files of `catinc` (written from type libraries and vtables), and `MfcSubs.dll`. The collection templates of `es/mfstempl.h` and the five `mfcsubs/*.cpp` are MFC 4.2's text (Visual C++ 6), the latter as edit scripts against it.
- 9,915 lines are assembler the port wrote: `rpc/ndr20/arm`, `arm64` (stubless methods, `Invoke`, delegation forwarders) and `ole32/com/txf/callframe/arm`, `arm64` (interceptor and forwarder methods). About 9,300 of them are one macro call a method (3 to 1023 of each vtable), written out because the assembler has no counter for a label.
- 882 lines are C++ of the port: `armargs.cxx`, `arm64args.cxx`, `ole32/com/util/syssd.cxx`.

**What the 14,834 added lines of `ported/enduser` are.** 13,980 of them are two export lists, `mfc42/arm64/mfc42.def` and `mfc42u.def`: the 6,990 names of MFC 4.2's ordinals in the decoration of a 64-bit compiler, made by `tools\mfcdef64.pl` from the x86 list and the objects (generated; their first and middle were looked at, no more). 675 lines are in 285 files of `mfc42/src` (the MFC source of Visual C++ 6): `DWORD_PTR`, `INT_PTR`, `LONG_PTR`, `GetWindowLongPtr` for 64 bits, `&Class::member`, and the Automation call for ARM and ARM64 (finding 9). The ten largest were read (`oledisp1.cpp`, `dispimpl.h`, `oledlgs1.cpp`, `dumpstak.cpp`, `inet.cpp`, `dbrfx.cpp`, `filecore.cpp`, `wincore.cpp`, both `.def` of `src`); the other 275, of one to six lines each, were not. 98 lines give `odbc32.cpp` the 64-bit prototypes and SP3's `DllBidEntryPoint`. The rest (speech, itss, hhctrl, troubleshoot, 80 lines) is compiler syntax.

## Part A: defects

| # | Severity | State | Port | Where | What |
|---|---|---|---|---|---|
| 1 | high | CONFIRMED | both | `sdktools/pixpdisk/pixpdisk.c` 1534, 1819, 2103-2370, 2496 | Disk Management acts on the scan of the last Refresh: a disk exchanged since, or a table changed by another tool, is overwritten |
| 2 | medium | CONFIRMED | both | `pixpdisk.c` 2130-2134 | New Partition on a disk "without partition table" writes a new MBR with no question |
| 3 | medium | CONFIRMED | both | `pixpdisk.c` 1819 (`Transfer`), 2421 | A backup reads mounted volumes, the running system's too, with no lock, flush or warning |
| 4 | medium | CONFIRMED | both | `multimedia/directx/dxg/swrast/pixpd3d/main.cpp:60` | The Direct3D device's one OpenGL context stays with the first thread: a program that draws from another thread draws nothing |
| 5 | medium | CONFIRMED | ARM64 | `multimedia/opengl/mesa/compat/xpcrt.c:246` | Mesa's `stdout` and `stderr` are computed with a `FILE` of 32 bytes; it is 48 on a 64-bit machine |
| 6 | medium | CONFIRMED | both | `shell/ext/zipfldr/zip.cpp` 75, 356 | No check for more than 65,535 entries: a large tree is zipped "successfully" into an archive that lists a part of it |
| 7 | medium | PLAUSIBLE | both | `com/complus/es/espartitionutil.cpp` 12-45, `subscription.cpp:1125` | COM+ Events builds its keys with `wcscat` into 117 characters from fields nobody measures |
| 8 | low | CONFIRMED | both | `pixpdisk.c` 2206-2256, 2560, 644-737 | Delete takes the drive letter away before the table is written; a restore locks at most 8 volumes; a layout that cannot be read is shown as "No partition table" |
| 9 | low | PLAUSIBLE | ARM64, ARM | `enduser/mfc42/src/oledisp1.cpp` 698-701, 641-655; `arm64/olecall_.asm` | MFC Automation: a `VARIANT` result is passed in x8; floating arguments past the registers land in the register image on 32 bits |
| 10 | low | PLAUSIBLE | ARM | `com/rpc/ndr20/arm/armargs.cxx`; `asyncu.cxx` 1123, 1448; `async.cxx:638`; `txf/callframe/interceptor.cpp:1579` | The argument remapping for 64-bit and floating arguments serves object proxies and synchronous stubs only |
| 11 | low | CONFIRMED | ARM64 | `public/sdk/inc/windows.h:111`, `multimedia/dshow/vidctl/atl/atlconv.h:50` | An ARM64 compile without `-D_ARM64_` is given `_AMD64_` |
| 12 | low | PLAUSIBLE | ARM | `windows/advcore/gdiplus/engine/fondrv/tt/ttfd/fdfc.c:1738`, `fd.h:44` | GDI+'s TrueType driver: the float branch names ARM64 and not ARM; `lFFF` has no body there |
| 13 | low | CONFIRMED | both | `pixpd3d/state.cpp:323` | The table of 64 shader programs starts again when full: the programs are never deleted |
| 14 | low | CONFIRMED | both | `multimedia/directx/dxg/dd/ddraw/main/ddraw.c:751` | `CheckFullscreen` releases the semaphore of the program it found |
| 15 | low | CONFIRMED | both | `zip.cpp` 24-29, 245-319; `zipfldr.cpp` 103-176 | Archives over 2 GB fail on a negative seek; a path part `..` is extracted one level up when dragged; output is not held to the stated size |
| 16 | low | CONFIRMED | both | `gdiplus/engine/text/uniscribe/familyfallback.cpp` 251-290 | `Plane26` in the registry writes past the table of 16 fallback fonts |
| 17 | low | CONFIRMED | both | `pixpd3d/dx7.cpp` 67, 111; `surface.cpp`, `context.cpp` | A depth surface that is none keeps its reference; the device's lists have no lock |
| 18 | low | CONFIRMED | both | `multimedia/dshow/filters/mpeg1/codec/mpgaudio.cpp:274` | MPEG audio whose frames differ from the stream's header plays silence |
| 19 | low | PLAUSIBLE | both | `mesa/compat/xpsync.c` 278-281 | A shared slim lock is an exclusive spin lock: a thread that takes it twice waits for itself |
| 20 | low | CONFIRMED | both | `quartz.cpp` header, `ndr20/arm/stubless.asm` header, `localspl/ppcache.c:22` | Three comments say what is no longer so |

### 1. Disk Management writes by what it last saw

- **Where:** `ScanDisks` (644) fills `Disks[]` and each disk's `Layout`; it runs at start, at Refresh and after an operation. Nothing else runs it: there is no `WM_DEVICECHANGE` and no timer. `WriteLayout` (1534) sends `Disk->Layout`, the copy of that scan with one entry changed, as the whole table (`IOCTL_DISK_SET_DRIVE_LAYOUT_EX`) to `\\.\PhysicalDrive<Number>`. `StartRestore` (2496) takes the number, offset, size and name for its question from the same scan, and `Transfer` (1819) opens the disk by that number.
- **Failure, a disk exchanged:** the program is open; a USB stick is taken out and another put in, or two are plugged in the other order. The numbers now name other disks. "Write the image onto Disk 1 (the name of the old one)?" is answered yes and the image goes onto whatever is Disk 1 now. The size check is the old disk's. The same holds for New, Delete and Mark Active: the old disk's table is written onto the new disk.
- **Failure, a table changed:** `diskpart` (on every card) or a second instance of the program changes the table. The next New, Delete or Mark Active here writes the stale table back: a partition deleted there is back, one made there is gone, and the volume on it with its data is no longer reachable.
- **Fix:** before every change read the disk again (size, MBR signature, model, the layout bytes) and compare with what the window shows; on a difference refresh and say so instead of writing. Handle `WM_DEVICECHANGE` by a refresh when idle. Open the disk once per operation and keep the handle from the comparison to the write.

### 2. New Partition initializes a disk without asking

- **Where:** `NewPartition` (2103). For `PARTITION_STYLE_RAW` it calls `InitializeDisk` (2133: `IOCTL_DISK_CREATE_DISK`, a new MBR in sector 0) straight after the size dialog. The Initialize button asks first (2817: "If it held data in a form Windows does not know, that data is lost"); every other destructive path asks with "EVERYTHING ... WILL BE LOST". This one has no question at all, and its dialog says "A primary partition in the free space of disk N".
- **Failure:** a disk that holds data without an MBR (a file system on the whole device, an encrypted volume, a member of an array, a foreign label) is drawn as one block of free space. New Partition with the default "format" writes sector 0 and formats the whole disk.
- **Fix:** the question of the Initialize button before `InitializeDisk` here too, with the model and size of the disk.

### 3. A backup of a volume in use

- **Where:** `StartBackup` (2421) and `Transfer` (1819). The source is read through the physical disk a megabyte at a time. Volumes are locked and dismounted for a restore only (1867, `if (Restore)`).
- **Failure:** the image of a mounted NTFS or FAT volume is taken while its file system writes: files changed during the minutes of the read are torn, the log and the bitmap disagree. The header of the file offers exactly this for the running system ("can be read into an image"). Restored, such an image needs `chkdsk` at best and does not start at worst, and nothing told the user.
- **Fix:** for volumes other than the system's, lock (or at least flush and lock for the read) as the restore does, and fail with a clear message when in use. For the system volume: flush (`FlushFileBuffers` on the volume), say in the result and the log that the image was taken of a running system, and consider refusing unless a check box says so.

### 4. One OpenGL context, one thread

- **Where:** `GlStart` (main.cpp:55-61) returns `wglGetCurrentContext() == g_Rc || wglMakeCurrent(g_Dc, g_Rc)`. The context is made current in the thread of the first call and is never released (`wglMakeCurrent(NULL, NULL)` is in `GlStop` and one failure path only). `opengl32`'s `wglMakeCurrent` refuses a context that is current in another thread. Every callback starts with `GlStart` and gives up when it fails: `PixpDrawPrimitives2` returns `D3DHAL_CONTEXT_BAD`, the Direct3D 7 callbacks likewise, `SurfForget` skips `glDeleteTextures`.
- **Failure:** a program that creates its device in one thread and draws or presents in another shows nothing (no error the program expects); two devices in two threads: the second draws nothing. Programs with a render thread and DirectShow renderers do this.
- **Fix:** hand the context over: a lock around each callback, and when the calling thread is not the owner, have the owner release it (or release at the end of every callback, which costs two calls each). Without the lock the globals of finding 17 are unsafe too.

### 5. Mesa's standard streams on ARM64

- **Where:** `void * __cdecl __acrt_iob_func(unsigned Index) { return _iob + 32 * Index; }` with the comment "msvcrt.dll, whose FILE is 32 bytes". `struct _iobuf` has three pointers and five ints: 32 bytes on a 32-bit machine, 48 on ARM64. The file is compiled for both (`xpsync.c` beside it has `_WIN64` parts).
- **Failure:** on ARM64 `stdout` is the address of `stdin`'s sixth field and `stderr` is 16 bytes into `stdout`. Whenever Mesa prints (a shader that does not compile, a warning, any `MESA_DEBUG` output, `os_log_message` in a console program) `fprintf` runs on a structure made of another's fields: a write through a wrong buffer pointer, or a fault, inside every OpenGL program and through `pixpd3d8.dll` every Direct3D one. How often Mesa prints in normal use was not measured.
- **Fix:** `_iob + (sizeof(void *) == 8 ? 48 : 32) * Index`, or declare the structure and index the array.

### 6. Compressed folders and 65,535 entries

- **Where:** `ZipWriter::Finish` writes `(WORD)_n` as the count (356). `ZipFile::Open` reads the count as 16 bits and allocates that many entries (75); it does not know the Zip64 marker.
- **Failure:** "Send to compressed folder" on a tree of 65,536 files or more ends without error; the archive's directory says the count modulo 65,536 and every reader lists that many. The user, told nothing, deletes the originals. Adding one file to a larger archive made elsewhere rewrites it (`ZipAddPaths`, `MoveFileEx` over the original) without the entries beyond the count.
- **Fix:** fail with `ERROR_NOT_SUPPORTED` in `Push` at 65,535 entries and in `Open` when the count is 0xFFFF or the central directory holds more records than the count.

### 7. The keys of COM+ Events

- **Where:** `EsMakePartitionedID` and `EsMakePartitionedIDFromFields` write "ID-PARTITION-APPLICATION" with `wcscat` and no length; the buffers are `ES_PARTITIONED_ID_CCH` (117) or 118 characters, on the stack in `subscription2.cpp` 31, 181, 323, `eventsystem2.cpp:649`, `service.cpp:427`, `notify.cpp:315`, `agent.cpp` 1210, and the member `m_szKey`. `CEventSubscription::put_SubscriberPartitionID` (subscription.cpp:1125) and the application ID store whatever string they are given and call it at once. `agent.cpp:1598-1611` appends the same partition string to `szMoniker[256]`; its check (`CLSIDFromString`) accepts a ProgID of any length.
- **Confirmed:** in the process that sets the property, a partition ID longer than about 40 characters overruns `m_szKey` inside the object.
- **Depends on:** whether the service side (`es.dll` in the LocalSystem service, the store of tier 2) receives the fields of a caller unchecked. The store functions build the key the same way before anything else is done with the fields; the path from `IEventSystem::Store` to them was not traced to its end. If it is open, any user who may store a subscription overruns a stack buffer of a system service. The original `es.dll` may well have the same code; that does not make it right.
- **Fix:** one bounded builder: each part at most 38 characters and a GUID string, else `E_INVALIDARG`; `put_SubscriberPartitionID` and `put_SubscriberApplicationID` validate as `put_SubscriberCLSID` does.

### 8-20, briefly

- **8, Disk Management, three smaller things.** `DeletePartition` deletes the mount point (2236) before `WriteLayout`; when the write fails the partition is still there and its letter is gone for good (the mount manager remembers). Do it after. A partition whose volume was not found (`Volume[0] == 0`) is deleted with no lock at all. `StartRestore` copies at most eight volume names (2560); a ninth volume of the target disk stays mounted while the disk is overwritten: refuse instead. `ScanDisks` gives the layout 128 entries; a failure of the query (a read error, more than 31 logical drives) leaves `Layout` NULL and the disk is "No partition table" with Initialize offered. Tell the two apart. Also: no limit of 2^32 sectors for an MBR partition (PLAUSIBLE, depends on what XP reports for larger disks).
- **9, MFC Automation.** On ARM64 the port passes the hidden pointer of a `CY` result after `this` (x1) and that of a `VARIANT` result in x8 (`oledisp1.cpp:698-701`). Microsoft's C++ returns every structure of an instance method through a hidden argument after `this`; for AArch64 clang's `MicrosoftCXXABI::classifyReturnType` says so in as many words. If the build's compiler does the same, a dispatch-map method that returns `VARIANT` takes its first argument for the result address. One compile of `struct S { VARIANT f(int); }` settles it. On 32 bits, a double or float that finds no VFP register is written at `pStack` (649-655, 836-840) even while `pStack` is inside the image of r0-r3: only with more than 8 doubles or 16 floats.
- **10, NDR on 32-bit ARM.** `NdrpArmClientArgs` is called from `ObjectStublessClient` alone (`arm/stblsclt.cxx:2207`), `NdrpArmServerArgs` from `NdrStubCall2` alone (`srvcall.cxx:1400`). Not served: plain RPC client stubs (`NdrClientCall2` takes the address of the first argument as the list; `cltcall.cxx` has no ARM case), the asynchronous calls (`asyncu.cxx`, `async.cxx` call `Invoke` with the format's block), the interceptors of `txf/callframe` (`&This` of a variadic method as the list: the caller is not variadic, so floats are in VFP registers and are not in it; `GAPS.md` has this for ARM64 only), `-Oi` procedures. Inside the map: a union with a 64-bit member by value, a structure of floats (VFP registers), a user-marshalled type of 8 bytes that is not aligned to 8. XP's own interfaces with such arguments are few (`faxrpc.idl`; the object interfaces are served). `callframe/arm/forwardarm.asm` does not keep d0-d7 over its C++ call; ARM64's does.
- **11.** `tools/arm64sweep.pl` put `|| defined(_M_ARM64)` into the line that *defines* `_AMD64_` from the compiler's macro. The build passes `-D_ARM64_`, so nothing happens today; a source compiled without it gets AMD64's `CONTEXT` and structures silently. No line defines `_ARM_` or `_ARM64_` from `_M_ARM`, `_M_ARM64`. Give each its own line and restore AMD64's.
- **12.** `fdfc.c:1738` is `#if AMD64 || ARM64 || IA64 ... #elif _X86_ ... #endif`: on 32-bit ARM `lFFF` has no statement, and `fd.h:44` leaves `vLToE` to `gdistubs.c`, which defines it under `_X86_` only. `windows/core/ntgdi/fondrv/tt/ttfd/fdfc.c`, the same file for GDI, has `_ARM_`. If the compile passes (`BUILD-STATUS.txt` says `ttfd.lib` is made), the font transform of GDI+ text (`pfc->xfm`) is whatever r0 held. Depends on the compiler accepting a function without a return.
- **13.** `ProgramFor`: at 64 entries `g_ProgramCount = 0`; the old programs stay in OpenGL, every combination is compiled again, and `StateForgetShader` no longer finds those above the new count. A program that does not compile or link is cached as if it did. A game with more than 64 combinations of stage states stutters and grows.
- **14.** `CheckFullscreen` waits on the semaphore and then calls `ReleaseSemaphore` whether the wait succeeded or timed out. After the first call the full-screen program's semaphore has a count of 1 and every later call says "nobody has the screen". `h` is not checked.
- **15, compressed folders, three smaller things.** `SetFilePointer(h, off, NULL, ...)` takes offsets of 2 GB and more as negative: such archives cannot be opened, and writing past 2 GB fails in `AddFile` (the archive is abandoned, nothing is lost); `zip.h` says 4 GB. Three `r.offset = SetFilePointer(...)` are unchecked. `ListChildren` lists a path part `..` as a folder, and `ExtractItem` (169-176) joins it to the temporary directory without `SafeName`: dragging that item out writes its files into `%TEMP%`. "Extract All" goes through `SafeName` and is right. `Extract` inflates until the stream ends, not until `e->size`: a small archive can fill the disk before the CRC fails.
- **16.** `plane = (digit - '0') * 10 + (valueName[6] - '0') - 1` for "Plane" plus two digits, the first 1-9 and the second 0-6: "Plane26" gives 25 and `SurrogateFontsTable[25]` is written; the table has 16. The value is in HKLM, so an administrator's typing error, not an attack. `familyName[32]` may come back without a terminator, and a longer value ends the enumeration.
- **17.** `Dx7ContextCreate` and `Dx7SetRenderTarget` count a reference on `Zb` even when `CtxNew` did not take it as a depth buffer; it is never dropped. `g_Dd`, `g_Contexts`, `g_Programs` and the state cache have no lock; Direct3D 8 serialises per device, not per process.
- **18.** `DeliverSound` drops a frame whose rate or channel count differs from the media type and counts it. An MP3 in an AVI with a wrong header, or a stream that changes between mono and stereo, is silent with no error.
- **19.** `AcquireSRWLockShared` is the exclusive spin lock. Two readers exclude each other (said in the file); a thread that takes the shared lock twice, which a real slim lock allows, spins for ever. Whether Mesa does was not searched.
- **20.** `quartz.cpp`'s header says the MPEG codecs are in no tree and "a graph for such a file stops where its decoder is missing": `mpgcodec.ax` exists. `ndr20/arm/stubless.asm`'s header says an interface with a float or 64-bit argument "is not served yet": `armargs.cxx` serves it. `ppcache.c` says its functions are "for server handles": `ValidateSpoolHandle`'s second argument is what is refused, so they are for printer handles.

### Seen, not counted as findings

- `sdktools/myfault/driver`: the device has the default security and its request is `FILE_ANY_ACCESS`; any user could stop the system while the driver is loaded. It is loaded only by the program, which stops the system at once.
- `mfc42/src/oledlgs1.cpp`: the 64-bit cookie table of OLE items never forgets an item (said in the file).
- `mfcsubs/strcore.cpp`: when `new` fails, the callers copy into the shared empty string, "as the image does".
- `HelDescribeSurface` reads `pJunc->dwAllBits` before it tests `pJunc`; the depths that reach it always have a table.
- `mpglavc.c`: a picture larger than the negotiated one is cut (`min`), a different chroma format is dropped: both silent.
- `osfsvr.cxx:7813`, the verification trailer: fields are compared in the byte order of this machine (Part B).

### Read closely and found right

- **The transforms of `DC_ATTR` in the x86 form** (`ntgdi/inc/hmgshare.h` 223-395, `gre/dcobj.hxx`, `xformgdi.cxx`, `client/cfont.c`, `fareast.c`, `csxobj.cxx`): both conversions checked against `xp:windows/core/ntgdi/math/daytona/i386/efloat.hxx` (1 is 0x40000000 with exponent 2; -1 is 0xC0000000 with exponent 2, as `bIsNeg1` has it). All ten copies to the user-mode transforms in `xformgdi.cxx` go through `vCopyMatrixToUser`; a search of the XP tree finds no other reader or writer of these fields.
- **win32k's USER patches**: the x86 tag of a process on 32-bit ARM (`queue.c:5117`, the header read under `try`), the hook rules (`hooks.c`), the layout DLL's header by its magic (`kbdlyout.c`), `MapKernelClientFnToClientFn` (WOW64 only), the service stubs and tables.
- **RPC**: the verification trailer parser (every command bounded, `UNALIGNED`, ends), strict context handles (`scontext.cxx`), `RestrictRemoteClients`, `InqClientProcess`.
- **NDR**: `NdrpArmMapArgs` against the procedure call standard (alignment of 64-bit arguments, the split between r3 and the stack only while the stack is empty, VFP back-filling, buffer sizes `2 * StackSize + 32`); `arm64args.cxx` and both layouts of the header's extensions; the frames of `Invoke`, `InvokeFp`, `ObjectStubless`, `NdrpArm64Call`, the forwarders.
- **The thunks** of ATL (`atlbase.h`, `atlwin.h`, `atlwin21.h`) and of `thunkproc.h`: the literal offsets of ARM64 (16 and 20 against a structure packed to 4) and of the ARM-state pair. `setjmp.h` (28 ints and 24 quadwords equal the structures), `stdarg.h`.
- **Themes over WOW64**: `lpcthemes.h`, `parser.h` (a `ULONGLONG` aligns to 8 in x86 code too), `loader.cpp`'s parent index with an alignment of 8.
- **`pixpd3d`**: the DXT decoder, the texture blit's clipping, the pixel shader translator's buffers (64, 512, 700, 160 against what is written; 1,000 free of 32,768 before each `Put`), the unregistering from `ddraw.dll` at unload, the lifetime of DirectDraw's surfaces by `Refs`.
- **The DirectDraw HEL**: source rectangle checked, every piece clipped to both the full rectangle and the surface, the overlapping copy, the stretch maps, colour key masks, the allocation header, the lock records.
- **The MPEG codec**: `MpgPacketPayload`, the output size check and `min(picture, target)`, the clip table's range (-278 to 535 plus 384 in 1,024), the padded copy of the input, the parser made anew at a flush.
- **`zip.cpp`**: the end record search, the central directory walk, `SafeName`, the CRC, the temporary file and replace.
- **`pixpdisk.c`**: the free-space computation, the exclusion of the Windows and start volumes on every changing path, the size check of a restore, "image on its own source", the 4 GB check for FAT, the messages after a cancel, the buffers of the log.
- **`ppcache.c`** (references and token balanced on every path), `sp3.cpp`, `pixpperf.c` (buffer protocol, 8-byte rounding), `pixpcat.c`, `xpprintf.c` (format rewriting), `xpsync.c`'s condition variable (a stolen wake leaves the counts right), `teximage.cpp`'s DIB parser.
- `mix.cpp`'s `MixAddSaturate`, `apphelp/check.c`, the console's `precomp.h`, `class.cxx`'s image type by the header's magic.

## Part B: portability

A new processor meets three kinds of thing here: lists of processors that mean a property, code the port wrote per machine, and formats tied to x86.

### Conditionals that mean a property

| Where | Written as | Means | In `ARCH-CASES.md` |
|---|---|---|---|
| `ntgdi/gre/engine.hxx`, `trig.cxx`, `xformobj.cxx`, `xformgdi.cxx`, `client/csxobj.*`, `fondrv/*/fd.h`, `service.h`, `xform.h`, `cvt.h`, `fdfc.c`, `public/internal/windows/inc/ntgdistr.h` (14 files) | `_AMD64_ \|\| _IA64_ \|\| _ARM_ \|\| _ARM64_ \|\| BUILD_WOW6432` | "EFLOAT is the machine's float", i.e. not x86 | the pattern yes, the files not |
| `ntgdi/inc/hmgshare.h:238` | `_ARM_` | "this kernel serves x86 programs whose gdi32 reads `DC_ATTR`" | yes |
| `ntuser/kernel/queue.c`, `hooks.c`, `winable.c`, `libmgmt.c` | `_WIN64 \|\| _ARM_` | "has an x86 layer" | yes |
| `ntuser/kernel/ntstubs.c`, `userk.h` (19 places); `public/sdk/inc/stralign.h`, `align.h` | `_X86_ \|\| _ARM_` | "unaligned access allowed" | yes |
| `UNALIGNED` in `gdiplus/.../spng*.h`, `otls/common.h`, `ttfacc1/typedefs.h`, `ddk/inc/ndis.h`, `minitape.h`, `midl/codegen/frmtstr.hxx` | a list without `_M_ARM` | "the compiler must be told" | the class yes |
| `rpc/ndr20/interp.h`, `inc/ndrshared/ndrmisc.h`, `factory.cxx`, `ndrpall.h` | `_IA64_ \|\| _AMD64_ \|\| _ARM64_` and `... \|\| _ARM_` | 64-bit register; "stubless vtable of 1024 in assembler" | yes |
| `ndr20/srvcall.cxx`, `async*.cxx`, `mulsyntx.cxx`, `cltcall.cxx`, `ndr64/*` | `_IA64_ \|\| _ARM64_` | "`Invoke` takes a float mask; floats through `...` are doubles" | yes |
| `shell32/cpnamespc.cpp`, `shgina/dllreg.cpp`, `gina/systemsettings.cpp` | `_X86_ \|\| _ARM_ \|\| _ARM64_` | "a desktop edition" | yes |
| `shell32/mtptarun2.cpp`, `shhwdtct/vol.cpp` (`AutoRun.<arch>`), `comctl32/v6/cutils.c` (`CC_SIDEBYSIDE`), `splsetup/util.c` + `splsetup.h` (platform tables), `inetsrv/genutil.cxx` | a branch a machine | names | AutoRun and splsetup yes; `CC_SIDEBYSIDE` no |
| `public/sdk/inc/rpc.h`, `rpcndr.h`, `rpcproxy.h`, `windows.h`, `esent.h`, `byteordr.hxx`, `crt/excpt.h`, `ndr64types.h`; `*_i.c`, `*_p.c`, `*_c.c`, `*_s.c` (26 files) | `_M_IA64 \|\| _M_AMD64 \|\| _M_ARM64` | "64-bit" | yes (the sweep) |
| `public/internal/net/inc/nameser.h` | `i386 \|\| _AMD64_ \|\| _ARM64_ \|\| _IA64_` | "little-endian" | no |
| `duser/.../debugcore.cpp`, `ole32/common/stackwlk.cxx`, `dcomrem/excepn.cxx`, `class/alocdbg.cxx`, `mfc42/src/dumpstak.cpp`, `imagehlp/symbols.c`, `userdump.c`, `minidump/*` | a branch a machine, `#error` otherwise | the machine type and the three registers of a stack walk | no (they stop the compile, so they are found) |
| `sdktools/debuggers/published/ntdbg.w` | `_ARM_ \|\| _ARM64_` | the debugger's control report | no |

A RISC-V 64 port needs a decision at each: most take the 64-bit, float, aligned-access-allowed side; `_WIN64` would be the better test wherever the list is "IA64, AMD64, ARM64".

### Code the port wrote per machine

| What | Files | Lines of real code | For RISC-V 64 |
|---|---|---|---|
| NDR stubless methods, `Invoke`, forwarders | `rpc/ndr20/arm64/*.asm`, `arm64args.cxx`, `stblsclt.cxx` | about 250 | new assembler; `arm64args.cxx`'s scheme (integer and floating registers counted apart, a mask from the header) fits RISC-V's convention with a0-a7 and fa0-fa7. The mask covers eight arguments; MIDL writes it for IA64 only, so `make-xpmidl.sh`'s `filecls.cxx` needs the new machine |
| COM interceptors and forwarders | `ole32/com/txf/callframe/arm64/methods.asm`, `forwarder.cpp`, `interceptor.cpp`, `stublessclient.cpp` | about 120 | new assembler; the floating registers are not carried on any port |
| MFC's `_AfxDispatchCall` and `PushStackArgs` | `mfc42/arm64/olecall_.asm`, `oledisp1.cpp`, `dispimpl.h` | about 150 | a third branch; the ARM64 one is the model. The export list needs `mfcdef64.pl` for the new decoration (the same as any 64-bit Microsoft-style compiler's, if that is the compiler) |
| Thunks made at run time | `atl30/atlbase.h`, `atl21/atlwin.h`, `atlwin21.h`, `atl30/atlcom.h`, `dshow/filters/image2/ap/thunkproc.h` | 5 structures | two loads and a jump each; needs executable data pages, which the port allows |
| `setjmp.h`, `stdarg.h`, `math.h`, `excpt.h`, `mfc42/afxv_cpu.h` | `public/sdk/inc/crt` | 100 | a branch each |
| win32k's service stubs and tables | `windows/core/kmode/<arch>/*.stb`, `umode/<arch>/sources`, `win32k.src` | 130 | a copy with the trap instruction and the register of the service number; the compiler helpers `win32k.src` forwards are the compiler's |
| `sources` per machine | D3D rasterizer setup (4), OpenGL client and server (4), imagehlp, dbghelp, ntgdi `gre` and `math` (4), `mfc42` | 20 files | a copy each; `ARCH-CASES.md` has the list |
| Mesa's and the C++ library's missing pieces | `opengl/mesa/compat/xpsync.c` (interlocked bytes and words under `_WIN64`), `xpcrt.c`, `xpprintf.c` | | `_WIN64` already; finding 5 is the model of what "32-bit by default" costs |

Nothing in these directories is an inner loop in assembler: the DirectDraw HEL (`junction.c`), the YUV conversion (`yuvrgb.c`), the DirectMusic mixers (`mix.cpp`, in `ARCH-CASES.md`) and `pixpd3d` are C and C++. The D3D software rasterizers and OpenGL's generic implementation use the tree's C. FFmpeg's and Mesa's own per-processor configuration is not in these directories (`build/make-ffmpeglib.sh`, `third_party`): batch 6.

### Formats tied to x86 or to the byte order

- **`DC_ATTR` for x86 programs** (32-bit ARM only): a port without an x86 layer drops `MATRIX_X86`; one with a 64-bit kernel uses WOW64's own (`BUILD_WOW6432` float form), as ARM64 does.
- **The x86 side of WOW64 talks to native servers in native widths**: `lpcthemes.h` and `parser.h` (handles as 8 bytes), `uxtheme.src` (the hook by name), `clmsg.c` (low halves compared), `shpriv.idl` (`unsigned hyper` for an address; `GAPS.md` says the other `__int3264` interfaces were not searched). These are keyed on `BUILD_WOW6432` and carry over to any 64-bit host as they are.
- **Type libraries** come from the CD's x86 binaries (`tools/xptlb.pl`); `oleaut32` is Wine's. A 64-bit little-endian port reads them as ARM64 does. A big-endian port cannot use them as they are.
- **NDR format strings** are MIDL's for "32-bit x86" or "IA64"; the engine converts at the call (`armargs.cxx`, `arm64args.cxx`). A 32-bit port whose convention aligns 64-bit arguments (MIPS, PowerPC) needs `armargs.cxx`'s remapping with its own register rules, and finding 10's gaps closed first.
- **Big-endian** (MIPS and PowerPC could be little-endian, as NT's were): `pixpd3d` gives OpenGL `GL_BGRA` with `GL_UNSIGNED_BYTE` and the `_REV` packed types for memory in Direct3D's layout, and swizzles the vertex colour as bytes (`aDif.zyxw`); `DecodeDxt`, `KeyConvert`, `teximage.cpp` and `zip.cpp` read bytes and are neutral; `xpsync.c`'s byte and word interlocked operations shift by the byte offset ("the processor is little-endian"); the slim lock uses the low 32 bits of a pointer-sized word through a cast; `osfsvr.cxx`'s verification trailer and `MpgPacketPayload` aside, the RPC patches compare wire fields in host order; `nameser.h` would need its line; `guidByteToStringPosition` in `ole32/com/catalog/services.cxx` has an `#error` for the case. XP's own code in these directories was not searched for byte order.
- **32-bit ports**: everything keyed on `_ARM_` for "32-bit with x86's rules" (the alignment rule of `ntstubs.c`, `afx.h`, `afxinet.h`) is a per-machine decision; the delay-load descriptors of `richedit/re41/reinit.cpp` are "version 2 with RVAs" for `_WIN64 || _ARM_`.

### What a third 64-bit port would repeat, and need not

The ARM64 work in these directories was done by `tools/arm64sweep.pl` (beside AMD64 in every "IA64 and AMD64" test) and by hand for chains. Finding 11 is what the sweep does to a line that *defines* a machine macro. Before the next port, a `_PIXP_64BIT_LE` style property macro in the five places that are not about a machine at all (the `_i.c` files, `rpc.h`, `REGISTER_TYPE`, EFLOAT, `UNALIGNED`) would take most of the 115 swept files out of the next sweep.

## What was read

**In full** (every added line of the patch, or the whole file):

- `ported/windows/core`: all 43 patches and the `.stb` files; `xp:` sources read for the transforms (`efloat.hxx`, every user of the `DC_ATTR` fields by search).
- `ported/windows`: duser, ctf, richedit, apphelp, feime, oleacc (the last by its added lines only: 180 lines of `typename`); the gdiplus patches but `driverprint.cpp`.
- `ported/com`: all 86 patches (`catsrv.idl`'s 219 lines by their first 120); `armargs.cxx`, `arm64args.cxx`; the six assembler files but for their method tables; `espartitionutil.cpp`; parts of `agent.cpp` (1520-1640, 2150-2205), `subscription.cpp` (the two `put_` methods), `subscription2.cpp` and `eventsystem2.cpp` (the key building).
- `ported/public`: all 97 patches (the C++ library, ATL and MFC ones by their added lines without context).
- `ported/multimedia`: all 86 patches; `pixpd3d` (seven files); `mpgvideo.cpp`, `mpgaudio.cpp`, `mpglavc.c`, `yuvrgb.c`, `mpgcodec.cpp`'s payload parser; `ddhel.c`, `helblt.c`; `quartz.cpp`'s entry points; `xpsync.c`, `xpprintf.c`.
- `ported/shell`: all 109 patches; `zip.cpp`, `zip.h`, `sp3.cpp`.
- `ported/printscan`: everything.
- `ported/enduser`: the ten largest `mfc42/src` patches, `odbc32.cpp`, the two assembler files, `arminl.cpp`, the small patches outside `mfc42`.
- `ported/sdktools`: all 60 patches; `pixpdisk.c` lines 1-1100, 1467-1610, 1648-2580, 2800-2983; `pixpperf.c`, `pixpcat.c`, `myfault/driver`.

**In part or by search:**

- `zipfldr.cpp`: the item identifiers, `ListChildren`, the temporary extraction, `ParseDisplayName`, `BindToObject`, `GetDisplayNameOf`; the drop target, context menu and registration by a search for buffers.
- `pixpvmt.c`: the channel, clipboard, command and run loop; the shared-folder client not. `pixptemp.c`: the log. `pixpdisk.c`: the map painting and window layout (1100-1466, 2580-2800) not.
- `junction.c` (the first third: the three macro-made depths), `xpcrt.c` (the stream, `vsnprintf`, `asprintf`), `teximage.cpp` (the parser and decoder; the resampler and packer not), `d3dx8tex.cpp`, `d3dx8filt.cpp`, `d3dx8math.cpp` not.
- **GDI+ `pdrivers` and `text/uniscribe` (17,797 lines the port wrote from the binary) and `driverprint.cpp.ntdiff` (1,789): sampled only.** Read: the heads of six files, `NativePostscriptOutput` (driverps.cpp 130-260), `familyfallback.cpp` 245-300, the OTLS client of `otlshape.cpp` (225-262, 355-400), and a search of all of them for fixed buffers and string formatting. The metafile and PostScript drivers, the Thai breaker and the shaping engines were not read line by line. They parse fonts and write printer data; they deserve a reader of their own.
- **COM+ (`complus/es`, `colbact`, `clbcatq`, `util`, `comsvcs`: 40,774 lines): sampled only.** Read: the heads of twelve files, a search of all of them for fixed buffers, `_alloca` and string copies, and the paths of finding 7. The query parser (`parser.cpp`), the table cache and its marshalling (`sdtfst.cpp`, `remoteutil.cpp`), security (`sectools.cpp`, `security*.cpp`) and the firing agent as a whole were not read. `GAPS.md` says the catalog is unfinished; what is finished runs in system services and takes strings from other processes. This is the largest unread risk of the batch.
- `mfc42/arm64/*.def` (13,980 generated lines): the first 25 and a few from the middle. The 275 small `mfc42/src` patches: not.
- The test programs of `sdktools` (`ddtest`, `d3d8test`, `sndtest`, `dsplay`, `glinfo`, `glmore`, `v3dinfo`, `camtest`, `camset`, `hashtest`, `cptest`, `ehtest`, `tlbtest`, `cpltest`: about 5,500 lines), `nodia.c` beyond its head: not.

**Could not be judged without running:**

- Finding 9 (the compiler's convention for a structure returned by an instance method on ARM64) and finding 12 (whether the compile of a function without a return passes).
- Finding 7's reach into the service.
- Whether the verification trailer check refuses calls of real clients of Server 2003 and later (the parser is right; the fields were not compared with a capture).
- Whether MSVC homes all four argument registers when a client stub takes the address of its first argument, on which every plain RPC client stub of the 32-bit port rests (it works on the cards, so it does for the stubs in use).
- `pixpd3d` against real programs: state combinations, the present path through OpenGL, DirectDraw's stamps.
- Anything about timing, sound delay or the 3D core.
