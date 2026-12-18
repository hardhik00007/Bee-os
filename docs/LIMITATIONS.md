# BEE OS 0.3 — verified scope and limitations

This document distinguishes implemented features from features that are often implied by the phrase “operating system”. Do not claim features below as implemented.

## Implemented in source

- Limine-loaded x86-64 kernel entry and base-revision check.
- Framebuffer, HHDM and memory-map requests.
- 32-bit RGB framebuffer text console with a compact bitmap font, wrapping, backspace, scrolling and a restrained dark palette.
- COM1 serial logging.
- IDT entries for CPU exception vectors 0–31; fatal exceptions are reported to serial and the console before halting.
- Legacy 8259 PIC remapping, PIT timer IRQ and PS/2 keyboard IRQ.
- PS/2 set-1 scan-code translation with a ring buffer, Shift/Caps Lock, extended arrow keys, Home/End and Delete events.
- Editable shell input with cursor movement, command history recall and quoted arguments.
- Bitmap physical page allocator using Limine's usable-memory map and HHDM, tracking the first 1 GiB of physical address space.
- A contiguous page-granularity `kmalloc`/`kfree` kernel heap.
- Hierarchical fixed-capacity filesystem with directory/file operations and path resolution.
- Optional primary-master ATA PIO disk access using LBA28.
- Two-slot filesystem snapshots with generation numbers and FNV-1a checksums. The loader tries both slots and chooses the newest valid snapshot.
- Automatic whole-snapshot persistence after filesystem mutations when a supported IDE disk is detected.
- Cooperative kernel-thread scheduler with private kernel stacks and an x86-64 callee-saved-register context switch.
- Shell commands for file operations, memory statistics, task demonstrations, storage status, explicit sync and recent command history.
- A line-oriented editor that can append lines, clear/re-enter file content, save or cancel.
- Host-side tests for filesystem paths, file operations, snapshot remount/fallback and keyboard scan-code translation.

## Not implemented

- User mode, ring-3 execution, system calls, per-process virtual address spaces, memory protection or process isolation.
- Preemptive scheduling. The PIT increments uptime, but task switching is cooperative and occurs when a task explicitly yields.
- General process semantics such as `fork`, `exec`, `wait`, signals or dynamic loading.
- APIC, SMP, multicore scheduling or USB HID keyboard support.
- Full page-table management, demand paging, swap, copy-on-write or virtual-memory mapping APIs.
- General-purpose storage support, partitions, SATA/AHCI, NVMe, USB mass storage or real hardware disk testing.
- A journaled filesystem or crash-safe guarantee beyond the alternating checksummed snapshots.
- A full-screen editor with arbitrary cursor positioning, insert/delete line operations or large-file support.
- Networking, graphics acceleration, GUI, audio or general device drivers.

## Design constraints

- The physical allocator tracks the first 1 GiB of physical address space and hands out contiguous 4 KiB pages.
- The kernel heap remains page-granularity; small allocations can consume a full page.
- The filesystem has 96 nodes and stores up to 1023 text bytes per file.
- The on-disk snapshot occupies 200 sectors per slot; slots begin at LBA 0 and LBA 256. The QEMU runner creates a 16 MiB disk image, which is more than sufficient.
- Filesystem changes rewrite the full snapshot to the inactive slot. This is simple and testable but inefficient.
- The ATA driver supports a single primary-master LBA28 ATA disk through polling PIO. It is designed for QEMU's emulated IDE disk and does not detect or use a host Mac drive.
- The console font folds lowercase to uppercase and includes a limited punctuation set.
- The keyboard driver expects QEMU's emulated PS/2 controller and set-1 scan codes.
- The editor is line-oriented; `:clear`, `:wq` and `:q` are the supported editing controls.
- Tasks are cooperative kernel threads sharing the kernel's address space. A task that does not yield can monopolize execution.

## Suggested future work

1. Build a slab/size-class allocator for small kernel objects.
2. Add a block-device abstraction and validate ATA timeout/error behaviour in QEMU.
3. Add filesystem rename, truncate, free-node accounting and stronger on-disk format validation tests.
4. Upgrade the editor to cursor-based full-screen editing.
5. Add timer-driven preemption only after interrupt-frame and context-switch design is carefully redesigned and tested.
6. Add paging, user mode and system calls as a separate advanced milestone.
