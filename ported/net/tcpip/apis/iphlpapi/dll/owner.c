/*++

Module Name:

    owner.c

Abstract:

    The functions Service Pack 2 of Windows XP added to iphlpapi.dll for the
    owners of TCP connections and UDP endpoints: tables by class (listeners,
    connections, or both; without owner, with the process, or with the module
    that made the endpoint), and the module of an entry.

    The tables come from tcpip.sys and tcpip6.sys, which keep the time and
    the return addresses of the call that opened an address.

--*/

#include "inc.h"
#pragma hdrstop

#include <winsvc.h>
#include <psapi.h>
#include "owner.h"

//
// Room for the entries that appear between two calls.
//

#define OWNER_OVERFLOW 10

int
TCPQueryInformationEx(
    DWORD Family,
    void *InBuf,
    ulong *InBufLen,
    void *OutBuf,
    ulong *OutBufLen
    );

extern HANDLE ChangeNotificationHandle;

//
// The function code of ntddip.h of Service Pack 2 (and Server 2003).
//

#ifndef IOCTL_IP_CANCEL_CHANGE_NOTIFY
#define IOCTL_IP_CANCEL_CHANGE_NOTIFY \
            _IP_CTL_CODE(41, METHOD_BUFFERED, FILE_ANY_ACCESS)
#endif

typedef int (__cdecl *PCOMPARE_ROW)(CONST VOID *, CONST VOID *);

//
// The order of the module records: that of the entries inside them.
//

static
int
__cdecl
CompareTcpRecord(
    CONST VOID *First,
    CONST VOID *Second
    )
{
    return CompareTcpRow(&((PTCP_MODULE_RECORD)First)->Entry,
                         &((PTCP_MODULE_RECORD)Second)->Entry);
}

static
int
__cdecl
CompareTcp6Record(
    CONST VOID *First,
    CONST VOID *Second
    )
{
    return CompareTcp6Row(&((PTCP6_MODULE_RECORD)First)->Entry,
                          &((PTCP6_MODULE_RECORD)Second)->Entry);
}

static
int
__cdecl
CompareUdpRecord(
    CONST VOID *First,
    CONST VOID *Second
    )
{
    return CompareUdpRow(&((PUDP_MODULE_RECORD)First)->Entry,
                         &((PUDP_MODULE_RECORD)Second)->Entry);
}

static
int
__cdecl
CompareUdp6Record(
    CONST VOID *First,
    CONST VOID *Second
    )
{
    return CompareUdp6Row(&((PUDP6_MODULE_RECORD)First)->Entry,
                          &((PUDP6_MODULE_RECORD)Second)->Entry);
}

static
DWORD
QueryOwnerTable(
    OUT PVOID Table,
    IN DWORD Size,
    IN BOOL Order,
    IN DWORD Family,
    IN ULONG Entity,
    IN ULONG TableId,
    IN DWORD EntrySize,
    IN BOOL Module,
    IN PCOMPARE_ROW Compare
    )

/*++

Routine Description:

    This function reads a table from the driver of a family, sets the number
    of its entries and sorts them.

Arguments:

    Table - Receives the number of entries and the entries.

    Size - Supplies the size of the table in bytes.

    Order - Supplies TRUE to sort the entries.

    Family - Supplies AF_INET or AF_INET6.

    Entity - Supplies CO_TL_ENTITY or CL_TL_ENTITY.

    TableId - Supplies the identifier of the table.

    EntrySize - Supplies the size of an entry.

    Module - Supplies TRUE for records of the owner's module, which begin on
        a quadword.

    Compare - Supplies the order of the entries.

Return Value:

    A Win32 error.

--*/

{
    PUCHAR Entries;
    DWORD Error;
    DWORD Header;
    ulong InputSize;
    ulong OutputSize;
    TCP_REQUEST_QUERY_INFORMATION_EX Request;

    Header = Module ? sizeof(ULONGLONG) : sizeof(DWORD);
    if (Size < Header) {
        return ERROR_INSUFFICIENT_BUFFER;
    }

    ZeroMemory(&Request, sizeof(Request));
    Request.ID.toi_entity.tei_entity = Entity;
    Request.ID.toi_entity.tei_instance = 0;
    Request.ID.toi_class = INFO_CLASS_PROTOCOL;
    Request.ID.toi_type = INFO_TYPE_PROVIDER;
    Request.ID.toi_id = TableId;

    Entries = (PUCHAR)Table + Header;
    InputSize = sizeof(Request);
    OutputSize = Size - Header;
    Error = TCPQueryInformationEx(Family,
                                  &Request,
                                  &InputSize,
                                  Entries,
                                  &OutputSize);

    if (Error != NO_ERROR) {
        return Error;
    }

    *(PDWORD)Table = OutputSize / EntrySize;
    if (Order && (*(PDWORD)Table > 1)) {
        qsort(Entries, *(PDWORD)Table, EntrySize, Compare);
    }

    return NO_ERROR;
}

