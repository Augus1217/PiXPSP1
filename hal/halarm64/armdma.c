/*++

Module Name:

    armdma.c

Abstract:

    The DMA adapters of NT 5 (IoGetDmaAdapter): the HAL's adapter object
    begins with the DMA_ADAPTER of NT 5, whose operations are this HAL's DMA
    routines (jxhwsup.c), as the x86 HAL's are (halx86\i386\ixphwsup.c,
    HalpDmaOperations), and HalGetDmaAdapter of the HAL dispatch table returns
    HalGetAdapter's object (HaliGetDmaAdapter).

    A bus master is given the bus address of each physically contiguous run
    of a buffer (IoMapTransfer), and its scatter/gather list is those runs,
    built at once and handed to the driver's execution routine, as the x86
    HAL's HalpAllocateAdapterCallback does after its map registers are
    allocated. A transfer with pages the device does not reach gets map
    registers for them first (armmap.c), and waits for them if the pool has
    none: its list is then built, and its routine called, when it gets them.

    This file is the same in hal\halarm and hal\halarm64.

Environment:

    Kernel mode only.

--*/

#include "halp.h"

//
// A scatter/gather list this HAL builds: what releasing it needs, then the
// list itself.
//

typedef struct _HALP_SCATTER_GATHER {
    PADAPTER_OBJECT AdapterObject;
    PMDL Mdl;
    PVOID CurrentVa;
    ULONG Length;
    BOOLEAN WriteToDevice;
    BOOLEAN Allocated;

    //
    // The map registers of the transfer, if it has any, and what calling
    // the driver's routine needs when they were waited for.
    //

    PVOID MapRegisterBase;
    HALP_MAP_WAIT MapWait;
    PDEVICE_OBJECT DeviceObject;
    PIRP Irp;
    PDRIVER_LIST_CONTROL ExecutionRoutine;
    PVOID Context;
    SCATTER_GATHER_LIST List;
} HALP_SCATTER_GATHER, *PHALP_SCATTER_GATHER;

static VOID
HalpPutDmaAdapter (
    IN PDMA_ADAPTER DmaAdapter
    )
{
    ExFreePool(DmaAdapter);
}

static PVOID
HalpAllocateCommonBuffer (
    IN PDMA_ADAPTER DmaAdapter,
    IN ULONG Length,
    OUT PPHYSICAL_ADDRESS LogicalAddress,
    IN BOOLEAN CacheEnabled
    )
{
    return HalAllocateCommonBuffer((PADAPTER_OBJECT)DmaAdapter, Length, LogicalAddress, CacheEnabled);
}

static VOID
HalpFreeCommonBuffer (
    IN PDMA_ADAPTER DmaAdapter,
    IN ULONG Length,
    IN PHYSICAL_ADDRESS LogicalAddress,
    IN PVOID VirtualAddress,
    IN BOOLEAN CacheEnabled
    )
{
    HalFreeCommonBuffer((PADAPTER_OBJECT)DmaAdapter, Length, LogicalAddress, VirtualAddress, CacheEnabled);
}

static NTSTATUS
HalpAllocateAdapterChannel (
    IN PDMA_ADAPTER DmaAdapter,
    IN PDEVICE_OBJECT DeviceObject,
    IN ULONG NumberOfMapRegisters,
    IN PDRIVER_CONTROL ExecutionRoutine,
    IN PVOID Context
    )

/*++

Routine Description:

    This function allocates the adapter's channel for a device, as
    IoAllocateAdapterChannel does: the device's wait context block holds the
    request.

--*/

{
    PWAIT_CONTEXT_BLOCK Wcb = &DeviceObject->Queue.Wcb;

    Wcb->DeviceObject = DeviceObject;
    Wcb->CurrentIrp = DeviceObject->CurrentIrp;
    Wcb->DeviceContext = Context;
    return HalAllocateAdapterChannel((PADAPTER_OBJECT)DmaAdapter, Wcb, NumberOfMapRegisters, ExecutionRoutine);
}

