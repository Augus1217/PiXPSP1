;++
;
; Module Name:
;
;    ldrthunk.asm
;
; Abstract:
;
;    The loader thunk: the ARM port of ntdll\alpha\ldrthunk.s (PINT's, of
;    DLL\MIPS\LDRTHUNK.S): LdrpInitialize takes the context record of the new
;    thread first, and the APC's system arguments as they are.
;
;--

#include "kxarm.h"

        IMPORT  LdrpInitialize

        TEXTAREA

;++
;
; VOID
; LdrInitializeThunk (
;    IN PVOID NormalContext,
;    IN PVOID SystemArgument1,
;    IN PVOID SystemArgument2
;    )
;
; Routine Description:
;
;    This function is the user mode APC routine of a new thread: it passes the
;    address of the context record on the stack to LdrpInitialize.
;
;--

        LEAF_ENTRY LdrInitializeThunk
        mov     r0, sp                          ; context record
        b       LdrpInitialize
        LEAF_END LdrInitializeThunk

;++
;
; Routine Description:
;
;    The three names Service Pack 3 gives the ways into the kernel of its system
;    call stubs, which are x86 code: SYSENTER, where that comes back, and INT 2EH.
;    Here there is one way, and every stub has it itself. The names do the same as
;    there: the service whose number is in r12, with the arguments where the caller
;    of the stub has put them.
;
;--

        LEAF_ENTRY KiFastSystemCall
        svc     #1
        ALTERNATE_ENTRY KiFastSystemCallRet
        bx      lr
        LEAF_END KiFastSystemCall

        LEAF_ENTRY KiIntSystemCall
        svc     #1
        bx      lr
        LEAF_END KiIntSystemCall

        END
