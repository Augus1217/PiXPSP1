/*++

Module Name:

    sp3.c

Abstract:

    The functions of the DHCP client that Windows XP has since Service Pack 2
    and 3, both halves: those that programs call, and what the service does
    for them. In Service Pack 3 the two talk over RPC; here they use a pipe.
    Written from the behaviour of Service Pack 3's dhcpcsvc.dll.

    It is not the pipe of the older functions (apinmp.c): the users of this
    computer may use two of these functions, and the older pipe is only for
    administrators, believes the sizes it is sent and is served by the thread
    that also renews the leases.

    A request is the room for the reply, then the structure below and its data.
    The answer is the status, the size of the reply, and the reply.

--*/

#include "precomp.h"
#include <rpc.h>
#include <dhcpglobal.h>
#include <dhcploc.h>
#include <dhcppro.h>
#include <dhcpcsdk.h>
#include <apiimpl.h>
#include <apiappl.h>
#include <optchg.h>
#include <iphlpapi.h>
#include <sddl.h>
#include "sp3.h"

#define SP3_PIPE_NAME           L"\\\\.\\pipe\\DhcpClientState"
#define SP3_PIPE_WAIT           5000            // for a program to write or read

#define MAX_REQUEST             0x100000
#define MAX_REPLY               0x100000

#define MAX_ADAPTER_NAME        0x100           // what Service Pack 3 allows
#define MAX_REPLY_TRIES         8

//
// Rights, as Service Pack 3 has them: everything for the system, the
// administrators, power users, network operators and the two service
// accounts, reading for the users of this computer.
//

#define SP3_RIGHT_READ          0x00000001
#define SP3_RIGHT_ALL           0x001fffff

#define SP3_SECURITY \
    L"O:SYG:SY" \
    L"D:(A;;0x1fffff;;;SY)(A;;0x1fffff;;;BA)(A;;0x1fffff;;;PU)" \
    L"(A;;0x1fffff;;;LS)(A;;0x1fffff;;;NS)(A;;0x1fffff;;;NO)" \
    L"(D;;0x1fffff;;;NU)(A;;0x1;;;BU)"

//
// The same groups may open the pipe; nobody may from another computer, and only
// the system may make another instance of it.
//

#define SP3_PIPE_SECURITY \
    L"O:SYG:SY" \
    L"D:(D;;GA;;;NU)(A;;GA;;;SY)(A;;0x12019b;;;BA)(A;;0x12019b;;;PU)" \
    L"(A;;0x12019b;;;LS)(A;;0x12019b;;;NS)(A;;0x12019b;;;NO)(A;;0x12019b;;;BU)"

//
// The wire form of an option: this, then Size bytes.
//

typedef struct _SP3_OPTION {
    DWORD Id;
    DWORD IsVendor;
    DWORD Size;                                 // (DWORD)-1: there is none
} SP3_OPTION, *PSP3_OPTION;

typedef struct _SP3_REQUEST {
    DWORD Room;                                 // for the reply
    DWORD OpCode;
    DWORD Operation;                            // or the types of states
    DWORD NameSize;                             // the name of the adapter or of the
                                                // notification, right behind this
    DWORD ClassSize;                            // the class ID, behind the name
    DWORD Count;                                // the options, behind the class
} SP3_REQUEST, *PSP3_REQUEST;

typedef struct _SP3_REPLY {
    DWORD Status;
    DWORD Size;                                 // also when it did not fit
} SP3_REPLY, *PSP3_REPLY;

//
// A program that waits for a state: one of these for every type it named.
//

typedef struct _SP3_NOTIFICATION {
    LIST_ENTRY Links;
    HANDLE Event;
    LPWSTR Descriptor;
    WORD Type;
    LPWSTR Names;                               // adapter names, one behind the other
    DWORD NamesLength;                          // in characters
    DWORD Count;
} SP3_NOTIFICATION, *PSP3_NOTIFICATION;

CRITICAL_SECTION Sp3Lock;
LIST_ENTRY Sp3Notifications;
PSECURITY_DESCRIPTOR Sp3Security;
BOOL Sp3Ready;                                  // the three above are there, for good

HANDLE Sp3Thread;
HANDLE Sp3Stop;

DWORD
WINAPI
Sp3ServerThread(
    IN LPVOID Context
    );


DWORD
DhcpSp3Initialize(
    VOID
    )

/*++

Routine Description:

    Called when the service starts.

--*/

{
    DWORD Error, ThreadId;
    HANDLE Pipe;
    SECURITY_ATTRIBUTES Attributes;

    if (!Sp3Ready) {

        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                SP3_SECURITY, SDDL_REVISION_1, &Sp3Security, NULL)) {
            return GetLastError();
        }

        try {
            InitializeCriticalSection(&Sp3Lock);
        } except (EXCEPTION_EXECUTE_HANDLER) {
            LocalFree(Sp3Security);
            Sp3Security = NULL;
            return ERROR_NOT_ENOUGH_MEMORY;
        }

        InitializeListHead(&Sp3Notifications);
        Sp3Ready = TRUE;
    }

    //
    // The first instance, or not at all: nobody else is to answer in the name
    // of the service.
    //

    Attributes.nLength = sizeof(Attributes);
    Attributes.lpSecurityDescriptor = NULL;
    Attributes.bInheritHandle = FALSE;

    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            SP3_PIPE_SECURITY, SDDL_REVISION_1, &Attributes.lpSecurityDescriptor, NULL)) {
        return GetLastError();
    }

    Pipe = CreateNamedPipeW(SP3_PIPE_NAME,
                            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
                            1, 0x1000, 0x1000, 10, &Attributes);
    Error = GetLastError();
    LocalFree(Attributes.lpSecurityDescriptor);

    if (Pipe == INVALID_HANDLE_VALUE) {
        return Error;
    }

    Sp3Stop = CreateEventW(NULL, TRUE, FALSE, NULL);

    if (Sp3Stop == NULL) {
        Error = GetLastError();
        CloseHandle(Pipe);
        return Error;
    }

    Sp3Thread = CreateThread(NULL, 0, Sp3ServerThread, Pipe, 0, &ThreadId);

    if (Sp3Thread == NULL) {
        Error = GetLastError();
        CloseHandle(Pipe);
        CloseHandle(Sp3Stop);
        Sp3Stop = NULL;
        return Error;
    }

    return ERROR_SUCCESS;
}


VOID
DhcpSp3Stop(
    VOID
    )

/*++

Routine Description:

    Called when the service stops, before it gives up its adapters: no request
    is carried out after this.

--*/

