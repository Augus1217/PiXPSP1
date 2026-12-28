# PiXPSP1: Windows XP SP1 on the Raspberry Pi

Windows XP SP1 ported to ARM and built from source. XP's own Setup installs it from an SD card, and you
end up at the Welcome screen and the XP desktop.

There are two ports:

| Port | Runs on |
|---|---|
| **ARM64** | Raspberry Pi 4, 400 and 5; QEMU/UTM virtual machines; VMware Fusion on Apple Silicon |
| **32-bit ARM** | Raspberry Pi 2, 3, Zero 2 W, 4 and 400 |

It is the sibling of [PINT](https://github.com/tenox7/PINT) (NT 3.5 and NT 4.0 on the Pi), whose ARC
firmware, HAL and board drivers it began from.

## What works

- Ethernet, and Wi-Fi set up in `config.txt`
- Sound, USB keyboards, mice, hubs and storage, the SD card at full speed
- Remote Desktop, file sharing, Internet Explorer 6
- OpenGL (Mesa) and Direct3D 8
- x86 programs: Office 2003 installs and runs
- Raspberry Pi 5: NVMe drives (install onto one, start from one, copy the card to one), fan control
- Bundled tools in the **PiXP Apps** menu: PiXP Disk Management, PiXP Hardware Sensors, PiBGInfo, WinCDEmu

Product activation is not part of the port. Windows Update is not included.

## Installing

You need an SD card of 8 GB or more, a Raspberry Pi from the table above with a keyboard, mouse and
HDMI monitor, and your own Windows XP Professional product key.

### 1. Write the card

Take the installer image for your board (the file ending `-nokey.img`: `pixp64-...` for ARM64,
`xp-setup-sd...` for 32-bit) and write it to the SD card with Raspberry Pi Imager ("Use custom"),
balenaEtcher, or `dd`.

### 2. Optional: settings before the first start

The card's first partition opens on any computer. Two files there are worth a look:

- **`config.txt`**: screen size, Wi-Fi name and password, sound output. Each setting has a comment.
- **`PRODUCT-KEY.TXT`**: how to put your key into the answer file so Setup does not ask for it.
  If you skip this, Setup asks for the key on its "Your Product Key" page.

### 3. Start the Pi from the card

A blue menu appears and starts **Windows XP Setup** by itself after 10 seconds.

1. **Text part.** Press Enter at the welcome page and F8 to accept the licence. Setup then lists the
   disks. Pick the unpartitioned space on the card, press Enter, and choose **NTFS (Quick)**. Setup
   copies its files and restarts.
2. **Graphical part.** Answer the wizard: region, your name, product key, computer name, administrator
   password, time zone, user accounts.
3. The Pi restarts into the Welcome screen.

Leave the card in: Windows runs from it.

### Raspberry Pi 5 with an NVMe drive

- **Windows on the drive, card stays in:** in the text part, pick the NVMe drive instead of the card.
- **No card at all:** on the blue menu choose **Copy this card to the NVMe drive** (everything on the
  drive is lost), switch off, remove the card and start again. Setup then runs from the drive.
  If the Pi does not start from the drive, its boot loader needs `BOOT_ORDER=0xf416`, and
  `PCIE_PROBE=1` for an adapter board that is not a HAT+ (`sudo rpi-eeprom-config --edit` in
  Raspberry Pi OS).

### Virtual machines

Grow a copy of the ARM64 image to 16 GB or more (`truncate -s 16G`), convert it to your hypervisor's
disk format (`qemu-img convert -O vmdk` for VMware Fusion, `-O qcow2` for QEMU/UTM), attach it as an
NVMe disk on a UEFI ARM64 machine, and start. Setup runs as on a Pi.

### The 32-bit card in QEMU

QEMU's Pi machines do not run the Pi's own start-up from the card, so the firmware is given to QEMU
directly. The card has it for this purpose as `arcfw.elf`. Copy that file off the card's first partition,
grow a copy of the image to a power of two (`truncate -s 4G`), and run a QEMU built with the patches in
[`build/qemu`](build/qemu):

```
qemu-system-aarch64 -M raspi3b -cpu cortex-a53,aarch64=off -m 1G \
    -kernel arcfw.elf -drive if=sd,format=raw,file=card.img \
    -device usb-kbd -device usb-tablet -serial stdio
```

## Good to know

- **Screen size.** `framebuffer_width` and `framebuffer_height` in `config.txt` set the size for the
  menu and Setup. After that, change it in Display Properties.
- **Drive letters.** C: is the card's small first partition with the setup files; Windows installs
  to D:. On the 32-bit card, `grow_volume=1` in `config.txt` grows C: to the whole card so Windows can
  be installed on C: itself.
- **Either HDMI port** of a Pi 4 or 400 works. Plug the monitor in before power.
- **Troubleshooting.** `fw_log=1` in `config.txt` writes the firmware's start-up messages to `FWLOG.TXT`
  on the card. Other switches (`sd_mode`, `usb_trace`, `debug_wifi`) are described in the file.

## Known issues

- **Raspberry Pi 5 screen size.** The Pi 5 runs at the one size its boot firmware picks for the monitor,
  usually 1920x1080. The `config.txt` size has no effect there and Display Properties offers no other.
- **Not tested:** USB network adapters and phone USB tethering (Remote NDIS).
- [`MISSING-COMPONENTS.md`](MISSING-COMPONENTS.md) lists what XP has that a card does not.

## Building it yourself

**This repository holds no Windows source and no Windows binaries.** It holds the port's own code and
edit scripts (`.ntdiff`) that are applied to source trees you supply.

You need Linux with Docker, about 100 GB of disk, and:

- the source trees named in [`build/local.conf.example`](build/local.conf.example) (XP SP1, Server 2003,
  Windows 2000, NT 4.0), the XP SP1 CD as an ISO, and checkouts of Wine, Mesa, MZ-IME and ReactOS;
- a product key in a file of your own (never in the repository).

```
cp build/local.conf.example build/local.conf      # then set the paths
tools/srccheck.sh                                 # the trees match what the patches expect
build/pixp.sh --platform arm64 all                # or: --platform arm
build/make-card.sh --platform arm64 --out card.img --strip-key
```

`--strip-key` gives a card without your product key, the kind described under Installing.
[`build/README.md`](build/README.md) has every stage and the steps a first build needs by hand.

## More to read

| Read | For |
|---|---|
| [`GAPS.md`](GAPS.md) | the running log of what was found, done and left; newest at the end |
| [`ARM64.md`](ARM64.md), [`ARM32.md`](ARM32.md) | the design of the 64-bit port; x86 programs on the 32-bit port |
| [`GPL-COMPONENTS.txt`](GPL-COMPONENTS.txt) | what on a card is GPL or LGPL, and where its source is |
| [`sdk/README.md`](sdk/README.md) | building your own programs and drivers for the port |
| [`docs/`](docs) | plans and notes on parts; [`docs/GENKEY.md`](docs/GENKEY.md) for `tools/genkey.pl` |

## Where the code comes from

| From | What |
|---|---|
| Windows XP SP1, Server 2003, Windows 2000, NT 4.0 source trees (yours) | the system itself |
| The XP SP1 CD (yours) | data: INFs, fonts, help, sounds; the x86 system files for x86 programs |
| [PINT](https://github.com/tenox7/PINT) | the ARC firmware, the HAL it grew from, the Pi's drivers |
| [Wine](https://www.winehq.org) (LGPL) | modules with no Microsoft source: script engines, `oleaut32`, `msxml3` and others |
| [Mesa](https://www.mesa3d.org), [FFmpeg](https://ffmpeg.org) (LGPL build), Box86/Box64 | OpenGL, media decoders, the x86 processor |
| [ReactOS](https://reactos.org) (GPL) | `diskpart.exe`, built unchanged as a separate program |
| [MZ-IME](https://github.com/katahiromz/mzimeja) (GPL) | the Japanese input method |

## Licence

The port's own code is under the MIT licence ([`LICENSE`](LICENSE)). Parts taken from other projects
keep theirs ([`GPL-COMPONENTS.txt`](GPL-COMPONENTS.txt), `licenses/`, `third_party/`). Windows is
Microsoft's: nothing here gives a right to it, and a card built with this repository contains Windows
built from Microsoft's source and files of Microsoft's CD.