static BOOLEAN
HalpFlushAdapterBuffers (
    IN PDMA_ADAPTER DmaAdapter,
    IN PMDL Mdl,
    IN PVOID MapRegisterBase,
    IN PVOID CurrentVa,
    IN ULONG Length,
    IN BOOLEAN WriteToDevice
    )
{
    return IoFlushAdapterBuffers((PADAPTER_OBJECT)DmaAdapter, Mdl, MapRegisterBase, CurrentVa, Length, WriteToDevice);
}

static VOID
HalpFreeAdapterChannel (
    IN PDMA_ADAPTER DmaAdapter
    )
{
    IoFreeAdapterChannel((PADAPTER_OBJECT)DmaAdapter);
}

static VOID
HalpFreeMapRegisters (
    IN PDMA_ADAPTER DmaAdapter,
    PVOID MapRegisterBase,
    ULONG NumberOfMapRegisters
    )
{
    IoFreeMapRegisters((PADAPTER_OBJECT)DmaAdapter, MapRegisterBase, NumberOfMapRegisters);
}

static PHYSICAL_ADDRESS
HalpMapTransfer (
    IN PDMA_ADAPTER DmaAdapter,
    IN PMDL Mdl,
    IN PVOID MapRegisterBase,
    IN PVOID CurrentVa,
    IN OUT PULONG Length,
    IN BOOLEAN WriteToDevice
    )
{
    return IoMapTransfer((PADAPTER_OBJECT)DmaAdapter, Mdl, MapRegisterBase, CurrentVa, Length, WriteToDevice);
}

static ULONG
HalpGetDmaAlignment (
    IN PDMA_ADAPTER DmaAdapter
    )
{
    UNREFERENCED_PARAMETER(DmaAdapter);
    return HalGetDmaAlignmentRequirement();
}

static ULONG
HalpReadDmaCounter (
    IN PDMA_ADAPTER DmaAdapter
    )
{
    return HalReadDmaCounter((PADAPTER_OBJECT)DmaAdapter);
}

static NTSTATUS
HalpCalculateScatterGatherListSize (
    IN PDMA_ADAPTER DmaAdapter,
    IN OPTIONAL PMDL Mdl,
    IN PVOID CurrentVa,
    IN ULONG Length,
    OUT PULONG ScatterGatherListSize,
    OUT OPTIONAL PULONG NumberOfMapRegisters
    )

/*++

Routine Description:

    This function returns the size of the scatter/gather list of a
    transfer: an element for each page it spans, at most.

--*/

{
    ULONG Elements;
    ULONG Remaining;
    ULONG Run;
    PUCHAR Va;
    PMDL First = Mdl;

    //
    // An element for each page each MDL of the chain spans, of what the
    // transfer takes of it (a transfer without an MDL: of its one range).
    //

    if (!ARGUMENT_PRESENT(Mdl)) {
        Elements = ADDRESS_AND_SIZE_TO_SPAN_PAGES(CurrentVa, Length);
    } else {
        Elements = 0;
        Remaining = Length;
        Va = (PUCHAR)CurrentVa;
        while ((Remaining != 0) && (Mdl != NULL)) {
            Run = (ULONG)(((PUCHAR)MmGetMdlVirtualAddress(Mdl) + MmGetMdlByteCount(Mdl)) - Va);
            if (Run > Remaining) {
                Run = Remaining;
            }

            Elements += ADDRESS_AND_SIZE_TO_SPAN_PAGES(Va, Run);
            Remaining -= Run;
            Mdl = Mdl->Next;
            if (Mdl != NULL) {
                Va = (PUCHAR)MmGetMdlVirtualAddress(Mdl);
            }
        }

        if (Elements == 0) {
            Elements = 1;
        }
    }

    *ScatterGatherListSize = FIELD_OFFSET(HALP_SCATTER_GATHER, List.Elements) +
                             Elements * sizeof(SCATTER_GATHER_ELEMENT);

    if (ARGUMENT_PRESENT(NumberOfMapRegisters)) {
        *NumberOfMapRegisters = HalpMapCount((PADAPTER_OBJECT)DmaAdapter, First, CurrentVa, Length);
    }

    return STATUS_SUCCESS;
}

