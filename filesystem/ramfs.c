#include <stddef.h>
#include <stdint.h>
#include "ramfs.h"
#include "kstring.h"

#define FS_DISK_MAGIC 0x53464542u /* "BEFS" in little-endian bytes */
#define FS_DISK_VERSION 1u
#define FS_SLOT_A 0u
#define FS_SLOT_B 1u

typedef struct {
    uint8_t used;
    uint8_t type;
    int16_t parent;
    uint32_t size;
    char name[FS_NAME_MAX + 1];
    char data[FS_DATA_MAX];
} fs_node_t;

typedef struct __attribute__((packed)) {
    uint8_t used;
    uint8_t type;
    int16_t parent;
    uint32_t size;
    char name[FS_NAME_MAX + 1];
    char data[FS_DATA_MAX];
} fs_disk_node_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint64_t generation;
    uint32_t checksum;
    uint32_t reserved;
    fs_disk_node_t nodes[FS_MAX_NODES];
} fs_disk_image_t;

_Static_assert(sizeof(fs_disk_node_t) == FS_DISK_NODE_BYTES, "filesystem disk node size mismatch");
_Static_assert(sizeof(fs_disk_image_t) <= FS_DISK_SECTORS * FS_SECTOR_SIZE, "filesystem disk image too large");

static fs_node_t nodes[FS_MAX_NODES];
static uint8_t disk_buffer[FS_DISK_SECTORS * FS_SECTOR_SIZE] __attribute__((aligned(16)));
static fs_block_read_fn storage_read;
static fs_block_write_fn storage_write;
static uint32_t storage_base_lba;
static uint64_t disk_generation;
static int active_slot = -1;
static int storage_attached;
static int last_sync_ok = 1;

static size_t bounded_strlen(const char *text, size_t maximum) {
    size_t length = 0;
    while (length < maximum && text[length]) ++length;
    return length;
}

static int name_copy(char *dst, const char *src) {
    if (!src) return 0;
    size_t n = bounded_strlen(src, FS_NAME_MAX + 1);
    if (!n || n > FS_NAME_MAX) return 0;
    if (kstrcmp(src, ".") == 0 || kstrcmp(src, "..") == 0) return 0;
    for (size_t i = 0; i < n; ++i)
        if (src[i] == '/' || src[i] == '\\') return 0;
    kmemcpy(dst, src, n + 1);
    return 1;
}

static int child_find(int parent, const char *name) {
    if (!name || parent < 0 || parent >= FS_MAX_NODES) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && nodes[i].parent == parent && kstrcmp(nodes[i].name, name) == 0)
            return i;
    return -1;
}

static int alloc_node(int parent, const char *name, uint8_t type) {
    char checked_name[FS_NAME_MAX + 1];
    if (parent < 0 || parent >= FS_MAX_NODES || !nodes[parent].used ||
        nodes[parent].type != FS_TYPE_DIR ||
        (type != FS_TYPE_DIR && type != FS_TYPE_FILE) ||
        !name_copy(checked_name, name) || child_find(parent, checked_name) >= 0)
        return -1;

    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (!nodes[i].used) {
            kmemset(&nodes[i], 0, sizeof(nodes[i]));
            nodes[i].used = 1;
            nodes[i].type = type;
            nodes[i].parent = (int16_t)parent;
            kmemcpy(nodes[i].name, checked_name, sizeof(checked_name));
            return i;
        }
    }
    return -1;
}

static void seed_filesystem(void) {
    kmemset(nodes, 0, sizeof(nodes));
    nodes[0].used = 1;
    nodes[0].type = FS_TYPE_DIR;
    nodes[0].parent = -1;
    (void)alloc_node(0, "home", FS_TYPE_DIR);
    (void)alloc_node(0, "tmp", FS_TYPE_DIR);
    (void)alloc_node(0, "docs", FS_TYPE_DIR);
    int readme = alloc_node(0, "readme.txt", FS_TYPE_FILE);
    if (readme >= 0) {
        const char *text =
            "BEE OS is a small educational kernel.\n"
            "This filesystem is backed by a virtual disk when one is available.\n"
            "Use help to explore the shell.\n";
        size_t n = kstrlen(text);
        kmemcpy(nodes[readme].data, text, n + 1);
        nodes[readme].size = (uint32_t)n;
    }
}

static uint32_t checksum_nodes(const fs_disk_node_t *disk_nodes) {
    const uint8_t *bytes = (const uint8_t *)disk_nodes;
    size_t length = sizeof(fs_disk_node_t) * FS_MAX_NODES;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < length; ++i) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

