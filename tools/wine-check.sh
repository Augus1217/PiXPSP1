#!/usr/bin/env bash
# wine-check.sh [WINE]: are the files of Wine in the repository (third_party/wine: dlls, libs, include,
# programs) Wine as released with the patches of third_party/wine/patches/series applied, and nothing else?
# WINE is the whole tree of the version third_party/wine/VERSION names (build/get-wine.sh; default: the WINE
# of build/local.conf). Every patch must apply without a reject, in the order of the series, and the result
# must be the repository's files byte for byte. What widl and bison made (gen/) is not compared.
#
# Until 2026-12-31 nothing checked this: two patches did not apply to Wine as released, and the changes of
# eight modules were in no patch (docs/review, batch 6, finding 1).
set -uo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
W=${1:-${WINE:-}}
D=$R/third_party/wine
[ -n "$W" ] && [ -f "$W/VERSION" ] || { echo "wine-check: no tree of Wine (wine-check.sh WINE, or WINE in build/local.conf)"; exit 2; }
[ "$(cat "$W/VERSION")" = "$(cat "$D/VERSION")" ] || { echo "wine-check: $W is \"$(cat "$W/VERSION")\", the repository has \"$(cat "$D/VERSION")\""; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
bad=0
(cd "$D" && find dlls libs include programs -type f) | while read -r f; do
    [ -f "$W/$f" ] || continue
    mkdir -p "$T/$(dirname "$f")"; cp "$W/$f" "$T/$f"
done
while read -r p; do
    case $p in ''|'#'*) continue ;; esac
    [ -f "$D/patches/$p" ] || { echo "wine-check: the series names $p, which is not there"; bad=1; continue; }
    patch -s -p1 --no-backup-if-mismatch -r - -d "$T" < "$D/patches/$p" > "$T/.out" 2>&1 || { echo "wine-check: $p does not apply:"; sed 's/^/    /' "$T/.out" | head -5; bad=1; }
    grep -q "fuzz\|offset" "$T/.out" 2>/dev/null && { echo "wine-check: $p applies with fuzz or an offset"; }
    rm -f "$T/.out"
done < "$D/patches/series"
for p in "$D"/patches/*.patch; do grep -qxF "$(basename "$p")" "$D/patches/series" || { echo "wine-check: $(basename "$p") is not in the series"; bad=1; }; done
n=0
while read -r f; do
    if [ ! -f "$T/$f" ]; then echo "wine-check: $f is in the repository and comes from neither Wine nor a patch"; bad=1
    elif ! cmp -s "$T/$f" "$D/$f"; then echo "wine-check: $f differs from Wine with the patches"; bad=1; fi
    n=$((n + 1))
done < <(cd "$D" && find dlls libs include programs -type f)
while read -r f; do [ -f "$D/$f" ] || { echo "wine-check: $f is made by a patch and is not in the repository"; bad=1; }; done < <(cd "$T" && find dlls libs include programs -type f 2>/dev/null)
[ $bad -eq 0 ] && echo "wine-check: $n files are Wine $(cut -d' ' -f3 "$D/VERSION") with the $(grep -vc '^#' "$D/patches/series") patches of the series"
exit $bad
