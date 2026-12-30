# Review of the whole tree, batch 2: the device drivers

Read-only review of 2026-12-30, branch `sp3-work-plus-review` (at `ca326ebd`). Scope: everything under
`drivers/`: bcmusb, bcmemmc, bcmeth, bcmwlan, bcmvideo, bcmsound, bcmaudio, bcmv3d, efifb, pixpahci,
pixpnvme, pixpe1k, pixphda, pixphgfs, pixpuvc, pixptherm, pixpcrash, symc810 (the port's lines of its
`.ntdiff` files) and the INFs and hive lists of `drivers/inf`. Nothing was changed, built or run.

**CONFIRMED** means the path was traced in the code from cause to effect. **PLAUSIBLE** means the
mechanism is in the code but the effect depends on timing, on a device's behaviour or on something that
would have to be run to be sure; each such finding says what that is.

Left out because they are already recorded: the wireless driver's link state race and the VideoCore
mailbox shared by three drivers without a lock (`docs/REVIEW-KERNEL-HAL.md` B9), the real-time
busy-wait threads of bcmusb and bcmwlan, the busy waits of the SD interrupt routine, the wireless key
readable under `HKLM\HARDWARE` (#13), and what `GAPS.md` lists (the console back at 640 by 480 after
Remote Desktop, HDMI sound 0.2 to 0.3 s late, cameras uncompressed only, no bounce buffers above 4 GB on
ARM64, no VirtIO driver).

Two facts found on the way that correct what batch 1 handed over:

- `bcmemmc` sets `NeedPhysicalAddresses` only when it transfers by DMA (`bcmemmc.c:3612`), and scsiport
  makes a master adapter only then (`scsiport/init.c:4641`). So scsiport calls `IoMapTransfer` for every
  transfer of the SD card only in QEMU and with the `SDDMA` option, not on a Pi 4 board in its default
  mode. The rig and the board differ here.
- On a 64-bit build scsiport does not take a miniport's "uncached extension" from the HAL when the
  miniport accepts 64-bit addresses: it allocates contiguous memory with `MmCached`
  (`scsiport/init.c:972-996`). `pixpnvme`'s comment at `pixpnvme.c:105-112` is right about that, and
  findings 7 and 8 follow from it. Any 64-bit port to a machine whose DMA is not coherent inherits it.

## Part A: defects

