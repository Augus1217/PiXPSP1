# Resume prompt: Orange Pi RV2

Start a **new session in a new, empty folder** (for example `~/repos/rv2-libernt`), not in PiXPSP1 or its session.
Unpack `rv2-handoff.tar.gz` there, then paste everything below the line.

---

We're getting a native Windows-like desktop running on my Orange Pi RV2 (Ky X1 = SpacemiT K1, RISC-V, 8 GB RAM), using LiberNT. The research is finished; this session starts the work.

**Read first, in this order, from the `rv2-handoff/` folder:**
1. `RV2-HANDOFF.md`: main document. Repos, commits, files to change, sample code, acceptance tests.
2. `libernt-rv2-driver-scope.md`: shorter scope for audio, Wi-Fi and NVMe.
3. `orangepi-rv2-hardware-manifest.md` and `orangepi-rv2.flat.dts`: look things up here; don't read them end to end.
4. `rv2-bsp/`: sample C code. Run `make test` to check it (on Linux, `make riscv RVCC=clang`).

**Where things stand (2026-12-30)**
- Nothing has been compiled for or run on my board. The sample code only passes tests against simulated registers.
- A LiberNT contributor reported a 4 GB RV2 reaching the desktop with USB working. 8 GB is untested.
- Base to build: LiberNT commit `b1aa5316296c8eb3c76a0da113b76b9ac9457a3f`, profile `profile_orangepi_rv2`. If it fails, step back to `3fdab8da217c9109a968e455d2847f460c76b54a`.
- No drivers have been written into LiberNT yet.

**Ground rules**
- Keep this separate from PiXPSP1. Don't open that repo or any Windows source tree, and don't copy from them. LiberNT rejects work from people who have used or seen Windows source.
- I've worked on PiXPSP1, so don't open pull requests or offer code to LiberNT. I need to ask its maintainers first.
- Don't copy Linux code (GPL-2.0) into LiberNT. Use it for register facts and write new code.
- Items marked ⚠ in the documents are unconfirmed. Check them on the board instead of assuming.
- On this board never drive GPIO 79 low (shared with USB power), never run the Banana Pi Wi-Fi fixup (it switches PCIe power), and never reset the PHY at `0xC0B10000` (USB 3 uses it).
- Ask me before writing to any disk or SD card, and before changing the board's SPI flash.

**Order of work**
1. Collect logs from vendor Linux on the board (handoff section 5).
2. Build the base image and boot it from a spare microSD card, with serial output.
3. Pass the 8 GB memory test (section 4). Don't start drivers before this.
4. Check Ethernet, eMMC and GPU.
5. Audio, then Wi-Fi, Bluetooth, and NVMe.

**Start by** reading `RV2-HANDOFF.md`, then ask me what hardware I have ready (3.3 V serial adapter, spare microSD card, NVMe drive) and which machine will do the build. It needs Linux or macOS with LiberNT's toolchain. Then give me the exact commands for step 1.
