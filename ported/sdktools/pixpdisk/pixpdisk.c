/*++

Module Name:

    pixpdisk.c

Abstract:

    Disks: the disk management program of the port.

    XP's Disk Management is a snap-in of the Logical Disk Manager, of which no
    source tree has the source; diskmgmt.msc opens nothing on the port. This
    program does its everyday part with the interfaces XP's own tools use (the
    drive layout requests of the disk driver, the mount manager through
    kernel32, fmifs.dll to format), and adds what the owner's Rusty Backup is
    for, which is why it is laid out as that program is, in three tabs:

    Disks       every disk with a map of its partitions and free space
                (clicked, or walked with the arrow keys), the extended
                partition a box around its logical drives; under the map
                the same as a list, a line for each thing on each disk. A
                partition can be made in free space, deleted, formatted, given
                or denied a drive letter, and marked active; a disk without a
                partition table can be given one.
    Backup      a whole disk, or one partition, read into an image file.
    Restore     an image file written onto a disk or a partition.

    What it does not do: dynamic disks, GPT (shown, not changed), logical
    drives in an extended partition (shown; new partitions are primary),
    resizing. The volume Windows runs from and the one the machine starts
    from can be read into an image and are otherwise left alone.

    Everything that changes a disk is asked about first, and written with its
    result to %SystemRoot%\pixpdisk.log.

    Transfers to and from a disk use memory of VirtualAlloc: on the ARM ports
    a device wants its buffers aligned to the line of the data cache
    (ARCH-CASES.md), which heap memory is not.

    pixpdisk /shortcut      makes its entries in the Start menu of all users
                            ("PiXP Disk Management" in PiXP Apps of All
                            Programs and in Administrative Tools)
                            and ends: setup has it run at the first logon of
                            an administrator

    The port's own.

--*/

#define COBJMACROS
#include <windows.h>
#include <winioctl.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include "pixpdisk.h"

#define MAXIMUM_DISKS           16
#define MAXIMUM_REGIONS         48
#define MEGABYTE                (1024 * 1024)
#define TRANSFER_BYTES          (1024 * 1024)

#define WM_JOB_PROGRESS         (WM_APP + 1)
#define WM_JOB_DONE             (WM_APP + 2)

#define REGION_FREE             0
#define REGION_PRIMARY          1
#define REGION_LOGICAL          2
#define REGION_EXTENDED_FREE    3       // free space inside the extended partition

#define IsFree(Kind)            ((Kind) == REGION_FREE || (Kind) == REGION_EXTENDED_FREE)
#define IsInner(Kind)           ((Kind) == REGION_LOGICAL || (Kind) == REGION_EXTENDED_FREE)

typedef struct _REGION {
    LONGLONG Offset;
    LONGLONG Length;
    int Kind;
    int LayoutIndex;                    // of a partition: its entry of the drive layout
    ULONG Number;
    UCHAR Type;
    BOOLEAN Active;
    BOOLEAN System;                     // Windows runs from it, or the machine starts from it
    BOOLEAN HaveSpace;
    WCHAR Volume[64];                   // \\?\Volume{...}\ or empty
    WCHAR Letter;                       // 0 without one
    WCHAR FileSystem[16];
    WCHAR Label[40];
    ULONGLONG Total;
    ULONGLONG Free;
    RECT Rectangle;                     // in the map
} REGION, *PREGION;

typedef struct _DISK {
    ULONG Number;
    LONGLONG Size;
    ULONG BytesPerSector;
    int Style;                          // PARTITION_STYLE_MBR, _GPT, _RAW
    BOOLEAN HasSystem;
    WCHAR Model[64];
    WCHAR Bus[12];
    PDRIVE_LAYOUT_INFORMATION_EX Layout;
    ULONG LayoutBytes;
    PDRIVE_LAYOUT_INFORMATION_EX Shown;     // the layout as the scan read it, which the window shows (StillAsShown)
    REGION Regions[MAXIMUM_REGIONS];
    int RegionCount;
    LONGLONG ExtendedOffset;            // the extended partition, the box its logical drives lie in
    LONGLONG ExtendedLength;            // (0: the disk has none)
    RECT ExtendedRectangle;             // in the map
} DISK, *PDISK;

//
// What a transfer or a format does in its own thread.
//

#define JOB_BACKUP              1
#define JOB_RESTORE             2
#define JOB_FORMAT              3

typedef struct _JOB {
    int Kind;
    ULONG DiskNumber;
    LONGLONG Offset;                    // on the disk
    LONGLONG Length;                    // bytes to transfer
    ULONG BytesPerSector;
    WCHAR File[MAX_PATH];
    WCHAR Volumes[8][64];               // volumes to lock and dismount before a restore
    int VolumeCount;
    WCHAR FormatVolume[64];
    WCHAR FormatFileSystem[16];
    WCHAR FormatLabel[40];
    BOOLEAN FormatQuick;
    volatile LONG Cancel;
    BOOLEAN FormatResult;
    WCHAR Result[400];
} JOB;

//
// The property query of a storage device, which XP's winioctl.h leaves to
// ntddstor.h.
//

#define PIXP_IOCTL_STORAGE_QUERY_PROPERTY CTL_CODE(IOCTL_STORAGE_BASE, 0x0500, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _PIXP_STORAGE_PROPERTY_QUERY {
    ULONG PropertyId;
    ULONG QueryType;
    UCHAR AdditionalParameters[4];
} PIXP_STORAGE_PROPERTY_QUERY;

typedef struct _PIXP_STORAGE_DEVICE_DESCRIPTOR {
    ULONG Version;
    ULONG Size;
    UCHAR DeviceType;
    UCHAR DeviceTypeModifier;
    BOOLEAN RemovableMedia;
    BOOLEAN CommandQueueing;
    ULONG VendorIdOffset;
    ULONG ProductIdOffset;
    ULONG ProductRevisionOffset;
    ULONG SerialNumberOffset;
    ULONG BusType;
    ULONG RawPropertiesLength;
    UCHAR RawDeviceProperties[1];
} PIXP_STORAGE_DEVICE_DESCRIPTOR;

//
// fmifs.dll: FormatEx and what it tells its caller.
//

typedef BOOLEAN (__stdcall *FMIFS_CALLBACK)(ULONG PacketType, ULONG PacketLength, PVOID PacketData);
typedef VOID (__stdcall *FMIFS_FORMATEX)(PWSTR DriveName, ULONG MediaType, PWSTR FileSystemName, PWSTR Label,
                                         BOOLEAN Quick, ULONG ClusterSize, FMIFS_CALLBACK Callback);
#define FMIFS_PERCENT           0
#define FMIFS_FINISHED          11
#define FMIFS_MEDIA_FIXED       12

static HINSTANCE Instance;
static HWND Main, Tab, Map, List, Details, Progress, Status, CancelButton;
static BOOLEAN ListSync;                                // the list is being filled or its selection set from the map

static VOID
LayoutWindow (
    VOID
    );
static HFONT Font, BoldFont;
static DISK Disks[MAXIMUM_DISKS];
static int DiskCount;
static int SelectedDisk = -1, SelectedRegion = -1;      // region -1: the disk itself
static JOB Job;
static HANDLE JobThread;
static const WCHAR *Title = L"PiXP Disk Management";

static const int DiskPage[] = { IDC_MAP, IDC_LIST, IDC_DETAILS, IDC_NEW, IDC_DELETE, IDC_FORMAT, IDC_LETTER, IDC_ACTIVE, IDC_INITIALIZE, IDC_REFRESH, 0 };
static const int BackupPage[] = { IDC_B_TEXT1, IDC_B_SOURCE, IDC_B_TEXT2, IDC_B_FILE, IDC_B_BROWSE, IDC_B_USED, IDC_B_START, 0 };
static const int RestorePage[] = { IDC_R_TEXT1, IDC_R_FILE, IDC_R_BROWSE, IDC_R_TEXT2, IDC_R_TARGET, IDC_R_START, 0 };

static VOID
Log (
    const WCHAR *Format,
    ...
    )

/*++

Routine Description:

    A line of %SystemRoot%\pixpdisk.log, with the time.

--*/

{
    WCHAR Path[MAX_PATH];
    WCHAR Line[700];
    CHAR Narrow[1400];
    SYSTEMTIME Time;
    HANDLE File;
    DWORD Written;
    int Length;
    va_list Arguments;

    GetLocalTime(&Time);
    Length = wsprintfW(Line, L"%04u-%02u-%02u %02u:%02u:%02u ", Time.wYear, Time.wMonth, Time.wDay, Time.wHour, Time.wMinute, Time.wSecond);
    va_start(Arguments, Format);
    _vsnwprintf(Line + Length, 600, Format, Arguments);
    va_end(Arguments);
    Line[Length + 600] = 0;
    lstrcatW(Line, L"\r\n");
    GetWindowsDirectoryW(Path, MAX_PATH - 16);
    lstrcatW(Path, L"\\pixpdisk.log");
    File = CreateFileW(Path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (File != INVALID_HANDLE_VALUE) {
        SetFilePointer(File, 0, NULL, FILE_END);
        Length = WideCharToMultiByte(CP_ACP, 0, Line, -1, Narrow, sizeof(Narrow), NULL, NULL);
        if (Length > 1) {
            WriteFile(File, Narrow, Length - 1, &Written, NULL);
        }

        CloseHandle(File);
    }
}

static VOID
SizeText (
    LONGLONG Bytes,
    WCHAR *Text
    )
{
    if (Bytes >= 10240i64 * MEGABYTE) {
        swprintf(Text, L"%.1f GB", (double)Bytes / (1024.0 * MEGABYTE));
    } else {
        swprintf(Text, L"%u MB", (ULONG)(Bytes / MEGABYTE));
    }
}

static VOID
ErrorText (
    DWORD Error,
    WCHAR *Text,
    ULONG Characters
    )
{
    ULONG Length;

    Length = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, Error, 0, Text, Characters, NULL);
    while (Length != 0 && (Text[Length - 1] == L'\r' || Text[Length - 1] == L'\n' || Text[Length - 1] == L' ')) {
        Text[--Length] = 0;
    }

    if (Length == 0) {
        wsprintfW(Text, L"error %lu", Error);
    }
}

static HANDLE
OpenDisk (
    ULONG Number,
    BOOLEAN Write
    )
{
    WCHAR Name[40];

    wsprintfW(Name, L"\\\\.\\PhysicalDrive%lu", Number);
    return CreateFileW(Name, Write ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_EXISTING, 0, NULL);
}

static HANDLE
OpenVolume (
    const WCHAR *Volume,
    BOOLEAN Write
    )

/*++

Routine Description:

    A volume as a device: its name without the backslash at its end.

--*/

{
    WCHAR Name[64];
    int Length;

    lstrcpynW(Name, Volume, 64);
    Length = lstrlenW(Name);
    if (Length != 0 && Name[Length - 1] == L'\\') {
        Name[Length - 1] = 0;
    }

    return CreateFileW(Name, Write ? (GENERIC_READ | GENERIC_WRITE) : 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_EXISTING, 0, NULL);
}

static VOID
SystemVolumes (
    WCHAR *WindowsLetter,
    WCHAR *SystemDevice
    )

/*++

Routine Description:

    The letter of the volume Windows runs from, and the device the machine
    starts from as setup recorded it (\Device\HarddiskVolumeN).

--*/

{
    WCHAR Path[MAX_PATH];
    HKEY Key;
    DWORD Size = 128 * sizeof(WCHAR);

    *WindowsLetter = 0;
    SystemDevice[0] = 0;
    if (GetWindowsDirectoryW(Path, MAX_PATH) != 0 && Path[1] == L':') {
        *WindowsLetter = (WCHAR)towupper(Path[0]);
    }

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\Setup", 0, KEY_READ, &Key) == ERROR_SUCCESS) {
        if (RegQueryValueExW(Key, L"SystemPartition", NULL, NULL, (BYTE *)SystemDevice, &Size) != ERROR_SUCCESS) {
            SystemDevice[0] = 0;
        }

        SystemDevice[127] = 0;
        RegCloseKey(Key);
    }
}

static int __cdecl
CompareRegions (
    const void *First,
    const void *Second
    )
{
    LONGLONG a = ((const REGION *)First)->Offset;
    LONGLONG b = ((const REGION *)Second)->Offset;

    return (a < b) ? -1 : (a > b) ? 1 : 0;
}

static VOID
BuildRegions (
    PDISK Disk
    )

/*++

Routine Description:

    The partitions of a disk from its drive layout, in the order they lie on
    it, and the free space between and after them that a primary partition
    could be made in.

--*/

