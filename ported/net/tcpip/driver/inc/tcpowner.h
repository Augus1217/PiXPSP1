/*++

Module Name:

    tcpowner.h

Abstract:

    The tables of TCP connections and UDP endpoints that Service Pack 2 and 3
    of Windows XP added to TDI's extended query (IOCTL_TCP_QUERY_INFORMATION_EX):
    a choice between listeners, connections and both, and records that also
    hold when an endpoint was made and who called for it. Shared by tcpip.sys,
    tcpip6.sys and iphlpapi.dll. The identifiers and the layout of the records
    are those of Service Pack 3, the same on every architecture.

--*/

#ifndef _TCPOWNER_
#define _TCPOWNER_

#include <tcpinfo.h>

//
// Identifiers of the tables. 0x101 (TCP_MIB_TABLE_ID) and 0x102
// (TCP_EX_TABLE_ID) are those XP began with: listeners and connections.
//

#define TCP_LISTENER_TABLE_ID               0x103
#define TCP_CONNECTIONS_TABLE_ID            0x104
#define TCP_PID_LISTENER_TABLE_ID           0x105
#define TCP_PID_CONNECTIONS_TABLE_ID        0x106
#define TCP_MODULE_LISTENER_TABLE_ID        0x108
#define TCP_MODULE_CONNECTIONS_TABLE_ID     0x109
#define TCP_MODULE_TABLE_ID                 0x110
#define UDP_MODULE_TABLE_ID                 0x110

//
// Number of return addresses kept of the call that made an endpoint.
//

#define TCPIP_OWNER_FRAMES 16

//
// The records with the owner's module. The first member is the size of the
// record, the step from one to the next.
//

typedef struct _TCP_MODULE_RECORD {
    ulong Size;
    TCPConnTableEntryEx Entry;
    LARGE_INTEGER CreateTime;
    ULONGLONG OwnerFrames[TCPIP_OWNER_FRAMES];
} TCP_MODULE_RECORD, *PTCP_MODULE_RECORD;

typedef struct _UDP_MODULE_RECORD {
    ulong Size;
    UDPEntryEx Entry;
    LARGE_INTEGER CreateTime;
    ulong SpecificPortBind;
    ULONGLONG OwnerFrames[TCPIP_OWNER_FRAMES];
} UDP_MODULE_RECORD, *PUDP_MODULE_RECORD;

typedef struct _TCP6_MODULE_RECORD {
    ulong Size;
    TCP6ConnTableEntry Entry;
    LARGE_INTEGER CreateTime;
    ULONGLONG OwnerFrames[TCPIP_OWNER_FRAMES];
} TCP6_MODULE_RECORD, *PTCP6_MODULE_RECORD;

typedef struct _UDP6_MODULE_RECORD {
    ulong Size;
    UDP6ListenerEntry Entry;
    LARGE_INTEGER CreateTime;
    ulong SpecificPortBind;
    ULONGLONG OwnerFrames[TCPIP_OWNER_FRAMES];
} UDP6_MODULE_RECORD, *PUDP6_MODULE_RECORD;

C_ASSERT(sizeof(TCP_MODULE_RECORD) == 0xa8);
C_ASSERT(sizeof(UDP_MODULE_RECORD) == 0xa0);
C_ASSERT(sizeof(TCP6_MODULE_RECORD) == 0xc8);
C_ASSERT(sizeof(UDP6_MODULE_RECORD) == 0xb0);

#ifdef TCPIP_OWNER_KERNEL

//
// Return addresses of a kernel stack that belong to this code and to the
// open of the address object.
//

#define TCPIP_OWNER_SKIP 3

NTSYSAPI
ULONG
NTAPI
RtlWalkFrameChain (
    OUT PVOID *Callers,
    IN ULONG Count,
    IN ULONG Flags
    );

//
// Take the return addresses of the caller: those of user mode, or, if the
// kernel itself opens the address, those of the kernel. Called with no lock
// held, since the stack of user mode may not be resident.
//

__inline
VOID
TcpipCaptureOwner (
    OUT PVOID Frames[TCPIP_OWNER_FRAMES]
    )
{
    ULONG Count;
    ULONG Index;

    RtlZeroMemory(Frames, TCPIP_OWNER_FRAMES * sizeof(PVOID));
    if (KeGetCurrentIrql() > APC_LEVEL) {
        return;
    }

    if (RtlWalkFrameChain(Frames, TCPIP_OWNER_FRAMES, 1) != 0) {
        return;
    }

    Count = RtlWalkFrameChain(Frames, TCPIP_OWNER_FRAMES, 0);
    for (Index = 0; Index < TCPIP_OWNER_FRAMES; Index += 1) {
        Frames[Index] = (Index + TCPIP_OWNER_SKIP < Count) ?
                            Frames[Index + TCPIP_OWNER_SKIP] : NULL;
    }
}

__inline
VOID
TcpipCopyOwner (
    OUT ULONGLONG OwnerFrames[TCPIP_OWNER_FRAMES],
    IN PVOID const *Frames OPTIONAL
    )
{
    ULONG Index;

    for (Index = 0; Index < TCPIP_OWNER_FRAMES; Index += 1) {
        OwnerFrames[Index] = (Frames == NULL) ? 0 : (ULONG_PTR)Frames[Index];
    }
}

#endif

#endif
