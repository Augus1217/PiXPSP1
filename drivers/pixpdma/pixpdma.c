/*++

Module Name:

    pixpdma.c

Abstract:

    A test driver for the HAL's adapter objects and map registers
    (hal\halarm*\armmap.c): sc create pixpdma type= kernel binPath= ...;
    sc start pixpdma. It never stays loaded (the start "fails"); what it
    found is the value Result of its service key, a line for each test,
    and the value Failed, the number of tests that failed.

    It makes an adapter as a driver of a bus master of 32 bits on the
    Internal bus does, and for a transfer of a few pages maps it
    (IoAllocateAdapterChannel, IoMapTransfer), plays the device at the
    addresses it was given (it reads or writes the memory at those
    addresses itself, through a view of its own), and ends the transfer
    (IoFlushAdapterBuffers, IoFreeMapRegisters): once as a write to the
    device and once as a read, with scatter/gather and without. Then it
    takes registers until a request has to wait, and frees some to see the
    request get them.

    On a machine whose memory every device reaches, nothing goes through a
    register unless the system was started with the load option DMABOUNCE.
    The lines say whether the pieces of a transfer were the transfer's own
    pages or others. Not part of any installation.

--*/

#include <ntddk.h>
#include <stdio.h>

#define TEST_PAGES      5
#define TEST_OFFSET     0x134
#define TEST_LENGTH     (4 * PAGE_SIZE + 0x21C)
#define TEST_PIECES     16
#define TEST_RUNS       24

typedef struct _TEST {
    PADAPTER_OBJECT Adapter;
    PMDL Mdl;
    PUCHAR Va;
    ULONG Length;
    BOOLEAN Write;
    BOOLEAN Called;
    BOOLEAN Good;
    ULONG Pieces;
    ULONG Own;
    ULONG Registers;
    PVOID Base;
    ULONG BusBase;
} TEST, *PTEST;

static WCHAR Result[2048];
static ULONG ResultLength;
static ULONG Failed;
static PVOID Bases[TEST_RUNS];
static ULONG BaseCount;

static VOID
Line(
    IN BOOLEAN Good,
    IN PWCHAR Text,
    IN ULONG A,
    IN ULONG B,
    IN ULONG C
    )
{
    WCHAR One[160];
    ULONG Length;

    if (!Good) {
        Failed += 1;
    }

    swprintf(One, L"%s: %s (%lu, %lu, %lu)", Good ? L"ok" : L"FAILED", Text, A, B, C);
    Length = (ULONG)wcslen(One) + 1;
    if (ResultLength + Length + 1 <= sizeof(Result) / sizeof(WCHAR)) {
        RtlCopyMemory(&Result[ResultLength], One, Length * sizeof(WCHAR));
        ResultLength += Length;
        Result[ResultLength] = 0;
    }
}

static UCHAR
Pattern(
    IN ULONG Index,
    IN ULONG Seed
    )
{
    return (UCHAR)((Index * 7 + (Index >> 8) * 13 + Seed) ^ 0x5A);
}

static IO_ALLOCATION_ACTION
TransferRoutine(
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp,
    IN PVOID MapRegisterBase,
    IN PVOID Context
    )

/*++

Routine Description:

    The transfer of a test, with the adapter's channel: mapped piece by
    piece, the device played at each piece's address, and ended.

--*/

