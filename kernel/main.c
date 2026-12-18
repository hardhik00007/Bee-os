#include <stdint.h>
#include <limine.h>
#include "console.h"
#include "serial.h"
#include "ata.h"
#include "pmm.h"
#include "ramfs.h"
#include "task.h"
#include "interrupts.h"
#include "shell.h"

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t requests_start[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile uint64_t base_revision[] = LIMINE_BASE_REVISION(3);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t requests_end[] = LIMINE_REQUESTS_END_MARKER;

static void stop_with_error(const char *message) {
    serial_write(message);
    serial_write("\r\n");
    console_write_color("\nBOOT ERROR: ", COLOR_ERROR);
    console_write_color(message, COLOR_ERROR);
    console_putc('\n');
    for (;;) __asm__ volatile ("cli; hlt");
}

void kmain(void) {
    serial_init();
    serial_write("BEE OS kernel entry reached.\r\n");
    if (!LIMINE_BASE_REVISION_SUPPORTED(base_revision)) {
        stop_with_error("Limine base revision 3 is not supported.");
    }

    struct limine_framebuffer_response *fb_response = framebuffer_request.response;
    if (!fb_response || fb_response->framebuffer_count == 0 || !fb_response->framebuffers) {
        stop_with_error("Limine did not provide a framebuffer.");
    }

    struct limine_framebuffer *fb = fb_response->framebuffers[0];
    if (!fb || !fb->address || fb->bpp != 32 ||
        fb->memory_model != LIMINE_FRAMEBUFFER_RGB ||
        fb->red_mask_size != 8 || fb->green_mask_size != 8 || fb->blue_mask_size != 8 ||
        fb->red_mask_shift > 24 || fb->green_mask_shift > 24 || fb->blue_mask_shift > 24 ||
        fb->pitch < fb->width * 4) {
        stop_with_error("Unsupported framebuffer mode.");
    }

    console_init(fb);
    console_write_color("v0.3", COLOR_MUTED);
    console_write("  x86_64 educational kernel\n\n");

    if (!hhdm_request.response || !memmap_request.response) {
        stop_with_error("Limine memory information is unavailable.");
    }
    pmm_init(memmap_request.response, hhdm_request.response->offset);
    console_write("memory manager  ");
    console_write_color("ready", COLOR_ACCENT);
    console_write("  ");
    console_write_u64(pmm_free_bytes() / (1024 * 1024));
    console_write(" MiB free\n");

    int disk_available = ata_init();
    if (disk_available && ata_sector_count() >= FS_DISK_REQUIRED_SECTORS) {
        fs_set_storage(ata_read_sectors, ata_write_sectors, 0);
    }
    fs_init();
    console_write("filesystem      ");
    if (fs_is_persistent()) {
        console_write_color("disk-backed", COLOR_ACCENT);
        console_write("  (two-slot snapshots)");
    } else if (disk_available) {
        console_write_color("RAM-backed", COLOR_MUTED);
        console_write("  (disk too small or write failed)");
    } else {
        console_write_color("RAM-backed", COLOR_MUTED);
        console_write("  (no IDE disk detected)");
    }
    console_putc('\n');
    if (fs_is_persistent() && !fs_last_sync_ok())
        console_write_color("warning: filesystem sync failed\n", COLOR_ERROR);

    task_init();
    interrupts_init();
    console_write("timer + keyboard ");
    console_write_color("interrupts enabled", COLOR_ACCENT);
    console_write("\n\n");
    console_write_color("Type help to see available commands.\n\n", COLOR_MUTED);
    serial_write("BEE OS initialization complete. Entering shell.\r\n");

    shell_run();
}
