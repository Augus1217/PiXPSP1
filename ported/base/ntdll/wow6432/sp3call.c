/*++

Module Name:

    sp3call.c

Abstract:

    The entries of a system call that the 32-bit x86 ntdll exports since
    Service Pack 2. The stub of a service there loads the number of the
    service into eax and calls one of them; the parameters are behind the two
    return addresses. Under WOW64 the call leaves through the TEB, as every
    stub of this ntdll does, whichever of the two is used.

--*/

__declspec(naked)
void
KiFastSystemCall(
    void
    )
{
    __asm {
        xor     ecx, ecx
        lea     edx, [esp + 8]
        call    dword ptr fs:[0C0h]
        ret
    }
}

__declspec(naked)
void
KiFastSystemCallRet(
    void
    )
{
    __asm {
        ret
    }
}

__declspec(naked)
void
KiIntSystemCall(
    void
    )
{
    __asm {
        xor     ecx, ecx
        lea     edx, [esp + 8]
        call    dword ptr fs:[0C0h]
        ret
    }
}
