#!/bin/bash
# Usage: run-image.sh image.build seconds    Builds a QNX image, boots it in QEMU, prints its output.
set -e
cd "$(dirname "$0")/.."
[ -n "$QNX_TARGET" ] || { echo "First run: source ~/qnx800/qnxsdp-env.sh"; exit 2; }
mkdir -p build/images
ifs=build/images/$(basename "$1" .build).ifs
mkifs "$1" "$ifs"
accel="-accel tcg"; [ -w /dev/kvm ] && accel="-accel kvm -cpu host"
timeout "$2" qemu-system-x86_64 $accel -smp 2 -m 512 -netdev user,id=n0,hostfwd=tcp:127.0.0.1:8080-:8080 -device virtio-net-pci,netdev=n0 -kernel "$ifs" -display none -serial stdio -monitor none -no-reboot </dev/null | stdbuf -o0 tr -d '\r' || true
