#!/bin/bash
# kill.sh: stop the QEMU of this slot, and only that one (by the pid this kit recorded)
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
[ -f $PIDF ] || exit 0
# (the pid file outlives a restart of the machine, and the number is then somebody else's: only a process that is
# the emulator, or the timeout that started it, is stopped)
p=$(cat $PIDF); [ -n "$p" ] && kill -0 "$p" 2>/dev/null && tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null | grep -q "qemu-system" && { pkill -P "$p" 2>/dev/null; kill "$p" 2>/dev/null; }
rm -f $PIDF; exit 0
