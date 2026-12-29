/*
 * sp3.c: the functions of kernel32 that Windows XP has from Service Pack 3: GetLogicalProcessorInformation and
 * the no-execute (DEP) choices of a process. (EncodePointer, DecodePointer and the System pair are forwarders to
 * ntdll, kernel32.src.) From Service Pack 2 and not for programs: BaseQueryModuleData. Written from what SP3's x86 code does.
 */
#include "basedll.h"

BOOL
WINAPI
GetLogicalProcessorInformation (
    OUT PSYSTEM_LOGICAL_PROCESSOR_INFORMATION Buffer,
    IN OUT PDWORD ReturnedLength
    )
{
    NTSTATUS Status;

    if (ReturnedLength == NULL) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Status = NtQuerySystemInformation(SystemLogicalProcessorInformation, Buffer, *ReturnedLength, ReturnedLength);
    if (Status == STATUS_INFO_LENGTH_MISMATCH) {
        Status = STATUS_BUFFER_TOO_SMALL;
    }

    if (!NT_SUCCESS(Status)) {
        BaseSetLastNTError(Status);
        return FALSE;
    }

    return TRUE;
}

DEP_SYSTEM_POLICY_TYPE
WINAPI
GetSystemDEPPolicy (
    VOID
    )
{
    return (DEP_SYSTEM_POLICY_TYPE)USER_SHARED_DATA->NXSupportPolicy;
}

BOOL
WINAPI
SetProcessDEPPolicy (
    IN DWORD Flags
    )

//
// The choice is for good (MEM_EXECUTE_OPTION_PERMANENT) when no-execute is turned on,
// and not when it is turned off. The thunks of ATL can be given up only with it.
//

{
    NTSTATUS Status;
    ULONG Options;

    if ((Flags & ~(PROCESS_DEP_ENABLE | PROCESS_DEP_DISABLE_ATL_THUNK_EMULATION)) != 0) {
        BaseSetLastNTError(STATUS_INVALID_PARAMETER);
        return FALSE;
    }

    if ((Flags & PROCESS_DEP_ENABLE) != 0) {
        Options = MEM_EXECUTE_OPTION_DISABLE | MEM_EXECUTE_OPTION_PERMANENT;
        if ((Flags & PROCESS_DEP_DISABLE_ATL_THUNK_EMULATION) != 0) {
            Options |= MEM_EXECUTE_OPTION_DISABLE_THUNK_EMULATION;
        }

    } else if ((Flags & PROCESS_DEP_DISABLE_ATL_THUNK_EMULATION) != 0) {
        BaseSetLastNTError(STATUS_INVALID_PARAMETER_MIX);
        return FALSE;

    } else {
        Options = MEM_EXECUTE_OPTION_ENABLE;
    }

    Status = NtSetInformationProcess(NtCurrentProcess(), ProcessExecuteFlags, &Options, sizeof(Options));
    if (!NT_SUCCESS(Status)) {
        BaseSetLastNTError(Status);
        return FALSE;
    }

    return TRUE;
}

BOOL
WINAPI
GetProcessDEPPolicy (
    IN HANDLE hProcess,
    OUT LPDWORD lpFlags,
    OUT PBOOL lpPermanent
    )
{
    NTSTATUS Status;
    ULONG Options, Flags;

    Status = NtQueryInformationProcess(hProcess, ProcessExecuteFlags, &Options, sizeof(Options), NULL);
    if (!NT_SUCCESS(Status)) {
        BaseSetLastNTError(Status);
        return FALSE;
    }

    Flags = 0;
    if ((Options & MEM_EXECUTE_OPTION_ENABLE) == 0) {
        Flags = PROCESS_DEP_ENABLE;
        if ((Options & MEM_EXECUTE_OPTION_DISABLE_THUNK_EMULATION) != 0) {
            Flags |= PROCESS_DEP_DISABLE_ATL_THUNK_EMULATION;
        }
    }

    *lpFlags = Flags;
    *lpPermanent = (Options & MEM_EXECUTE_OPTION_PERMANENT) != 0;
    return TRUE;
}

BOOL
IsShimInfrastructureDisabled(
    void
    );

BOOLEAN
WINAPI
BaseQueryModuleData(
    IN LPCWSTR lpModulePath,
    IN LPCWSTR lpDataName,
    OUT LPDWORD lpDataType OPTIONAL,
    OUT LPVOID lpBuffer,
    IN OUT LPDWORD lpBufferSize
    )
{
    UNICODE_STRING ModulePath, DataName;
    DWORD Reason;

    //
    // A program the cache knows as clean has nothing in the database.
    //

    if (IsShimInfrastructureDisabled() ||
        BaseCheckAppcompatCache(lpModulePath, INVALID_HANDLE_VALUE, NULL, &Reason)) {

        return FALSE;
    }

    RtlInitUnicodeString(&ModulePath, lpModulePath);
    RtlInitUnicodeString(&DataName, lpDataName);

    return (BOOLEAN)NT_SUCCESS(CsrBasepQueryModuleData(&ModulePath,
                                                       &DataName,
                                                       lpDataType,
                                                       lpBuffer,
                                                       lpBufferSize));
}

//
// SP3 has it as an empty function
//
VOID
WINAPI
CreateProcessInternalWSecure(
    VOID
    )
{
}
