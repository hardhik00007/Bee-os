#ifndef BEE_RAMFS_H
#define BEE_RAMFS_H

#include <stddef.h>
#include <stdint.h>

#define FS_NAME_MAX 31
#define FS_DATA_MAX 1024
#define FS_MAX_NODES 96
#define FS_TYPE_FILE 1
#define FS_TYPE_DIR  2
#define FS_SECTOR_SIZE 512u
#define FS_SLOT_SECTORS 256u
#define FS_DISK_NODE_BYTES (1u + 1u + 2u + 4u + (FS_NAME_MAX + 1u) + FS_DATA_MAX)
#define FS_DISK_IMAGE_BYTES (24u + FS_MAX_NODES * FS_DISK_NODE_BYTES)
#define FS_DISK_SECTORS ((FS_DISK_IMAGE_BYTES + FS_SECTOR_SIZE - 1u) / FS_SECTOR_SIZE)
#define FS_DISK_REQUIRED_SECTORS (FS_SLOT_SECTORS + FS_DISK_SECTORS)

typedef int (*fs_block_read_fn)(uint32_t lba, uint32_t sectors, void *buffer);
typedef int (*fs_block_write_fn)(uint32_t lba, uint32_t sectors, const void *buffer);

typedef struct {
    int id;
    int parent;
    uint8_t type;
    uint32_t size;
    char name[FS_NAME_MAX + 1];
} fs_entry_t;

void fs_set_storage(fs_block_read_fn read_fn, fs_block_write_fn write_fn, uint32_t base_lba);
void fs_init(void);
int fs_sync(void);
int fs_is_persistent(void);
int fs_last_sync_ok(void);
int fs_resolve(int cwd, const char *path);
int fs_mkdir(int cwd, const char *path);
int fs_touch(int cwd, const char *path);
int fs_remove(int cwd, const char *path);
int fs_is_ancestor(int ancestor, int node);
int fs_list(int directory, fs_entry_t *out, int capacity);
int fs_read_file(int cwd, const char *path, char *out, size_t capacity);
int fs_write_file(int cwd, const char *path, const char *data, size_t length);
int fs_node_type(int id);
const char *fs_node_name(int id);
uint32_t fs_node_size(int id);
int fs_pwd(int cwd, char *out, size_t capacity);

#endif
