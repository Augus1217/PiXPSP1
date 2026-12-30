# Batch 3: `build/`, `scripts/`, `tools/`

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at dea9e44e. Nothing was built, run in an emulator or changed. Small read-only commands were run (grep, `bash -n` on copies in a scratch directory, listings of the build mirrors). **CONFIRMED** means traced in the scripts from cause to effect, or tried on a copy; **PLAUSIBLE** means the code allows it and it needs a run or a particular order of events. Line numbers are of the files as they stand in the repository.

Left out because it is already recorded: everything in `GAPS.md`.

## The three things seen on 2026-12-30: traced

### (2) "wrote obj/xp/lib/base/ntos/ke/mp/ke.lib" after `kernel/ke/arm/trapc.c` changed, and the library was the old one

**CONFIRMED.** The file is not in the cache key, so the build was taken as cached, and the cached lines are printed again.

1. `build/make-xplib.sh:131`: for `base/ntos/ke/mp` the port's directory is `pd=kernel/ke/mp`.
2. `:135-138`, `k_own`: for each of `ported/$COMP` and `$pd`, `find "$d"` when the directory exists, then the plain files (`-maxdepth 1`) of its parent and grandparent. `kernel/ke/mp` does not exist in the port (nor `ported/base/ntos/ke`), so `k_own` is the files directly in `kernel/ke` and in `kernel`. Nothing under `kernel/ke/arm/` or `kernel/ke/arm64/` is read.
3. `:144-153`, `k_hdr`, takes headers and things read like headers (`.h .inc .idl .w .x .mc .def .src` ...) of `kernel boot hal ...`: never a `.c` or `.asm`.
4. `:171-175`: key and libraries unchanged, the output exists and is not empty (`-s`), so `CACHED=1`; the `L` lines of the stamp are printed, among them `wrote obj/xp/lib/base/ntos/ke/mp/ke.lib`. Only the first line says "(cached: ...)", and `scripts/build/lib.sh:20` shows the `wrote` line alone.

So every machine source of the kernel (`kernel/*/arm`, `kernel/*/arm64`: 99 assembler files and the C beside them) is outside the key of the component that compiles it. The same holds wherever a `sources` file names `..\arm\x.c` from an `up`, `mp` or `daytona` directory: a rough count finds 112 of the 2,647 components of `build/xp-components.lst` with port files in a sibling directory of such a leaf.

**How it could restore an old output:** it does not restore anything; it leaves what is there. The stamp checks an output by existence and size only (`:173`), so a library replaced by hand, or by a build of another state, also counts as current.

**Fix:** make the key from what the build reads, not from where it is expected to be: after a good build write the list of sources actually compiled (the `$f` given to `par one`, `:838`) into the stamp, and hash those files for the next key; until then, hash `find "$(dirname "$d")" -type f` (the whole parent, all depths) instead of `-maxdepth 1`. And print "(cached)" on the `wrote` lines themselves, so that `lib.sh` shows it.

### (1) "0 P0 FAIL, 0 CC FAIL, 0 AS FAIL" when `make-xplib.sh` ended at once

**CONFIRMED.** `scripts/build/lib.sh:19-21`:

- line 19 runs `make-xplib.sh` inside `{ ...; } > "$o" 2>&1` and never looks at its status;
- line 20 makes the result line from three `grep -c` of the log (`midl .* failed|pass 0 failed|^   no `, `CC FAIL`, `AS FAIL`). A log that holds only "unbound variable" has none of them, so the counts are 0 and the tail is empty;
- line 21 ends with `head`, so `lib.sh` itself exits 0 whatever happened.

Everything built on `lib.sh` inherits this: `build/pixp.sh:97` (`one`), `scripts/build/runlist.sh:13`, `closure.sh:21`, `kernel.sh:13` (finding 3). The strings it does not count: `CPP FAIL` (`build/msvc.sh:224`), `RC FAIL`, `LIB FAIL`, `LINK FAILED`, `not built` (owner refusal, `make-xplib.sh:89`), `TARGETTYPE ... is not built yet`, and any shell error.

**Fix:** keep the status (`st=$?` after the group, with `set -o pipefail`), print `FAILED (status N)` and the last lines of the log when it is not 0 or when the log has neither a `wrote obj` nor a `made the targets` line, and `exit $st`.

### (3) An apostrophe in a comment of the quoted script

**CONFIRMED, and it is the cause of (1) on that day.** `build/make-xplib.sh:200-1687` is one single-quoted argument of `docker run ... -c '`. An apostrophe at line N ends it there. Bash runs the `docker` command with the script cut at N (the container builds nothing useful and may exit 0), then reads the lines after N as its own: the first is `case $COMP in base/ntos/*) [ "$A" = i386 ] ...` (`:391`), `A` is not set in the outer shell, and `set -u` ends the script with "A: unbound variable". Nothing was written because the cut script never reached a compile.

For a component outside `base/ntos` the outer shell gets further before it meets an unset name: `DIR=/tmp/xplib; rm -rf $DIR; mkdir -p $DIR` (`:392`) then runs on the host. That one is harmless; the point is that lines written for the container are executed on the build machine, with the host's files, until `set -u` stops them. A block in a script without `set -u` would not stop.

**Which other scripts:** 41 scripts have such a block (found by the opening `-c '` and the closing `'` at the start of a line). The long ones:

| Script | Lines of quoted script |
|---|---|
| `build/make-xplib.sh` | 1,487 |
| `build/make-xptxtsetup.sh` | 317 |
| `build/make-dll.sh` | 258 |
| `tools/midl/gen-midl.sh` | 224 |
| `build/make-exe.sh` | 195 |
| `build/make-driver.sh` | 168 |
| `build/make-winelib.sh` | 155 |
| `tools/make-tools.sh` | 138 and 83 |
| `build/make-lib.sh`, `make-xpsdk.sh`, `make-execlink.sh`, `make-xpkernel.sh` | 96 to 114 each |
| 28 more in `build/`, `tools/`, `scripts/build/restamp.sh` | 5 to 74 each |

**Would `bash -n` catch it:** only by parity. Tried on copies of `make-xplib.sh`: one apostrophe added at line 389 gives `unexpected EOF while looking for matching '` (status 2); two apostrophes in the same comment give status 0, and the text between them is then outer shell text. No stage runs `bash -n` at all (`pixp.sh` has no such check; `build/set-trees.sh` is the only script that mentions shellcheck).

**Fix:** move each block into a file of its own beside the script (`build/inner/make-xplib.sh`, run as `bash /work/RASPI/build/inner/make-xplib.sh`); the mirror is mounted in the container anyway, and the file can then be checked, read with line numbers that match, and commented freely. If the blocks stay: a check in `pixp.sh` before the first stage that counts apostrophes between the opening and the closing line of every block (must be 0), plus `bash -n` of every script.

## Part A: defects

