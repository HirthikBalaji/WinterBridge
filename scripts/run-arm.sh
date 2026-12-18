#!/usr/bin/env bash
set -euo pipefail

exec qemu-system-aarch64 \
    -M virt \
    -cpu cortex-a57 \
    -m 128M \
    -kernel build/aarch64/winterbridge-aarch64.img \
    -nographic \
    -no-reboot
