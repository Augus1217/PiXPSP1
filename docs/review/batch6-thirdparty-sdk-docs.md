# Batch 6: third-party code, the SDK, the application recipes, the card files and the documents

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 47b9d2d7. Nothing in the repository was built, run or changed. A few things were tried on copies in a scratch directory; the finding says so where that was done.

- **CONFIRMED**: traced in the source from cause to effect, or tried on a copy.
- **PLAUSIBLE**: the code allows it, but it needs a run, or depends on what is named.
- Paths are relative to the repository. "The mirrors" are `~/pixp-build/work` (32-bit) and `work64` (ARM64).
- Left out because already recorded: everything in `GAPS.md`, except where `GAPS.md` itself is wrong.
- The last section says what was read line by line, what was sampled and what was not read.

## The area, by directory

| Directory | Files | Lines | What it is | Read |
|---|---|---|---|---|
| `third_party/wine` | 1,062 | 1,056,208 | Wine 11.0 modules, 28 patches, generated files | the port's changes; the rest by comparison |
| `third_party/box64` | 341 | 151,918 | Box64, commit 1b8cf5d5 (2026-12-15), unchanged | by comparison |
| `third_party/box86` | 145 | 71,129 | Box86, commit bb716a2a (2026-10-20), changes in `overlay/` | the changes |
| `third_party/ffmpeg` | 249 | 83,879 | FFmpeg 4.4.5, unchanged | configuration, and how the port calls it |
| `third_party/mesa` | 31 | 18,733 | the port's overlay over Mesa 24.0.9 | the changes and the port's own files |
| `third_party/mozilla-roots` | 2 | 3,033 | Mozilla's certificate list | date and use |
| `sdk` | about 915 | about 88,700 | the kit: run-time 2,302, definition files 85,439, scripts, tests, driver signing | all but the definition files, which were compared with the built libraries |
| `apps` | 23 recipes and their READMEs | 593 (recipes) | how each program on the card is got | all; also the engine, `build/apps-source.sh` and `build/apps-release.sh` |
| `sdcard` | 30 | 26,001 | card scripts, `config.txt`, Pi firmware | the scripts and `config.txt` |
| `sign` | 5 | 102 | driver signing | all |
| `licenses` | 5 | 1,709 | licence texts | which are there and that the card gets them |
| `docs` (without `docs/review`) | about 30 | about 10,400 with `docs/review` | guides, plans, logs | see the last section |
| top level | 8 | 2,056 | `README`, `ARM32`, `ARM64`, `GAPS`, `ARCH-CASES`, `MISSING-COMPONENTS`, `GPL-COMPONENTS.txt`, `sources.lock` | see the last section |

### Vendored versions and public security fixes

| Component | Pinned | Later fixes that matter here |
|---|---|---|
| FFmpeg | 4.4.5 | None found for what the port uses. Only the decoders mpeg1video, mpeg2video and mp1/mp2/mp3 and their two parsers are compiled: no demuxer, no network, no threads. The later 4.4.x advisories found name HLS, CENC and MagicYUV. The port's caller pads its buffers as FFmpeg asks (`ported/multimedia/dshow/filters/mpeg1/codec/lavc/mpglavc.c`). Moving to 4.4.8 at a convenient time costs little. |
| libxslt, libxml2 (in Wine) | 1.1.43, 2.12.10 | **Yes: finding 11** |
| zlib, libtomcrypt (in Wine) | 1.3.1, 1.18.2 | none found; searched less thoroughly |
| Mozilla roots | data of 2026-11-05, 118 roots, 79 of them RSA and used | current |
| Box64, Box86 | December and October 2026 | recent; no advisory search made |
| Mesa | 24.0.9 | no advisory search made; it is fed by local programs only |

## Part A: defects

No finding is rated high: 15 are medium and 21 low.

