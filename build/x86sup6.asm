; x86sup6.asm: beside x86sup.asm, in the same library (an object of its own, so that an image takes only what
; it calls).
;
; `eh vector destructor iterator': the compiler of today names it with a count that is unsigned, that of XP, and so
; the run-time of XP, with an int. The same function; no array has 2^31 members.

        .386
        .model  flat

        extrn   ??_M@YGXPAXIHP6EX0@Z@Z:near

        .code

        public  ??_M@YGXPAXIIP6EX0@Z@Z
??_M@YGXPAXIIP6EX0@Z@Z proc
        jmp     ??_M@YGXPAXIHP6EX0@Z@Z
??_M@YGXPAXIIP6EX0@Z@Z endp

        end