{
    PTEST Test = (PTEST)Context;
    PHYSICAL_ADDRESS Logical;
    PHYSICAL_ADDRESS Physical;
    PHYSICAL_ADDRESS Own;
    PUCHAR Va = Test->Va;
    PUCHAR View;
    ULONG Left = Test->Length;
    ULONG Done = 0;
    ULONG Length;
    ULONG Index;

    Test->Called = TRUE;
    Test->Good = TRUE;
    while (Left != 0 && Test->Pieces < TEST_PIECES) {
        Length = Left;
        Logical = IoMapTransfer(Test->Adapter, Test->Mdl, MapRegisterBase, Va, &Length, Test->Write);
        if (Length == 0 || Length > Left) {
            Test->Good = FALSE;
            break;
        }

        //
        // The device: it sees memory at the address it was given, less the
        // base of its bus.
        //

        Physical.QuadPart = Logical.QuadPart;
        if (Test->BusBase != 0 && (Physical.LowPart & Test->BusBase) == Test->BusBase) {
            Physical.LowPart &= ~Test->BusBase;
        }

        Own = MmGetPhysicalAddress(Va);
        if (Own.QuadPart == Physical.QuadPart) {
            Test->Own += 1;
        }

        View = MmMapIoSpace(Physical, Length, MmCached);
        if (View == NULL) {
            Test->Good = FALSE;
            break;
        }

        for (Index = 0; Index < Length; Index += 1) {
            if (Test->Write) {
                if (View[Index] != Pattern(Done + Index, 1)) {
                    Test->Good = FALSE;
                }

            } else {
                View[Index] = Pattern(Done + Index, 2);
            }
        }

        MmUnmapIoSpace(View, Length);
        Test->Pieces += 1;
        Va += Length;
        Done += Length;
        Left -= Length;
    }

    if (Left != 0) {
        Test->Good = FALSE;
    }

    IoFlushAdapterBuffers(Test->Adapter, Test->Mdl, MapRegisterBase, Test->Va, Test->Length, Test->Write);
    IoFreeMapRegisters(Test->Adapter, MapRegisterBase, Test->Registers);
    return DeallocateObjectKeepRegisters;
}

static IO_ALLOCATION_ACTION
KeepRoutine(
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp,
    IN PVOID MapRegisterBase,
    IN PVOID Context
    )
{
    if (BaseCount < TEST_RUNS) {
        Bases[BaseCount] = MapRegisterBase;
        BaseCount += 1;
    }

    return DeallocateObjectKeepRegisters;
}