| # | Severity | State | Where | What |
|---|---|---|---|---|
| 1 | high | CONFIRMED | `bcmv3d/bcmv3d.c:907-918`, `1707-1714` | A buffer's pages are freed while another process still has them mapped read/write |
| 2 | medium | CONFIRMED | `bcmusb/usbbus.c:4447`, `bcmusb.c:1826` | Pi 5: devices on the second RP1 USB controller get no device object (keyboards and mice only) |
| 3 | medium | CONFIRMED | `bcmusb/usbbus.c:501-503`, `4367`; `pixpuvc/pixpuvc.c:1382` | Control transfers are cut at 1024 bytes and reported as complete; devices with longer configuration descriptors do not start |
| 4 | medium | CONFIRMED | `bcmusb/usbhost.c:2161-2180`, `1056-1081` | Position of the LED field of a HID report comes from the device unchecked: write past an 8-byte stack array |
| 5 | medium | CONFIRMED | `bcmusb/usbbus.c:3855-3861`, `3983` | Two devices with the same vendor, product and serial number get the same instance ID: bug check 0xCA |
| 6 | medium | PLAUSIBLE | `pixpuvc/pixpuvc.c:902-917`, `bcmusb/usbbus.c:4097-4100` | A failed camera request is sent again from inside its own completion; with the camera gone that nests up to 64 deep on one kernel stack |
| 7 | medium | PLAUSIBLE | `pixpnvme/pixpnvme.c:577-579`, `745`, `1100` | NVMe on a Pi 5: read buffers need only 4-byte alignment, and the flush after a read can write stale bytes over the ends of what the drive delivered |
| 8 | medium | PLAUSIBLE | `pixpnvme/pixpnvme.c:434`, `553-555` | NVMe on a Pi 5: the zeroed completion queue is never flushed; the first look at a line can wipe a completion out |
| 9 | medium | PLAUSIBLE | `bcmemmc/bcmemmc.c:2804-2852`, `3143` | SDHCI: no stop command after a data error in a multi-block transfer |
| 10 | low | CONFIRMED | `bcmusb/usbhost.c:2456-2462`, `usbbus.c:1101-1122` | Packet count of a bulk transfer overflows its 10 bits with a full-speed device on the root port |
| 11 | low | CONFIRMED | `bcmemmc/bcmemmc.c:900`, `994`, `1482` | A command that ends with an error bit waits the whole time-out (1 s or more at device IRQL) |
| 12 | low | CONFIRMED | `bcmemmc/crashdmp.c:43-55`, `315` | ARM64: the page file for a crash dump is sized from a structure of the wrong length and stays at 64 MB |
| 13 | low | CONFIRMED | `bcmsound/init.c:664-755`, `output.c:356-404` | The settings thread rebuilds the sound output with no exclusion against a stream that starts meanwhile |
| 14 | low | CONFIRMED | `bcmsound/synth.c:129-134` | Older sound driver only: user buffer checked with a truncating compare instead of `ProbeForRead` |
| 15 | low | CONFIRMED | `bcmusb/bcmusb.c:404-421`, `1192-1197` | The input DPC reads the class driver's callback a second time outside the lock |
| 16 | low | CONFIRMED | `bcmusb/usbbus.c:4463` | A device replaced in the same slot within one scan keeps the old device object |
| 17 | low | CONFIRMED | `bcmusb/xhci.c:1404`, `1475` | xHCI: interrupt IN transfers are limited to 64 bytes whatever the endpoint's packet size |
| 18 | low | CONFIRMED | `bcmusb/usbbus.c:962` and six more, `bcmeth/bcmeth.c:276,285`, `bcmvideo/mailbox.c:90-91,148` | ARM64: some buffers go to VideoCore-side hardware without the 0xC0000000 alias the other drivers add |
| 19 | low | CONFIRMED | `bcmeth/bcmeth.c:690-704`, `764-779`, `1068-1097` | Ethernet: a timer never cancelled at halt; a failed thread creation leaves filter requests pending for ever |
| 20 | low | CONFIRMED | `bcmwlan/chip.c:1127-1132`, `sdio.c:678-684` | Wireless: a length from the chip can run the scan log off its buffer on ARM64; Pi 5 block used without a length check |
| 21 | low | CONFIRMED | `bcmv3d/bcmv3d.c:955-969`, `1838-1855`, `1481-1623` | 3D: no limit on buffers, the self test is open to all and leaves the MMU changed, one job can hold the device for 30 s |
| 22 | low | CONFIRMED | `pixphgfs/pixphgfs.c:1475-1491`, `1000-1007` | Shared folders: removing a folder that is not empty reports success and removes nothing |
| 23 | low | CONFIRMED | `inf/arm64/pixpuvc.inf:20` | The camera driver is installed for one device, VMware's virtual camera |
| 24 | low | CONFIRMED | `bcmemmc/bcmemmc.c:2493`, `2703-2731` | SD: block number plus count can wrap; a card re-initialisation of 100 ms and more runs at device IRQL |
| 25 | low | PLAUSIBLE | `bcmusb/usbbus.c:3932-3944`, `3398-3401`, `3465-3472`, `4097-4114` | USB bus: races between removal by Plug and Play and an unplug, and at the stop of an isochronous pipe |
| 26 | low | PLAUSIBLE | `bcmusb/bcmusb.c:1706-1761`, `xhci.c:1385`, `1057-1060` | USB: start-up failure leaks, a residual from the controller used unchecked |
| 27 | low | PLAUSIBLE | `bcmvideo/bcmvideo.c:852-859` | Display: after a mode set whose remap fails, the driver still describes the freed frame buffer |
| 28 | low | PLAUSIBLE | `bcmsound/hdmi.c:1020-1036`, `init.c:238,295`, `bcmwlan/bcmwlan.c:135` | Sound: waits of up to 200 ms at dispatch level; log file handles that are not kernel handles |
| 29 | low | PLAUSIBLE | `pixpahci/pixpahci.c:837-839`, `199-215`, `290-301` | AHCI: 64-bit DMA claimed without asking the controller; half-second stalls in the error path |
| 30 | low | PLAUSIBLE | `pixpnvme/pixpnvme.c:300-314`, `183-185`, `174` | NVMe: waits of up to 30 s at device IRQL; the largest transfer the drive takes is not asked |
| 31 | low | PLAUSIBLE | `pixpe1k/pixpe1k.c:785-786`, whole file | e1000e: no shutdown handler; a reset does not tell NDIS that sends can go on |
| 32 | low | PLAUSIBLE | `pixphda/pixphda.cpp:1117-1119`, `239-263`, `1850-1855` | HD Audio: the timer's DPC can still run when the objects it calls are freed; no power handling |
| 33 | low | PLAUSIBLE | `pixpuvc/pixpuvc.c:778-781`, `1571-1573`, `86`, `1376-1395` | Camera: lock given up in the middle of a packet; stop from two places at once; 26-byte probe for every version |
| 34 | low | PLAUSIBLE | `pixphgfs/pixphgfs.c:1647-1654`, `1745-1746`, `1390-1393` | Shared folders: nothing serialises requests on one file object |
| 35 | low | PLAUSIBLE | `inf/pixprndis.inf:28`, `69-74`; `inf/arm64/virtnone.inf:19-20` | The Remote NDIS INF copies two files and names no source; a stale comment |

1 high, 8 medium, 26 low.

### 1. A 3D buffer's pages are freed while another process still has them mapped (`bcmv3d.c:907-918`)

`V3dFreeBo` unmaps the user view only `if (Bo->UserAddress != NULL && Bo->UserProcess ==
PsGetCurrentProcess())`, and then frees the pages with `MmFreePagesFromMdl` in every case. A buffer
belongs to a file object (`V3dFindBo` compares `Bo->Owner` with it), not to a process, so a second
process that holds the same file object (a handle duplicated into it, or inherited by a child) can send
`IOCTL_BCMV3D_GEM_CLOSE` (`1707-1714`), or be the one in whose context the last handle is closed
(`1782`). The first process keeps a read/write view of physical pages that are now free.
`\Device\BcmV3d` is made by `IoCreateDevice` with no security descriptor of its own and its controls are
`METHOD_BUFFERED`, `FILE_ANY_ACCESS`: the limited account reaches it. `Bo->UserProcess` is also a bare
`EPROCESS` pointer with no reference (`1053`), compared after the process may have gone and its address
been reused.

