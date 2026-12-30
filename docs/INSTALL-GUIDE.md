# Installing PiXPSP1, screen by screen

A walk through the whole of Windows XP Setup, from the first start to the desktop. First prepare the card or the
virtual disk as the [README](../README.md) describes: [Raspberry Pi](../README.md#installing-on-a-raspberry-pi) or
[virtual machine](../README.md#virtual-machines).

You need your Windows XP Professional product key, and you must be at the keyboard twice: for the first few minutes,
and again for the wizard. Setup restarts the computer by itself in between.

This was written from a complete installation of the ARM64 image in QEMU, on a 32 GB disk; the screens are from QEMU. On
that machine it took 28 minutes. A Raspberry Pi shows the same screens, with its own disk names and sizes.

## 1. The start

**On a Raspberry Pi** a blue menu starts **Windows XP Setup** after 10 seconds. To copy the card to an NVMe drive
instead (Pi 5), press a key to stop the countdown and pick that line.

**In a virtual machine** there is no menu: Setup starts at once.

The screen turns blue and Setup loads its files. The line "Press F6 if you need to install a third party SCSI or RAID
driver" passes by itself; there is nothing to press.

## 2. The text part

Everything here is done with the keyboard.

| Screen | What to do |
|---|---|
| **Welcome to Setup** | Press **Enter**. (R starts the Recovery Console, F3 quits.) |
| **Windows XP Licensing Agreement** | Read it, then press **F8** to agree. |
| **Partition list** | See below. |
| **Format** | See below. |

![Welcome to Setup](images/install/1-welcome.png)

### Choosing where Windows goes

Setup lists each disk and what is on it. This is a 64 GB disk, with the right line selected:

![The partition list with the unpartitioned space selected](images/install/2-unpartitioned-selected.png)

1. When the list appears, the first partition (`PIXP64`) is highlighted. **Do not install on it and do not delete it**:
   Setup is running from it.
2. Press **Down** to highlight **Unpartitioned space**.
3. Press **Enter**. Setup makes one partition of all the space and goes on to the format page.

On a Pi 5 with an NVMe drive there are two disks in the list. Pick the unpartitioned space of the one you want Windows on.

If Setup says that the partition does not have enough free space, the first partition was still highlighted: press
**Esc**, then **Down**. Do not press C there, which would reformat the card.

If there is no large unpartitioned space, the disk was not made larger. Press F3 to quit, and see
[Make the disk](../README.md#1-make-the-disk).

#### If you want a smaller partition

Press **C** instead of Enter on the unpartitioned space, type a size in MB, and press Enter:

![The size of the new partition](images/install/3-create-size.png)

Setup returns to the list, and **the highlight is back on the first partition**:

![The list after creating a partition](images/install/4-after-create.png)

Press **Down** to select your new partition, `D: Partition2 [New (Raw)]`, before you press Enter. Pressing Enter at once
would choose the setup partition. If the next page says "Setup will install Windows XP on partition C:", press **Esc** to
go back. The 8 MB that stay unpartitioned are normal.

#### The new partition is inside an extended partition

The disk already has a primary partition (the setup files), so Setup puts yours in an **extended partition**, as a
logical drive. Any further partitions you make in the rest of that space go inside the same extended partition. Windows
runs from it normally, but you will notice it in other tools: Linux numbers logical drives from 5 (`/dev/sda5`, or
`/dev/mmcblk0p5` on a card), and deleting the extended partition deletes every drive in it.

A disk with no partitions, such as a new NVMe drive beside the card, gets an ordinary primary partition instead.

### Formatting

Choose **NTFS (Quick)**, the first line. Setup highlights the full NTFS format, so press **Up** until the first line is
highlighted, as in this picture, and then press **Enter**:

![The format page with NTFS (Quick) selected](images/install/5-format-32gb.png)

The full format goes over the whole partition and is much slower.

**FAT is not always offered.** Setup formats FAT32 only up to 32 GB, so a larger partition has only the two NTFS choices.
Quick is again the first line:

![The format page for a larger partition, with NTFS (Quick) selected](images/install/6-format-64gb.png)

### Copying files

Setup formats the partition as **D:**, checks it, and copies its files. Then it says "This portion of Setup has completed
successfully" and restarts after 15 seconds. Press nothing during the restart.

## 3. The graphical part

After the restart the Windows XP logo appears, then a blue screen with the steps on the left and the estimated time
left. Setup installs devices first; the screen may flicker. Then the wizard asks its questions. **Next** goes on; the
keyboard works as well as the mouse.

| Page | What to do |
|---|---|
| **Regional and Language Options** | The default is English (United States) with a US keyboard. **Customize** changes the formats and location, **Details** the keyboard layout. |
| **Personalize Your Software** | Type your name. The organization may stay empty. |
| **Your Product Key** | Type the 25 characters of your key. This page is left out when the key is in the answer file (see `PRODUCT-KEY.TXT` on the card). |
| **Computer Name and Administrator Password** | Keep the suggested name or type a shorter one. Choose an Administrator password and type it twice. |
| **Date and Time Settings** | Check the date and time, and choose your time zone: the default is Pacific Time. In QEMU the clock starts in UTC, so the time shown is off; with a network it was right after the first start. |
| **Networking Settings** | Keep **Typical settings**. Setup spends about two minutes on the network before this page. |
| **Workgroup or Computer Domain** | Keep "No" and the name `WORKGROUP`, unless you are joining a domain. |

That was the last question. Setup completes the installation, registers components, saves its settings and restarts by
itself. This was the longest part, about 15 minutes. The time Setup shows is an estimate and jumps.

### The firewall

Windows XP's own firewall (Internet Connection Firewall) is installed and **off**. To have it on from the first start,
open `winnt.sif` on the card in a text editor before you start setup (it is in the folder `arm64` or `arm`) and take the
semicolon away in front of its last two lines:

```
[Homenet]
InternetConnectionFirewall = *
```

It is then on for every network connection. Afterwards you can change it for each connection: **Control Panel > Network
Connections**, the properties of the connection, **Advanced**. It keeps out what others send without being asked, Remote
Desktop and shared folders included.

## 4. The first start

Windows starts, shows "Preparing network connections" and "Applying computer settings", and opens the desktop. There is
no page for making user accounts. If you left the Administrator password empty, as in this installation, Windows logs on
as **Administrator** by itself; otherwise expect it to ask for the password.

What to do first:

1. Make an account for yourself in **Control Panel > User Accounts**.
2. Set the screen size in **Display Properties > Settings**.
3. On a Pi, leave the SD card in, unless you moved to an NVMe drive with "Copy this card to the NVMe drive".

## 5. The programs that come with it

Setup adds four folders to **Start > All Programs**. The programs run from the card
(drive C: here); there is nothing more to install, except WinCDEmu's driver.

![All Programs, with the PiXP Apps folder open](images/apps/1-menu.png)

The pictures are from an installed ARM64 image in QEMU, where each entry was opened once from its shortcut. That shows
that the programs start; it is not a test of everything they do.

### PiXP Apps

| Program | What it is for |
|---|---|
| **PiXP Disk Management** | Shows the disks and their partitions; makes, deletes and formats partitions; saves a disk to an image file (**Backup**) and writes one back (**Restore**). |
| **PiXP Hardware Sensors** | Temperatures and the fan of a Raspberry Pi. A virtual machine has none, and the program says so. |
| **PiBGInfo** | Writes the computer's name, address, memory and disks on the desktop. **PiBGInfo Settings** opens its settings file in Notepad. |
| **WinCDEmu** | Opens CD images (`.iso`) as a drive. Run **Install WinCDEmu** once first; it adds the driver and closes by itself. |

![PiXP Disk Management](images/apps/2-disk-management.png)

This is the disk of an installation: the setup files on C:, and Windows on D: inside the extended partition.

![PiBGInfo on the desktop, Hardware Sensors in a virtual machine, WinCDEmu settings, PiBGInfo settings](images/apps/3-pixp-apps.png)

### PiNT Apps

| For | Programs |
|---|---|
| Files and text | 7-Zip 9.20, 16Edit Hex Editor, Notepad++, GreenPad, PicView (pictures) |
| Network | FileZilla, PuTTY with PuTTYtel, PuTTYgen, Pageant and PSFTP, Archaic Web Browser |
| Other computers' screens | NTRDPC and VintRDP (Remote Desktop), TenoxVNC Viewer and VNC Viewer (VNC) |
| Music | CoolPlayer |
| System | NTFetch, NTLDD (which DLLs a program needs), UBench (benchmark) |
| Emulator | Neko Project II (PC-98) |

![Notepad++, 7-Zip, FileZilla, PuTTY, NTRDPC, CoolPlayer](images/apps/4-pint-apps.png)

- **CoolPlayer** needs a sound device. Without one it says "No audio devices in this system" and closes; in QEMU, add
  one with `-audiodev` and `-device intel-hda -device hda-duplex`.
- **Archaic** needs a WRP server on your network, which draws the pages for it. For ordinary browsing use Internet
  Explorer.
- **Pageant** opens no window: it is the icon beside the clock.

### PiXP Games and PiNT Games

- **PiXP Games**: Chocolate Doom, with the free Freedoom levels, and Quake.
- **PiNT Games**: OpenTTD, PiNTball, Prince of Persia, Sabre (flight simulator), ScummVM and WinTown.
- **PiNT Games > NT Games**: 2048, Breakout, Bubbles, Lander, Missile, NTrigue, RISCoban, RISCque, Snake, Sokoban, Tankz.

![Chocolate Doom, Quake, PiNTball, WinTown, OpenTTD, Prince of Persia, Sabre, ScummVM](images/apps/5-games.png)

- **OpenTTD does not start from its shortcut in QEMU**: it closes again without a message, because of its music. It
  runs without music: **Start > Run**, `cmd`, then

  ```
  cd /d C:\NT4APPS\GAMES\OPENTTD
  ttd.exe -m null
  ```

- **ScummVM** comes without games; add your own with **Add Game**.
