#!/usr/bin/env bash
set -euo pipefail

mkdir -p tests/results

X86_LOG="tests/results/x86_64.log"
ARM_LOG="tests/results/aarch64.log"

echo "=== Running x86_64 QEMU boot & self-tests ==="
timeout 6s qemu-system-x86_64 \
    -M q35 -cpu qemu64 -m 128M \
    -cdrom build/x86_64/winterbridge-x86_64.iso \
    -serial stdio -display none -no-reboot > "$X86_LOG" 2>&1 || true
tr -d '\r' < "$X86_LOG" > "${X86_LOG}.tmp" && mv "${X86_LOG}.tmp" "$X86_LOG"
cat "$X86_LOG"

echo ""
echo "=== Running AArch64 QEMU boot & self-tests ==="
timeout 6s qemu-system-aarch64 \
    -M virt -cpu cortex-a57 -m 128M \
    -kernel build/aarch64/winterbridge-aarch64.img \
    -nographic -no-reboot > "$ARM_LOG" 2>&1 || true
tr -d '\r' < "$ARM_LOG" > "${ARM_LOG}.tmp" && mv "${ARM_LOG}.tmp" "$ARM_LOG"
cat "$ARM_LOG"

verify_log() {
    local arch="$1"
    local logfile="$2"
    if ! grep -q "Architecture: ${arch}" "$logfile"; then
        echo "ERROR: ${arch} architecture identification missing in ${logfile}"
        exit 1
    fi
    if ! grep -q "\[WinterBridge\] Kernel self-tests passed" "$logfile"; then
        echo "ERROR: ${arch} self-tests did not pass in ${logfile}"
        exit 1
    fi
    if ! grep -q "\[WinterBridge\] System ready" "$logfile"; then
        echo "ERROR: ${arch} did not reach System ready in ${logfile}"
        exit 1
    fi
    if grep -q "\[TEST\].*: FAIL" "$logfile"; then
        echo "ERROR: ${arch} reported a failing test in ${logfile}"
        exit 1
    fi
}

echo ""
verify_log "x86_64" "$X86_LOG"
verify_log "aarch64" "$ARM_LOG"
echo "=== ALL PHASE 1 DUAL-ARCHITECTURE TESTS PASSED ==="
