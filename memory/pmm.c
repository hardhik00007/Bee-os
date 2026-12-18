#include <stdint.h>
#include <stddef.h>
#include <limine.h>
#include "pmm.h"
#include "kstring.h"

#define PAGE_SIZE 4096ULL
#define MAX_FRAMES 262144ULL /* Track the first 1 GiB of physical memory. */
#define BITMAP_BYTES (MAX_FRAMES / 8ULL)
#define RESERVED_FRAMES 256ULL
#define HEAP_MAGIC 0xBEE04A110CA7E123ULL

static uint8_t frame_bitmap[BITMAP_BYTES];
static uint64_t hhdm;
static uint64_t total_pages;
static uint64_t free_pages;

static int bit_is_set(uint64_t frame) { return (frame_bitmap[frame >> 3] & (1u << (frame & 7u))) != 0; }
static void bit_set(uint64_t frame) { frame_bitmap[frame >> 3] |= (uint8_t)(1u << (frame & 7u)); }
static void bit_clear(uint64_t frame) { frame_bitmap[frame >> 3] &= (uint8_t)~(1u << (frame & 7u)); }

void pmm_init(struct limine_memmap_response *map, uint64_t hhdm_offset) {
    hhdm = hhdm_offset;
    kmemset(frame_bitmap, 0xFF, sizeof(frame_bitmap));
    total_pages = 0;
    free_pages = 0;
    if (!map) return;
    const uint64_t tracked_bytes = MAX_FRAMES * PAGE_SIZE;
    for (uint64_t n = 0; n < map->entry_count; ++n) {
        struct limine_memmap_entry *entry = map->entries[n];
        if (!entry || entry->type != LIMINE_MEMMAP_USABLE || !entry->length) continue;
        if (entry->base >= tracked_bytes) continue;

        /* Saturate the end calculation before rounding down to complete pages. */
        uint64_t end_address = entry->length > tracked_bytes - entry->base
            ? tracked_bytes : entry->base + entry->length;
        uint64_t start = entry->base / PAGE_SIZE;
        if (entry->base % PAGE_SIZE) ++start;
        uint64_t end = end_address / PAGE_SIZE;
        if (start < RESERVED_FRAMES) start = RESERVED_FRAMES;
        if (end > MAX_FRAMES) end = MAX_FRAMES;

        for (uint64_t frame = start; frame < end; ++frame) {
            if (bit_is_set(frame)) {
                bit_clear(frame);
                ++free_pages;
                ++total_pages;
            }
        }
    }
}

void *pmm_alloc_pages(size_t count) {
    if (!count || count > MAX_FRAMES || free_pages < count) return 0;
    uint64_t run = 0, first = 0;
    for (uint64_t frame = RESERVED_FRAMES; frame < MAX_FRAMES; ++frame) {
        if (!bit_is_set(frame)) {
            if (!run) first = frame;
            if (++run == count) {
                for (uint64_t i = 0; i < count; ++i) bit_set(first + i);
                free_pages -= count;
                return (void *)(uintptr_t)(hhdm + first * PAGE_SIZE);
            }
        } else run = 0;
    }
    return 0;
}

void *pmm_alloc_page(void) { return pmm_alloc_pages(1); }

void pmm_free_pages(void *address, size_t count) {
    if (!address || !count) return;
    uint64_t virtual_address = (uint64_t)(uintptr_t)address;
    if (virtual_address < hhdm) return;
    uint64_t physical = virtual_address - hhdm;
    if ((physical & (PAGE_SIZE - 1)) != 0) return;
    uint64_t first = physical / PAGE_SIZE;
    if (first < RESERVED_FRAMES || first >= MAX_FRAMES || count > MAX_FRAMES - first) return;
    for (uint64_t i = 0; i < count; ++i) {
        if (bit_is_set(first + i)) { bit_clear(first + i); ++free_pages; }
    }
}

uint64_t pmm_total_bytes(void) { return total_pages * PAGE_SIZE; }
uint64_t pmm_free_bytes(void) { return free_pages * PAGE_SIZE; }

struct heap_header { uint64_t magic; uint64_t pages; };
void *kmalloc(size_t size) {
    if (!size) size = 1;
    if (size > SIZE_MAX - sizeof(struct heap_header) - (PAGE_SIZE - 1)) return 0;
    size_t total = size + sizeof(struct heap_header);
    size_t pages = (total + PAGE_SIZE - 1) / PAGE_SIZE;
    if (!pages || pages > MAX_FRAMES) return 0;
    struct heap_header *header = (struct heap_header *)pmm_alloc_pages(pages);
    if (!header) return 0;
    header->magic = HEAP_MAGIC;
    header->pages = pages;
    return (void *)(header + 1);
}

void kfree(void *ptr) {
    if (!ptr) return;
    struct heap_header *header = ((struct heap_header *)ptr) - 1;
    if (header->magic != HEAP_MAGIC || !header->pages) return;
    size_t pages = (size_t)header->pages;
    header->magic = 0;
    pmm_free_pages(header, pages);
}