| # | Severity | State | Port | Where | What |
|---|---|---|---|---|---|
| 1 | medium | CONFIRMED (tried on a copy) | both | `third_party/wine/patches`, `tools/wine-vendor.sh:18` | The Wine patches do not reproduce the vendored tree, and the script that would use them deletes the tree first |
| 2 | medium | CONFIRMED (source and built images); the hang itself not seen | both | `third_party/wine/MODULES`, `build/make-winelib.sh:22, 104-122` | Four Wine modules are built from outside the repository, without the loader-lock fix of 2026-12-30 |
| 3 | medium | CONFIRMED (tried in bash) | ARM64, WinCDEmu on both | `build/apps-source.sh:53, 66, 80` | A failed hash check or checkout in a recipe is ignored |
| 4 | medium | CONFIRMED | both | `GPL-COMPONENTS.txt`, `apps/roytam.sh:12` | GPL programs on the cards that the list of GPL programs does not name |
| 5 | medium | CONFIRMED | ARM64 | `GPL-COMPONENTS.txt`, five recipes | The source named for the ARM64 GPL games is not the source they were built from |
| 6 | medium | CONFIRMED | both | `sdk/crt/stdio.inl:54` | `sscanf("%hhx")` writes past a one-byte variable |
| 7 | medium | CONFIRMED | ARM64 | `sdk/crt/stdio.inl:55-58` | `%zu`, `%td` and `%Id` lose the upper half on ARM64 |
| 8 | medium | CONFIRMED (tried on a copy) | ARM64 | `build/make-xpsdk.sh:28-32` | Refreshing the definition files deletes them and stops half-way |
| 9 | medium | CONFIRMED | ARM32 | `sdk/xpcc.sh:45, 66-68` | An output path outside the current directory writes nothing and reports success |
| 10 | medium | CONFIRMED by reading, not run | ARM32 and ARM64 on the Pi 4 | `third_party/mesa/overlay/src/gallium/targets/wgl/wgl.c:139-142` | A 16-bit OpenGL window is drawn as if it were 32-bit |
| 11 | medium | CONFIRMED for the versions; reachability PLAUSIBLE | both | `third_party/wine/libs/xslt`, `libs/xml2` | The XML libraries behind `msxml3.dll` lack public security fixes |
| 12 | medium | CONFIRMED | ARM32 | `sdcard/make-sd-image.sh:88`, `make-setup-image.sh:44`, `build/make-xpcard.sh:39` | Three card scripts copy `config.txt` as an unprocessed template |
| 13 | medium | CONFIRMED | ARM32 | `build/apps-release.sh:31-33` | Release recipes take whatever is newest, and a missing hash passes in silence |
| 14 | medium | PLAUSIBLE (no PowerShell here) | ARM64 | `sdk/build-sdk.ps1:14, 33, 40, 42` | Under PowerShell 5.1 the SDK build may stop at the first line a tool writes to its error stream |
| 15 | medium | PLAUSIBLE (no PowerShell here) | ARM64 | `sdk/build-sdk.ps1:78` | `xpcc.cmd` may split options that contain a colon |
| 16 | low | PLAUSIBLE | Pi 4 | `wgl.c:129-130` | An OpenGL window uncovered by another may keep the other's picture |
| 17 | low | CONFIRMED | Pi 4 | `wgl.c:92, 98-103`, `pixp_v3d_drm.c:182` | Tables shared by threads without a lock; a clock that wraps after 49.7 days |
| 18 | low | CONFIRMED | ARM64 | `sdk/defs/arm64` | The definition files are behind the port |
| 19 | low | CONFIRMED | ARM64 | `sdk/build-sdk.ps1:62`, `sdk/xpcc.ps1:68` | A library that fails to build is skipped, and the Windows SDK's is linked in its place |
| 20 | low | CONFIRMED by reading | both | `sdk/crt/stdio.c:85-113` | `_fseeki64` and `_ftelli64` are wrong on text streams |
| 21 | low | CONFIRMED | both | `sdk/crt/math.c:118-126` | `cbrt(64)` is not 4; `log2` of some powers of two is not whole |
| 22 | low | CONFIRMED by reading | both | `sdk/crt/stdio.inl:128-151` | A format that cannot succeed is retried up to 32 MB |
| 23 | low | CONFIRMED by reading | both | `sdk/crt/time64.c:9, 142`, `start/init.c:63-92`, `cpplib.c:77-78` | Smaller holes in the SDK's run-time |
| 24 | low | CONFIRMED by reading | both | `third_party/wine/dlls/scrrun/filesystem.c:552` | A read error frees a text stream the script still holds |
| 25 | low | CONFIRMED | ARM32 | `third_party/box86/src/emu/x86primop.c:1157, 1181, 1211` | `idiv` raises an error for a quotient of -128, -32768 or -2147483648 |
| 26 | low | CONFIRMED | both | `GPL-COMPONENTS.txt:100` | "No game data is on the card" is false |
| 27 | low | CONFIRMED | ARM64 | `apps/README.md:63` | "23 for ARM64 (all from source)" is false |
| 28 | low | CONFIRMED | - | `GAPS.md:59, 86` | Internet Connection Sharing is both "not built" and "built" |
| 29 | low | CONFIRMED | - | `MISSING-COMPONENTS.md`, section 3 | Nine files listed as missing are built |
| 30 | low | CONFIRMED | - | `ARM32.md:5, 64` | The x86 layer for 32-bit is described as a proposal; it ships |
| 31 | low | CONFIRMED | - | `ARM64.md`, end | A broken substitution and several overtaken statements |
| 32 | low | CONFIRMED | - | several | Names of files that no longer exist |
| 33 | low | CONFIRMED | - | `docs/APPS64.md:66-150` | The status table is from before the programs were built |
| 34 | low | CONFIRMED | - | `docs/` | Old plans and logs read as current |
| 35 | low | CONFIRMED | - | `sdk/README.md:119, 134`, `sdk/driversign/README.md:57-61`, `ARCH-CASES.md:5-7` | Stale statements for kit users and porters |
| 36 | low | CONFIRMED | - | `sources.lock`, `README.md:233` | The lock file and the README disagree with each other and with the build |

### 1. The Wine patches do not reproduce the vendored tree