- **Failure:** a program of two processes written for it reads and writes whatever those pages are used
  for next (kernel pool, another user's program): memory disclosure, corruption, a way to system rights
  for the limited user; by accident (a GL program that hands its handle to a child) a bug check for a
  corrupt page frame list. Pi 4 only (the only board with this core).
- **Fix:** reference the process when the buffer is mapped (`ObReferenceObject`) and release it at the
  free; when the free comes from another process, attach to the owner (`KeStackAttachProcess`) and
  unmap first, or refuse `GEM_CLOSE` from any process but the one that mapped. Never reach
  `MmFreePagesFromMdl` with a view still there.

### 2. Pi 5: devices on the second RP1 controller get no device object (`usbbus.c:4447`, `bcmusb.c:1826`)

The RP1 of a Pi 5 has two xHCI controllers; `bcmusb.c:1740-1745` starts the second as
`Extension->SecondHost`. It is used at four places only (`725-808`): the scan and the keyboards and
pointers. Every routine the bus driver calls (`UsbGetFunction` and the other `UsbFunction*`,
`bcmusb.c:1826-2476`) works on `&FunctionHost->Host`, the first controller, and `UsbBusScan`
(`usbbus.c:4447`) asks only those.

- **Failure:** on a Pi 5 a storage device, sound device, network adapter or camera in a port of the
  second controller (one USB 3 and one USB 2 port of the four) does nothing at all, with no message; a
  keyboard or mouse in the same port works, which makes the fault look like the device's.
- **Fix:** give each host its own bus scan (the function routines take the host as a parameter; the
  child records which host it is on), or one list of functions over both hosts.

### 3. Control transfers are cut at 1024 bytes and reported as complete (`usbbus.c:501-503`, `4367`)

`BusControl` clamps every control transfer to `USB_BUFFER_SIZE` (1024) and returns success with the
clamped length; the child's own copy of the configuration descriptor is cut at
`BUS_CONFIGURATION_SIZE` (1024) as well (`4367`), and `BusFindInterface` and the select-interface code
work on that copy.

- **Failure:** a device whose configuration descriptor is longer than 1 KB cannot be used. That is the
  rule for cameras with several formats and frame sizes, and common for sound devices with several
  rates. `pixpuvc` refuses such a camera outright: `pixpuvc.c:1382` fails the start when fewer bytes
  came back than `wTotalLength` (traced). XP's `usbccgp` and `usbaudio` would see interfaces missing
  past the cut.
- **Fix:** move control data in stages of the buffer size (the data stage of a control transfer can be
  continued), and size the child's copy from `wTotalLength`.

### 4. HID LED field position from the device is used unchecked (`usbhost.c:2161-2180`, `1056-1081`)

`UsbParseReport` records where the LED usage sits in the output report (`LedOffset`, in bits, a
`USHORT`) and the report's length as `(UCHAR)((bits + 7) / 8)`; the only guard is `LedLength >= 8`.
`UsbHidSetIndicators` then sets bits in `Report[(Offset + LedOffset + Index) / 8]`, where `Report` is 8
bytes on the stack. A descriptor whose output report is longer than 2040 bits makes the `UCHAR` wrap to
a small length, which passes the guard, with the LED field anywhere up to 8 KB in; even without the
wrap, a 7-byte report with a report ID and the LED field in its last bits reaches byte 8.

- **Failure:** a USB device with such a report descriptor (a hostile or broken one, or a programmable
  keyboard with a large output report) overwrites kernel stack beyond the array when the lock keys'
  lights are set: a bug check, or controlled corruption. The file is shared with the firmware, where
  the same happens before the system starts.
- **Fix:** keep the length as a `USHORT`, and refuse the keyboard's LEDs unless
  `(Offset + LedOffset + count) / 8 < sizeof(Report)`.

### 5. The same serial number twice gives the same instance ID (`usbbus.c:3855-3861`, `3983`)

A child's instance ID is its serial number string, and `UniqueID` is reported TRUE. Nothing looks for a
second child with the same vendor, product and serial number.

- **Failure:** two devices of one kind with the same serial number plugged in together (cheap memory
  sticks and card readers with a serial of zeros or "123456789ABC" are common) make XP stop with
  0xCA, PNP_DETECTED_FATAL_ERROR (duplicate device object). XP's own hub driver drops the serial number
  of the later device in this case.
- **Fix:** when a new child's identifiers equal an existing child's, clear its serial number (the ID
  then comes from the port, not unique).

### 6. A failed camera request is sent again from inside its completion (`pixpuvc.c:902-917`)

`UvcTransferDone` sends a failed isochronous request again at once (`UvcSend`) unless the stream is
stopping, the request was cancelled, or 64 have failed in a row. Once the camera is gone the bus
completes the request inside `IoCallDriver` (`usbbus.c:4097-4100`: `Child->Gone || Child->Stop`
completes in the dispatch routine), so the completion routine runs nested in the `UvcSend` that the
previous completion called: `UvcTransferDone`, `UvcSend`, `IoCallDriver`, `UsbBusDispatch`,
`IoCompleteRequest`, `UvcTransferDone`, and so on, up to 64 rounds on one stack. The kernel stack of the
ARM64 port is 0x6000 bytes (`ported/base/published/ntarm64.w.ntdiff:156`).

- **Failure:** unplugging a camera that is showing a picture, or disconnecting it from a virtual machine
  in the host's menu, can overflow the kernel stack: a bug check. PLAUSIBLE because the frame sizes of
  the five routines were not measured: at about 400 bytes a round it is past the limit, at 200 it is
  not; a compiler that turns the last calls into jumps shortens it.
- **Fix:** do not send again on `STATUS_DEVICE_NOT_CONNECTED`; send failed requests again from a DPC or
  a timer, never from the completion routine itself.

### 7. NVMe: the flush after a read can write stale bytes over its ends (`pixpnvme.c:577-579`, `1100`)

The driver's shared memory and the callers' buffers are cached memory (see the second fact above), and
it flushes by hand with `HalFlushDcacheRange`, which cleans and invalidates: before the command
(`745`) and once more after a read (`577-579`). It sets `AlignmentMask = 3`. Where a read buffer starts
or ends inside a 64-byte cache line, the rest of that line is somebody else's memory. If that neighbour
is written while the drive is writing the buffer, the processor loads the line (with the buffer's old
bytes), marks it dirty, and the flush after the read writes the whole line back: the old bytes over
what the drive delivered.

- **Failure:** on a Pi 5 with an NVMe drive, up to 63 bytes at either end of a read are silently the
  buffer's previous content. It needs a buffer that is not aligned to 64 bytes (a pool or heap block
  read directly, a program doing unbuffered I/O; the cache manager's and the pager's buffers are whole
  pages and safe) and a write next to it during the transfer, so it is rare and then looks like a bad
  drive. Virtual machines are coherent and not affected. `bcmemmc` has a gate for exactly this
  (`bcmemmc.c:2523`: buffers not aligned to 64 bytes go through its bounce buffer).