static int disk_image_valid(const fs_disk_image_t *image) {
    if (image->magic != FS_DISK_MAGIC || image->version != FS_DISK_VERSION)
        return 0;
    if (image->checksum != checksum_nodes(image->nodes)) return 0;

    const fs_disk_node_t *root = &image->nodes[0];
    if (!root->used || root->type != FS_TYPE_DIR || root->parent != -1 ||
        root->name[0] != '\0' || root->size != 0)
        return 0;

    for (int i = 1; i < FS_MAX_NODES; ++i) {
        const fs_disk_node_t *node = &image->nodes[i];
        if (!node->used) continue;
        if (node->used != 1 || (node->type != FS_TYPE_DIR && node->type != FS_TYPE_FILE))
            return 0;
        if (node->parent < 0 || node->parent >= FS_MAX_NODES || node->parent == i)
            return 0;
        if (!image->nodes[node->parent].used || image->nodes[node->parent].type != FS_TYPE_DIR)
            return 0;
        size_t name_length = bounded_strlen(node->name, sizeof(node->name));
        if (!name_length || name_length >= sizeof(node->name) ||
            kstrcmp(node->name, ".") == 0 || kstrcmp(node->name, "..") == 0)
            return 0;
        for (size_t n = 0; n < name_length; ++n)
            if (node->name[n] == '/' || node->name[n] == '\\') return 0;
        if (node->size >= FS_DATA_MAX) return 0;
        if (node->type == FS_TYPE_DIR && node->size != 0) return 0;
        if (node->type == FS_TYPE_FILE && node->data[node->size] != '\0') return 0;

        for (int previous = 1; previous < i; ++previous) {
            const fs_disk_node_t *other = &image->nodes[previous];
            if (other->used && other->parent == node->parent &&
                kstrcmp(other->name, node->name) == 0)
                return 0;
        }

        int ancestor = node->parent;
        int depth = 0;
        while (ancestor != 0 && depth++ < FS_MAX_NODES) {
            if (ancestor < 0 || ancestor >= FS_MAX_NODES || !image->nodes[ancestor].used)
                return 0;
            ancestor = image->nodes[ancestor].parent;
        }
        if (ancestor != 0 || depth >= FS_MAX_NODES) return 0;
    }
    return 1;
}

static void load_disk_nodes(const fs_disk_image_t *image) {
    kmemset(nodes, 0, sizeof(nodes));
    for (int i = 0; i < FS_MAX_NODES; ++i) {
        const fs_disk_node_t *source = &image->nodes[i];
        nodes[i].used = source->used;
        nodes[i].type = source->type;
        nodes[i].parent = source->parent;
        nodes[i].size = source->size;
        kmemcpy(nodes[i].name, source->name, sizeof(nodes[i].name));
        kmemcpy(nodes[i].data, source->data, sizeof(nodes[i].data));
    }
}

static void prepare_disk_image(void) {
    fs_disk_image_t *image = (fs_disk_image_t *)disk_buffer;
    kmemset(disk_buffer, 0, sizeof(disk_buffer));
    image->magic = FS_DISK_MAGIC;
    image->version = FS_DISK_VERSION;
    image->generation = disk_generation + 1;
    for (int i = 0; i < FS_MAX_NODES; ++i) {
        fs_disk_node_t *destination = &image->nodes[i];
        destination->used = nodes[i].used;
        destination->type = nodes[i].type;
        destination->parent = nodes[i].parent;
        destination->size = nodes[i].size;
        kmemcpy(destination->name, nodes[i].name, sizeof(destination->name));
        kmemcpy(destination->data, nodes[i].data, sizeof(destination->data));
    }
    image->checksum = checksum_nodes(image->nodes);
}

void fs_set_storage(fs_block_read_fn read_fn, fs_block_write_fn write_fn, uint32_t base_lba) {
    storage_read = read_fn;
    storage_write = write_fn;
    storage_base_lba = base_lba;
    storage_attached = read_fn != 0 && write_fn != 0;
}

int fs_sync(void) {
    if (!storage_attached) {
        last_sync_ok = 0;
        return 0;
    }
    prepare_disk_image();
    fs_disk_image_t *image = (fs_disk_image_t *)disk_buffer;
    int target_slot = active_slot < 0 ? FS_SLOT_A : (active_slot == FS_SLOT_A ? FS_SLOT_B : FS_SLOT_A);
    uint32_t lba = storage_base_lba + (uint32_t)target_slot * FS_SLOT_SECTORS;
    if (!storage_write(lba, FS_DISK_SECTORS, disk_buffer)) {
        last_sync_ok = 0;
        return 0;
    }
    active_slot = target_slot;
    disk_generation = image->generation;
    last_sync_ok = 1;
    return 1;
}

