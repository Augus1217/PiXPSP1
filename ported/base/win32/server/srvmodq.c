/*
 * srvmodq.c: the server's half of kernel32's BaseQueryModuleData, which Windows XP has from Service Pack 2. The
 * compatibility database is read by apphelp.dll in csrss, as the caller. Written from what SP3's x86 code does.
 */
#include "basesrv.h"

typedef BOOL (WINAPI *PFNAPPHELPQUERYMODULEDATA)(
    LPCWSTR ModulePath,
    LPCWSTR DataName,
    LPDWORD DataType,
    LPVOID Buffer,
    LPDWORD BufferSize
    );

#define MODULE_DATA_QUERIES     8       // at the same time
#define MODULE_DATA_MAX         0x400   // bytes of data

static HANDLE ModuleDataSemaphore;
static PVOID ApphelpQueryModuleDataRoutine;

NTSTATUS
BaseSrvModuleDataInit(
    VOID
    )
{
    return NtCreateSemaphore(&ModuleDataSemaphore,
                             SYNCHRONIZE | SEMAPHORE_QUERY_STATE | SEMAPHORE_MODIFY_STATE,
                             NULL,
                             MODULE_DATA_QUERIES,
                             MODULE_DATA_QUERIES);
}

static
NTSTATUS
LoadApphelp(
    VOID
    )
{
    static UNICODE_STRING DllName = RTL_CONSTANT_STRING(L"\\apphelp.dll");
    static ANSI_STRING RoutineName = RTL_CONSTANT_STRING("ApphelpQueryModuleData");
    UNICODE_STRING Path;
    PVOID Dll = NULL, Routine = NULL;
    NTSTATUS Status;

    if (ApphelpQueryModuleDataRoutine != NULL) {
        return STATUS_SUCCESS;
    }

    Path.Length = 0;
    Path.MaximumLength = BaseSrvWindowsSystemDirectory.Length + DllName.MaximumLength;
    Path.Buffer = RtlAllocateHeap(RtlProcessHeap(), MAKE_TAG(TMP_TAG), Path.MaximumLength);
    if (Path.Buffer == NULL) {
        return STATUS_NO_MEMORY;
    }

    Status = RtlAppendUnicodeStringToString(&Path, &BaseSrvWindowsSystemDirectory);
    if (NT_SUCCESS(Status)) {
        Status = RtlAppendUnicodeStringToString(&Path, &DllName);
    }

    if (NT_SUCCESS(Status)) {
        Status = LdrLoadDll(NULL, NULL, &Path, &Dll);
    }

    if (NT_SUCCESS(Status)) {
        Status = LdrGetProcedureAddress(Dll, &RoutineName, 0, &Routine);

        //
        // The DLL stays; when two threads came here, only once.
        //

        if (!NT_SUCCESS(Status) ||
            InterlockedCompareExchangePointer(&ApphelpQueryModuleDataRoutine, Routine, NULL) != NULL) {

            LdrUnloadDll(Dll);
        }
    }

    RtlFreeHeap(RtlProcessHeap(), 0, Path.Buffer);
    return Status;
}

ULONG
BaseSrvQueryModuleData(
    IN OUT PCSR_API_MSG m,
    IN OUT PCSR_REPLY_STATUS ReplyStatus
    )
{
    PBASE_QUERY_MODULE_DATA_MSG a = &((PBASE_API_MSG)m)->u.QueryModuleData;
    WCHAR ModulePath[MAX_PATH], DataName[MAX_PATH];
    USHORT PathSize, NameSize;
    ULONG BufferSize;
    PVOID Buffer;
    NTSTATUS Status;

    if (!CsrValidateMessageBuffer(m, &a->ModulePath.Buffer, a->ModulePath.MaximumLength / sizeof(WCHAR), sizeof(WCHAR)) ||
        !CsrValidateMessageBuffer(m, &a->DataName.Buffer, a->DataName.MaximumLength / sizeof(WCHAR), sizeof(WCHAR)) ||
        !CsrValidateMessageBuffer(m, &a->Buffer, a->BufferSize, sizeof(BYTE))) {

        return (ULONG)STATUS_INVALID_PARAMETER;
    }

    //
    // The message is the caller's memory: what is checked is a copy.
    //

    PathSize = a->ModulePath.MaximumLength;
    NameSize = a->DataName.MaximumLength;
    BufferSize = a->BufferSize;

    if (PathSize < sizeof(WCHAR) || PathSize > sizeof(ModulePath) ||
        NameSize < sizeof(WCHAR) || NameSize > sizeof(DataName) ||
        BufferSize > MODULE_DATA_MAX) {

        return (ULONG)STATUS_INVALID_PARAMETER;
    }

    try {
        RtlCopyMemory(ModulePath, a->ModulePath.Buffer, PathSize);
        RtlCopyMemory(DataName, a->DataName.Buffer, NameSize);
    } except (EXCEPTION_EXECUTE_HANDLER) {
        return (ULONG)GetExceptionCode();
    }

    if (ModulePath[PathSize / sizeof(WCHAR) - 1] != UNICODE_NULL ||
        DataName[NameSize / sizeof(WCHAR) - 1] != UNICODE_NULL) {

        return (ULONG)STATUS_INVALID_PARAMETER;
    }

    Status = NtWaitForSingleObject(ModuleDataSemaphore, FALSE, NULL);
    if (!NT_SUCCESS(Status)) {
        return (ULONG)Status;
    }

    Buffer = RtlAllocateHeap(RtlProcessHeap(), MAKE_TAG(TMP_TAG) | HEAP_ZERO_MEMORY, BufferSize);
    if (Buffer == NULL) {
        Status = STATUS_INSUFFICIENT_RESOURCES;

    } else {

        Status = LoadApphelp();
        if (NT_SUCCESS(Status)) {
            if (!CsrImpersonateClient(NULL)) {
                Status = STATUS_BAD_IMPERSONATION_LEVEL;
            } else {
                if (!((PFNAPPHELPQUERYMODULEDATA)ApphelpQueryModuleDataRoutine)(ModulePath,
                                                                                DataName,
                                                                                &a->DataType,
                                                                                Buffer,
                                                                                &BufferSize)) {
                    Status = STATUS_UNSUCCESSFUL;
                }
                CsrRevertToSelf();
            }
        }

        if (NT_SUCCESS(Status)) {
            a->DataSize = BufferSize;
            if (BufferSize <= a->BufferSize) {
                try {
                    RtlCopyMemory(a->Buffer, Buffer, BufferSize);
                } except (EXCEPTION_EXECUTE_HANDLER) {
                    Status = GetExceptionCode();
                }
            }
        }

        RtlFreeHeap(RtlProcessHeap(), 0, Buffer);
    }

    NtReleaseSemaphore(ModuleDataSemaphore, 1, NULL);

    return (ULONG)Status;
    UNREFERENCED_PARAMETER(ReplyStatus);
}
