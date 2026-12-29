/*++

Module Name:

    sp3.h

Abstract:

    What Service Pack 2 and 3 added to the DHCP client: the option cache and
    the send options as functions, notification of the state of connections,
    and the renewal a wireless service asks for (sp3.c).

--*/

#ifndef _DHCP_SP3_
#define _DHCP_SP3_

//
// The states a program can be told of
//

#define DHCP_STATE_ADAPTER_ADDED        0x01
#define DHCP_STATE_ADAPTER_REMOVED      0x02
#define DHCP_STATE_LEASE_LOST           0x04    // released, expired or autoconfigured
#define DHCP_STATE_LEASE_OBTAINED       0x08    // obtained or renewed
#define DHCP_STATE_SERVICE_STOPPED      0x10
#define DHCP_STATE_VALID                0x1f

typedef struct _DHCP_STATE_ADAPTERS {
    WORD Type;                      // one of the above
    LPWSTR *AdapterNames;           // each, and the array, from LocalAlloc
    DWORD Count;
} DHCP_STATE_ADAPTERS, *PDHCP_STATE_ADAPTERS;

typedef struct _DHCP_NOTIFICATION_STATUS {
    PDHCP_STATE_ADAPTERS States;    // from LocalAlloc
    DWORD Count;
} DHCP_NOTIFICATION_STATUS, *PDHCP_NOTIFICATION_STATUS;

//
// What a program can ask the service for
//

#define Sp3SetSendOptionsOpCode         1
#define Sp3CachedParamsOpCode           2
#define Sp3RegisterStateOpCode          3
#define Sp3DeRegisterStateOpCode        4
#define Sp3StateOpCode                  5
#define Sp3AdaptersOpCode               6
#define Sp3MediaReconnectedOpCode       7

DWORD
DhcpSp3Initialize(
    VOID
    );

VOID
DhcpSp3Stop(
    VOID
    );

VOID
DhcpSp3Cleanup(
    VOID
    );

DWORD
DhcpSp3NotifyState(
    IN WORD Type,
    IN LPWSTR AdapterName OPTIONAL
    );

DWORD
DhcpMeasureRequest(
    IN PDHCP_CONTEXT DhcpContext,
    OUT PDWORD Size
    );

#endif