static int try_load_slot(int slot, uint64_t *generation_out) {
    uint32_t lba = storage_base_lba + (uint32_t)slot * FS_SLOT_SECTORS;
    if (!storage_read(lba, FS_DISK_SECTORS, disk_buffer)) return 0;
    fs_disk_image_t *image = (fs_disk_image_t *)disk_buffer;
    if (!disk_image_valid(image)) return 0;
    load_disk_nodes(image);
    *generation_out = image->generation;
    return 1;
}

void fs_init(void) {
    disk_generation = 0;
    active_slot = -1;
    last_sync_ok = 1;
    seed_filesystem();

    if (!storage_attached) return;

    uint64_t generation_a = 0, generation_b = 0;
    int valid_a = try_load_slot(FS_SLOT_A, &generation_a);
    if (valid_a) active_slot = FS_SLOT_A;

    int valid_b = try_load_slot(FS_SLOT_B, &generation_b);
    if (valid_b && (!valid_a || generation_b > generation_a)) {
        /* Slot B is newer (or A is invalid), so keep the loaded B snapshot. */
        active_slot = FS_SLOT_B;
        disk_generation = generation_b;
    } else if (valid_a) {
        /* Slot B was invalid or older. Reload A if B's read overwrote the buffer. */
        if (!try_load_slot(FS_SLOT_A, &generation_a)) {
            seed_filesystem();
            active_slot = -1;
            disk_generation = 0;
        } else {
            active_slot = FS_SLOT_A;
            disk_generation = generation_a;
        }
    }

    if (active_slot < 0) {
        seed_filesystem();
        disk_generation = 0;
        (void)fs_sync();
    } else {
        last_sync_ok = 1;
    }
}

int fs_is_persistent(void) { return storage_attached && active_slot >= 0; }
int fs_last_sync_ok(void) { return last_sync_ok; }

static void persist_after_change(void) {
    if (storage_attached) (void)fs_sync();
}

int fs_resolve(int cwd, const char *path) {
    if (!path || !*path)
        return cwd >= 0 && cwd < FS_MAX_NODES && nodes[cwd].used ? cwd : -1;
    int current = path[0] == '/' ? 0 : cwd;
    if (current < 0 || current >= FS_MAX_NODES || !nodes[current].used) return -1;
    char token[FS_NAME_MAX + 1];
    while (*path) {
        while (*path == '/') ++path;
        if (!*path) break;
        size_t pos = 0;
        while (*path && *path != '/') {
            if (pos >= FS_NAME_MAX) return -1;
            token[pos++] = *path++;
        }
        token[pos] = '\0';
        if (kstrcmp(token, ".") == 0) continue;
        if (kstrcmp(token, "..") == 0) {
            if (current != 0) current = nodes[current].parent;
            continue;
        }
        current = child_find(current, token);
        if (current < 0) return -1;
    }
    return current;
}

static int split_parent(int cwd, const char *path, int *parent_out, char *name_out) {
    char copy[256];
    if (!path) return 0;
    size_t n = kstrlen(path);
    if (!n || n >= sizeof(copy)) return 0;
    kmemcpy(copy, path, n + 1);
    while (n > 1 && copy[n - 1] == '/') copy[--n] = '\0';
    char *last = copy;
    for (size_t i = 0; i < n; ++i) if (copy[i] == '/') last = &copy[i + 1];
    if (!name_copy(name_out, last)) return 0;
    if (last == copy) {
        *parent_out = cwd;
    } else if (last == copy + 1 && copy[0] == '/') {
        *parent_out = 0;
    } else {
        char saved = last[-1];
        last[-1] = '\0';
        *parent_out = fs_resolve(cwd, copy);
        last[-1] = saved;
    }
    return *parent_out >= 0 && *parent_out < FS_MAX_NODES &&
           nodes[*parent_out].used && nodes[*parent_out].type == FS_TYPE_DIR;
}

int fs_mkdir(int cwd, const char *path) {
    int parent; char name[FS_NAME_MAX + 1];
    if (!split_parent(cwd, path, &parent, name)) return -1;
    int id = alloc_node(parent, name, FS_TYPE_DIR);
    if (id >= 0) persist_after_change();
    return id;
}

