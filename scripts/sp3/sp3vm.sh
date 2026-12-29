#!/usr/bin/env bash
# sp3vm.sh start|run "COMMAND" OUT|shot FILE.png|mon CMD...|stop: a real 32-bit Windows XP SP3 (a copy of an installed disk,
# SP3VM/disk.qcow2) under KVM, to compare the port's functions with. No network. Files put into SP3VM/cd are on its
# CD drive (D: or E:) at the start; run types the command into the Run box, its output comes back over COM1.
set -u
[ $# -lt 2 ] || [ "$1" != run ] || set -- run "$2" "$(readlink -f "${3:-/dev/stdout}")"
[ "$1" != shot ] || set -- shot "$(readlink -f "$2")"
V=${SP3VM:-/run/media/dani/BigDisk/pixp-vm/qtmp/sp3vm}; cd "$V" || exit 1; mkdir -p cd
mon() { python3 - "$V/mon.sock" "$@" <<'PY'
import socket,sys,time
s=socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); s.settimeout(0.3)
def rd():
    o=b''
    try:
        while 1:
            d=s.recv(65536)
            if not d: break
            o+=d
            if o.endswith(b'(qemu) '): break
    except socket.timeout: pass
    return o
rd()
for c in sys.argv[2:]:
    s.sendall(c.encode()+b'\n'); r=rd().decode(errors='replace')
    if c.startswith('info'): print(r)
PY
}
keys() { python3 - "$1" <<'PY'
import sys
m={' ':'spc','.':'dot',':':'shift-semicolon','\\':'backslash','/':'slash','-':'minus','>':'shift-dot','"':'shift-apostrophe','&':'shift-7','_':'shift-minus','%':'shift-5','(':'shift-9',')':'shift-0'}
for c in sys.argv[1]: print('sendkey '+(m.get(c) or ('shift-'+c.lower() if c.isupper() else c))+' 20')
PY
}
case $1 in
start) genisoimage -quiet -J -r -o cd.iso cd; rm -f mon.sock; : > com1.out
    setsid nohup /usr/bin/qemu-system-i386 -enable-kvm -M pc -cpu host -m 1024 -vga cirrus -display none -usb -device usb-tablet \
        -monitor unix:"$V/mon.sock",server,nowait -serial file:"$V/com1.out" -nic none -drive file=disk.qcow2,if=ide,index=0,format=qcow2 \
        -drive file=cd.iso,if=ide,index=2,media=cdrom,readonly=on ${SP3ARGS:-} > qemu.out 2>&1 &
    echo $! > qemu.pid; sleep 1; echo "pid $(cat qemu.pid)"; cat qemu.out ;;
cd) genisoimage -quiet -J -r -o cd2.iso cd; mon "change ide1-cd0 $V/cd2.iso raw"; mv cd2.iso cd.iso ;;
run) a=$(stat -c %s com1.out); mon "sendkey meta_l-r"; sleep 1.5; mapfile -t k < <(keys "$2"); mon "${k[@]}" "sendkey ret"
    for i in $(seq ${T:-40}); do sleep 1; tail -c +$((a+1)) com1.out | grep -aq '^end' && break; done; tail -c +$((a+1)) com1.out | tr -d '\r' > "$3" ;;
shot) mon "screendump $V/s.ppm"; sleep 0.5; python3 -c "from PIL import Image; import sys; Image.open('$V/s.ppm').save(sys.argv[1])" "$2" ;;
mon) shift; mon "$@" ;;
stop) kill "$(cat qemu.pid)" ;;
esac