{
    if (Sp3Thread) {
        SetEvent(Sp3Stop);
        WaitForSingleObject(Sp3Thread, INFINITE);
        CloseHandle(Sp3Thread);
        CloseHandle(Sp3Stop);
        Sp3Thread = NULL;
        Sp3Stop = NULL;
    }
}


VOID
Sp3FreeNotification(
    IN PSP3_NOTIFICATION Entry
    )
{
    if (Entry->Event) {
        CloseHandle(Entry->Event);
    }

    if (Entry->Names) {
        LocalFree(Entry->Names);
    }

    if (Entry->Descriptor) {
        LocalFree(Entry->Descriptor);
    }

    LocalFree(Entry);
}


VOID
DhcpSp3Cleanup(
    VOID
    )

/*++

Routine Description:

    Called when the service has stopped: whoever waits for that is told, then
    all are forgotten.

--*/

{
    if (!Sp3Ready) {
        return;
    }

    DhcpSp3Stop();
    DhcpSp3NotifyState(DHCP_STATE_SERVICE_STOPPED, NULL);

    EnterCriticalSection(&Sp3Lock);

    while (!IsListEmpty(&Sp3Notifications)) {
        Sp3FreeNotification(
            CONTAINING_RECORD(RemoveHeadList(&Sp3Notifications), SP3_NOTIFICATION, Links));
    }

    LeaveCriticalSection(&Sp3Lock);
}


//
// The service: access
//

DWORD
Sp3CheckAccess(
    IN HANDLE Pipe,
    IN DWORD OpCode
    )

/*++

Routine Description:

    Says whether the program at the other end of the pipe may ask for this.

--*/

{
    GENERIC_MAPPING Mapping = { SP3_RIGHT_READ, SP3_RIGHT_ALL, SP3_RIGHT_READ, SP3_RIGHT_ALL };
    PRIVILEGE_SET Privileges;
    DWORD PrivilegesSize = sizeof(Privileges);
    DWORD Desired, Granted, Error;
    HANDLE Token;
    BOOL Allowed;

    Desired = SP3_RIGHT_ALL;

    if (OpCode == Sp3CachedParamsOpCode || OpCode == Sp3AdaptersOpCode) {
        Desired = SP3_RIGHT_READ;
    }

    if (!ImpersonateNamedPipeClient(Pipe)) {
        return GetLastError();
    }

    Error = ERROR_SUCCESS;
    if (!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &Token)) {
        Error = GetLastError();
    }

    if (!RevertToSelf()) {

        //
        // Nothing may be done in the name of the caller.
        //

        if (Error == ERROR_SUCCESS) {
            CloseHandle(Token);
        }

        return GetLastError();
    }

    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    if (!AccessCheck(Sp3Security, Token, Desired, &Mapping, &Privileges,
                     &PrivilegesSize, &Granted, &Allowed)) {
        Error = GetLastError();
    } else if (!Allowed) {
        Error = ERROR_ACCESS_DENIED;
    }

    CloseHandle(Token);
    return Error;
}


//
// The service: states of connections
//

DWORD
DhcpSp3NotifyState(
    IN WORD Type,
    IN LPWSTR AdapterName OPTIONAL
    )

/*++

Routine Description:

    Notes the adapter for every program that waits for this type and sets its
    event.

--*/

{
    PLIST_ENTRY Next;
    PSP3_NOTIFICATION Entry;
    LPWSTR Names;
    DWORD Length;

    if (AdapterName == NULL && Type != DHCP_STATE_SERVICE_STOPPED) {
        return ERROR_INVALID_PARAMETER;
    }

    if (!Sp3Ready) {
        return ERROR_SUCCESS;
    }

    EnterCriticalSection(&Sp3Lock);

    for (Next = Sp3Notifications.Flink; Next != &Sp3Notifications; Next = Next->Flink) {

        Entry = CONTAINING_RECORD(Next, SP3_NOTIFICATION, Links);

        if (Entry->Type != Type) {
            continue;
        }

        if (Type != DHCP_STATE_SERVICE_STOPPED) {

            Length = wcslen(AdapterName) + 1;
            Names = LocalAlloc(0, (Entry->NamesLength + Length) * sizeof(WCHAR));

            if (Names == NULL) {
                LeaveCriticalSection(&Sp3Lock);
                return ERROR_NOT_ENOUGH_MEMORY;
            }

            if (Entry->Names) {
                memcpy(Names, Entry->Names, Entry->NamesLength * sizeof(WCHAR));
                LocalFree(Entry->Names);
            }

            memcpy(Names + Entry->NamesLength, AdapterName, Length * sizeof(WCHAR));
            Entry->Names = Names;
            Entry->NamesLength += Length;
            Entry->Count += 1;
        }

        SetEvent(Entry->Event);
    }

    LeaveCriticalSection(&Sp3Lock);
    return ERROR_SUCCESS;
}


DWORD
Sp3RegisterState(
    IN DWORD Types,
    OUT LPBYTE Reply,
    IN OUT LPDWORD ReplySize
    )

/*++

Routine Description:

    Makes an event with a name nobody can guess and gives the name back.

--*/

