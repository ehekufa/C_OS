#!/usr/bin/env bash
set -euo pipefail

iso=${1:?usage: storage_boot_test.sh ISO DISK}
disk=${2:?usage: storage_boot_test.sh ISO DISK}

for boot in 1 2; do
    echo "Running ATA persistence boot ${boot}/2..."
    set +e
    timeout 30s qemu-system-i386 -m 256M -cdrom "$iso" \
        -drive "file=${disk},format=raw,if=ide,index=0" \
        -boot d -display none -serial stdio -monitor none -no-reboot \
        -device isa-debug-exit,iobase=0xf4,iosize=0x04
    status=$?
    set -e
    if [[ $status -ne 33 ]]; then
        echo "Storage boot test ${boot} failed (QEMU exit ${status})" >&2
        exit 1
    fi
done

echo "ATA PIO persistent-storage cold-reboot test passed."
