# The functions Service Pack 3 added

Programs made for "Windows XP SP3" name functions that SP1, and so the port, did not have: Notepad++ 7.9.2 stops at
"GetLogicalProcessorInformation could not be located in KERNEL32.dll". This is the list of the 239 plain functions in
45 DLLs that a comparison of the exports gave, and what became of each. The table itself is
[`SP3-EXPORTS.tsv`](SP3-EXPORTS.tsv): a number is the ordinal under which our DLL exports the function.

The reference is an installed XP Professional SP3, version 5.1.2600.5512 (x86). Each function was read in its
disassembly, written again in the style of the source around it, and called on the real SP3 and on the port by the same
test program.

## State (2026-12-29)

| | ARM64 | 32-bit ARM | x86 programs on ARM64 |
|---|---|---|---|
| Tier 1, ordinary programs (55) | 55 | 55 | 55 |
| Tier 2, programs for administration (73) | 73 | 73 | 72 |
| Tier 3, Windows itself (111) | 81 | 81 | 71 |

- **x86 programs.** Every DLL that has one of the functions is built from the tree for x86 (`OWN` in
  `build/make-wow64x86.sh`), but for three: `oleaut32`, whose source no tree has, `ddraw`, whose software renderer no tree
  has, and `msvcrt`, where one function is not worth another compiler's run-time under every x86 program. These come from
  the CD of XP SP3 when `XPSP3ISO` of `build/local.conf` names one, else they stay those of SP1. The x86 files of the
  32-bit port (`arm!32`) are still those of the SP1 CD.
- **msi (45).** Windows Installer is 3.x now, on both ports and for x86: the engine, `msiexec`, `msihnd` and `msisip` go
  together with `msi.dll`.
- **Left out (30).** The table says why for each: the service behind it is not in the port (key negotiation of IPsec,
  the wireless service of SP2, UPnP folders, Windows Update), or it is of no use outside Microsoft's x86 files.
- **For x86 alone also not there (11).** Ten functions of services, which run as 64-bit programs only (`localspl`,
  `lsasrv`, `msv1_0`, `rpcss`, `spoolss`, `wzcsvc`), and `DllBidEntryPoint` of `odbc32`: the x86 one is the CD's and
  belongs to its MDAC; the function starts tracing.

Not looked at: 223 C++ names (221 of them in `msvcp60`), and functions SP1 has whose behaviour SP2 or SP3 changed.

## Ordinals

No ordinal of SP1 has moved and no export has gone. `sdk/defs/sp1/NAME.ord` holds the numbers of the SP1 files of the CD,
and `tools/xpdeford.pl` puts them into the `.def` of the image just before it is linked; new names come after the last
number. Twelve functions were there before by number alone (`shell32` 727 and eleven of `shlwapi`): they keep it and have
their name too (`NAME.named`).

The linker of SP3 numbered `msvcrt` and `ddraw` anew (544 and 20 of the numbers moved). `tools/xppeord.pl` gives the two
files SP1's numbers back when the x86 set is made.

Four exports of `msi.dll` have other numbers than in SP3: `MsiRemovePatchesA/W` and `MsiApplyMultiplePatchesA/W` are 282
to 285. SP3 has them at 237 to 240, which in SP1 are `DllCanUnloadNow` and others. Programs import them by name.

The import libraries do **not** get these numbers. Microsoft's `lib` and `link` make an import by number of every export
that has one, so a DLL linked that way asks for "ordinal 1309 of ntdll.dll" and stops a system whose `ntdll` is another
build (STOP C0000138 at start). `tools/xpimpname.pl` turns such entries back into imports by name.

## Where our answers differ from SP3's

- **Data execution prevention.** `SetProcessDEPPolicy` and the others keep and tell the setting. Nothing enforces it for
  x86 programs, since Box64 translates from any page. Native programs get `ERROR_INVALID_PARAMETER`, as 64-bit programs do
  on Microsoft's 64-bit systems.
- **Structure sizes.** `SYSTEM_LOGICAL_PROCESSOR_INFORMATION` is 24 bytes for x86 and ARM programs and 32 for ARM64 ones;
  `whnt32` converts.
- **netshell.** SP2 made netman check whether an adapter has a usable address. Ours does not, so no connection is reported
  as "Limited or no connectivity".
- **`GetOwnerModuleFromTcpEntry`** names `rpcss.dll` for the port of RPC where SP3 names `ADVAPI32.dll`: it is the module
  that opened the port, and another one opens it here.
- **`CoGetSystemSecurityPermissions`** gives the machine's own rights from the registry, whose defaults SP2 changed.
- **Security events (`authz`).** The policy for single users (`AuthziSetAuditPolicy`) is stored and told, but audits do not
  follow it.