{
    SECURITY_ATTRIBUTES Attributes = { sizeof(SECURITY_ATTRIBUTES), Sp3Security, FALSE };
    LIST_ENTRY New;
    PSP3_NOTIFICATION Entry;
    LPWSTR Name;
    DWORD Size, Type, Error;
    HANDLE Event;
    UUID Uuid;

    if ((Types & DHCP_STATE_VALID) == 0) {
        return ERROR_INVALID_PARAMETER;
    }

    if (UuidCreate(&Uuid) != RPC_S_OK || UuidToStringW(&Uuid, &Name) != RPC_S_OK) {
        return ERROR_INTERNAL_ERROR;
    }

    Size = (wcslen(Name) + 1) * sizeof(WCHAR);

    if (*ReplySize < Size) {
        *ReplySize = Size;
        RpcStringFreeW(&Name);
        return ERROR_MORE_DATA;
    }

    Event = CreateEventW(&Attributes, FALSE, FALSE, Name);

    if (Event == NULL) {
        Error = GetLastError();
        RpcStringFreeW(&Name);
        return Error;
    }

    InitializeListHead(&New);
    Error = ERROR_SUCCESS;

    for (Type = 1; Type & DHCP_STATE_VALID; Type <<= 1) {

        if ((Types & Type) == 0) {
            continue;
        }

        Entry = LocalAlloc(LPTR, sizeof(*Entry));

        if (Entry == NULL) {
            Error = ERROR_NOT_ENOUGH_MEMORY;
            break;
        }

        InsertHeadList(&New, &Entry->Links);
        Entry->Type = (WORD)Type;
        Entry->Descriptor = LocalAlloc(0, Size);

        if (Entry->Descriptor == NULL) {
            Error = ERROR_NOT_ENOUGH_MEMORY;
            break;
        }

        memcpy(Entry->Descriptor, Name, Size);

        if (!DuplicateHandle(GetCurrentProcess(), Event, GetCurrentProcess(),
                             &Entry->Event, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
            Entry->Event = NULL;
            Error = GetLastError();
            break;
        }
    }

    EnterCriticalSection(&Sp3Lock);

    while (!IsListEmpty(&New)) {

        Entry = CONTAINING_RECORD(RemoveTailList(&New), SP3_NOTIFICATION, Links);

        if (Error == ERROR_SUCCESS) {
            InsertHeadList(&Sp3Notifications, &Entry->Links);
        } else {
            Sp3FreeNotification(Entry);
        }
    }

    LeaveCriticalSection(&Sp3Lock);

    //
    // The event lives on in the entries until the program has opened it.
    //

    CloseHandle(Event);

    if (Error == ERROR_SUCCESS) {
        memcpy(Reply, Name, Size);
        *ReplySize = Size;
    }

    RpcStringFreeW(&Name);
    return Error;
}


DWORD
Sp3DeRegisterState(
    IN DWORD Types,
    IN LPWSTR Descriptor
    )
{
    PLIST_ENTRY Next;
    PSP3_NOTIFICATION Entry;
    DWORD Error;

    //
    // (Service Pack 3 does not count the type of the stopped service here:
    // that one alone is an error.)
    //

    if ((Types & (DHCP_STATE_VALID & ~DHCP_STATE_SERVICE_STOPPED)) == 0) {
        return ERROR_INVALID_PARAMETER;
    }

    Error = ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&Sp3Lock);

    for (Next = Sp3Notifications.Flink; Next != &Sp3Notifications; ) {

        Entry = CONTAINING_RECORD(Next, SP3_NOTIFICATION, Links);
        Next = Next->Flink;

        if ((Entry->Type & Types) && wcscmp(Entry->Descriptor, Descriptor) == 0) {
            RemoveEntryList(&Entry->Links);
            Sp3FreeNotification(Entry);
            Error = ERROR_SUCCESS;
        }
    }

    LeaveCriticalSection(&Sp3Lock);
    return Error;
}


DWORD
Sp3GetStates(
    IN LPWSTR Descriptor,
    OUT LPBYTE Reply,
    IN OUT LPDWORD ReplySize
    )

/*++

Routine Description:

    Gives what was noted for a program: for every type, the type, the number
    of adapters, the length of their names and the names. It is forgotten
    here once it has been given.

--*/

{
    PLIST_ENTRY Next;
    PSP3_NOTIFICATION Entry;
    DWORD Size, Header[3];
    BOOL Found;

    EnterCriticalSection(&Sp3Lock);

    Size = 0;
    Found = FALSE;

    for (Next = Sp3Notifications.Flink; Next != &Sp3Notifications; Next = Next->Flink) {
        Entry = CONTAINING_RECORD(Next, SP3_NOTIFICATION, Links);
        if (wcscmp(Entry->Descriptor, Descriptor) == 0) {
            Found = TRUE;
            Size += sizeof(Header) + Entry->NamesLength * sizeof(WCHAR);
        }
    }

    if (!Found || Size > *ReplySize) {
        LeaveCriticalSection(&Sp3Lock);
        *ReplySize = Size;
        return Found ? ERROR_MORE_DATA : ERROR_INVALID_PARAMETER;
    }

    for (Next = Sp3Notifications.Flink; Next != &Sp3Notifications; Next = Next->Flink) {

        Entry = CONTAINING_RECORD(Next, SP3_NOTIFICATION, Links);

        if (wcscmp(Entry->Descriptor, Descriptor) != 0) {
            continue;
        }

        Header[0] = Entry->Type;
        Header[1] = Entry->Count;
        Header[2] = Entry->NamesLength * sizeof(WCHAR);
        memcpy(Reply, Header, sizeof(Header));
        Reply += sizeof(Header);

        if (Entry->Names) {
            memcpy(Reply, Entry->Names, Header[2]);
            Reply += Header[2];
            LocalFree(Entry->Names);
        }

        Entry->Names = NULL;
        Entry->NamesLength = 0;
        Entry->Count = 0;
    }

    LeaveCriticalSection(&Sp3Lock);
    *ReplySize = Size;
    return ERROR_SUCCESS;
}


//
// The service: adapters and options
//

DWORD
Sp3GetAdapters(
    OUT LPBYTE Reply,
    IN OUT LPDWORD ReplySize
    )
{
    PLIST_ENTRY Next;
    PDHCP_CONTEXT DhcpContext;
    DWORD Size, Length, Error;

    LOCK_RENEW_LIST();

    Size = 0;
    Error = ERROR_SUCCESS;

    for (Next = DhcpGlobalNICList.Flink; Next != &DhcpGlobalNICList; Next = Next->Flink) {

        DhcpContext = CONTAINING_RECORD(Next, DHCP_CONTEXT, NicListEntry);
        Length = (wcslen(DhcpAdapterName(DhcpContext)) + 1) * sizeof(WCHAR);

        if (Size + Length <= *ReplySize) {
            memcpy(Reply + Size, DhcpAdapterName(DhcpContext), Length);
        } else {
            Error = ERROR_MORE_DATA;
        }

        Size += Length;
    }

    UNLOCK_RENEW_LIST();

    *ReplySize = Size;
    return Error;
}


DWORD
Sp3SetSendOptions(
    IN PDHCP_CONTEXT DhcpContext,
    IN DWORD Operation,
    IN LPBYTE Class,
    IN DWORD ClassSize,
    IN DWORD Count,
    IN LPBYTE Data,
    OUT LPBYTE Reply,
    IN OUT LPDWORD ReplySize
    )

/*++

Routine Description:

    Adds options to what the adapter sends to the server (operation 1), takes
    them away again (3) or says how much room a message has left (2).

--*/

