CROSS ?= x86_64-elf-
HOSTCC ?= cc
CC := $(CROSS)gcc
LD := $(CROSS)ld

CFLAGS := -std=gnu11 -O2 -g -Wall -Wextra -Wshadow \
          -ffreestanding -fno-builtin -fno-stack-protector \
          -fno-pic -fno-pie -fno-asynchronous-unwind-tables \
          -fno-unwind-tables -m64 -march=x86-64 -mcmodel=kernel \
          -mno-red-zone -mno-mmx -mno-sse -mno-sse2 \
          -Iexternal/limine-protocol/include -Iinclude -Idrivers \
          -Ifilesystem -Imemory -Iprocess -Ishell -Ikernel

C_SOURCES := \
    kernel/main.c \
    kernel/interrupts.c \
    drivers/serial.c \
    drivers/console.c \
    drivers/keyboard.c \
    drivers/ata.c \
    memory/pmm.c \
    filesystem/ramfs.c \
    process/task.c \
    shell/shell.c \
    libk/string.c

ASM_SOURCES := kernel/irq.S kernel/context.S
OBJECTS := $(patsubst %.c,build/%.o,$(C_SOURCES)) $(patsubst %.S,build/%.o,$(ASM_SOURCES))

.PHONY: all clean iso run check test
all: build/kernel.elf

build/kernel.elf: $(OBJECTS) kernel/linker.ld
	$(LD) -static -z max-page-size=0x1000 -z noexecstack -T kernel/linker.ld -o $@ $(OBJECTS)

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

iso: build/kernel.elf
	./scripts/make-iso.sh

run: iso
	./scripts/run.sh

build:
	@mkdir -p build

test: | build
	$(HOSTCC) -std=c11 -Wall -Wextra -Iinclude -Ifilesystem tests/host_test.c filesystem/ramfs.c libk/string.c -o build/ramfs-host-test
	./build/ramfs-host-test
	$(HOSTCC) -std=c11 -Wall -Wextra -Idrivers tests/keyboard_test.c drivers/keyboard.c -o build/keyboard-host-test
	./build/keyboard-host-test

check: build/kernel.elf
	x86_64-elf-readelf -h build/kernel.elf
	x86_64-elf-readelf -l build/kernel.elf

clean:
	rm -rf build iso_root
