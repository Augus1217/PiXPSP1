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
| Tier 1, ordinary programs (55) | 55 | 55 | 20 |
| Tier 2, programs for administration (73) | 28 | 28 | 0 |
| Tier 3, Windows itself (111) | 78 | 78 | 34 |

- **x86 programs.** Only `ntdll`, `kernel32`, `gdi32` and `rpcrt4` of the DLLs in question are built from the tree for
  x86. The others are the files of the XP CD, which
  [stay unchanged by decision](../clanker/docs/design-decisions.md); "CD file" in the table is such a function.
- **msi (45).** They belong to Windows Installer 3. The source trees have 2.0. Open.
- **x86 only (3).** `KiFastSystemCall`, `KiFastSystemCallRet` and `KiIntSystemCall` name x86 code; native builds have none.
- **Left out (30).** The table says why for each: the service behind it is not in the port (key negotiation of IPsec,
  the wireless service of SP2, UPnP folders, Windows Update), or it is of no use outside Microsoft's x86 files.

Not looked at: 223 C++ names (221 of them in `msvcp60`), and functions SP1 has whose behaviour SP2 or SP3 changed.

## Ordinals

No ordinal of SP1 has moved and no export has gone. `sdk/defs/sp1/NAME.ord` holds the numbers of the SP1 files of the CD,
and `tools/xpdeford.pl` puts them into the `.def` of the image just before it is linked; new names come after the last
number. Twelve functions were there before by number alone (`shell32` 727 and eleven of `shlwapi`): they keep it and have
their name too (`NAME.named`).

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

## What was tested

In QEMU on 2026-12-29, against the lists of the real SP3: ARM64 and 32-bit ARM natively, and x86 programs on ARM64 for
the four DLLs that are built for x86. Every line is the same but for those explained above, paths, and things only the
machine decides (its network, its adapters). On 32-bit ARM also as a limited user, who is refused what SP3 reserves for
administrators. Not tested: a board, and an ordinary x86 program that needs one of the functions of a "CD file" DLL.

## Testing again

```
scripts/sp3/sp3vm.sh start|cd|run "CMD" OUT|stop      the real SP3, as a guest without network
scripts/sp3/expcmp.py                                 what SP3 exports and a build does not
scripts/sp3/fdis.py DLL FUNCTION                      a function of SP3 and what it calls, as assembly
scripts/sp3/x86cl.sh FILE.c                           builds a test for x86
tools/tests/sp3test.c LETTER, sp3more.c LETTER        the tests; each letter is a group of functions
```

A swapped kernel runs only from the second restart on, and `ntdll.dll` cannot be replaced while the system starts: rename
the one in use first.