{
    SP3_OPTION Header;
    PDHCP_OPTION Option;
    PDHCP_OPTION_DEF Definition;
    DHCP_OPTION Saved;
    LPBYTE Counted;
    DWORD Used, Error, i;

    if (Operation == 2) {

        Error = DhcpMeasureRequest(DhcpContext, &Used);

        if (Error == ERROR_SUCCESS) {

            if (Used >= DHCP_SEND_MESSAGE_SIZE) {
                Error = ERROR_MORE_DATA;
                Used = DHCP_SEND_MESSAGE_SIZE;
            }

            if (*ReplySize >= sizeof(DWORD)) {
                *(DWORD UNALIGNED *)Reply = DHCP_SEND_MESSAGE_SIZE - Used;
                *ReplySize = sizeof(DWORD);
            }
        }

        return Error;
    }

    for (i = 0; i < Count; i += 1) {

        memcpy(&Header, Data, sizeof(Header));
        Data += sizeof(Header);

        Option = DhcpFindOption(&DhcpContext->SendOptionsList, Header.Id,
                                Header.IsVendor, Class, ClassSize, 0);

        //
        // An option of a class holds a reference to it, which the end of the
        // list gives back (DhcpDestroyOptionsList): so does this.
        //

        if (Option) {
            Error = DhcpDelOption(Option);
            if (Error != ERROR_SUCCESS) {
                return Error;
            }

            if (Class) {
                LOCK_OPTIONS_LIST();
                DhcpDelClass(&DhcpGlobalClassesList, Class, ClassSize);
                UNLOCK_OPTIONS_LIST();
            }
        }

        if (Operation == 1) {

            if (Header.Size == (DWORD)-1) {
                return ERROR_INVALID_PARAMETER;
            }

            if (Class) {
                LOCK_OPTIONS_LIST();
                Counted = DhcpAddClass(&DhcpGlobalClassesList, Class, ClassSize);
                UNLOCK_OPTIONS_LIST();

                if (Counted == NULL) {
                    return ERROR_NOT_ENOUGH_MEMORY;
                }
            }

            Error = DhcpAddOption(&DhcpContext->SendOptionsList, Header.Id,
                                  Header.IsVendor, Class, ClassSize, 0,
                                  Data, Header.Size, 0);
            if (Error != ERROR_SUCCESS) {

                if (Class) {
                    LOCK_OPTIONS_LIST();
                    DhcpDelClass(&DhcpGlobalClassesList, Class, ClassSize);
                    UNLOCK_OPTIONS_LIST();
                }

                return Error;
            }
        }

        //
        // The option of network access protection is also kept in the
        // registry, at the place its definition gives.
        //

        if (Header.Id == 0xdc) {

            LOCK_OPTIONS_LIST();
            Definition = DhcpFindOptionDef(&DhcpGlobalOptionDefList, Header.Id,
                                           Header.IsVendor, Class, ClassSize);

            if (Definition == NULL || Definition->RegSendLoc == NULL) {
                Error = ERROR_FILE_NOT_FOUND;
            } else {
                RtlZeroMemory(&Saved, sizeof(Saved));
                Saved.OptionId = Header.Id;
                Saved.IsVendor = Header.IsVendor;
                Saved.ClassName = Class;
                Saved.ClassLen = ClassSize;

                if (Operation == 1) {
                    Saved.Data = Data;
                    Saved.DataLen = Header.Size;
                }

                Error = DhcpRegSaveOptionAtLocationEx(&Saved, DhcpAdapterName(DhcpContext),
                                                      Definition->RegSendLoc,
                                                      Definition->RegValueType);
            }

            UNLOCK_OPTIONS_LIST();

            if (Error != ERROR_SUCCESS) {
                return Error;
            }
        }

        if (Header.Size != (DWORD)-1) {
            Data += Header.Size;
        }
    }

    return ERROR_SUCCESS;
}


DWORD
Sp3GetCachedParams(
    IN PDHCP_CONTEXT DhcpContext,
    IN LPBYTE Class,
    IN DWORD ClassSize,
    IN DWORD Count,
    IN LPBYTE Data,
    OUT LPBYTE Reply,
    IN OUT LPDWORD ReplySize
    )

/*++

Routine Description:

    Gives options the server sent before, without asking it again. One that is
    not there comes back empty.

--*/

{
    SP3_OPTION Header;
    PDHCP_OPTION Option;
    DWORD Size, i;

    Size = 0;

    for (i = 0; i < Count; i += 1) {

        memcpy(&Header, Data, sizeof(Header));
        Data += sizeof(Header);

        Option = DhcpFindOption(&DhcpContext->RecdOptionsList, Header.Id,
                                Header.IsVendor, Class, ClassSize, 0);
        Header.Size = Option ? Option->DataLen : (DWORD)-1;

        if (Size + sizeof(Header) <= *ReplySize) {
            memcpy(Reply + Size, &Header, sizeof(Header));
        }

        Size += sizeof(Header);

        if (Option) {
            if (Size + Option->DataLen <= *ReplySize) {
                memcpy(Reply + Size, Option->Data, Option->DataLen);
            }

            Size += Option->DataLen;
        }
    }

    i = *ReplySize;
    *ReplySize = Size;
    return Size > i ? ERROR_MORE_DATA : ERROR_SUCCESS;
}


BOOL
Sp3CheckOptions(
    IN PSP3_REQUEST Request,
    IN LPBYTE Data,
    IN DWORD Size,
    IN BOOL DataRequired
    )

/*++

Routine Description:

    A program sends these bytes: see that every length stays inside them.
    An option that is to be added has data (DataRequired): the size that
    stands for "none" is no length, and nothing may take it for one.

--*/

{
    SP3_OPTION Header;
    DWORD i;

    if (Request->ClassSize > Size) {
        return FALSE;
    }

    Data += Request->ClassSize;
    Size -= Request->ClassSize;

    for (i = 0; i < Request->Count; i += 1) {

        if (Size < sizeof(Header)) {
            return FALSE;
        }

        memcpy(&Header, Data, sizeof(Header));
        Data += sizeof(Header);
        Size -= sizeof(Header);

        if (Header.Size == (DWORD)-1) {

            if (DataRequired) {
                return FALSE;
            }

        } else {

            if (Header.Size > Size) {
                return FALSE;
            }

            Data += Header.Size;
            Size -= Header.Size;
        }
    }

    return TRUE;
}


DWORD
Sp3ProcessRequest(
    IN LPBYTE Request,
    IN DWORD RequestSize,
    OUT LPBYTE Reply,
    IN OUT LPDWORD ReplySize
    )

/*++

Routine Description:

    Carries out a request of these functions.

--*/

