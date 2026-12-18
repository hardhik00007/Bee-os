# BEE OS 0.3 — quick start on your M2 Mac

You already installed the required Homebrew tools during the earlier setup.

1. Extract the ZIP into `~/projects/` so the project folder is `~/projects/bee-os`.
2. Open Terminal and enter the project:

   ```sh
   cd ~/projects/bee-os
   ```

3. Build and run the host-side tests:

   ```sh
   make clean
   make test
   ```

4. Build the x86-64 kernel and inspect the ELF:

   ```sh
   make
   make check
   ```

5. Build the bootable ISO, create the virtual IDE disk if it does not exist, and start QEMU:

   ```sh
   make run
   ```

Select **BEE OS** in the Limine menu. Use the QEMU window for the framebuffer console; the launching Mac Terminal receives COM1 serial diagnostics.

## First runtime checks

At the shell, run:

```text
about
storage
help
ls
mem
heaptest
run counter 200
history
```

To test persistent files:

```text
mkdir keep
write keep/note.txt "BEE OS disk persistence test"
cat keep/note.txt
shutdown
```

Run `make run` again and then:

```text
cat keep/note.txt
```

The note should still be there if `storage` reported that IDE disk storage was active. The disk file is `disk/bee-os-data.img`; `make clean` deliberately leaves it alone. Delete that image only when you want to reset the BEE OS filesystem.

If `storage` reports RAM-only mode, capture the COM1 output from the Mac Terminal and the QEMU window and inspect the IDE disk attachment before claiming persistence works.
