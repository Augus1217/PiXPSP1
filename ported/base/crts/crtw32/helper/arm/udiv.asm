;++
;
; Module Name:
;
;    udiv.asm
;
; Abstract:
;
;    __rt_udiv, the unsigned 32-bit division Microsoft C for ARM calls: r0 divisor,
;    r1 dividend -> r0 quotient, r1 remainder. A zero divisor raises the exception here.
;
;--

#include "ksarm.h"
#include "kxarm.h"

        TEXTAREA

        IMPORT  __helper_divide_by_0

;
; A divisor of zero: the instruction gives 0 for it and does not trap, and
; the helper of Microsoft's own run-time raises the exception itself. So does
; this one (__helper_divide_by_0, the instruction the kernel makes
; STATUS_INTEGER_DIVIDE_BY_ZERO of): until 2026-12-31 a division by zero went
; on with 0.
;

        LEAF_ENTRY __rt_udiv
        cbz     r0, %F10
        udiv    r2, r1, r0
        mls     r1, r2, r0, r1
        mov     r0, r2
        bx      lr
10      b       __helper_divide_by_0
        LEAF_END __rt_udiv

        END
