# Review batch 5d: the files batch 5 sampled or left out (GDI+ printing and text, the Installer, ciphers, setup files)

Read on 2026-12-30, branch `sp3-work-plus-review`, commit `47b9d2d7`. Nothing in the repository was changed and nothing was built there. Paths are relative to the repository, `ported/` left out where the section names the component; `xp:` is `~/pixp-src/xpsp1`. Line numbers are those of the applied file, not of the `.ntdiff`.

**CONFIRMED** means the failure follows from the code as read, or was shown by a run; the text says which. **PLAUSIBLE** means a step was not verified; the text says which step.

COM+ (`ported/com/complus`) has a reader of its own and is not covered here.

## Map

| Area | Lines read | Findings |
|---|---:|---|
| `windows/advcore/gdiplus/engine/pdrivers` (printer, metafile and GDI drivers) | ~15,000 | 3, 13-21 |
| `windows/advcore/gdiplus/engine/text/uniscribe` | ~6,350 | 4, 5, 6, 22-25 |
| `admin/darwin/src/engine`: `msi3.h`, `msi3.cpp`, `msi3p.cpp`, patch of `execute.cpp` | 4,764 | 2, 10, 11 |
| `ds/security/rsa32` (the six ciphers, `modes.c`, `rc4.c`) | 1,352 | 7, 8, 9 |
| `inetsrv/iis/setup/pixpftp/pixpftp.c`, `drivers/video/ms/framebuf/disp/shadow.c` | 1,445 | none |
| `mergedcomponents/setupinfs/hivesft.inx.ntdiff`, both `hivesft.add` | 904 + additions | none |
| Smaller files from the two reports' unread lists | see "What was read" | 1, 12, 26, 27 |

# Part A: defects

27 findings: 1 high, 5 medium, 21 low.

| # | Severity | State | Where | What |
|---|---|---|---|---|
| 1 | **high** | CONFIRMED (run) | `shell/ext/zipfldr/zipfldr.cpp` 290-296, 305 | A long name in a .zip overruns a stack buffer when the item is copied or dragged |
| 2 | medium | path CONFIRMED, attack PLAUSIBLE | `admin/darwin/src/engine/msi3.cpp` 417-476, 679-769 | The Installer service writes as SYSTEM into a key the user owns and can turn into a registry link |
| 3 | medium | CONFIRMED (SP1 binary) | `pdrivers/converttogdi.cpp` ~2045 | 565 pixels under a header that says 555: wrong colours |
| 4 | medium | CONFIRMED (run) | `uniscribe/shaping/otlshape.cpp` 569-618 | Interleaved clusters: read and write past the shaping buffers |
| 5 | medium | CONFIRMED (run) | `uniscribe/shaping/otlshape.cpp` 502-522 | The same clusters: a WORD written past `charMap` |
| 6 | medium | CONFIRMED (reading) | `uniscribe/gsub.cxx` 62-97 | Offsets of a font's GSUB table are followed unchecked |
| 7 | low | CONFIRMED (reading) | `rsa32/aes.c` 78, 103 | "Tables are made" flag without a barrier |
| 8 | low | CONFIRMED (measured) | `rsa32/aes.c`, `des.c` | Decryption and DES are bit by bit: slow |
| 9 | low | CONFIRMED (reading) | `rsa32/des.c`, `tripldes.c`, `desx.c`, `rc2.c`, `md4.c` | Key material stays on the stack |
| 10 | low | CONFIRMED (reading) | `msi3.cpp` 1105, 1136, 1325, 1340 | One over-long key name ends an enumeration |
| 11 | low | CONFIRMED (reading) | `msi3.cpp` 729-748, 836-848 | Malformed `LastUsedSource`; value length unchecked |
| 12 | low | CONFIRMED (reading) | `net/tcpip/commands/route/route.c` 446, 589 | One over-long value name hides the persistent routes after it |
| 13 | low | CONFIRMED (reading) | `converttogdi.cpp` 1604-1617 | A palette of more than 256 entries overruns `bmiColors` |
| 14 | low | CONFIRMED (reading) | `converttogdi.cpp` 2494-2530 | A brush handle is deleted twice after a failure |
| 15 | low | CONFIRMED (reading) | `driverps.cpp` 1798-1855 | Endless output for a band over 16,384 lines |
| 16 | low | CONFIRMED (reading) | `drivermulti.cpp` 180-212 | More than 16 monitors overrun the array |
| 17 | low | CONFIRMED (reading) | `driverprint.cpp` 2178-2272, 3776-3866 | Out of memory leaves the page's transform scaled |
| 18 | low | CONFIRMED (reading) | `driverprint.cpp` 3268-3293, 3823-3846 and others | An error between bands leaves the clip pushed |
| 19 | low | PLAUSIBLE | `driverprint.cpp` 3084-3118 | Padding from a huge ratio wraps a buffer size |
| 20 | low | PLAUSIBLE | `driverprint.cpp` 264-267 | Width x Height x 4 in 32 bits |
| 21 | low | CONFIRMED (reading) | `drivermeta.cpp` 985, 1075, 1181; `driverprint.cpp` 2826 | GDI brush and path leaks |
| 22 | low | CONFIRMED (reading) | `gsub.cxx` ~122 | `mort` is read before its size is checked |
| 23 | low | CONFIRMED (reading) | `familyfallback.cpp` 316 | Index -1 for a lone surrogate |
| 24 | low | CONFIRMED (reading) | `shaping/shaping.cpp` 62-103 | `JSTF` offsets unchecked |
| 25 | low | CONFIRMED (run) | `thaibrk.cpp` 1137-1144, 1523-1552 | Seven word lengths at a place where five fit |
| 26 | low | CONFIRMED (reading) | `zipfldr.cpp` 103-146, 288, 524-527 | Three smaller faults on error paths and size |
| 27 | low | CONFIRMED (reading) | `sdktools/pixpvmt/pixpvmt.c` 1275-1364 | A broken copy ends with exit code 0 |