static VOID
HalpFillScatterGatherList (
    IN PHALP_SCATTER_GATHER ScatterGather
    )

/*++

Routine Description:

    This function fills a scatter/gather list with the bus addresses of the
    runs of its transfer's pages (and of the map registers that stand for
    the pages the device does not reach), and calls the driver's execution
    routine with it. The caller is at DISPATCH_LEVEL.

--*/

{
    PMDL Mdl = ScatterGather->Mdl;
    PUCHAR Va = (PUCHAR)ScatterGather->CurrentVa;
    ULONG Remaining = ScatterGather->Length;
    ULONG Count = 0;
    ULONG Run;

    //
    // The buffer's runs, through the MDLs of the chain the buffer starts in.
    //

    while ((Remaining != 0) && (Mdl != NULL)) {

        //
        // A run ends where its MDL ends: the next bytes of the transfer are
        // those of the next MDL of the chain, wherever they are. (IoMapTransfer
        // ends a run at a page that does not follow the one before and knows
        // nothing of the length of the MDL: a packet of several buffers went
        // out as the whole length read from the first, 14 bytes of header and
        // what lay behind them, 2026-12-10.)
        //

        Run = (ULONG)(((PUCHAR)MmGetMdlVirtualAddress(Mdl) + MmGetMdlByteCount(Mdl)) - Va);
        if (Run > Remaining) {
            Run = Remaining;
        }

        //
        // (An MDL with nothing in it has no element: none was counted for
        // it, and one more than was allocated would be written.)
        //

        if (Run == 0) {
            Mdl = Mdl->Next;
            if (Mdl != NULL) {
                Va = (PUCHAR)MmGetMdlVirtualAddress(Mdl);
            }

            continue;
        }

        ScatterGather->List.Elements[Count].Address = IoMapTransfer(ScatterGather->AdapterObject,
                                                                    Mdl,
                                                                    ScatterGather->MapRegisterBase,
                                                                    Va,
                                                                    &Run,
                                                                    ScatterGather->WriteToDevice);

        ScatterGather->List.Elements[Count].Length = Run;
        ScatterGather->List.Elements[Count].Reserved = 0;
        Count += 1;
        Remaining -= Run;
        Va += Run;
        if ((Remaining != 0) &&
            (Va >= (PUCHAR)MmGetMdlVirtualAddress(Mdl) + MmGetMdlByteCount(Mdl))) {
            Mdl = Mdl->Next;
            if (Mdl != NULL) {
                Va = (PUCHAR)MmGetMdlVirtualAddress(Mdl);
            }
        }
    }

    ScatterGather->List.NumberOfElements = Count;
    ScatterGather->ExecutionRoutine(ScatterGather->DeviceObject,
                                    ScatterGather->Irp,
                                    &ScatterGather->List,
                                    ScatterGather->Context);
}

static VOID
HalpScatterGatherGranted (
    IN PHALP_MAP_WAIT Wait,
    IN PVOID MapRegisterBase
    )

/*++

Routine Description:

    This function is called when a scatter/gather list gets the map
    registers it waited for.

--*/

{
    PHALP_SCATTER_GATHER ScatterGather = (PHALP_SCATTER_GATHER)Wait->Context;

    ScatterGather->MapRegisterBase = MapRegisterBase;
    HalpFillScatterGatherList(ScatterGather);
}

static NTSTATUS
HalpBuildScatterGatherList (
    IN PDMA_ADAPTER DmaAdapter,
    IN PDEVICE_OBJECT DeviceObject,
    IN PMDL Mdl,
    IN PVOID CurrentVa,
    IN ULONG Length,
    IN PDRIVER_LIST_CONTROL ExecutionRoutine,
    IN PVOID Context,
    IN BOOLEAN WriteToDevice,
    IN PVOID ScatterGatherBuffer,
    IN ULONG ScatterGatherBufferLength
    )

