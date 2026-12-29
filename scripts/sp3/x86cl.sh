#!/usr/bin/env bash
# x86cl.sh FILE.c: a small program without a C run-time (its entry point is start) built for 32-bit x86 with the
# Microsoft C of the build (build/get-msvc-x86.sh), against the headers of the kit of tools/apps64 and import
# libraries made here from names alone (x86imp.lst). FILE.exe is written into the directory the script is started
# from; LIBS="ws2_32.lib ..." adds import libraries of the tree's public\sdk\lib\i386. It runs on a real Windows XP and in the x86 side of the ARM64 port alike.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); R=$(cd "$H/../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-$HOME/pixp-build}; K=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}/kit
f=$(readlink -f "$1"); n=$(basename "${f%.c}")
docker run --rm -i --network none -v "$(readlink -f "$PB/nt35/msvc")":/opt/msvc:ro -v "$(readlink -f "$K")":/kit:ro -v "$H":/sp3:ro \
    -v "$(dirname "$f")":/s:ro -v "$PWD":/o -v "$(readlink -f "${XPSP1:-$HOME/pixp-src/xpsp1}/public/sdk/lib/i386")":/xl:ro -e LIBS="${LIBS:-}" -e U="$(id -u):$(id -g)" -e N="$n" --entrypoint bash tenox7/msvc-arm32 /sp3/x86cl-in.sh