- **Fix:** `AlignmentMask = 63` so that the class driver and the file systems align, and a bounce buffer
  (or refusal) for what still arrives unaligned.

### 8. NVMe: the zeroed completion queue is never flushed (`pixpnvme.c:434`, `553-555`)

`NvmeStart` zeroes the whole shared memory (`434`), which leaves those lines dirty in the caches, and
flushes only the admin submission queue and the identify page afterwards. `NvmeService` flushes a
completion entry's line before reading it (`554`). For the admin queue that is harmless: `NvmeAdmin`
starts polling before the drive has answered, so the first flush writes zeros where nothing is yet. The
I/O completion queue is looked at only from the interrupt and the poll timer (`604`, `624`), that is,
normally after the drive has stored a completion: if the zeroed line is still dirty in a cache at that
moment, the flush writes the zeros over the completion.

- **Failure:** on a Pi 5, a command whose completion is the first in its cache line after a start is
  never seen as done: the request times out, scsiport resets the bus, `NvmeResetBus` runs `NvmeStart`,
  which dirties the lines again. A stall of ten seconds and more at the start, perhaps repeated.
  PLAUSIBLE: it depends on whether the 32 lines are still in a cache and on whether a timer poll came
  first; the Pi 5 does start from NVMe, so mostly they are not or it did.
- **Fix:** `NVME_FLUSH(Extension->Memory, MEMORY_SIZE)` right after the zeroing, before the controller
  is enabled.

### 9. SDHCI: no stop command after a data error (`bcmemmc.c:2804-2852`, `3143`)

On a data error in a multi-block transfer the interrupt routine resets the command and data lines and
fails the request; no CMD12 is sent (the automatic one comes only at the end of the block count). The
SDHOST path does send it (`SdhostStopTransfer`, `2910`).

- **Failure:** after a CRC or time-out error in the middle of a multi-block read or write the card can
  stay in its data state and answer the retry with no response; the request fails after its retries
  where one stop command would have let it through. Shows as an I/O error or a delayed-write failure
  after a single transient error. PLAUSIBLE: cards differ in what they do after the lines are reset.
- **Fix:** after the line reset, when the failed command was a multi-block one, send CMD12 and wait for
  the card to leave busy.

### 10. Bulk packet count overflows with a full-speed device on the root port (`usbhost.c:2456-2462`)

`UsbStartPipe` writes `Packets << 19` into the 10-bit packet count of the channel; `usbbus.c:1101-1122`
moves bulk data in chunks of 64 KB. With a full-speed endpoint (packets of 64 bytes or fewer) that is
1024 packets and more, which runs into the PID bits. Reached only where a full-speed device sits
directly on the root port (a Pi Zero 2 W; behind the board's hub `UsbOpenPipe` refuses the pipe).

- **Failure:** large transfers to a full-speed storage or serial device on a Zero 2 W fail or corrupt.
- **Fix:** cap the chunk at 1023 packets.

### 11. A failed SD command waits its whole time-out (`bcmemmc.c:900`, `994`, `1482`)

`HostWait(…, INTERRUPT, INT_CMD_DONE | INT_ERR, INT_CMD_DONE)` returns when the register, masked with
both bits, equals the done bit alone (`HostWait`, `597-615`). A command that ends with the error bit
set never gives that value, so the wait runs to `TIMEOUT_US` before the error is looked at.

- **Failure:** each command that ends in an error costs a second or more of stall at device IRQL in the
  start-I/O path; also CMD8 at the start of a version 1 card.
- **Fix:** wait for either bit, then test which.

### 12. ARM64: crash dump page file sized from a structure of the wrong length (`crashdmp.c:43-55`, `315`)

`BCM_BASIC_INFORMATION` declares the three pointer-sized fields of `SYSTEM_BASIC_INFORMATION` as
`ULONG`. On ARM64 its size is not the system's, the query returns `STATUS_INFO_LENGTH_MISMATCH`, and the
code falls back to a 64 MB page file with the `CRASHDUMP` option.

- **Failure:** on ARM64 a crash dump asked for with that option cannot hold the memory; the dump is cut
  or not written.
- **Fix:** `ULONG_PTR` for the three fields (and `KAFFINITY`).

### 13. The sound settings thread rebuilds the output unguarded (`bcmsound/init.c:664-755`)

When CONFIG.TXT could not be read at the driver's start, `BcmSoundSettingsThread` reads it once the
file systems are there and, if it names `sound_output`, `debug_sound` or `sound_cts`, shuts the output
down and initialises it again. The only test is `WaveBuffer != NULL` before it begins (`711`). A stream
that runs between `EngineInitialized = TRUE` (`output.c:356`) and the making of the ring (`373-404`)
starts the DMA with control blocks that are not there; a stream run just before is stopped by the
shutdown and not started again.

- **Failure:** in the first seconds after the start, a start-up sound that is lost or a player that
  stalls; in the narrow case a write through a stale pointer at dispatch level.
- **Fix:** take the engine's lock (or a mutex shared with the stream's state changes) around the
  rebuild, and restart a stream that was running.