int fs_touch(int cwd, const char *path) {
    int existing = fs_resolve(cwd, path);
    if (existing >= 0) return nodes[existing].type == FS_TYPE_FILE ? existing : -1;
    int parent; char name[FS_NAME_MAX + 1];
    if (!split_parent(cwd, path, &parent, name)) return -1;
    int id = alloc_node(parent, name, FS_TYPE_FILE);
    if (id >= 0) persist_after_change();
    return id;
}

int fs_remove(int cwd, const char *path) {
    int id = fs_resolve(cwd, path);
    if (id <= 0) return 0;
    if (nodes[id].type == FS_TYPE_DIR) {
        for (int i = 1; i < FS_MAX_NODES; ++i)
            if (nodes[i].used && nodes[i].parent == id) return 0;
    }
    kmemset(&nodes[id], 0, sizeof(nodes[id]));
    persist_after_change();
    return 1;
}

int fs_is_ancestor(int ancestor, int node) {
    if (ancestor < 0 || ancestor >= FS_MAX_NODES || node < 0 || node >= FS_MAX_NODES ||
        !nodes[ancestor].used || !nodes[node].used) return 0;
    int current = node;
    for (int depth = 0; depth < FS_MAX_NODES; ++depth) {
        if (current == ancestor) return 1;
        if (current == 0) return 0;
        current = nodes[current].parent;
        if (current < 0 || current >= FS_MAX_NODES || !nodes[current].used) return 0;
    }
    return 0;
}

int fs_list(int directory, fs_entry_t *out, int capacity) {
    if (directory < 0 || directory >= FS_MAX_NODES || !nodes[directory].used ||
        nodes[directory].type != FS_TYPE_DIR || capacity < 0) return -1;
    int count = 0;
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (nodes[i].used && nodes[i].parent == directory) {
            if (out && count < capacity) {
                out[count].id = i;
                out[count].parent = nodes[i].parent;
                out[count].type = nodes[i].type;
                out[count].size = nodes[i].size;
                kstrcpy(out[count].name, nodes[i].name);
            }
            ++count;
        }
    }
    return count;
}

int fs_read_file(int cwd, const char *path, char *out, size_t capacity) {
    int id = fs_resolve(cwd, path);
    if (id < 0 || nodes[id].type != FS_TYPE_FILE || !out || !capacity) return -1;
    size_t n = nodes[id].size;
    if (n >= capacity) n = capacity - 1;
    kmemcpy(out, nodes[id].data, n);
    out[n] = '\0';
    return (int)n;
}

int fs_write_file(int cwd, const char *path, const char *data, size_t length) {
    if ((!data && length) || length >= FS_DATA_MAX) return 0;
    int id = fs_resolve(cwd, path);
    if (id < 0) {
        int parent;
        char name[FS_NAME_MAX + 1];
        if (!split_parent(cwd, path, &parent, name)) return 0;
        id = alloc_node(parent, name, FS_TYPE_FILE);
    }
    if (id < 0 || nodes[id].type != FS_TYPE_FILE) return 0;
    if (length) kmemcpy(nodes[id].data, data, length);
    nodes[id].data[length] = '\0';
    nodes[id].size = (uint32_t)length;
    persist_after_change();
    return 1;
}

int fs_node_type(int id) {
    return id >= 0 && id < FS_MAX_NODES && nodes[id].used ? nodes[id].type : 0;
}

const char *fs_node_name(int id) {
    return id >= 0 && id < FS_MAX_NODES && nodes[id].used ? nodes[id].name : "";
}

uint32_t fs_node_size(int id) {
    return id >= 0 && id < FS_MAX_NODES && nodes[id].used ? nodes[id].size : 0;
}

int fs_pwd(int cwd, char *out, size_t capacity) {
    if (!out || capacity < 2 || cwd < 0 || cwd >= FS_MAX_NODES || !nodes[cwd].used) return 0;
    int chain[FS_MAX_NODES];
    int count = 0;
    int id = cwd;
    while (id > 0 && count < FS_MAX_NODES) {
        chain[count++] = id;
        id = nodes[id].parent;
        if (id < 0 || id >= FS_MAX_NODES || !nodes[id].used) return 0;
    }
    size_t used = 0;
    out[used++] = '/';
    while (count) {
        const char *name = nodes[chain[--count]].name;
        size_t n = kstrlen(name);
        if (used + n + (count ? 1u : 0u) >= capacity) return 0;
        kmemcpy(out + used, name, n);
        used += n;
        if (count) out[used++] = '/';
    }
    out[used] = '\0';
    return 1;
}