- **`LsaRegisterAuditEvent` and `AuthzRegisterSecurityEventSource`** now need the audit privilege. The code of SP1 looked
  for it and then lost the answer; SP3 refuses, and so does the port.

- **`GetOwnerModuleFrom...` in an x86 program** says "System" for the port of a 64-bit process, whose modules an x86
  program cannot list.
- **Installer: a file two components share.** When a patch that is taken off had replaced a file of a component that stays,
  SP3 deletes the file. That is a fault of SP3 and not copied.

## What was tested

In QEMU on 2026-12-29, against the lists of the real SP3: ARM64 and 32-bit ARM natively, and x86 programs on ARM64 with
the whole x86 set. Every line is the same but for those explained above, paths, and things only the machine decides (its
network, its adapters). The x86 programs answer line for line as the native ones. The Installer test (`msitest`, 834
lines: packages, patches, advertising, source lists) is the same as on SP3 on all three but for the file above. On 32-bit
ARM also as a limited user, who is refused what SP3 reserves for administrators. All 2092 x86 files of the set find every
function they import. A full installation of each card gave the same answers, `IsFeatureEnabledForUrl` for feature 6
included, whose zone setting Setup writes, and x86 programs opened sockets. The firewall was off on the 32-bit one, and on
after `[Homenet]` in `winnt.sif` on the ARM64 one: nothing from outside was answered. Not tested: a board.

### After the review (2026-12-30)

The branch was read against `main` before it was handed over for the boards, and what was found corrected (the commit
of that day names each). Tested again in QEMU, on both rig guests and then on a full installation of each card (ARM64
with the firewall on, 32-bit without):

- The lists are as on 2026-12-29, native and x86.
- `msitest` has 901 lines now: a patch that was removed, all media sources cleared (SP3 deletes `DiskPrompt` and
  `MediaPackagePath` with the disks; so do we), and two products with the same two patches, the second of which takes
  the place of the first. The same as on SP3 on both ports but for the shared file above.
- `dhcppipe` writes to the DHCP client's pipe what the functions of `dhcpcsvc.dll` never would: every such request is
  refused, and the service still has its lease.
- The ARM64 installation with the firewall on did not get past "welcome" at its first logon, and not past "Applying
  computer settings" at the start after it. Not a fault of the branch's code, but only the firewall's service shows it:
  `ipnathlp.dll` loads a type library in its `DllMain`, with the loader lock, and the port's `oleaut32` (Wine's) asked
  for a function of `ntdll.dll` inside the lock of its string cache the first time a module looked at a debug channel
  (`winecrt0`). Two threads, each with the lock the other wanted; the Themes service is in the same process. Corrected
  in `third_party/wine/dlls/winecrt0/debug.c`, every module of Wine built again; `bstrlock` shows it (DEADLOCK before,
  on either port). With them in place the same installation started three times of three with four processors.

`MsiEnumProductsEx` for all users (S-1-1-0) left out a product that is only advertised to the caller; SP3 lists it, and
now so do we (`msitest`, "advertised", 915 lines with it). SP3 finds it by a key it writes when a product is published
and we do not, so the same product of another user is still missed (`GAPS.md`).

On the way: safe mode did not start on ARM64, the display drivers of the port not being among those safe mode may load
(`hivesys.inx`, for both ports; on 32-bit it could not be chosen in the emulator, `GAPS.md`). The service of rasman answers a request it does not know. The log of the
Wine modules (`PIXP_WINELOG`) no longer takes the loader lock either. The two x86 DLLs setup cannot register on ARM64
are in the log of an installation from before this branch as well (`GAPS.md`).

## Testing again

```
scripts/sp3/sp3vm.sh start|cd|run "CMD" OUT|stop      the real SP3, as a guest without network
scripts/sp3/expcmp.py                                 what SP3 exports and a build does not
scripts/sp3/fdis.py DLL FUNCTION                      a function of SP3 and what it calls, as assembly
scripts/sp3/x86cl.sh FILE.c                           builds a test for x86
scripts/sp3/x86cmp.py [NAME...]                        an x86 DLL of ours against those of the SP1 and SP3 CDs
tools/tests/sp3test.c LETTER, sp3more.c LETTER        the tests; each letter is a group of functions
tools/tests/msitest.c DIRECTORY                       Windows Installer 3
tools/tests/dhcppipe.c                                requests to the DHCP client's pipe that no function sends (the port alone)
tools/tests/bstrlock.c                                the loader lock against oleaut32's string cache (the port alone)
```

A swapped kernel runs only from the second restart on, and `ntdll.dll` cannot be replaced while the system starts: rename
the one in use first.
