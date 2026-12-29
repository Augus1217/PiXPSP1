# Resume prompt: scatter/gather lists in the 32-bit HAL

Written 2026-12-28. Paste this into a new session in the repository, or have it read this file. Everything
below was found by reading; nothing was built or run.

## The task

`hal/halarm/armdma.c` (the 32-bit ARM HAL) builds a wrong scatter/gather list for a transfer whose buffer is a
chain of several MDLs. The ARM64 HAL had the same lines and was corrected on 2026-12-10 (commit `514dbc29`);
the correction was never taken to the 32-bit file. Take it there.

Done means:

1. Both functions named below are corrected in `hal/halarm/armdma.c`.
2. The 32-bit HAL builds, and an installed 32-bit system starts in QEMU with its disk and network working.
3. A transfer over a chain of MDLs has been shown to give the right list (see "Testing").
4. The entry is gone from `GAPS.md`.

## The fault: two halves, to be changed together

**1. `HalpBuildScatterGatherList` runs past the end of an MDL.** It starts each run with `Run = Remaining`, all
that is left of the transfer. `IoMapTransfer` ends a run where the next page does not follow the one before; it
knows nothing of the MDL's length. For a packet of 14 bytes of header and 1000 bytes of data in two MDLs, the
list has one element of 1014 bytes at the header: the device gets the header and whatever lies behind it in
memory. On ARM64 this was seen as network packets with a good first 14 bytes and garbage after.

The run has to end with its MDL:

    Run = (ULONG)(((PUCHAR)MmGetMdlVirtualAddress(Mdl) + MmGetMdlByteCount(Mdl)) - Va);
    if (Run > Remaining) {
        Run = Remaining;
    }

**2. `HalpCalculateScatterGatherListSize` counts too few elements.** It ignores the MDL and counts the pages
`CurrentVa` and `Length` span. A chain needs an element for each page of *each* MDL: five buffers of 300 bytes are
at least five elements, and the count says one or two. The list is allocated by this size.

**Do not correct the first without the second.** Today the wrong runs keep the list short; with right runs and
the old size, the list is written past the end of its nonpaged pool block.

`hal/halarm64/armdma.c` has both corrected. The two files differ in these two places only:

    diff hal/halarm/armdma.c hal/halarm64/armdma.c

## Who uses it

Callers in XP's tree, found with grep and not followed further:

- `net/ndis/sys/dma.c`: NDIS, for a miniport that asks for scatter/gather DMA. Packets are chains of MDLs, so
  this is where the fault would show.
- `drivers/storage/scsiport/internal.c`: a request normally has one MDL, where the old code is right.
- `drivers/video/ms/port/dma.c`: the video port.

No driver in `drivers/` of this repository calls it by name. That fits nothing having been reported on the
32-bit port, but which of its miniports reach the code through NDIS or scsiport was not checked. Start there: it
decides how urgent this is and what can test it.

## Steps

1. Run the diff above, and check that the 32-bit file still lacks both changes.
2. Copy the two changes. The file is the port's own (no `.ntdiff`), so edit it directly. Keep the comments.
3. Check the pointer arithmetic for 32 bits (`Va`, `Run`): it should need no change.
4. Build the 32-bit HAL. `build/pixp.sh --platform arm` lists the stages; `scripts/build/kernel.sh` and
   `build/README.md` have the kernel and HAL.
5. Test, then remove the entry from `GAPS.md` and commit.

## Testing

- A small test driver is the direct proof: chain MDLs of 14, 300 and 5000 bytes, call the adapter's
  `GetScatterGatherList`, and compare each element with `MmGetPhysicalAddress` of the bytes it should cover.
  Check that the lengths add up and that no element crosses the end of an MDL. Begin one buffer in the middle of
  a page. `drivers/pixpcrash` is the model of a test driver that no installation carries.
- The size: ask `CalculateScatterGatherList` for the same chain, and compare it with the number of elements
  built. The size is in bytes and includes the header.
- Then the ordinary check: the installed 32-bit system starts in QEMU, copies a file and compares it, and has
  its network address.
- A full installation is not needed. Replace the HAL on an installed image.

## Rules that matter here

- One build at a time, and at most two emulators.
- Work on `main`. Other sessions may have uncommitted changes in the tree: commit by path, never `git add -A`.
- The repository is public: no Microsoft source and no binaries. Run `tools/srcaudit.pl` before committing new
  files.
