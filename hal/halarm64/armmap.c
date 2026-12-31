/*++

Module Name:

    armmap.c

Abstract:

    Map registers of the ARM HALs: buffers a bus master reaches, for the
    pages of a transfer it does not reach, and for a transfer of a bus master
    without scatter/gather whose pages do not follow each other.

    A register is a page of one pool of contiguous memory that every bus
    master of the machine reaches (below the gigabyte of the VideoCore's bus
    on a Raspberry Pi, below 4 GB on another machine). The pool is made when the first adapter that may need
    it is made (HalpMapAdapter) and is never freed. A driver gets a run of
    registers that follow each other: with its adapter channel
    (HalAllocateAdapterChannel, the base it is called with), or with its
    scatter/gather list (armdma.c), and waits for them when the pool has
    none (HalpMapAllocateOrWait, in the order of asking).

    IoMapTransfer maps a page the device reaches as it always did, by its
    own address, and takes a register for one it does not reach: a write is
    copied into the register there, a read is copied out of it by
    IoFlushAdapterBuffers. An adapter that reaches all memory of the machine
    it runs on, and has scatter/gather, gets no registers and is not seen
    here at all: that is every adapter of every machine the port ran on
    before this file existed, but for one with more memory than its devices
    reach (a Pi 4 with more than a gigabyte and a device of the VideoCore's
    bus; a machine with memory above 4 GB and a device of 32 bits).

    The load option DMABOUNCE makes every page of an adapter with a limit
    go through a register, DMABOUNCE=ALL every page of every adapter, to
    run this in an emulator, where no memory is out of reach. Not for a
    board: a miniport that moves part of a transfer by itself through the
    buffer's own address (bcmemmc on the SDHOST) loses that part to the copy
    at the end.

    This file is the same in hal\halarm and hal\halarm64.

Environment:

    Kernel mode

--*/

#include "halp.h"

//
// The pool: at most this many pages, and at most this many for one channel
// or one list (transfers of 256 KB).
//

#define HALP_MAP_POOL_PAGES     512
#define HALP_MAP_POOL_LEAST     32
#define HALP_MAP_CHANNEL_PAGES  65

typedef struct _HALP_MAP_REGISTER {
    PMDL Mdl;                   // the MDL of the piece this page stands for; NULL: none
    PUCHAR Va;                  // the piece's address, in the MDL's own terms
    ULONG Bytes;                // and its length, within the page
    ULONG Run;                  // in the first register of a run: the registers of the run
} HALP_MAP_REGISTER, *PHALP_MAP_REGISTER;

static PHALP_MAP_REGISTER HalpMapRegisters;
static PUCHAR HalpMapBuffer;
static PHYSICAL_ADDRESS HalpMapPhysical;
static ULONG HalpMapPages;
static RTL_BITMAP HalpMapBitmap;
static ULONG HalpMapBits[(HALP_MAP_POOL_PAGES + 31) / 32];
static KSPIN_LOCK HalpMapLock;
static LIST_ENTRY HalpMapWaiters;
static PFN_NUMBER HalpMapHighestPage;
static BOOLEAN HalpMapKnown;
static BOOLEAN HalpMapTest;
static BOOLEAN HalpMapTestAll;

static VOID
HalpMapLearn(
    VOID
    )

/*++

Routine Description:

    This function finds out, once, the highest page of the machine's memory
    and whether the load options ask for the test.

--*/

{
    PPHYSICAL_MEMORY_RANGE Ranges;
    RTL_QUERY_REGISTRY_TABLE Table[2];
    UNICODE_STRING Options;
    PFN_NUMBER Highest = 0;
    PFN_NUMBER Last;
    ULONG Index;
    ULONG Length;

    if (HalpMapKnown) {
        return;
    }

    Ranges = MmGetPhysicalMemoryRanges();
    if (Ranges != NULL) {
        for (Index = 0; Ranges[Index].NumberOfBytes.QuadPart != 0; Index += 1) {
            Last = (PFN_NUMBER)((Ranges[Index].BaseAddress.QuadPart +
                                 Ranges[Index].NumberOfBytes.QuadPart - 1) >> PAGE_SHIFT);
            if (Last > Highest) {
                Highest = Last;
            }
        }

        ExFreePool(Ranges);

    } else {

        //
        // (not known: as if there were memory everywhere)
        //

        Highest = (PFN_NUMBER)-1;
    }

    RtlZeroMemory(Table, sizeof(Table));
    RtlInitUnicodeString(&Options, NULL);
    Table[0].Flags = RTL_QUERY_REGISTRY_DIRECT;
    Table[0].Name = L"SystemStartOptions";
    Table[0].EntryContext = &Options;
    if (NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_CONTROL, L"", Table, NULL, NULL)) &&
        Options.Buffer != NULL) {

        Length = Options.Length / sizeof(WCHAR);
        for (Index = 0; Index + 9 <= Length; Index += 1) {
            if (_wcsnicmp(&Options.Buffer[Index], L"DMABOUNCE", 9) == 0) {
                HalpMapTest = TRUE;
                if (Index + 13 <= Length && _wcsnicmp(&Options.Buffer[Index + 9], L"=ALL", 4) == 0) {
                    HalpMapTestAll = TRUE;
                }

                break;
            }
        }

        ExFreePool(Options.Buffer);
    }

    HalpMapHighestPage = Highest;
    HalpMapKnown = TRUE;
}