DWORD
WINAPI
GetTcpExTable2FromStack(
    OUT PVOID Table,
    IN DWORD Size,
    IN BOOL Order,
    IN DWORD Family,
    IN TCP_TABLE_CLASS Class
    )

/*++

Routine Description:

    This function reads the table of TCP connections of a class as the driver
    returns it: the rows with the owner's module are the driver's records
    (tcpowner.h), not those of the SDK.

Return Value:

    A Win32 error: ERROR_NOT_SUPPORTED if the protocol is not installed or
    has no table of the class.

--*/

{
    static const ULONG TableIds[] = {
        TCP_LISTENER_TABLE_ID,
        TCP_CONNECTIONS_TABLE_ID,
        TCP_MIB_TABLE_ID,
        TCP_PID_LISTENER_TABLE_ID,
        TCP_PID_CONNECTIONS_TABLE_ID,
        TCP_EX_TABLE_ID,
        TCP_MODULE_LISTENER_TABLE_ID,
        TCP_MODULE_CONNECTIONS_TABLE_ID,
        TCP_MODULE_TABLE_ID
    };

    PCOMPARE_ROW Compare;
    DWORD EntrySize;
    BOOL Module;

    CheckTcpipState();
    Module = (Class >= TCP_TABLE_OWNER_MODULE_LISTENER);
    if (Family == AF_INET) {
        if (!g_bIpConfigured || ((ULONG)Class >= RTL_NUMBER_OF(TableIds))) {
            return ERROR_NOT_SUPPORTED;
        }

        if (Module) {
            EntrySize = sizeof(TCP_MODULE_RECORD);
            Compare = CompareTcpRecord;

        } else {
            EntrySize = (Class <= TCP_TABLE_BASIC_ALL) ?
                            sizeof(TCPConnTableEntry) :
                            sizeof(TCPConnTableEntryEx);
            Compare = CompareTcpRow;
        }

    } else if (Family == AF_INET6) {
        if (!g_bIp6Configured ||
            ((ULONG)Class >= RTL_NUMBER_OF(TableIds)) ||
            (Class <= TCP_TABLE_BASIC_ALL)) {

            return ERROR_NOT_SUPPORTED;
        }

        EntrySize = Module ? sizeof(TCP6_MODULE_RECORD) :
                             sizeof(TCP6ConnTableEntry);
        Compare = Module ? CompareTcp6Record : CompareTcp6Row;

    } else {
        return ERROR_INVALID_PARAMETER;
    }

    return QueryOwnerTable(Table,
                           Size,
                           Order,
                           Family,
                           CO_TL_ENTITY,
                           TableIds[Class],
                           EntrySize,
                           Module,
                           Compare);
}

DWORD
WINAPI
GetUdpExTable2FromStack(
    OUT PVOID Table,
    IN DWORD Size,
    IN BOOL Order,
    IN DWORD Family,
    IN UDP_TABLE_CLASS Class
    )

/*++

Routine Description:

    This function reads the table of UDP endpoints of a class as the driver
    returns it.

Return Value:

    A Win32 error: ERROR_NOT_SUPPORTED if the protocol is not installed or
    has no table of the class.

--*/

{
    static const ULONG TableIds[] = {
        UDP_MIB_TABLE_ID,
        UDP_EX_TABLE_ID,
        UDP_MODULE_TABLE_ID
    };

    PCOMPARE_ROW Compare;
    DWORD EntrySize;
    BOOL Module;

    CheckTcpipState();
    Module = (Class == UDP_TABLE_OWNER_MODULE);
    if (Family == AF_INET) {
        if (!g_bIpConfigured || ((ULONG)Class >= RTL_NUMBER_OF(TableIds))) {
            return ERROR_NOT_SUPPORTED;
        }

        if (Module) {
            EntrySize = sizeof(UDP_MODULE_RECORD);
            Compare = CompareUdpRecord;

        } else {
            EntrySize = (Class == UDP_TABLE_BASIC) ? sizeof(UDPEntry) :
                                                     sizeof(UDPEntryEx);
            Compare = CompareUdpRow;
        }

    } else if (Family == AF_INET6) {
        if (!g_bIp6Configured ||
            ((ULONG)Class >= RTL_NUMBER_OF(TableIds)) ||
            (Class == UDP_TABLE_BASIC)) {

            return ERROR_NOT_SUPPORTED;
        }

        EntrySize = Module ? sizeof(UDP6_MODULE_RECORD) :
                             sizeof(UDP6ListenerEntry);
        Compare = Module ? CompareUdp6Record : CompareUdp6Row;

    } else {
        return ERROR_INVALID_PARAMETER;
    }

    return QueryOwnerTable(Table,
                           Size,
                           Order,
                           Family,
                           CL_TL_ENTITY,
                           TableIds[Class],
                           EntrySize,
                           Module,
                           Compare);
}