- **Where:** `third_party/wine/README.md` says the patches are already applied and everything else is as Wine released it. All 28 patches were applied to a clean Wine 11.0 in a scratch directory and the result compared with the repository.
- **Failure, patches that do not apply:** `jscript-caller-per-call.patch` (the hunk in `jscript.h`) and `vbscript-caller-per-call.patch` (one of three hunks in `vbscript.c`).
- **Failure, changes that no patch holds:** jscript `engine.c`, `jscript.c`, `jscript.h`, `jsutils.c` (event sinks, the caller's service); msxml3 `main.c` (`DllRegisterServer`); oleaut32 `typelib.c` (`RegisterTypeLibForUser`); scrobj `scrobj.c` and its `.spec`; scrrun `filesystem.c`; vbscript; winecrt0 `debug.c` (the loader-lock fix); wshom.ocx `shell.c` (handle inheritance).
- **What it leads to:** `tools/wine-vendor.sh:18` deletes `dlls`, `libs`, `include` and `gen` first, then copies from a clean tree and patches. Run for a new Wine version, it either stops at a failing patch with the tree half made, or drops the changes above without a word. Git still has the old files, so the loss is of time, and of any change nobody notices is gone.
- **Also:** the README's table lists 9 of the 20 modules and about 12 of the 28 patches. The LGPL asks for changed files to be marked; an unlisted, unpatched change is not marked anywhere but in git.
- **Fix:** write the missing differences into patches (one per subject) and repair the two that fail. Have the script make the tree in a new directory, compare, and only then replace. A check that "clean Wine + patches = `third_party/wine`" belongs beside `tools/srccheck.sh`.

### 2. Four Wine modules are built from outside the repository, without the loader-lock fix

- **Where:** `MODULES` lists `hlink`, `msscript.ocx`, `qdvd` and `qcap`. None of them, nor `libs/strmbase` and `libs/strmiids`, is in `third_party/wine`. `make-winelib.sh:22` therefore falls back to the whole Wine tree outside the repository and applies the patches to a copy; a patch that fails prints one line (`:122`) and the build goes on.
- **Failure 1, the deadlock is still in them:** winecrt0's `debug.c` in the repository no longer asks for the loader lock when it writes its first message (`debug.c:49-61`). The comment there describes the hang it cured: two threads waiting for each other's lock, and a first start stuck at "welcome" (2026-12-30). That fix is one of the changes no patch holds, so these four modules carry the old `load_func`, which calls `GetModuleHandleW(L"ntdll.dll")` and `GetProcAddress`. The built images show it: the wide string `ntdll.dll` is in `qcap.dll`, `hlink.dll`, `qdvd.dll` and `msscript.ocx` (ARM64) and in `qcap.dll` and `hlink.dll` (32-bit), and not in `oleaut32.dll`, `jscript.dll` or `scrrun.dll`.
- **When it hangs:** a thread writes the module's first debug message while it holds a lock of the module, and another thread holds the loader lock and wants that same lock. No hang in one of these four was seen or searched for.
- **Failure 2, statements that are false:** `docs/SP3-EXPORTS.md:102` says every module of Wine was built again with the fix. `GPL-COMPONENTS.txt:54` names `third_party/wine` as the source of the LGPL modules, which lacks the source of these four. `docs/WINE-PARITY.md:179` does record that they use the unchanged winecrt0 "until step 5".
- **Failure 3, changes do not reach them:** `build/build-xp.sh:186` looks for newer files in `third_party/wine/<module>` with errors hidden. For these four that directory does not exist, and `patches/` is not looked at, so a changed patch never causes a rebuild.
- **Fix:** vendor the four modules and the two libraries (step 5), put the loader-lock fix into `winecrt0-debug-log.patch`, make a patch that does not apply an error, and add `patches/` to the rebuild check. Then build them again on both ports.
- **Also:** `build/manifest/files.tsv:3221` says `hlink.dll` comes from the component `enduser/stuff/hlink`; the image in both mirrors is Wine's.

### 3. A failed hash check or checkout in a recipe is ignored

- **Where:** `(cd "$S" && set -e && fetch) > log 2>&1 || { ... }`, and the same form for `build` and `put`. Bash switches `set -e` off for everything to the left of `||`, also inside the subshell and also when it is set again there. Only the status of the last command of `fetch` counts. Tried in a script of its own: `(cd / && set -e && fetch) || echo caught`, with `fetch` being `false; echo reached`, prints `reached` and not `caught`.
- **Failure:** in `apps/7zip.sh:20-24`, a download of `7z920.tar.bz2` that is not the expected file fails `sha256sum -c`, and is then unpacked, patched, compiled and put on the card. The same for the hash in `notepadpp.sh:22-23` and `scummvm.sh:23-27`. A `git checkout` of a pinned commit that fails leaves the newest state of the branch to be built: `np2.sh:20-22`, `roytam.sh:15-19` (in a loop), `wintown.sh:20-21`. Builds of several lines (`roytam`, `popNT`) can lose the failure of all but the last; an old or missing program is then caught only if `put` fails.
- **Known in one place:** `apps/wincdemu.sh:41` says this about `set -e` and tests each step itself.
- **Fix:** run each step in a shell of its own whose status is taken afterwards: `( set -e; cd "$S"; fetch ) > log 2>&1; rc=$?` as a plain statement, then test `rc` (tried: it stops at the `false`; the script does not set `-e` itself, so it goes on to the test). Then break one hash on purpose and see that it stops.

### 4. GPL programs the list does not name

- **Where:** `GPL-COMPONENTS.txt` says it lists everything, and is copied to every card. Both cards carry these in `\NT4APPS\APPS` as bare `.exe` files with no licence file:
  - `NTLDD.EXE`, `NTLDDGUI.EXE`: GPL 3 or later by the header of `ntldd.c`, with `gpl-3.0.txt` in its source;
  - `VNCSCLNT.EXE`: its `RFBPROTO.H` is GPL 2 or later (Olivetti & Oracle Research Laboratory).
- **Failure:** they are given out without the licence text by name, a notice or an offer of the source. They are also not among the exceptions the project's own rule allows.
- **Also not stated:** the licences of `16EDIT.EXE`, `PICVIEW.EXE` and `GREENPAD.EXE`.
- **Fix:** decide whether they stay. If so, add the entries with the repository and commit of `apps/roytam.sh:15-16`; if not, take them out of the recipe. A check in `make-card.sh` that every folder and bare program under `\NT4APPS` has a line in the file would keep it true.
- **Note:** the rule is often quoted as "two recorded exceptions"; section 1 of the file has three programs (`bcmv3d.sys` GPL 2, mzimeja GPL 3, DiskPart GPL 2 or later) and the device trees.

### 5. The source named for the ARM64 GPL games is not what they were built from

- **Where:** the ARM64 sections of the recipes for CoolPlayer, OpenTTD, Prince of Persia, SABRE and others clone the branch `arm64` of local repositories in `$REPOS` (`popNT.sh:20`, for example), with no commit named. `GPL-COMPONENTS.txt` points to the `tenox7` repositories, and `docs/APPS64.md` ("Published") says the ARM64 changes exist there only as open pull requests from forks.
- **Failure:** whoever follows the file's address gets a source without the ARM64 changes, which does not make the program they were given. The commit that went into a card is not recorded either, since the branch can move. And nobody else can build these recipes: the clones are on one disk.
- **The changes are published**, in the forks of the same names, so this is a matter of naming them.
- **Fix:** clone the forks at a commit written in the recipe, and name fork and commit in `GPL-COMPONENTS.txt` for the ARM64 card. The same for Doom and Quake, which the recipe takes ready built from `$APPS64/built/pixpports` with only a test that the file is not empty.

### 6. `sscanf("%hhx")` writes past a one-byte variable

- **Where:** `stdio.inl:54` turns `hh` into `h`, for scanf as for printf. XP's scanf knows no one-byte size, so it stores two bytes.
- **Failure:** `unsigned char mac[6]; sscanf(s, "%hhx:%hhx:...", &mac[0], ...)`, the usual way to read a hardware address: each store also clears the byte after it, and the last one writes outside the array. No warning, since the compiler checks against the standard. Common in portable code, which is what the kit is for.
- **Fix:** scan into a temporary `short` and store the low byte. This needs the scanf wrapper to walk its arguments; if that is too much, make a format with `hh` fail (return 0 or -1) and say so in the README rather than corrupt memory.

### 7. `%zu`, `%td` and `%Id` on ARM64

- **Where:** `stdio.inl:55` drops `z` and `t`, and `:58` drops a bare `I`. What is left is a 32-bit conversion on both ports.
- **Failure:** on ARM64 `printf("%zu", (size_t)5000000000)` prints 705032704. `sscanf("%zu", &n)` writes four of the eight bytes and leaves the rest as they were. `sdk/README.md:119` says `%zu` works, and `sdk/test/ctest.c:51` tests it with 77.
- **Fix:** write `I64` for the three where `_WIN64` is defined; test with a value above 4 GB.

### 8. Refreshing the definition files deletes them and stops half-way

- **Where:** with `DEFS=1`, `make-xpsdk.sh:29` makes its list from every `.exp` in the built libraries and names the `.lib` beside each; `:30` deletes `sdk/defs/arm64` and then runs `lib2def.py` over the list. `rasmans.exp` has no `.lib`.
- **Failure:** `lib2def.py` stops there with an error, after the old set was deleted and the names before `r` were written. The pipe's `pipefail` then ends the script. The mirror has a partial set, and because the directory now exists, the next run without `DEFS=1` builds an SDK from it without a word. (The repository's copy survives: it is replaced only afterwards.) This is probably why the set is out of date (finding 18).
- **Fix:** list the `.lib` files that exist, write into a new directory, and replace the old one only when the tool has succeeded.

