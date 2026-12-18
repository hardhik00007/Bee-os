#ifndef BEE_PMM_H
#define BEE_PMM_H
#include <stdint.h>
#include <stddef.h>
#include <limine.h>
void pmm_init(struct limine_memmap_response *map, uint64_t hhdm_offset);
void *pmm_alloc_page(void);
void *pmm_alloc_pages(size_t count);
void pmm_free_pages(void *address, size_t count);
uint64_t pmm_total_bytes(void);
uint64_t pmm_free_bytes(void);
void *kmalloc(size_t size);
void kfree(void *ptr);
#endif
