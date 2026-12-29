#!/usr/bin/env bash
# The help files of the Terminal Services panels (tscc.msc, tsmmc.msc, tsadmin.exe), which are Server 2003's and of
# which no tree has the help: from the CD of Server 2003 (32-bit), for those who have one. They are Microsoft's files and
# never in the repository. Without the CD the cards are made without them and F1 in the panels finds nothing.
#
# Usage:  build/make-ws03help.sh       # -> pixp-build/xpcd/extra/*, which build/make-card.sh copies
# Needs:  the ISO (WS03ISO= of build/local.conf, or the link pixp-build/ws03-cd.iso build/set-trees.sh makes) and 7z,
#         and the ISO only until the files are there.
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
P="$(cd ../../.. && pwd)"
ISO=${WS03ISO:-$P/ws03-cd.iso}
X=$P/xpcd/extra
# (uadefs.chm: the picture at the head of their pages, which setup installs as uadef.chm)
FILES="termsrv.chm tsadmin.chm tsadmin.hlp tscc.chm tscc.hlp tscmmc.chm uadefs.chm"
mkdir -p "$X"
want=(); for f in $FILES; do [ -s "$X/$f" ] || want+=("$f"); done
[ ${#want[@]} -gt 0 ] || { echo "   help of the Terminal Services panels: there"; exit 0; }
[ -f "$ISO" ] || { echo "   help of the Terminal Services panels: left out, no CD of Server 2003 (WS03ISO of build/local.conf)"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for f in "${want[@]}"; do
    z=$(echo "${f%?}_" | tr a-z A-Z)
    7z e -y -o"$T" "$ISO" "I386/$z" > /dev/null && [ -s "$T/$z" ] || { echo "make-ws03help: no I386/$z in $ISO"; exit 1; }
    mkdir "$T/x"; 7z e -y -o"$T/x" "$T/$z" > /dev/null
    n=$(ls "$T/x")
    [ -s "$T/x/$n" ] || { echo "make-ws03help: I386/$z not expanded"; exit 1; }
    mv "$T/x/$n" "$X/$f"; rm -r "$T/x"
done
echo "   help of the Terminal Services panels: ${want[*]}"