{
    SP3_REQUEST Header;
    WCHAR Name[MAX_ADAPTER_NAME + 1];
    PDHCP_CONTEXT DhcpContext;
    LPBYTE Class, Options;
    DWORD Error, Room;
    BOOL Reconnect, Adding;

    Room = *ReplySize;
    *ReplySize = 0;

    memcpy(&Header, Request, sizeof(Header));
    Request += sizeof(Header);
    RequestSize -= sizeof(Header);

    if (Header.NameSize > RequestSize || Header.NameSize % sizeof(WCHAR)) {
        return ERROR_INVALID_PARAMETER;
    }

    if (Header.NameSize > MAX_ADAPTER_NAME * sizeof(WCHAR)) {
        return ERROR_BUFFER_OVERFLOW;
    }

    RtlZeroMemory(Name, sizeof(Name));
    memcpy(Name, Request, Header.NameSize);

    Class = Request + Header.NameSize;

    //
    // The functions of dhcpcsvc.dll refuse these too, but a program can write
    // to the pipe without them.
    //

    Adding = FALSE;

    if (Header.OpCode == Sp3SetSendOptionsOpCode) {

        if (Header.Operation < 1 || Header.Operation > 3) {
            return ERROR_INVALID_PARAMETER;
        }

        Adding = (Header.Operation == 1);
    }

    if (!Sp3CheckOptions(&Header, Class, RequestSize - Header.NameSize, Adding)) {
        return ERROR_INVALID_PARAMETER;
    }

    Options = Class + Header.ClassSize;

    switch (Header.OpCode) {

    case Sp3RegisterStateOpCode:
        *ReplySize = Room;
        Error = Sp3RegisterState(Header.Operation, Reply, ReplySize);
        goto Done;

    case Sp3DeRegisterStateOpCode:
        return Sp3DeRegisterState(Header.Operation, Name);

    case Sp3StateOpCode:
        *ReplySize = Room;
        Error = Sp3GetStates(Name, Reply, ReplySize);
        goto Done;

    case Sp3AdaptersOpCode:
        *ReplySize = Room;
        Error = Sp3GetAdapters(Reply, ReplySize);
        goto Done;

    case Sp3SetSendOptionsOpCode:
    case Sp3CachedParamsOpCode:
    case Sp3MediaReconnectedOpCode:
        break;

    default:
        return ERROR_INVALID_PARAMETER;
    }

    if (Name[0] == L'\0') {
        return ERROR_INVALID_PARAMETER;
    }

    //
    // The rest is about one adapter.
    //

    LOCK_RENEW_LIST();
    DhcpContext = FindDhcpContextOnNicList(Name, INVALID_INTERFACE_CONTEXT);

    if (DhcpContext) {
        InterlockedIncrement(&DhcpContext->RefCount);
    }

    UNLOCK_RENEW_LIST();

    if (DhcpContext == NULL) {
        return ERROR_FILE_NOT_FOUND;
    }

    Reconnect = (Header.OpCode == Sp3MediaReconnectedOpCode);
    Error = LockDhcpContext(DhcpContext, Reconnect);

    if (Error != WAIT_OBJECT_0) {
        Error = GetLastError();

    } else {

        if (DhcpContext->RefCount <= 1) {
            Error = ERROR_FILE_NOT_FOUND;

        } else {

            if (Header.ClassSize == 0) {
                Class = NULL;

                if (DhcpContext->ClassId && DhcpContext->ClassIdLength) {
                    Class = DhcpContext->ClassId;
                    Header.ClassSize = DhcpContext->ClassIdLength;
                }
            }

            //
            // The options of a class are found by the address of its name,
            // of which the service keeps one copy and counts who uses it
            // (DhcpAddClass). The name in the request is not that copy, and
            // is gone with the request. This reference is for the request;
            // an option that is added takes its own.
            //

            if (Class != NULL) {

                LOCK_OPTIONS_LIST();
                Class = DhcpAddClass(&DhcpGlobalClassesList, Class, Header.ClassSize);
                UNLOCK_OPTIONS_LIST();

                if (Class == NULL) {
                    Error = ERROR_NOT_ENOUGH_MEMORY;
                    goto Unlock;
                }
            }

            LOCK_RENEW_LIST();

            switch (Header.OpCode) {

            case Sp3SetSendOptionsOpCode:
                *ReplySize = Room;
                Error = Sp3SetSendOptions(DhcpContext, Header.Operation, Class,
                                          Header.ClassSize, Header.Count, Options,
                                          Reply, ReplySize);
                if (Header.Operation != 2 || Error != ERROR_SUCCESS) {
                    *ReplySize = 0;
                }
                break;

            case Sp3CachedParamsOpCode:
                *ReplySize = Room;
                Error = Sp3GetCachedParams(DhcpContext, Class, Header.ClassSize,
                                           Header.Count, Options, Reply, ReplySize);
                break;

            default:
                Error = ProcessMediaConnectEvent(DhcpContext, IP_MEDIA_CONNECT);
                break;
            }

            UNLOCK_RENEW_LIST();

            if (Class != NULL) {
                LOCK_OPTIONS_LIST();
                DhcpDelClass(&DhcpGlobalClassesList, Class, Header.ClassSize);
                UNLOCK_OPTIONS_LIST();
            }
        }

Unlock:

        UnlockDhcpContext(DhcpContext);
    }

    if (InterlockedDecrement(&DhcpContext->RefCount) == 0) {
        DhcpDestroyContext(DhcpContext);
    }

Done:

    //
    // (only "more data" says in its reply how much)
    //

    if (Error != ERROR_SUCCESS && Error != ERROR_MORE_DATA) {
        *ReplySize = 0;
    }

    return Error;
}


//
// The service: the pipe
//

BOOL
Sp3PipeTransfer(
    IN HANDLE Pipe,
    IN BOOL Write,
    IN OUT LPBYTE Buffer,
    IN DWORD Size,
    IN HANDLE Event,
    OUT LPDWORD Transferred
    )

/*++

Routine Description:

    One read or write, for a limited time only: a program that connects and
    then does nothing must not keep the others out.

--*/

{
    OVERLAPPED Overlapped;
    HANDLE Handles[2];
    BOOL Success;

    RtlZeroMemory(&Overlapped, sizeof(Overlapped));
    Overlapped.hEvent = Event;
    ResetEvent(Event);

    if (Write) {
        Success = WriteFile(Pipe, Buffer, Size, Transferred, &Overlapped);
    } else {
        Success = ReadFile(Pipe, Buffer, Size, Transferred, &Overlapped);
    }

    //
    // (Only a part of a message read is no failure, but the count is then in
    // the result of the operation alone.)
    //

    if (!Success && GetLastError() != ERROR_IO_PENDING && GetLastError() != ERROR_MORE_DATA) {
        return FALSE;
    }

    Handles[0] = Event;
    Handles[1] = Sp3Stop;

    if (WaitForMultipleObjects(2, Handles, FALSE, SP3_PIPE_WAIT) != WAIT_OBJECT_0) {
        CancelIo(Pipe);
    }

    return GetOverlappedResult(Pipe, &Overlapped, Transferred, TRUE);
}


VOID
Sp3Serve(
    IN HANDLE Pipe,
    IN HANDLE Event
    )

