# Batch 5b: what batch 4 left, and the network, security, management, Internet, Terminal Services, driver and setup trees

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 898b74f9. Nothing was built, run or changed. Everything here comes from reading.

- **CONFIRMED**: traced in the source from cause to effect.
- **PLAUSIBLE**: the code allows it, but it needs a run, or depends on what is named.
- Paths are relative to the repository. `xp:` is the XP SP1 tree `~/pixp-src/xpsp1`. Line numbers are those of the applied file.
- Left out because already recorded: everything in `GAPS.md`, `ARCH-CASES.md`, `docs/SP3-EXPORTS.md` and the tables of `docs/review/README.md` (so nothing on the SP3 functions of the DHCP client, the Installer, the firewall list, rasman and RPC, which were reviewed on 2026-12-30; `msi3.cpp`, `msi3p.cpp` and `dhcp\client\nt\sp3.c` were not read again).
- The area is about 2,470 files with 59,000 lines of the port's. Not all of it was read line by line; the last section says exactly what was and what was not. Read that section before taking "no finding" in a directory for "found right".

## The area, by directory

`.ntdiff` = an edit script (its `+` lines counted); whole = a file of the port's own (all lines counted).

| Directory | Patches, + lines | Whole files, lines | Read |
|---|---|---|---|
| `ported/base/fs/exfat` | 1, 15 | 10, 5,201 | in full, every line |
| `ported/base/fs/rdr2`, `remotefs`, `utils` | 100, 55 | 8, 378 | the patches in full; `utils/rosdpart` (the DiskPart shim, 378) not |
| `ported/base/ntsetup/pixpsetup` | 0 | 3, 3,522 | `pixpsetup.c` in full; the resource script and manifest not |
| `ported/base/arm32/cpu` | 0 | 7, 1,121 | `glue.c`, `libc.c`, `math.c`, `pixp_prot.h` in full (`arm/*.S`, `arm32cpu.h` were batch 4's) |
| `ported/base/ntsetup/pidgen/lib/shortsig` | 1, 0 | 5, 628 | in full |
| `ported/base/win32/fusion` | 23, 115 | 0 | in full |
| `ported/base/delayload` | 1, 155 | 3, 40 | in full, with the applied `delayhlp.cpp` |
| `ported/base/crts/crtw32/eh` (frame handler) | 9, 567 | 6, 425 | `arm/trnsctrl.cpp`, `arm/ehstate.cpp`, `arm64/handlers.asm` in full; `frame.cpp` lines 186-760, 1060-1120, 1205-1722 of 2,155; `arm/handlers.asm` its first routine; `rtti.cpp`, `ehvec*.cpp` not |
| `ported/net` | 223, 1,187 | 40, 13,734 | every patch; of the whole files see "What was read" |
| `ported/ds` | 191, 1,953 | 30, 7,030 | every patch; whole files in part |
| `ported/admin` | 244, 2,128 | 10, 4,973 | every patch but the Installer's SP3 parts; `msi3*.cpp` not |
| `ported/inetcore` | 640, 508 | 8, 1,321 | every patch; `feature.cxx`, `compat.cxx` in full; the thunks by their head |
| `ported/inetsrv` | 56, 592 | 6, 966 | the patches by their `+` lines (the first 260 of 590 closely); `pixpftp.c` in part |
| `ported/termsrv` | 886, 171 | 1, 20 | every `+` line; 845 of the patches add none |
| `ported/drivers` | 54, 352 | 9, 1,252 | every patch; `shadow.c` half, `portarm.c`, `pkcryptk.cpp` in full, `audstub.c` its head |
| `ported/mergedcomponents` | 21, 1,476 | 2, 27 | the two advapi32 patches, `sysoc`, `syssetup`, `txtsetup`, `layout` (its additions on certificates), `hivesys` by its services and comments; `hivesft` searched for settings, its 600 lines of time zones not read |
| `ported/tools` | 6, 205 | 0 | in full |

## Part A: defects

| # | Severity | State | Port | Where | What |
|---|---|---|---|---|---|
| 1 | high | CONFIRMED | both | `ported/base/ntsetup/syssetup/cmdline.c:2157, 2248`; `ported/mergedcomponents/setupinfs/layout.inx:6457-6458`; `sign/`, `sdk/driversign/keys` | Two roots whose private keys are published are installed as roots of the machine for every purpose: anybody on the network path can pass for any HTTPS site |
| 2 | medium | CONFIRMED | both | `ported/base/fs/exfat/info.c:87-88` | exFAT: a file being mapped and another handle of it being closed stop each other, and with them the volume |
| 3 | medium | CONFIRMED | both | `ported/base/crts/crtw32/eh/frame.cpp:1433, 1517`; `arm/trnsctrl.cpp:233-248` | C++: frames below a catch are unwound a second time when the catch rethrows or throws: a `__finally` of C runs twice |
| 4 | medium | PLAUSIBLE | both | `ported/base/fs/exfat/info.c:339-343`; `rw.c:458`; `mount.c:551-552` | exFAT: after a move to another directory a flush or lock of the volume can walk a freed list entry |
| 5 | low | CONFIRMED | both | `ported/base/fs/exfat/fcb.c:239-244`; `info.c:479-482`; `create.c:420-434` | exFAT: a truncation frees the clusters on the disk before the entry stops naming them |
| 6 | low | CONFIRMED | both | `ported/base/fs/exfat/create.c:199`; `mount.c:706` | exFAT: the lock taken for a removal does not refuse an open |
| 7 | low | PLAUSIBLE | both | `ported/base/fs/exfat/create.c:605-611`; `mount.c:398` | exFAT: the clean mark is written before the device is flushed; a TexFAT volume on its second FAT never verifies |
| 8 | low | CONFIRMED | both | `ported/base/crts/crtw32/eh/frame.cpp:174-177, 443, 1467, 2151` | `uncaught_exception()` is always false |
| 9 | low | PLAUSIBLE | both | `ported/base/crts/crtw32/eh/arm/trnsctrl.cpp:138-162`; `frame.cpp:1585, 1683-1709` | Leaving a catch that is inside a catch straight to the function skips the outer catch's ending |
| 10 | low | CONFIRMED | both | `build/make-card.sh:341`; `ported/base/ntsetup/pixpsetup/pixpsetup.c:3064-3065, 3350-3351` | Every installed system has the driver signing policy "Ignore" |
| 11 | low | CONFIRMED | both | `ported/mergedcomponents/setupinfs/hivesys.inx:4108-4109`; `ported/ds/security/services/w32time/w32time/register.cpp:125-126` | The time service may set the clock by any amount from an unauthenticated server |
| 12 | low | CONFIRMED | both | `ported/inetcore/urlmon/zones/feature.cxx:137-200, 263-265` | A thread that existed before the feature controls were first asked has all of them off |
| 13 | low | CONFIRMED | both | `ported/ds/security/rsa32/rsapub.c:78-103, 178-251` | RSA private key operations are bit-serial and without the Chinese remainder theorem: seconds for 2048 bits on a Pi, and not constant in time |
| 14 | low | CONFIRMED | both | `ported/net/tcpip/commands/tftp/tftp.c:207`; `nslookup/nslookup.c:695-699, 867`; `ftp/ftp.c:644, 1430` | The port's own tftp, nslookup and ftp: unbounded copies of arguments, an unchecked length of an answer, `mget` names with a drive |
| 15 | low | PLAUSIBLE | ARM32 | `ported/base/arm32/cpu/glue.c:133-146`; `libc.c:43, 150` | Box86 adapter: a spin lock held across a system service; alignment of `posix_memalign` ignored; nothing is ever unmapped |
| 16 | low | PLAUSIBLE | both | `ported/base/ntsetup/pixpsetup/pixpsetup.c:1224, 1318-1324, 3296-3440` | pixpsetup: a fault anywhere restarts setup at every boot; one path buffer can overflow |

### 1. The test roots are roots for everything

- **Where:** GUI setup installs `testroot.cer` (XP's own code, `cmdline.c:2157`, because `layout.inx:6457` lists the file) and, added by the port, `pixpdev.cer` (`cmdline.c:2248`). `SetupAddOrRemoveTestCertificate` puts a certificate into the local machine's `ROOT` store as it is (`xp:base/ntsetup/syssetup/crypto.c:427-431, 504`). `sign/testroot.cer` has basic constraints and key usage and no extended key usage, and nothing sets a usage property on it in the store. `sign/testroot.key`, `sign/signer.key` and the keys of `sdk/driversign` are in the public repository, on purpose (`sign/README.md`: "The private keys are public").
- **What follows:** the README draws the conclusion for catalogs ("a signature under this root says nothing about who made it"). It holds for every other use of a root as well. Anybody can issue, under *PiXP Test Root*, a server certificate for any name, and schannel, wininet, winhttp and crypt32 of every installed PiXP system accept it: Internet Explorer shows the lock for a forged `https://` site, with no warning. The same for a publisher certificate of a signed download or ActiveX control ("verified publisher"), for signed mail, and for anything else that builds a chain to the machine's roots. The attacker needs only to be on the path (the same wireless network, a router) and the two files from GitHub.
- **Why it is new:** the port's own `initpki` change restricts each Mozilla root to server authentication (`makefile.inc`: `-eku 1.3.6.1.5.5.7.3.1`); the two test roots, the only ones with a public key, are the only unrestricted ones it adds.
- **Fix:** restrict the two roots to what they are for. Either reissue both with an extended key usage extension (code signing 1.3.6.1.5.5.7.3.3, Windows hardware driver verification 1.3.6.1.4.1.311.10.3.5, NT5 crypto 1.3.6.1.4.1.311.10.3.6, the usages `signer.cer` already has), which crypt32 applies to every chain under them; or, without touching the certificates and catalogs, set `CERT_ENHKEY_USAGE_PROP_ID` on each after it is added (`CertSetEnhancedKeyUsage` in the port's part of `cmdline.c`, or a serialized store made by `tools/xpsst.pl -eku`, which already writes that property). Then say in `sign/README.md` and the install guide what remains: catalogs and drivers signed by anybody.

### 2. exFAT: the volume lock is taken after the file's

- **Where:** `ExfQueryInformation` takes `Vcb->Lock` shared and then `Fcb->Main` shared (`info.c:87-88`). The memory manager creates a section with the file's main resource held exclusively (`FsRtlAcquireToCreateMappedSection`, `xp:base/ntos/mm/creasect.c:745, 873`; the driver has no acquire callbacks, so that is `Header.Resource`, `fcb.c:40`) and inside that asks for the file's size (`FsRtlGetFileSize`, `creasect.c:996, 1686`), which, the driver having no fast query (`init.c:266-274`), is an `IRP_MJ_QUERY_INFORMATION` in the same thread. Everything else takes the two the other way round: `ExfCleanup` (`create.c:504, 520`), the overwriting open (`create.c:193, 415`), `ExfSetInformation` (`info.c:373-374`), `ExfFlushVolume` (`rw.c:444`), `ExfPurgeVolume` (`mount.c:546`).
- **Failure:** thread A maps a file of an exFAT volume (`CreateFileMapping`, or simply starting a program from it): it holds the file and waits for the volume. Thread B closes another handle of that file, or a flush of the volume reaches it: it holds the volume exclusively and waits for the file. Neither goes on; every later open on the volume waits behind B. The card can no longer be used or removed safely, and the processes cannot be ended.
- **Fix:** no `Vcb->Lock` in `ExfQueryInformation` (it reads the FCB alone; `fastfat` takes only the file for the same reason), or `Fcb->Main` alone.

### 3. A second unwind of frames that were unwound already

- **Where:** the handler calls a catch block on top of the stack: `CatchIt` has the frames between the throw and the catching function unwound by `_UnwindNestedFrames` (`frame.cpp:1433`), which returns, and then calls the catch funclet (`1517`). The unwound frames stay on the stack while the catch runs. The port knows this for C++ frames: an unwound frame is left in the empty state "so that an exception raised later walks the frames again and must find nothing to unwind or catch in it" (`trnsctrl.cpp:233-248`). A frame of C has no such state. When the catch rethrows (`throw;`), or throws something a function further out catches, the next `_UnwindNestedFrames` calls `RtlUnwind` from the top of the stack and walks those frames again; `__C_specific_handler` is called for each with the unwinding flag and the same control address, and runs its `__finally` block a second time.
- **Failure:** the common shape `catch (...) { cleanup; throw; }` above any function that has `__try { ... } __finally { LeaveCriticalSection(...) }` (or frees, or closes) around the call that threw: the lock is left twice, the memory freed twice. The same when the catch block itself throws to an outer function. In the search phase of an exception thrown from a catch block the `__except` filters of the dead frames are asked again; one that accepts (a filter on a code the first exception did not have) resumes in a function whose objects were destroyed.
- **Why the test does not show it:** `sdktools/ehtest/ehtest.cpp` has a rethrow and has a `__finally`, but not together, and counts by OR-ing a bit.
- **Fix:** remember in the frame info of a catch the range of stack it unwound (from the establisher frame of the catching function down to the stack pointer at the return of `_UnwindNestedFrames`), and have later unwinds and searches pass that range without calling handlers: `_UnwindNestedFrames` can walk with `RtlVirtualUnwind` itself, or `RtlUnwindEx` can be given the ranges. A test: `try { try { Finally(5); } catch (...) { throw; } } catch (Error &) {}` with a counter in the `__finally`.

### 4. exFAT: "directories above come before" does not hold after a move

- **Where:** `ExfFlushVolume` and `ExfPurgeVolume` walk the list of FCBs, take the next entry, and then drop their reference of the current one (`rw.c:458-459`, with the comment "never a directory above Fcb: those come before it"; `mount.c:551-552`). `ExfDereferenceFcb` frees an FCB with no reference left and then its parents (`fcb.c:140-156`). `ExfRename` gives a file a new parent and leaves it where it is in the list (`info.c:339-343`); the new parent's FCB is usually the newest, at the tail.
- **Failure:** a program is run from the card (its image section keeps the file's FCB after the handles are gone), the file is moved to another folder in Explorer, the card is ejected or locked. In `ExfPurgeVolume` the image section is given up (`MmFlushImageSection`), which closes the file object in the same thread; the walk's own reference is then the last, the FCB goes, and with it the new directory's, which is the entry the walk has already taken as "next": the next step reads and writes freed nonpaged pool (`Fcb->References += 1`, then a resource that was deleted). A stop, or corruption. It needs the directory's FCB to follow the file's directly and to be held by nothing else.
- **Fix:** on a change of parent move the FCB to the tail of `Vcb->Fcbs` (it has no open descendant, `info.c:262`), or have the two walks reference the next entry before they drop the current one.

### 5-16, briefly

- **5.** `ExfSetFileSize` clears the bits of the freed clusters in the bitmap on the disk (`ExfSetClusters`, `fcb.c:243`), and only afterwards do its callers write the shorter entry (`info.c:482`, `create.c:434`). A card pulled in between has an entry that names clusters marked free; when they have gone to another file and the first is deleted, the other file's clusters are freed under it. Deletion is in the right order (entry first, `fcb.c:199-206`), growth too (bitmap, FAT, entry). Fix: write the entry with the new size before freeing.
- **6.** `create.c:199` refuses an open on a locked volume unless the open is relative to the lock's owner: `Vcb->LockOwner != Related`. The lock for `IRP_MN_QUERY_REMOVE_DEVICE` has no owner (`mount.c:706-707`), and an ordinary open has no related file: NULL equals NULL and the open is let through. A file opened between the query and the removal is written into a volume that is about to go. Fix: `Vcb->LockOwner == NULL || Vcb->LockOwner != Related`.
- **7.** The last close clears VolumeDirty at once (`create.c:605-611`) without `ExfDeviceFlush`; on a device with a write cache (NVMe, AHCI, a USB bridge) the clean mark can reach the medium before the data it vouches for. And `ExfVerify` compares the FAT's offset of the boot sector with `Vcb->FatStart`, which for a TexFAT volume whose second FAT is the active one was moved on (`mount.c:288-290, 398`): such a volume answers "wrong volume" at the first check after a media change.
- **8.** `__uncaught_exception` returns the count `XP_PROCESSING_THROW`, which the macro `XP_UNWINDING` raises around the unwind of a frame. The macro is used on Alpha's path (`346`) and on the path of the other machines (`445`); the ARM ports go through `__FrameUnwindToEmptyState` (`443`) and `CatchIt` (`1467`), neither counted. A destructor that asks whether it runs because of an exception (scope guards, stream sentries) is always told no.
- **9.** `_FindAndUnlinkFrame` looks for the frame info whose function holds the continuation address and jumps there (`frame.cpp:1585`). For a catch nested in a catch block that leaves both at once (`continue`, `return`, `goto` out of the inner one) that is the outer function, and the jump passes over the outer `CallCatchBlock`, whose `__finally` (`1683-1709`) destroys the outer exception object and restores the current exception: the object's destructor is not run, and the thread's current exception points into stack that is gone. It depends on the compiler returning a continuation in the parent function for such an exit; the scan over the chain in `_FindAndUnlinkFrame` exists for that case.
- **10.** The attended card's answer file has `DriverSigningPolicy = Ignore` (`make-card.sh:341`), which GUI setup makes the policy of the installed system; XP's default is to warn. pixpsetup sets both policies to ignore (`3064-3065`), and its `/devices` mode sets them again on a system that is set up and does not put the old values back (`3350-3351`); the comment at `3055` ("no catalog of its files") is no longer true. With finding 1 this is the whole answer to "what is trusted", below. Fix, if the catalogs are complete: leave the policy at its default and let the catalogs do their work.
- **11.** `MaxPosPhaseCorrection` and `MaxNegPhaseCorrection` are 0xFFFFFFFF in the hive, in the registration of `w32time.dll` and in pixpsetup (`1537-1546`), because a Pi has no clock that keeps the time. XP limits a stand-alone machine to 15 hours. The service's SNTP is not authenticated: whoever answers for the time server can move the clock by years, and with it the validity of every certificate and Kerberos ticket. A deliberate trade; it could be narrowed to "any correction once after a start, 15 hours afterwards".
- **12.** `InitFeatures` works the features out once and stores the process's word in the thread storage of the calling thread only (`199`); new threads get it at attach (`145`). A thread that was there before (the main thread of a program that loaded `urlmon.dll` and whose first question came from another thread) has zero: `CoInternetIsFeatureEnabled(..., GET_FEATURE_FROM_THREAD)` says every safety feature is off there. Nothing of the SP1 code in the tree asks; hosts of the browser control written for SP2 do. Fix: a bit of the word that says "set", and the process's word where it is clear.
- **13.** `MulMod` adds and doubles once for every bit of one operand, and `BSafeDecPrivate` does two of them for every bit of the exponent, with no use of the primes the key holds: about 4,096 multiplications of 2,048 additions each for a 2,048-bit key. The licensing and RDP keys of XP are 512 and 1,024 bits; an SSL server key of 2,048 would take seconds per handshake. The ladder hides the exponent's bits as its comment says (`196`), but `MulMod` branches on bits of the secret intermediate values (`96`) and `AddMod` compares them (`54-63`). The arithmetic itself, the padding-free interface and key generation (Miller-Rabin with 25 rounds, random bits of the system, `P - 1` prime to 65537) were read and found right.
- **14.** `tftp.c:207`: the file name of the command line is copied into a packet buffer of 516 bytes with `strcpy`. `nslookup.c:867`: a host made of digits and dots of any length is copied into 256 bytes; `695-699`: the second string of an HINFO record is printed by its own length byte without a look at the record's length (up to 255 bytes past it). `ftp.c:1430`: `mget` writes each file under the last part of the name the server sent, which stops `..\`, but not `C:name` or a device name; `ftp.c:644` takes the data connection from whoever connects first. nslookup numbers its queries from 1 and takes an answer from any address. All of this is local and needs the user's own command or a hostile server; none crosses a privilege boundary.
- **15.** `pixp_query` spins on a flag, without yielding, while it calls `QueryProtection` (a system service). An x86 program that suspends its own threads (a garbage collector) can suspend one inside; every other thread then spins for ever at its next query. `posix_memalign` returns 8-byte alignment whatever is asked; `munmap` does nothing, so the translator's memory only grows; `calloc` multiplies without a check. `math.c`: `exp` is `pow(e, x)`, `remainder` is `x - n*y` in one rounding: last bits differ from an x87.
- **16.** pixpsetup marks setup done only at its end (`EndSetup`, `3432`) and has no handler for a fault of its own: if it dies (a DLL it registers in its own process, an INF it does not expect), winlogon restarts and the same command runs at every start. `ProfileItemProgramIsThere` concatenates three fields of up to 259 characters into `Path[520]` (`1224, 1318-1324`); the INFs are the system's own.

### What is trusted on an installed system, and by what

- **Roots of the machine:** Microsoft's own of `roots.sst` (XP's, unchanged); Mozilla's roots with an RSA key from curl's `cacert.pem`, each limited to server authentication (`initpki/makefile.inc`, `tools/xpsst.pl`); *PiXP Test Root* and the developer root of `sdk/driversign`, unlimited, keys public (finding 1).
- **Drivers and system files:** catalogs signed by *PiXP Test Signer* under the test root; anybody can make one. And the policy is "Ignore" (finding 10), so an unsigned driver installs without a question as well. Driver signing protects nothing on this system; `sign/README.md` says the first half of that.
- **Authenticode:** `softpub\authcode.cpp` was split into `CheckSignature` and its two callers for `WTHelperCertCheckValidSignature`; the checks are XP's line for line. SHA-2 is known to crypt32 (`oidinfo.cpp:36-58, 96-98, 207-209`) through a provider of type `PROV_RSA_AES`.
- **Terminal Services modules:** `tscrtvfy` is built with `SIGN_DEBUG=1` (`termsrv/tscert/tscrtvfy/sources:16`): termsrv accepts stack and licensing modules signed with the debug key of the source tree. It was Microsoft's guard for its licensing, not a boundary against an administrator.
- **Product keys:** `shortsig` verifies the signature of a key against the public keys built into `pidgen`; it was read in full and has no way round (see "found right").
- **Logon:** winlogon gives MSV1_0 the options "blank password allowed, no administrator lockout, no forced guest" only in the winlogon of session 0 (`wlx.c:2788-2797`). A Remote Desktop logon authenticates in its own session's winlogon, which has not set them, before anything is handed to session 0, so an account without a password cannot log on over the network (`LimitBlankPasswordUse` holds). The LSA's `LsapAdtCheckAuditPrivilege` now keeps the result of its privilege check (`adtgenp.c:1267-1275`); XP SP1's code overwrote it with the status of the revert, so every caller passed: the port is stricter there than XP SP1.

### Defaults in the INFs and hives against XP SP1

- **Not more open:** no service is added that listens on the network. The Server, Workstation and Browser services start as in XP. IIS and its FTP service are optional as in XP (`sysoc.inx` unchanged for `iis`); `pixpftp.exe` is on the disk and runs only when called, makes a 14-character random password for `IUSR_`, stores it as a secure metabase value and logs no secret. Remote Desktop, Remote Assistance, the null session lists and `restrictanonymous` are untouched. The firewall is off for LAN connections as in SP1 unless the card is made with `--firewall` (`make-card.sh:355`, `InternetConnectionFirewall = *`, read by `icsupgrd.cpp:1544-1550`).
- **More open:** the two roots (1), the signing policy (10), the time corrections (11). The New Connection wizard's firewall box is unchecked by default (`net/rras/ras/ui/rasdlg/entryw.c:2852`; XP checks it), which matters little while there is no RasMan service.
- **Less:** no Windows Update, no Messenger-style additions, no WIA, no 16-bit subsystem; `ServicesPipeTimeout` is 180 s.
- **Autologon:** only `tools/pi4/mkcard.sh:40` writes `AutoAdminLogon` with `ForceAutoLogon`, for the emulated Pi 4 that has no keyboard (`PI4_LOGON`); no card script does.

### Terminal Services: what the 887 files are

870 of the 886 patches are files of Server 2003 placed into the tree (the Remote Desktop client `newclient` 444, the RDP drivers 249, `rdpwsx` 64, `admtools` 37, `notify` 32, `rdpclip` 18, `common` 15, `rdpsnd` 8, `remdsk` 6 and others); 845 of all patches add no line. The 171 added lines are of five kinds:

- declarations of Server 2003 that XP's shared headers lack, for the 2003 client (`inc/at120ex.h`, `at128.h`, `license.h`, `tssec.h`, `rdpsndp.h`, `publish/inc/regapi.w`, `tserrs.w`): 59 lines;
- C++ a compiler of today wants (`&Class::member`, `typename`, `operator==` by name): about 60 lines;
- the 2003 code fitted to XP's termsrv, win32k and termdd: `EngFreeSectionMem` returning nothing (`rdpdd/nddapi.c:864`), no `ActiveInputLocale`, no local-address ioctl, `TSRNG_GenerateRandomBits` for `TSCAPI_`, `USERCONFIG` of XP's size and no FIPS policy in `tscc`; the notify package opens the exec pipe under XP's fixed name instead of 2003's random one (`notify/execsrv.c:330`, `precomp.h:39`), which is XP SP1's behaviour and not 2003's hardening;
- one real correction for ARM64: the field flags of an order are read after the encoder has written, not before (`rdpdd/noeint.c:3650-3657, 3698-3702, 3904-3908, 4001-4006`);
- build glue: `SIGN_DEBUG`, an export, a manifest that names GDI+ 1.0.

The logic of sessions is not here but in winlogon (`ds/security/gina/winlogon/tsession.c`, 2,838 lines of the port's).

### Seen, not counted as findings

- exFAT: no `CcCanIWrite`, so a fast writer to a slow card is throttled only by memory; an entry set with more than 18 secondary entries is passed over (`dir.c:327`); the checksums of the boot region and of the up-case table are not verified and the backup boot region is not used; `ExfDismount` discards the FAT cache without `Vcb->Meta` (`mount.c:444`), and a writer caught between its test and its write would have `ExfFatWriteBlock` compute a length from index -1 (`disk.c:195-201`; the write then fails at the device); the status of `ExfDirRemove` is dropped in a rename (`info.c:325`: the file under both names); `FSCTL_MARK_VOLUME_DIRTY` on any handle (`mount.c:645`); a dirty volume is mounted for writing and stays marked dirty for good, as nothing on the system can check it (`fs/utils`: chkdsk and format say so).
- The session trace says it writes no names (`tsession.c:142`) and writes the user of session 0 (`2394`), when `SessionTrace` is set.
- `fusion/sxs/sxsoleaut.cpp:580-624`: the second SP3 function does not test the format and length of what it found, the first does.
- A frame of an unwind action reached by a dispatch (an exception out of a destructor, before `terminate`) is examined as the function's own frame with the stack pointer of `_CallSettingFrame` for its frame (`trnsctrl.cpp:290-302`): the state is read from the wrong place.
- `inetsrv/iis/config/.../regdbapi.cpp:241-254`: when the SID or the ACL cannot be allocated the shared views get a NULL DACL (as the 2002 source had them always).
- `drivers/wdm/usb/driver/usbmass/scsi.c:365`: the new `IOCTL_SCSI_GET_ADDRESS` casts the extension to the PDO's without a test of which device the request came to.
- mswsock's base provider is msafd of Windows 2000 (no tree has XP's); `oakley.c` keeps the IPSEC service running and negotiates nothing (`GAPS.md` has it).
- `mshtml` keeps the tear-off thunk in `NtTib.ArbitraryUserPointer` between the jump and the callee's first instruction (`cdutil/arm*/thunks.asm`); the loader saves and restores that word, and no alertable wait lies between.

### Read closely and found right

- **exFAT:** the boot sector's checks (`mount.c:54-81`: shifts, FAT length against cluster count, heap inside the volume); every cluster number through `ValidCluster` before the FAT or the heap is touched; the bound on a chain walk (`disk.c:330`); sizes at open (`create.c:66-73`: data length against the heap, 256 MB for a directory); the entry set (count, name length against the count, checksum, `dir.c:326-352`) and the 270-character name buffers; the bitmap's length against the cluster count and the up-case table's expansion; valid data: a read past what is on the disk gives zeroes (`rw.c:210-224`), a write past it zeroes the gap first (`rw.c:252`), so no old data of the card is ever shown; the lazy writer's "advance only" set-information is ignored (`info.c:364`); paging writes clipped to the file size under the paging resource; truncation and deletion ask the memory manager first; a removed device has its dirty pages dropped at cleanup (`create.c:566`); the VPB hand-over at dismount matches `IopDereferenceVpbAndFree` (`xp:base/ntos/io/iomgr/parse.c:209`).
- **pixpsetup:** it partitions and formats nothing and deletes two files (its own temporary INF, and the default user's hive just before it is saved again); it reads `sourcepath` alone from the answer file; pipe and log buffers are bounded; the multi-string of `BootExecute` ends properly.
- **Frame handler:** the control address is already the call's (`CONTROL_PC`, `kernel/rtl/arm64/exdsptch.c:83`, `arm/exdsptch.c:62`), so `_StateFromControlPc` needs no adjustment, with or without the Thumb bit; the target-unwind exchange of contexts; the establisher frame of a nested catch; the state of a function while its catch runs (`TBME_HIGH + 1`) and an outer try of the same function catching what the catch throws; rethrow through `ExFilterRethrow`; the image base restored after every callout; the two `_CallSettingFrame` put the frame at the funclet's establisher frame as `_CatchFrameInfo` reads it; `-EHs` and `noexcept` as Microsoft's handler has them.
- **shortsig:** the curve arithmetic (aliasing of sum and operand in `ecdw_addition`, termination of `p_divmod`, the carry in `p_halfmod`), the key's size checks, the hash over message and point.
- **Network:** `tcpxsum` (64-bit sum, folds); the owner tables of tcpip and tcpip6 (record sizes, the user stack walk guarded and done with no lock held); `IOCTL_IP_CANCEL_CHANGE_NOTIFY` (only the caller's own request, lengths for both pointer sizes, cancel lock and IRQL); `iphlpapi\owner.c` (rows against the caller's buffer, module enumeration); `MsvValidateTarget` (AV pairs copied out and bounded); the netbt string fix; rasman's refusal of unknown requests; nslookup's name decoding (bounds, 64 jumps); ftp's reply parsing and password handling; finger's filter.
- **winlogon:** the credentials pipe between sessions (a DACL of LocalSystem alone, the client anonymous, every offset and length of the message tested, `tsession.c:1949-1969, 2057, 2181-2193`); who may take another's session (`TsMayDisconnect`, `TsMayTakeSessionZero`).
- **Others:** `delayhlp.cpp` is Microsoft's version 2 logic; the Installer's x86-package handling on 32-bit ARM (`PixpIsX86Image` bounds, the `sysx86` system folder); `urlmon`'s zone defaults for the four SP2 actions; the AC97 and e100 corrections; the frame buffer shadow's rectangle clipping.

## Part B: portability

**What would save the most work for RISC-V 64**

1. **The 64-bit list.** In these directories 82 added lines do nothing but put `_M_ARM64`/`_ARM64_` beside `_M_AMD64 || _M_IA64` (net 30, inetcore 30, admin 10, ds 7, drivers 5): WAB's property alignment (17 places in `outlookexpress\wabw`), ESE (`jet.h`, `types.hxx`, `sync.cxx`), wininet's cache (`contain.hxx`), mshtml (`trirt.h`, `winheap.h`, `memutils.cxx`), WMI's WDM provider (9), the video port, storport. Each means "64-bit" or "aligns to 8". A RISC-V port edits every one again; `_WIN64` or one macro in a common header would end it. `ARCH-CASES.md` has the subject, not these places.
2. **The compiler-version pragma.** 24 network headers test `(_M_IX86 && _MSC_FULL_VER > ...) || ((_M_AMD64 || _M_ARM64 || _M_IA64) && _MSC_FULL_VER > ...)` around a `#pragma` (tcpip `oscfg.h`, ipsec `macros.h`, netbt, gpc, psched, ndiswan, l2tp, pppoe, pptp, pti, sfm, ppm, irda, pgm, 1394, atm). The property is "this compiler has the pragma"; with the compilers of today it is always true. Not logged.
3. **Thunks written per machine.** mshtml's tear-off thunks (`cdutil/arm/thunks.asm` 301 lines, `arm64` 297; 197 entries each) and the two ATL window thunks (`ds/security/passport/atlmfc/atlbase.h:485-510` and the copies in `public`) are machine code. For the tear-offs a new port needs the same file again: three loads and a jump, and a place to leave the thunk pointer (the TEB word works on every machine). Logged for ARM64 (ATL), not the tear-offs.
4. **The makefile definitions.** `armmk.inc` and `arm64mk.inc` are one text with the name changed (72 and 74 added lines against the IA64 file they replace), and the compiler's options are not taken from them (`build/msvc.sh` gives them; batch 3). A new machine needs: `<arch>mk.inc`, a block in `makefile.plt` (`TARGET_DEFINES`, `TARGET_DIRECTORY`, `MACHINE_TYPE`, the `_NT<ARCH>TREE` variable; its last `!error` still names "386, mppc, ia64 or arm"), four `!elseif` chains in `makefile.def` (`SXS_PROCESSOR_ARCHITECTURE`, `REFERENCES`, `OBJECTS`, `PASS0_OBJECTS`), a look at `coffbase.txt` for a shell32 of another size, and per component the `<ARCH>_SOURCES` lines (`tcp\nt\sources`, `tcpip6\sys\sources`, `swmidi\sources`, `eh\dll\<arch>\sources`, `spud\<arch>`, `cdutil\<arch>`). One generated include per machine would replace the first three.
5. **The C++ tables.** `FuncInfo`, the try and unwind maps with image-relative fields, the IP-to-state map, funclets that are called with a register record and return a continuation address, the state at `dispUnwindHelp`: all are what Microsoft's compiler writes for ARM and ARM64, and it has no RISC-V target. `frame.cpp` tests `_M_ARM || _M_ARM64` on about 60 lines where the property is "funclets on the handler's stack, tables relative to the image". The handler itself (`trnsctrl.cpp`, `ehstate.cpp`) has two machine tests, both for the signature of `RtlLookupFunctionEntry`; `handlers.asm` is 180 to 220 lines per machine and could be C over `RtlCaptureContext`, `RtlUnwind` and one "call with these nonvolatile registers" primitive (batch 4 said so). Finding 3 is a property of this design and comes along to every machine that takes it. Logged: the subject.

### Conditionals that mean a property

| Where | What is there | The property | Logged |
|---|---|---|---|
| `net/config/common/ncbase/ncperms.cpp:830, 1192`; `shell/netsetup/edc.cpp:37`; `netsetup.cpp:18, 204` | `!_WIN64 \|\| _ARM64_` | "this build has home networking and the firewall" (IA64 had not) | no |
| `net/config/shell/netsetup/edc.cpp:109` | `!_ARM_ && !_ARM64_` | "no Wireless Zero Configuration": a decision of the product | no |
| `net/config/netcfg/engine/persist.cpp:22` | `_X86_ \|\| _ARM_` | "32-bit layout of the persisted bindings" | no |
| `net/published/inc/ndismain.w:118`; `net/ndis/uio/sys/precomp.h:7` | a list of machines for `NdisMoveMappedMemory` | "mapped memory is read like any other" | no |
| `ds/win32/ntcrypto/randlib/cpu.c:255-348` | `_ARM64_`, `_ARM_` blocks | "which cycle and timer counters the kernel's random pool may read"; a new machine writes its own or returns nothing | no |
| `ds/ese98/src/ese/_oswinnt/memory.cxx:588-608` | `_ARM64_` | "a 64-bit address space is not what the cache should be planned with" (true of every 64-bit port) | no |
| `ds/security/services/w32time/ntpprov.cpp:5039`; `register.cpp:125` | `_ARM_ \|\| _ARM64_`, and unconditional | "the machine has no battery clock": the board, not the processor | no |
| `ds/security/services/smartcrd/sclogon*.cpp`, `waitsam.cpp` | lists of every machine | "any machine with headers of its own" | no |
| `admin/darwin/src/engine/engine.cpp:2762, 4287-4354, 17842-17930`; `action.cpp:3109, 4026`; `execute.cpp:4848, 5149, 15684`; `msiexec/server.cpp:2975` | `_ARM_`, and `_WIN64 \|\| _ARM_` | "this 32-bit system runs x86 packages beside its own code (arm!32)" against "64-bit Installer with a 32-bit helper"; a 64-bit port takes the `_WIN64` shape and needs none of the `_ARM_` blocks | part |
| `admin/darwin/src/inc/msomem.h:223`; `msoalloc.h:314, 469`; `kjalloc.cpp:1043` | lists with Alpha, MIPS, PowerPC | "allocations aligned to 8" | no |
| `admin/wmi/.../computersystem.cpp:38, 605, 1488`; `cpuid.cpp:1188, 1406` | `_IA64_ \|\| _ARM_ \|\| _ARM64_`; a `default:` | "boot options are firmware variables"; "no CPUID: name and clock rate from the registry" | no |
| `admin/burnslib/core/stacktr.cpp:218-235`; `darwin/.../except.cpp:161-195, 317-343` | per machine | the registers of a stack walk; per machine by nature | no |
| `inetcore/mshtml/src/core/include/tearoff.hxx:36, 50`; `wintoff.hxx:20, 198` | a list of the machines with assembler thunks | "tear-off thunks in assembler" | no |
| `inetcore/winhttp/v5.1/dll/sources:87` | `$(386)` | "the RockAll heap is built for this machine" | no |
| `drivers/ksfilter/ks/clock.c:18` | `_X86_` | "the kernel exports this as a function" | no |
| `drivers/video/ms/framebuf/disp/driver.h:54, 71`; `enable.c:37, 326, 388, 425, 466` | `_ARM_ \|\| _ARM64_` | "the frame buffer is slow to read: draw in a shadow": the Pi and UEFI frame buffers, not the processor | no |
| `drivers/sound/soundlib/soundlib.c:33` | `_ARM64_ && NO_LEGACY_DRIVERS` | "a 64-bit HAL that still has `HalGetInterruptVector`" | no |
| `mergedcomponents/setupinfs/*.inx` | the `@r`, `@i`, `@@!r` line tags | per product and platform; a new platform needs its tag in the INF preprocessor and its lines in `txtsetup.inx` (HAL, boot drivers, display) and `hivesys.inx` (critical devices, adapters) | part |

### Byte order and alignment in wire and disk formats

| Where | What | Big-endian | Strict alignment |
|---|---|---|---|
| exFAT (`exfat.h:46-128`, `mount.c`, `dir.c`, `disk.c:271, 287`) | every field of the boot sector, the entries and the FAT read as the host's integers; the bitmap handed to `RtlInitializeBitMap` as `ULONG`s (`mount.c:147`); the up-case table as `WCHAR`s | all wrong; needs `RtlUlongByteSwap` at each field and a byte-wise bitmap | the structures are packed; pointers into them are passed as `PULONG` (`dir.c:520-525`, `fcb.c:102-104`) and need `UNALIGNED` on MIPS and Alpha |
| `tcp/nt/arm/xsum.c` | sums host words (neutral), the odd last byte as the low byte (`72-74`) | the odd byte must be shifted | `UNALIGNED` is there |
| `rsa32/sha.c:38, 139`, `md5.c`, `md4.c` | words loaded and always swapped (`Swap` is "the host is little-endian") | swaps where it must not | `UNALIGNED` is there |
| `rsa32/rsapub.c:123-124, 213-215` | key and number bytes copied into `ULONG` arrays | words reversed inside | none |
| `shortsig` (`sigver.c:248-306`) | the public key read as an array of `DWORD` | wrong | a byte pointer cast to `DWORD *` |
| `msv_sspi/sp3.cxx` | AV pairs copied out before use | lengths are little-endian on the wire: wrong | right for the header; the value is handed to `Rtl` as an unaligned `PWSTR` |
| tftp, nslookup, ftp (the port's) | built and read byte by byte or with `htons` | right | right |
| `urlmon/zones/feature.cxx:109-123` | a `REG_SZ` "0"/"1" read into a `DWORD` | wrong | none |
| `delayhlp.cpp:165-171` | the ordinal stored in the low half of a union with a pointer | wrong on 64 bits | none |
| winlogon's credentials message, the owner records of tcpip | host structures between processes of one machine | neutral | aligned by construction (`C_ASSERT`s in `tcpowner.h`) |

None of the byte-order rows is in `ARCH-CASES.md`, which has no entry on byte order; the checksum is logged (`ARCH-CASES.md:543`). The advice of batches 1 and 4 stands: MIPS and PowerPC little-endian.

### Cipher and checksum inner loops

The port has no per-processor variant anywhere in this area: the TCP checksum, SHA-1, MD4, MD5, RC4, DES, AES and the RSA arithmetic are each one C file. That is the portable state; what a new port inherits is speed (finding 13 for RSA; the checksum does one add a word where x86's assembler does four unrolled). `ARM_SOURCES=arm\xsum.c` and `ARM64_SOURCES=arm\xsum.c` name one file from a directory called `arm`; it belongs in the common sources with the per-machine assembler as the exception.

### 32-bit ports

- The Box86 adapter (`arm32/cpu`) is for a 32-bit ARM host alone: `math.c` reads FPSCR, `glue.c` reads r4-r12 as Box86's ARM back end keeps the x86 registers, `libc.c:155-195` supplies Microsoft's ARM helper names (`__dtoi64` and the like). A 32-bit MIPS or PowerPC port has no Box86 back end at all.
- The Installer's `_ARM_` blocks (above) are the pattern for any 32-bit port with an x86 layer; they could be keyed on one macro ("has an x86 side in `sysx86`").

## What was read

**Read in full** (every line, and the Microsoft code around it where a finding or a "found right" depended on it):

- `ported/base/fs/exfat`: all ten source files and the `sources` patch.
- `ported/base/ntsetup/pixpsetup/pixpsetup.c`; `ported/base/arm32/cpu/glue.c`, `libc.c`, `math.c`, `pixp_prot.h`; `pidgen/lib/shortsig` (all); the 23 `fusion` patches with the three changed places in their applied files; `delayload/delayhlp.cpp` (applied) and its two hook files.
- Frame handler: `eh/arm/trnsctrl.cpp`, `eh/arm/ehstate.cpp`, `eh/arm64/handlers.asm`, the header patches (`trnsctrl.h`, `ehstate.h`, `mtdll.h`), `throw.cpp`'s patch; `frame.cpp` lines 186-760, 1060-1120 and 1205-1722 (the handler, `FindHandler`, the try range, `__FrameUnwindToState`, `CatchIt`, `CallCatchBlock`); the two `CONTROL_PC` definitions of the dispatchers; `sdktools/ehtest/ehtest.cpp`.
- `ported/net`: the added lines of all 223 patches; `tcp/nt/arm/xsum.c` (and its IPv6 copy by diff), `tcpowner.h`, `iphlpapi/dll/owner.c`, `nslookup.c`, `ftp.c`, `tftp.c`, `finger.c`, `hostname.c`, `ipsec/oakley/oakley.c`, `ipsec/polstore/sp3.c`, `layer2svc/zeroconf/client/sp3.c`, `config/shell/dll/sp3.cpp`, `mswsock/dllinit.c`; the applied `ntirp.c` around the new ioctl.
- `ported/ds`: the added lines of all 191 patches; `rsa32/rsapub.c`, `bignum.c`, `modes.c`, `hmac.c`; `msv_sspi/sp3.cxx`; `gina/userenv/profile/sp3.c`; `lsa/server/cfiles/adtsp3.c` and the applied `adtgenp.c:1195-1285`, `rpcinit.c:236-270`; the applied `softpub/authcode.cpp:60-285`; `winlogon/noenroll.c`; the 1,186 added lines of the winlogon patches.
- `ported/admin`: the added lines of the patches outside `darwin`; in `darwin` those of `action.cpp`, `client.cpp`, `coreactn.cpp`, `iconfig.cpp`, `msiutil.cpp`, `except.cpp`, `server.cpp`, and the x86-package parts of `engine.cpp`.
- `ported/inetcore`: every patch; `urlmon/zones/feature.cxx`, `compat.cxx`.
- `ported/termsrv`: all 171 added lines.
- `ported/drivers`: every patch; `video/ms/port/arm/portarm.c`, `wdm/audio/drm/krm/lib/pkcryptk.cpp`.
- `ported/tools`: all six patches. `ported/mergedcomponents`: the advapi32 patches, `sysoc.inx`, `syssetup.inx`, `txtsetup.inx`, `cdrom.inx`, `wowlist.inx`, the certificate lines of `layout.inx`.
- For finding 1: `sign/README.md`, the two certificates' extensions (`openssl x509 -text`), `xp:base/ntsetup/syssetup/crypto.c` around the store.

**Read in part or skimmed** (a defect there could have been missed):

- `ds/security/gina/winlogon/tsession.c` (2,838 lines): the trace, the events, lock reports, RAS hang-up, the notices of a session, Switch User, the choice of a session, the credentials pipe and `TsLogon` in full; `TsLimitVisuals` and its registry part (about 120 lines) and `TsMayTakeSessionZero`'s tail not.
- `rsa32`: `sha.c`, `md5.c`, `rc4.c` for lengths and byte order; `des.c`, `desx.c`, `tripldes.c`, `rc2.c`, `aes.c`, `md4.c` (1,281 lines) not read line by line. Their source says each was checked against the vectors of its standard; this review did not check that.
- `ds/netapi/svcdlls/dfs/client/sp3.c`: the first 200 of 399 lines. `ds/adsi/ldapc/sp3.cxx`, `authz/sp3.h`, `lsa/.../adtext.h`, `winlogon/tsession.h`, `shutinit.*`: not.
- `net/tcpip/commands/arp/arp.c`, `route/route.c`: their buffers and registry loops, not every line. The seven `localmsg.mc` files (2,664 lines of messages): not.
- `admin/darwin/src/engine/execute.cpp` (199 added lines) and the rest of `engine.cpp`'s 387: by a search for machine conditionals; `autosrv.cpp`, `autoapi.cpp`, `handler/*.cpp` (compile fixes by their look): not line by line. `msi3.cpp`, `msi3p.cpp`, `msi3.h` (4,540 lines): reviewed on 2026-12-30 by the SP3 review and not read again.
- `admin/activec`, `pchealth`, `wmi`: the added lines, most of which are one C++ correction repeated; the seven WMIC stylesheets by their head.
- `inetcore/mshtml/src/core/cdutil/arm*/thunks.asm`: the macros and the first entries. `inetcore/xml`: 570 patches, 34 added lines, read.
- `inetsrv`: the first 260 of the 590 added lines closely (the COM+ registration database, `regdbapi.cpp`, to its initialisation), the rest by eye; `iis/setup/pixpftp/pixpftp.c` its head, the password routine and every log and metabase call (about half of 781 lines); the `spud` stub tables not.
- `drivers/video/ms/framebuf/disp/shadow.c`: the first half (allocation, update, the first six hooks) of 664 lines; `wdm/audio/audstub/audstub.c`: its head.
- `mergedcomponents/setupinfs/hivesys.inx` (384 added lines): every service's start value, image path and the comments, and a search for the security-relevant keys; `hivesft.inx` (725): searched for the same keys, its time zone table (about 600 lines) not read; `layout.inx` (163): the certificate lines and a look at the rest; `sti.inx`: its head.
- `base/fs/utils/rosdpart` (378 lines, the ReactOS DiskPart shim) and `ureg/*.fre`: not.

**Could not be judged without running:**

- Finding 1: one forged server certificate under `sign/testroot.cer` and Internet Explorer on an installed card settle it in a minute.
- Finding 2: a program that maps a file of an exFAT volume in one thread while another opens and closes it; finding 4: run, move, eject, with the driver verifier's special pool.
- Finding 3 and 9: `ehtest` with a counter in `__finally` under a rethrow; `continue` out of a catch inside a catch with an object that counts its destructions. And the whole handler beyond these: a throw from a destructor, a long jump across C++ frames, exceptions between DLLs with different image bases.
- Whether the session logic of `tsession.c` ever connects a session without a logon before it (the lock dialog is dropped at a disconnection on that premise, `tsession.c:780-790, 832-834`): it rests on XP's termsrv, which is not in this area, and on runs the RDP notes list as still untested.
- Whether a real product key verifies in `shortsig`, and whether the ciphers of `rsa32` match their vectors: installs succeed, which is evidence, not a check.
- exFAT against volumes made by other systems (Windows, macOS, cameras), a full card, a card pulled during a copy, and a volume left dirty: none of it can be read off the source.