static BOOLEAN
HalpMapCreatePool(
    VOID
    )

/*++

Routine Description:

    This function makes the pool, if it is not made: contiguous memory
    every bus master of the machine reaches (HalpMapAllocatePool,
    jxhwsup.c), cached as any memory of a transfer is, and swept as a
    driver sweeps the buffer of a transfer where the devices see nothing of
    the processor's caches (HalpMapSweep). The SCSI port driver of a 64-bit
    system maps these pages once more, for a miniport that moves bytes by
    itself, and its view is a cached one too.

Return Value:

    TRUE if there is a pool.

--*/

{
    PHALP_MAP_REGISTER Registers;
    PUCHAR Buffer = NULL;
    ULONG Pages;
    KIRQL OldIrql;
    BOOLEAN Mine = FALSE;

    if (HalpMapRegisters != NULL) {
        return TRUE;
    }

    for (Pages = HALP_MAP_POOL_PAGES; Pages >= HALP_MAP_POOL_LEAST; Pages /= 2) {
        Buffer = HalpMapAllocatePool(Pages * PAGE_SIZE);
        if (Buffer != NULL) {
            break;
        }
    }

    if (Buffer == NULL) {
        return FALSE;
    }

    Registers = ExAllocatePoolWithTag(NonPagedPool, Pages * sizeof(HALP_MAP_REGISTER), 'pMlH');
    if (Registers == NULL) {
        MmFreeContiguousMemory(Buffer);
        return FALSE;
    }

    RtlZeroMemory(Registers, Pages * sizeof(HALP_MAP_REGISTER));

    KeAcquireSpinLock(&HalpMapLock, &OldIrql);
    if (HalpMapRegisters == NULL) {
        RtlInitializeBitMap(&HalpMapBitmap, HalpMapBits, Pages);
        RtlClearAllBits(&HalpMapBitmap);
        InitializeListHead(&HalpMapWaiters);
        HalpMapBuffer = Buffer;
        HalpMapPhysical = MmGetPhysicalAddress(Buffer);
        HalpMapPages = Pages;
        HalpMapRegisters = Registers;
        Mine = TRUE;
    }

    KeReleaseSpinLock(&HalpMapLock, OldIrql);

    if (!Mine) {

        //
        // (two adapters made at once: the other one's pool is the pool)
        //

        ExFreePool(Registers);
        MmFreeContiguousMemory(Buffer);
    }

    return TRUE;
}

VOID
HalpMapAdapter(
    IN PADAPTER_OBJECT AdapterObject,
    IN PFN_NUMBER LimitPage
    )

/*++

Routine Description:

    This function tells a new adapter whether its transfers may need map
    registers: the device does not reach all memory of this machine, or it
    cannot take a transfer in pieces. The pool is made for the first of
    these, but not for one that only has no scatter/gather: the drivers of
    the Raspberry Pi make such adapters for their common buffers alone, and
    the pool for them is made by the first channel they allocate
    (HalpMapChannel).

Arguments:

    AdapterObject - Supplies the adapter, with its bus base and its
        ScatterGather set.

    LimitPage - Supplies the highest page the device reaches.

--*/

