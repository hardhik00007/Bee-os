#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ramfs.h"

#define HOST_DISK_BYTES (FS_DISK_REQUIRED_SECTORS * FS_SECTOR_SIZE)
static uint8_t host_disk[HOST_DISK_BYTES];
static int fail_disk_writes;

static int check(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 0;
    }
    printf("PASS: %s\n", message);
    return 1;
}

static int memory_disk_read(uint32_t lba, uint32_t sectors, void *buffer) {
    uint64_t offset = (uint64_t)lba * FS_SECTOR_SIZE;
    uint64_t length = (uint64_t)sectors * FS_SECTOR_SIZE;
    if (!buffer || offset > sizeof(host_disk) || length > sizeof(host_disk) - offset)
        return 0;
    memcpy(buffer, host_disk + offset, (size_t)length);
    return 1;
}

static int memory_disk_write(uint32_t lba, uint32_t sectors, const void *buffer) {
    if (fail_disk_writes) return 0;
    uint64_t offset = (uint64_t)lba * FS_SECTOR_SIZE;
    uint64_t length = (uint64_t)sectors * FS_SECTOR_SIZE;
    if (!buffer || offset > sizeof(host_disk) || length > sizeof(host_disk) - offset)
        return 0;
    memcpy(host_disk + offset, buffer, (size_t)length);
    return 1;
}

static int test_ram_filesystem(void) {
    int ok = 1;
    char buffer[FS_DATA_MAX];
    char path[128];
    fs_entry_t entries[FS_MAX_NODES];

    fs_set_storage(0, 0, 0);
    fs_init();
    ok &= check(fs_resolve(0, "/") == 0, "root directory resolves");
    ok &= check(fs_mkdir(0, "/projects") >= 0, "create absolute directory");
    int projects = fs_resolve(0, "/projects");
    ok &= check(projects >= 0, "resolve created directory");
    ok &= check(fs_mkdir(projects, "bee") >= 0, "create nested directory");
    int bee = fs_resolve(projects, "bee");
    ok &= check(bee >= 0, "resolve nested directory");
    ok &= check(fs_touch(bee, "notes.txt") >= 0, "create file");
    const char *message = "filesystem test passed\n";
    ok &= check(fs_write_file(bee, "notes.txt", message, strlen(message)), "write file content");
    int length = fs_read_file(bee, "notes.txt", buffer, sizeof(buffer));
    ok &= check(length == (int)strlen(message) && strcmp(buffer, message) == 0, "read file content");
    ok &= check(fs_pwd(bee, path, sizeof(path)) && strcmp(path, "/projects/bee") == 0, "build absolute working path");
    int count = fs_list(bee, entries, FS_MAX_NODES);
    ok &= check(count == 1 && strcmp(entries[0].name, "notes.txt") == 0, "list directory entries");
    ok &= check(fs_mkdir(bee, ".") < 0 && fs_mkdir(bee, "..") < 0, "reject special directory names");
    ok &= check(!fs_write_file(bee, "bad.txt", 0, 1), "reject non-empty write with null data");
    ok &= check(fs_is_ancestor(projects, bee), "ancestor check recognises parent directory");
    ok &= check(!fs_is_ancestor(bee, projects), "ancestor check rejects unrelated direction");
    ok &= check(!fs_remove(projects, "bee"), "refuse to remove non-empty directory");
    ok &= check(fs_remove(bee, "notes.txt"), "remove file");
    ok &= check(fs_remove(projects, "bee"), "remove empty directory");
    ok &= check(fs_remove(0, "projects"), "remove now-empty parent directory");
    return ok;
}

static int test_persistent_filesystem(void) {
    int ok = 1;
    char buffer[FS_DATA_MAX];
    memset(host_disk, 0, sizeof(host_disk));
    fs_set_storage(memory_disk_read, memory_disk_write, 0);
    fs_init();

    ok &= check(fs_is_persistent(), "blank virtual disk receives a new filesystem snapshot");
    ok &= check(fs_last_sync_ok(), "initial filesystem snapshot writes successfully");
    ok &= check(fs_mkdir(0, "persist") >= 0, "persistent filesystem creates directory");
    ok &= check(fs_touch(0, "persist/notes.txt") >= 0, "persistent filesystem creates file");
    const char *text = "survives a simulated reboot";
    ok &= check(fs_write_file(0, "persist/notes.txt", text, strlen(text)), "persistent filesystem writes file contents");
    ok &= check(fs_sync(), "explicit filesystem sync succeeds");

    fs_init(); /* Simulate a kernel restart while the virtual disk remains intact. */
    int length = fs_read_file(0, "persist/notes.txt", buffer, sizeof(buffer));
    ok &= check(fs_is_persistent(), "filesystem remounts from virtual disk");
    ok &= check(length == (int)strlen(text) && strcmp(buffer, text) == 0,
                 "file contents survive simulated reboot");

    /* Damage the newest alternating slot. The previous valid snapshot must remain usable. */
    host_disk[0] ^= 0xFF;
    fs_init();
    length = fs_read_file(0, "persist/notes.txt", buffer, sizeof(buffer));
    ok &= check(fs_is_persistent(), "filesystem falls back to the older valid snapshot");
    ok &= check(length == (int)strlen(text) && strcmp(buffer, text) == 0,
                 "previous committed snapshot retains the file contents");

    fail_disk_writes = 1;
    ok &= check(fs_mkdir(0, "unsaved") >= 0, "filesystem mutation remains available in RAM if a disk write fails");
    ok &= check(!fs_last_sync_ok(), "filesystem records a failed snapshot write");
    fail_disk_writes = 0;
    fs_init();
    ok &= check(fs_resolve(0, "unsaved") < 0, "failed snapshot does not replace the last committed disk state");

    fs_set_storage(0, 0, 0);
    return ok;
}

int main(void) {
    int ok = test_ram_filesystem();
    ok &= test_persistent_filesystem();
    if (!ok) return 1;
    puts("All BEE OS filesystem tests passed.");
    return 0;
}