### 9. `xpcc.sh` with an output outside the current directory

- **Where:** the script mounts only the current directory in the container; `:66` copies the program to `$XP_OUT` as named, inside it, and `:68` prints the name.
- **Failure:** `xpcc.sh -o /tmp/hello.exe hello.c` or `-o ../out/hello.exe` prints `xpcc: /tmp/hello.exe` and ends with 0; the file was in the container and is gone. Where the directory does not exist in the container `cp` fails, and the script still ends with 0, because the last command is `echo`. Sources outside the directory fail visibly.
- **Also:** options and file names are joined with spaces (`:45`) and split again: a name with a space, or `-DTEXT="a b"`, is taken apart.
- **Fix:** refuse an output or source path that is not below the current directory, and stop when the copy fails.

### 10. A 16-bit OpenGL window on the Pi 4

- **Where:** `pixp_v3d_present` describes the picture to GDI as 32 bits always (`wgl.c:142`) and takes its width as `stride / 4` (`:139`). But `stw_pixelformat.c:85` offers `B5G6R5`, and the driver supports it as a render target (`v3dx_format_table.c:82`).
- **Failure:** a program that asks `ChoosePixelFormat` for `cColorBits = 16` gets that format, since an exact match counts as nearer than 32 bits. Two pixels are then drawn as one, in wrong colours, over half the width. Many games and demonstrations of XP's day ask for 16. Not run on a board.
- **Fix:** describe 16-bit pictures with `BI_BITFIELDS`, the masks of 5-6-5 and `stride / 2`; or do not offer the shallow formats, which also spares the conversion.
- **Also:** `B5G5R5A1` and `B4G4R4A4` are in the same table and need the same answer if the driver accepts them.

### 11. The XML libraries lack public security fixes

- **Where:** `third_party/wine/libs/xslt` is libxslt 1.1.43, `libs/xml2` is libxml2 2.12.10, as Wine 11.0 has them.
- **What is missing:**
  - libxslt before 1.1.44: CVE-2025-7424 (a type confusion a stylesheet can cause) and CVE-2025-11731 (`func:result`). CVE-2025-7425 (use after free) is listed against later versions too.
  - libxml2 before 2.14.5: CVE-2025-6021, an overflow in `xmlBuildQName`. The unfixed code is in `tree.c:216-239`: the lengths are added as `int`.
  - CVE-2025-49794 and 49796 are in Schematron, and CVE-2025-6170 in the `xmllint` shell; neither appears to be used by msxml3.
- **Failure:** `msxml3.dll` takes XML and stylesheets from web pages (Internet Explorer, XMLHTTP, `<?xml-stylesheet?>`). A prepared page can reach the libxslt faults with the rights of the user. Whether each one can be reached through msxml3's own path was not tested.
- **Fix:** take the fixes as patches or move to libxslt 1.1.45 and a maintained libxml2; ask Wine's newer releases first, since they carry both. Which 2.12.x release got which fix was not established.
- **Sources:** https://vuxml.freebsd.org/freebsd/b0a3466f-5efc-11f0-ae84-99047d0a6bcc.html, https://vuxml.freebsd.org/freebsd/abbc8912-5efa-11f0-ae84-99047d0a6bcc.html, https://security-tracker.debian.org/tracker/CVE-2025-6021, https://security-tracker.debian.org/tracker/CVE-2025-7425, https://download.gnome.org/sources/libxslt/1.1/libxslt-1.1.45.news

### 12. Card scripts that copy the `config.txt` template as it is