{
    HalpMapLearn();

    AdapterObject->MapLimitPage = LimitPage;
    AdapterObject->MapLimited = FALSE;
    AdapterObject->MapAlways = FALSE;

    if (HalpMapHighestPage > LimitPage) {
        AdapterObject->MapLimited = TRUE;
    }

    if (HalpMapTest && (HalpMapTestAll || LimitPage != (PFN_NUMBER)-1)) {
        AdapterObject->MapLimited = TRUE;
        AdapterObject->MapAlways = TRUE;
    }

    if (AdapterObject->MapLimited) {
        if (!HalpMapCreatePool()) {

            //
            // No memory for the pool: the adapter is what it was without
            // this file.
            //

            AdapterObject->MapLimited = FALSE;
            AdapterObject->MapAlways = FALSE;
        }
    }

    if (AdapterObject->MapLimited && AdapterObject->MapRegistersPerChannel > HALP_MAP_CHANNEL_PAGES) {
        AdapterObject->MapRegistersPerChannel = HALP_MAP_CHANNEL_PAGES;
    }

    if (AdapterObject->MapLimited && AdapterObject->MapRegistersPerChannel > HalpMapPages / 4) {
        AdapterObject->MapRegistersPerChannel = HalpMapPages / 4;
    }
}

BOOLEAN
HalpMapChannel(
    IN PADAPTER_OBJECT AdapterObject,
    IN ULONG Count
    )

/*++

Routine Description:

    This function tells whether a channel of this adapter is allocated with
    a run of Count map registers. An adapter without scatter/gather gets its
    pool here, at its first channel, if there is memory for one then.

--*/

{
    if (Count == 0) {
        return FALSE;
    }

    if (!AdapterObject->MapLimited) {
        if (AdapterObject->ScatterGather || !HalpMapCreatePool()) {
            return FALSE;
        }
    }

    //
    // (more than the pool ever has: without registers, as before, rather
    // than a wait that does not end)
    //

    return (BOOLEAN)(Count <= HalpMapPages);
}

BOOLEAN
HalpMapIsRegister(
    IN PVOID Base
    )
{
    return (BOOLEAN)(HalpMapRegisters != NULL &&
                     (PHALP_MAP_REGISTER)Base >= HalpMapRegisters &&
                     (PHALP_MAP_REGISTER)Base < HalpMapRegisters + HalpMapPages);
}

static PVOID
HalpMapTake(
    IN ULONG Count
    )

/*++

Routine Description:

    This function takes a run of registers out of the pool. The pool's lock
    is held.

--*/

{
    PHALP_MAP_REGISTER Base;
    ULONG First;
    ULONG Index;

    First = RtlFindClearBitsAndSet(&HalpMapBitmap, Count, 0);
    if (First == (ULONG)-1) {
        return NULL;
    }

    Base = &HalpMapRegisters[First];
    for (Index = 0; Index < Count; Index += 1) {
        Base[Index].Mdl = NULL;
        Base[Index].Run = 0;
    }

    Base->Run = Count;
    return Base;
}

PVOID
HalpMapAllocate(
    IN ULONG Count
    )

/*++

Routine Description:

    This function takes a run of registers if the pool has one now and
    nobody waits (the crash dump's registers).

--*/

{
    PVOID Base = NULL;
    KIRQL OldIrql;

    if (HalpMapRegisters == NULL || Count == 0 || Count > HalpMapPages) {
        return NULL;
    }

    KeAcquireSpinLock(&HalpMapLock, &OldIrql);
    if (IsListEmpty(&HalpMapWaiters)) {
        Base = HalpMapTake(Count);
    }

    KeReleaseSpinLock(&HalpMapLock, OldIrql);
    return Base;
}

PVOID
HalpMapAllocateOrWait(
    IN PHALP_MAP_WAIT Wait
    )

/*++

Routine Description:

    This function takes a run of Wait->Count registers, or, if the pool has
    none or others wait already, queues the request: Wait->Granted is then
    called with the run, at DISPATCH_LEVEL, when registers are freed.

Return Value:

    The base of the run, or NULL if the request waits.

--*/

{
    PVOID Base = NULL;
    KIRQL OldIrql;

    KeAcquireSpinLock(&HalpMapLock, &OldIrql);
    if (IsListEmpty(&HalpMapWaiters)) {
        Base = HalpMapTake(Wait->Count);
    }

    if (Base == NULL) {
        InsertTailList(&HalpMapWaiters, &Wait->Entry);
    }

    KeReleaseSpinLock(&HalpMapLock, OldIrql);
    return Base;
}

VOID
HalpMapFree(
    IN PVOID Base
    )

/*++

Routine Description:

    This function gives a run of registers back, and gives registers to
    those who wait, the first first.

--*/

