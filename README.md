# BEE OS 0.3

BEE OS is a small, bootable x86-64 educational operating system written in C with a small amount of GNU assembly. It boots through Limine and is intended to run in QEMU on an Apple Silicon Mac using x86-64 emulation.

The project is deliberately scoped as an educational kernel: the subsystems are small enough for a four-person student team to read, explain, test and extend. It is not a general-purpose replacement for Linux or macOS.

## Implemented in v0.3

- Limine protocol requests for the framebuffer, HHDM and physical memory map.
- A freestanding x86-64 kernel with separate ELF permission segments.
- Framebuffer text console with a compact bitmap font, line wrapping, backspace, scrolling and a restrained dark palette.
- COM1 serial logging for boot and exception diagnostics.
- IDT exception handlers, legacy 8259 PIC remapping, PIT timer IRQ and PS/2 keyboard IRQ.
- PS/2 set-1 keyboard translation with Shift/Caps Lock, extended arrow keys, Home/End and Delete events.
- Editable shell input with left/right cursor movement, Home/End, Delete/Backspace and Up/Down command history.
- Physical page allocator using Limine's usable-memory map and HHDM, with bounds checks and a page-granularity kernel heap.
- Hierarchical filesystem with directories, files, path resolution, read/write/delete, path safety checks and host-side tests.
- Optional persistent filesystem on a QEMU IDE disk using an ATA PIO driver. The filesystem stores two alternating, checksummed snapshots so a partially written newest snapshot can fall back to the previous committed one.
- Cooperative kernel-thread scheduler with per-task kernel stacks and an x86-64 context switch routine. Finished/killed task stacks are reclaimed without reviving completed tasks.
- Interactive shell with command history, quoted arguments, file information and storage/sync status.
- Line-oriented built-in text editor, including `:clear`, `:wq` and `:q` commands.
- Host tests for filesystem operations, persistence snapshots and keyboard scan-code translation.

## Important limitations

Read `docs/LIMITATIONS.md` before presenting this project. In particular:

- The IDE disk layer targets QEMU's primary-master ATA device using legacy PIO and LBA28. It is not a general SATA/NVMe or physical laptop disk driver.
- The on-disk filesystem is a compact snapshot format, not a journaled filesystem. A successful write alternates between two snapshots and checksums node data, but it does not provide POSIX semantics or guarantee recovery from every hardware failure.
- Filesystem writes persist the full snapshot. This is simple and inspectable, but inefficient for large filesystems.
- The scheduler is cooperative. Tasks must yield; a task that never yields can monopolize the CPU.
- Tasks are kernel threads sharing one address space. There is no user mode, per-process address-space isolation, system-call boundary or preemptive context switching.
- The memory allocator tracks the first 1 GiB of physical address space and allocates contiguous 4 KiB pages. It is a teaching allocator, not a production heap or slab allocator.
- Keyboard support targets QEMU's emulated PS/2 controller and set-1 scan codes. USB HID and Mac keyboard hardware are not driven directly.
- The editor is line-oriented. It supports editing by clearing/re-entering content and appending lines; it is not a full-screen editor with arbitrary cursor-position editing.
- The font maps lowercase letters to uppercase and supports a limited punctuation set.
- The interrupt controller setup targets the legacy dual 8259 PIC and PIT. APIC, SMP and multicore scheduling are not implemented.

## Requirements on macOS (Apple Silicon)

The build uses the toolchain already installed for the earlier BEE OS work:

- `x86_64-elf-gcc` and `x86_64-elf-ld` (Homebrew `x86_64-elf-gcc` package)
- `x86_64-elf-readelf`
- Limine v12-compatible command line tool and installed boot data
- `xorriso`
- `qemu-system-x86_64`
- `make`

Install missing packages with:

```sh
brew install x86_64-elf-gcc limine xorriso qemu
```

NASM is not required by this version; the two small assembly files use GNU assembler syntax.

## Build and run

From the extracted `bee-os` directory:

```sh
make clean
make
make check
make test
make run
```

`make run` builds the kernel and hybrid ISO, creates `disk/bee-os-data.img` if it does not exist, then launches QEMU with that file attached as a primary-master IDE disk. Select **BEE OS** in the Limine menu and press Enter.

The first boot with a blank data image formats the BEE OS snapshot store and creates the starter directories and `readme.txt`. Files created inside BEE OS are saved automatically after filesystem mutations.

The data image is stored at `disk/bee-os-data.img` and is intentionally not removed by `make clean`. Keep that file to preserve your BEE OS files. To reset the virtual disk, stop QEMU and remove the image:

```sh
rm disk/bee-os-data.img
```

The next `make run` creates a fresh 16 MiB image.

QEMU sends COM1 output to the Mac Terminal that launched it. The framebuffer console appears in the QEMU window. Click inside QEMU before typing commands.

## Shell commands

```text
help
about
clear
pwd
ls [path]
cd <path>
mkdir <name>
touch <file>
cat <file>
write <file> <text>
edit <file>
rm <path>
stat <path>
mem
heaptest
tasks
run counter <steps>
kill <id>
uptime
history
storage
sync
echo <text>
shutdown
```

Quoted arguments are supported, for example:

```text
mkdir projects
cd projects
touch notes.txt
write notes.txt "BEE OS keeps this note on its virtual disk"
cat notes.txt
stat notes.txt
history
```

Use the Up and Down arrows to recall recent shell commands. Left/Right, Home/End and Delete/Backspace edit the current command line.

The editor is intentionally line-oriented. Run `edit notes.txt`, enter new lines, then type `:wq` on a line to save. Type `:clear` to discard the existing buffer and start again, or `:q` to leave without saving changes.

## Storage format

BEE OS uses a dedicated raw virtual IDE disk image; it does not partition or modify your Mac's drive. The filesystem snapshot is written to two alternating slots starting at LBA 0 and LBA 256. Each slot reserves 200 sectors. The image contains a magic value, format version, generation number and FNV-1a checksum for the node table. On boot, the kernel validates both slots and selects the newest valid snapshot.

This is an educational whole-filesystem snapshot design. It is not a journal, does not support concurrent writers and is not intended for use on a real disk.

## Project layout

```text
bee-os/
  kernel/       entry point, IDT/PIC/PIT and context-switch assembly
  drivers/      serial, framebuffer console, PS/2 keyboard and ATA PIO
  memory/       physical page allocator and simple kernel heap
  filesystem/   hierarchical filesystem and snapshot serialization
  process/      cooperative kernel-thread scheduler
  shell/        command interpreter, line editing and history
  libk/         freestanding string/memory helpers
  include/      kernel utility headers
  external/     Limine protocol header and license
  scripts/      ISO builder and QEMU runner
  docs/         architecture notes and limitations
  tests/        host-side filesystem/persistence and keyboard tests
  disk/         local QEMU disk image (created on first run; not packaged)
```

## Learning approach

Suggested reading order: `kernel/main.c`, `drivers/console.c`, `drivers/keyboard.c`, `kernel/interrupts.c`, `drivers/ata.c`, `memory/pmm.c`, `filesystem/ramfs.c`, `process/task.c`, then `shell/shell.c`. The architecture guide explains how the components call one another and which guarantees the current version does and does not provide.