/*++

Routine Description:

    Reads a request, carries it out and answers.

--*/

{
    SP3_REQUEST Header;
    PSP3_REPLY Reply;
    LPBYTE Request;
    DWORD Size, Available, ReplySize, Error;

    //
    // The first read shows how long the message is; the rest is still in the
    // pipe.
    //

    if (!Sp3PipeTransfer(Pipe, FALSE, (LPBYTE)&Header, sizeof(Header), Event, &Size) &&
        GetLastError() != ERROR_MORE_DATA) {
        return;
    }

    if (Size != sizeof(Header) ||
        !PeekNamedPipe(Pipe, NULL, 0, NULL, NULL, &Available) ||
        Available > MAX_REQUEST || Header.Room > MAX_REPLY) {
        return;
    }

    Request = LocalAlloc(0, sizeof(Header) + Available);
    Reply = LocalAlloc(LPTR, sizeof(*Reply) + Header.Room);

    if (Request && Reply) {

        memcpy(Request, &Header, sizeof(Header));

        if (Available == 0 ||
            (Sp3PipeTransfer(Pipe, FALSE, Request + sizeof(Header), Available, Event, &Size) &&
             Size == Available)) {

            ReplySize = Header.Room;
            Error = Sp3CheckAccess(Pipe, Header.OpCode);

            if (Error == ERROR_SUCCESS) {
                Error = Sp3ProcessRequest(Request, sizeof(Header) + Available,
                                          (LPBYTE)(Reply + 1), &ReplySize);
            } else {
                ReplySize = 0;
            }

            Reply->Status = Error;
            Reply->Size = ReplySize;
            Size = sizeof(*Reply) + (Error == ERROR_SUCCESS ? ReplySize : 0);

            if (Sp3PipeTransfer(Pipe, TRUE, (LPBYTE)Reply, Size, Event, &Size)) {

                //
                // Disconnecting would throw away what has not been read: wait
                // for the program to close its end.
                //

                Sp3PipeTransfer(Pipe, FALSE, (LPBYTE)&Header, sizeof(Header), Event, &Size);
            }
        }
    }

    if (Request) {
        LocalFree(Request);
    }

    if (Reply) {
        LocalFree(Reply);
    }
}