- **Where:** `sdcard/config.txt` has served both cards since it became a template: 28 of its lines begin with `@32:` or `@64:`. Only `build/make-card.sh:165-166` takes the prefixes off. `make-sd-image.sh:88`, `make-setup-image.sh:44` and `build/make-xpcard.sh:39` copy the file.
- **Failure:** the firmware does not know a line such as `@32:kernel=arcfw.bin` and passes over it. The card has no kernel line and does not start.
- **Also:** `make-sd-image.sh:35-38` and `make-setup-image.sh:33-36` fetch the Pi firmware from the moving branch `stable` with no hash.
- **Fix:** these are remains of the NT 4.0 port, used by `build/build-update.sh`; `make-card.sh` is the only card script now. Remove the four, or have them say so and stop.

### 13. Release recipes take whatever is newest

- **Where:** the 32-bit recipes name a repository, and `build/release.pl` takes its newest release. The hash compared is the one GitHub's own answer gives; `fetch` (`apps-release.sh:31-33`) checks nothing when it is empty, and prints nothing. Files taken from a repository (`NAME=/PATH`) never have one. The script's header and `apps/README.md` say each file is checked.
- **Failure:** two cards made from the same commit differ when a release came out in between, and nobody is told. A changed or withdrawn release (some of the repositories belong to others) goes straight onto the card: a hash that comes from the same place as the file shows a bad download, not a changed file.
- **Fix:** write tag and SHA-256 into the recipe or a lock file; an `--update` step moves them forward, as `sources.lock` does. At the least, say so when a file had no hash.

### 14. The SDK build under Windows PowerShell 5.1

- **Where:** `$ErrorActionPreference = 'Stop'` (`:14`), with `2>&1` or `2> file` on `cl.exe` and `armasm64.exe` (`:33, 40, 42`). `sdk/README.md:57` starts it with `powershell`, which is 5.1.
- **Failure:** in 5.1, a line a program writes to its error stream becomes an error record when that stream is redirected, and with `Stop` the first one ends the script. `cl -EP` writes the name of the source file there every time. PowerShell 7.2 and later does not do this, which is why a runner using `pwsh` would not show it.
- **Fix:** set the preference to `Continue` around the calls; the script tests `$LASTEXITCODE` already. Run it once under each version.

### 15. `xpcc.cmd` and options with a colon

- **Where:** the command file made at `:78` passes `%*` to `powershell -File`.
- **Failure:** 5.1 is known to take `-name:value` after `-File` apart at the colon. `xpcc.cmd -Fo:x.obj`, `-std:c++17` or `-Zc:wchar_t` would then reach the script as two arguments, and the second be taken for a source file.
- **Fix:** try it on Windows with those three. If confirmed, pass the line in an environment variable and split it in the script.

### 16. An uncovered OpenGL window

- **Where:** `pixp_v3d_present` returns without drawing when the window showed this same picture last and nothing in it has changed (`wgl.c:129-130`).
- **Failure:** XP has no compositor: a window that lay under another has the other's remains until it is painted. A program that answers `WM_PAINT` with `SwapBuffers` alone, with nothing drawn since, paints nothing. After a partial redraw only the changed part is painted. Most programs redraw everything, so few will show it.
- **Fix:** draw the whole picture when the clip box of the device context is not what it was at the last presentation, or on every call that comes from `SwapBuffers`, and keep the shortcut for flushes of a single-buffered window, for which it was made.

### 17. The Pi 4 driver: shared tables and the clock

- **Where:** `v3d_present_context` and `pixp_v3d_windows` (`wgl.c`) are read and written with no lock. `pixp_v3d_drm.c:182` makes its clock of `GetTickCount`.
- **Failure:** two threads that each draw in a window can use the one present context together, which Mesa forbids, or take the same table entry, which costs a redraw or drops one. After 49.7 days the clock goes back to 0 and the ages in the buffer cache are wrong once.
- **Fix:** a critical section around the present path; add a high half to the clock when it goes back.

### 18. The definition files are behind the port

- **Where:** `sdk/defs/arm64` (2026-12-23) against the libraries in the ARM64 mirror.
- **Failure:** nine DLLs have no file (dinput8, hidserv, hnetmon, ipnathlp, mmsys, msw3prt, pixpperf, tcpip6, tscc), and 221 names in 46 DLLs are missing, the SP3 exports among them: a kit user gets an unresolved name for something the system has. Six names in `d3dim.def` no longer exist: a program using one links, and does not start.
- **Fix:** repair finding 8 first, then refresh. A comparison of the two at card time would show the next drift.

### 19. A failed library is replaced by Microsoft's in silence

- **Where:** `build-sdk.ps1:62` prints `LIB FAIL` and goes on, and the script does not count it as a failure. `xpcc.ps1:68` puts the kit's libraries before those of the Windows SDK in `LIB`.
- **Failure:** a DLL whose library is missing from the kit is found in the Windows SDK instead. The link succeeds with names XP does not have, and the program fails to start on the target. The kit's promise is that this shows when linking.
- **Fix:** set `$failed` at `:62`, and set `LIB` to the kit and the compiler's own directory alone.

### 20. 64-bit positions on text streams

- **Where:** `_fseeki64` and `_ftelli64` count the bytes still in the buffer (`f->cnt`). In text mode the buffer has CR LF already turned into LF, so the count is short by one for each line end.
- **Failure:** `fopen(name, "r")`, read a line, `_ftelli64`: the answer is too large by the number of line ends still in the buffer. Going back to it lands in the wrong place. The 32-bit `ftell` of XP counts them.
- **Fix:** for a text stream, count the LFs in the buffer as XP's `ftell` does, or use `fgetpos`/`fsetpos` of msvcrt, which are 64-bit.

### 21. `cbrt` and `log2`

