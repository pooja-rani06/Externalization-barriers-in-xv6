#!/bin/bash
# Usage: ./crashrun.sh [maxpoints]   (needs: make CPUS=1 kernel/kernel fs.img)
cd "$(dirname "$0")"
MAX=${1:-40}
mkdir -p evidence
OUT=evidence/crash_table.txt
: > "$OUT"
QEMU="qemu-system-riscv64 -machine virt -bios none -kernel kernel/kernel -m 128M -smp 1 -nographic -global virtio-mmio.force-legacy=false"
run() { # image, command
  ( sleep 3; printf '%s\n' "$2"; sleep 5 ) | timeout 10 $QEMU \
    -drive file="$1",if=none,format=raw,id=x0 -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 2>&1
}
echo "crash point | what happened | state after reboot+recovery" | tee -a "$OUT"
for n in $(seq 1 "$MAX"); do
  cp fs.img run.img                       # pristine disk, then NEVER rebuilt between boot 1 and 2
  o1=$(run run.img "crashtest $n")
  if echo "$o1" | grep -q "COMMIT-DONE"; then
    echo "$n | no crash (past last point) | -" | tee -a "$OUT"; break
  fi
  panic=$(echo "$o1" | grep -c "crashat: injected crash")
  o2=$(run run.img "crashverify")          # reboot: recovery runs in initlog()
  v=$(echo "$o2" | grep VERIFY | head -1)
  case "$v" in
    *"a=OLDOLDOLD b=missing"*) s="ATOMIC-OLD (nothing applied)";;
    *"a=NEWNEWNEW b=exists"*)  s="ATOMIC-NEW (everything applied)";;
    *) s="TORN or unreadable: $v";;
  esac
  echo "$n | panic seen=$panic | $s" | tee -a "$OUT"
done
rm -f run.img
