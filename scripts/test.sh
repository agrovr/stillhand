#!/bin/bash
# Runs every test. Takes about 30 minutes: each fault is tried 20 times.
# Close any browser showing Stillhand first: the first screen to connect is the driver.
cd "$(dirname "$0")/.."
[ -n "$QNX_TARGET" ] || { echo "First run: source ~/qnx800/qnxsdp-env.sh"; exit 2; }
mkdir -p build
curl -s -m 2 -o /dev/null http://127.0.0.1:8080/ && { echo "Something already uses port 8080. Stop it first."; exit 2; }
bad=0
suite() {  # name, log file, lines that must be there
    for want in "${@:3}"; do
        if ! grep -aqE "$want" "$2"; then bad=1; echo "FAILED  $1 ($2)"; tail -20 "$2"; return; fi
    done
    if grep -aqE "FAIL|[1-9][0-9]* failed" "$2"; then bad=1; echo "FAILED  $1 ($2)"; grep -aE "FAIL|[1-9][0-9]* failed" "$2"; return; fi
    grep -ahoE "(safety|sim|intent|motor|panel|system): [0-9]+ checks, 0 failed" "$2"
}
make -s all || exit 1
make -s -C tests/host test > build/host.log 2>&1
suite "host" build/host.log "safety: [0-9]{6,} checks" "sim: [0-9]{2,} checks" "intent: [0-9]{3,} checks"
scripts/run-image.sh image/motor-test.build 30 > build/motor.log 2>&1
suite "motor" build/motor.log "motor: [0-9]{3,} checks" "TEST_RUN_DONE"
scripts/run-image.sh image/chair.build 180 > build/boot.log 2>&1 &
boot=$!
for _ in $(seq 120); do curl -s -m 2 -o /dev/null http://127.0.0.1:8080/ && break; sleep 0.5; done
timeout 120 python3 tests/target/paneltest.py > build/panel.log 2>&1
pkill -f "qemu-system.*-kernel build/images/chair.ifs"
wait $boot 2>/dev/null
suite "panel" build/panel.log "panel: [0-9]{2,} checks"
grep -aq CHAIR_READY build/boot.log || { bad=1; echo "FAILED  the new image did not boot (build/boot.log)"; }
echo "Now the long fault test, about 25 minutes..."
scripts/run-image.sh image/system-test.build 2400 > build/system.log 2>&1
suite "system" build/system.log "system: [0-9]{4} checks" "TEST_RUN_DONE"
[ $bad = 0 ] && echo "ALL PASSED"
exit $bad