{
    PDRIVE_LAYOUT_INFORMATION_EX Layout = Disk->Layout;
    LONGLONG Occupied[MAXIMUM_REGIONS][2];
    int OccupiedCount = 0;
    int Partitions;
    int Index, Other;
    LONGLONG Position, End, Next;
    PREGION Region;

    Disk->RegionCount = 0;
    Disk->ExtendedOffset = 0;
    Disk->ExtendedLength = 0;
    if (Layout == NULL) {
        return;
    }

    for (Index = 0; Index < (int)Layout->PartitionCount && Disk->RegionCount < MAXIMUM_REGIONS - 8; Index += 1) {
        PPARTITION_INFORMATION_EX Entry = &Layout->PartitionEntry[Index];

        if (Entry->PartitionLength.QuadPart == 0) {
            continue;
        }

        if (Layout->PartitionStyle == PARTITION_STYLE_MBR) {
            if (Entry->Mbr.PartitionType == PARTITION_ENTRY_UNUSED) {
                continue;
            }

            if (Index < 4 && OccupiedCount < MAXIMUM_REGIONS) {
                Occupied[OccupiedCount][0] = Entry->StartingOffset.QuadPart;
                Occupied[OccupiedCount][1] = Entry->StartingOffset.QuadPart + Entry->PartitionLength.QuadPart;
                OccupiedCount += 1;
            }

            if (IsContainerPartition(Entry->Mbr.PartitionType)) {
                if (Index < 4 && Disk->ExtendedLength == 0) {
                    Disk->ExtendedOffset = Entry->StartingOffset.QuadPart;
                    Disk->ExtendedLength = Entry->PartitionLength.QuadPart;
                }

                continue;
            }
        } else if (OccupiedCount < MAXIMUM_REGIONS) {
            Occupied[OccupiedCount][0] = Entry->StartingOffset.QuadPart;
            Occupied[OccupiedCount][1] = Entry->StartingOffset.QuadPart + Entry->PartitionLength.QuadPart;
            OccupiedCount += 1;
        }

        Region = &Disk->Regions[Disk->RegionCount++];
        ZeroMemory(Region, sizeof(REGION));
        Region->Offset = Entry->StartingOffset.QuadPart;
        Region->Length = Entry->PartitionLength.QuadPart;
        Region->LayoutIndex = Index;
        Region->Number = Entry->PartitionNumber;
        Region->Kind = (Layout->PartitionStyle == PARTITION_STYLE_MBR && Index >= 4) ? REGION_LOGICAL : REGION_PRIMARY;
        if (Layout->PartitionStyle == PARTITION_STYLE_MBR) {
            Region->Type = Entry->Mbr.PartitionType;
            Region->Active = Entry->Mbr.BootIndicator;
        }
    }

    Partitions = Disk->RegionCount;

    //
    // Free space: from the first megabyte on, whatever no primary partition
    // and no extended partition covers, in whole megabytes, two at the least.
    //

    Position = MEGABYTE;
    End = Disk->Size & ~(LONGLONG)(MEGABYTE - 1);
    while (Position < End && Disk->RegionCount < MAXIMUM_REGIONS) {
        Next = End;
        Other = -1;
        for (Index = 0; Index < OccupiedCount; Index += 1) {
            if (Occupied[Index][1] > Position && Occupied[Index][0] < Next) {
                Next = Occupied[Index][0];
                Other = Index;
            }
        }

        if (Next > Position) {
            LONGLONG Start = (Position + MEGABYTE - 1) & ~(LONGLONG)(MEGABYTE - 1);
            LONGLONG Stop = Next & ~(LONGLONG)(MEGABYTE - 1);

            if (Stop - Start >= 2 * MEGABYTE) {
                Region = &Disk->Regions[Disk->RegionCount++];
                ZeroMemory(Region, sizeof(REGION));
                Region->Offset = Start;
                Region->Length = Stop - Start;
                Region->Kind = REGION_FREE;
                Region->LayoutIndex = -1;
            }
        }

        if (Other < 0) {
            break;
        }

        Position = Occupied[Other][1];
    }

    //
    // And the free space inside the extended partition, between and after
    // its logical drives: shown, so that the map says where the room is; a
    // new partition is not made there.
    //

    if (Disk->ExtendedLength != 0) {
        Position = Disk->ExtendedOffset;
        End = Disk->ExtendedOffset + Disk->ExtendedLength;
        while (Position < End && Disk->RegionCount < MAXIMUM_REGIONS) {
            Next = End;
            Other = -1;
            for (Index = 0; Index < Partitions; Index += 1) {
                if (Disk->Regions[Index].Kind == REGION_LOGICAL &&
                    Disk->Regions[Index].Offset + Disk->Regions[Index].Length > Position && Disk->Regions[Index].Offset < Next) {
                    Next = Disk->Regions[Index].Offset;
                    Other = Index;
                }
            }

            if (Next - Position >= 2 * MEGABYTE) {
                Region = &Disk->Regions[Disk->RegionCount++];
                ZeroMemory(Region, sizeof(REGION));
                Region->Offset = Position;
                Region->Length = Next - Position;
                Region->Kind = REGION_EXTENDED_FREE;
                Region->LayoutIndex = -1;
            }

            if (Other < 0) {
                break;
            }

            Position = Disk->Regions[Other].Offset + Disk->Regions[Other].Length;
        }
    }

    qsort(Disk->Regions, Disk->RegionCount, sizeof(REGION), CompareRegions);
}

static VOID
ScanVolumes (
    VOID
    )

/*++

Routine Description:

    Every volume of the system put to the partition it is: by the disk and
    the offset of its first extent. Its letter, file system, label and space.

--*/

{
    WCHAR Volume[64];
    WCHAR Paths[260];
    WCHAR Device[128];
    WCHAR WindowsLetter;
    WCHAR SystemDevice[128];
    HANDLE Find, Handle;
    UCHAR Buffer[sizeof(VOLUME_DISK_EXTENTS) + 8 * sizeof(DISK_EXTENT)];
    PVOLUME_DISK_EXTENTS Extents = (PVOLUME_DISK_EXTENTS)Buffer;
    DWORD Returned;
    int d, r;
    UINT OldMode;

    SystemVolumes(&WindowsLetter, SystemDevice);
    OldMode = SetErrorMode(SEM_FAILCRITICALERRORS);
    Find = FindFirstVolumeW(Volume, 64);
    if (Find == INVALID_HANDLE_VALUE) {
        SetErrorMode(OldMode);
        return;
    }

    do {
        PREGION Region = NULL;
        PDISK Disk = NULL;

        Handle = OpenVolume(Volume, FALSE);
        if (Handle == INVALID_HANDLE_VALUE) {
            continue;
        }

        if (!DeviceIoControl(Handle, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, NULL, 0, Buffer, sizeof(Buffer), &Returned, NULL) ||
            Extents->NumberOfDiskExtents == 0) {
            CloseHandle(Handle);
            continue;
        }

        CloseHandle(Handle);
        for (d = 0; d < DiskCount && Region == NULL; d += 1) {
            if (Disks[d].Number != Extents->Extents[0].DiskNumber) {
                continue;
            }

            for (r = 0; r < Disks[d].RegionCount; r += 1) {
                if (!IsFree(Disks[d].Regions[r].Kind) &&
                    Disks[d].Regions[r].Offset == Extents->Extents[0].StartingOffset.QuadPart) {
                    Region = &Disks[d].Regions[r];
                    Disk = &Disks[d];
                    break;
                }
            }
        }

        if (Region == NULL) {
            continue;
        }

        lstrcpynW(Region->Volume, Volume, 64);
        Paths[0] = 0;
        if (GetVolumePathNamesForVolumeNameW(Volume, Paths, 260, &Returned) && Paths[0] != 0 && Paths[1] == L':' && Paths[3] == 0) {
            Region->Letter = (WCHAR)towupper(Paths[0]);
        }

        if (!GetVolumeInformationW(Volume, Region->Label, 40, NULL, NULL, NULL, Region->FileSystem, 16)) {
            lstrcpyW(Region->FileSystem, L"RAW");
            Region->Label[0] = 0;
        } else {
            ULARGE_INTEGER Available, Total, Free;

            if (GetDiskFreeSpaceExW(Volume, &Available, &Total, &Free)) {
                Region->HaveSpace = TRUE;
                Region->Total = Total.QuadPart;
                Region->Free = Free.QuadPart;
            }
        }

        if (Region->Letter != 0 && Region->Letter == WindowsLetter) {
            Region->System = TRUE;
        }

        //
        // (the device of the volume, for the one the machine starts from:
        // QueryDosDevice takes the name without its "\\?\" and backslash)
        //

        if (SystemDevice[0] != 0) {
            WCHAR Name[64];
            int Length;

            lstrcpynW(Name, Volume + 4, 60);
            Length = lstrlenW(Name);
            if (Length != 0 && Name[Length - 1] == L'\\') {
                Name[Length - 1] = 0;
            }

            if (QueryDosDeviceW(Name, Device, 128) != 0 && lstrcmpiW(Device, SystemDevice) == 0) {
                Region->System = TRUE;
            }
        }

        if (Region->System) {
            Disk->HasSystem = TRUE;
        }

    } while (FindNextVolumeW(Find, Volume, 64));

    FindVolumeClose(Find);
    SetErrorMode(OldMode);
}

static VOID
ScanDisks (
    VOID
    )

/*++

Routine Description:

    Every disk of the machine: its size, what it is, its drive layout.

--*/

{
    static const WCHAR *BusNames[] = { L"", L"SCSI", L"ATAPI", L"ATA", L"1394", L"SSA", L"Fibre", L"USB", L"RAID" };
    ULONG Number;
    HANDLE Handle;
    DISK_GEOMETRY Geometry;
    GET_LENGTH_INFORMATION LengthInformation;
    PIXP_STORAGE_PROPERTY_QUERY Query;
    UCHAR Property[1024];
    PIXP_STORAGE_DEVICE_DESCRIPTOR *Descriptor = (PIXP_STORAGE_DEVICE_DESCRIPTOR *)Property;
    DWORD Returned;
    PDISK Disk;
    int Index;

    for (Index = 0; Index < DiskCount; Index += 1) {
        if (Disks[Index].Layout != NULL) {
            free(Disks[Index].Layout);
        }

        if (Disks[Index].Shown != NULL) {
            free(Disks[Index].Shown);
        }
    }

    ZeroMemory(Disks, sizeof(Disks));
    DiskCount = 0;
    for (Number = 0; Number < 32 && DiskCount < MAXIMUM_DISKS; Number += 1) {
        Handle = OpenDisk(Number, FALSE);
        if (Handle == INVALID_HANDLE_VALUE) {
            continue;
        }

        if (!DeviceIoControl(Handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &Geometry, sizeof(Geometry), &Returned, NULL) ||
            (Geometry.MediaType != FixedMedia && Geometry.MediaType != RemovableMedia) || Geometry.BytesPerSector == 0) {
            CloseHandle(Handle);
            continue;
        }

        Disk = &Disks[DiskCount++];
        Disk->Number = Number;
        Disk->BytesPerSector = Geometry.BytesPerSector;
        if (DeviceIoControl(Handle, IOCTL_DISK_GET_LENGTH_INFO, NULL, 0, &LengthInformation, sizeof(LengthInformation), &Returned, NULL)) {
            Disk->Size = LengthInformation.Length.QuadPart;
        } else {
            Disk->Size = Geometry.Cylinders.QuadPart * Geometry.TracksPerCylinder * Geometry.SectorsPerTrack * Geometry.BytesPerSector;
        }

        ZeroMemory(&Query, sizeof(Query));
        ZeroMemory(Property, sizeof(Property));
        if (DeviceIoControl(Handle, PIXP_IOCTL_STORAGE_QUERY_PROPERTY, &Query, sizeof(Query), Property, sizeof(Property) - 1, &Returned, NULL)) {
            CHAR Text[100];
            CHAR *Out = Text;
            ULONG Offsets[2];
            int Part;

            Offsets[0] = Descriptor->VendorIdOffset;
            Offsets[1] = Descriptor->ProductIdOffset;
            for (Part = 0; Part < 2; Part += 1) {
                if (Offsets[Part] != 0 && Offsets[Part] < sizeof(Property) - 1) {
                    const CHAR *In = (const CHAR *)Property + Offsets[Part];

                    while (*In == ' ') In += 1;
                    while (*In != 0 && Out < Text + 60) *Out++ = *In++;
                    while (Out > Text && Out[-1] == ' ') Out -= 1;
                    *Out++ = ' ';
                }
            }

            if (Out > Text) Out -= 1;
            *Out = 0;
            MultiByteToWideChar(CP_ACP, 0, Text, -1, Disk->Model, 64);
            if (Descriptor->BusType < sizeof(BusNames) / sizeof(BusNames[0])) {
                lstrcpyW(Disk->Bus, BusNames[Descriptor->BusType]);
            }
        }

        Disk->Style = PARTITION_STYLE_RAW;
        Disk->LayoutBytes = sizeof(DRIVE_LAYOUT_INFORMATION_EX) + 128 * sizeof(PARTITION_INFORMATION_EX);
        Disk->Layout = malloc(Disk->LayoutBytes);
        if (Disk->Layout != NULL) {
            if (DeviceIoControl(Handle, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, NULL, 0, Disk->Layout, Disk->LayoutBytes, &Returned, NULL)) {
                Disk->Style = Disk->Layout->PartitionStyle;
                Disk->Shown = malloc(Disk->LayoutBytes);
                if (Disk->Shown != NULL) {
                    CopyMemory(Disk->Shown, Disk->Layout, Disk->LayoutBytes);
                }
            } else {
                free(Disk->Layout);
                Disk->Layout = NULL;
            }
        }

        CloseHandle(Handle);
        BuildRegions(Disk);
    }

    ScanVolumes();
}

static PDISK
CurrentDisk (
    VOID
    )
{
    return (SelectedDisk >= 0 && SelectedDisk < DiskCount) ? &Disks[SelectedDisk] : NULL;
}

static PREGION
CurrentRegion (
    VOID
    )
{
    PDISK Disk = CurrentDisk();

    return (Disk != NULL && SelectedRegion >= 0 && SelectedRegion < Disk->RegionCount) ? &Disk->Regions[SelectedRegion] : NULL;
}

static VOID
RegionName (
    PDISK Disk,
    PREGION Region,
    WCHAR *Text
    )

/*++

Routine Description:

    "Disk 1, partition 2 (E: DATA, NTFS, 14.9 GB)", or the disk by itself.

--*/

{
    WCHAR Size[32];

    if (Region == NULL) {
        SizeText(Disk->Size, Size);
        wsprintfW(Text, L"Disk %lu (%s%s%s)", Disk->Number, Disk->Model, Disk->Model[0] ? L", " : L"", Size);
        return;
    }

    SizeText(Region->Length, Size);
    if (IsFree(Region->Kind)) {
        wsprintfW(Text, Region->Kind == REGION_FREE ? L"Disk %lu, free space (%s)" : L"Disk %lu, free space in the extended partition (%s)", Disk->Number, Size);
    } else if (Region->Letter != 0) {
        wsprintfW(Text, L"Disk %lu, partition %lu (%c: %s%s%s, %s)", Disk->Number, Region->Number, Region->Letter,
                  Region->Label, Region->Label[0] ? L", " : L"", Region->FileSystem, Size);
    } else {
        wsprintfW(Text, L"Disk %lu, partition %lu (%s%s%s)", Disk->Number, Region->Number,
                  Region->FileSystem, Region->FileSystem[0] ? L", " : L"", Size);
    }
}

//
// The list under the map: every disk and, under each, what is on it in the
// order it lies there, a line each. The data of a line is the disk's index in
// the high word and the region's index plus one in the low (zero, or 0xFFFF
// for the line of the extended partition: the disk itself).
//

static VOID
ListColumn (
    int Index,
    WCHAR *Text,
    int Width,
    BOOLEAN Right
    )
{
    LVCOLUMNW Column;

    ZeroMemory(&Column, sizeof(Column));
    Column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT | LVCF_SUBITEM;
    Column.fmt = Right ? LVCFMT_RIGHT : LVCFMT_LEFT;
    Column.cx = Width;
    Column.pszText = Text;
    Column.iSubItem = Index;
    SendMessageW(List, LVM_INSERTCOLUMNW, Index, (LPARAM)&Column);
}