| # | Severity | State | Where | What |
|---|---|---|---|---|
| 1 | high | CONFIRMED | `build/make-xplib.sh:131-153` | The cache key leaves out sources in sibling directories (all machine sources of the kernel): a changed file is "cached" |
| 2 | high | CONFIRMED | `scripts/build/lib.sh:19-21` | The status of `make-xplib.sh` is dropped; the result line counts three strings; exit 0 always |
| 3 | high | CONFIRMED | `scripts/build/kernel.sh:13, 20` | A kernel library that fails to compile leaves the old library, the kernel links with it, and the `kernels` stage passes |
| 4 | high | CONFIRMED (tried) | 41 scripts, `make-xplib.sh:200-1687` first | An apostrophe in a quoted container script; `bash -n` sees an odd count only; no check stage |
| 5 | high | CONFIRMED | `README.md:237-240`, `build/pixp.sh:56`, `build/README.md` | A first build cannot follow the README: nothing makes the build tree, `all` leaves out what the stages need, the steps "by hand" are not written |
| 6 | medium | CONFIRMED | `build/make-xplib.sh:133, 146-154` | Compiler options, the port's `makefile.def` and `armmk.inc`, the export number lists and the scripts are not in the key; the recipe date is set by hand and is of 2026-11-27 |
| 7 | medium | CONFIRMED | `build/make-xplib.sh:1083, 1650`; `build/make-card.sh:214, 229, 233`; `tools/manifest.py:135, 231` | `NAME.unresolved`, `.map`, `.pdb` are shared by images of the same base name (12 pairs now) |
| 8 | medium | CONFIRMED | `build/platforms/*.conf:5-12`, `scripts/common.sh:23-30`, `tools/manifest.py:41-51` | Two sources for where a platform's tree is: the `.conf` says `$HOME/pixp-build`, `common.sh` says `$PIXP_BUILD` |
| 9 | medium | CONFIRMED | `scripts/common.sh:37`, `build/xptree.sh:46-47` | The sync never removes: a file deleted from the repository stays in the mirror, in the view and in the build |
| 10 | medium | CONFIRMED | `scripts/common.sh:36`, `build/msvc.sh:60`, `tools/ntdiff.pl:242, 250-253` | Failures of the patch tools are hidden: an edit is not built and nothing says so |
| 11 | medium | mechanism CONFIRMED | `build/xpgen.sh:25, 116` and every `-newer`/`-nt` test | The header pass is skipped by file times, the sync keeps the repository's times, and the stamp is touched at the end of the pass |
| 12 | medium | CONFIRMED | `tools/manifest.py:79-102, 244-255`; `build/make-card.sh:160-281` | The card is verified by file names only, and most copies onto it are unchecked |
| 13 | medium | CONFIRMED | `build/make-xplib.sh:1646, 1661`; `build/make-mesalib.sh:89-102`; `build/make-mzimeja.sh:51-67` | Exit 0 after a failed link; Mesa and the IME link whatever compiled |
| 14 | medium | PLAUSIBLE | `scripts/build/lib.sh`, `kernel.sh`, `build/make-card.sh`, `build/xpgen.sh:29` | Only `pixp.sh` takes the lock: other entry points, and other sessions' half-made edits, meet a running build |
| 15 | medium | CONFIRMED | `build/make-card.sh:61, 107, 126, 188, 295`; 17 files | The ARM64 card needs the 32-bit tree and paths of the owner's disk; without them it is made smaller and only a note says so |
| 16 | medium | CONFIRMED | `tools/srcaudit.pl:70-104`; `.gitignore` | The audit misses a renamed file and a UTF-16 file, a copyright mark does not fail it, nothing runs it, and 5 patched files are not ignored |
| 17 | medium/low | CONFIRMED | `build/make-card.sh:126` | A module of Terminal Services that could not be signed still goes on the card |
| 18-34 | low | see below | | |

### 1. The cache key and sibling directories (`build/make-xplib.sh:131`)

Traced under (2) above.