DWORD
WINAPI
AllocateAndGetTcpExTable2FromStack(
    OUT PVOID *Table,
    IN BOOL Order,
    IN HANDLE Heap,
    IN DWORD Flags,
    IN DWORD Family,
    IN TCP_TABLE_CLASS Class
    )

/*++

Routine Description:

    This function allocates a table of TCP connections from a heap and reads
    it. The caller frees the table, also if the read fails.

--*/

{
    DWORD Error;
    DWORD Size;
    MIB_TCPSTATS Statistics;

    *Table = NULL;
    Error = GetTcpStatsFromStackEx(&Statistics, Family);
    if (Error != NO_ERROR) {
        return Error;
    }

    Size = (Statistics.dwNumConns + OWNER_OVERFLOW) *
           ((Family == AF_INET) ? sizeof(TCP_MODULE_RECORD) :
                                  sizeof(TCP6_MODULE_RECORD)) +
           2 * sizeof(ULONGLONG);

    *Table = HeapAlloc(Heap, Flags, Size);
    if (*Table == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    if (Statistics.dwNumConns == 0) {
        *(PDWORD)*Table = 0;
        return NO_ERROR;
    }

    return GetTcpExTable2FromStack(*Table, Size, Order, Family, Class);
}

DWORD
WINAPI
AllocateAndGetUdpExTable2FromStack(
    OUT PVOID *Table,
    IN BOOL Order,
    IN HANDLE Heap,
    IN DWORD Flags,
    IN DWORD Family,
    IN UDP_TABLE_CLASS Class
    )

/*++

Routine Description:

    This function allocates a table of UDP endpoints from a heap and reads
    it. The caller frees the table, also if the read fails.

--*/

{
    DWORD Error;
    DWORD Size;
    MIB_UDPSTATS Statistics;

    *Table = NULL;
    Error = GetUdpStatsFromStackEx(&Statistics, Family);
    if (Error != NO_ERROR) {
        return Error;
    }

    Size = (Statistics.dwNumAddrs + OWNER_OVERFLOW) *
           ((Family == AF_INET) ? sizeof(UDP_MODULE_RECORD) :
                                  sizeof(UDP6_MODULE_RECORD)) +
           2 * sizeof(ULONGLONG);

    *Table = HeapAlloc(Heap, Flags, Size);
    if (*Table == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    if (Statistics.dwNumAddrs == 0) {
        *(PDWORD)*Table = 0;
        return NO_ERROR;
    }

    return GetUdpExTable2FromStack(*Table, Size, Order, Family, Class);
}

static
DWORD
CheckTableArguments(
    IN PVOID Table,
    IN PDWORD Size,
    IN ULONG Family
    )

/*++

Routine Description:

    This function makes the checks the two extended tables begin with. No
    table with a size of zero is a valid way to ask for the size.

--*/

{
    CheckTcpipState();
    if (!g_bIpConfigured) {
        return ERROR_NOT_SUPPORTED;
    }

    if (((Family != AF_INET) && (Family != AF_INET6)) ||
        (Size == NULL) ||
        IsBadWritePtr(Size, sizeof(DWORD)) ||
        IsBadWritePtr(Table, *Size)) {

        return ERROR_INVALID_PARAMETER;
    }

    return NO_ERROR;
}

DWORD
WINAPI
GetExtendedTcpTable(
    OUT PVOID Table OPTIONAL,
    IN OUT PDWORD Size,
    IN BOOL Order,
    IN ULONG Family,
    IN TCP_TABLE_CLASS Class,
    IN ULONG Reserved
    )

/*++

Routine Description:

    This function returns the table of TCP connections of a family and class.

Arguments:

    Table - Receives the table, a MIB_TCPTABLE, MIB_TCPTABLE_OWNER_PID or
        MIB_TCPTABLE_OWNER_MODULE (or their IPv6 kind).

    Size - Supplies the size of the table; receives the size to allocate if
        that does not hold the connections there are.

    Order - Supplies TRUE to sort by local, then remote address and port.

    Family - Supplies AF_INET or AF_INET6.

    Class - Supplies the class. IPv6 has none without owner.

    Reserved - Not used.

Return Value:

    ERROR_INSUFFICIENT_BUFFER if the table does not fit, ERROR_NO_DATA if
    there is no connection of the family, or another Win32 error.

--*/

{
    DWORD Count;
    DWORD Error;
    DWORD Header;
    DWORD Index;
    PUCHAR Record;
    DWORD RowSize;
    MIB_TCPSTATS Statistics;
    PDWORD Stack;
    DWORD StackSize;

    UNREFERENCED_PARAMETER(Reserved);

    Error = CheckTableArguments(Table, Size, Family);
    if (Error == NO_ERROR) {
        Error = GetTcpStatisticsEx(&Statistics, Family);
    }

    if (Error != NO_ERROR) {
        return Error;
    }

    if (Statistics.dwNumConns == 0) {
        return ERROR_NO_DATA;
    }

    if ((ULONG)Class > TCP_TABLE_OWNER_MODULE_ALL) {
        return ERROR_INVALID_PARAMETER;
    }

    Header = 3 * sizeof(DWORD);
    if (Class >= TCP_TABLE_OWNER_MODULE_LISTENER) {
        Header = 4 * sizeof(DWORD);
        RowSize = (Family == AF_INET) ? sizeof(MIB_TCPROW_OWNER_MODULE) :
                                        sizeof(MIB_TCP6ROW_OWNER_MODULE);

    } else if (Class >= TCP_TABLE_OWNER_PID_LISTENER) {
        RowSize = (Family == AF_INET) ? sizeof(TCPConnTableEntryEx) :
                                        sizeof(TCP6ConnTableEntry);

    } else if (Family == AF_INET) {
        RowSize = sizeof(TCPConnTableEntry);

    } else {
        return ERROR_NOT_SUPPORTED;
    }

    Count = Statistics.dwNumConns;
    if ((*Size < Count * RowSize + Header) || (Table == NULL)) {
        *Size = (Count + OWNER_OVERFLOW) * RowSize + Header;
        return ERROR_INSUFFICIENT_BUFFER;
    }

    if (Class < TCP_TABLE_OWNER_MODULE_LISTENER) {
        return GetTcpExTable2FromStack(Table, *Size, Order, Family, Class);
    }

    //
    // The rows of the SDK are the driver's records without their size. The
    // table of the caller holds the connections counted above.
    //

    StackSize = Count * ((Family == AF_INET) ? sizeof(TCP_MODULE_RECORD) :
                                               sizeof(TCP6_MODULE_RECORD)) +
                sizeof(ULONGLONG);

    Stack = HeapAlloc(GetProcessHeap(), 0, StackSize);
    if (Stack == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    Error = GetTcpExTable2FromStack(Stack, StackSize, Order, Family, Class);
    if (Error == NO_ERROR) {
        *(PDWORD)Table = *Stack;
        Record = (PUCHAR)Stack + sizeof(ULONGLONG);
        for (Index = 0; Index < *Stack; Index += 1) {
            if (Family == AF_INET) {
                PTCP_MODULE_RECORD From = (PTCP_MODULE_RECORD)Record;
                PMIB_TCPROW_OWNER_MODULE Row =
                    (PMIB_TCPROW_OWNER_MODULE)((PUCHAR)Table +
                                               sizeof(ULONGLONG)) + Index;

                CopyMemory(Row, &From->Entry, sizeof(From->Entry));
                Row->liCreateTimestamp = From->CreateTime;
                CopyMemory(Row->OwningModuleInfo,
                           From->OwnerFrames,
                           sizeof(Row->OwningModuleInfo));

            } else {
                PTCP6_MODULE_RECORD From = (PTCP6_MODULE_RECORD)Record;
                PMIB_TCP6ROW_OWNER_MODULE Row =
                    (PMIB_TCP6ROW_OWNER_MODULE)((PUCHAR)Table +
                                                sizeof(ULONGLONG)) + Index;

                CopyMemory(Row, &From->Entry, sizeof(From->Entry));
                Row->liCreateTimestamp = From->CreateTime;
                CopyMemory(Row->OwningModuleInfo,
                           From->OwnerFrames,
                           sizeof(Row->OwningModuleInfo));
            }

            Record += *(PDWORD)Record;
        }
    }

    HeapFree(GetProcessHeap(), 0, Stack);
    return Error;
}

DWORD
WINAPI
GetExtendedUdpTable(
    OUT PVOID Table OPTIONAL,
    IN OUT PDWORD Size,
    IN BOOL Order,
    IN ULONG Family,
    IN UDP_TABLE_CLASS Class,
    IN ULONG Reserved
    )

/*++

Routine Description:

    This function returns the table of UDP endpoints of a family and class.
    See GetExtendedTcpTable.

--*/

{
    DWORD Count;
    DWORD Error;
    DWORD Header;
    DWORD Index;
    PUCHAR Record;
    DWORD RowSize;
    PDWORD Stack;
    DWORD StackSize;
    MIB_UDPSTATS Statistics;

    UNREFERENCED_PARAMETER(Reserved);

    Error = CheckTableArguments(Table, Size, Family);
    if (Error == NO_ERROR) {
        Error = GetUdpStatisticsEx(&Statistics, Family);
    }

    if (Error != NO_ERROR) {
        return Error;
    }

    if (Statistics.dwNumAddrs == 0) {
        return ERROR_NO_DATA;
    }

    Header = 3 * sizeof(DWORD);
    if (Class == UDP_TABLE_OWNER_MODULE) {
        Header = 4 * sizeof(DWORD);
        RowSize = (Family == AF_INET) ? sizeof(MIB_UDPROW_OWNER_MODULE) :
                                        sizeof(MIB_UDP6ROW_OWNER_MODULE);

    } else if (Class == UDP_TABLE_OWNER_PID) {
        RowSize = (Family == AF_INET) ? sizeof(UDPEntryEx) :
                                        sizeof(UDP6ListenerEntry);

    } else if (Class != UDP_TABLE_BASIC) {
        return ERROR_INVALID_PARAMETER;

    } else if (Family == AF_INET) {
        RowSize = sizeof(UDPEntry);

    } else {
        return ERROR_NOT_SUPPORTED;
    }

    Count = Statistics.dwNumAddrs;
    if ((*Size < Count * RowSize + Header) || (Table == NULL)) {
        *Size = (Count + OWNER_OVERFLOW) * RowSize + Header;
        return ERROR_INSUFFICIENT_BUFFER;
    }

    if (Class != UDP_TABLE_OWNER_MODULE) {
        return GetUdpExTable2FromStack(Table, *Size, Order, Family, Class);
    }

    StackSize = Count * ((Family == AF_INET) ? sizeof(UDP_MODULE_RECORD) :
                                               sizeof(UDP6_MODULE_RECORD)) +
                sizeof(ULONGLONG);

    Stack = HeapAlloc(GetProcessHeap(), 0, StackSize);
    if (Stack == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    Error = GetUdpExTable2FromStack(Stack, StackSize, Order, Family, Class);
    if (Error == NO_ERROR) {
        *(PDWORD)Table = *Stack;
        Record = (PUCHAR)Stack + sizeof(ULONGLONG);
        for (Index = 0; Index < *Stack; Index += 1) {
            if (Family == AF_INET) {
                PUDP_MODULE_RECORD From = (PUDP_MODULE_RECORD)Record;
                PMIB_UDPROW_OWNER_MODULE Row =
                    (PMIB_UDPROW_OWNER_MODULE)((PUCHAR)Table +
                                               sizeof(ULONGLONG)) + Index;

                CopyMemory(Row, &From->Entry, sizeof(From->Entry));
                Row->liCreateTimestamp = From->CreateTime;
                Row->dwFlags = From->SpecificPortBind;
                CopyMemory(Row->OwningModuleInfo,
                           From->OwnerFrames,
                           sizeof(Row->OwningModuleInfo));

            } else {
                PUDP6_MODULE_RECORD From = (PUDP6_MODULE_RECORD)Record;
                PMIB_UDP6ROW_OWNER_MODULE Row =
                    (PMIB_UDP6ROW_OWNER_MODULE)((PUCHAR)Table +
                                                sizeof(ULONGLONG)) + Index;

                CopyMemory(Row, &From->Entry, sizeof(From->Entry));
                Row->liCreateTimestamp = From->CreateTime;
                Row->dwFlags = From->SpecificPortBind;
                CopyMemory(Row->OwningModuleInfo,
                           From->OwnerFrames,
                           sizeof(Row->OwningModuleInfo));
            }

            Record += *(PDWORD)Record;
        }
    }

    HeapFree(GetProcessHeap(), 0, Stack);
    return Error;
}

//
// The functions of psapi.dll, loaded when a module is asked for so that not
// every program with a network has it.
//

typedef struct _PROCESS_FUNCTIONS {
    HMODULE Library;
    BOOL (WINAPI *EnumProcessModules)(HANDLE, HMODULE *, DWORD, LPDWORD);
    BOOL (WINAPI *GetModuleInformation)(HANDLE, HMODULE, LPMODULEINFO, DWORD);
    DWORD (WINAPI *GetModuleBaseNameW)(HANDLE, HMODULE, LPWSTR, DWORD);
    DWORD (WINAPI *GetModuleFileNameExW)(HANDLE, HMODULE, LPWSTR, DWORD);
} PROCESS_FUNCTIONS, *PPROCESS_FUNCTIONS;

static
DWORD
ReturnOwnerNames(
    OUT PVOID Buffer,
    IN OUT PDWORD Size,
    IN PCWSTR Name,
    IN PCWSTR Path
    )

/*++

Routine Description:

    This function returns the name and the path of a module behind the two
    pointers of a TCPIP_OWNER_MODULE_BASIC_INFO.

--*/

{
    PTCPIP_OWNER_MODULE_BASIC_INFO Info;
    DWORD NameSize;
    DWORD PathSize;
    DWORD Needed;

    NameSize = (lstrlenW(Name) + 1) * sizeof(WCHAR);
    PathSize = (lstrlenW(Path) + 1) * sizeof(WCHAR);
    Needed = sizeof(TCPIP_OWNER_MODULE_BASIC_INFO) + NameSize + PathSize;
    if (*Size < Needed) {
        *Size = Needed;
        return ERROR_INSUFFICIENT_BUFFER;
    }

    Info = (PTCPIP_OWNER_MODULE_BASIC_INFO)Buffer;
    Info->pModuleName = (PWCHAR)(Info + 1);
    Info->pModulePath = (PWCHAR)((PUCHAR)(Info + 1) + NameSize);
    CopyMemory(Info->pModuleName, Name, NameSize);
    CopyMemory(Info->pModulePath, Path, PathSize);
    return NO_ERROR;
}

static
BOOL
FindOwnerModule(
    IN PPROCESS_FUNCTIONS Functions,
    IN HANDLE Process,
    IN HMODULE *Modules,
    IN DWORD Count,
    IN const ULONGLONG *Frames,
    OUT PDWORD Found
    )

/*++

Routine Description:

    This function finds the module of a service host that opened an endpoint:
    of the modules the return addresses are in, innermost first, the last
    that is not one of those every service opens endpoints through.

    N.B. Service Pack 3 also compares the modules with the names of the
         services of the process, to prefer one of the same name, but takes
         the length of a name in characters against one in bytes, so that
         none compares equal. What it returns is what is returned here.

--*/

{
    static const PCWSTR Skipped[] = {
        L"ws2_32.dll",
        L"RPCRT4.dll",
        L"svchost.exe",
        L"ole32.dll",
        L"ntoskrnl.exe",
        L"ipnathlp.dll",
        L"wininet.dll",
        L"rundll32.exe"
    };

    ULONGLONG Base;
    DWORD Frame;
    DWORD Index;
    MODULEINFO Information;
    DWORD Last;
    WCHAR Name[MAX_PATH];
    BOOL Result;
    DWORD Skip;

    Result = FALSE;
    Last = 0;
    for (Frame = 0; Frame < TCPIP_OWNER_FRAMES; Frame += 1) {
        if (Frames[Frame] == 0) {
            continue;
        }

        for (Index = 0; Index < Count; Index += 1) {
            if (Functions->GetModuleInformation(Process,
                                                Modules[Index],
                                                &Information,
                                                sizeof(Information))) {

                Base = (ULONG_PTR)Information.lpBaseOfDll;
                if ((Frames[Frame] >= Base) &&
                    (Frames[Frame] - Base < Information.SizeOfImage)) {

                    break;
                }
            }
        }

        //
        // The first module is the service host itself.
        //

        if ((Index == Count) || (Index == Last)) {
            continue;
        }

        Last = Index;
        if (Functions->GetModuleBaseNameW(Process,
                                          Modules[Index],
                                          Name,
                                          MAX_PATH) == 0) {
            continue;
        }

        for (Skip = 0; Skip < RTL_NUMBER_OF(Skipped); Skip += 1) {
            if (lstrcmpiW(Name, Skipped[Skip]) == 0) {
                break;
            }
        }

        if (Skip == RTL_NUMBER_OF(Skipped)) {
            *Found = Index;
            Result = TRUE;
        }
    }

    return Result;
}

static
DWORD
QueryOwnerNames(
    IN PPROCESS_FUNCTIONS Functions,
    IN HANDLE Process,
    IN const ULONGLONG *Frames,
    OUT PVOID Buffer,
    IN OUT PDWORD Size
    )
{
    DWORD Bytes;
    DWORD Count;
    DWORD Error;
    DWORD Index;
    HMODULE *Modules;
    WCHAR Name[MAX_PATH];
    WCHAR Path[MAX_PATH];

    if (Functions->GetModuleBaseNameW(Process, NULL, Name, MAX_PATH) == 0) {

        //
        // A partial copy is what a process without a user mode gives.
        //

        Error = GetLastError();
        if (Error != ERROR_PARTIAL_COPY) {
            return Error;
        }

        return ReturnOwnerNames(Buffer, Size, L"System", L"System");
    }

    if (lstrcmpiW(Name, L"svchost.exe") != 0) {
        if (Functions->GetModuleFileNameExW(Process,
                                            NULL,
                                            Path,
                                            MAX_PATH) == 0) {
            return GetLastError();
        }

        return ReturnOwnerNames(Buffer, Size, Name, Path);
    }

    Bytes = 0;
    Functions->EnumProcessModules(Process, NULL, 0, &Bytes);
    Modules = HeapAlloc(GetProcessHeap(), 0, Bytes + sizeof(HMODULE));
    if (Modules == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    Count = 0;
    if ((Bytes != 0) &&
        Functions->EnumProcessModules(Process, Modules, Bytes, &Count)) {

        Count = min(Bytes, Count) / sizeof(HMODULE);
    }

    if (!FindOwnerModule(Functions, Process, Modules, Count, Frames, &Index)) {

        //
        // No module of its own: the host stands for the name and the path.
        //

        Error = ReturnOwnerNames(Buffer, Size, Name, Name);

    } else if ((Functions->GetModuleBaseNameW(Process,
                                              Modules[Index],
                                              Name,
                                              MAX_PATH) == 0) ||
               (Functions->GetModuleFileNameExW(Process,
                                                Modules[Index],
                                                Path,
                                                MAX_PATH) == 0)) {

        Error = GetLastError();

    } else {
        Error = ReturnOwnerNames(Buffer, Size, Name, Path);
    }

    HeapFree(GetProcessHeap(), 0, Modules);
    return Error;
}

static
DWORD
GetOwnerModule(
    IN CONST VOID *Entry,
    IN DWORD EntrySize,
    IN ULONG_PTR PidOffset,
    IN ULONG_PTR FramesOffset,
    IN TCPIP_OWNER_MODULE_INFO_CLASS Class,
    OUT PVOID Buffer,
    IN OUT PDWORD Size
    )

/*++

Routine Description:

    This function returns the name and path of the module that made a
    connection or endpoint: the program of its process or, in a service host,
    the DLL of the service.

Return Value:

    ERROR_NOT_FOUND for an entry without a process, ERROR_INSUFFICIENT_BUFFER
    if the buffer does not hold the names, or another Win32 error.

--*/

{
    BOOLEAN Enabled;
    DWORD Error;
    PROCESS_FUNCTIONS Functions;
    HANDLE Process;
    DWORD ProcessId;
    NTSTATUS Status;

    if ((Entry == NULL) ||
        (Class != TCPIP_OWNER_MODULE_INFO_BASIC) ||
        (Size == NULL) ||
        IsBadReadPtr(Entry, EntrySize) ||
        IsBadWritePtr(Size, sizeof(DWORD)) ||
        IsBadWritePtr(Buffer, *Size)) {

        return ERROR_INVALID_PARAMETER;
    }

    ProcessId = *(PDWORD)((PUCHAR)Entry + PidOffset);
    if (ProcessId == 0) {
        return ERROR_NOT_FOUND;
    }

    Functions.Library = LoadLibraryW(L"psapi.dll");
    if (Functions.Library == NULL) {
        return GetLastError();
    }

    *(FARPROC *)&Functions.EnumProcessModules =
        GetProcAddress(Functions.Library, "EnumProcessModules");
    *(FARPROC *)&Functions.GetModuleInformation =
        GetProcAddress(Functions.Library, "GetModuleInformation");
    *(FARPROC *)&Functions.GetModuleBaseNameW =
        GetProcAddress(Functions.Library, "GetModuleBaseNameW");
    *(FARPROC *)&Functions.GetModuleFileNameExW =
        GetProcAddress(Functions.Library, "GetModuleFileNameExW");

    if ((Functions.EnumProcessModules == NULL) ||
        (Functions.GetModuleInformation == NULL) ||
        (Functions.GetModuleBaseNameW == NULL) ||
        (Functions.GetModuleFileNameExW == NULL)) {

        Error = ERROR_PROC_NOT_FOUND;

    } else {

        //
        // Processes of other users need the privilege to debug, which is
        // put back as it was.
        //

        Status = RtlAdjustPrivilege(SE_DEBUG_PRIVILEGE, TRUE, FALSE, &Enabled);
        Process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                              FALSE,
                              ProcessId);

        if (Process == NULL) {
            Error = GetLastError();

        } else {
            Error = QueryOwnerNames(&Functions,
                                    Process,
                                    (const ULONGLONG *)((PUCHAR)Entry +
                                                        FramesOffset),
                                    Buffer,
                                    Size);

            CloseHandle(Process);
        }

        if (NT_SUCCESS(Status) && !Enabled) {
            RtlAdjustPrivilege(SE_DEBUG_PRIVILEGE, FALSE, FALSE, &Enabled);
        }
    }

    FreeLibrary(Functions.Library);
    return Error;
}

DWORD
WINAPI
GetOwnerModuleFromTcpEntry(
    IN PMIB_TCPROW_OWNER_MODULE Entry,
    IN TCPIP_OWNER_MODULE_INFO_CLASS Class,
    OUT PVOID Buffer,
    IN OUT PDWORD Size
    )
{
    return GetOwnerModule(Entry,
                          sizeof(*Entry),
                          FIELD_OFFSET(MIB_TCPROW_OWNER_MODULE, dwOwningPid),
                          FIELD_OFFSET(MIB_TCPROW_OWNER_MODULE, OwningModuleInfo),
                          Class,
                          Buffer,
                          Size);
}

DWORD
WINAPI
GetOwnerModuleFromTcp6Entry(
    IN PMIB_TCP6ROW_OWNER_MODULE Entry,
    IN TCPIP_OWNER_MODULE_INFO_CLASS Class,
    OUT PVOID Buffer,
    IN OUT PDWORD Size
    )
{
    return GetOwnerModule(Entry,
                          sizeof(*Entry),
                          FIELD_OFFSET(MIB_TCP6ROW_OWNER_MODULE, dwOwningPid),
                          FIELD_OFFSET(MIB_TCP6ROW_OWNER_MODULE, OwningModuleInfo),
                          Class,
                          Buffer,
                          Size);
}

DWORD
WINAPI
GetOwnerModuleFromUdpEntry(
    IN PMIB_UDPROW_OWNER_MODULE Entry,
    IN TCPIP_OWNER_MODULE_INFO_CLASS Class,
    OUT PVOID Buffer,
    IN OUT PDWORD Size
    )
{
    return GetOwnerModule(Entry,
                          sizeof(*Entry),
                          FIELD_OFFSET(MIB_UDPROW_OWNER_MODULE, dwOwningPid),
                          FIELD_OFFSET(MIB_UDPROW_OWNER_MODULE, OwningModuleInfo),
                          Class,
                          Buffer,
                          Size);
}

DWORD
WINAPI
GetOwnerModuleFromUdp6Entry(
    IN PMIB_UDP6ROW_OWNER_MODULE Entry,
    IN TCPIP_OWNER_MODULE_INFO_CLASS Class,
    OUT PVOID Buffer,
    IN OUT PDWORD Size
    )
{
    return GetOwnerModule(Entry,
                          sizeof(*Entry),
                          FIELD_OFFSET(MIB_UDP6ROW_OWNER_MODULE, dwOwningPid),
                          FIELD_OFFSET(MIB_UDP6ROW_OWNER_MODULE, OwningModuleInfo),
                          Class,
                          Buffer,
                          Size);
}

BOOL
WINAPI
CancelIPChangeNotify(
    IN LPOVERLAPPED Overlapped
    )

/*++

Routine Description:

    This function cancels a request of NotifyAddrChange or NotifyRouteChange,
    which completes with ERROR_OPERATION_ABORTED.

Arguments:

    Overlapped - Supplies the OVERLAPPED the request was made with.

Return Value:

    TRUE if the request was cancelled; if not, GetLastError has the reason
    (ERROR_INVALID_PARAMETER for one that is not pending).

--*/

{
    DWORD Returned;

    return DeviceIoControl(ChangeNotificationHandle,
                           IOCTL_IP_CANCEL_CHANGE_NOTIFY,
                           &Overlapped,
                           sizeof(Overlapped),
                           NULL,
                           0,
                           &Returned,
                           NULL);
}