### 1. Compressed folders: stack overrun from an archive's file name

- **Where:** `CZipData::GetData`. `WCHAR path[MAX_PATH]` (290); line 293 is `StrCpyW(path, _tmp); PathAddBackslashW(path); StrCatW(path, _names[i]);`, and line 305 does it again. The length check is in `ExtractItem` (170), called on line 294, after the write.
- **Failure:** `_names[i]` comes from the archive. `ListChildren` accepts a part of up to 259 characters (117). `_tmp` is "Temporary Directory 1 for NAME.zip" under the user's temporary directory, about 65 characters. Together that is over 260, and the end of the name goes past the buffer: up to some 65 characters of the archive author's choosing, more with a longer archive name. The step that triggers it is ordinary: open the archive, then Copy and Paste the item, or drag it out. It runs in Explorer as the user. The port compiles with `-GS-` (`build/make-xplib.sh:371`), so no stack cookie stops it.
- **Shown:** lines 287-296 and the item functions were extracted unchanged into a scratch program with stand-ins for the Windows calls. AddressSanitizer reports a stack-buffer-overflow WRITE on `path` with names of 200 and 259 characters; 100 and 190 are clean. It was not tried in Explorer on the port.
- **Fix:** check `lstrlenW(_tmp) + lstrlenW(_names[i]) + 2 >= MAX_PATH` before line 293 and return `ERROR_FILENAME_EXCED_RANGE`. The second loop then needs no check.
- **Reach of the earlier report:** batch 5a, finding 15, covers `..` in the same function's neighbourhood, not this.

### 2. The Installer's source list, written as SYSTEM through the user's own keys

