# Resume: Service Pack 3 functions, Installer 3, firewall, x86 DLLs (branch SP3-work, 2026-12-29)

Nothing of this branch is pushed; the user is asked before a push or a release. What is done: `docs/SP3-EXPORTS.md`.

## Open
1. A full installation of the ARM64 card with the firewall on in `winnt.sif`:
   `build/make-card.sh --platform arm64 --unattended --firewall --disk-mb 12000`, then `scratch/rdp/inst64.sh CARD a64inst`.
   On 2026-12-29 Setup took the card's own partition (1.2 GB free), ran it full, and stopped with C0000221. ARM64 cards now ask
   for 1.7 GB (`make-xptxtsetup.sh`). To see: Setup makes a partition of the free space; port 445 does not answer from outside;
   the box on the Advanced page is ticked; SharedAccess and ALG are there; x86 programs open sockets without `x86-sockets.cmd`;
   `IsFeatureEnabledForUrl(6, ...)` gives 1. Make the card again without the options afterwards.
2. Question to the user: `MsiRemovePatches` and `MsiApplyMultiplePatches` have the numbers 282-285; SP3 has them at 237-240, where
   SP1 has others.

Delete this file when both are closed. (`fwtest.exe` without an option switches the firewall on.)
