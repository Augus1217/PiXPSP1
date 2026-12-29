/*++

Module Name:

    owner.h

Abstract:

    The tables of TCP connections and UDP endpoints with their owner, as the
    SDK of Windows XP Service Pack 2 declares them (iprtrmib.h, iphlpapi.h).

--*/

#ifndef _IPHLPAPI_OWNER_
#define _IPHLPAPI_OWNER_

#include "..\..\..\driver\inc\tcpowner.h"

typedef enum _TCP_TABLE_CLASS {
    TCP_TABLE_BASIC_LISTENER,
    TCP_TABLE_BASIC_CONNECTIONS,
    TCP_TABLE_BASIC_ALL,
    TCP_TABLE_OWNER_PID_LISTENER,
    TCP_TABLE_OWNER_PID_CONNECTIONS,
    TCP_TABLE_OWNER_PID_ALL,
    TCP_TABLE_OWNER_MODULE_LISTENER,
    TCP_TABLE_OWNER_MODULE_CONNECTIONS,
    TCP_TABLE_OWNER_MODULE_ALL
} TCP_TABLE_CLASS;

typedef enum _UDP_TABLE_CLASS {
    UDP_TABLE_BASIC,
    UDP_TABLE_OWNER_PID,
    UDP_TABLE_OWNER_MODULE
} UDP_TABLE_CLASS;

typedef enum _TCPIP_OWNER_MODULE_INFO_CLASS {
    TCPIP_OWNER_MODULE_INFO_BASIC
} TCPIP_OWNER_MODULE_INFO_CLASS;

typedef struct _TCPIP_OWNER_MODULE_BASIC_INFO {
    PWCHAR pModuleName;
    PWCHAR pModulePath;
} TCPIP_OWNER_MODULE_BASIC_INFO, *PTCPIP_OWNER_MODULE_BASIC_INFO;

typedef struct _MIB_TCPROW_OWNER_MODULE {
    DWORD dwState;
    DWORD dwLocalAddr;
    DWORD dwLocalPort;
    DWORD dwRemoteAddr;
    DWORD dwRemotePort;
    DWORD dwOwningPid;
    LARGE_INTEGER liCreateTimestamp;
    ULONGLONG OwningModuleInfo[TCPIP_OWNER_FRAMES];
} MIB_TCPROW_OWNER_MODULE, *PMIB_TCPROW_OWNER_MODULE;

typedef struct _MIB_TCP6ROW_OWNER_MODULE {
    UCHAR ucLocalAddr[16];
    DWORD dwLocalScopeId;
    DWORD dwLocalPort;
    UCHAR ucRemoteAddr[16];
    DWORD dwRemoteScopeId;
    DWORD dwRemotePort;
    DWORD dwState;
    DWORD dwOwningPid;
    LARGE_INTEGER liCreateTimestamp;
    ULONGLONG OwningModuleInfo[TCPIP_OWNER_FRAMES];
} MIB_TCP6ROW_OWNER_MODULE, *PMIB_TCP6ROW_OWNER_MODULE;

typedef struct _MIB_UDPROW_OWNER_MODULE {
    DWORD dwLocalAddr;
    DWORD dwLocalPort;
    DWORD dwOwningPid;
    LARGE_INTEGER liCreateTimestamp;
    INT dwFlags;
    ULONGLONG OwningModuleInfo[TCPIP_OWNER_FRAMES];
} MIB_UDPROW_OWNER_MODULE, *PMIB_UDPROW_OWNER_MODULE;

typedef struct _MIB_UDP6ROW_OWNER_MODULE {
    UCHAR ucLocalAddr[16];
    DWORD dwLocalScopeId;
    DWORD dwLocalPort;
    DWORD dwOwningPid;
    LARGE_INTEGER liCreateTimestamp;
    INT dwFlags;
    ULONGLONG OwningModuleInfo[TCPIP_OWNER_FRAMES];
} MIB_UDP6ROW_OWNER_MODULE, *PMIB_UDP6ROW_OWNER_MODULE;

C_ASSERT(sizeof(MIB_TCPROW_OWNER_MODULE) == 0xa0);
C_ASSERT(sizeof(MIB_TCP6ROW_OWNER_MODULE) == 0xc0);
C_ASSERT(sizeof(MIB_UDPROW_OWNER_MODULE) == 0xa0);
C_ASSERT(sizeof(MIB_UDP6ROW_OWNER_MODULE) == 0xb0);

DWORD
WINAPI
GetTcpExTable2FromStack (
    OUT PVOID Table,
    IN DWORD Size,
    IN BOOL Order,
    IN DWORD Family,
    IN TCP_TABLE_CLASS Class
    );

DWORD
WINAPI
GetUdpExTable2FromStack (
    OUT PVOID Table,
    IN DWORD Size,
    IN BOOL Order,
    IN DWORD Family,
    IN UDP_TABLE_CLASS Class
    );

#endif
