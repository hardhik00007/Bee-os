# BEE OS next steps

This roadmap separates the current v0.3 implementation from the next development milestones.

## Before adding features: validate on the Mac

1. Run `make test` and `make run` on the target M2 Mac.
2. Confirm the framebuffer console, keyboard input, shell and cooperative task switching.
3. Confirm the IDE disk is detected (`storage` in the shell).
4. Create a file, shut down, relaunch QEMU, and confirm the file remains.
5. Check serial output for ATA timeout or exception messages if anything fails.

## Recommended v0.4 work

1. Add more host tests for path edge cases, malformed on-disk images, truncated reads, full-node tables and disk callback failures.
2. Add a small-object allocator (size classes/slabs) above the physical page allocator.
3. Add filesystem truncate/rename operations and node-capacity/free-space reporting.
4. Improve the text editor beyond append/clear mode: cursor movement between lines, insert/delete, and a clear save/cancel UI.
5. Improve storage diagnostics and ATA error reporting; keep the raw disk layout versioned.

## Advanced milestones (separate project scope)

- Preemptive scheduling requires a deliberate redesign of interrupt frames and context switching. Do not add a task switch directly to the current timer handler.
- User/kernel privilege separation requires page tables, ring-3 entry, validated system calls and per-process address spaces.
- Virtual memory needs page-table management, mapping APIs, page faults and a clear physical allocator contract.
- APIC/SMP, USB, networking and GUI support should remain stretch goals until the current single-core kernel is stable.