### 14. Older sound driver: user buffer not probed (`bcmsound/synth.c:129-134`)

`(ULONG)(Data + Count) > (ULONG)MM_HIGHEST_USER_ADDRESS` has no wrap check on 32 bits and truncates the
pointer on ARM64, so a kernel address passes; a read of an unmapped kernel address is not caught by
`try/except`. Only `bcmsound.sys`, which `raspisnd.inf` no longer installs (systems installed before
2026-12-25 still have it).

- **Fix:** `ProbeForRead`.

### 15. Input DPC reads the callback twice (`bcmusb.c:404-421`)

`ClassService` is tested under the lock and read again at the call without it; the removal of the
keyboard or pointer port device zeroes it under the lock in between (`1192-1197`): a call through NULL
at dispatch level. Only at a removal of those devices.

- **Fix:** copy the connect data under the lock and call through the copy.

### 16. A device replaced in the same slot keeps the old device object (`usbbus.c:4463`)

A child is matched by host slot, vendor and product alone. A device that drops off and comes back into
the same slot within one 256 ms scan (a bounce, a device that resets itself, a mode switch that keeps
its identifiers) keeps its device object though the device is unconfigured again: every request fails
until it is unplugged for longer. A generation count in `USB_DEVICE` settles it.

### 17. xHCI interrupt IN limited to 64 bytes (`xhci.c:1404`, `1475`)