- **Where:** `CSourceList3::Open` (417-433), `Load` (435), `Store` (457), `ClearAll` (679), `AddDisk` (699), `ClearDisk` (714), `SetInfo` (729-769). Each takes `CElevate` and then opens or creates a key below `HKU\<SID>\Software\Microsoft\Installer\Products|Patches\<code>\SourceList`, also for `MSIINSTALLCONTEXT_USERUNMANAGED`.
- **Failure:** the user owns that part of the hive. They can replace `SourceList\Media` by a registry link to a key of `HKEY_LOCAL_MACHINE`, for example the machine's `Run` key. `MsiSourceListSetInfo("MediaPackagePath", text)` then writes any text there with the service's rights, `AddDisk` writes numbered values, and `ClearAll` deletes every value of the target.
- **State:** that the service elevates and follows whatever the key is was read in the code. The attack with a real link was not tried. If it works it is a full elevation of privilege and the finding is high.
- **Where it comes from:** Microsoft's own 2.0 code has the same shape (`xp:admin/darwin/src/engine/srclist.cpp` 171, 193, 248, 310, 444) but writes only numbered network paths. The port adds free text, more values and deletion.
- **Fix:** do not elevate for `USERUNMANAGED`: the caller has the rights to that hive already. Otherwise open with `REG_OPTION_OPEN_LINK` and refuse a key that is a link.

### 3. 565 pixels described as 555

- **Where:** the 16-bit branch of the conversion of a bitmap for GDI (`converttogdi.cpp` 2029-2064) locks the bitmap as `PixelFormat16bppRGB565` and sets `biBitCount = 16`. `biCompression` stays `BI_RGB`, which for 16 bits means 555.
- **Failure:** GDI reads green's top bit as red's lowest and so on: images, gradients and textures come out in wrong colours. It is reached with `AllowScaling`: `drivermeta.cpp:674` (`FillBrushBitmap`) and `:1306` (`DrawImage`), that is, the down-level part of EMF+ metafiles and Terminal Server screens.
- **Check:** SP1's `gdiplus.dll` at `70e06b12` pushes `0x21005`, which is `PixelFormat16bppRGB555`.
- **Fix:** `PixelFormat16bppRGB555`, and correct the comment above it.

### 4 and 5. Clusters that are not contiguous (OpenType shaping)

- **Cause:** a GSUB ligature lookup that ignores marks can join characters 1 and 3 around a mark at 2. OTLS then gives a character map such as `[0, 1, 0]` with cluster lengths 2 and 1. Both functions assume a cluster's characters are neighbours.
- **4, `OtlMapGlyphs` (569-618):** `charMap[character + characters]` (581) reads past `length`; the value read sets how many entries of `visAttr` and `logClust` are written. AddressSanitizer: heap-buffer-overflow READ in the extracted function; the write follows from the value read.
- **5, `UnpackClusters` (502-522):** `iChar` is moved forward and `GpMemmove(&charMap[iChar + cchLig], &charMap[iChar], before)` writes one WORD past an array of exactly `charCount` entries (allocated at 661 and 879). AddressSanitizer: heap-buffer-overflow WRITE. The result map is wrong as well.
- **Condition:** a font whose *required* feature for the script holds such a lookup; the default engine applies no others. That is an unusual or a crafted font, installed or loaded through a private font collection.
- **Origin:** `UnpackClusters` does the same as SP1's binary (`70dc5cf7`-`70dc5e21`). SP1's counterpart of `OtlMapGlyphs` was not found, so that one was not compared.
- **Fix:** merge clusters that overlap before mapping, and bound `character`, `glyph` and the target of the move by the sizes of the arrays.

### 6. GSUB offsets of a font