/*++

Routine Description:

    This function builds the scatter/gather list of a transfer (in the
    caller's buffer, or one it allocates) from the bus addresses of the runs
    of its pages, and calls the driver's execution routine with it: now, or,
    if the transfer has pages that go through map registers and the pool
    has none, when it gets them.

--*/

{
    PHALP_SCATTER_GATHER ScatterGather;
    ULONG Size;
    ULONG Registers;
    KIRQL OldIrql;

    HalpCalculateScatterGatherListSize(DmaAdapter, Mdl, CurrentVa, Length, &Size, &Registers);

    //
    // (more than a channel of the adapter is given: no driver that keeps to
    // what HalGetAdapter told it asks for this, and the pool may never have
    // that many)
    //

    if (Registers > ((PADAPTER_OBJECT)DmaAdapter)->MapRegistersPerChannel) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    if (ARGUMENT_PRESENT(ScatterGatherBuffer)) {
        if (ScatterGatherBufferLength < Size) {
            return STATUS_BUFFER_TOO_SMALL;
        }

        ScatterGather = (PHALP_SCATTER_GATHER)ScatterGatherBuffer;
        ScatterGather->Allocated = FALSE;

    } else {
        ScatterGather = ExAllocatePoolWithTag(NonPagedPool, Size, 'GSlH');
        if (ScatterGather == NULL) {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        ScatterGather->Allocated = TRUE;
    }

    ScatterGather->AdapterObject = (PADAPTER_OBJECT)DmaAdapter;
    ScatterGather->Mdl = Mdl;
    ScatterGather->CurrentVa = CurrentVa;
    ScatterGather->Length = Length;
    ScatterGather->WriteToDevice = WriteToDevice;
    ScatterGather->MapRegisterBase = NULL;
    ScatterGather->DeviceObject = DeviceObject;
    ScatterGather->Irp = DeviceObject->CurrentIrp;
    ScatterGather->ExecutionRoutine = ExecutionRoutine;
    ScatterGather->Context = Context;
    ScatterGather->List.Reserved = 0;

    //
    // (the routine is called at DISPATCH_LEVEL, which is the caller's level
    // by the rules; raised here for one that does not keep them, as the
    // routine was called at the caller's level before there were registers)
    //

    if (Registers != 0) {
        ScatterGather->MapWait.Count = Registers;
        ScatterGather->MapWait.Granted = HalpScatterGatherGranted;
        ScatterGather->MapWait.Context = ScatterGather;
        KeRaiseIrql(DISPATCH_LEVEL, &OldIrql);
        ScatterGather->MapRegisterBase = HalpMapAllocateOrWait(&ScatterGather->MapWait);
        if (ScatterGather->MapRegisterBase != NULL) {
            HalpFillScatterGatherList(ScatterGather);
        }

        KeLowerIrql(OldIrql);
        return STATUS_SUCCESS;
    }

    HalpFillScatterGatherList(ScatterGather);
    return STATUS_SUCCESS;
}

static NTSTATUS
HalpGetScatterGatherList (
    IN PDMA_ADAPTER DmaAdapter,
    IN PDEVICE_OBJECT DeviceObject,
    IN PMDL Mdl,
    IN PVOID CurrentVa,
    IN ULONG Length,
    IN PDRIVER_LIST_CONTROL ExecutionRoutine,
    IN PVOID Context,
    IN BOOLEAN WriteToDevice
    )
{
    return HalpBuildScatterGatherList(DmaAdapter, DeviceObject, Mdl, CurrentVa, Length,
                                      ExecutionRoutine, Context, WriteToDevice, NULL, 0);
}

static VOID
HalpPutScatterGatherList (
    IN PDMA_ADAPTER DmaAdapter,
    IN PSCATTER_GATHER_LIST ScatterGatherList,
    IN BOOLEAN WriteToDevice
    )

/*++

Routine Description:

    This function ends the transfer of a scatter/gather list (the adapter's
    buffers flushed) and frees the list if this HAL allocated it.

--*/

{
    PHALP_SCATTER_GATHER ScatterGather;
    PVOID MapRegisterBase;

    //
    // The 64-bit SCSI port driver hands back here what it holds as the
    // "map register base" of a request, whichever way it got it: for a
    // master it treats as a slave (one that does not ask for physical
    // addresses, as the SD driver of the Raspberry Pi without DMA) that is
    // the base IoAllocateAdapterChannel gave its routine, not a list of
    // this file. Such a base was NULL, and the driver then calls nothing,
    // until adapters had map registers; with them it is a run of the pool.
    // (On a Raspberry Pi 5 with 8 GB this was a stop 0xA at the first
    // transfer of the SD card: the fields of a list read out of the
    // registers.) The registers are flushed and freed as IoFlushAdapterBuffers
    // and IoFreeMapRegisters would have.
    //

    if (HalpMapIsRegister((PVOID)ScatterGatherList)) {
        HalpMapFlush((PVOID)ScatterGatherList, NULL, NULL, 0, WriteToDevice);
        IoFreeMapRegisters((PADAPTER_OBJECT)DmaAdapter, (PVOID)ScatterGatherList, 0);
        return;
    }

    ScatterGather = CONTAINING_RECORD(ScatterGatherList, HALP_SCATTER_GATHER, List);
    MapRegisterBase = ScatterGather->MapRegisterBase;

    //
    // What a read left in the transfer's map registers goes to its own
    // pages (of whichever MDL of its chain), and the registers go back to
    // the pool.
    //

    if (MapRegisterBase != NULL) {
        HalpMapFlush(MapRegisterBase, NULL, NULL, 0, WriteToDevice);
    }

    IoFlushAdapterBuffers(ScatterGather->AdapterObject,
                          ScatterGather->Mdl,
                          NULL,
                          ScatterGather->CurrentVa,
                          ScatterGather->Length,
                          WriteToDevice);

    //
    // (the registers last: giving them back calls the routines of those
    // who waited for them)
    //

    if (ScatterGather->Allocated) {
        ExFreePool(ScatterGather);
    }

    if (MapRegisterBase != NULL) {
        HalpMapFree(MapRegisterBase);
    }
}

static NTSTATUS
HalpBuildMdlFromScatterGatherList (
    IN PDMA_ADAPTER DmaAdapter,
    IN PSCATTER_GATHER_LIST ScatterGather,
    IN PMDL OriginalMdl,
    OUT PMDL *TargetMdl
    )

/*++

Routine Description:

    A transfer without map registers is in the pages of its own MDL, which
    is the MDL of its scatter/gather list. (For one with map registers this
    is not right, and nothing in the system asks: the SCSI port driver
    builds its MDL from the list's addresses itself.)

--*/

{
    UNREFERENCED_PARAMETER(DmaAdapter);
    UNREFERENCED_PARAMETER(ScatterGather);

    *TargetMdl = OriginalMdl;
    return STATUS_SUCCESS;
}

const DMA_OPERATIONS HalpDmaOperations = {
    sizeof(DMA_OPERATIONS),
    HalpPutDmaAdapter,
    HalpAllocateCommonBuffer,
    HalpFreeCommonBuffer,
    HalpAllocateAdapterChannel,
    HalpFlushAdapterBuffers,
    HalpFreeAdapterChannel,
    HalpFreeMapRegisters,
    HalpMapTransfer,
    HalpGetDmaAlignment,
    HalpReadDmaCounter,
    HalpGetScatterGatherList,
    HalpPutScatterGatherList,
    HalpCalculateScatterGatherListSize,
    HalpBuildScatterGatherList,
    HalpBuildMdlFromScatterGatherList
};

PDMA_ADAPTER
HaliGetDmaAdapter (
    IN PVOID Context,
    IN struct _DEVICE_DESCRIPTION *DeviceDescriptor,
    OUT PULONG NumberOfMapRegisters
    )

/*++

Routine Description:

    This function returns a DMA adapter of NT 5: HalGetAdapter's object, as
    the x86 HAL's does. It is called through the HAL dispatch table.

--*/

{
    UNREFERENCED_PARAMETER(Context);

    return (PDMA_ADAPTER)HalGetAdapter(DeviceDescriptor, NumberOfMapRegisters);
}
