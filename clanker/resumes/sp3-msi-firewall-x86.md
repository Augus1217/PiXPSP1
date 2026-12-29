# Resume: Service Pack 3 functions, Installer 3, firewall, x86 DLLs (branch SP3-work, stopped 2026-12-29 18:15 for maintenance)

Nothing of this branch is pushed; the user is asked before a push or a release. No build and no emulator of this work was left running.
After a restart BigDisk must be mounted before a build. The helper files of the old scratchpad are in `~/pixp-build/scratch/sp3-s`.

## Done
- Installer 3 (45 functions): built on ARM64, ARM and x86. ARM64 compared with a real SP3 (`tools/tests/msitest.c`): the same but for
  SP3's own fault (b.txt deleted with a component still installed).
- Firewall (ICF): built on both ports, off by default. ARM64 and 32-bit ARM: switched on (`tools/tests/fwtest.cpp`), connections from
  outside time out. ARM64: also by the box on the Advanced page, and still on after a restart.
- x86 DLLs built and right against the CD's (`scripts/sp3/x86cmp.py`): netapi32 regapi advapi32 apphelp dhcpcsvc ws2_32 polstore msi
  wininet authz iphlpapi userenv cryptnet wintrust adsldpc rasman wzcsapi shlwapi ole32 urlmon.

## Open
1. x86: sxs and shell32 lack `eh vector constructor iterator' (`build/x86sup5.asm` is to give it; still unresolved in the last build:
   see whether it is assembled). syssetup (utils.cpp changed), netshell, ddraw (headers made since) to build; check rasapi32, newdev;
   msvcrt, winsta, oleaut32 to look at. odbc32 stays the CD's (ours has 29 functions fewer). Services do not run under WOW64.
   `~/pixp-build/scratch/b/q19.sh` is the build to run again. Then `OWN` in `build/make-wow64x86.sh`, remake x86sys, test in the guest.
2. 32-bit ARM: msitest; firewall after a restart (`scratch/rdp/fresh32.sh` makes the disk; its SharedAccess needs `sc config ... depend= Netman/ALG`).
3. The ARM64 guest's screen was in Windows Classic: the user asked what happened to Luna. Check its theme setting
   (`sp3-s/th.cmd`), and that a fresh start of the disk without the changes looks the same.
4. `[Homenet] InternetConnectionFirewall = *` in winnt.sif, by a full install (two a day at most).
5. Documents: docs/SP3-EXPORTS, GAPS.md (ICS; the NLA service has no source), ARCH-CASES.md, design-decisions.md. Ordinal checks.
6. Answer owed: SP3's own x86 DLLs from its CD are probably not needed. Question: MsiRemovePatches and MsiApplyMultiplePatches have
   282-285, SP3 has them at 237-240, where SP1 has others.
