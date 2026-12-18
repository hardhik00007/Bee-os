#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if [[ ! -f build/bee-os.iso ]]; then
    echo "build/bee-os.iso not found. Run 'make iso' first." >&2
    exit 1
fi
if ! command -v qemu-system-x86_64 >/dev/null 2>&1; then
    echo "qemu-system-x86_64 is not installed." >&2
    exit 1
fi

mkdir -p disk
DISK_IMAGE="$ROOT/disk/bee-os-data.img"
if [[ ! -f "$DISK_IMAGE" ]]; then
    echo "Creating a 16 MiB BEE OS virtual disk..."
    dd if=/dev/zero of="$DISK_IMAGE" bs=1m count=16
fi

exec qemu-system-x86_64 \
    -m 512M \
    -boot order=d \
    -drive "file=$DISK_IMAGE,format=raw,if=ide,index=0,media=disk" \
    -cdrom build/bee-os.iso \
    -serial stdio \
    -no-reboot \
    -no-shutdown