DWORD
WINAPI
Sp3ServerThread(
    IN LPVOID Context
    )
{
    HANDLE Pipe = Context;
    HANDLE Handles[2];
    OVERLAPPED Overlapped;
    DWORD Error, Size;

    Handles[0] = Sp3Stop;
    Handles[1] = CreateEventW(NULL, TRUE, FALSE, NULL);

    while (Handles[1]) {

        RtlZeroMemory(&Overlapped, sizeof(Overlapped));
        Overlapped.hEvent = Handles[1];
        ResetEvent(Handles[1]);

        Error = ConnectNamedPipe(Pipe, &Overlapped) ? ERROR_PIPE_CONNECTED : GetLastError();

        if (Error == ERROR_IO_PENDING) {

            if (WaitForMultipleObjects(2, Handles, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
                CancelIo(Pipe);
                GetOverlappedResult(Pipe, &Overlapped, &Size, TRUE);
                break;
            }

            Error = GetOverlappedResult(Pipe, &Overlapped, &Size, TRUE) ?
                        ERROR_PIPE_CONNECTED : GetLastError();
        }

        if (Error == ERROR_PIPE_CONNECTED) {
            Sp3Serve(Pipe, Handles[1]);
        }

        DisconnectNamedPipe(Pipe);

        if (WaitForSingleObject(Sp3Stop, 0) == WAIT_OBJECT_0) {
            break;
        }
    }

    if (Handles[1]) {
        CloseHandle(Handles[1]);
    }

    CloseHandle(Pipe);
    return 0;
}


//
// The functions that programs call
//


BOOL
Sp3Transact(
    IN LPVOID Request,
    IN DWORD RequestSize,
    OUT LPVOID Reply,
    IN DWORD ReplySize,
    OUT LPDWORD Read
    )

/*++

Routine Description:

    Sends a request to the service and reads its answer, as CallNamedPipe
    does, but the other end gets to know who calls and no more
    (SECURITY_IDENTIFICATION): while the service does not run, any program
    can make a pipe of this name, and must not act as the caller then. The
    service only asks what the caller may do. The rights asked for are those
    the pipe gives everybody who may use it.

--*/

{
    HANDLE Pipe;
    DWORD Mode, Error;
    BOOL Done;

    for (;;) {

        Pipe = CreateFileW(SP3_PIPE_NAME,
                           GENERIC_READ | FILE_WRITE_DATA | FILE_WRITE_ATTRIBUTES,
                           0, NULL, OPEN_EXISTING,
                           SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);

        if (Pipe != INVALID_HANDLE_VALUE) {
            break;
        }

        //
        // The service answers one program at a time.
        //

        if (GetLastError() != ERROR_PIPE_BUSY ||
            !WaitNamedPipeW(SP3_PIPE_NAME, NMPWAIT_WAIT_FOREVER)) {
            return FALSE;
        }
    }

    Mode = PIPE_READMODE_MESSAGE;
    Done = SetNamedPipeHandleState(Pipe, &Mode, NULL, NULL) &&
           TransactNamedPipe(Pipe, Request, RequestSize, Reply, ReplySize, Read, NULL);
    Error = GetLastError();
    CloseHandle(Pipe);
    SetLastError(Error);
    return Done;
}

DWORD
Sp3Call(
    IN DWORD OpCode,
    IN LPCWSTR Name OPTIONAL,
    IN DWORD Operation,
    IN LPDHCPCAPI_CLASSID ClassId OPTIONAL,
    IN DWORD Count,
    IN LPDHCPAPI_PARAMS Params OPTIONAL,
    OUT LPBYTE *Data,
    OUT LPDWORD DataSize
    )

/*++

Routine Description:

    Sends a request to the service and gives its reply in memory from
    LocalAlloc.

--*/

{
    PSP3_REQUEST Header;
    PSP3_REPLY Reply;
    SP3_OPTION Option;
    LPBYTE Next;
    DWORD Size, Read, Error, i;
    ULONGLONG Total;

    *Data = NULL;
    *DataSize = 0;

    Total = sizeof(SP3_REQUEST) + (Name ? wcslen(Name) * sizeof(WCHAR) : 0) +
            (ClassId ? ClassId->nBytesData : 0);

    for (i = 0; i < Count && Total <= MAX_REQUEST; i += 1) {
        Total += sizeof(SP3_OPTION) + (Params[i].Data ? Params[i].nBytesData : 0);
    }

    if (Total > MAX_REQUEST) {
        return ERROR_INVALID_PARAMETER;
    }

    Size = (DWORD)Total;
    Header = LocalAlloc(LPTR, Size);

    if (Header == NULL) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    Header->Room = 0x400;
    Header->OpCode = OpCode;
    Header->Operation = Operation;
    Header->Count = Count;
    Next = (LPBYTE)(Header + 1);

    if (Name) {
        Header->NameSize = wcslen(Name) * sizeof(WCHAR);
        memcpy(Next, Name, Header->NameSize);
        Next += Header->NameSize;
    }

    if (ClassId) {
        Header->ClassSize = ClassId->nBytesData;
        memcpy(Next, ClassId->Data, ClassId->nBytesData);
        Next += ClassId->nBytesData;
    }

    for (i = 0; i < Count; i += 1) {

        Option.Id = Params[i].OptionId;
        Option.IsVendor = Params[i].IsVendor;
        Option.Size = Params[i].Data ? Params[i].nBytesData : (DWORD)-1;
        memcpy(Next, &Option, sizeof(Option));
        Next += sizeof(Option);

        if (Params[i].Data) {
            memcpy(Next, Params[i].Data, Params[i].nBytesData);
            Next += Params[i].nBytesData;
        }
    }

    for (i = 0; ; i += 1) {

        Reply = LocalAlloc(LPTR, sizeof(*Reply) + Header->Room);

        if (Reply == NULL) {
            Error = ERROR_NOT_ENOUGH_MEMORY;
            break;
        }

        if (!Sp3Transact(Header, Size, Reply, sizeof(*Reply) + Header->Room, &Read)) {

            Error = GetLastError();

            //
            // No pipe: the service does not run. Programs know that as RPC
            // tells it.
            //

            if (Error == ERROR_FILE_NOT_FOUND) {
                Error = RPC_S_SERVER_UNAVAILABLE;
            }

        } else if (Read < sizeof(*Reply)) {
            Error = ERROR_INTERNAL_ERROR;

        } else {
            Error = Reply->Status;
        }

        if (Error == ERROR_SUCCESS) {

            *DataSize = min(Reply->Size, Read - sizeof(*Reply));
            RtlMoveMemory(Reply, Reply + 1, *DataSize);
            *Data = (LPBYTE)Reply;
            break;
        }

        //
        // (Adapters and states can come between two tries.)
        //

        if (Error != ERROR_MORE_DATA || Reply->Size <= Header->Room ||
            Reply->Size > MAX_REPLY - 0x200 || i == MAX_REPLY_TRIES) {
            LocalFree(Reply);
            break;
        }

        Header->Room = Reply->Size + 0x200;
        LocalFree(Reply);
    }

    LocalFree(Header);
    return Error;
}


BOOL
Sp3ValidClass(
    IN LPDHCPCAPI_CLASSID ClassId OPTIONAL
    )
{
    return ClassId == NULL ||
           (ClassId->Flags == 0 && ClassId->Data != NULL && ClassId->nBytesData != 0);
}


LPWSTR
Sp3CopyName(
    IN LPCWSTR Name
    )
{
    DWORD Size = (wcslen(Name) + 1) * sizeof(WCHAR);
    LPWSTR Copy = LocalAlloc(0, Size);

    if (Copy) {
        memcpy(Copy, Name, Size);
    }

    return Copy;
}


VOID
WINAPI
DhcpFreeMem(
    IN LPVOID Memory
    )
{
    if (Memory) {
        LocalFree(Memory);
    }
}


DWORD
WINAPI
DhcpRequestCachedParams(
    IN LPVOID Reserved,
    IN LPWSTR AdapterName,
    IN LPDHCPCAPI_CLASSID ClassId OPTIONAL,
    IN DWORD Count,
    IN OUT LPDHCPAPI_PARAMS Params
    )

/*++

Routine Description:

    Options the server has sent for this adapter, from the memory of the
    service. The data of each is from LocalAlloc.

--*/

{
    SP3_OPTION Option;
    LPBYTE Reply, Next;
    DWORD Size, Error, i;

    if (Reserved != NULL || !Sp3ValidClass(ClassId) || Count == 0 || Params == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    for (i = 0; i < Count; i += 1) {
        if (Params[i].Flags || Params[i].Data || Params[i].nBytesData) {
            return ERROR_INVALID_PARAMETER;
        }
    }

    if (AdapterName == NULL) {
        return RPC_X_NULL_REF_POINTER;
    }

    Error = Sp3Call(Sp3CachedParamsOpCode, AdapterName, 0, ClassId, Count, Params, &Reply, &Size);

    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    Next = Reply;

    for (i = 0; i < Count && (DWORD)(Next - Reply) + sizeof(Option) <= Size; i += 1) {

        memcpy(&Option, Next, sizeof(Option));
        Next += sizeof(Option);

        if (Option.Size == (DWORD)-1) {
            continue;
        }

        if (Option.Size > Size - (DWORD)(Next - Reply)) {
            break;
        }

        Params[i].Data = LocalAlloc(LPTR, Option.Size);

        if (Params[i].Data == NULL) {
            Error = ERROR_NOT_ENOUGH_MEMORY;
            break;
        }

        memcpy(Params[i].Data, Next, Option.Size);
        Params[i].nBytesData = Option.Size;
        Next += Option.Size;
    }

    LocalFree(Reply);
    return Error;
}


DWORD
WINAPI
DhcpSetMSFTVendorSpecificOptions(
    IN DWORD Operation,
    IN LPWSTR AdapterName,
    IN LPDHCPCAPI_CLASSID ClassId OPTIONAL,
    IN DWORD Count,
    IN LPDHCPAPI_PARAMS Params OPTIONAL,
    OUT LPDWORD Room OPTIONAL
    )

/*++

Routine Description:

    Options the adapter sends to the server: 1 adds, 3 removes, 2 says how many
    bytes a message has left.

--*/

{
    LPBYTE Reply;
    DWORD Size, Error, i;

    if (Operation < 1 || Operation > 3 || AdapterName == NULL || !Sp3ValidClass(ClassId)) {
        return ERROR_INVALID_PARAMETER;
    }

    if ((Count == 0 || Params == NULL) && Operation != 2) {
        return ERROR_INVALID_PARAMETER;
    }

    if ((Count == 0) != (Params == NULL)) {
        return ERROR_INVALID_PARAMETER;
    }

    for (i = 0; i < Count; i += 1) {
        if ((Params[i].Data == NULL) != (Params[i].nBytesData == 0) ||
            (Operation == 1 && Params[i].Data == NULL)) {
            return ERROR_INVALID_PARAMETER;
        }
    }

    Error = Sp3Call(Sp3SetSendOptionsOpCode, AdapterName, Operation, ClassId, Count, Params, &Reply, &Size);

    if (Error == ERROR_SUCCESS) {

        if (Operation == 2 && Room && Size >= sizeof(DWORD)) {
            *Room = *(LPDWORD)Reply;
        }

        LocalFree(Reply);

    } else if (Error == ERROR_MORE_DATA && Operation == 2 && Room) {
        *Room = 0;
    }

    return Error;
}


DWORD
WINAPI
DhcpRegisterConnectionStateNotification(
    IN DWORD Types,
    OUT PHANDLE Event,
    OUT LPWSTR *Descriptor
    )

/*++

Routine Description:

    Asks to be told of states of connections. The event is set at each;
    DhcpGetNotificationStatus says what happened.

--*/

{
    LPBYTE Reply;
    DWORD Size, Error;

    if ((Types & DHCP_STATE_VALID) == 0 || Event == NULL || Descriptor == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    Error = Sp3Call(Sp3RegisterStateOpCode, NULL, Types, NULL, 0, NULL, &Reply, &Size);

    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    *Event = OpenEventW(EVENT_ALL_ACCESS, FALSE, (LPWSTR)Reply);

    if (*Event == NULL) {
        Error = GetLastError();
        LocalFree(Reply);
        return Error;
    }

    *Descriptor = Sp3CopyName((LPWSTR)Reply);
    LocalFree(Reply);
    return *Descriptor ? ERROR_SUCCESS : ERROR_NOT_ENOUGH_MEMORY;
}


DWORD
WINAPI
DhcpDeRegisterConnectionStateNotification(
    IN DWORD Types,
    IN LPWSTR Descriptor
    )
{
    LPBYTE Reply;
    DWORD Size, Error;

    if ((Types & DHCP_STATE_VALID) == 0 || Descriptor == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    Error = Sp3Call(Sp3DeRegisterStateOpCode, Descriptor, Types, NULL, 0, NULL, &Reply, &Size);

    if (Error == ERROR_SUCCESS) {
        LocalFree(Reply);
    }

    return Error;
}


DWORD
WINAPI
DhcpGetNotificationStatus(
    IN LPWSTR Descriptor,
    IN OUT PDHCP_NOTIFICATION_STATUS Status
    )

/*++

Routine Description:

    What happened since the last call: for every type that was registered, the
    adapters it happened to.

--*/

{
    PDHCP_STATE_ADAPTERS State;
    LPBYTE Reply, Next, End;
    LPWSTR Name;
    DWORD Size, Error, Header[3], i, j;

    if (Descriptor == NULL || Status == NULL || Status->Count != 0 || Status->States != NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    Error = Sp3Call(Sp3StateOpCode, Descriptor, 0, NULL, 0, NULL, &Reply, &Size);

    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    End = Reply + Size;
    i = 0;

    for (Next = Reply; Next + sizeof(Header) <= End; Next += sizeof(Header) + Header[2]) {
        memcpy(Header, Next, sizeof(Header));
        i += 1;
    }

    if (i == 0) {
        LocalFree(Reply);
        return ERROR_SUCCESS;
    }

    Status->States = LocalAlloc(LPTR, i * sizeof(DHCP_STATE_ADAPTERS));

    if (Status->States == NULL) {
        LocalFree(Reply);
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    Status->Count = i;
    Next = Reply;

    for (i = 0; i < Status->Count && Error == ERROR_SUCCESS; i += 1) {

        memcpy(Header, Next, sizeof(Header));
        Next += sizeof(Header);
        State = &Status->States[i];
        State->Type = (WORD)Header[0];

        if (Header[1]) {

            State->AdapterNames = LocalAlloc(LPTR, Header[1] * sizeof(LPWSTR));

            if (State->AdapterNames == NULL) {
                Error = ERROR_NOT_ENOUGH_MEMORY;
                break;
            }

            State->Count = Header[1];
            Name = (LPWSTR)Next;

            for (j = 0; j < Header[1]; j += 1) {

                State->AdapterNames[j] = Sp3CopyName(Name);

                if (State->AdapterNames[j] == NULL) {
                    Error = ERROR_NOT_ENOUGH_MEMORY;
                    break;
                }

                Name += wcslen(Name) + 1;
            }
        }

        Next += Header[2];
    }

    LocalFree(Reply);
    return Error;
}


DWORD
WINAPI
DhcpGetDhcpServicedConnections(
    IN LPVOID Reserved,
    OUT LPWSTR **AdapterNames,
    OUT LPDWORD Count
    )

/*++

Routine Description:

    The names of the adapters the service looks after; each, and the array,
    from LocalAlloc.

--*/

{
    LPBYTE Reply;
    LPWSTR Name, End;
    DWORD Size, Error, Found, i;

    if (Reserved != NULL || Count == NULL || AdapterNames == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    Error = Sp3Call(Sp3AdaptersOpCode, NULL, 0, NULL, 0, NULL, &Reply, &Size);

    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    Name = (LPWSTR)Reply;
    End = (LPWSTR)(Reply + Size);

    for (Found = 0; Name < End; Name += wcslen(Name) + 1) {
        Found += 1;
    }

    if (Found) {

        *AdapterNames = LocalAlloc(LPTR, Found * sizeof(LPWSTR));

        if (*AdapterNames == NULL) {
            LocalFree(Reply);
            return ERROR_NOT_ENOUGH_MEMORY;
        }

        Name = (LPWSTR)Reply;

        for (i = 0; i < Found; i += 1, Name += wcslen(Name) + 1) {

            (*AdapterNames)[i] = Sp3CopyName(Name);

            if ((*AdapterNames)[i] == NULL) {
                LocalFree(Reply);
                return ERROR_NOT_ENOUGH_MEMORY;
            }
        }
    }

    LocalFree(Reply);
    *Count = Found;
    return ERROR_SUCCESS;
}


DWORD
WINAPI
DhcpNotifyMediaReconnected(
    IN LPWSTR AdapterName
    )

/*++

Routine Description:

    Renews the address as if the cable had been plugged in: for a wireless
    service that has changed the network.

--*/

{
    LPBYTE Reply;
    DWORD Size, Error;

    if (AdapterName == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    if (wcslen(AdapterName) >= MAX_ADAPTER_NAME) {
        return ERROR_BUFFER_OVERFLOW;
    }

    Error = Sp3Call(Sp3MediaReconnectedOpCode, AdapterName, 0, NULL, 0, NULL, &Reply, &Size);

    if (Error == ERROR_SUCCESS) {
        LocalFree(Reply);
    }

    return Error;
}