static VOID
Transfers(
    IN PDEVICE_OBJECT DeviceObject,
    IN BOOLEAN ScatterGather,
    IN ULONG BusBase
    )
{
    DEVICE_DESCRIPTION Description;
    PADAPTER_OBJECT Adapter;
    TEST Test;
    PUCHAR Memory;
    PUCHAR Buffer;
    PMDL Mdl;
    ULONG Registers;
    ULONG Index;
    ULONG Pass;
    KIRQL OldIrql;
    NTSTATUS Status;
    BOOLEAN Good;

    RtlZeroMemory(&Description, sizeof(Description));
    Description.Version = DEVICE_DESCRIPTION_VERSION;
    Description.Master = TRUE;
    Description.ScatterGather = ScatterGather;
    Description.Dma32BitAddresses = TRUE;
    Description.InterfaceType = Internal;
    Description.MaximumLength = 0x10000;
    Adapter = HalGetAdapter(&Description, &Registers);
    Line((BOOLEAN)(Adapter != NULL), L"an adapter (scatter/gather, registers of a channel)", ScatterGather, Registers, 0);
    if (Adapter == NULL) {
        return;
    }

    Memory = ExAllocatePoolWithTag(NonPagedPool, (TEST_PAGES + 1) * PAGE_SIZE, 'tmdP');
    if (Memory == NULL) {
        Line(FALSE, L"memory", 0, 0, 0);
        return;
    }

    Buffer = (PUCHAR)PAGE_ALIGN(Memory + PAGE_SIZE - 1) + TEST_OFFSET;
    Mdl = IoAllocateMdl(Buffer, TEST_LENGTH, FALSE, FALSE, NULL);
    if (Mdl == NULL) {
        Line(FALSE, L"an MDL", 0, 0, 0);
        ExFreePool(Memory);
        return;
    }

    MmBuildMdlForNonPagedPool(Mdl);
    for (Pass = 0; Pass < 2; Pass += 1) {
        RtlZeroMemory(&Test, sizeof(Test));
        Test.Adapter = Adapter;
        Test.Mdl = Mdl;
        Test.Va = Buffer;
        Test.Length = TEST_LENGTH;
        Test.Write = (BOOLEAN)(Pass == 0);
        Test.Registers = ADDRESS_AND_SIZE_TO_SPAN_PAGES(Buffer, TEST_LENGTH);
        Test.BusBase = BusBase;
        for (Index = 0; Index < TEST_LENGTH; Index += 1) {
            Buffer[Index] = Test.Write ? Pattern(Index, 1) : 0xEE;
        }

        KeFlushIoBuffers(Mdl, (BOOLEAN)!Test.Write, TRUE);
        KeRaiseIrql(DISPATCH_LEVEL, &OldIrql);
        Status = IoAllocateAdapterChannel(Adapter, DeviceObject, Test.Registers, TransferRoutine, &Test);
        KeLowerIrql(OldIrql);
        Good = (BOOLEAN)(NT_SUCCESS(Status) && Test.Called && Test.Good);
        if (Good && !Test.Write) {
            for (Index = 0; Index < TEST_LENGTH; Index += 1) {
                if (Buffer[Index] != Pattern(Index, 2)) {
                    Good = FALSE;
                    break;
                }
            }

            //
            // (and nothing before or behind the transfer was touched)
            //

            if (Buffer[-1] != 0 || Buffer[TEST_LENGTH] != 0) {
                Good = FALSE;
            }
        }

        if (Test.Write) {
            Buffer[-1] = 0;
            Buffer[TEST_LENGTH] = 0;
        }

        Line(Good,
             Test.Write ? L"a write to the device (pieces, of them the transfer's own pages, called)" :
                          L"a read from the device (pieces, of them the transfer's own pages, called)",
             Test.Pieces, Test.Own, Test.Called);

        if (!ScatterGather) {
            Line((BOOLEAN)(Test.Pieces == 1), L"without scatter/gather: one piece", Test.Pieces, Test.Own, 0);
        }
    }

    IoFreeMdl(Mdl);
    ExFreePool(Memory);

    //
    // Registers until a request waits (on a machine where the adapter gets
    // none, no request ever waits: the routine is called each time).
    //

    if (ScatterGather) {
        BaseCount = 0;
        KeRaiseIrql(DISPATCH_LEVEL, &OldIrql);
        for (Index = 0; Index < TEST_RUNS; Index += 1) {
            Pass = BaseCount;
            Status = IoAllocateAdapterChannel(Adapter, DeviceObject, Registers, KeepRoutine, NULL);
            if (!NT_SUCCESS(Status) || BaseCount == Pass) {
                break;
            }
        }

        Pass = BaseCount;
        if (Index < TEST_RUNS && NT_SUCCESS(Status)) {

            //
            // The request waits. One run back, and it is called.
            //

            IoFreeMapRegisters(Adapter, Bases[0], Registers);
            Bases[0] = NULL;
            Good = (BOOLEAN)(BaseCount == Pass + 1);
            KeLowerIrql(OldIrql);
            Line(Good, L"a request waited for registers and got them (runs before, runs after)", Pass, BaseCount, 0);
            KeRaiseIrql(DISPATCH_LEVEL, &OldIrql);

        } else {
            KeLowerIrql(OldIrql);
            Line((BOOLEAN)NT_SUCCESS(Status), L"no request had to wait (runs taken)", BaseCount, 0, 0);
            KeRaiseIrql(DISPATCH_LEVEL, &OldIrql);
        }

        for (Index = 0; Index < BaseCount; Index += 1) {
            if (Bases[Index] != NULL) {
                IoFreeMapRegisters(Adapter, Bases[Index], Registers);
            }
        }

        //
        // What the 64-bit SCSI port driver does for a master it treats as a
        // slave (the SD driver of the Raspberry Pi without DMA): it keeps
        // the base its routine was given and returns it with
        // PutScatterGatherList. The HAL has to take that for what it is and
        // free the registers, which shows in the next request getting the
        // same run. (A HAL that took it for a list stopped with 0xA here, on
        // a Raspberry Pi 5 with 8 GB, 2026-12-31.)
        //

        BaseCount = 0;
        Status = IoAllocateAdapterChannel(Adapter, DeviceObject, Registers, KeepRoutine, NULL);
        //
        // (only a base that is a run of registers: the HAL of 32 bits gives an adapter
        // without registers the adapter itself as its base, which no driver hands back as a
        // list; the port driver that does is the 64-bit one)
        //

        if (NT_SUCCESS(Status) && BaseCount == 1 && Bases[0] != NULL && Bases[0] != (PVOID)Adapter) {
            ((PDMA_ADAPTER)Adapter)->DmaOperations->PutScatterGatherList((PDMA_ADAPTER)Adapter,
                                                                         (PSCATTER_GATHER_LIST)Bases[0],
                                                                         FALSE);
            //
            // (the pool gives the first run that is free: the same one)
            //

            Status = IoAllocateAdapterChannel(Adapter, DeviceObject, Registers, KeepRoutine, NULL);
            Good = (BOOLEAN)(NT_SUCCESS(Status) && BaseCount == 2 && Bases[1] == Bases[0]);
            Pass = BaseCount;
            if (BaseCount == 2) {
                IoFreeMapRegisters(Adapter, Bases[1], Registers);
                if (Bases[1] != Bases[0]) {
                    IoFreeMapRegisters(Adapter, Bases[0], Registers);
                }
            }

            KeLowerIrql(OldIrql);
            Line(Good, L"a register base returned as a list is freed (requests called)", Pass, 0, 0);

        } else {
            if (NT_SUCCESS(Status) && BaseCount == 1) {
                IoFreeMapRegisters(Adapter, Bases[0], Registers);
            }

            KeLowerIrql(OldIrql);
            Line((BOOLEAN)NT_SUCCESS(Status), L"no register base to return as a list (the adapter has none)", BaseCount, 0, 0);
        }
    }

    //
    // (the adapter stays: HalGetAdapter's objects are not freed by their
    // drivers)
    //
}

