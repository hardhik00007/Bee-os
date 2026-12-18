#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

for tool in xorriso limine; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing required tool: $tool" >&2
        exit 1
    fi
done
if [[ ! -f build/kernel.elf ]]; then
    echo "build/kernel.elf not found. Run 'make' first." >&2
    exit 1
fi

DATADIR="$(limine --print-datadir)"
for file in BOOTX64.EFI limine-bios-cd.bin limine-uefi-cd.bin limine-bios.sys; do
    if [[ ! -f "$DATADIR/$file" ]]; then
        echo "Limine data file missing: $DATADIR/$file" >&2
        exit 1
    fi
done

rm -rf iso_root
mkdir -p iso_root/boot iso_root/EFI/BOOT
cp build/kernel.elf iso_root/boot/kernel.elf
cp limine.conf iso_root/boot/limine.conf
cp "$DATADIR/BOOTX64.EFI" iso_root/EFI/BOOT/BOOTX64.EFI
cp "$DATADIR/limine-bios-cd.bin" iso_root/boot/
cp "$DATADIR/limine-uefi-cd.bin" iso_root/boot/
cp "$DATADIR/limine-bios.sys" iso_root/boot/

xorriso -as mkisofs \
    -R -r -J \
    -b boot/limine-bios-cd.bin \
    -no-emul-boot \
    -boot-load-size 4 \
    -boot-info-table \
    -hfsplus \
    -apm-block-size 2048 \
    --efi-boot boot/limine-uefi-cd.bin \
    -efi-boot-part \
    --efi-boot-image \
    --protective-msdos-label \
    iso_root \
    -o build/bee-os.iso

limine bios-install build/bee-os.iso
echo "Created: $ROOT/build/bee-os.iso"
