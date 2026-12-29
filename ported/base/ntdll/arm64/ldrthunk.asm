;++
;
; Module Name:
;
;    ldrthunk.asm
;
; Abstract:
;
;    This module implements the thunk for the loader's initialization APC
;    (the ARM64 analog of ntdll\amd64\ldrthunk.asm).
;
;--

#include "kxarm64.h"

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
;    The first code a thread executes in user mode, as an APC routine: the
;    user APC dispatcher calls it with the thread's context frame at the stack
;    pointer (rtl\arm64\trampoln.asm), and it hands that frame to the loader's
;    initialization in place of the APC's context argument.
;
;--

        LEAF_ENTRY LdrInitializeThunk
        mov     x0, sp                          ; context record
        b       LdrpInitialize
        LEAF_END LdrInitializeThunk

;++
;
; Routine Description:
;
;    The three names Service Pack 3 gives the ways into the kernel of its system
;    call stubs, which are x86 code: SYSENTER, where that comes back, and INT 2EH.
;    Here there is one way, and every stub has it itself. The names do the same as
;    there: the service whose number is in x16, with the arguments where the caller
;    of the stub has put them.
;
;--

        LEAF_ENTRY KiFastSystemCall
        svc     #0
        ALTERNATE_ENTRY KiFastSystemCallRet
        ret
        LEAF_END KiFastSystemCall

        LEAF_ENTRY KiIntSystemCall
        svc     #0
        ret
        LEAF_END KiIntSystemCall

        END
