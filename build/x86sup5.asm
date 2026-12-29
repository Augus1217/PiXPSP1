; x86sup5.asm: beside x86sup.asm, in the same library (an object of its own, so that an image takes only what
; it calls).
;
; `eh vector constructor iterator': the compiler of today names it with a count that is unsigned, that of XP, and so
; the run-time of XP, with an int. The same function; no array has 2^31 members.

        .386
        .model  flat

        extrn   ??_L@YGXPAXIHP6EX0@Z1@Z:near

        .code

        public  ??_L@YGXPAXIIP6EX0@Z1@Z
??_L@YGXPAXIIP6EX0@Z1@Z proc
        jmp     ??_L@YGXPAXIHP6EX0@Z1@Z
??_L@YGXPAXIIP6EX0@Z1@Z endp

        end
