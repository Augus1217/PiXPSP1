/*
 * sp3ptr.c: RtlEncodePointer, RtlDecodePointer, RtlEncodeSystemPointer and RtlDecodeSystemPointer, which Windows
 * XP has from Service Pack 2 (kernel32's EncodePointer and the rest are forwarders to these). A program keeps a
 * pointer to code encoded, so that who overwrites it cannot choose where it leads.
 *
 * SP3's x86 code, and XP x64's: the pointer XOR a 32-bit value, of the process (its cookie, asked of the kernel
 * each time; the status is not looked at) or of the system (in the page shared with the kernel). Encoding and
 * decoding are the same, and in SP3 the same routine.
 */
#include <ntos.h>
#include <nturtl.h>

PVOID
NTAPI
RtlEncodePointer (
    IN PVOID Pointer
    )
{
    ULONG Cookie = 0;

    NtQueryInformationProcess(NtCurrentProcess(), ProcessCookie, &Cookie, sizeof(Cookie), NULL);
    return (PVOID)((ULONG_PTR)Pointer ^ Cookie);
}

PVOID
NTAPI
RtlDecodePointer (
    IN PVOID Pointer
    )
{
    return RtlEncodePointer(Pointer);
}

PVOID
NTAPI
RtlEncodeSystemPointer (
    IN PVOID Pointer
    )
{
    return (PVOID)((ULONG_PTR)Pointer ^ USER_SHARED_DATA->Cookie);
}

PVOID
NTAPI
RtlDecodeSystemPointer (
    IN PVOID Pointer
    )
{
    return RtlEncodeSystemPointer(Pointer);
}
