# x86cl-in.sh: the part of x86cl.sh inside the container
export MSVC_ENV=0 WINEDEBUG=-all
mkdir -p /tmp/b; sed -e 's#bin/Host\$h/arm 2>#bin/Host$h/x86 2>#' -e 's#lib/arm)#lib/x86)#' /usr/local/bin/wine-msvc > /tmp/b/wine-msvc
for t in cl link lib; do printf '#!/bin/sh\nexec /tmp/b/wine-msvc %s "$@"\n' $t > /tmp/b/$t; done
chmod +x /tmp/b/*; export PATH=/tmp/b:$PATH; cd /tmp
# (import libraries of __stdcall functions: a stub object gives the names their bytes)
for d in kernel32 user32 advapi32; do
    { echo "LIBRARY $d.dll"; echo EXPORTS; awk -v d=$d '$1 == d { print "    " $2 }' /sp3/x86imp.lst; } > $d.def
    awk -v d=$d '$1 == d { a = ""; for (i = 0; i < $3; i += 4) a = a (i ? ", " : "") "int a" i; print ($4 == "c" ? "int __cdecl " : "int __stdcall ") $2 "(" (a == "" ? "void" : a) ") { return 0; }" }' /sp3/x86imp.lst > $d.c
    { cl -nologo -c -Zl -GS- -Oi- $d.c && link -nologo -dll -noentry -nodefaultlib -safeseh:no -def:$d.def -implib:$d.lib -out:$d.dll $d.obj; } > $d.log 2>&1 || { cat $d.log; exit 1; }
done
export INCLUDE='Z:\kit\inc;Z:\kit\inc\crt'
cl -nologo -c -Zl -GS- -O1 -Oi- -W3 -D_X86_ -D_WIN32_WINNT=0x0501 "/s/$N.c" "-Fo$N.obj" || exit 1
x=; for l in $LIBS; do x="$x Z:\\xl\\$l"; done
link -nologo -machine:x86 -subsystem:console,5.01 -osversion:5.01 -entry:start -nodefaultlib -safeseh:no "-out:$N.exe" "$N.obj" kernel32.lib user32.lib advapi32.lib $x || exit 1
cp "$N.exe" /o/ && chown "$U" "/o/$N.exe"