The transfer block for an interrupt IN endpoint is `RING_DATA_SIZE` (64) bytes whatever the endpoint's
packet size; high-speed interrupt endpoints go to 1024. A device that sends more (some hubs' status,
high-speed HID with long reports, network adapters' notifications) gets a babble or a cut report. The
DWC2 path uses the endpoint's size.

### 18. ARM64: the VideoCore alias is added in some places and not in others

On ARM64 the HAL gives physical addresses (`hal/halarm64/jxhwsup.c:134`); `bcmusb.c:1677`,
`bcmsound/output.c:399`, `hdmi.c:678` and `bcmemmc.c:3329` add 0xC0000000 themselves. The bus driver's
bounce, read and isochronous buffers (`usbbus.c:962, 1045, 1122, 2296, 2498, 3598, 4378`), the
Ethernet's USB pipes (`bcmeth.c:276, 285`) and the display's mailbox buffer (`mailbox.c:90-91, 148`) do
not. For the DWC2 that matters only on a BCM2837 under ARM64, which is not a supported board (QEMU's
raspi3b has the aliases alike and hides it); the mailbox takes either by report, which was not checked
here. No failure on a supported board; one helper would make the places alike.

### 19. Ethernet: timer and thread at the edges (`bcmeth.c`)

The request timer is never cancelled at halt, and the worker thread may set it as its last act
(`690-704`, with `genet.c:855-880` and `gem.c:1134-1168`): the timer routine then runs on a freed
adapter. A failed `PsCreateSystemThread` is ignored (`764-779`): the adapter starts without its thread,
and every set of the packet filter pends for ever (`1477`), which hangs the binding of TCP/IP. Both need
an unlucky moment or memory pressure at the start.

### 20. Wireless: lengths from the chip (`chip.c:1127-1132`, `sdio.c:678-684`)

`ChipLogScanResult` adds an offset and a length from the chip's firmware without a check; on ARM64 the
end pointer is then up to 4 GB ahead and the walk over the information elements runs off the frame
buffer (on 32 bits the pointer wraps and the loop does nothing). It takes a wrong length from the
chip. The Pi 5's configuration block at `Registers + 0x400` is used without comparing with the mapped
length.

### 21. 3D core: smaller things (`bcmv3d.c`)

No limit on what one user allocates (`955-969`: buffers of up to 256 MB of locked physical pages each,
until memory or the core's address space is gone). `SELF_TEST` (`1838-1855`) is open to everyone while
the core is in use and leaves the MMU control and the interrupt masks changed; `V3dStart` does not set
them again. A job with nonsense lists holds the device's mutex for up to 500 ms, one that keeps
stepping for up to 30 s (`1481-1623`), with every other GL program waiting. One page table serves all
clients (as on Linux), so a job can address another program's buffers.

### 22. Shared folders: removing a folder that is not empty (`pixphgfs.c:1475-1491`)

`FileDispositionInformation` asks nothing of the host for a directory, and the host's refusal at
cleanup is dropped (`1006`).

- **Failure:** `rd` of a folder with files in it on the shared drive reports success; the folder stays.
  NT's file systems answer `STATUS_DIRECTORY_NOT_EMPTY` at the set, which programs rely on.
- **Fix:** list the directory when it is marked for deletion and refuse if it has an entry.

### 23. The camera driver's INF names one device (`inf/arm64/pixpuvc.inf:20`)

`USB\VID_0E0F&PID_000B`, VMware's virtual camera. Any other camera of the class gets no driver,
although the driver is written for the class and `GAPS.md:88` reads as if cameras in general worked
("Cameras: uncompressed video only"). A class match is not simple (a camera is a composite device and
the bus makes one device object per device, so its compatible ID is the generic `Class_EF`), so either
say it in GAPS.md or let the bus report a video-class compatible ID for a device that has a video
control interface.

### 24. SD: wrap and long work at device IRQL (`bcmemmc.c:2493`, `2703-2731`)

`Lba + Count` can wrap for a block number near 4 G and pass the range check (the card then refuses).
`EmmcBackTo33` and `HostInitializeCard` run from start-I/O: a power cycle of about 100 ms, up to 1000
ACMD41 and a mailbox call, all at device IRQL.

### 25. USB bus: removal and stop races (`usbbus.c`)

A remove request deletes the child when it is gone even if Plug and Play has not been told through the
relations yet (`3932-3944`): a disable racing an unplug can delete it twice. A request queued just after
the child's thread ended is never completed (`4097-4114`). `BusStopIso` waits 10 ms for the channel to
halt; if it has not, the later halt is never acknowledged (the interrupt routine takes halts only for
busy channels, `2583`), which is a level interrupt that stays, and requests of the ring are completed
while the interrupt routine may still finish a packet in them (`3398-3401`, `3465-3472`). Requests in
the child's queue have no cancel routine: one behind a 20 s bulk time-out cannot be taken back.

### 26. USB: start-up leaks and an unchecked residual

`DriverEntry`'s failure paths leave the common buffer, the register mappings and the queue's pool
(`bcmusb.c:1706-1761`); the thread handle is never closed (`1793`). `xhci.c:1385` computes
`Length - Residual` from the controller's event without checking that the residual is no larger (a
controller's fault would become a very long copy). A slot number above the table's size is dropped
without disabling the slot (`1057-1060`).

### 27. Display: state after a failed remap (`bcmvideo.c:852-859`)

When the VideoCore has already switched and the claim or mapping of the new frame buffer fails, the
extension still describes the old one, which the VideoCore has freed: a black or garbled screen until
the next mode set.

### 28. Sound: waits at dispatch level, log handles

`HdmiStart` runs with the engine's spin lock held (`output.c:768`) and polls the packet RAM status for
up to 100 ms twice when the display is gone (`hdmi.c:1020-1036`). The log files of `debug_sound` and of
the wireless driver's log are opened without `OBJ_KERNEL_HANDLE` and the handle kept in a global
(`init.c:238, 295`; `bcmwlan.c:135`): a line logged from another process's context goes to whatever
that process has under the same handle number. Debug options only.

### 29. AHCI (`pixpahci.c`)

64-bit DMA is claimed without reading the capability bit (`837-839`); the stop of a port stalls up to
half a second twice and is called from the interrupt and timer path on any device error (`199-215`,
`396`); port registers are used without comparing the port number with the mapped length (`290-301`).
Virtual machines only, where none of it shows.

### 30. NVMe waits and limits (`pixpnvme.c`)

`NvmeWaitReady` stalls up to 30 s and `NvmeAdmin` 5 s a command at device IRQL, also from the bus reset
(`300-314`, `183-185`): a drive that has died freezes the machine for a minute at each reset. The
controller's own time-out and its largest transfer (MDTS) are not read; 128 KB is assumed (`174`).

### 31. e1000e (`pixpe1k.c`)

No shutdown handler, so the controller keeps receiving into its ring across a restart (harmless in a
virtual machine). A reset clears the "transmit full" state without `NdisMSendResourcesAvailable`
(`785-786`; only a protocol can ask for that reset).

### 32. HD Audio (`pixphda.cpp`)

The 10 ms timer is stopped with `KeCancelTimer` alone (`1117-1119`); a DPC already queued on another
processor can call the notify routine while the wave miniport or the adapter is being freed (`239-263`,
`1850-1855`). `KeFlushQueuedDpcs` after the cancel closes it. No power management interface: after a
standby the controller would stay reset.

### 33. Camera: smaller things (`pixpuvc.c`)

`UvcPictureDone` gives the lock up in the middle of `UvcPacket` (`778-781`), so a second completion on
another processor could hand the same picture out again (not reachable while the bus completes from one
thread). `UvcStop` can run from a device request and a stream request at once (`1571-1573`,
`1633-1635`, `1270-1275`, with synchronisation off at `1712`) and free the transfers twice. The probe
and commit blocks are always the 26 bytes of version 1.0 (`86`); version 1.1 defines 34. The second
read of the configuration is not compared with the first's length (`1376-1395`; a hostile device).

### 34. Shared folders: no serialisation on a file object (`pixphgfs.c`)

The driver never takes the resources of its file header. On a handle opened for overlapped I/O two
threads can have `HgList` free the directory's entries while the other walks them (`1647-1654`,
`1745-1746`), or a rename rewrite the name under a reader (`1390-1393`). A program has to do it on
purpose; any user of a VMware guest can.

### 35. INFs

`pixprndis.inf` copies `usb8023.sys` and `rndismp.sys` and has neither `LayoutFile` nor source disk
sections (the other INFs that copy files name `layout.inf`): where the two files are not already in
place, plugging a telephone in may end in a request for a disk. Not run. `virtnone.inf:19-20` still
says HD Audio and the SATA controller are gaps.

## Read closely and found right

- **bcmemmc:** ADMA table bounds and the 64-bit limit check, the bounce buffer and its 64-byte gate, the
  flushes before and after, the count of DMA control blocks, the layout of the uncached memory, capacity
  arithmetic, the lengths of the emulated SCSI answers, the crash dump path (allocates nothing).
- **bcmusb, xhci, usbhost:** the xHCI memory layout fits its allocation, event ring wrap and dequeue
  order, the cycle bit held and released with barriers before the doorbell, descriptor and report
  parsing bounds, transfer buffer bounds, the split-transaction state machine, typematic arithmetic,
  the IOCTL length checks.
- **usbbus:** the cancel-safe queues for interrupt reads and isochronous requests (claim by
  `IoSetCancelRoutine`, lock order), the ring indices and the DPC/ISR split, `KeSynchronizeExecution`
  use, packet offsets and lengths against the transfer buffer, pipe handle range checks, the thread
  shutdown order.
- **bcmeth:** frame bounds in both directions, GENET ring arithmetic and its flushes, GEM descriptor
  order with barriers before the start bit, high-address checks, multicast hashes, OID lengths.
- **bcmwlan:** SDPCM frame length checks, offsets of data and BDC headers, event lengths, rings under
  their lock, slot sizes, firmware and NVRAM blob bounds, the interrupt shared with the SD card's
  controller (both routines decline what is not theirs), halt order; the passphrase is never logged.
- **bcmvideo, efifb:** IOCTL buffer checks, mode index bounds, the reset-at-bug-check paths touch
  registers only and are not pageable, mode-set verification with fall back, fw_cfg byte order and DMA
  sequence, BAR decoding, the registry writing of the default mode.
- **bcmv3d:** the probe and exception frame around the user's handle array, handle ownership checks,
  zero-filled pages, page table range checks, cache synchronisation around jobs, interrupt status under
  `KeSynchronizeExecution`.
- **bcmsound, bcmaudio:** ring and control block layout, the barrier before DMA start, mixing
  arithmetic ranges, wave buffer bounds, the notify pointer cleared under the lock before release, EDID
  parsing, clock arithmetic, no floating point in the kernel, property size checks.
- **pixpahci, pixpnvme:** per-port memory layout, PRDT and PRP construction and bounds, short-read
  handling, interrupt acknowledge order, completion queue phase arithmetic over the wrap, command IDs
  from the device validated, LBA range checks.
- **pixpe1k, pixphda, pixpuvc, pixphgfs, pixphgnp, pixptherm:** ring set-up and frame bounds; the HDA
  reset sequence, ring indices, connection-list bounds and stream descriptor list; the camera's
  descriptor walk, payload header checks and stop order; the shared-folder protocol's reply and name
  bounds and directory entry packing; the thermal coefficients (equal to Linux's) and its WMI block
  sizes.
- **symc810:** the port's edits (adapter kind from the PCI device ID: the table equals the eight kinds
  the entry registers; the bus number counter; the pointer-width changes).
- **INFs and hive lists:** service types, start values and groups agree between the INFs and
  `hivesys.add`; `PnpInterface` 5 for the PCI miniports and 0 for `bcmemmc`; critical device entries
  carry class GUIDs; the KS category GUIDs and the proxy CLSID; the null-service INFs.

## Part B: what stands in the way of another processor

### Which drivers a new processor needs

| Driver | Kind | A RISC-V 64 port |
|---|---|---|
| bcmemmc, bcmeth, bcmwlan, bcmvideo, bcmsound, bcmaudio, bcmv3d, pixptherm | Raspberry Pi board drivers | not needed |
| bcmusb: DWC2 part (`usbhost.c`) | board | not needed |
| bcmusb: xHCI part (`xhci.c`) with `usbbus.c` | generic (a PCI xHCI controller of a virtual machine) | needed as is; today it is found through `bcmusb.c`, whose start-up is the Pi's |
| pixpnvme, pixpahci, pixpe1k, pixphda, pixpuvc, efifb | generic | used as is, with the points below |
| pixphgfs, pixphgnp | VMware on ARM64 only | leave out |
| symc810 | NT 4's miniport, the QEMU rig | portable (ScsiPort access only) |
| pixpcrash | test | portable |

### In the drivers a new processor would use

| Place | What | In `ARCH-CASES.md`? |
|---|---|---|
| `efifb/efifb.c:97` | `QEMU_CONFIGURATION_BASE 0x09020000`: the fw_cfg device of QEMU's ARM virt machine, compiled in. RISC-V's virt machine has it elsewhere (0x10100000); take it from ACPI or the device tree | no |
| `efifb/efifb.c:110` and its uses | `EFI_SWAP32` assumes a little-endian host (a big-endian one must not swap) | no |
| `efifb/efifb.c:1213-1217` | frame buffer mapped write-combined because device memory faults on unaligned stores: a property of the mapping, stated for ARM64 | yes (l.436) |
| `pixpnvme/pixpnvme.c:102,114` | imports `HalFlushDcacheRange` unconditionally: every HAL must export it (a no-op where DMA is coherent). What it stands for is "DMA is not coherent and the extension is cached", which is the HAL's to know | no |
| `pixpnvme`, scsiport | the cached "uncached extension" on 64-bit builds (see the top of this report) | no |
| `pixpahci`, `pixphda` | no cache maintenance at all, `MmCached` memory for rings (`pixphda.cpp:894`): right only where DMA is coherent | no |
| `bcmusb/bcmusb.c:1622`, `1665-1681` | `#ifdef _ARM64_` for the RP1 and for adding the 0xC0000000 alias: they mean "this board" and "this HAL gives physical addresses", not the processor | no |
| `bcmusb/usbhost.c:43-47`, `xhci.c:51-55` | the firmware's variant of the shared files uses raw volatile pointers and `__dsb(_ARM_BARRIER_SY)`; the driver's variant goes through `READ/WRITE_REGISTER_ULONG` and is portable | no |
| `bcmusb/usbhost.h` | RP1 USB addresses compiled in (board) | no |
| `bcmusb/usbbus.c:207` | trace UART addresses compiled in (with `USBTRACE` only) | no |
| xhci, NVMe, AHCI, e1000e, HDA rings | words written as host-endian `ULONG`: little-endian assumed; a big-endian port swaps at each | no |
| `bcmusb/usbbus.c` descriptor structures | `idVendor`, `wTotalLength`, `wMaxPacketSize` used directly: little-endian assumed (`pixpuvc` reads byte by byte and is safe) | no |
| `pixpe1k`, `pixphda`, `pixptherm` | registers through `READ/WRITE_REGISTER_*`: portable. On this port `WRITE_REGISTER_*` is a store followed by `KeFlushWriteBuffer` (`kernel/inc/arm64.h:1594`): a barrier after the device write, none before; a new port's macros should say the same or more | no |
| `symc810` | pointers in `ULONG` fields removed | yes (l.137) |
| 32-bit targets (MIPS, PowerPC) | `pixpnvme` and `pixpahci` put 64-bit addresses together from two halves and are fine; `pixptherm.c:75,296,377` uses `_WIN64` to mean "a Pi 5 can exist" | no |

### In the board drivers (not needed, listed so they are not copied)

| Place | What | In `ARCH-CASES.md`? |
|---|---|---|
| `bcmemmc/bcmemmc.c` `BCMEMMC_FAST` | `#if defined(_ARM64_) || defined(_ARM_)` that is in fact "always" | no |
| `bcmemmc/bcmemmc.c:2076, 2856` | `(ULONG)pointer & 3` casts | no |
| `bcmemmc`, `bcmv3d` | `HalFlushDcacheRange` on ARM64, `HalSweepDcacheRange` or raw CP15 (`bcmv3d.c:1066-1087, 1114-1132`: `_MoveToCoprocessor`) on 32 bits: one name in both HALs would remove the conditionals | no |
| `bcmemmc.c:3246`, `crashdmp.c:387` | Pi 5 controller and UART addresses compiled in; the UART through a raw pointer | l.679 has the bounce buffer only |
| `bcmeth/gem.c:62` | `__dsb` under `_ARM_ || _ARM64_`, `KeFlushWriteBuffer` otherwise: the one place that already has the other branch | no |
| `bcmsound/bcmsound.h:35`, `bcmvideo/mailbox.c:139,163` | `__dsb(_ARM_BARRIER_SY)` used directly | no |
| `bcmvideo/bcmvideo.c:108` | `#if defined(_ARM64_)` for the frame buffer's mapping kind: the same property as efifb's | l.436 names efifb only |
| `bcmsound/output.c:386`, `hdmi.c:674` | `_ARM64_` standing for "the HAL gives physical addresses" | no |
| `bcmwlan/chip.c:343-366`, `sdio.c:340-345` | raw `ULONG` words where the rest of the driver uses its byte-order helpers | no |
| `pixphgfs/pixphgfs.c:159-171` | ARM64 machine code in a data array (the hypervisor call) | no (the HAL's `halvmw.c` has the same call) |

### INFs and hive lists

`raspicpu.inf` names the Cortex cores; the generic `ARC\CentralProcessor` line reads "ARM processor".
`a64hal.inf` names the ARM64 HAL's types. `arm64/hivesys.add` is the list a RISC-V port would take
almost whole (PCI, pixpnvme, efifb, the USB stack, the critical device entries), without the Raspberry
Pi block and without pixphgfs and pixpvmt; it is kept apart from the 32-bit list by hand, and a third
copy would make three.

## What was read

**In full, line by line:** `bcmemmc` (`bcmemmc.c`, `crashdmp.c`); `bcmusb` (`bcmusb.c`, `bcmusb.h`,
`usbhost.c`, `usbhost.h`, `xhci.c`, `xhci.h`, `usbbus.c`); `bcmeth` (`bcmeth.c`, `chip.c`, `genet.c`,
`gem.c`, headers); `bcmwlan` (`bcmwlan.c`, `sdio.c`, `chip.c`, headers); `bcmvideo` (`bcmvideo.c` as
applied, `mailbox.c`, `bcmvdeo.h`); `bcmv3d`; `bcmsound` (`init.c`, `output.c`, `hdmi.c`, `synth.c`,
`mixer.c`, `bcmsound.h`, `bcmsoundhw.h`, `piarm64.h`, `bcmsnd32/drvproc.c`); `bcmaudio`; `pixpahci.c`;
`pixpnvme.c`; `pixpe1k.c`; `pixphda.cpp` and `.h`; `pixpuvc.c`; `efifb.c`, `efivdeo.h`; `pixphgfs.c`
and `np/pixphgnp.c`; `pixptherm.c` and `.h`; `pixpcrash.c`; every file of `drivers/inf` except as said
below.

**Skimmed:** the inner emulation of `bcmsound/opl3.c` (about 1300 lines of integer signal arithmetic;
its entry points `Opl3Write`, `Opl3Render` and `Opl3Reset` and their index bounds were read);
`opl3.h`, `bcmsndid.h`; `inf/arm64/wdma_a97.inf` beyond its first 60 lines (the DDK sample's INF for the
QEMU rig's AC97 card). Of `symc810` the port's lines in the `.ntdiff` files were read and the applied
file at those places; NT 4's 9000 lines themselves were not reviewed. The `.rc` and `sources` files
were looked at for what they build, not reviewed.

**Checked outside `drivers/` to settle a finding:** scsiport's `init.c` (adapter kind, shared
interrupt, common buffer), the two HALs' common buffer and flush routines, `kernel/inc/arm.h` and
`arm64.h` for the register macros, XP's `framebuf` (re-mapping at `DrvAssertMode`), the memory manager
(`MmAllocatePagesForMdl` zero-fills; a user cannot free a physical view), the firmware's
`arcfw/arm/config.c` for interrupt vectors and the numbering of the network controllers.

**Could not be judged without running:** whether the NVMe findings 7 and 8 occur on a Pi 5 in practice
(cache state and timing); the stack depth of finding 6 (frame sizes); what an SD card does after a line
reset without a stop command (9); whether the VideoCore takes a mailbox address without the alias on
ARM64 (18); the thermal driver's reads on boards (its own header says none had run on 2026-12-24; the
BCM283x sensor's control register is not initialised here, which Linux does when the firmware left it
off); setupapi's behaviour for `pixprndis.inf` without a source (35); every timing-dependent race
marked PLAUSIBLE. No driver was exercised: all of the above is from reading.
