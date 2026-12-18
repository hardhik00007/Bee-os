# BEE OS architecture

## Boot path

1. QEMU starts an x86-64 PC and firmware loads Limine from the hybrid ISO.
2. Limine parses `limine.conf`, loads `boot/kernel.elf` and services the kernel's framebuffer, HHDM and memory-map requests.
3. `kmain` validates the Limine base revision and framebuffer format, then starts the framebuffer console and COM1 logger.
4. `pmm_init` builds a bitmap of usable physical pages below the 1 GiB tracking ceiling using the HHDM offset.
5. `ata_init` probes the QEMU primary-master ATA device. If the disk is large enough, the filesystem attaches ATA read/write callbacks.
6. `fs_init` validates two on-disk snapshots and mounts the newest valid one. If neither is valid, it seeds the starter tree and writes the first snapshot. If no supported disk is present, the filesystem remains RAM-only.
7. The scheduler initializes, the IDT/PIC/PIT and keyboard queue are enabled, and `shell_run` begins.

## Framebuffer console

`drivers/console.c` owns pixel writes, glyph rendering, terminal cursor state, line wrapping and scrolling. The shell uses the console API rather than writing framebuffer memory directly. The font currently folds lowercase to uppercase.

## Interrupt and keyboard path

The assembly stubs in `kernel/irq.S` save general-purpose registers and call C handlers. The PIT handler increments a tick counter. The keyboard handler reads a PS/2 scan code from port `0x60` and passes it to `keyboard_handle_scancode`. The keyboard driver converts scan codes into ASCII or special key events and places them in a bounded ring buffer. The shell consumes those events outside interrupt context.

The legacy PIC is used; only IRQ0 and IRQ1 are unmasked. The scheduler does not switch tasks from the timer interrupt. It switches only when a kernel thread explicitly calls `task_yield`.

## Memory

`memory/pmm.c` tracks usable physical 4 KiB frames below 1 GiB. Allocated frame pointers are returned through Limine's HHDM mapping. `kmalloc` currently rounds every request to whole pages and stores a small allocation header. This is simple for the project but wastes memory for small objects.

## Persistent filesystem

`filesystem/ramfs.c` stores the live node tree in memory. It accepts optional block read/write callbacks. The QEMU ATA driver attaches those callbacks to the raw virtual IDE disk.

The serialized snapshot has a magic, version, generation and FNV-1a checksum followed by a fixed node table. Two slots start at LBA 0 and LBA 256, each reserving 200 sectors. Each mutation serializes the entire tree to the inactive slot and asks ATA to flush its write cache. At boot, both slots are checked and the newest valid generation is loaded. If both fail validation, the starter tree is created and an initial snapshot is attempted.

This alternating-snapshot mechanism preserves the previous valid copy if a write to the newer slot is interrupted. It is not a journal and does not promise recovery from arbitrary device faults.

## Tasks and shell

`process/task.c` implements a small cooperative kernel-thread scheduler. Each task has a separate kernel stack. `kernel/context.S` saves/restores the SysV callee-saved register set and stack pointer. The demo task counts to a limit and yields repeatedly. These are kernel threads, not user processes.

`shell/shell.c` reads keyboard events, supports line editing and a ten-command in-memory history, tokenizes simple quoted arguments, and calls the filesystem/memory/task APIs. The editor is a line-oriented append/replace-by-clear editor, not a full-screen editor.