NTSTATUS
DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath
    )
{
    PDEVICE_OBJECT DeviceObject;
    PHYSICAL_ADDRESS Logical;
    PHYSICAL_ADDRESS Physical;
    DEVICE_DESCRIPTION Description;
    PADAPTER_OBJECT Adapter;
    PVOID Common;
    ULONG Registers;
    ULONG BusBase = 0;
    NTSTATUS Status;

    Status = IoCreateDevice(DriverObject, 0, NULL, FILE_DEVICE_UNKNOWN, 0, FALSE, &DeviceObject);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    //
    // The base of the bus, as a common buffer shows it: its bus address
    // against its physical one.
    //

    RtlZeroMemory(&Description, sizeof(Description));
    Description.Version = DEVICE_DESCRIPTION_VERSION;
    Description.Master = TRUE;
    Description.ScatterGather = TRUE;
    Description.Dma32BitAddresses = TRUE;
    Description.InterfaceType = Internal;
    Description.MaximumLength = PAGE_SIZE;
    Adapter = HalGetAdapter(&Description, &Registers);
    if (Adapter != NULL) {
        Common = HalAllocateCommonBuffer(Adapter, PAGE_SIZE, &Logical, TRUE);
        if (Common != NULL) {
            Physical = MmGetPhysicalAddress(Common);
            BusBase = Logical.LowPart & ~Physical.LowPart;
            HalFreeCommonBuffer(Adapter, PAGE_SIZE, Logical, Common, TRUE);
        }
    }

    Line(TRUE, L"the base of the bus", BusBase >> 16, 0, 0);
    Transfers(DeviceObject, TRUE, BusBase);
    Transfers(DeviceObject, FALSE, BusBase);

    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, RegistryPath->Buffer, L"Result", REG_MULTI_SZ, Result,
                          (ResultLength + 1) * sizeof(WCHAR));
    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, RegistryPath->Buffer, L"Failed", REG_DWORD, &Failed, sizeof(Failed));
    IoDeleteDevice(DeviceObject);
    return STATUS_UNSUCCESSFUL;
}
