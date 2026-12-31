#!/usr/bin/env bash
# Put in the repository (third_party/wine) the files of Wine its modules of the port are built of, so
# that build/make-winelib.sh needs no tree of Wine: for each line of third_party/wine/MODULES (a
# module and the libraries of Wine compiled into it: "dlls/cabinet libs/zlib") the module is built
# from the whole tree (WINE, src/wine: build/get-wine.sh) and what its build read is copied:
#   dlls/NAME, libs/NAME, dlls/winecrt0     their sources (not their tests)
#   include/                                the headers of Wine its sources included, those alone
#   gen/include/, gen/mod/                  what widl and bison made: the headers of the .idl of
#                                           include/, and of the module its own (parsers, type
#                                           libraries, registration resources)
#   LICENSE, COPYING.LIB, AUTHORS, VERSION  Wine is under the GNU LGPL, 2.1 or later
# and then the changes of the port, third_party/wine/patches/*.patch, are applied to the copies.
# Run from the build mirror, as the builds are.
#
# Usage:  tools/wine-vendor.sh [DEST]          DEST: third_party/wine of the repository
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST=${1:-$PWD/third_party/wine}
WINE=${WINE:-$(cd ../../.. && pwd)/src/wine}
GEN=${WINEGEN:-$(dirname "$WINE")/wine-gen}
[ -f "$DEST/MODULES" ] || { echo "wine-vendor: no $DEST/MODULES"; exit 1; }
[ -f "$WINE/VERSION" ] || { echo "wine-vendor: no tree of Wine at $WINE (build/get-wine.sh)"; exit 1; }
# (made beside the old files, which are replaced only when every module was copied and every patch applied:
# until 2026-12-31 the old ones were deleted first, and a patch that did not apply left the tree half made)
OUT=$DEST.new; rm -rf "$OUT"; mkdir -p "$OUT"
copy() { mkdir -p "$(dirname "$2")"; cp -p "$1" "$2"; }
put() {   # put LIST: the files of a build (wine/..., winegen/...) to their places
    local f
    while read -r f; do
        case $f in
        wine/*)    [ -f "$WINE/${f#wine/}" ] && copy "$WINE/${f#wine/}" "$OUT/${f#wine/}" ;;
        winegen/*) [ -f "$GEN/${f#winegen/}" ] && copy "$GEN/${f#winegen/}" "$OUT/gen/${f#winegen/}" ;;
        esac
    done < "$1"
}
grep -v '^#' "$DEST/MODULES" | grep . | while read -r mod libs; do
    WINE=$WINE WINEGEN=$GEN bash build/make-winelib.sh $mod $libs 2>&1 | grep -E "^>>|compiled|FAIL" || true
    name=$(sed -n 's/^MODULE[ \t]*=[ \t]*//p' "$WINE/$mod/Makefile.in" | tr -d ' \r'); name=${name%.*}
    [ -s obj/xp/image/$name.wine-files ] || { echo "wine-vendor: no list of the files of $mod"; exit 1; }
    for m in $mod $libs dlls/winecrt0; do
        ( cd "$WINE" && find $m -type f -not -path '*/tests/*' ) | while read -r f; do copy "$WINE/$f" "$OUT/$f"; done
    done
    put obj/xp/image/$name.wine-files
    if [ -d "$GEN/mod/$mod" ]; then
        ( cd "$GEN" && find mod/$mod -type f -not -name '*.err' ) | while read -r f; do copy "$GEN/$f" "$OUT/gen/$f"; done
    fi
    # (and what widl made of it for ARM64, when the module was built in that mirror from the whole tree: its
    # proxies and type libraries differ, gen/mod64)
    if [ -d "$GEN/mod64/$mod" ]; then
        ( cd "$GEN" && find mod64/$mod -type f -not -name '*.err' ) | while read -r f; do copy "$GEN/$f" "$OUT/gen/$f"; done
    fi
done
chmod -R u+w "$OUT"
# (the patches in the order of patches/series, each without a reject)
while read -r p; do
    case $p in ""|"#"*) continue ;; esac
    patch -s -p1 --no-backup-if-mismatch -r - -d "$OUT" < "$DEST/patches/$p" && echo "wine-vendor: applied $p" || { echo "wine-vendor: $p does not apply; $DEST is as it was, the new files are in $OUT"; exit 1; }
done < "$DEST/patches/series"
for d in dlls libs include gen programs; do [ ! -d "$OUT/$d" ] || { rm -rf "${DEST:?}/$d"; mv "$OUT/$d" "$DEST/$d"; }; done
rmdir "$OUT" 2> /dev/null || true
for f in LICENSE COPYING.LIB AUTHORS VERSION; do cp -p "$WINE/$f" "$DEST/$f"; done
echo "wine-vendor: $(find "$DEST" -type f | wc -l) files, $(du -sh "$DEST" | cut -f1) in $DEST"
