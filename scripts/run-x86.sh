#!/usr/bin/env bash
set -euo pipefail

exec qemu-system-x86_64 \
    -M q35 \
    -cpu qemu64 \
    -m 128M \
    -cdrom build/x86_64/winterbridge-x86_64.iso \
    -serial stdio \
    -display none \
    -no-reboot