- **Where:** `LoadVerticalSubstitution` (`gsub.cxx` 62-97). Only the feature list is checked against the size of the table. The feature, the lookup list, the lookup, its subtable, the coverage table and the count of glyphs are followed unchecked; `gsub+6` and `+8` are read without a minimum size.
- **Failure:** it runs when a font face is loaded (`xp:windows/advcore/gdiplus/engine/entry/font.cpp` 1046-1125). A damaged or crafted font makes it read outside the heap block, and the two arrays it returns, of up to 65,535 entries, are read later for vertical text. Any GDI+ program that enumerates or uses the font can fault. Only reads were found, no write.
- **Origin:** SP1's binary (`70d27cf7`, `70d74952`) lacks the same checks.
- **Fix:** pass the size down and check every offset plus the length needed at it; check `4 + 2*count` and `6 + 2*count` for the two arrays.

### 7-9, the ciphers

- **7.** `aes.c` sets `AesTablesMade` after filling its tables with no barrier (78, 103). On ARM another processor may see the flag before the S-box and encrypt with a partly empty table; for EFS that is data written wrong. The window is the first use after start. **Fix:** constant tables, or publish with an interlocked operation and read with a barrier.
- **8.** Measured on an i7-8700K: AES-256 decryption 4.6 MB/s, encryption 32.8, triple DES 1.7. A Pi is slower; reading an encrypted file is where it shows. **Fix:** tables for the inverse rounds and for DES. (Table lookups depend on the key in time, as Microsoft's own did; for EFS that is acceptable, for a network protocol weigh it.)
- **9.** Left on the stack: `Expanded` and `KeyTable` in `DES_ECB_LM`, `First` and `Second` in `tripldes.c`, `Block` in `desx.c`, `Buffer` in `rc2.c`, the message words in `md4.c`. **Fix:** `RtlSecureZeroMemory` before the return.

### 10-12, enumerations and values of the registry

- **10.** `RegEnumKeyEx` with a fixed buffer returns `ERROR_MORE_DATA` for an over-long name; the loops at `msi3.cpp` 1105, 1136, 1325 and 1340 take it for the end. Products, users or patches after such a key are not seen. `PatchKept3` does it right (`continue`).
- **11.** `MsiSourceListSetInfo("LastUsedSource", ...)` without a source type reaches `SetInfo` with no type character (836-848) and stores a malformed value; `SetInfo` also writes text of any length, while `SourceListChange3` checks `TextFits` (803-820). **Fix:** refuse both.
- **12.** `route.c` does as 10 with a 128-character buffer: `route print` does not show, and `route delete` does not remove, persistent routes that come after an over-long value name. Only an administrator can write there. **Fix:** go on at `ERROR_MORE_DATA`.

### 13-21, printing and metafiles

- **13.** `converttogdi.cpp` 1604-1617 copies `palette->Count` entries into 256. `GdipSetImagePalette` (`xp:.../flat/flatapi.cpp:7021`) puts no limit on the count. The decoders do, so only a program's own palette does this. **Fix:** at most 256.
- **14.** `CachedGdiBrush::SetBrush` (2494-2530): if making the new brush fails, the old handle, already deleted, stays in the object and is deleted again later; by then it may be another object's. **Fix:** clear it when deleting.
- **15.** `OutputMaskLevel2` (`driverps.cpp` 1798-1855): `stripBits = (0x20000 / height) & ~7` is 0 for more than 16,384 lines, and the loop never advances: a print file that grows without end. **Fix:** at least 8.
- **16.** `EnumMonitorProc` (`drivermulti.cpp` 180-212) stores without comparing with `MULTI_MAX_MONITORS` (16, `PDrivers.hpp:119`). SP1 (`70d35035`) does not either. Results of `new` there are unchecked.
- **17.** `BrushText` (3776-3866) and `PrivateFillRect` (2178-2272) return with `WorldToDevice` still scaled to the capped resolution when `CreateBufferDIB` fails: what follows on the page is drawn too small. `DrawImage` is safe, its caller restores the state. **Fix:** restore on every return.
- **18.** An error in the middle of the bands returns before the clip pushed for the shape is popped (`driverprint.cpp` 3268-3293, 3823-3846; `drivernonps.cpp` 100-103, 459-463; `driverps.cpp` 2015-2018, 2237-2240): the rest of the page is clipped to it. `driverps.cpp` 1917-1920 also leaks the old `MaskBuffer`.
- **19.** The padding for the zeroed border (3084-3118) is a float ratio turned into an `INT`. With a very large ratio ARM gives `INT_MAX`, and `(Width + ZeroOutPad) * 4` wraps in `EpScanDIB::CreateBufferDIB` (`scandib.cpp:1415`): a small buffer for a large row. Not verified: whether a drawing gets there past GDI+'s own limits. **Fix:** clamp the padding.
- **20.** `Width * Height * 4` in 32 bits (264-267) wraps for a very enlarged, rotated image: too few bands. Not verified with a drawing. **Fix:** compute in 64 bits.
- **21.** Hatch brushes are not deleted on some returns of `FillRects` (985-990), `FillPath` (1075-1080) and `FillRegion` (1181-1204) of `drivermeta.cpp`; `driverprint.cpp` 2826-2830 leaks a widened path that is not valid.

### 22-25, text

- **22.** `LoadMortVerticalSubstitution` (`gsub.cxx` ~122) reads bytes 0x44 and 0x45 before comparing the size: a read past a table of fewer than 70 bytes.
- **23.** `GetSurrogateFamily` (316) uses `((codepoint >> 16) & 0x1F) - 1`. The itemizer also calls a lone surrogate a surrogate run (`itemizer.cpp` 372-374), and for it the index is -1: a pointer is taken from in front of `SurrogateFontsTable`. It happens only where the registry key `SurrogateFallback` exists, which setup does not make. **Fix:** require 0x10000 or more. (The `Plane` index of batch 5a's finding 16 is fixed.)
- **24.** `NoJstfKashida` (62-103) gets the size of the `JSTF` table and does not use it: offsets of a malformed font are followed. Reads only.
- **25.** `Nodes[7]`, with `Nodes[0]` as the base and `Nodes[6]` as the probe, holds five words at one place. The Thai dictionary allows seven: `a1c3b9c8e6bac2b0c1` + `a1d2` (TIS-620) writes `Nodes[6]` and `Nodes[7]`, over `Chosen` and `Exceptions[0]` of the same structure. The result is a wrong line break, not a fault. An eighth would leave the structure; none was found (every hash of the dictionary was searched). `Lengths[]`, when full, is also read one past its end. SP1 has the same layout. **Fix:** enlarge the array and bound the loop.

### 26. Compressed folders, smaller

- `ListChildren` returns `E_OUTOFMEMORY` without setting its results; `ParseDisplayName` (525-527) ignores that and frees an uninitialised list.
- `MakeTempDir` can return `FALSE` where `GetLastError()` is 0 (the name was cut, 156); line 288 then makes `S_OK` of it and goes on with a cut path.
- `ListChildren` compares each entry with all those before it: with tens of thousands of files in one directory of an archive Explorer stands still.

### 27. pixpvmt's copy

`HgfsCopy` leaves its loop at a read or write error with a line of text and then returns 0, and does not check `fwrite`. A script that copies a file from the host takes a cut file for a good one. **Fix:** return 1, and check `fwrite` and `fclose`.

## Looked at and found right

- **Ciphers:** AES, DES, DESX, triple DES, RC2 and MD4 against OpenSSL 3.5.5, 60 random messages each, with UndefinedBehaviorSanitizer: no difference, no report. `desexpand128to192` was not compared.
- **`hivesft.inx`: no defect.** No service, policy or security value of SP1 is weakened. Every file named is in `layout.inx`, or is added by `build/make-xptxtsetup.sh` (`camset.exe`, line 185). The 142 time zones were compared by script with the time zone database for 2030: only Israel differs, an approximation `tools/xptimezones.pl` states. All 116 entries of the index mapping point at zones that exist.
- **`hivesys.inx`:** the anonymous pipes (`NullSessionPipes`) are those of XP's `netserv.inx`; the services and accounts are XP's. VSS is disabled on purpose (`GAPS.md`).
- **`pixpftp.c`:** buffers, the generated password, the account rights, the anonymous root that is read-only. **`shadow.c`:** the clipping of all rectangles.
- **Installer:** `CKey3::Value`, `Copy3`, `PackCode3`, the bounds of the source list, the patch sequencer's loops, parsing of versions, `PatchPlace3`, `PatchKept3`.
- **Printing:** the LZW, ASCII85 and run-length encoders, the PostScript buffer, negative source rectangles, the divisions of `StretchBlt`, the 32 to 24 bit packing, push and pop of the clip where nothing fails. A lone start point in a path is refused before it gets here; a texture's stride is always packed.
- **Shaping:** the script lists of GSUB and GPOS, digit, control and mirror shaping, buffer growth, the hotkey marker. The Thai breaker under AddressSanitizer with 400,000 random strings: clean.
- **Others:** `d3dx8`, the DirectDraw blitters, `xpcrt.c`, `arp.c`, `audstub.c`, the added code of the Installer's `engine.cpp`, the disk tool's map and its save and restore dialogs.

Differences that are SP1's own behaviour and were left as such: the dash offset in PostScript printed as the low half of a double; the last segment type in `EscapePath`; Arabic, Hebrew, Indic and Thai runs going to the default engine (stated at the head of `simple.cpp`). `audstub.c` does not check the result of `IoAttachDeviceToDeviceStack`, as the x86 driver does not.

# Part B: portability

| Where | Assumes | For riscv64, MIPS, Alpha, PowerPC |
|---|---|---|
| `aes.c` 78, 103 | Strong ordering of stores | Needs the barrier of finding 7 on every weakly ordered machine, Alpha above all. The ciphers are otherwise neutral to byte order and alignment |
| `gsub.cxx`, `shaping.cpp` 73, `otlshape.cpp` 126, 171 | Four-byte loads at two-byte alignment (tags in records of 6 bytes); tags and versions as little-endian constants (`'trev'`, `'bara'`, `0x0100`) | Alignment trap on MIPS and Alpha; never matches on a big-endian PowerPC. Read tags by bytes |
| `shaping.cpp` 135 | An `UNALIGNED __int64` of code page bits, little-endian | Correct on little-endian; wrong on big-endian |
| `otlshape.cpp` | Visual attributes read as `*((BYTE *)&visAttr[g] + 1)` | The layout of bit-fields: other on big-endian |
| `thaibrk.cpp` | Dictionary records as `*(const WORD *)` | Aligned to 2, so no trap; the data is little-endian |
| `converttogdi.cpp`, `drivermeta.cpp` 248, `driverprint.cpp` | Pixels as little-endian ARGB; masks of a bitmap header through `DWORD *`; a hatch as DWORDs; byte buffers cast to `POINT` and `BITMAPINFO` | Colours and patterns wrong on big-endian; the casts need the buffers 4-aligned |
| `driverprint.cpp` 38-73 | Win16 escape structures, `pack(2)` | Fine while the compiler honours packing on access |
| `driverprint.cpp` 3118 and other float to `INT` | What a value out of range becomes | ARM and RISC-V give the largest integer, x86 `0x80000000`, others differ again. Clamp first |
| `execute.cpp`, `engine.cpp` | `defined(_WIN64) \|\| defined(_ARM_)`, `defined(_ALPHA_) \|\| defined(_ARM_)` | A new 64-bit machine is included by the first; `ProcessPlatform` and the launch of the helper server need a decision for each |
| `engine.cpp`, `PixpIsX86Image` | `IMAGE_NT_HEADERS` at `e_lfanew`, any value | An unaligned load for a malformed file. 32-bit ARM only today |
| `pixpftp.c`, `shadow.c` 39 | `defined(_ARM_) \|\| defined(_ARM64_)` | A new machine silently gets no shadow frame buffer. `shadow.c` also copies with `memcpy` into uncached memory: check that machine's `memcpy` |
| `audstub.c` | Nothing | The x86 offsets in the comments are only comments |
| `xpcrt.c` | The size of `FILE` by pointer size; `va_list` as a pointer | `va_list` is a structure in some compilers' ABI for PowerPC and Alpha |
| `zipfldr.cpp`, `zip.cpp`, `teximage.cpp`, `d3dx8` | Nothing: bytes, or `UNALIGNED` | Neutral, if `UNALIGNED` means something to the compiler |
| `spuddrv/arm`, `arm64`; `defarm.fre`, `defarm64.fre` | One file for each machine | Each new machine needs its own; the decorated names of a 64-bit compiler can be shared |

# What was read

**Line by line, in full**

- `pdrivers`: `ConvertToGdi.hpp`, `PDrivers.hpp`, `driverinfo.cpp`, `converttogdi.cpp`, `driverd3d.cpp`, `drivergdi.cpp`, `drivermeta.cpp`, `drivermulti.cpp`, `drivernonps.cpp`, `driverprint.cpp` (applied), `driverps.cpp`, `sources`. Not opened: `makefile.ntdiff` (3 lines).
- `uniscribe`: every source and header, `shaping` included. The numeric tables in `thaibrk.cpp` were read past, not compared with the binary.
- `rsa32`: the six ciphers, `modes.c`, `rc4.c`. `pixpftp.c`, `shadow.c`. `msi3.h`, `msi3.cpp`, `msi3p.cpp`, the patch of `execute.cpp`.
- `hivesft.inx.ntdiff` and the two `hivesft.add`.
- `teximage.cpp`, `d3dx8filt.cpp`, `d3dx8math.cpp`, `d3dx8tex.cpp` (but its last 30 lines), `junction.c`, `xpcrt.c`, `sp3.c` of dfs from line 190, `sp3.cxx` of ldapc, `sp3.h` of authz, `adtext.h`, `shutinit.*`, `tsession.h`; `arp.c` and `route.c` from line 30, `audstub.c`, `nodia.c` from line 30, `pixpdp.c`, `debug.h` and `pseh2.h` of rosdpart, both `.fre` files of ureg, `cpltest`, `tlbtest`, `cptest`.
- The parts the earlier reports named as missing: `zipfldr.cpp` 60-896; `pixpdisk.c` 1100-1466 and 2580-2800; `pixpvmt.c` 995-1364; `TsLimitVisuals` and `TsMayTakeSessionZero` in `tsession.c`.

**Added lines only, without the code around them**

- `engine.cpp.ntdiff`, `autosrv.cpp.ntdiff`, `autoapi.cpp.ntdiff`, `control.cpp.ntdiff`, `dialog.cpp.ntdiff`. In `autosrv` and `autoapi` the rows of the method tables were filtered out, not compared one by one with the originals. In `engine.cpp` this means that faults between new and old code could be missed.
- `hivesys.inx.ntdiff`, `sti.inx.ntdiff`, `layout.inx.ntdiff`: long lines were cut at 120 to 200 characters. Whether each file in `layout.inx` exists was not checked.
- The ARM files of `spud` and `spuddrv`; of the ARM64 ones only the heads.

**Not read**

- The test programs `ddtest`, `sndtest`, `d3d8test`, `glmore`, `dsplay`, `glinfo`, `v3dinfo`, `hashtest`, `camtest`, and `camset` (about 5,200 lines).
- About 275 small patches of `mfc42/src`; the generated `.def` lists; the `localmsg.mc` files; `thunks.asm` of cdutil; the `inetsrv` patches after their first 260 lines; `pixpdp.h` and `version.rc` of rosdpart.

**Run:** only small programs in a scratch directory outside the repository: the cipher comparison, the Thai breaker, the two shaping functions, the loop of finding 1, the time zone comparison. No emulator was started and no fault was reproduced on the port itself.