- **Failure:** an edit of `kernel/X/arm*/…`, or of a file a `sources` names through `..\DIR\`, is reported as built and is not in the library, the kernel or the card. `NOCACHE=1` is the only cure, and one has to know to use it.
- **Fix:** as under (2). After the fix, build every `base/ntos`, `base/boot` and `base/hals` component once with `NOCACHE=1` on all three mirrors, since nobody knows which of today's libraries are stale.

### 2. `lib.sh` reports nothing as a failure (`scripts/build/lib.sh:19`)

Traced under (1).

- Also: `"$@"` goes to `env` (`:19`), so a word after the component that is not `NAME=VALUE` is run as the command in place of `bash make-xplib.sh` (`lib.sh arm64 base/ntos/ke/mp nocache` runs `nocache`). `$o` is unquoted in lines 20 and 21.
- `build/pixp.sh:87`, `s_drivers`, decides by `grep -q "wrote obj"` over the two lines `lib.sh` shows: a driver whose import library was written and whose link failed passes.

### 3. The kernels stage links stale libraries (`scripts/build/kernel.sh:13`)

`for c in "$@"; do ... lib.sh arm64 base/ntos/$c/$k | head -3; done`: the status is `head`'s, and it is not looked at.

- **Failure:** `make-xplib.sh:863` leaves before `ntlib` when a source fails, so `obj/xp/lib/base/ntos/ke/mp/ke.lib` stays as it was. `build/make-xpkernel.sh:44-48` takes whatever library is there, the link is good, `kernel.sh:20` finds `wrote obj/xp/kernel/` and exits 0. `pixp.sh` shows the last 6 lines of the stage's log (`PIXP_TAIL`), and the `1 CC FAIL` line of one of 22 libraries is long gone from them. The card then has a kernel without the change, and the stages `check` and `verify` pass.
- With finding 1 the same happens without any error at all.
- **Fix:** collect the status of each `lib.sh` (after finding 2) and stop before the link; or have `make-xpkernel.sh` refuse a library older than its component's last failed build (a `.failed` mark beside the stamp).
- Beside it: `ALL` (`:11`) has no `io/iomgr` and `io/pnpmgr`, which the kernel links (`make-xpkernel.sh:44`); the head says "every library".

### 5. A first build from the README

`README.md:237-240` gives four commands. What happens to someone who follows them:

1. `build/pixp.sh --platform arm64 all` stops at `:56`, "no build tree at ...": nothing makes `work64/RASPI` (the sync would, but the test is before it).
2. `build/set-trees.sh` (the links every script goes by) and `scripts/build/ntroot.sh` are not among the four commands; `local.conf.example` mentions the first.
3. `all` does not make what its own stages read: the host tools of `obj/host` (`tools/make-tools.sh`, `build/make-xpmidl.sh`), `ksarm.h` (`build/make-ksarm.sh`), the NT 4.0 run-time libraries in `obj/` and `obj/um`, the hive `SETUPREG.HIV` and the signing directory (taken from the **32-bit** tree by the ARM64 card, `make-card.sh:61, 115`), the CD data and `xpcd/list/cdfiles.txt` (made by `make-xpcddata.sh`, which only the `arm` platform's `LISTS` runs), the assemblies (`make-xpasms.sh`: no caller), the x86 files of ARM64 (`make-wow64x86.sh`, `make-wow64cpu.sh`: no caller), `luna.msstyles` (`make-xpthemes.sh`: no caller), the compilers (`get-msvc-arm64.sh`, `get-msvc-x86.sh`, `get-ucrt-arm64.sh`), the image `pixp-clang` (a Dockerfile of two lines quoted in `make-arm32lib.sh:9-12`).
4. `README.md:244` sends the reader to `build/README.md` for "the steps a first build needs by hand". That file is written by `tools/scriptmap.py` and is tables of scripts; it has no such steps.

- **Fix:** a stage `bootstrap` in `pixp.sh` that makes the tree and runs, in order, what is listed in 3 (each already has "there already" tests), with `arm64` depending on `arm`'s; and a section of real steps in a file `scriptmap.py` does not overwrite. Host programs to name there: docker, rsync, perl, python3, 7z, mtools, dosfstools, sfdisk, hivexregedit, openssl, zstd, `rb-cli`, `llvm-readobj`.

### 6. What else the key lacks (`build/make-xplib.sh:133`)

`XPLIB_RECIPE=2026-11-27` stands for "the scripts". Since that date `make-xplib.sh` and `msvc.sh` have 55 commits; `-volatile:ms` for the kernel (`:391`) is of 2026-12-30.

- Not in the key: `CLOPTS` and everything in `msvc.sh`; `ported/tools/makefile.def`, `makefile.plt` and `armmk.inc`, which give every component its defines (`k_hdr` reads `ported/$proj` only, `:152`); `sdk/defs/sp1/*.ord` and `*.named`, which number the exports (`:1551-1558`); the Perl tools that shape a link (`xpdeford.pl`, `xpownfirst.pl`, `xpdefdeco.pl`); `build/x86sup*.asm`.
- **Failure:** after such a change a tree holds objects of two recipes, and which is which is not recorded.
- **Fix:** hash the option strings that reach `cl` and `link` for the component (they are computed before the first compile: write them to the stamp), and the files above. Keep `XPLIB_RECIPE` for what cannot be seen that way.

### 7. One `.unresolved` for two images (`build/make-xplib.sh:1083`)

`SB=$NAME` names the files beside an image: `$IMG/$SB.unresolved`, `.map`, `.pdb`, `.link.err`, `.linked.def`. In `obj/xp/image` of the 32-bit tree these pairs share a base name: `mobsync` (dll, exe), `msacm32` (dll, drv), `mmsys` (cpl, dll), `sapi` (cpl, dll), `sfc` (dll, exe), `mstask` (dll, exe), `ups` (cpl, exe), `wdmaud` (drv, sys), `verifier`, `inetmgr`, `msinfo32`, `tshoot`.

- **Failure:** whichever linked last decides for both. `make-card.sh:214` and `manifest.py:231` then leave a whole image off the card because its namesake has unresolved names, or ship one with unresolved names because its namesake linked clean and emptied the file. `tools/xpdefdeco.pl` reads "the map of the last link of the image" (`:1120`) and gets the other image's.
- **Fix:** `SB=$NAME.$EXT` for every image (as for `.tlb` already), and the readers changed with it: `make-card.sh`, `manifest.py`, `build-xp.sh:96`, `scripts/build/parity.sh`, `depcheck.sh`.

### 8. Where a platform's tree is (`build/platforms/arm64.conf:5`)

`MIRROR`, `OBJ`, `XPCD`, `CARD_IMAGE` and `GOOD_CARD` are written with `$HOME/pixp-build`. `scripts/common.sh:15, 23-30` takes `PIXP_BUILD` from `build/local.conf`.

- **Failure:** with `PIXP_BUILD` anywhere else, `lib.sh` and `pixp_sync` work on `$PIXP_BUILD/work64/RASPI`, and `pixp.sh`, `build-xp.sh`, `make-card.sh` and `manifest.py` on `$HOME/pixp-build/work64/RASPI`.
- `manifest.py:49` reads the `.conf` with a regular expression and `os.path.expandvars`, so writing `MIRROR=$PIXP_BUILD/...` in the `.conf` is not enough: Python does not know `PIXP_BUILD` unless it is exported (pixp.sh exports it through `common.sh`; `manifest.py` run by hand has not).
- **Fix:** the `.conf` gives names relative to the build directory (`MIRROR_DIR=work64`), one function resolves them (in `common.sh`, used by `pixp_mirror`), and `manifest.py` asks the shell for the resolved values (`bash -c '. scripts/common.sh; . build/platforms/X.conf; declare -p ...'`).

### 9. Deleted files live on in the mirror (`scripts/common.sh:37`)

`rsync -a --files-from=-` copies what `git ls-files -co` lists and removes nothing.

- **Failure:** a header or source removed from `ported/` (so that XP's own is used again) stays in the mirror. `build/xptree.sh:46-47` decides by the list of the mirror's files that nothing changed, and the view keeps the link to the port's file. The owner's tree and a fresh tree then build different systems from the same commit.
- **Fix:** after the copy, remove from the mirror what the last sync put there and this one does not list (keep the list in `build-state/synced.lst`); nothing else in the mirror is touched, so `obj` and generated files are safe.

### 10. Patch failures that nobody sees

- `scripts/common.sh:36`: `nd.sh sync > /dev/null 2>&1`. When `ntdiff.pl update` cannot read a source tree (not mounted, moved) it skips the script and exits 3 (`ntdiff.pl:242`). The `.ntdiff` keeps the state before the edit, the mirror builds that, the cache key has not changed, and `lib.sh` prints the cached `wrote` line: the same appearance as (2), from another cause.
- `build/msvc.sh:60`: `perl ntdiff.pl apply /work /work/RASPI`, status not looked at. A contributor whose tree differs in one file gets "is not the file the script was made over" in a log and a build that goes on with the file missing or old.
- `tools/ntdiff.pl:250-253`: a file newer than its script and different is left alone with one line on standard error. In a mirror that is right for a file edited there by hand; it is also what happens when a `.ntdiff` arrives with an older time than the last apply (copied with its time kept, a clock set back).
- **Fix:** `pixp_sync` returns the status of `nd.sh sync` and prints its messages; `msvc.sh` ends the build on status 3 unless `PIXP_NTDIFF_MISSING_OK=1`; `apply` records the hash of the script each file was made from (a line in a side file) and decides by that, not by times.

### 11. The header pass and file times (`build/xpgen.sh:25`)

The pass runs when an input is `-newer` than `obj/xp/gen/.stamp`, and touches the stamp when it ends (`:116`). `rsync -a` gives a file in the mirror the time it has in the repository.

- **Failure:** edit `ported/public/.../x.w` while a pass runs in that mirror (it takes minutes), or before a pass that another session started without the file being synced: the file reaches the mirror later with a time older than the stamp, and the headers are never made again from it. There are three mirrors and several sessions, so "synced later" is the normal case, not the odd one.
- The same test by time is in `build/build-xp.sh:129` (`stale`), `:186` (`wine`), `make-xplib.sh:190` (`PRIME`), `make-mesalib.sh:65-67`, `make-arm32lib.sh:52`, `make-wow64cpu.sh:49`, `make-arm32x86.sh:25`.
- **Fix:** a content signature of the inputs in the stamp, as `make-ffmpeglib.sh:33-35` does it (that one is right). At the least, touch the stamp with the time the pass began.
- Beside it: the pass begins with `rm -rf $G` (`:29`). The lock (`make-xplib.sh:206`) holds other header passes off, not compiles that are already past it: they lose their headers in the middle (finding 14).

### 12. The card is verified by names (`tools/manifest.py:244`)

`card_files` (`:89-102`) lists names through `rb-cli ls`. A directory other than the setup source and its `system32` is one entry (`asms/`, `$oem$/`, `NT4APPS/`).

- **Failure:** `make-card.sh` has no `set -e`, and these copies have no test: `:160` (tag files), `:163` (loader), `:175`, `:179` (both kernels), `:185` (`smss.exe`, `ntdll.dll`), `:200`, `:204`, `:207`, `:215` (every built image; `k` is counted whether or not `cp` worked), `:230`, `:233`, `:235`, `:247` (`asms`), `:251-254`, `:262`, `:264`, `:271`, `:280-281`. A full disk after line 188 gives a card with empty or cut files, and `verify` passes it. The ARM64 card compares three files afterwards (`:461`); the 32-bit card none.
- **Fix:** `set -e` is too blunt here; a `put()` that copies and dies, used for every file; and `verify` comparing sizes with the tree (`rb-cli ls` gives them) for the rows of kind `comp`, `driver`, `wine`, `cd`.
- Beside it: `rb_ls` (`:80`) does not look at `rb-cli`'s status. In `verify` an unreadable card fails loudly (everything missing). In `seed` it turns every row into a gap and rewrites `files.tsv`.

### 13. Exit 0 after a failed link

- `make-xplib.sh:1661` prints `>> LINK FAILED: no image` and goes on; the quoted script ends with `case` statements, status 0. With `ALLOW_UNRESOLVED=1`, which `lib.sh` and `build-xplist.sh` always set, `make-xplib.sh` exits 0 with no image. `build-xplist.sh:23` catches it by the string; `lib.sh` and `pixp.sh one` do not.
- `:1646` keeps an image that is there and not empty when the link failed. Whether the linker under Wine removes the old output on a failure was not tried (PLAUSIBLE): if it does not, `manifest.py check` finds an image and an empty `.unresolved`, and an old image ships.
- `make-mesalib.sh:89-102`: "N of Mesa compiled, M not", then the objects that exist are linked with `-force`, the link's status is not read, and the last line says `wrote obj/xp/image/pixpgl.dll (0 bytes)` if need be. The `opengl` stage cannot fail.
- `make-mzimeja.sh:51-67`: a `CC FAIL` is counted and the link goes on with `-force:unresolved`; `LINK FAILED` is a line and no status. It is the third command of the 32-bit `LISTS` chain, which therefore goes on.
- **Fix:** `exit 1` in each of these places; in the two `-force` links, fail when a source failed.

### 14. One lock, many ways in

`pixp.sh:57` takes `$MIRROR/.pixp.lock`. `lib.sh`, `kernel.sh`, `runlist.sh`, `make-card.sh` run by hand, and the ARM64 card's use of the 32-bit mirror (`make-card.sh:126`) take none.

- `make-card.sh:138` removes and remakes `card-src-$P`: two cards of one platform at once destroy each other's files. A card made while a component links copies an image that is half written.
- `pixp_sync` copies the working files of the repository as they are at that second. Sessions that share the repository get each other's unfinished edits built into their component, and the cache then stamps the result good.
- **Fix:** `lib.sh` and `make-card.sh` take the same lock (shared for one component, exclusive for stages); the sync cannot be made safe against edits in progress, so say in `scripts/build/README.md` that a result line is of the repository as it was at the sync, and log `git status --short | md5sum` with it.

### 15. The owner's machine in the card

- `make-card.sh:107`: `EXTRA=${EXTRA64-/run/media/dani/BigDisk/pixp-apps64/disk}`; `:295` the same for `disk32`. Elsewhere the card is made "without the bundled programs" and one note says so (`:319`); the same for the wireless firmware (`:262`), PiBGInfo (`:273`), the IME (`:285`), the x86 files (`:257`): each a `note`, none a failure, and the manifest knows these only as directories.
- `:61, 115, 126, 371`: the ARM64 card reads `SETUPREG.HIV` and the signing keys from `work/RASPI/obj/xp` and signs in the 32-bit mirror.
- `:188`: `cp --update=none` needs coreutils 9.3; on an older system it fails and the message asks about a full disk.
- Paths of the owner's machine outside `local.conf`: 17 files, among them `build/xp-check.sh:28`, `build/get-apps.sh:59`, `build/apps-source.sh:31-32`, `tools/apps64/*.sh`, `tools/genkey.opt:17-18`, `tools/shortsigtest/run.sh:9`, `scripts/sp3/*`, `scripts/wine/parity-ref.sh:16`.
- The image `tenox7/msvc-arm32` is named in 63 places.
- **Fix:** `APPS64`, `EXTRA`, `WLANFW` in `local.conf.example` with no default on a named disk; a line at the end of `make-card.sh` that counts the "not on the card" notes and fails unless `PIXP_PARTIAL_CARD=1`; `PIXP_IMAGE` in one place.

### 16. What `srcaudit.pl` can miss

- **A renamed file.** `NEAR` (`:85-99`) compares only with tree files of the same base name. `foo.c` of a tree committed as `foo_arm.c` with one line changed is neither `SAME` nor `NEAR`.
- **A UTF-16 file** (many INFs): it holds NUL bytes, so `:76, 83` compare it byte for byte only. `ntdiff.pl:158` cannot make a script of such a file either ("binary, not its source"), so a changed UTF-16 INF can only be committed whole, and the audit cannot see it.
- `MARK` (a Microsoft or Digital copyright line and no tree file found) does not set the status (`:111`).
- Files under 200 bytes and files with fewer than 8 lines of more than 12 characters are not compared loosely.
- Nothing calls the audit: no hook, no stage (`grep` finds only documents).
- Five scripts whose file is not in `.gitignore`: `kernel/ps/psdelete.c`, and the `makefile` of `ported/base/fs/utils/rosdpart`, `ported/sdktools/pixpdisk`, `pixpperf`, `pixptemp`. After `nd.sh begin` on one of them, `git add -A` commits the whole file. (All 3,713 scripts carry their `#sha256` lines, and no tracked file has a script beside it.)
- **Fix:** index the tree's lines (a hash of each line of more than 20 characters to the files that hold it, built by `scan`) and report any tracked file with more than half of its lines in one tree file, whatever its name; decode UTF-16 before comparing; status 3 for `MARK` unless the file is in an allow list; a `pre-commit` hook that audits the staged files (`srcaudit.pl audit NTROOT FILE...` exists for it) and checks that every `X.ntdiff` has `/X` ignored.

### 17. Terminal Services modules not signed (`build/make-card.sh:126`)

`(... make-xptscert.sh) 2>&1 | grep -v ... | sed ... | tee -a "$LOG" || true`. `make-xptscert.sh` exits 1 and prints `NOT signed` for a module it could not sign; the pipeline and `|| true` drop the status. The comment above the line says Remote Desktop does not listen without the signature.

- **Fix:** `set -o pipefail` is on (`:38`), so drop `|| true` and die.

### 18-34: low

| # | State | Where | What |
|---|---|---|---|
| 18 | CONFIRMED | `build/make-xplib.sh:673, 675, 685, 831, 955, 1184` | "pass 0: X not made", "pass 1: X not made", `RC FAIL` of a library's resources, `LIB FAIL` of a second import library: said and passed over, the build is stamped good unless the string is one of six (`:1699`); `pass 0: ... not made` is not |
| 19 | CONFIRMED | `build/make-xplib.sh:1657`, `build/msvc.sh:273-280` | `ntver` failing five times prints to standard error and the image is still `wrote` and stamped: an image with subsystem version 6.02, which the kernel refuses |
| 20 | CONFIRMED | `build/make-xplib.sh:1128, 1136`, `build/make-xpkernel.sh:59` | `cl -EP ... 2> /dev/null | sed > x.def` inside the container, where only `set -u` is on: a failed preprocessor gives a short `.def` and an import library with fewer exports |
| 21 | CONFIRMED | `tools/ntdiff.pl:216-219, 244-247` | `make` and `update` do not apply the new script and compare: a file with both CRLF and LF line ends comes back all CRLF (`:159-160`). `update DIR` dies at the first script whose file was never applied. The head says "missing or older than its script"; the code writes when the text differs and the file is not newer |
| 22 | PLAUSIBLE | `scripts/build/nd.sh:8, 11` | `sync` goes one way, by time. A `.ntdiff` changed by a pull beside a plain file edited earlier: the edit is never written back, and the next `begin` removes the file. `read d` without `-r`, names unquoted |
| 23 | CONFIRMED | `build/make-card.sh:138-139, 332-338` | The product key, see "read closely" for what is right. Left open: `--keep-source`, or a kill that skips the trap, leaves `card-src-P/SRCDIR/winnt.sif` with the key until the next card (on `PIXP_CARD_TMP`, a removable disk here); `CARD_IMAGE` always has the key and `pixp.sh card` has no stripping form |
| 24 | CONFIRMED | `tools/strip-product-key.sh:46, 63-67, 116` | A `ProductKey` line in another form than `make-card.sh` writes (a comment after it, say) is not matched: the script says "holds no product key" and "done: no product key in IMAGE", and has not edited or scanned anything. Whether `rb-cli edit` writes file text into `IMAGE.strip.log` was not checked |
| 25 | for the owner | `tools/genkey.pl`, `tools/genkey.opt`, `docs/GENKEY.md` | The repository, which is public, carries a generator of product keys for XP and for products the port has nothing to do with (Windows 98 and 2000, Windows CE, Office for Mac, Office Communicator). It is documented and no build script calls it. Reported, not judged: whether it belongs in this repository is the owner's decision |
| 26 | CONFIRMED | `build/build-xp.sh:140, 154, 210`; `scripts/build/parity.sh:7` | `gaps` and `unresolved` append to `build/xp-components.lst` in the repository (two platforms at once interleave). `srcorder` reads `$W/BUILD-STATUS.txt` without making it (the 32-bit one is of 2026-11-25, ARM64 has none). `parity.sh` reads the repository's ignored copy, of 2026-12-24, which no script writes now |
| 27 | CONFIRMED | `tools/pixp*/make.sh`, `tools/piaudio/make.sh`, `tools/pi5upd/make.sh` (9) | `U=${1:-...}; rm -rf "$U"`: the output directory the caller names is removed whole. Nine near copies of one script |
| 28 | PLAUSIBLE | `scripts/hardware/arm32/kill.sh:6` | The pid file survives a restart of the machine; `kill -0` is then true for whoever has that pid, and it and its children are killed. Compare `/proc/$p/cmdline` first |
| 29 | CONFIRMED | `build/xp-check.sh:28`, `scripts/build/depcheck.sh:8` | Default tree `/run/media/dani/BigDisk/pixp-build/work/RASPI`; `llvm-readobj-18` by that exact name |
| 30 | CONFIRMED | `build/msvc.sh:195` | `obj/c4715.log` is appended to by every compile and never cut (150 KB now) |
| 31 | CONFIRMED | `tools/manifest.py:164-198` | `seed` writes `gap:not built` or `gap:unresolved` for whatever is missing that day, and `check` skips gaps: a regression that is seeded becomes a gap on record. Only the diff of `files.tsv` shows it. 4,893 of 8,951 rows are gaps on 32 bits (3,534 of them printer data) |
| 32 | CONFIRMED | `build/make-card.sh:385, 390, 396` | `$CAT ... $(cat "$T.files")`: names split at spaces, and one command line of some 9,000 paths; a long `PIXP_CARD_TMP` brings it near the limit |
| 33 | CONFIRMED | heads of scripts | Heads that no longer say what the script does: `lib.sh:7` ("the cache keys on sources, not on sources.inc"; it is nearer the reverse); `kernel.sh:5` ("every library"); `README.md:244` and `build/README.md` (finding 5); `parity.sh:2`; `ntdiff.pl:17`; `xp-check.sh:20` |
| 34 | CONFIRMED | `tools/tests/` | See the next section |

### The test programs (`tools/tests`, 14 files)

No script builds or runs them (`grep` finds no caller); each is compiled by hand and judged by eye.

- **Lists to compare, not tests:** `sp3test.c`, `sp3more.c`, `msitest.c`, `dhcppipe.c`, `fwtest.cpp`, `cocreate.c` print a line a call and exit 0 whatever was answered; the judgement is a `diff` against a real SP3. That is what their heads say. The last line `end` shows a run that did not die on the way (`sp3more.c:39`, `msitest.c:377` exit 1 on an exception; `sp3test.c` has no such filter and simply lacks `end`). `msitest.c:392` counts SQL errors and prints the count; the status stays 0. Anyone who scripts these must compare text, never the status.
- **`traptest.c`:** read whole. `teb`, `bkpt`, `xn`, `probe`, `clock` test what the head says, and each can tell "nothing shown" (status 2) from a pass. Three small things. The vectored handler (`:47-57`) continues any exception at the link register, and `teb`, `probe` and `clock` do not look at `g_seen`: an unexpected exception inside them is passed over. The command line is cut at the first space (`:199`), so a quoted path with a space gives the usage line. On ARM64 `xn` returns 0 with "nothing to show": a caller that counts statuses counts it as passed.
- **`bstrlock.c`:** status 1 on a deadlock, as claimed. Not judged: `start()` allocates `g_first` before the threads run; if that first allocation is already the "first look" for a debug channel in oleaut32, the test can no longer show the fault it was written for.
- **`grow.c`, `himem.c`, `vmmap.c`, `wscreg.c`:** tools with honest statuses. `rigagent.c` and `captext.c` were not read.

## Read closely and found right

- **Temporary names.** `/tmp/xplib`, `/tmp/xpk`, `/tmp/fw`, `/tmp/a64bin`, `/tmp/nttarget.sh` and the rest are inside `docker run --rm` containers, one each run: two builds do not meet there. On the host: `mktemp`, or `$$` in the name (`build-xp.sh:201`, `parity.sh:6`).
- **Destructive commands.** `make-card.sh:138` (`card-src-$P` is never empty), `wine-vendor.sh:23`, `apps64/*.sh`, `apps-release.sh:80` (`${X:?}`), `build-all.sh` (its `find -delete` spares exactly the six tracked files of `sdcard/root`). No `rm -rf "$X/"` with a variable that can be empty was found; finding 27 is the nearest.
- **The product key.** `productkey.txt` is outside the repository and is read in two places (`make-card.sh:332-337`, `tools/a64krn/run.sh:234-238`): into a shell variable, checked for its form, written by the `printf` builtin (not on any command line), unset. The message on a malformed key names the file, not the content. `winnt.sif` is left out of the catalogs (`:381`) and out of the copy of the setup INFs (`:168`). The sync goes from the repository to the mirror only, so nothing of a card comes back. `strip-product-key.sh` edits the line, overwrites every remaining copy in the image in ASCII and UTF-16, both cases, checks again and fails closed; its temporary files are shredded. `xpcardcmp.pl` unpacks cards into a directory it removes.
- **`ntdiff.pl` round trip.** Every `=` line a script gets was compared (`eq`) with the target text when it was made, so a script cannot copy a wrong line; `spill` writes through a temporary name; the hash cache is keyed on size and time and written by rename. A changed source file is refused by its hash, by tree, and the port's file is not written (finding 10 is about what happens next).
- **The image ownership record** (`make-xplib.sh:62-94, 1691-1697`) and the libkey chain (`:158-170`): a component is rebuilt when a library it names was rebuilt, and only then.
- **`build-xplist.sh`** decides by strings, but by the right ones (`LIB FAIL`, `LINK FAILED` first), and `xp-check.sh regress` stops a `components` stage in which something that built before fails.
- **`pixp.sh`:** the lock, the sync before the first stage, `stage()` keeping the command's own status, `set -uo pipefail`. `make-card.sh:468-469, 473` read `PIPESTATUS` correctly.
- **Partition arithmetic.** ARM64: 4 KB clusters counted as `mformat -c 8` makes them, 2% and 12 MB for the tables, 1,224 MB spare, the table 2 MB before; `--disk-mb` is refused when smaller. 32 bits: formatted for 32 GB, cut by `xpfatfit.pl` (not read) to the files and `SLACK_MB`.
- **`make-ffmpeglib.sh`:** a cache by content of every input and of the script itself. The model for finding 11.
- **`build/srcmacro.sh`** (read whole): conditions, includes, self-referring definitions and `$(X:a=b)` as nmake has them; `[command]` is always false, which is said.

## Part B: a platform `riscv64`

### (a) Where an architecture is named, and what should be a property

`.conf` = belongs in `build/platforms/NAME.conf`; `tc` = belongs in a toolchain file (section c).

| Where | Says | Is really | Move to |
|---|---|---|---|
| `scripts/common.sh:23-30` `pixp_mirror` | `arm64 → work64`, `arm → work`, `x86 → work86` | The directory of a platform's tree | `.conf` (`MIRROR_DIR`), finding 8 |
| `build/arch.sh:16` | The name of the directory above the tree decides `PIXP_ARCH` | The same fact, read backwards | A file `.platform` in the tree, written by the sync |
| `build/arch.sh:33-37` | Any tree but `arm` takes `sdkt`, `tmpt`, `vc6` and `obj/host` from the 32-bit tree | "Host tools come from platform X" | `.conf` (`HOST_FROM=arm`) |
| `scripts/build/lib.sh:11, 18` | `case arm64|arm|arm32|x86`, **default `arm64`**; 6 jobs for x86 | A platform name; an unknown one (`riscv64`) is taken for the component and built for ARM64 | Accept any name with a `.conf`; no default |
| `scripts/build/kernel.sh`, `closure.sh`, `depcheck.sh`, `parity.sh`, `restamp.sh`, `runlist.sh:6` | `arm64` and `work64` written out | The platform | An argument |
| `build/msvc.sh:17-54` | `A`, `AU`, `MACH`; wrappers that turn `-machine:arm` into the real one | Directory name, macro prefix, linker machine; and a patch for scripts that write `-machine:arm` | `tc`; write `-machine:$MACH` in `make-mesalib.sh:95-97`, `make-ffmpeglib.sh:88-89`, `make-mzimeja.sh:61` |
| `build/msvc.sh:74` | `-D_ARM_=1` | The machine define of the NT 4.0 path | `tc` |
| `build/srcmacro.sh:366` | `ARM64=1`, `386=1`, else `ARM=1 ARM32=1`; `TARGETCPU` | The machine macros nmake starts with | `.conf` (`NMAKE_MACROS="RISCV64=1 TARGETCPU=RISCV64"`) |
| `build/make-xplib.sh:455-464` | `ARM=1` always, `ARM64=1` or `ARM32=1` | The same, for `makefile.inc` rules | The same `.conf` value |
| `build/make-xplib.sh:544` | `TLBA=i386`, `ia64` for arm64 | "Type libraries of a 32-bit or a 64-bit machine" | `.conf` (`BITS=64`) |
| `build/make-xplib.sh:1123` | `xpdef64.pl` for arm64 | 64 bits | `BITS` |
| `build/make-xplib.sh:1464, 1471-1483` | `amd64/coffbase.txt`; bases moved above 4 GB; `user32` at `0x1E9E00000` | 64 bits; "the linker bases nothing below 4 GB"; WOW64's rule for user32 | `BITS`, `tc`, `.conf` (`HAS_WOW64`) |
| `build/make-xplib.sh:346, 358, 361, 1114, 1139, 1151, 1237, 1278-1300, 1516-1519, 1537` | `$A = i386` | Decorated names with argument sizes, MASM, SafeSEH: properties of x86 alone | Stay as x86 cases |
| `build/make-xplib.sh:391` | `-volatile:ms` unless i386 | "This compiler's `volatile` does not order" | `tc` |
| `build/make-xplib.sh:1533-1546`, `make-xpkernel.sh:32-39` | `libcntpr.lib` of NT 4.0 for arm, seven libraries for arm64, the tree's own for x86 | The kernel's C run-time | `.conf` (`KERNEL_CRT`) |
| `build/make-xpkernel.sh:32-34` | `MACH`, `armdef.src`/`arm64def.src`, base `0x80400000`/`0xFFFFF80000800000` | Exports of the machine and the kernel's base | `.conf` (`KERNEL_DEFSRC`, `KERNEL_BASE`) |
| `build/make-xpsetupldr.sh:54-55`, `make-xposloader.sh:60-61` | `-machine:arm`, native, `SlInit`, base, `pe2img -rom`; or `efi_application`, `main` | "Started by ARC firmware" or "an EFI program" (the same two things as the loader's sources, batch 1) | `.conf` (`LOADER=arc|efi`) |
| `build/build.sh`, `build/make-arcfw64.sh:23, 45, 80` | One script each; `arcfw/arm64/X.c` in place of `arcfw/arm/X.c` | The firmware of a board | `.conf` `FIRMWARE=` has it already; a UEFI-only platform sets it empty |
| `build/platforms/*.conf` | `DRIVERS`, `WPP`, `SKIP_COMPONENTS`, `ALSO_COMPONENTS`, `FIRMWARE`, `KERNELS`, `LISTS` | Already properties | Good as it is; `KERNELS` of `arm` and `arm64` differ only because `kernel.sh` knows ARM64 alone |
| `build/make-card.sh:72-111` | `case $P`: label, firmware, Pi files, loader names, `NEED`, `WANT`, `ALWAYS`, x86 files, programs | The card of a platform | `.conf`, or a file `build/platforms/NAME.card` sourced there |
| `build/make-card.sh:152-159` | `@32:`/`@64:` lines of `config.txt`; `EFI/BOOT/BOOTAA64.EFI` | A Pi's `config.txt`; the EFI name of the machine | `.conf` (`EFI_BOOT_NAME=BOOTRISCV64.EFI`), in `tools/xptxt64.pl:57` too |
| `build/make-card.sh:422-463` | Two ways to make the image | "Volume grown by the firmware" or "partition as large as its files" | Two functions, chosen by `.conf` |
| `build/make-card.sh:61, 126, 371` | The hive and the signing tools of `work/RASPI` | Host-side products | `HOST_FROM` |
| `build/make-xptxtsetup.sh:116-241` | ARM64's lists are made from the 32-bit ones by `sed`: `.arm` to `.arm64`, `\arm` to `\arm64`, HAL `arm64_mp`, the INFs of `drivers/inf/arm64` | The INF decoration of the platform, its source directory, its HAL entries, its INF directory | `.conf` (`INF_SUFFIX`, `SRCDIR`, `INFDIR` are there; `HAL_ENTRIES`) and one generator instead of a second pass over the first platform's output |
| `tools/manifest.py:73` | Leaves out `[SourceDisksFiles.x86|ia64|amd64]` | "Sections of other machines" | Leave out every decorated section but the platform's own |
| `build/manifest/files.tsv`, `not-for.tsv` | One column a platform | Right; `seed` adds the column | — |
| `tools/pe2img.c:158, 397-414, 426` | Writes machine `0x1c4`; relocation types 3, 10 and 7 as `THUMB_MOV32`; no ELF for PE32+ | Machine number; type 7 on RISC-V is `RISCV_LOW12I` (5 is `HIGH20`, 8 `LOW12S`) | Switch on the machine of the image |
| `tools/apps64/pever.pl:10-12`, `scripts/wine/peinfo.py:10` | `0xAA64`, `0x1C4` | Machine numbers | A table with `0x5064` (RISCV64) |
| `tools/xpinfarm.pl`, `xpinfaudit.pl` (`XPINF_ARCH`) | The platform name as the decoration | Right in kind | — |
| `build/make-arm32lib.sh:47`, `make-wow64cpu.sh:45`, `make-sdk.sh:59-66` | `thumbv7-windows-msvc`, `aarch64-windows-msvc` | clang target triples | `tc`; and the x86 processor (Box86/Box64) has no RISC-V translator in the port: an interpreter, or no x86 programs at first |
| `tools/pi4`, `tools/pi5`, `tools/a64krn`, `a64ldr`, `a64unwind`, `scripts/hardware/*` | Test rigs of one machine each | Rigs | New ones for a `virt` machine of RISC-V; nothing to share but `common.sh` |

### (b) Every assumption that the compiler is Microsoft's

RISC-V first, the others the same. **Two questions decide the toolchain before any script is touched, and neither was verified here:**

1. Can the clang and lld-link of the release in use write PE/COFF objects and images for RISC-V 64 (machine `0x5064`) at all? If not, the way is EDK2's: ELF objects, GNU ld, and a converter to PE, and then import libraries, `.def` files, resources and delay loading have to be done by the port's own tools.
2. `__try`/`__except`/`__finally`. clang compiles them for x86, x64 and ARM64. The whole of NT is written with them. A machine for which the compiler has no structured exception handling, and for which nobody has defined the unwind data (`.pdata`), is a compiler project before it is a port. The same question for MIPS, Alpha and PowerPC with a modern compiler; the NT 4.0 compilers for those exist, but compile 1996 C.

What the scripts assume, by tool:

| Tool | Where | Assumption |
|---|---|---|
| `cl` options | `build/msvc.sh:109`, `build/make-xplib.sh:352-391` | `-Zl -Zp8 -Zc:wchar_t- -Zc:forScope- -GS- -Gy -O2 -Oy- -Z7 -W3 -GR- -Zc:sizedDealloc- -Zc:threadSafeInit- -Zc:tlsGuards- -Zc:twoPhase- -wd… -EHa -FI -Fo -TP -Oi- -volatile:ms -arch:IA32 -std:c++20 -permissive`. `clang-cl` takes most; `-volatile:ms` and `-Zc:twoPhase-` behaviour, and the MSVC 7 C++ the tree needs (implicit `int`, no `typename`, member pointers without `&`), must be tried |
| `cl -EP` | `msvc.sh:224`; `make-xplib.sh:432-435, 622, 1128, 1136`; `make-xpkernel.sh:59`; `xpnmk.sh` | The C preprocessor for `.def`, `.mof`, `.asm` and makefile rules, with `-Tc` |
| `cl` messages | `msvc.sh:185-195` (`error C2712`, `C4715`), `make-xplib.sh:860` (`C4013` ...) | Decisions taken on message numbers: the `-EHa` to `-EHsc` retry is one |
| `cl -FA -Fa` | `build/make-ksarm.sh:36-40`, `build/nttarget.sh:269-281` | Structure offsets for assembler are read out of the compiler's **armasm listing** (`DCD`, `DCQ` lines). Another compiler: `offsetof` printed by a host program, or `-S` and another pattern |
| Assembler | `msvc.sh:205-226` `ntas` | `cl -EP` then `armasm -g` (armasm64) with the SDK's `kxarm.h`/`kxarm64.h` macros (`KXARM`, `:205`); `ml -coff -Cx -Zm` for x86 with a `sed` over the source (`:220`). Sources in armasm syntax: 53 files under `*/arm/`, 46 under `*/arm64/`; MASM: 4 and `build/x86sup*.asm`. A RISC-V port writes its assembler new, in the syntax of its assembler, with its own prolog and unwind macros: nothing is converted, but `ntas` needs a third branch and `cppnames.asm` (`make-xplib.sh:1120, 1162`, written by `tools/xpdefdeco.pl` in armasm syntax) a third form |
| `lib` | `msvc.sh:247-255`; `make-xplib.sh:923-933, 1137-1206, 1268, 1582, 1620-1642` | `-def -name -machine -out` for import libraries, `-list`, `-extract`, merging libraries, and the rule "the last definition wins, so objects go in reverse" (`:244-251`). `llvm-lib` has no `-extract` |
| `link` options | `make-xplib.sh:1565-1567`, `make-xpkernel.sh:90-93`, loaders, firmware | `-machine -release -opt:ref,noicf -driver -subsystem -dll -entry -base -nodefaultlib -version -osversion -debug -pdb -map -def -implib -out -force:unresolved -force:multiple -delayload -include -wholearchive -merge -safeseh:no -ignore -fixed:no` |
| `link` messages and map | `make-xplib.sh:1571, 1592, 1650-1653`; `tools/xpownfirst.pl`, `xpdefdeco.pl`, `xpdef64.pl`, `xpsrcorder.pl` | `LNK2001`, `LNK2019`, `LNK2005`, `LNK1120`, `.def : error LNK2001`; the layout of Microsoft's `.map`; Microsoft's decorated C++ names |
| `link -dump -symbols` | `make-xplib.sh:1427, 1451, 1500` | The text `External | name` |
| Behaviour of the linker | `make-xplib.sh:1467-1483`, `make-arcfw64.sh:79-83`, `msvc.sh:265-280` | "No 64-bit image below 4 GB" (LNK1355) and "writes subsystem version 6.02 whatever it is told", both repaired by `pe2img`; `.rsrc` of a driver made discardable, repaired by `pekeepsection.pl` |
| `rc`, `cvtres` | `make-xplib.sh:872, 955, 1358, 1410`; `build/rc.sh` | `rc -fo -I -n`; the linker turns `.res` into an object for its machine. `llvm-rc` and `llvm-cvtres` exist; whether for this machine is question 1 again |
| `mc`, MIDL, `mofcomp`, `hextract`, `genlvl` ... | `tools/host.sh`, `obj/host` | Not the target's concern: they are 32-bit ARM programs run on an ARM Wine. But MIDL writes stubs for a machine: a 64-bit target takes the `ia64` ones as ARM64 does (`make-xplib.sh:544`), and the interpreter side in `rpcrt4` needs the new machine's calling convention |
| The image | 63 places | `tenox7/msvc-arm32`, its `wine-msvc` wrapper (`msvc.sh:23-24` edits it with `sed` and checks that the edit took) |

### (c) The smallest abstraction

One file a toolchain, `build/toolchains/msvc.sh` and `build/toolchains/clang.sh`, sourced by `build/msvc.sh` (which keeps `ntcc`, `ntas`, `ntlib`, `par` as the names everything calls). Each defines the same dozen functions, and the callers stop writing option letters:

| Function | Replaces |
|---|---|
| `tc_cc OBJ SRC FLAGS...` | `cl $CLOPTS ... -Fo` and the C2712 retry |
| `tc_cpp OUT SRC FLAGS...` | every `cl -EP` |
| `tc_as OBJ SRC FLAGS...` | `ntas`'s three branches |
| `tc_ar LIB OBJ...`, `tc_ar_list LIB`, `tc_ar_extract LIB MEMBER OUT` | `lib -out`, `-list`, `-extract`, and the order rule |
| `tc_implib DEF NAME OUT [OBJ...]` | `lib -def -name` |
| `tc_link` with named arguments (`kind=dll|exe|driver|efi`, `subsystem`, `entry`, `base`, `def`, `map`, `out`, `implib`, `delay`, `include`, `whole`, `merge`, `allow_unresolved`, `allow_multiple`) | the three long `link` lines |
| `tc_unresolved LOG`, `tc_missing_exports LOG`, `tc_duplicates LOG` | the `LNK` greps |
| `tc_externals OBJ_OR_LIB` | `link -dump -symbols` and its `sed` |
| `tc_rc RES RC FLAGS...` | `rc -fo` |
| `tc_fix_image IMAGE` | `ntver`, `pekeepsection`, the 4 GB move |
| variables `A`, `AU`, `MACH`, `PE_MACHINE`, `BITS`, `TC_VOLATILE_MS`, `TC_DEFINES` | `msvc.sh:17-54, 74` |

And these keys in a platform's `.conf`, beside what is there: `MIRROR_DIR`, `TOOLCHAIN`, `BITS`, `NMAKE_MACROS`, `HOST_FROM`, `KERNEL_BASE`, `KERNEL_DEFSRC`, `KERNEL_CRT`, `LOADER`, `EFI_BOOT_NAME`, `INF_SUFFIX`, `HAL_ENTRIES`, `HAS_WOW64`, and the card's lists.

The map readers (`xpownfirst.pl`, `xpdefdeco.pl`, `xpsrcorder.pl`) are the part that does not fit a small interface: with lld they need its map format, or the same facts from `llvm-nm`.

### (d) Steps, in order

1. **Answer the two questions of (b)** with a ten-line C file: an object, a DLL with an export and an import, a `__try`. Everything below depends on the answers.
2. **Findings 1, 2, 4, 8 of part A first.** A port is brought up with hundreds of one-component builds; they must not lie.
3. **`scripts/common.sh`, `build/arch.sh`, `scripts/build/lib.sh`, `kernel.sh`, `runlist.sh`:** a platform is any name with a `.conf`; no table of three, no default. `kernel.sh` takes the platform.
4. **`build/toolchains/msvc.sh`:** move what is in `msvc.sh:17-54, 109, 175-255` and the `link`/`lib`/`rc` lines of `make-xplib.sh`, `make-xpkernel.sh`, `make-xpsetupldr.sh`, `make-xposloader.sh` behind the functions of (c), with no change of behaviour. Build both ARM ports and compare the cards with the last good ones (`pixp.sh compare`): this is the test of the abstraction.
5. **`build/toolchains/clang.sh` and its image** (a Dockerfile in the repository this time, `build/images/`), proved on ARM64 first, where the result can be compared with Microsoft's: one library, `ntdll`, the kernel.
6. **`build/platforms/riscv64.conf`** with the keys of (c); `tools/manifest.py seed` for the column; `build/manifest/not-for.tsv` rows for the Pi's files.
7. **`build/srcmacro.sh:366`, `make-xplib.sh:455-464`:** the machine macros from the `.conf`. In the tree: `ported/tools/makefile.def`, `makefile.plt`, a `riscv64mk.inc` beside `armmk.inc` (batch 4's ground, named here because `srcmacro.sh` reads them).
8. **`tools/pe2img.c`, `pever.pl`, `peinfo.py`, `xpcardcmp.pl`:** the machine number and the RISC-V relocation types. `make-tools.sh` rebuilds `pe2img`.
9. **`build/make-ksarm.sh`:** offsets without an assembler listing.
10. **`make-xpkernel.sh`, the two loader scripts:** bases, export file, C run-time and loader kind from the `.conf`. A UEFI machine needs no `FIRMWARE`.
11. **`build/make-xptxtsetup.sh`:** one generator of the lists with the decoration, source directory and HAL entries of the platform, in place of the `sed` pass at `:116-241`; `drivers/inf/riscv64`.
12. **`build/make-card.sh`:** the `case $P` at `:72-111` and `:422-463` into the platform's files; `EFI_BOOT_NAME`.
13. **A rig:** `tools/rv64` after `tools/a64krn` (QEMU `virt`, EDK2), and `scripts/hardware/riscv64`.
14. **`build/xp-components.lst`:** the kernel, the HAL, the loaders, `ntdll`, text setup first, with `SKIP_COMPONENTS` for everything else, and the list widened as the tree compiles. `pixp.sh diff --against arm64` then says what is left.

## What was read

**Every line:** `build/make-xplib.sh`, `build/build-xp.sh`, `build/build-xplist.sh`, `build/pixp.sh`, `build/make-card.sh`, `build/msvc.sh`, `build/arch.sh`, `build/xptree.sh`, `build/xpgen.sh`, `build/xp-check.sh`, `build/make-xpkernel.sh`, `build/set-trees.sh`, `build/srcmacro.sh`, `build/platforms/*.conf`, `build/local.conf.example`, `build/README.md`; `scripts/common.sh`, `scripts/build/lib.sh`, `kernel.sh`, `nd.sh`, `ntroot.sh`, `ov.sh`, `closure.sh`, `depcheck.sh`, `restamp.sh`, `runlist.sh`, `cdget.sh`, `parity.sh`; `tools/manifest.py`, `tools/ntdiff.pl`, `tools/srcaudit.pl`, `tools/strip-product-key.sh`, `tools/host.sh`; `tools/tests/traptest.c`.

**In part** (the lines that compile, link, cache, fail or name a machine, found by search, and what is around them): `build/make-winelib.sh`, `make-arcfw64.sh`, `build.sh`, `make-xpsetupldr.sh`, `make-xposloader.sh`, `make-mesalib.sh`, `make-ffmpeglib.sh`, `make-arm32lib.sh`, `make-wow64cpu.sh`, `make-mzimeja.sh`, `make-diskpart.sh`, `make-xptscert.sh`, `make-xptxtsetup.sh`, `make-arm32x86.sh`, `build-all.sh`, `build-update.sh`, `run.sh`, `make-xpcard.sh`; `tools/pe2img.c`, `tools/srccheck.sh`, the heads of `tools/genkey.pl` and `genkey.opt`, `tools/xpcardcmp.pl`, the nine `tools/*/make.sh`; in `tools/tests`: `bstrlock.c` and the result lines of the others.

**Searched only** (for absolute paths, destructive commands, machine names, temporary names, quoted blocks, callers): the rest of `build/` (among it `xpnmk.sh`, `nmk.awk`, `nttarget.sh`, `build-nt.sh`, `make-dll.sh`, `make-exe.sh`, `make-driver.sh`, `make-lib.sh`, `mkgen.sh`, `incdirs.sh`, the `get-*.sh` and `apps-*.sh`), all of `scripts/debug`, `scripts/hardware`, `scripts/runtime`, `scripts/sp3`, `scripts/wine`, `scripts/drivers`, `scripts/build/porting`, and the Perl and Python tools of `tools/` not named above (about 60, among them `xpsetupfiles.pl`, `xpsetupgaps.pl`, `xpdrivercab.pl`, `xpmakecat.pl`, `xpfatfit.pl`, `xpdeford.pl`, `xpownfirst.pl`), `tools/hive`, `tools/midl`, `tools/wine`, `tools/apps64`, `tools/a64krn`, `tools/a64ldr`, `tools/a64unwind`, `tools/pi4`, `tools/pi5`.

**Not read:** `build/qemu/*.c` (the device models of the project's QEMU, about 1,500 lines), `tools/tests/rigagent.c` and `captext.c`, `tools/hive/*.c`, the data files (`xp-components.lst`, `files.tsv` beyond counts, the `.lst`, `.sed`, `.reg` files).

**Could not be judged without a run:** whether the linker under Wine removes an old image when a link fails (finding 13); what `rb-cli edit` writes to the strip log (24); whether `bstrlock` can still show its fault; how often the orders of events of findings 11 and 14 happen; `xpfatfit.pl`'s arithmetic; and the two questions of part B (b), which decide the toolchain of a new port.

So "nothing found" in a file of the last three groups means "not looked at closely", not "found right". The nmake emulation (`xpnmk.sh`, `nmk.awk`, 1,160 lines) is the largest piece that decides what gets built and was not read line by line.