- `cbrt` is `pow(x, 1.0/3.0)`: `cbrt(64.0)` gives 3.9999999999999996, so `(int)cbrt(64)` is 3. `log2` is `log(x) / ln 2`, which misses some exact powers of two; `(int)log2(n)` is a usual way to count bits.
- **Fix:** one Newton step after `pow` for `cbrt`; `frexp` for `log2`, with the logarithm of the fraction alone.

### 22. A format that cannot succeed

- `xp_format_all` takes every negative answer of `_vsnprintf` for "buffer too small" and doubles up to 32 MB before it gives up. A wide string that cannot be converted, for example, costs some 64 MB of allocation per call and then -1. An output of more than 16 million characters fails though it is right.
- **Fix:** ask for the length with `_vscprintf`, where XP has it, or tell the two cases apart by `errno`.

### 23. Smaller holes in the SDK's run-time

- `time64.c:142`: `st_size` of the 32-bit form is cut to a `long`; a file over 2 GB gets a wrong or negative size, where Microsoft's fails with `EOVERFLOW`.
- `time64.c:9`: dates after 2038 are refused on ARM64 too, where XP's own functions take 64-bit times. The README says so for both.
- `start/init.c:63-92`: a DLL's list of `_onexit` functions has no lock; two threads that enter a function with a static object at the same time can lose a destructor.
- `cpplib.c:77-78`: `__uncaught_exceptions` is always 0, so a scope guard that asks it always takes the good path.

### 24. A read error frees a text stream the script still holds

- **Where:** `read_more_data` releases the stream when `ReadFile` fails (`:552`). In the function that opens a stream this is right, since nobody has it yet. Here the script holds it.
- **Failure:** a read error (a share that went away, a card pulled out, a byte range another program locked) takes the reference of the script. The script's own release then works on freed memory. The fault is Wine's, but the port's `AtEndOfStream` and `AtEndOfLine` (`:458, 466`) now come here too, so more scripts reach it. `create_error(GetLastError())` afterwards can also see another error.
- **Fix:** take the line out; keep the error in a variable. Worth sending to Wine.

### 25. `idiv` with the smallest quotient

- **Where:** `abs(quot) > 0x7f` (and its 16- and 32-bit forms).
- **Failure:** `idiv` of -128 by 1 in 8 bits is allowed on x86 and gives -128; here it raises a division error. The same for -32768 and -2147483648. Upstream's; seen only on the interpreter's path and wherever the translated code calls it.
- **Fix:** compare with the type's range: `quot > 0x7f || quot < -0x80`.
- **A trap beside it, not a defect now:** the option `arm_div` is declared (`ported/base/arm32/cpu/glue.c:57`) and never set, so the checked path runs. If it were switched on for speed, a division by zero would give 0 (`dynarec_arm_00.c:2853-2922`, `dynarec_arm_66.c:1162`).

### 26. "No game data is on the card"

- `GPL-COMPONENTS.txt:100` says Doom and Quake need the user's own data files. Both cards have Freedoom (`\PIXPPORTS\GAMES\DOOM\freedoom1.wad`) and LibreQuake (`\PIXPPORTS\GAMES\QUAKE\id1`), with their licence files beside them. `docs/INSTALL-GUIDE.md` has it right.
- **Fix:** name both with licence and address.

### 27. "All from source"

- `apps/README.md:63`: vintrdp's ARM64 section takes a ready-built release (v1.0.33, no hash in the recipe), and Doom and Quake come ready built from a local directory.
- **Fix:** say so, and put a hash on the release.

### 28. `GAPS.md` contradicts itself

- Line 59, under "source is in a tree, not built", has Internet Connection Sharing with `ipnat.sys` and `ipnathlp.dll`. Line 86 says it is built with the firewall. The manifest has both files as built on both ports, and `ipnathlp.dll` is in both mirrors.
- **Fix:** take it out of line 59.

### 29. `MISSING-COMPONENTS.md`

- Section 3, made 2026-12-25, still has nine files the manifest builds on both ports: `dplay.dll`, `hidgame.sys`, `hidserv.dll`, `ipnat.sys`, `ipnathlp.dll`, `rndismp.sys`, `usbcamd.sys`, `usbcamd2.sys`, `usbser.sys`. The total of 291 is off with them.
- **Fix:** make it again with `tools/gapclass.py`, and have that run with the manifest check.

### 30. `ARM32.md`

- "Nothing of it is built into the system yet, and the choices marked to decide are the user's" (line 5), and "The processor module: to decide" (64). It was decided on 2026-12-03 and is on the cards; `README.md` links here for the design.
- **Fix:** a new head that states what was chosen, and the tense of the rest.

### 31. `ARM64.md`

- Near the end a line begins with `$1**Which pieces of the 32-bit port...`: a search and replace that went wrong.
- Overtaken: "the stop is now the missing csrss.exe"; "Then: the rest of stage 4"; SETUPLDR "not done", while the same file has it done further on; the branch `arm64`; the disk miniport and the MIDL still to come; references to sections of `GAPS.md` ("the Pi 4 section") that went with its rewrite of 2026-12-28.
- It is the file a riscv64 port will be planned from, so the difference between decision, history and open work matters more here than elsewhere.
- **Fix:** keep the decisions, move the log to `docs/history`.

### 32. Names of files that no longer exist

| Named | Where |
|---|---|
| `tools/a64txt/mkdisk.sh` | `ARM64.md:455`, `docs/APPS64.md:111`, `docs/PLAN-ARM64.md:30` |
| `apps/ie` | `docs/APPS64.md:149` |
| `apps/pibginfo` | `docs/PLAN-ARM64.md:30` |
| `build/make-xpsetupcard.sh` | `sign/README.md:17`, `docs/README-detailed-2026-11.md:295, 494` |
| links to `build/README.md`, `tools/README.md`, `scripts/README.md`, relative to `docs/` | `docs/README-detailed-2026-11.md` |

