/*
 * csrmodq.c: the call to csrss of BaseQueryModuleData (sp3.c), which Windows XP has from Service Pack 2: what the compatibility database has for
 * a program under a name. csrss asks (win32/server/srvmodq.c). Written from what SP3's x86 code does.
 */
#include "basedll.h"

NTSTATUS
CsrBasepQueryModuleData(
    IN PUNICODE_STRING pModulePath,
    IN PUNICODE_STRING pDataName,
    OUT LPDWORD pDataType OPTIONAL,
    OUT PVOID pBuffer,
    IN OUT LPDWORD pBufferSize
    )
{

#if defined(BUILD_WOW6432)

    return NtWow64CsrBasepQueryModuleData(pModulePath, pDataName, pDataType, pBuffer, pBufferSize);

#else

    BASE_API_MSG m;
    PBASE_QUERY_MODULE_DATA_MSG a = &m.u.QueryModuleData;
    PCSR_CAPTURE_HEADER p;
    ULONG BufferSize = *pBufferSize;
    ULONG PathSize = pModulePath->Length + sizeof(WCHAR);
    ULONG NameSize = pDataName->Length + sizeof(WCHAR);

    p = CsrAllocateCaptureBuffer(3, PathSize + NameSize + BufferSize);
    if (p == NULL) {
        return STATUS_NO_MEMORY;
    }

    a->DataType = 0;
    a->DataSize = 0;
    a->BufferSize = BufferSize;

    a->ModulePath.MaximumLength = (USHORT)PathSize;
    CsrAllocateMessagePointer(p, PathSize, (PVOID *)&a->ModulePath.Buffer);
    RtlCopyUnicodeString(&a->ModulePath, pModulePath);

    a->DataName.MaximumLength = (USHORT)NameSize;
    CsrAllocateMessagePointer(p, NameSize, (PVOID *)&a->DataName.Buffer);
    RtlCopyUnicodeString(&a->DataName, pDataName);

    CsrAllocateMessagePointer(p, BufferSize, &a->Buffer);

    CsrClientCallServer((PCSR_API_MSG)&m,
                        p,
                        CSR_MAKE_API_NUMBER(BASESRV_SERVERDLL_INDEX, BasepQueryModuleData),
                        sizeof(*a));

    if (NT_SUCCESS((NTSTATUS)m.ReturnValue)) {
        if (ARGUMENT_PRESENT(pDataType)) {
            *pDataType = a->DataType;
        }
        RtlCopyMemory(pBuffer, a->Buffer, BufferSize);
        *pBufferSize = a->DataSize;
    }

    CsrFreeCaptureBuffer(p);
    return (NTSTATUS)m.ReturnValue;

#endif

}
