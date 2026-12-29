; x86sup3.asm: beside x86sup.asm, in the same library (an object of its own, so that an image takes only what
; it calls).
;
; __CxxFrameHandler3: the handler of a function with C++ exceptions or destructors, as the compiler of today names it.
; It writes a later version number into the description of the function (EAX), which has members more at its end; the
; handler of XP's msvcrt.dll reads the rest as it is and looks at the number in the checked build alone
; (base\crts\crtw32\eh\frame.cpp). So it is the same function, and catch (...) takes an access violation too, as in
; the DLLs of XP.

        .386
        .model  flat

        extrn   ___CxxFrameHandler:near

        .code

        public  ___CxxFrameHandler3
___CxxFrameHandler3 proc
        jmp     ___CxxFrameHandler
___CxxFrameHandler3 endp

        end