- **Fix:** correct the names; a check of paths in backticks over `*.md` found all of these in a second and could run with the other checks.

### 33. `docs/APPS64.md`

- The table says vintrdp is not built and waits for a Rust target; it is on the card. Every program has "Run: no", though the install guide was made by opening them. Notepad++ is said to be from nt4ports b002e59; the recipe uses 8ce217a. The way programs get onto the card is the one before the recipes.
- **Fix:** let the recipes carry the state, and keep in this file only the kit and the lessons.

### 34. Old plans and logs that read as current

- `docs/README-detailed-2026-11.md` calls `GAPS.md` "the running log ... the newest state is at its end" (since 2026-12-28 it is a short list), says a build needs nothing fetched, that the port has no lpk, and says nowhere that `README.md` replaces it.
- `docs/WINE-PARITY.md:3, 63`: 21 modules (20 are listed), and ten missing on 32-bit (built since 2026-12-24).
- `docs/MESA-PORT.md` opens with a table that has the driver "not started".
- `docs/ARM-SWEEP.md`: "nothing below is patched yet". `docs/PLAN-ARM64.md` and `docs/D3D-GPU-OPTIONS.md` are plans that were carried out.
- **Fix:** a line at the head of each with its date and what replaces it, or a move to `docs/history`.

### 35. Stale statements for kit users and porters

- `sdk/README.md:134`: the port "still runs" NT 4.0's `msvcrt.dll`. It has been XP's own since 2026-11-28 (0349b69f), so functions the kit works around may be there. `:119`: `%zu`, see finding 7.
- `sdk/driversign/README.md:57-61`: "has not yet been through an install", from 2026-12-17. Not known whether it has since: test it or say so with a date.
- `ARCH-CASES.md:5-7`: "ARM64 is planned". This is the checklist for the next processor; its head should say that ARM64 is done and what the columns now mean.

### 36. `sources.lock` and the README

- `README.md:233` asks for checkouts of Wine, Mesa, MZ-IME and ReactOS. `build/FIRST-BUILD.md` says Mesa needs none, `build/local.conf.example` has no variable for it, and `sources.lock` has no line for it.
- The lock says nothing about Mesa, FFmpeg, Box64 and Box86; their versions are in their own READMEs only. The SP3 CD, which the export comparison was made against, is missing too.
- `nt4ports` is locked at 8ce217a, while four recipes build from b002e59: `srccheck.sh` passes and says nothing about what those were built from.
- **Fix:** drop Mesa from the README's list, and add the vendored trees to the lock by commit.

### Looked at and found right

- The Pi's own switches named in the README exist in the code (`grow_volume`, `boot_countdown`, `fw_log`, `sd_mode`, `usb_trace`, `debug_wifi`, `framebuffer_*`), and so do the options of `make-card.sh`.
- `docs/INSTALL-GUIDE.md` leads to no loss of data: it warns of the first partition and of `C` on the second visit, and enlarging a copy of the image to 4 GB is safe.
- `sign/`: the scripts do what they say. `sign-driver.sh:27` uses a file name as a pattern without escaping it, which only matters for names with special characters.
- The Wine changes themselves: the script host, the event sinks, `pixp_lpk.c`, the justification and clipping in Uniscribe, VBScript's `GetRef`, `Filter`, `Escape` and early constants. No fault found in what was read.
- The licence texts reach the card (`make-card.sh:415`), and a card is not made without them.

## Part B: portability

What assumes ARM, little-endian, a 4 KB page or a pointer size, and would have to change for riscv64, MIPS, Alpha or PowerPC.

### The one that comes before all others: the compiler

- The kit, the recipes, Mesa and the Wine modules are built with Microsoft's compiler, linker and assembler. There is none for riscv64, and none current for MIPS, Alpha or PowerPC. `lib.exe -machine:`, `armasm`, `ksarm64.h`, `libcpmt.lib` and `-EHsc` all need a replacement: Clang and LLD with a PE target of the port's own for riscv64, or the compilers of the time for the other three. Those know C89 and early C++ only, so Mesa, Box64 and most of `apps/` could not be built with them.

### `sdk/`

- `defs/` has one set per processor, and only `arm64`. `lib2def.py` reads the built libraries, so a new set costs nothing once the port links.
- `crt/arm64/*.asm` and its 32-bit counterparts: stack probe (4 KB steps; Alpha has 8 KB pages), security cookie, interlocked helpers, start-up. All are to be written for each processor.
- `crt/arm64/typeinfo.def`: the decorated C++ names depend on the pointer width.
- `xp_time_t` and the `FILE` layout go by `_WIN64`. Right for riscv64. NT on Alpha is 32-bit in pointers, so it takes the 32-bit branch.
- `stdio.inl`: the size of `z` and `t` has to go by `_WIN64` (finding 7), not by processor.
- `xpcc.sh`, `xpcc.ps1`, `build-sdk.ps1` and `action.yml` have `arm`, `arm64` and `-machine:arm64` written in. The subsystem version written into the header by `xpcc.sh:65` is little-endian, as PE always is.
- `sp1/` lists (names and ordinals) do not depend on the processor.

### `third_party/`