{
    PHALP_MAP_REGISTER First = (PHALP_MAP_REGISTER)Base;
    PHALP_MAP_WAIT Wait;
    PVOID Granted;
    KIRQL OldIrql;

    if (!HalpMapIsRegister(Base) || First->Run == 0) {
        return;
    }

    KeAcquireSpinLock(&HalpMapLock, &OldIrql);
    RtlClearBits(&HalpMapBitmap, (ULONG)(First - HalpMapRegisters), First->Run);
    First->Run = 0;

    while (!IsListEmpty(&HalpMapWaiters)) {
        Wait = CONTAINING_RECORD(HalpMapWaiters.Flink, HALP_MAP_WAIT, Entry);
        Granted = HalpMapTake(Wait->Count);
        if (Granted == NULL) {
            break;
        }

        RemoveEntryList(&Wait->Entry);

        //
        // (the lock's level is DISPATCH_LEVEL: the level the request's
        // routine is to be called at)
        //

        KeReleaseSpinLockFromDpcLevel(&HalpMapLock);
        Wait->Granted(Wait, Granted);
        KeAcquireSpinLockAtDpcLevel(&HalpMapLock);
    }

    KeReleaseSpinLock(&HalpMapLock, OldIrql);
}

static PUCHAR
HalpMapSystemAddress(
    IN PMDL Mdl,
    IN PUCHAR Va
    )

/*++

Routine Description:

    This function returns the system's address of a byte of an MDL's buffer.

--*/

{
    PUCHAR System = MmGetSystemAddressForMdlSafe(Mdl, HighPagePriority);

    if (System == NULL) {

        //
        // (as the x86 HAL: there is no way to move the bytes, and none to
        // refuse the transfer)
        //

        KeBugCheckEx(HAL_MEMORY_ALLOCATION, PAGE_SIZE, 0xEF02, (ULONG_PTR)Mdl, (ULONG_PTR)Va);
    }

    return System + (Va - (PUCHAR)MmGetMdlVirtualAddress(Mdl));
}

BOOLEAN
HalpMapPageHigh(
    IN PADAPTER_OBJECT AdapterObject,
    IN PFN_NUMBER Page
    )

/*++

Routine Description:

    This function tells whether a page goes through a register: the device
    does not reach it (or the test is on).

--*/

{
    if (AdapterObject == NULL || !AdapterObject->MapLimited) {
        return FALSE;
    }

    return (BOOLEAN)(AdapterObject->MapAlways || Page > AdapterObject->MapLimitPage);
}

BOOLEAN
HalpMapBounce(
    IN PADAPTER_OBJECT AdapterObject,
    IN PMDL Mdl,
    IN PVOID Base,
    IN PVOID CurrentVa,
    IN OUT PULONG Length,
    IN BOOLEAN WriteToDevice,
    IN BOOLEAN Whole,
    OUT PPHYSICAL_ADDRESS Physical
    )

/*++

Routine Description:

    This function maps the start of a transfer to registers of the run at
    Base: one page of it, or, for a device that takes its transfer in one
    piece, all of it that the run holds. A write is copied there.

Arguments:

    Whole - Supplies TRUE for a device without scatter/gather.

    Length - Supplies the length of the transfer and returns the length
        mapped.

    Physical - Returns the physical address of the bytes in the pool.

Return Value:

    FALSE if the run has no registers free: the caller's fault (more pieces
    mapped than registers allocated), which nothing here can mend.

--*/

{
    PHALP_MAP_REGISTER Run = (PHALP_MAP_REGISTER)Base;
    PUCHAR Va = (PUCHAR)CurrentVa;
    PUCHAR Buffer;
    ULONG Offset = BYTE_OFFSET(CurrentVa);
    ULONG Bytes;
    ULONG Pages;
    ULONG First;
    ULONG Index;
    ULONG Part;

    Bytes = PAGE_SIZE - Offset;
    if (Bytes > *Length) {
        Bytes = *Length;
    }

    Pages = 1;
    if (Whole) {
        Bytes = *Length;
        Pages = ADDRESS_AND_SIZE_TO_SPAN_PAGES(CurrentVa, Bytes);
        if (Pages > Run->Run) {
            Pages = Run->Run;
            Bytes = Pages * PAGE_SIZE - Offset;
        }
    }

    //
    // Registers of the run that stand for nothing, Pages of them in a row.
    // (A run is its driver's own: no lock.)
    //

    for (First = 0; First + Pages <= Run->Run; First += 1) {
        for (Index = 0; Index < Pages && Run[First + Index].Mdl == NULL; Index += 1) {
        }

        if (Index == Pages) {
            break;
        }
    }

    if (First + Pages > Run->Run) {
        return FALSE;
    }

    Buffer = HalpMapBuffer + (ULONG)(&Run[First] - HalpMapRegisters) * PAGE_SIZE + Offset;
    if (WriteToDevice) {
        RtlCopyMemory(Buffer, HalpMapSystemAddress(Mdl, Va), Bytes);
    }

    //
    // (What a write put there reaches the memory, and nothing of the caches
    // is written over what a read puts there.)
    //

    HalpMapSweep(Buffer, Bytes);

    Physical->QuadPart = HalpMapPhysical.QuadPart + (Buffer - HalpMapBuffer);

    Part = PAGE_SIZE - Offset;
    for (Index = 0; Index < Pages; Index += 1) {
        if (Part > Bytes) {
            Part = Bytes;
        }

        Run[First + Index].Va = Va;
        Run[First + Index].Bytes = Part;
        Run[First + Index].Mdl = Mdl;
        Va += Part;
        Bytes -= Part;
        Part = PAGE_SIZE;
    }

    *Length = (ULONG)(Va - (PUCHAR)CurrentVa);
    return TRUE;
}

