#!/bin/bash
# Builds every QNX program and the security policy.
set -e
cd "$(dirname "$0")/.."
[ -n "$QNX_TARGET" ] || { echo "First run: source ~/qnx800/qnxsdp-env.sh"; exit 2; }
make -s all
echo "Built. Next: scripts/boot.sh"
