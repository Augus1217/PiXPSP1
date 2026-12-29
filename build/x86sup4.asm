; x86sup4.asm: beside x86sup.asm, in the same library (an object of its own, so that an image takes only what
; it calls).
;
; _ftoul2_legacy: ST0 to an unsigned number of 64 bits in EDX:EAX, what the compiler of today calls for
; (unsigned long)double. The compiler of XP called _ftol2, which is signed: from 2^63 on that much is taken off first
; and the top bit put back.

        .386
        .model  flat

        extrn   __ftol2:near

        .code

        public  __ftoul2_legacy
__ftoul2_legacy proc
        push    5F000000h               ; 2^63, a float
        fcom    dword ptr [esp]
        fnstsw  ax
        test    ah, 1                   ; less, or no number: as signed
        jnz     small_
        fsub    dword ptr [esp]
        add     esp, 4
        call    __ftol2
        xor     edx, 80000000h
        ret
small_: add     esp, 4
        jmp     __ftol2
__ftoul2_legacy endp

        end