VOID
HalpMapFlush(
    IN PVOID Base,
    IN PMDL Mdl OPTIONAL,
    IN PVOID CurrentVa,
    IN ULONG Length,
    IN BOOLEAN WriteToDevice
    )

/*++

Routine Description:

    This function ends the use of the registers of a run that stand for
    bytes of a transfer: what the device read into them is copied to the
    transfer's own pages, and the registers stand for nothing again.

Arguments:

    Mdl - Supplies the MDL of the transfer, or NULL for every piece the run
        stands for, of whatever MDL (a scatter/gather list's run, whose
        transfer may be a chain of MDLs).

    CurrentVa, Length - Supply the bytes of the transfer, with an MDL.

--*/

{
    PHALP_MAP_REGISTER Run = (PHALP_MAP_REGISTER)Base;
    PUCHAR Start = (PUCHAR)CurrentVa;
    PUCHAR From;
    PUCHAR To;
    PUCHAR Buffer;
    ULONG Index;

    for (Index = 0; Index < Run->Run; Index += 1) {
        if (Run[Index].Mdl == NULL) {
            continue;
        }

        From = Run[Index].Va;
        To = From + Run[Index].Bytes;
        if (Mdl != NULL) {
            if (Run[Index].Mdl != Mdl || To <= Start || From >= Start + Length) {
                continue;
            }

            if (From < Start) {
                From = Start;
            }

            if (To > Start + Length) {
                To = Start + Length;
            }
        }

        if (!WriteToDevice) {
            Buffer = HalpMapBuffer + (ULONG)(&Run[Index] - HalpMapRegisters) * PAGE_SIZE + BYTE_OFFSET(From);

            //
            // (what the processor fetched of it while the device wrote is
            // dropped first)
            //

            HalpMapSweep(Buffer, (ULONG)(To - From));
            RtlCopyMemory(HalpMapSystemAddress(Run[Index].Mdl, From), Buffer, (ULONG)(To - From));
        }

        Run[Index].Mdl = NULL;
    }
}

ULONG
HalpMapCount(
    IN PADAPTER_OBJECT AdapterObject,
    IN PMDL Mdl,
    IN PVOID CurrentVa,
    IN ULONG Length
    )

/*++

Routine Description:

    This function counts the pages of a transfer (through the MDLs of the
    chain it starts in) that go through a register.

--*/

{
    PPFN_NUMBER Page;
    PUCHAR Va = (PUCHAR)CurrentVa;
    ULONG Count = 0;
    ULONG Run;
    ULONG Pages;

    if (AdapterObject == NULL || !AdapterObject->MapLimited) {
        return 0;
    }

    while (Length != 0 && Mdl != NULL) {
        Run = (ULONG)(((PUCHAR)MmGetMdlVirtualAddress(Mdl) + MmGetMdlByteCount(Mdl)) - Va);
        if (Run > Length) {
            Run = Length;
        }

        if (Run != 0) {
            Page = (PPFN_NUMBER)(Mdl + 1) +
                   (((ULONG_PTR)Va - (ULONG_PTR)PAGE_ALIGN(Mdl->StartVa)) >> PAGE_SHIFT);

            for (Pages = ADDRESS_AND_SIZE_TO_SPAN_PAGES(Va, Run); Pages != 0; Pages -= 1) {
                if (HalpMapPageHigh(AdapterObject, *Page)) {
                    Count += 1;
                }

                Page += 1;
            }
        }

        Length -= Run;
        Mdl = Mdl->Next;
        if (Mdl != NULL) {
            Va = (PUCHAR)MmGetMdlVirtualAddress(Mdl);
        }
    }

    return Count;
}