- **Box64:** `tools/box64-vendor.sh` copies `dynarec/arm64` only. Upstream has back ends for riscv64 (`rv64`), little-endian 64-bit PowerPC (`ppc64le`) and LoongArch (`la64`), so the x86 layer for riscv64 is a matter of vendoring `rv64` and writing the glue's register and cache parts. The 32-bit PowerPC of NT's day, MIPS and Alpha would have the interpreter alone. A little-endian host is assumed; NT ran MIPS and PowerPC so.
- **Box86:** 32-bit ARM hosts only. The 32-bit port's scheme (x86 and native code sharing one PEB, TEB and address space, `ARM32.md`) works on any little-endian 32-bit host, but there is no back end for one.
- **FFmpeg:** `gen/config.h` is C only (`ARCH_*` 0) with `HAVE_BIGENDIAN 0`, and `HAVE_FAST_UNALIGNED 1`. The last is wrong for MIPS and Alpha, where an unaligned load traps, and for riscv64 cores that emulate it; set it to 0 there. Nothing else to do.
- **Mesa:** `pixp_arm64.h` stands in for ARM64 intrinsics. The v3d part, `pixp_v3d_drm.c` and `wgl.c`'s present path are for the Pi 4 only; a riscv64 board needs its own driver or software drawing. The software path needs llvmpipe's or softpipe's build for the processor; softpipe is plain C. The present path assumes little-endian BGRA.
- **Wine:**
  - `include/winnt.h` (`__umulh`, 128-bit helpers) and `include/rpcndr.h` have ARM branches: one more branch each.
  - `gen/mod` and `gen/mod64` were made by `widl` for `arm-windows` and `aarch64-windows`. `widl` has no riscv64, MIPS or Alpha Windows target. What depends on the pointer size can be taken from `mod64`; the proxy code needs the processor's calling convention, `NdrStubCall` thunks and format strings.
  - `oleaut32` (`DispCallFunc`, type library calls) and `msxml3`/`vbscript`/`jscript` dispatch need the calling convention: one assembler routine per processor.
  - `usp10`: the offsets of `xp_string_analysis` are asserted for 32 and 64 bits and need no more.
  - The "opposite" registry view goes by pointer size, not processor: right for riscv64 with x86 programs.
  - `build/make-winelib.sh` knows `arm` and `arm64` in its definitions.
- **Mozilla roots:** nothing.

### `apps/`

- Each recipe has `case $PORT in arm32) ... arm64)`; a third port needs a section in all 23. Those that take releases have nothing to take. The ARM64 sections that build with the kit would mostly need the kit alone, since the 64-bit faults were already repaired; this is the largest gain from the ARM64 work.
- `apps-source.sh` rewrites manifests to `arm64`, tests with `pever.pl -check -arm`, and knows two source directories (`src`, `src32`).
- NTLDD's machine table, OpenTTD's and ScummVM's alignment settings want a look for a strict processor.

### `sdcard/`, `sign/`

- `sdcard` is the Pi's: `config.txt`, firmware files, `@32:`/`@64:` prefixes. riscv64 boards start through UEFI or U-Boot; the QEMU and VMware path of the ARM64 card (an EFI loader in `\EFI\BOOT`) is the one to follow, with `BOOTRISCV64.EFI`.
- `arcenv.pl` writes a little-endian checksum, as every ARC machine of NT did.
- `sign/`: catalogs do not depend on the processor, but INF decorations do (`NTarm64`, `NTriscv64`).

### Documents to begin a port from

- `ARCH-CASES.md` is the checklist and by far the most useful; correct its head first (finding 35). It wants one more column for the next processor.
- `ARM64.md` holds decisions a 64-bit port inherits: 4 KB pages, the self-map, LLP64, the recursion of the page tables, the EFI loader. riscv64's Sv39 and Sv48 have the same three- and four-level shape with 512 entries, so the memory manager's 64-bit work carries over; the "accessed" and "dirty" bits, which some cores leave to software, do not.
- Alpha: 8 KB pages, no byte or word stores on the early ones, and the weakest memory order of the four; the ordering faults batches 1 to 4 found are its faults too.

## What was read

**Line by line**

- `sdk`: all scripts, the run-time, the tests, the driver-signing kit, `vs2017`, `action.yml`.
- `apps`: all 23 recipes and the READMEs; `build/apps-source.sh`, `build/apps-release.sh`, `build/make-xpsdk.sh`.
- `sdcard`: the scripts and `config.txt`. `sign`: everything but the keys.
- `third_party/box86`: every difference of the overlay. `third_party/mesa`: every difference of the overlay, `pixp_v3d_drm.c`, `pixp-include`, `pixp_mesa.h`, `pixp_arm64.h`, `pixp_bridge.c`.
- `third_party/wine`: 25 of the 28 patches; the unpatched differences of jscript, msxml3, scrobj, scrrun, wshom.ocx and winecrt0; `pixp_lpk.c`.
- `README.md`, `docs/INSTALL-GUIDE.md`, `GAPS.md`, `MISSING-COMPONENTS.md`, `ARM32.md`, `ARM64.md`, `GPL-COMPONENTS.txt`, `sources.lock`.

**In part**

- Wine: the usp10 patch from its line 175 on, the kashida patch without its last part, the VBScript patches and `global.c` for the most part; oleaut32's `RegisterTypeLibForUser` for its first part only.
- `docs/APPS64.md`, `SP3-EXPORTS.md` (numbers added up, not each name), `WINE-PARITY.md`, `PLAN-ARM64.md`, `README-detailed-2026-11.md` (head and last third), `ARCH-CASES.md` (head and lines 380-478).
- The heads only of `MESA-PORT.md`, `D3D-GPU-OPTIONS.md`, `REVIEW-KERNEL-HAL.md`, `ARM-SWEEP.md`, `ARM-SWEEP-DX-IIS.md` and `docs/history`.
- In all documents, by script: paths in backticks and links; by search: names of options and settings.

**By comparison only**

- Box64, FFmpeg and every Wine file without a change: compared with the upstream copies and not read.
- `sdk/defs/arm64`: compared with the built libraries of the ARM64 mirror. `sdk/defs/sp1`: not checked.

**Not read**

- The code of the unchanged vendored trees. A fault in them that is not public would not have been found here.
- The firmware binaries in `sdcard`, `docs/review` (out of scope), the generated files of Wine and Mesa.

**Not tried:** anything on a board or in an emulator, and anything under PowerShell, of which there is none on this machine (findings 14 and 15). Findings 10 and 16 need a Pi 4.