static int
ListRow (
    LPARAM Data,
    WCHAR *Text
    )
{
    LVITEMW Item;

    ZeroMemory(&Item, sizeof(Item));
    Item.mask = LVIF_TEXT | LVIF_PARAM;
    Item.iItem = 0x7FFFFFFF;
    Item.pszText = Text;
    Item.lParam = Data;
    return (int)SendMessageW(List, LVM_INSERTITEMW, 0, (LPARAM)&Item);
}

static VOID
ListCell (
    int Row,
    int Column,
    WCHAR *Text
    )
{
    LVITEMW Item;

    ZeroMemory(&Item, sizeof(Item));
    Item.iSubItem = Column;
    Item.pszText = Text;
    SendMessageW(List, LVM_SETITEMTEXTW, Row, (LPARAM)&Item);
}

static VOID
FillList (
    VOID
    )
{
    WCHAR Text[160];
    int d, r, Row;
    BOOLEAN Extended;

    ListSync = TRUE;
    SendMessageW(List, WM_SETREDRAW, FALSE, 0);
    SendMessageW(List, LVM_DELETEALLITEMS, 0, 0);
    for (d = 0; d < DiskCount; d += 1) {
        PDISK Disk = &Disks[d];

        wsprintfW(Text, L"Disk %lu", Disk->Number);
        Row = ListRow(MAKELONG(0, d), Text);
        ListCell(Row, 1, Disk->Style == PARTITION_STYLE_MBR ? L"MBR disk" : Disk->Style == PARTITION_STYLE_GPT ? L"GPT disk" : L"No partition table");
        ListCell(Row, 3, Disk->Model);
        ListCell(Row, 4, Disk->Bus);
        SizeText(Disk->Size, Text);
        ListCell(Row, 5, Text);
        ListCell(Row, 8, Disk->HasSystem ? L"Windows runs from it" : L"");
        Extended = FALSE;
        for (r = 0; r < Disk->RegionCount; r += 1) {
            PREGION Region = &Disk->Regions[r];
            BOOLEAN Inner = (BOOLEAN)IsInner(Region->Kind);

            if (Inner && !Extended) {
                Extended = TRUE;
                Row = ListRow(MAKELONG(0xFFFF, d), L"    Extended partition");
                ListCell(Row, 1, L"Extended");
                SizeText(Disk->ExtendedLength, Text);
                ListCell(Row, 5, Text);
                wsprintfW(Text, L"%lu MB", (ULONG)(Disk->ExtendedOffset / MEGABYTE));
                ListCell(Row, 7, Text);
            }

            if (IsFree(Region->Kind)) {
                wsprintfW(Text, L"%sFree space", Inner ? L"        " : L"    ");
            } else {
                wsprintfW(Text, L"%sPartition %lu", Inner ? L"        " : L"    ", Region->Number);
            }

            Row = ListRow(MAKELONG(r + 1, d), Text);
            ListCell(Row, 1, IsFree(Region->Kind) ? L"Free" : Region->Kind == REGION_LOGICAL ? L"Logical drive" :
                             Disk->Style == PARTITION_STYLE_GPT ? L"Partition" : L"Primary");
            if (Region->Letter != 0) {
                wsprintfW(Text, L"%c:", Region->Letter);
                ListCell(Row, 2, Text);
            }

            ListCell(Row, 3, Region->Label);
            ListCell(Row, 4, Region->FileSystem);
            SizeText(Region->Length, Text);
            ListCell(Row, 5, Text);
            if (Region->HaveSpace) {
                SizeText((LONGLONG)Region->Free, Text);
                ListCell(Row, 6, Text);
            }

            wsprintfW(Text, L"%lu MB", (ULONG)(Region->Offset / MEGABYTE));
            ListCell(Row, 7, Text);
            ListCell(Row, 8, Region->System ? L"System" : Region->Active ? L"Active" : L"");
        }
    }

    SendMessageW(List, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(List, NULL, TRUE);
    ListSync = FALSE;
}

static VOID
SyncList (
    VOID
    )

/*++

Routine Description:

    The line of the list that is what the map has selected, selected.

--*/

{
    LVITEMW Item;
    int Row, Count = (int)SendMessageW(List, LVM_GETITEMCOUNT, 0, 0);
    LPARAM Want = (SelectedDisk < 0) ? (LPARAM)-1 : MAKELONG(SelectedRegion + 1, SelectedDisk);

    ListSync = TRUE;
    for (Row = 0; Row < Count; Row += 1) {
        ZeroMemory(&Item, sizeof(Item));
        Item.mask = LVIF_PARAM;
        Item.iItem = Row;
        SendMessageW(List, LVM_GETITEMW, 0, (LPARAM)&Item);
        Item.mask = LVIF_STATE;
        Item.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
        Item.state = (Item.lParam == Want) ? (LVIS_SELECTED | LVIS_FOCUSED) : 0;
        SendMessageW(List, LVM_SETITEMSTATE, Row, (LPARAM)&Item);
        if (Item.lParam == Want) {
            SendMessageW(List, LVM_ENSUREVISIBLE, Row, FALSE);
        }
    }

    ListSync = FALSE;
}

static VOID
ShowDetails (
    VOID
    )
{
    PDISK Disk = CurrentDisk();
    PREGION Region = CurrentRegion();
    WCHAR Text[900];
    WCHAR Size[32], Other[32];
    BOOLEAN Mbr, Partition;

    Text[0] = 0;
    if (Disk != NULL && Region == NULL) {
        SizeText(Disk->Size, Size);
        swprintf(Text, L"Disk %lu: %s%s%s, %s, sectors of %lu bytes.\r\n%s",
                 Disk->Number, Disk->Model, Disk->Bus[0] ? L", " : L"", Disk->Bus, Size, Disk->BytesPerSector,
                 Disk->Style == PARTITION_STYLE_MBR ? L"Partition table: MBR." :
                 Disk->Style == PARTITION_STYLE_GPT ? L"Partition table: GPT. This program shows GPT disks and does not change them." :
                 L"No partition table. \"Initialize Disk\" writes an empty one; \"New Partition\" does so too.");
        if (Disk->HasSystem) {
            lstrcatW(Text, L"\r\nWindows runs from this disk, or the machine starts from it.");
        }
    } else if (Disk != NULL && IsFree(Region->Kind)) {
        SizeText(Region->Length, Size);
        swprintf(Text, Region->Kind == REGION_FREE ?
                 L"Free space on disk %lu: %s, from megabyte %I64d.\r\n\"New Partition\" makes a partition here." :
                 L"Free space inside the extended partition of disk %lu: %s, from megabyte %I64d.\r\nThis program makes primary partitions only: a logical drive is not made here.",
                 Disk->Number, Size, Region->Offset / MEGABYTE);
    } else if (Disk != NULL) {
        SizeText(Region->Length, Size);
        swprintf(Text, L"Partition %lu of disk %lu: %s, from megabyte %I64d, %s%s, type %02X.\r\n",
                 Region->Number, Disk->Number, Size, Region->Offset / MEGABYTE,
                 Region->Kind == REGION_LOGICAL ? L"logical drive in the extended partition" : L"primary", Region->Active ? L", active" : L"", Region->Type);
        if (Region->Volume[0] == 0) {
            lstrcatW(Text, L"Windows has made no volume of it.");
        } else {
            WCHAR *End = Text + lstrlenW(Text);

            if (Region->Letter != 0) {
                swprintf(End, L"Drive %c:, ", Region->Letter);
            } else {
                lstrcpyW(End, L"No drive letter, ");
            }

            End += lstrlenW(End);
            swprintf(End, L"file system %s%s%s%s", Region->FileSystem, Region->Label[0] ? L", label \"" : L"",
                     Region->Label, Region->Label[0] ? L"\"" : L"");
            if (Region->HaveSpace) {
                End += lstrlenW(End);
                SizeText((LONGLONG)Region->Free, Size);
                SizeText((LONGLONG)Region->Total, Other);
                swprintf(End, L", %s free of %s", Size, Other);
            }

            lstrcatW(Text, L".");
        }

        if (Region->System) {
            lstrcatW(Text, L"\r\nWindows runs from this volume, or the machine starts from it: it can be saved to an image and is otherwise left alone.");
        }
    } else {
        lstrcpyW(Text, DiskCount == 0 ?
                 L"No disk could be opened. This program needs an administrator's account." :
                 L"Click a disk, a partition or free space.");
    }

    SetWindowTextW(Details, Text);
    SyncList();
    Mbr = (BOOLEAN)(Disk != NULL && Disk->Style == PARTITION_STYLE_MBR);
    Partition = (BOOLEAN)(Region != NULL && !IsFree(Region->Kind) && Mbr && !Region->System);
    EnableWindow(GetDlgItem(Main, IDC_NEW), Region != NULL && Region->Kind == REGION_FREE && Disk->Style != PARTITION_STYLE_GPT);
    EnableWindow(GetDlgItem(Main, IDC_DELETE), Partition);
    EnableWindow(GetDlgItem(Main, IDC_FORMAT), Region != NULL && !IsFree(Region->Kind) && Region->Volume[0] != 0 && !Region->System);
    EnableWindow(GetDlgItem(Main, IDC_LETTER), Region != NULL && !IsFree(Region->Kind) && Region->Volume[0] != 0 && !Region->System);
    EnableWindow(GetDlgItem(Main, IDC_ACTIVE), Region != NULL && Region->Kind == REGION_PRIMARY && Mbr && !Region->Active);
    EnableWindow(GetDlgItem(Main, IDC_INITIALIZE), Disk != NULL && Disk->Style == PARTITION_STYLE_RAW);
}

static VOID
FillCombos (
    VOID
    )

/*++

Routine Description:

    The sources of a backup and the targets of a restore: each disk and each
    of its partitions; the data of an entry is the disk's index in the high
    word and the region's index plus one in the low (zero: the whole disk).
    A restore is not offered onto a disk or a volume of Windows itself.

--*/

{
    HWND Source = GetDlgItem(Main, IDC_B_SOURCE);
    HWND Target = GetDlgItem(Main, IDC_R_TARGET);
    WCHAR Text[200];
    WCHAR Name[180];
    int d, r, Item;

    SendMessageW(Source, CB_RESETCONTENT, 0, 0);
    SendMessageW(Target, CB_RESETCONTENT, 0, 0);
    for (d = 0; d < DiskCount; d += 1) {
        RegionName(&Disks[d], NULL, Text);
        Item = (int)SendMessageW(Source, CB_ADDSTRING, 0, (LPARAM)Text);
        SendMessageW(Source, CB_SETITEMDATA, Item, MAKELONG(0, d));
        if (!Disks[d].HasSystem) {
            Item = (int)SendMessageW(Target, CB_ADDSTRING, 0, (LPARAM)Text);
            SendMessageW(Target, CB_SETITEMDATA, Item, MAKELONG(0, d));
        }

        for (r = 0; r < Disks[d].RegionCount; r += 1) {
            if (IsFree(Disks[d].Regions[r].Kind)) {
                continue;
            }

            RegionName(&Disks[d], &Disks[d].Regions[r], Name);
            wsprintfW(Text, L"    %s", Name);
            Item = (int)SendMessageW(Source, CB_ADDSTRING, 0, (LPARAM)Text);
            SendMessageW(Source, CB_SETITEMDATA, Item, MAKELONG(r + 1, d));
            if (!Disks[d].Regions[r].System) {
                Item = (int)SendMessageW(Target, CB_ADDSTRING, 0, (LPARAM)Text);
                SendMessageW(Target, CB_SETITEMDATA, Item, MAKELONG(r + 1, d));
            }
        }
    }

    SendMessageW(Source, CB_SETCURSEL, 0, 0);
    SendMessageW(Target, CB_SETCURSEL, (WPARAM)-1, 0);
}

static VOID
Refresh (
    VOID
    )
{
    HCURSOR Old = SetCursor(LoadCursor(NULL, IDC_WAIT));

    ScanDisks();
    if (SelectedDisk >= DiskCount) {
        SelectedDisk = -1;
    }

    if (SelectedDisk < 0 || SelectedRegion >= Disks[SelectedDisk].RegionCount) {
        SelectedRegion = -1;
    }

    if (SelectedDisk < 0 && DiskCount != 0) {
        SelectedDisk = 0;
    }

    FillCombos();
    FillList();
    ShowDetails();
    LayoutWindow();
    InvalidateRect(Map, NULL, TRUE);
    SetCursor(Old);
}

//
// The map: a row for each disk, a box that names it and a bar of its
// partitions and free space. The widths go by the square root of the sizes,
// so that a small partition beside a large one can still be read and clicked.
//

#define ROW_HEIGHT      84
#define NAME_WIDTH      150
#define INNER_TOP       17              // of a logical drive under the caption of the extended partition
#define INNER_BOTTOM    4

static double
Root (
    double Value
    )
{
    double Guess = Value > 1 ? Value / 2 : 1;
    int Index;

    if (Value <= 0) {
        return 0;
    }

    for (Index = 0; Index < 40; Index += 1) {
        Guess = (Guess + Value / Guess) / 2;
    }

    return Guess;
}

static VOID
PlaceRegions (
    PDISK Disk,
    int Top,
    int Left,
    int Width
    )

/*++

Routine Description:

    Where each partition and free space of a disk lies in its row of the map,
    and the box of the extended partition around its logical drives and the
    free space between them, which are drawn inside it, smaller.

--*/

{
    double Total = 0, Sum = 0;
    int First = -1, Last = -1;
    int r;

    SetRectEmpty(&Disk->ExtendedRectangle);
    for (r = 0; r < Disk->RegionCount; r += 1) {
        Total += Root((double)Disk->Regions[r].Length);
    }

    for (r = 0; r < Disk->RegionCount; r += 1) {
        PREGION Region = &Disk->Regions[r];
        int From = Left + (int)(Width * Sum / Total);
        int To;

        Sum += Root((double)Region->Length);
        To = Left + (int)(Width * Sum / Total);
        if (IsInner(Region->Kind)) {
            SetRect(&Region->Rectangle, From + 4, Top + INNER_TOP, To - 6, Top + ROW_HEIGHT - 8 - INNER_BOTTOM);
            if (First < 0) {
                First = From;
            }

            Last = To;
        } else {
            SetRect(&Region->Rectangle, From, Top, To - 2, Top + ROW_HEIGHT - 8);
        }
    }

    if (First >= 0) {
        SetRect(&Disk->ExtendedRectangle, First, Top, Last - 2, Top + ROW_HEIGHT - 8);
    }
}

static VOID
PaintMap (
    HWND Window
    )
{
    PAINTSTRUCT Paint;
    HDC Screen = BeginPaint(Window, &Paint);
    HDC Dc;
    HBITMAP Bitmap, OldBitmap;
    RECT Client, Box;
    HBRUSH Brush;
    HPEN Pen, OldPen;
    WCHAR Text[160], Size[32];
    int d, r;

    //
    // Drawn into a bitmap and copied to the window in one piece: nothing of
    // the map is ever on the screen half drawn.
    //

    GetClientRect(Window, &Client);
    Dc = CreateCompatibleDC(Screen);
    Bitmap = CreateCompatibleBitmap(Screen, Client.right > 0 ? Client.right : 1, Client.bottom > 0 ? Client.bottom : 1);
    OldBitmap = SelectObject(Dc, Bitmap);
    FillRect(Dc, &Client, (HBRUSH)GetStockObject(WHITE_BRUSH));
    SetBkMode(Dc, TRANSPARENT);
    for (d = 0; d < DiskCount; d += 1) {
        PDISK Disk = &Disks[d];
        int Top = 6 + d * ROW_HEIGHT;
        int Left = NAME_WIDTH + 12;
        int Width = Client.right - Left - 8;

        //
        // A line between this disk and the one above it.
        //

        if (d != 0) {
            Pen = CreatePen(PS_SOLID, 1, RGB(170, 170, 170));
            OldPen = SelectObject(Dc, Pen);
            MoveToEx(Dc, 6, Top - 5, NULL);
            LineTo(Dc, Client.right - 6, Top - 5);
            SelectObject(Dc, OldPen);
            DeleteObject(Pen);
        }

        //
        // The name box: the number of the disk first, then what it is.
        //

        SetRect(&Box, 6, Top, NAME_WIDTH + 6, Top + ROW_HEIGHT - 8);
        Brush = CreateSolidBrush((d == SelectedDisk && SelectedRegion < 0) ? RGB(255, 236, 170) : RGB(226, 226, 226));
        FillRect(Dc, &Box, Brush);
        DeleteObject(Brush);
        FrameRect(Dc, &Box, (HBRUSH)GetStockObject(GRAY_BRUSH));
        SelectObject(Dc, BoldFont);
        wsprintfW(Text, L"Disk %lu", Disk->Number);
        TextOutW(Dc, Box.left + 6, Box.top + 5, Text, lstrlenW(Text));
        SelectObject(Dc, Font);
        SizeText(Disk->Size, Size);
        wsprintfW(Text, L"%s%s%s", Size, Disk->Bus[0] ? L", " : L"", Disk->Bus);
        TextOutW(Dc, Box.left + 6, Box.top + 23, Text, lstrlenW(Text));
        lstrcpyW(Text, Disk->Style == PARTITION_STYLE_MBR ? L"MBR" : Disk->Style == PARTITION_STYLE_GPT ? L"GPT" : L"Not initialized");
        TextOutW(Dc, Box.left + 6, Box.top + 39, Text, lstrlenW(Text));
        Box.left += 6; Box.top += 55; Box.right -= 4;
        DrawTextW(Dc, Disk->Model, -1, &Box, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        //
        // The bar.
        //

        if (Disk->RegionCount == 0) {
            SetRect(&Box, Left, Top, Left + Width, Top + ROW_HEIGHT - 8);
            FrameRect(Dc, &Box, (HBRUSH)GetStockObject(GRAY_BRUSH));
            lstrcpyW(Text, Disk->Style == PARTITION_STYLE_RAW ? L"No partition table" : L"No partitions");
            DrawTextW(Dc, Text, -1, &Box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            continue;
        }

        PlaceRegions(Disk, Top, Left, Width);

        //
        // The extended partition: a box of its own colour with its name, and
        // its logical drives inside it.
        //

        if (!IsRectEmpty(&Disk->ExtendedRectangle)) {
            Box = Disk->ExtendedRectangle;
            Brush = CreateSolidBrush(RGB(214, 236, 214));
            FillRect(Dc, &Box, Brush);
            DeleteObject(Brush);
            Pen = CreatePen(PS_SOLID, 2, RGB(0, 128, 0));
            OldPen = SelectObject(Dc, Pen);
            SelectObject(Dc, GetStockObject(NULL_BRUSH));
            Rectangle(Dc, Box.left + 1, Box.top + 1, Box.right, Box.bottom);
            SelectObject(Dc, OldPen);
            DeleteObject(Pen);
            SizeText(Disk->ExtendedLength, Size);
            wsprintfW(Text, L"Extended partition, %s", Size);
            Box.left += 6; Box.top += 2; Box.right -= 4; Box.bottom = Box.top + 14;
            SetTextColor(Dc, RGB(0, 96, 0));
            DrawTextW(Dc, Text, -1, &Box, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SetTextColor(Dc, RGB(0, 0, 0));
        }

        for (r = 0; r < Disk->RegionCount; r += 1) {
            PREGION Region = &Disk->Regions[r];
            COLORREF Colour;

            Box = Region->Rectangle;
            if (IsFree(Region->Kind)) {
                Colour = RGB(250, 250, 250);
            } else if (lstrcmpiW(Region->FileSystem, L"NTFS") == 0) {
                Colour = RGB(176, 204, 240);
            } else if (Region->FileSystem[0] == L'F' || Region->FileSystem[0] == L'e') {      // FAT, FAT32, exFAT
                Colour = RGB(186, 226, 186);
            } else {
                Colour = RGB(222, 214, 190);
            }

            Brush = IsFree(Region->Kind) ? CreateHatchBrush(HS_BDIAGONAL, RGB(200, 200, 200)) : CreateSolidBrush(Colour);
            SetBkColor(Dc, RGB(250, 250, 250));
            SetBkMode(Dc, OPAQUE);
            FillRect(Dc, &Box, Brush);
            SetBkMode(Dc, TRANSPARENT);
            DeleteObject(Brush);
            Pen = CreatePen(PS_SOLID, (d == SelectedDisk && r == SelectedRegion) ? 3 : 1,
                            (d == SelectedDisk && r == SelectedRegion) ? RGB(0, 0, 0) : RGB(120, 120, 120));
            OldPen = SelectObject(Dc, Pen);
            SelectObject(Dc, GetStockObject(NULL_BRUSH));
            Rectangle(Dc, Box.left, Box.top, Box.right, Box.bottom);
            SelectObject(Dc, OldPen);
            DeleteObject(Pen);

            SizeText(Region->Length, Size);
            InflateRect(&Box, -5, -3);
            if (IsFree(Region->Kind)) {
                lstrcpyW(Text, L"Free");
            } else if (Region->Letter != 0) {
                wsprintfW(Text, L"%c: %s", Region->Letter, Region->Label);
            } else {
                wsprintfW(Text, L"Partition %lu", Region->Number);
            }

            SelectObject(Dc, BoldFont);
            DrawTextW(Dc, Text, -1, &Box, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(Dc, Font);
            Box.top += 15;
            if (IsFree(Region->Kind)) {
                lstrcpyW(Text, Size);
            } else {
                wsprintfW(Text, L"%s%s%s", Region->FileSystem, Region->FileSystem[0] ? L"  " : L"", Size);
            }

            DrawTextW(Dc, Text, -1, &Box, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            Box.top += 14;
            Text[0] = 0;
            if (Region->System) {
                lstrcpyW(Text, L"System");
            } else if (Region->Active) {
                lstrcpyW(Text, L"Active");
            } else if (Region->Kind == REGION_PRIMARY && Disk->Style == PARTITION_STYLE_MBR) {
                lstrcpyW(Text, L"Primary");
            } else if (Region->Kind == REGION_LOGICAL) {
                lstrcpyW(Text, L"Logical");
            }

            DrawTextW(Dc, Text, -1, &Box, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    BitBlt(Screen, 0, 0, Client.right, Client.bottom, Dc, 0, 0, SRCCOPY);
    SelectObject(Dc, OldBitmap);
    DeleteObject(Bitmap);
    DeleteDC(Dc);
    EndPaint(Window, &Paint);
}

static LRESULT CALLBACK
MapProcedure (
    HWND Window,
    UINT Message,
    WPARAM WordParameter,
    LPARAM LongParameter
    )
{
    switch (Message) {
    case WM_PAINT:
        PaintMap(Window);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    //
    // The keyboard: up and down from disk to disk, left and right through
    // the disk itself and its partitions and free space.
    //

    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;

    case WM_KEYDOWN:
        if (DiskCount == 0) {
            return 0;
        }

        if (SelectedDisk < 0) {
            SelectedDisk = 0;
            SelectedRegion = -1;
        } else if (WordParameter == VK_DOWN && SelectedDisk + 1 < DiskCount) {
            SelectedDisk += 1;
            SelectedRegion = -1;
        } else if (WordParameter == VK_UP && SelectedDisk > 0) {
            SelectedDisk -= 1;
            SelectedRegion = -1;
        } else if (WordParameter == VK_RIGHT && SelectedRegion + 1 < Disks[SelectedDisk].RegionCount) {
            SelectedRegion += 1;
        } else if (WordParameter == VK_LEFT && SelectedRegion >= 0) {
            SelectedRegion -= 1;
        } else {
            return 0;
        }

        ShowDetails();
        InvalidateRect(Window, NULL, FALSE);
        return 0;

    case WM_LBUTTONDOWN: {
        POINT Point;
        int d, r;

        SetFocus(Window);
        Point.x = (SHORT)LOWORD(LongParameter);
        Point.y = (SHORT)HIWORD(LongParameter);
        d = (Point.y - 6) / ROW_HEIGHT;
        if (Point.y >= 6 && d < DiskCount) {
            SelectedDisk = d;
            SelectedRegion = -1;
            for (r = 0; r < Disks[d].RegionCount; r += 1) {
                if (PtInRect(&Disks[d].Regions[r].Rectangle, Point)) {
                    SelectedRegion = r;
                }
            }

            ShowDetails();
            InvalidateRect(Window, NULL, FALSE);
        }

        return 0;
    }
    }

    return DefWindowProcW(Window, Message, WordParameter, LongParameter);
}

//
// The changes to a disk.
//

static BOOLEAN
Confirm (
    const WCHAR *Format,
    ...
    )
{
    WCHAR Text[700];
    va_list Arguments;

    va_start(Arguments, Format);
    _vsnwprintf(Text, 699, Format, Arguments);
    va_end(Arguments);
    Text[699] = 0;
    return (BOOLEAN)(MessageBoxW(Main, Text, Title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES);
}

static VOID
Failed (
    const WCHAR *What,
    DWORD Error
    )
{
    WCHAR Reason[300];
    WCHAR Text[500];

    ErrorText(Error, Reason, 300);
    wsprintfW(Text, L"%s\n\n%s", What, Reason);
    Log(L"FAILED: %s: %s (%lu)", What, Reason, Error);
    MessageBoxW(Main, Text, Title, MB_OK | MB_ICONERROR);
}

static VOID
Refresh (
    VOID
    );

static BOOLEAN
StillAsShown (
    PDISK Disk
    )

/*++

Routine Description:

    Before anything is written to a disk: the disk of that number is read
    again and compared with what the window shows of it (its size, its kind of
    partition table, every entry of the table). The window shows the scan of
    the last "Refresh", and a disk may have been taken out and another put in
    since, or its table changed by another program: until 2026-12-31 the
    table of that scan was written all the same, or an image onto whatever
    had the number by then. If it differs, that is said, the window is brought
    up to date, and nothing is written: FALSE.

    The disks are scanned again by a FALSE answer: the caller's pointers to
    a disk and a region are no longer good, and it returns at once.

--*/

{
    HANDLE Handle;
    GET_LENGTH_INFORMATION LengthInformation;
    PDRIVE_LAYOUT_INFORMATION_EX Now = NULL;
    DWORD Returned;
    BOOLEAN Same = FALSE;
    ULONG Bytes = sizeof(DRIVE_LAYOUT_INFORMATION_EX) + 128 * sizeof(PARTITION_INFORMATION_EX);
    ULONG Index;

    Handle = OpenDisk(Disk->Number, FALSE);
    if (Handle != INVALID_HANDLE_VALUE) {
        if (DeviceIoControl(Handle, IOCTL_DISK_GET_LENGTH_INFO, NULL, 0, &LengthInformation, sizeof(LengthInformation), &Returned, NULL) &&
            LengthInformation.Length.QuadPart == Disk->Size) {

            Now = malloc(Bytes);
            if (Now != NULL && DeviceIoControl(Handle, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, NULL, 0, Now, Bytes, &Returned, NULL)) {
                if (Disk->Shown != NULL &&
                    Now->PartitionStyle == Disk->Shown->PartitionStyle &&
                    Now->PartitionCount == Disk->Shown->PartitionCount &&
                    (Now->PartitionStyle != PARTITION_STYLE_MBR || Now->Mbr.Signature == Disk->Shown->Mbr.Signature)) {

                    Same = TRUE;
                    for (Index = 0; Index < Now->PartitionCount; Index += 1) {
                        if (Now->PartitionEntry[Index].StartingOffset.QuadPart != Disk->Shown->PartitionEntry[Index].StartingOffset.QuadPart ||
                            Now->PartitionEntry[Index].PartitionLength.QuadPart != Disk->Shown->PartitionEntry[Index].PartitionLength.QuadPart ||
                            (Now->PartitionStyle == PARTITION_STYLE_MBR &&
                             (Now->PartitionEntry[Index].Mbr.PartitionType != Disk->Shown->PartitionEntry[Index].Mbr.PartitionType ||
                              Now->PartitionEntry[Index].Mbr.BootIndicator != Disk->Shown->PartitionEntry[Index].Mbr.BootIndicator))) {

                            Same = FALSE;
                            break;
                        }
                    }
                }
            } else if (Disk->Shown == NULL) {
                Same = TRUE;                    // (no table that can be read, then and now)
            }
        }

        CloseHandle(Handle);
    }

    if (Now != NULL) {
        free(Now);
    }

    if (!Same) {
        Log(L"disk %lu is not as it was shown: nothing written", Disk->Number);
        MessageBoxW(Main,
                    L"This disk is no longer as the window shows it: it was exchanged, or its partitions were changed by another program.\n\n"
                    L"Nothing was changed. The window now shows the disks as they are; look again and repeat what you wanted.",
                    Title, MB_OK | MB_ICONWARNING);
        Refresh();
    }

    return Same;
}

static BOOLEAN
LockAndDismount (
    const WCHAR *Volume,
    HANDLE *Handle
    )

/*++

Routine Description:

    A volume taken from its file system before its partition is changed: the
    handle, which keeps the lock, is the caller's to close when it is done.

--*/

{
    DWORD Returned;

    *Handle = OpenVolume(Volume, TRUE);
    if (*Handle == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    if (!DeviceIoControl(*Handle, FSCTL_LOCK_VOLUME, NULL, 0, NULL, 0, &Returned, NULL)) {
        DWORD Error = GetLastError();

        CloseHandle(*Handle);
        *Handle = INVALID_HANDLE_VALUE;
        SetLastError(Error);
        return FALSE;
    }

    DeviceIoControl(*Handle, FSCTL_DISMOUNT_VOLUME, NULL, 0, NULL, 0, &Returned, NULL);
    return TRUE;
}

static BOOLEAN
WriteLayout (
    PDISK Disk,
    const WCHAR *What
    )

/*++

Routine Description:

    The drive layout of a disk, as changed in memory, written to it; Windows
    then looks at the disk again.

--*/

{
    HANDLE Handle;
    DWORD Returned;
    DWORD Error;
    ULONG Bytes;

    if (!StillAsShown(Disk)) {
        return FALSE;
    }

    Handle = OpenDisk(Disk->Number, TRUE);
    if (Handle == INVALID_HANDLE_VALUE) {
        Failed(What, GetLastError());
        return FALSE;
    }

    Bytes = FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry) + Disk->Layout->PartitionCount * sizeof(PARTITION_INFORMATION_EX);
    if (!DeviceIoControl(Handle, IOCTL_DISK_SET_DRIVE_LAYOUT_EX, Disk->Layout, Bytes, NULL, 0, &Returned, NULL)) {
        Error = GetLastError();
        CloseHandle(Handle);
        Failed(What, Error);
        return FALSE;
    }

    DeviceIoControl(Handle, IOCTL_DISK_UPDATE_PROPERTIES, NULL, 0, NULL, 0, &Returned, NULL);
    CloseHandle(Handle);
    Log(L"done: %s", What);
    return TRUE;
}

static BOOLEAN
InitializeDisk (
    PDISK Disk
    )
{
    HANDLE Handle;
    CREATE_DISK Create;
    DWORD Returned;
    DWORD Error;
    WCHAR What[80];

    wsprintfW(What, L"Initialize disk %lu (an empty MBR partition table)", Disk->Number);
    if (!StillAsShown(Disk)) {
        return FALSE;
    }

    Handle = OpenDisk(Disk->Number, TRUE);
    if (Handle == INVALID_HANDLE_VALUE) {
        Failed(What, GetLastError());
        return FALSE;
    }

    ZeroMemory(&Create, sizeof(Create));
    Create.PartitionStyle = PARTITION_STYLE_MBR;
    Create.Mbr.Signature = GetTickCount() ^ (Disk->Number << 24) ^ 0x50695850;
    if (!DeviceIoControl(Handle, IOCTL_DISK_CREATE_DISK, &Create, sizeof(Create), NULL, 0, &Returned, NULL)) {
        Error = GetLastError();
        CloseHandle(Handle);
        Failed(What, Error);
        return FALSE;
    }

    DeviceIoControl(Handle, IOCTL_DISK_UPDATE_PROPERTIES, NULL, 0, NULL, 0, &Returned, NULL);
    CloseHandle(Handle);
    Log(L"done: %s", What);
    return TRUE;
}

static VOID
FillFileSystems (
    HWND Combo,
    LONGLONG Bytes
    )

/*++

Routine Description:

    The file systems a volume of this size can be formatted with by XP: FAT up
    to 2 GB, FAT32 from 33 MB to 32 GB, NTFS always.

--*/

{
    SendMessageW(Combo, CB_ADDSTRING, 0, (LPARAM)L"NTFS");
    if (Bytes >= 33i64 * MEGABYTE && Bytes <= 32i64 * 1024 * MEGABYTE) {
        SendMessageW(Combo, CB_ADDSTRING, 0, (LPARAM)L"FAT32");
    }

    if (Bytes <= 2047i64 * MEGABYTE) {
        SendMessageW(Combo, CB_ADDSTRING, 0, (LPARAM)L"FAT");
    }

    SendMessageW(Combo, CB_SETCURSEL, 0, 0);
}

typedef struct _CHOICES {
    WCHAR What[200];
    LONGLONG MaximumBytes;
    ULONG SizeMb;
    BOOLEAN DoFormat;
    BOOLEAN Quick;
    WCHAR FileSystem[16];
    WCHAR Label[40];
    WCHAR Letter;                       // for the letter dialog: the present one in, the chosen one out (0: none)
} CHOICES;

static INT_PTR CALLBACK
ChoicesProcedure (
    HWND Dialog,
    UINT Message,
    WPARAM WordParameter,
    LPARAM LongParameter
    )

/*++

Routine Description:

    The dialogs "New Partition", "Format" and "Drive Letter": the controls
    each has are filled and read; those it has not are not there to be found.

--*/

{
    CHOICES *Choices = (CHOICES *)GetWindowLongPtrW(Dialog, DWLP_USER);
    WCHAR Text[64];
    int Item;

    switch (Message) {
    case WM_INITDIALOG:
        Choices = (CHOICES *)LongParameter;
        SetWindowLongPtrW(Dialog, DWLP_USER, (LONG_PTR)Choices);
        SetDlgItemTextW(Dialog, IDC_WHAT, Choices->What);
        if (GetDlgItem(Dialog, IDC_SIZE) != NULL) {
            SetDlgItemInt(Dialog, IDC_SIZE, (UINT)(Choices->MaximumBytes / MEGABYTE), FALSE);
            wsprintfW(Text, L"(up to %lu)", (ULONG)(Choices->MaximumBytes / MEGABYTE));
            SetDlgItemTextW(Dialog, IDC_SIZEMAX, Text);
            CheckDlgButton(Dialog, IDC_DOFORMAT, BST_CHECKED);
        }

        if (GetDlgItem(Dialog, IDC_FS) != NULL) {
            FillFileSystems(GetDlgItem(Dialog, IDC_FS), Choices->MaximumBytes);
            CheckDlgButton(Dialog, IDC_QUICK, BST_CHECKED);
            SendDlgItemMessageW(Dialog, IDC_LABEL, EM_LIMITTEXT, 32, 0);
        }

        if (GetDlgItem(Dialog, IDC_LETTERS) != NULL) {
            DWORD Used = GetLogicalDrives();
            WCHAR Letter;

            Item = (int)SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_ADDSTRING, 0, (LPARAM)L"(none)");
            SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_SETITEMDATA, Item, 0);
            SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_SETCURSEL, Item, 0);
            for (Letter = L'C'; Letter <= L'Z'; Letter += 1) {
                if ((Used & (1 << (Letter - L'A'))) != 0 && Letter != Choices->Letter) {
                    continue;
                }

                wsprintfW(Text, L"%c:", Letter);
                Item = (int)SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_ADDSTRING, 0, (LPARAM)Text);
                SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_SETITEMDATA, Item, Letter);
                if (Letter == Choices->Letter) {
                    SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_SETCURSEL, Item, 0);
                }
            }
        }

        return TRUE;

    case WM_COMMAND:
        if (LOWORD(WordParameter) == IDC_DOFORMAT) {
            BOOL On = IsDlgButtonChecked(Dialog, IDC_DOFORMAT) == BST_CHECKED;

            EnableWindow(GetDlgItem(Dialog, IDC_FS), On);
            EnableWindow(GetDlgItem(Dialog, IDC_LABEL), On);
            EnableWindow(GetDlgItem(Dialog, IDC_QUICK), On);
            return TRUE;
        }

        if (LOWORD(WordParameter) == IDCANCEL) {
            EndDialog(Dialog, 0);
            return TRUE;
        }

        if (LOWORD(WordParameter) == IDOK) {
            if (GetDlgItem(Dialog, IDC_SIZE) != NULL) {
                Choices->SizeMb = GetDlgItemInt(Dialog, IDC_SIZE, NULL, FALSE);
                if (Choices->SizeMb < 2 || (LONGLONG)Choices->SizeMb * MEGABYTE > Choices->MaximumBytes) {
                    MessageBoxW(Dialog, L"The size is to be from 2 MB to what the free space holds.", Title, MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }

                Choices->DoFormat = (BOOLEAN)(IsDlgButtonChecked(Dialog, IDC_DOFORMAT) == BST_CHECKED);
            }

            if (GetDlgItem(Dialog, IDC_FS) != NULL) {
                GetDlgItemTextW(Dialog, IDC_FS, Choices->FileSystem, 16);
                GetDlgItemTextW(Dialog, IDC_LABEL, Choices->Label, 40);
                Choices->Quick = (BOOLEAN)(IsDlgButtonChecked(Dialog, IDC_QUICK) == BST_CHECKED);
                if (GetDlgItem(Dialog, IDC_SIZE) != NULL && Choices->DoFormat) {
                    LONGLONG Bytes = (LONGLONG)Choices->SizeMb * MEGABYTE;

                    if ((lstrcmpW(Choices->FileSystem, L"FAT") == 0 && Bytes > 2047i64 * MEGABYTE) ||
                        (lstrcmpW(Choices->FileSystem, L"FAT32") == 0 && Bytes < 33i64 * MEGABYTE)) {
                        MessageBoxW(Dialog, L"A partition of this size cannot have this file system (FAT: up to 2047 MB; FAT32: from 33 MB).",
                                    Title, MB_OK | MB_ICONINFORMATION);
                        return TRUE;
                    }
                }
            }

            if (GetDlgItem(Dialog, IDC_LETTERS) != NULL) {
                Item = (int)SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_GETCURSEL, 0, 0);
                Choices->Letter = (WCHAR)SendDlgItemMessageW(Dialog, IDC_LETTERS, CB_GETITEMDATA, Item, 0);
            }

            EndDialog(Dialog, 1);
            return TRUE;
        }

        break;
    }

    return FALSE;
}

static VOID
SetBusy (
    BOOLEAN Busy,
    const WCHAR *Text
    )

/*++

Routine Description:

    While a transfer or a format runs, nothing else of the window can be
    started; "Cancel" and the bar at the foot show.

--*/

{
    static const int Controls[] = { IDC_TAB, IDC_MAP, IDC_NEW, IDC_DELETE, IDC_FORMAT, IDC_LETTER, IDC_ACTIVE, IDC_INITIALIZE, IDC_REFRESH,
                                    IDC_B_SOURCE, IDC_B_FILE, IDC_B_BROWSE, IDC_B_USED, IDC_B_START,
                                    IDC_R_FILE, IDC_R_BROWSE, IDC_R_TARGET, IDC_R_START, 0 };
    int Index;

    for (Index = 0; Controls[Index] != 0; Index += 1) {
        EnableWindow(GetDlgItem(Main, Controls[Index]), !Busy);
    }

    ShowWindow(Progress, Busy ? SW_SHOW : SW_HIDE);
    ShowWindow(CancelButton, (Busy && Job.Kind != JOB_FORMAT) ? SW_SHOW : SW_HIDE);
    SendMessageW(Progress, PBM_SETPOS, 0, 0);
    SetWindowTextW(Status, Text != NULL ? Text : L"");
    if (!Busy) {
        ShowDetails();
    }
}

static BOOLEAN __stdcall
FormatCallback (
    ULONG PacketType,
    ULONG PacketLength,
    PVOID PacketData
    )
{
    UNREFERENCED_PARAMETER(PacketLength);
    if (PacketType == FMIFS_PERCENT && PacketData != NULL) {
        PostMessageW(Main, WM_JOB_PROGRESS, *(ULONG *)PacketData, 0);
    } else if (PacketType == FMIFS_FINISHED && PacketData != NULL) {
        Job.FormatResult = *(BOOLEAN *)PacketData;
    }

    return TRUE;
}

static BOOLEAN
Transfer (
    JOB *Work
    )

/*++

Routine Description:

    A disk, or a stretch of one, read into a file or written from one, a
    megabyte at a time. Before a write the volumes that lie there are locked
    and taken from their file systems; they stay locked until it is done.

--*/

{
    HANDLE Disk = INVALID_HANDLE_VALUE;
    HANDLE File = INVALID_HANDLE_VALUE;
    HANDLE Locks[8];
    PUCHAR Buffer = NULL;
    LARGE_INTEGER Position;
    LONGLONG Done = 0;
    DWORD Count, Got, Error = 0;
    WCHAR Reason[300];
    ULONG Percent, Shown = 101;
    BOOLEAN Restore = (BOOLEAN)(Work->Kind == JOB_RESTORE);
    BOOLEAN Success = FALSE;
    const WCHAR *Step = L"";
    int Index;

    for (Index = 0; Index < 8; Index += 1) {
        Locks[Index] = INVALID_HANDLE_VALUE;
    }

    Buffer = VirtualAlloc(NULL, TRANSFER_BYTES, MEM_COMMIT, PAGE_READWRITE);
    if (Buffer == NULL) {
        Step = L"No memory for the transfer";
        Error = GetLastError();
        goto Done;
    }

    File = CreateFileW(Work->File, Restore ? GENERIC_READ : GENERIC_WRITE, FILE_SHARE_READ, NULL,
                       Restore ? OPEN_EXISTING : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (File == INVALID_HANDLE_VALUE) {
        Step = Restore ? L"The image file could not be opened" : L"The image file could not be made";
        Error = GetLastError();
        goto Done;
    }

    if (Restore) {
        for (Index = 0; Index < Work->VolumeCount; Index += 1) {
            if (!LockAndDismount(Work->Volumes[Index], &Locks[Index])) {
                Step = L"A volume of the target is in use and could not be locked (close what has files open there)";
                Error = GetLastError();
                goto Done;
            }
        }
    }

    Disk = OpenDisk(Work->DiskNumber, Restore);
    if (Disk == INVALID_HANDLE_VALUE) {
        Step = L"The disk could not be opened";
        Error = GetLastError();
        goto Done;
    }

    while (Done < Work->Length) {
        if (Work->Cancel) {
            Step = L"Cancelled";
            Error = ERROR_CANCELLED;
            goto Done;
        }

        Count = (Work->Length - Done > TRANSFER_BYTES) ? TRANSFER_BYTES : (DWORD)(Work->Length - Done);
        Position.QuadPart = Work->Offset + Done;
        if (!SetFilePointerEx(Disk, Position, NULL, FILE_BEGIN)) {
            Step = L"The disk could not be positioned";
            Error = GetLastError();
            goto Done;
        }

        if (Restore) {
            ZeroMemory(Buffer, TRANSFER_BYTES);
            if (!ReadFile(File, Buffer, Count, &Got, NULL) || Got == 0) {
                Step = L"The image file could not be read";
                Error = GetLastError();
                goto Done;
            }

            //
            // (whole sectors to the disk: the end of a file that is not one
            // is filled with zeros)
            //

            Count = (Got + Work->BytesPerSector - 1) / Work->BytesPerSector * Work->BytesPerSector;
            if (!WriteFile(Disk, Buffer, Count, &Got, NULL) || Got != Count) {
                Step = L"The disk could not be written";
                Error = GetLastError();
                goto Done;
            }
        } else {
            if (!ReadFile(Disk, Buffer, Count, &Got, NULL) || Got != Count) {
                Step = L"The disk could not be read";
                Error = GetLastError();
                goto Done;
            }

            if (!WriteFile(File, Buffer, Count, &Got, NULL) || Got != Count) {
                Step = L"The image file could not be written (is the volume full, or FAT with a file over 4 GB?)";
                Error = GetLastError();
                goto Done;
            }
        }

        Done += Count;
        Percent = (ULONG)(Done * 100 / Work->Length);
        if (Percent != Shown) {
            Shown = Percent;
            PostMessageW(Main, WM_JOB_PROGRESS, Percent, 0);
        }
    }

    if (Restore) {
        FlushFileBuffers(Disk);
        DeviceIoControl(Disk, IOCTL_DISK_UPDATE_PROPERTIES, NULL, 0, NULL, 0, &Got, NULL);
    } else {
        FlushFileBuffers(File);
    }

    Success = TRUE;

Done:

    if (Disk != INVALID_HANDLE_VALUE) CloseHandle(Disk);
    if (File != INVALID_HANDLE_VALUE) CloseHandle(File);
    for (Index = 0; Index < 8; Index += 1) {
        if (Locks[Index] != INVALID_HANDLE_VALUE) {
            DeviceIoControl(Locks[Index], FSCTL_UNLOCK_VOLUME, NULL, 0, NULL, 0, &Got, NULL);
            CloseHandle(Locks[Index]);
        }
    }

    if (Buffer != NULL) VirtualFree(Buffer, 0, MEM_RELEASE);
    if (!Success && !Restore && Error != 0) {
        DeleteFileW(Work->File);        // (a part of an image is of no use)
    }

    if (Success) {
        WCHAR Size[32];

        SizeText(Work->Length, Size);
        wsprintfW(Work->Result, Restore ? L"Written: %s from %s." : L"Saved: %s to %s.", Size, Work->File);
    } else if (Error == ERROR_CANCELLED) {
        lstrcpyW(Work->Result, Restore ? L"Cancelled. The target holds a part of the image and is not usable as it is."
                                       : L"Cancelled. No image file was left.");
    } else {
        ErrorText(Error, Reason, 300);
        wsprintfW(Work->Result, L"%s.\n\n%s%s", Step, Reason,
                  Restore ? L"\n\nThe target may hold a part of the image." : L"");
    }

    return Success;
}

static DWORD WINAPI
JobProcedure (
    PVOID Context
    )
{
    JOB *Work = Context;
    BOOLEAN Success;

    if (Work->Kind == JOB_FORMAT) {
        HMODULE Library = LoadLibraryW(L"fmifs.dll");
        FMIFS_FORMATEX FormatEx = Library ? (FMIFS_FORMATEX)GetProcAddress(Library, "FormatEx") : NULL;
        WCHAR Name[64];
        int Length;

        Work->FormatResult = FALSE;
        if (FormatEx != NULL) {
            lstrcpynW(Name, Work->FormatVolume, 64);
            Length = lstrlenW(Name);
            if (Length != 0 && Name[Length - 1] == L'\\') {
                Name[Length - 1] = 0;
            }

            FormatEx(Name, FMIFS_MEDIA_FIXED, Work->FormatFileSystem, Work->FormatLabel, Work->FormatQuick, 0, FormatCallback);
        }

        Success = Work->FormatResult;
        wsprintfW(Work->Result, Success ? L"Formatted: %s." :
                  L"The volume could not be formatted as %s. (Is it in use? Is the size one this file system takes?)", Work->FormatFileSystem);
        if (Library != NULL) {
            FreeLibrary(Library);
        }
    } else {
        Success = Transfer(Work);
    }

    Log(L"%s: %s", Success ? L"done" : L"FAILED", Work->Result);
    PostMessageW(Main, WM_JOB_DONE, Success, 0);
    return 0;
}

static VOID
StartJob (
    const WCHAR *StatusText
    )
{
    DWORD Id;

    Job.Cancel = 0;
    Job.Result[0] = 0;
    SetBusy(TRUE, StatusText);
    Log(L"start: %s", StatusText);
    JobThread = CreateThread(NULL, 0, JobProcedure, &Job, 0, &Id);
    if (JobThread == NULL) {
        SetBusy(FALSE, NULL);
        Failed(L"The work could not be started", GetLastError());
    }
}

static VOID
StartFormat (
    const WCHAR *Volume,
    const CHOICES *Choices,
    const WCHAR *Name
    )
{
    WCHAR Text[300];

    ZeroMemory(&Job, sizeof(Job));
    Job.Kind = JOB_FORMAT;
    lstrcpynW(Job.FormatVolume, Volume, 64);
    lstrcpynW(Job.FormatFileSystem, Choices->FileSystem, 16);
    lstrcpynW(Job.FormatLabel, Choices->Label, 40);
    Job.FormatQuick = Choices->Quick;
    wsprintfW(Text, L"Formatting %s as %s%s...", Name, Choices->FileSystem, Choices->Quick ? L" (quick)" : L"");
    StartJob(Text);
}

static BOOLEAN
FindNewVolume (
    ULONG DiskNumber,
    LONGLONG Offset,
    WCHAR *Volume,
    WCHAR *Name
    )

/*++

Routine Description:

    Waits for Windows to make the volume of a partition just written, up to
    twenty seconds, looking at the disks again each second.

--*/

{
    int Try, d, r;

    for (Try = 0; Try < 20; Try += 1) {
        Sleep(1000);
        ScanDisks();
        for (d = 0; d < DiskCount; d += 1) {
            if (Disks[d].Number != DiskNumber) {
                continue;
            }

            for (r = 0; r < Disks[d].RegionCount; r += 1) {
                if (!IsFree(Disks[d].Regions[r].Kind) && Disks[d].Regions[r].Offset == Offset && Disks[d].Regions[r].Volume[0] != 0) {
                    lstrcpyW(Volume, Disks[d].Regions[r].Volume);
                    RegionName(&Disks[d], &Disks[d].Regions[r], Name);
                    SelectedDisk = d;
                    SelectedRegion = r;
                    return TRUE;
                }
            }
        }
    }

    return FALSE;
}

static VOID
NewPartition (
    VOID
    )
{
    PDISK Disk = CurrentDisk();
    PREGION Region = CurrentRegion();
    PDRIVE_LAYOUT_INFORMATION_EX Layout;
    PPARTITION_INFORMATION_EX Entry = NULL;
    CHOICES Choices;
    WCHAR What[200], Volume[64], Name[200];
    ULONG DiskNumber;
    LONGLONG Offset, Length;
    int Index;

    if (Disk == NULL || Region == NULL || Region->Kind != REGION_FREE) {
        return;
    }

    ZeroMemory(&Choices, sizeof(Choices));
    Choices.MaximumBytes = Region->Length;
    wsprintfW(Choices.What, L"A primary partition in the free space of disk %lu, which starts at megabyte %lu.",
              Disk->Number, (ULONG)(Region->Offset / MEGABYTE));
    if (DialogBoxParamW(Instance, MAKEINTRESOURCEW(IDD_NEW), Main, ChoicesProcedure, (LPARAM)&Choices) != 1) {
        return;
    }

    DiskNumber = Disk->Number;
    Offset = Region->Offset;
    Length = (LONGLONG)Choices.SizeMb * MEGABYTE;
    if (Disk->Style == PARTITION_STYLE_RAW) {

        //
        // (the question of the "Initialize" button: a disk without a table
        // Windows knows may hold data all the same, and this writes its
        // first sector. It was written here without a word.)
        //

        if (!Confirm(L"Disk %lu (%s) has no partition table. Give it an empty one and make the partition?\n\n"
                     L"If it held data in a form Windows does not know, that data is lost.", Disk->Number, Disk->Model)) {
            return;
        }

        if (!InitializeDisk(Disk)) {
            return;
        }

        Refresh();
        for (Index = 0; Index < DiskCount; Index += 1) {
            if (Disks[Index].Number == DiskNumber) {
                Disk = &Disks[Index];
            }
        }

        if (Disk->Layout == NULL || Disk->Style != PARTITION_STYLE_MBR) {
            MessageBoxW(Main, L"The disk has no partition table after it was given one.", Title, MB_OK | MB_ICONERROR);
            return;
        }
    }

    //
    // A free one of the four entries of the master boot record.
    //

    Layout = Disk->Layout;
    if (Layout->PartitionCount < 4) {
        ZeroMemory(&Layout->PartitionEntry[Layout->PartitionCount], (4 - Layout->PartitionCount) * sizeof(PARTITION_INFORMATION_EX));
        Layout->PartitionCount = 4;
    }

    for (Index = 0; Index < 4; Index += 1) {
        if (Layout->PartitionEntry[Index].Mbr.PartitionType == PARTITION_ENTRY_UNUSED || Layout->PartitionEntry[Index].PartitionLength.QuadPart == 0) {
            Entry = &Layout->PartitionEntry[Index];
            break;
        }
    }

    if (Entry == NULL) {
        MessageBoxW(Main, L"The disk has four primary partitions already, which is all an MBR partition table holds.", Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    ZeroMemory(Entry, sizeof(PARTITION_INFORMATION_EX));
    Entry->PartitionStyle = PARTITION_STYLE_MBR;
    Entry->StartingOffset.QuadPart = Offset;
    Entry->PartitionLength.QuadPart = Length;
    Entry->RewritePartition = TRUE;
    Entry->Mbr.PartitionType = (lstrcmpW(Choices.FileSystem, L"FAT32") == 0 && Choices.DoFormat) ? PARTITION_FAT32_XINT13 :
                               (lstrcmpW(Choices.FileSystem, L"FAT") == 0 && Choices.DoFormat) ? PARTITION_HUGE : PARTITION_IFS;
    Entry->Mbr.RecognizedPartition = TRUE;
    Entry->Mbr.HiddenSectors = (ULONG)(Offset / Disk->BytesPerSector);
    wsprintfW(What, L"New partition of %lu MB at megabyte %lu of disk %lu", Choices.SizeMb, (ULONG)(Offset / MEGABYTE), DiskNumber);
    Log(L"start: %s", What);
    if (!WriteLayout(Disk, What)) {
        Refresh();
        return;
    }

    if (!FindNewVolume(DiskNumber, Offset, Volume, Name)) {
        Refresh();
        MessageBoxW(Main, L"The partition was made, but Windows has not made a volume of it yet. \"Refresh\" in a while; then it can be formatted.",
                    Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    FillCombos();
    FillList();
    ShowDetails();
    LayoutWindow();
    InvalidateRect(Map, NULL, TRUE);
    if (Choices.DoFormat) {
        StartFormat(Volume, &Choices, Name);
    }
}

static VOID
DeletePartition (
    VOID
    )
{
    PDISK Disk = CurrentDisk();
    PREGION Region = CurrentRegion();
    HANDLE Lock = INVALID_HANDLE_VALUE;
    PPARTITION_INFORMATION_EX Entry;
    WCHAR Name[200], What[260], Root[8];
    DWORD Returned;

    if (Disk == NULL || Region == NULL || IsFree(Region->Kind) || Region->System || Disk->Style != PARTITION_STYLE_MBR) {
        return;
    }

    RegionName(Disk, Region, Name);
    if (!Confirm(L"Delete %s?\n\nEVERYTHING ON IT WILL BE LOST.", Name)) {
        return;
    }

    //
    // (before the drive letter is taken away and the volume dismounted:
    // a disk that is no longer the one shown is not touched at all)
    //

    if (!StillAsShown(Disk)) {
        return;
    }

    wsprintfW(What, L"Delete %s", Name);
    Log(L"start: %s", What);
    if (Region->Volume[0] != 0) {
        if (!LockAndDismount(Region->Volume, &Lock)) {
            Failed(L"The volume is in use and could not be locked. Close what has files open there.", GetLastError());
            return;
        }

        if (Region->Letter != 0) {
            wsprintfW(Root, L"%c:\\", Region->Letter);
            DeleteVolumeMountPointW(Root);
        }
    }

    Entry = &Disk->Layout->PartitionEntry[Region->LayoutIndex];
    Entry->Mbr.PartitionType = PARTITION_ENTRY_UNUSED;
    Entry->Mbr.BootIndicator = FALSE;
    Entry->StartingOffset.QuadPart = 0;
    Entry->PartitionLength.QuadPart = 0;
    Entry->Mbr.HiddenSectors = 0;
    Entry->RewritePartition = TRUE;
    WriteLayout(Disk, What);
    if (Lock != INVALID_HANDLE_VALUE) {
        DeviceIoControl(Lock, FSCTL_UNLOCK_VOLUME, NULL, 0, NULL, 0, &Returned, NULL);
        CloseHandle(Lock);
    }

    SelectedRegion = -1;
    Sleep(1500);
    Refresh();
}

static VOID
FormatPartition (
    VOID
    )
{
    PDISK Disk = CurrentDisk();
    PREGION Region = CurrentRegion();
    CHOICES Choices;
    WCHAR Name[200], Volume[64];

    if (Disk == NULL || Region == NULL || Region->Volume[0] == 0 || Region->System) {
        return;
    }

    RegionName(Disk, Region, Name);
    ZeroMemory(&Choices, sizeof(Choices));
    Choices.MaximumBytes = Region->Length;
    wsprintfW(Choices.What, L"%s\nEverything on it will be lost.", Name);
    if (DialogBoxParamW(Instance, MAKEINTRESOURCEW(IDD_FORMAT), Main, ChoicesProcedure, (LPARAM)&Choices) != 1) {
        return;
    }

    if (!Confirm(L"Format %s as %s?\n\nEVERYTHING ON IT WILL BE LOST.", Name, Choices.FileSystem)) {
        return;
    }

    lstrcpynW(Volume, Region->Volume, sizeof(Volume) / sizeof(Volume[0]));
    if (!StillAsShown(Disk)) {
        return;
    }

    StartFormat(Volume, &Choices, Name);
}

static VOID
ChangeLetter (
    VOID
    )
{
    PDISK Disk = CurrentDisk();
    PREGION Region = CurrentRegion();
    CHOICES Choices;
    WCHAR Root[8], What[260], Name[200];

    if (Disk == NULL || Region == NULL || Region->Volume[0] == 0 || Region->System) {
        return;
    }

    RegionName(Disk, Region, Name);
    ZeroMemory(&Choices, sizeof(Choices));
    Choices.Letter = Region->Letter;
    lstrcpynW(Choices.What, Name, 200);
    if (DialogBoxParamW(Instance, MAKEINTRESOURCEW(IDD_LETTER), Main, ChoicesProcedure, (LPARAM)&Choices) != 1 ||
        Choices.Letter == Region->Letter) {
        return;
    }

    if (Choices.Letter != 0) {
        wsprintfW(What, L"Drive letter %c: for %s", Choices.Letter, Name);
    } else {
        wsprintfW(What, L"No drive letter for %s", Name);
    }

    Log(L"start: %s", What);
    if (Region->Letter != 0) {
        wsprintfW(Root, L"%c:\\", Region->Letter);
        if (!DeleteVolumeMountPointW(Root)) {
            Failed(What, GetLastError());
            return;
        }
    }

    if (Choices.Letter != 0) {
        wsprintfW(Root, L"%c:\\", Choices.Letter);
        if (!SetVolumeMountPointW(Root, Region->Volume)) {
            Failed(What, GetLastError());
            Refresh();
            return;
        }
    }

    Log(L"done: %s", What);
    Refresh();
}

static VOID
MarkActive (
    VOID
    )
{
    PDISK Disk = CurrentDisk();
    PREGION Region = CurrentRegion();
    WCHAR Name[200], What[260];
    ULONG Index;

    if (Disk == NULL || Region == NULL || Region->Kind != REGION_PRIMARY || Disk->Style != PARTITION_STYLE_MBR) {
        return;
    }

    RegionName(Disk, Region, Name);
    if (!Confirm(L"Mark %s active?\n\nThe active partition is the one a PC's BIOS starts from. The firmware of a Raspberry Pi does not look at it.", Name)) {
        return;
    }

    for (Index = 0; Index < Disk->Layout->PartitionCount && Index < 4; Index += 1) {
        PPARTITION_INFORMATION_EX Entry = &Disk->Layout->PartitionEntry[Index];

        if (Entry->Mbr.BootIndicator != (BOOLEAN)(Index == (ULONG)Region->LayoutIndex)) {
            Entry->Mbr.BootIndicator = (BOOLEAN)(Index == (ULONG)Region->LayoutIndex);
            Entry->RewritePartition = TRUE;
        }
    }

    wsprintfW(What, L"Mark %s active", Name);
    Log(L"start: %s", What);
    WriteLayout(Disk, What);
    Refresh();
}

static BOOLEAN
ComboChoice (
    int Control,
    PDISK *Disk,
    PREGION *Region
    )
{
    HWND Combo = GetDlgItem(Main, Control);
    int Item = (int)SendMessageW(Combo, CB_GETCURSEL, 0, 0);
    LPARAM Data;

    if (Item < 0) {
        return FALSE;
    }

    Data = SendMessageW(Combo, CB_GETITEMDATA, Item, 0);
    if (HIWORD(Data) >= DiskCount) {
        return FALSE;
    }

    *Disk = &Disks[HIWORD(Data)];
    *Region = (LOWORD(Data) != 0 && LOWORD(Data) <= (*Disk)->RegionCount) ? &(*Disk)->Regions[LOWORD(Data) - 1] : NULL;
    return TRUE;
}

static VOID
Browse (
    int Control,
    BOOLEAN Save
    )
{
    OPENFILENAMEW Open;
    WCHAR File[MAX_PATH];

    GetDlgItemTextW(Main, Control, File, MAX_PATH);
    ZeroMemory(&Open, sizeof(Open));
    Open.lStructSize = sizeof(Open);
    Open.hwndOwner = Main;
    Open.lpstrFilter = L"Disk images (*.img)\0*.img\0All files\0*.*\0";
    Open.lpstrFile = File;
    Open.nMaxFile = MAX_PATH;
    Open.lpstrDefExt = L"img";
    Open.Flags = OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | (Save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (Save ? GetSaveFileNameW(&Open) : GetOpenFileNameW(&Open)) {
        SetDlgItemTextW(Main, Control, File);
    }
}

static VOID
StartBackup (
    VOID
    )
{
    PDISK Disk;
    PREGION Region;
    WCHAR File[MAX_PATH], Name[200], Text[500], Root[8], FileSystem[16];
    LONGLONG Offset, Length;
    int r;
    BOOLEAN Mounted;

    if (!ComboChoice(IDC_B_SOURCE, &Disk, &Region)) {
        MessageBoxW(Main, L"Choose what to save.", Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    GetDlgItemTextW(Main, IDC_B_FILE, File, MAX_PATH);
    if (File[0] == 0 || File[1] != L':') {
        MessageBoxW(Main, L"Name the image file with its drive and folder (\"Browse\").", Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    RegionName(Disk, Region, Name);
    if (Region != NULL) {
        Offset = Region->Offset;
        Length = Region->Length;
    } else {
        Offset = 0;
        Length = Disk->Size - (Disk->Size % Disk->BytesPerSector);
        if (IsDlgButtonChecked(Main, IDC_B_USED) == BST_CHECKED) {
            LONGLONG End = MEGABYTE;

            for (r = 0; r < Disk->RegionCount; r += 1) {
                if (!IsFree(Disk->Regions[r].Kind) && Disk->Regions[r].Offset + Disk->Regions[r].Length > End) {
                    End = Disk->Regions[r].Offset + Disk->Regions[r].Length;
                }
            }

            if (End < Length) {
                Length = End;
            }
        }
    }

    //
    // An image on the disk it is an image of would be read into itself; a
    // FAT volume holds no file of 4 GB.
    //

    for (r = 0; r < Disk->RegionCount; r += 1) {
        if (Disk->Regions[r].Letter != 0 && Disk->Regions[r].Letter == (WCHAR)towupper(File[0]) &&
            (Region == NULL || Region == &Disk->Regions[r])) {
            MessageBoxW(Main, L"The image file would be on what is being saved. Put it on another disk.", Title, MB_OK | MB_ICONINFORMATION);
            return;
        }
    }

    wsprintfW(Root, L"%c:\\", File[0]);
    if (GetVolumeInformationW(Root, NULL, 0, NULL, NULL, NULL, FileSystem, 16) && FileSystem[0] == L'F' && Length >= 0xFFFFFFFFi64) {
        MessageBoxW(Main, L"The image would be 4 GB or more, and the volume it is to go to is FAT, which holds no file of that size. Choose an NTFS volume.",
                    Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    //
    // What is saved is read from the disk as it is at each moment. A volume
    // of it that Windows has mounted, the one Windows runs from above all,
    // is written to meanwhile: its files are first brought to the disk, and
    // that the image may hold a file system caught in the middle of a change
    // is said. (It was read without either.)
    //

    Mounted = FALSE;
    for (r = 0; r < Disk->RegionCount; r += 1) {
        if (Disk->Regions[r].Volume[0] != 0 && (Region == NULL || Region == &Disk->Regions[r])) {
            HANDLE VolumeHandle = OpenVolume(Disk->Regions[r].Volume, TRUE);

            Mounted = TRUE;
            if (VolumeHandle != INVALID_HANDLE_VALUE) {
                FlushFileBuffers(VolumeHandle);
                CloseHandle(VolumeHandle);
            }
        }
    }

    if (Mounted &&
        !Confirm(L"%s is in use by Windows while it is saved.\n\nWhat programs write to it meanwhile may be in the image half done: "
                 L"Windows checks such a volume when it is first used after a restore. For an exact image, save a disk that Windows does not run from "
                 L"and that no program has files open on.\n\nSave it now?", Name)) {
        return;
    }

    ZeroMemory(&Job, sizeof(Job));
    Job.Kind = JOB_BACKUP;
    Job.DiskNumber = Disk->Number;
    Job.Offset = Offset;
    Job.Length = Length;
    Job.BytesPerSector = Disk->BytesPerSector;
    lstrcpynW(Job.File, File, MAX_PATH);
    wsprintfW(Text, L"Saving %s to %s...", Name, File);
    StartJob(Text);
}

static VOID
StartRestore (
    VOID
    )
{
    PDISK Disk;
    PREGION Region;
    WCHAR File[MAX_PATH], Name[200], Text[500], Size[32], Other[32];
    HANDLE Handle;
    LARGE_INTEGER FileSize;
    LONGLONG Room;
    int r, Volumes;

    GetDlgItemTextW(Main, IDC_R_FILE, File, MAX_PATH);
    if (File[0] == 0) {
        MessageBoxW(Main, L"Name the image file (\"Browse\").", Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (!ComboChoice(IDC_R_TARGET, &Disk, &Region)) {
        MessageBoxW(Main, L"Choose the disk or partition to write the image to.", Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    if ((Region == NULL && Disk->HasSystem) || (Region != NULL && Region->System)) {
        return;
    }

    Handle = CreateFileW(File, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (Handle == INVALID_HANDLE_VALUE || !GetFileSizeEx(Handle, &FileSize)) {
        Failed(L"The image file could not be opened", GetLastError());
        if (Handle != INVALID_HANDLE_VALUE) CloseHandle(Handle);
        return;
    }

    CloseHandle(Handle);
    RegionName(Disk, Region, Name);
    Room = (Region != NULL) ? Region->Length : Disk->Size;
    SizeText(FileSize.QuadPart, Size);
    SizeText(Room, Other);
    if (FileSize.QuadPart == 0 || FileSize.QuadPart > Room) {
        wsprintfW(Text, L"The image is %s and the target holds %s: it does not fit.", Size, Other);
        MessageBoxW(Main, Text, Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    for (r = 0; r < Disk->RegionCount; r += 1) {
        if (Disk->Regions[r].Letter != 0 && Disk->Regions[r].Letter == (WCHAR)towupper(File[0]) && File[1] == L':' &&
            (Region == NULL || Region == &Disk->Regions[r])) {
            MessageBoxW(Main, L"The image file is on what it is to be written to.", Title, MB_OK | MB_ICONINFORMATION);
            return;
        }
    }

    if (!Confirm(L"Write the image %s (%s) onto %s?\n\nEVERYTHING THERE WILL BE LOST.", File, Size, Name)) {
        return;
    }

    //
    // (the volumes of the target are locked and dismounted for the write,
    // and the job has room for eight of them: with more, some would be
    // written under a file system that is mounted)
    //

    for (r = 0, Volumes = 0; r < Disk->RegionCount; r += 1) {
        if (Disk->Regions[r].Volume[0] != 0 && (Region == NULL || Region == &Disk->Regions[r])) {
            Volumes += 1;
        }
    }

    if (Volumes > 8) {
        MessageBoxW(Main, L"The disk has more than eight volumes: write the image onto its partitions one at a time.", Title, MB_OK | MB_ICONINFORMATION);
        return;
    }

    //
    // (the pointers are of the scan: what the job needs is taken before the
    // disk is compared, and nothing of them is used after a FALSE)
    //

    if (!StillAsShown(Disk)) {
        return;
    }

    ZeroMemory(&Job, sizeof(Job));
    Job.Kind = JOB_RESTORE;
    Job.DiskNumber = Disk->Number;
    Job.Offset = (Region != NULL) ? Region->Offset : 0;
    Job.Length = FileSize.QuadPart;
    Job.BytesPerSector = Disk->BytesPerSector;
    lstrcpynW(Job.File, File, MAX_PATH);
    for (r = 0; r < Disk->RegionCount && Job.VolumeCount < 8; r += 1) {
        if (Disk->Regions[r].Volume[0] != 0 && (Region == NULL || Region == &Disk->Regions[r])) {
            lstrcpyW(Job.Volumes[Job.VolumeCount++], Disk->Regions[r].Volume);
        }
    }

    wsprintfW(Text, L"Writing %s onto %s...", File, Name);
    StartJob(Text);
}

//
// The main window.
//

static VOID
ShowPage (
    int Page
    )
{
    const int *Pages[3];
    int p, Index;

    Pages[0] = DiskPage;
    Pages[1] = BackupPage;
    Pages[2] = RestorePage;
    for (p = 0; p < 3; p += 1) {
        for (Index = 0; Pages[p][Index] != 0; Index += 1) {
            ShowWindow(GetDlgItem(Main, Pages[p][Index]), p == Page ? SW_SHOW : SW_HIDE);
        }
    }
}

static HWND
Control (
    const WCHAR *Class,
    const WCHAR *Text,
    DWORD Style,
    int Id
    )
{
    HWND Window = CreateWindowExW((lstrcmpW(Class, L"EDIT") == 0 || lstrcmpW(Class, L"PixpDiskMap") == 0) ? WS_EX_CLIENTEDGE : 0,
                                  Class, Text, WS_CHILD | Style, 0, 0, 10, 10, Main, (HMENU)(INT_PTR)Id, Instance, NULL);

    SendMessageW(Window, WM_SETFONT, (WPARAM)Font, TRUE);
    return Window;
}

static VOID
Place (
    int Id,
    int x,
    int y,
    int Width,
    int Height
    )
{
    MoveWindow(GetDlgItem(Main, Id), x, y, Width, Height, TRUE);
}

static VOID
LayoutWindow (
    VOID
    )
{
    RECT Client;
    int Width, Height, Index, x, Available, MapHeight;
    static const int Buttons[] = { IDC_NEW, IDC_DELETE, IDC_FORMAT, IDC_LETTER, IDC_ACTIVE, IDC_INITIALIZE, IDC_REFRESH };

    GetClientRect(Main, &Client);
    Width = Client.right;
    Height = Client.bottom;
    MoveWindow(Tab, 4, 4, Width - 8, Height - 44, TRUE);
    //
    // The map as high as its disks need, the list below it with the rest; a
    // list of three lines at the least.
    //

    Available = Height - 34 - 44 - 110;
    MapHeight = (DiskCount > 0 ? DiskCount : 1) * ROW_HEIGHT + 10;
    if (MapHeight > Available - 80) {
        MapHeight = Available - 80;
    }

    Place(IDC_MAP, 14, 34, Width - 28, MapHeight);
    Place(IDC_LIST, 14, 34 + MapHeight + 6, Width - 28, Available - MapHeight - 6);
    x = 14;
    for (Index = 0; Index < 7; Index += 1) {
        Place(Buttons[Index], x, Height - 44 - 104, 102, 24);
        x += 106;
    }

    Place(IDC_DETAILS, 14, Height - 44 - 72, Width - 28, 62);

    Place(IDC_B_TEXT1, 20, 44, Width - 40, 48);
    Place(IDC_B_SOURCE, 20, 96, Width - 40, 300);
    Place(IDC_B_USED, 20, 126, Width - 40, 20);
    Place(IDC_B_TEXT2, 20, 160, Width - 40, 16);
    Place(IDC_B_FILE, 20, 178, Width - 40 - 90, 22);
    Place(IDC_B_BROWSE, Width - 20 - 84, 177, 84, 24);
    Place(IDC_B_START, 20, 214, 120, 26);

    Place(IDC_R_TEXT1, 20, 44, Width - 40, 48);
    Place(IDC_R_FILE, 20, 96, Width - 40 - 90, 22);
    Place(IDC_R_BROWSE, Width - 20 - 84, 95, 84, 24);
    Place(IDC_R_TEXT2, 20, 132, Width - 40, 16);
    Place(IDC_R_TARGET, 20, 150, Width - 40, 300);
    Place(IDC_R_START, 20, 186, 120, 26);

    MoveWindow(Progress, 8, Height - 34, 160, 20, TRUE);
    MoveWindow(CancelButton, 174, Height - 36, 70, 24, TRUE);
    MoveWindow(Status, 252, Height - 32, Width - 260, 18, TRUE);
}

static LRESULT CALLBACK
MainProcedure (
    HWND Window,
    UINT Message,
    WPARAM WordParameter,
    LPARAM LongParameter
    )
{
    switch (Message) {
    case WM_CREATE: {
        TCITEMW Item;
        NONCLIENTMETRICSW Metrics;

        Main = Window;
        Metrics.cbSize = sizeof(Metrics);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(Metrics), &Metrics, 0);
        Font = CreateFontIndirectW(&Metrics.lfMessageFont);
        Metrics.lfMessageFont.lfWeight = FW_BOLD;
        BoldFont = CreateFontIndirectW(&Metrics.lfMessageFont);

        Tab = Control(WC_TABCONTROLW, L"", WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP, IDC_TAB);
        ZeroMemory(&Item, sizeof(Item));
        Item.mask = TCIF_TEXT;
        Item.pszText = L"Disks";
        SendMessageW(Tab, TCM_INSERTITEMW, 0, (LPARAM)&Item);
        Item.pszText = L"Backup";
        SendMessageW(Tab, TCM_INSERTITEMW, 1, (LPARAM)&Item);
        Item.pszText = L"Restore";
        SendMessageW(Tab, TCM_INSERTITEMW, 2, (LPARAM)&Item);

        Map = Control(L"PixpDiskMap", L"", WS_VISIBLE | WS_TABSTOP, IDC_MAP);
        List = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                               0, 0, 10, 10, Main, (HMENU)(INT_PTR)IDC_LIST, Instance, NULL);
        SendMessageW(List, WM_SETFONT, (WPARAM)Font, TRUE);
        SendMessageW(List, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT);
        ListColumn(0, L"Disk / partition", 150, FALSE);
        ListColumn(1, L"Type", 100, FALSE);
        ListColumn(2, L"Drive", 44, FALSE);
        ListColumn(3, L"Label", 120, FALSE);
        ListColumn(4, L"File system", 76, FALSE);
        ListColumn(5, L"Size", 76, TRUE);
        ListColumn(6, L"Free", 76, TRUE);
        ListColumn(7, L"Starts at", 76, TRUE);
        ListColumn(8, L"Status", 120, FALSE);
        Details = Control(L"STATIC", L"", WS_VISIBLE | SS_LEFT | SS_NOPREFIX, IDC_DETAILS);
        Control(L"BUTTON", L"&New Partition...", WS_VISIBLE | WS_TABSTOP, IDC_NEW);
        Control(L"BUTTON", L"&Delete", WS_VISIBLE | WS_TABSTOP, IDC_DELETE);
        Control(L"BUTTON", L"&Format...", WS_VISIBLE | WS_TABSTOP, IDC_FORMAT);
        Control(L"BUTTON", L"Drive &Letter...", WS_VISIBLE | WS_TABSTOP, IDC_LETTER);
        Control(L"BUTTON", L"Mark &Active", WS_VISIBLE | WS_TABSTOP, IDC_ACTIVE);
        Control(L"BUTTON", L"&Initialize Disk", WS_VISIBLE | WS_TABSTOP, IDC_INITIALIZE);
        Control(L"BUTTON", L"&Refresh", WS_VISIBLE | WS_TABSTOP, IDC_REFRESH);

        Control(L"STATIC", L"Save a whole disk, or one partition, to an image file: every sector as it is. The file can be written "
                           L"back with the Restore tab, or opened on another machine with Rusty Backup and other programs that read raw images. "
                           L"A volume that is in use is saved as it is at each moment it is read.", SS_LEFT, IDC_B_TEXT1);
        Control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, IDC_B_SOURCE);
        Control(L"BUTTON", L"Of a whole disk, stop at the end of its last partition (a smaller file)", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_B_USED);
        Control(L"STATIC", L"Image file:", SS_LEFT, IDC_B_TEXT2);
        Control(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, IDC_B_FILE);
        Control(L"BUTTON", L"Browse...", WS_TABSTOP, IDC_B_BROWSE);
        Control(L"BUTTON", L"Save Image", WS_TABSTOP, IDC_B_START);
        CheckDlgButton(Window, IDC_B_USED, BST_CHECKED);

        Control(L"STATIC", L"Write an image file onto a disk or a partition, sector by sector. Everything the target held is lost. "
                           L"The disk Windows runs from, and the volume the machine starts from, are not offered as targets.", SS_LEFT, IDC_R_TEXT1);
        Control(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, IDC_R_FILE);
        Control(L"BUTTON", L"Browse...", WS_TABSTOP, IDC_R_BROWSE);
        Control(L"STATIC", L"Write to:", SS_LEFT, IDC_R_TEXT2);
        Control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, IDC_R_TARGET);
        Control(L"BUTTON", L"Write Image", WS_TABSTOP, IDC_R_START);

        Progress = Control(PROGRESS_CLASSW, L"", 0, IDC_PROGRESS);
        CancelButton = Control(L"BUTTON", L"Cancel", 0, IDC_CANCEL);
        Status = Control(L"STATIC", L"", WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
        //
        // The tab control under every other control: it was made first, which
        // put it above them, and each time the window was uncovered it drew
        // its empty page over the map and the buttons (the owner, 2026-12-26:
        // "if anything goes on top of the screen it goes white").
        //

        SetWindowPos(Tab, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        LayoutWindow();
        ShowPage(0);
        Refresh();
        SetFocus(Map);
        return 0;
    }

    case WM_SETFOCUS:
        SetFocus(Map);
        return 0;

    case WM_SIZE:
        LayoutWindow();
        return 0;

    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)LongParameter)->ptMinTrackSize.x = 780;
        ((MINMAXINFO *)LongParameter)->ptMinTrackSize.y = 540;
        return 0;

    case WM_NOTIFY:
        if (((NMHDR *)LongParameter)->idFrom == IDC_TAB && ((NMHDR *)LongParameter)->code == TCN_SELCHANGE) {
            ShowPage((int)SendMessageW(Tab, TCM_GETCURSEL, 0, 0));
        }

        //
        // A line of the list chosen: the same thing chosen in the map.
        //

        if (((NMHDR *)LongParameter)->idFrom == IDC_LIST && ((NMHDR *)LongParameter)->code == LVN_ITEMCHANGED && !ListSync) {
            NMLISTVIEW *Change = (NMLISTVIEW *)LongParameter;

            if ((Change->uChanged & LVIF_STATE) != 0 && (Change->uNewState & LVIS_SELECTED) != 0 && (Change->uOldState & LVIS_SELECTED) == 0) {
                int Disk = HIWORD(Change->lParam), Region = LOWORD(Change->lParam);

                if (Disk < DiskCount) {
                    SelectedDisk = Disk;
                    SelectedRegion = (Region == 0 || Region == 0xFFFF || Region > Disks[Disk].RegionCount) ? -1 : Region - 1;
                    ShowDetails();
                    InvalidateRect(Map, NULL, FALSE);
                }
            }
        }

        return 0;

    case WM_COMMAND:
        switch (LOWORD(WordParameter)) {
        case IDC_NEW:           NewPartition(); break;
        case IDC_DELETE:        DeletePartition(); break;
        case IDC_FORMAT:        FormatPartition(); break;
        case IDC_LETTER:        ChangeLetter(); break;
        case IDC_ACTIVE:        MarkActive(); break;
        case IDC_REFRESH:       Refresh(); break;
        case IDC_B_BROWSE:      Browse(IDC_B_FILE, TRUE); break;
        case IDC_R_BROWSE:      Browse(IDC_R_FILE, FALSE); break;
        case IDC_B_START:       StartBackup(); break;
        case IDC_R_START:       StartRestore(); break;
        case IDC_CANCEL:        InterlockedExchange(&Job.Cancel, 1); SetWindowTextW(Status, L"Cancelling..."); break;
        case IDC_INITIALIZE: {
            PDISK Disk = CurrentDisk();

            if (Disk != NULL && Disk->Style == PARTITION_STYLE_RAW &&
                Confirm(L"Give disk %lu (%s) an empty partition table?\n\nIf it held data in a form Windows does not know, that data is lost.",
                        Disk->Number, Disk->Model)) {
                InitializeDisk(Disk);
                Refresh();
            }

            break;
        }
        }

        return 0;

    //
    // A disk came or went: the window is brought up to date, unless a job
    // runs (its end does that).
    //

    case WM_DEVICECHANGE:
        if (WordParameter == 0x0007 && !IsWindowVisible(Progress)) {       // DBT_DEVNODES_CHANGED
            Refresh();
        }

        return TRUE;

    case WM_JOB_PROGRESS:
        SendMessageW(Progress, PBM_SETPOS, WordParameter, 0);
        return 0;

    case WM_JOB_DONE:
        if (JobThread != NULL) {
            WaitForSingleObject(JobThread, 5000);
            CloseHandle(JobThread);
            JobThread = NULL;
        }

        SetBusy(FALSE, NULL);
        //
        // (a backup changes nothing: the lists stay as they are, with what
        // was chosen still chosen)
        //

        if (Job.Kind != JOB_BACKUP) {
            Sleep(1000);
            Refresh();
        }

        MessageBoxW(Window, Job.Result, Title, MB_OK | (WordParameter ? MB_ICONINFORMATION : MB_ICONERROR));
        return 0;

    case WM_CLOSE:
        if (JobThread != NULL) {
            MessageBoxW(Window, L"Work is in progress. Cancel it first, or wait for it.", Title, MB_OK | MB_ICONINFORMATION);
            return 0;
        }

        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(Window, Message, WordParameter, LongParameter);
}

static int
MakeShortcuts (
    VOID
    )

/*++

Routine Description:

    "PiXP Disk Management" in the folder "PiXP Apps" of All Programs and in
    Administrative Tools, of all users. The entries of the name the program
    had until 2026-12-26, "Disks", are taken away.

--*/

{
    static const int Folders[] = { CSIDL_COMMON_PROGRAMS, CSIDL_COMMON_ADMINTOOLS };
    IShellLinkW *Link = NULL;
    IPersistFile *File = NULL;
    WCHAR Program[MAX_PATH];
    WCHAR Folder[MAX_PATH];
    WCHAR Old[MAX_PATH];
    HRESULT Result;
    int Index;

    GetModuleFileNameW(NULL, Program, MAX_PATH);
    CoInitialize(NULL);
    Result = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (VOID **)&Link);
    if (SUCCEEDED(Result)) {
        IShellLinkW_SetPath(Link, Program);
        IShellLinkW_SetIconLocation(Link, Program, 0);
        IShellLinkW_SetDescription(Link, L"Disks and partitions; save a disk to an image file and write one back");
        Result = IShellLinkW_QueryInterface(Link, &IID_IPersistFile, (VOID **)&File);
        if (SUCCEEDED(Result)) {
            for (Index = 0; Index < 2; Index += 1) {
                if (SHGetSpecialFolderPathW(NULL, Folder, Folders[Index], TRUE)) {
                    lstrcpyW(Old, Folder);
                    lstrcatW(Old, L"\\Disks.lnk");
                    DeleteFileW(Old);
                    if (Index == 0) {
                        lstrcatW(Folder, L"\\PiXP Apps");
                        CreateDirectoryW(Folder, NULL);
                    }

                    lstrcatW(Folder, L"\\PiXP Disk Management.lnk");
                    IPersistFile_Save(File, Folder, TRUE);
                }
            }

            IPersistFile_Release(File);
        }

        IShellLinkW_Release(Link);
    }

    CoUninitialize();
    return SUCCEEDED(Result) ? 0 : 1;
}

int WINAPI
WinMain (
    HINSTANCE ThisInstance,
    HINSTANCE Previous,
    LPSTR CommandLine,
    int Show
    )
{
    WNDCLASSW Class;
    INITCOMMONCONTROLSEX Controls;
    MSG Message;
    HWND Window;

    UNREFERENCED_PARAMETER(Previous);
    Instance = ThisInstance;
    if (strstr(CommandLine, "/shortcut") != NULL) {
        return MakeShortcuts();
    }

    Controls.dwSize = sizeof(Controls);
    Controls.dwICC = ICC_TAB_CLASSES | ICC_PROGRESS_CLASS | ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&Controls);

    ZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = MapProcedure;
    Class.hInstance = Instance;
    Class.hCursor = LoadCursor(NULL, IDC_ARROW);
    Class.lpszClassName = L"PixpDiskMap";
    RegisterClassW(&Class);

    Class.lpfnWndProc = MainProcedure;
    Class.hIcon = LoadIconW(Instance, MAKEINTRESOURCEW(IDI_DISKS));
    Class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    Class.lpszClassName = L"PixpDisks";
    RegisterClassW(&Class);

    Window = CreateWindowExW(0, L"PixpDisks", Title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 880, 660,
                             NULL, NULL, Instance, NULL);
    if (Window == NULL) {
        return 1;
    }

    ShowWindow(Window, Show);
    UpdateWindow(Window);
    while (GetMessageW(&Message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(Window, &Message)) {
            TranslateMessage(&Message);
            DispatchMessageW(&Message);
        }
    }

    return 0;
}
