#include <stdint.h>
#include <stddef.h>
#include "shell.h"
#include "console.h"
#include "keyboard.h"
#include "interrupts.h"
#include "ramfs.h"
#include "task.h"
#include "pmm.h"
#include "kstring.h"

static int current_directory;
static char line_buffer[256];
#define SHELL_HISTORY_COUNT 10
static char command_history[SHELL_HISTORY_COUNT][256];
static unsigned history_count;
static unsigned history_next;

static void history_add(const char *line) {
    if (!line || !*line) return;
    if (history_count && kstrcmp(command_history[(history_next + SHELL_HISTORY_COUNT - 1) % SHELL_HISTORY_COUNT], line) == 0)
        return;
    kstrcpy(command_history[history_next], line);
    history_next = (history_next + 1) % SHELL_HISTORY_COUNT;
    if (history_count < SHELL_HISTORY_COUNT) ++history_count;
}

static void command_history_show(void) {
    unsigned first = (history_next + SHELL_HISTORY_COUNT - history_count) % SHELL_HISTORY_COUNT;
    for (unsigned i = 0; i < history_count; ++i) {
        console_write_u64(i + 1);
        console_write("  ");
        console_write(command_history[(first + i) % SHELL_HISTORY_COUNT]);
        console_putc('\n');
    }
    if (!history_count) console_write_color("No commands recorded yet.\n", COLOR_MUTED);
}

static void report_sync_warning(void) {
    if (fs_is_persistent() && !fs_last_sync_ok())
        console_write_color("warning: change is in RAM but the disk snapshot could not be saved\n", COLOR_ERROR);
}

static void print_prompt(void) {
    char path[160];
    if (!fs_pwd(current_directory, path, sizeof(path))) kstrcpy(path, "/");
    console_write_color("bee", COLOR_ACCENT);
    console_write("@bee-os:");
    console_write_color(path, COLOR_MUTED);
    console_write("$ ");
}

static void redraw_input(const char *buffer, size_t length, size_t cursor,
                         uint64_t start_column, uint64_t start_row) {
    console_set_cursor(start_column, start_row);
    for (size_t i = 0; i < length; ++i) console_putc(buffer[i]);
    console_clear_to_eol();
    console_set_cursor(start_column + cursor, start_row);
}

static void read_line(char *buffer, size_t capacity, int allow_history) {
    size_t length = 0;
    size_t cursor = 0;
    unsigned history_offset = 0;
    char draft[256];
    draft[0] = '\0';
    uint64_t start_column = 0, start_row = 0;
    if (!capacity) return;
    buffer[0] = '\0';
    console_get_cursor(&start_column, &start_row);

    uint64_t columns = console_columns();
    size_t max_length = capacity - 1;
    if (columns <= start_column + 1) max_length = 0;
    else if (max_length > columns - start_column - 1)
        max_length = (size_t)(columns - start_column - 1);

    uint64_t observed_tick = timer_ticks();
    for (;;) {
        uint16_t key;
        if (!keyboard_getkey(&key)) {
            __asm__ volatile ("hlt");
            uint64_t now = timer_ticks();
            while (observed_tick < now) {
                task_yield();
                ++observed_tick;
            }
            continue;
        }

        if (key == '\n') {
            redraw_input(buffer, length, length, start_column, start_row);
            console_putc('\n');
            buffer[length] = '\0';
            return;
        }

        if (allow_history && key == KEY_UP) {
            if (history_count && history_offset < history_count) {
                if (history_offset == 0) kstrcpy(draft, buffer);
                ++history_offset;
                unsigned index = (history_next + SHELL_HISTORY_COUNT - history_offset) % SHELL_HISTORY_COUNT;
                kstrcpy(buffer, command_history[index]);
                length = kstrlen(buffer);
                if (length > max_length) { length = max_length; buffer[length] = '\0'; }
                cursor = length;
                redraw_input(buffer, length, cursor, start_column, start_row);
            }
            continue;
        }

        if (allow_history && key == KEY_DOWN) {
            if (history_offset) {
                --history_offset;
                if (history_offset == 0) {
                    kstrcpy(buffer, draft);
                } else {
                    unsigned index = (history_next + SHELL_HISTORY_COUNT - history_offset) % SHELL_HISTORY_COUNT;
                    kstrcpy(buffer, command_history[index]);
                }
                length = kstrlen(buffer);
                if (length > max_length) { length = max_length; buffer[length] = '\0'; }
                cursor = length;
                redraw_input(buffer, length, cursor, start_column, start_row);
            }
            continue;
        }

        if (key == KEY_LEFT) {
            if (cursor) --cursor;
            console_set_cursor(start_column + cursor, start_row);
            continue;
        }
        if (key == KEY_RIGHT) {
            if (cursor < length) ++cursor;
            console_set_cursor(start_column + cursor, start_row);
            continue;
        }
        if (key == KEY_HOME) {
            cursor = 0;
            console_set_cursor(start_column, start_row);
            continue;
        }
        if (key == KEY_END) {
            cursor = length;
            console_set_cursor(start_column + cursor, start_row);
            continue;
        }

        if (key == '\b') {
            if (cursor) {
                for (size_t i = cursor; i < length; ++i) buffer[i - 1] = buffer[i];
                --cursor;
                --length;
                buffer[length] = '\0';
                history_offset = 0;
                redraw_input(buffer, length, cursor, start_column, start_row);
            }
            continue;
        }

        if (key == KEY_DELETE) {
            if (cursor < length) {
                for (size_t i = cursor + 1; i < length; ++i) buffer[i - 1] = buffer[i];
                --length;
                buffer[length] = '\0';
                history_offset = 0;
                redraw_input(buffer, length, cursor, start_column, start_row);
            }
            continue;
        }

        if (key == '\t') key = ' ';
        if (key >= 32 && key <= 126 && length < max_length) {
            for (size_t i = length; i > cursor; --i) buffer[i] = buffer[i - 1];
            buffer[cursor++] = (char)key;
            ++length;
            buffer[length] = '\0';
            history_offset = 0;
            redraw_input(buffer, length, cursor, start_column, start_row);
        }
    }
}

static int split_args(char *line, char **argv, int max_args) {
    int count = 0;
    char *read = line;
    char *write = line;
    while (*read && count < max_args) {
        while (*read == ' ' || *read == '\t') ++read;
        if (!*read) break;

        char quote = 0;
        if (*read == '\'' || *read == '"') quote = *read++;
        argv[count++] = write;

        while (*read) {
            if (quote) {
                if (*read == quote) { ++read; break; }
            } else if (*read == ' ' || *read == '\t') {
                break;
            }
            if (*read == '\\' && read[1]) ++read;
            *write++ = *read++;
        }
        *write++ = '\0';
        while (*read == ' ' || *read == '\t') ++read;
    }
    return count;
}

static void print_entry(const fs_entry_t *entry) {
    if (entry->type == FS_TYPE_DIR) {
        console_write_color(entry->name, COLOR_ACCENT);
        console_write("/  ");
    } else {
        console_write(entry->name);
        console_write("  ");
        console_write_u64(entry->size);
        console_write(" B\n");
    }
    if (entry->type == FS_TYPE_DIR) console_putc('\n');
}

static void command_ls(const char *path) {
    int directory = path ? fs_resolve(current_directory, path) : current_directory;
    if (directory < 0 || fs_node_type(directory) != FS_TYPE_DIR) {
        console_write_color("ls: directory not found\n", COLOR_ERROR); return;
    }
    fs_entry_t entries[FS_MAX_NODES];
    int count = fs_list(directory, entries, FS_MAX_NODES);
    if (count < 0) { console_write_color("ls: cannot read directory\n", COLOR_ERROR); return; }
    if (!count) { console_write_color("(empty)\n", COLOR_MUTED); return; }
    for (int i = 0; i < count && i < FS_MAX_NODES; ++i) print_entry(&entries[i]);
}

static void command_cat(const char *path) {
    char data[FS_DATA_MAX + 1];
    int n = fs_read_file(current_directory, path, data, sizeof(data));
    if (n < 0) { console_write_color("cat: file not found or not a file\n", COLOR_ERROR); return; }
    console_write(data);
    if (n == 0 || data[n - 1] != '\n') console_putc('\n');
}

static void command_mem(void) {
    uint64_t total_mb = pmm_total_bytes() / (1024 * 1024);
    uint64_t free_mb = pmm_free_bytes() / (1024 * 1024);
    console_write("Physical memory tracked: "); console_write_u64(total_mb); console_write(" MiB\n");
    console_write("Available pages: "); console_write_u64(pmm_free_bytes() / 4096); console_putc('\n');
    console_write("Free memory: "); console_write_u64(free_mb); console_write(" MiB\n");
}

static void command_tasks(void) {
    task_info_t list[TASK_MAX];
    int count = task_snapshot(list, TASK_MAX);
    console_write("ID   NAME             STATE       PROGRESS\n");
    for (int i = 0; i < count && i < TASK_MAX; ++i) {
        console_write_u64(list[i].id); console_write("    ");
        console_write(list[i].name); console_write("    ");
        if (list[i].state == TASK_READY) console_write("ready");
        else if (list[i].state == TASK_RUNNING) console_write("running");
        else if (list[i].state == TASK_DONE) console_write("done");
        else console_write("killed");
        console_write("    "); console_write_u64(list[i].progress);
        console_write("/"); console_write_u64(list[i].limit); console_putc('\n');
    }
    if (!count) console_write_color("No tasks recorded. Try: run counter 500\n", COLOR_MUTED);
}

static void command_edit(const char *path) {
    if (!path) { console_write_color("usage: edit <file>\n", COLOR_ERROR); return; }
    if (fs_resolve(current_directory, path) < 0 && fs_touch(current_directory, path) < 0) {
        console_write_color("edit: cannot create file\n", COLOR_ERROR); return;
    }
    char data[FS_DATA_MAX];
    int existing = fs_read_file(current_directory, path, data, sizeof(data));
    if (existing < 0) { console_write_color("edit: not a regular file\n", COLOR_ERROR); return; }
    size_t used = (size_t)existing;
    console_write("Line editor. Type :wq on a line to save, or :q to cancel.\n");
    if (used) {
        console_write(data);
        if (data[used - 1] != '\n' && used < sizeof(data) - 1) {
            data[used++] = '\n';
            data[used] = '\0';
            console_putc('\n');
        } else if (data[used - 1] != '\n') console_putc('\n');
    }
    while (used < sizeof(data) - 1) {
        console_write_color("| ", COLOR_ACCENT);
        read_line(line_buffer, sizeof(line_buffer), 0);
        if (kstrcmp(line_buffer, ":clear") == 0) {
            used = 0;
            data[0] = '\0';
            console_write_color("buffer cleared\n", COLOR_MUTED);
            continue;
        }
        if (kstrcmp(line_buffer, ":wq") == 0) {
            if (fs_write_file(current_directory, path, data, used)) {
                console_write_color("saved\n", COLOR_MUTED);
                report_sync_warning();
            } else console_write_color("save failed: file too large\n", COLOR_ERROR);
            return;
        }
        if (kstrcmp(line_buffer, ":q") == 0) { console_write_color("changes discarded\n", COLOR_MUTED); return; }
        size_t n = kstrlen(line_buffer);
        if (used + n + 1 >= sizeof(data)) break;
        kmemcpy(data + used, line_buffer, n); used += n;
        data[used++] = '\n'; data[used] = '\0';
    }
    console_write_color("editor buffer full; use :wq earlier next time\n", COLOR_ERROR);
}

static void command_write(char **argv, int argc) {
    if (argc < 3) { console_write_color("usage: write <file> <text>\n", COLOR_ERROR); return; }
    char text[FS_DATA_MAX];
    size_t used = 0;
    int too_large = 0;
    for (int i = 2; i < argc; ++i) {
        size_t n = kstrlen(argv[i]);
        size_t separator = i + 1 < argc ? 1u : 0u;
        if (n + separator > sizeof(text) - 1 - used) { too_large = 1; break; }
        kmemcpy(text + used, argv[i], n);
        used += n;
        if (separator) text[used++] = ' ';
    }
    if (too_large) {
        console_write_color("write: text exceeds the file size limit\n", COLOR_ERROR);
        return;
    }
    if (fs_write_file(current_directory, argv[1], text, used)) {
        console_write_color("written\n", COLOR_MUTED);
        report_sync_warning();
    } else console_write_color("write failed\n", COLOR_ERROR);
}

static void command_help(void) {
    console_write("Files and directories\n");
    console_write("  ls [path]       list directory contents\n");
    console_write("  cd <path>       change directory\n");
    console_write("  pwd             show current directory\n");
    console_write("  mkdir <name>    create directory\n");
    console_write("  touch <file>    create file\n");
    console_write("  cat <file>      display file\n");
    console_write("  write <file> <text>  replace file contents\n");
    console_write("  edit <file>     open line editor\n");
    console_write("  rm <path>       remove file or empty directory\n");
    console_write("  stat <path>     show file or directory information\n\n");
    console_write("System\n");
    console_write("  mem             memory statistics\n");
    console_write("  heaptest        test kernel heap allocation\n");
    console_write("  tasks           list cooperative tasks\n");
    console_write("  run counter N   start a counter task\n");
    console_write("  kill <id>       stop a task\n");
    console_write("  uptime          show uptime\n");
    console_write("  history         show recent commands\n");
    console_write("  storage         show filesystem storage mode\n");
    console_write("  sync            write filesystem snapshot to disk\n");
    console_write("  about           system information\n");
    console_write("  clear           clear the screen\n");
    console_write("  shutdown        power off QEMU\n");
}

static void execute(char *line) {
    char *argv[12];
    int argc = split_args(line, argv, 12);
    if (!argc) return;
    if (kstrcmp(argv[0], "help") == 0) command_help();
    else if (kstrcmp(argv[0], "clear") == 0) console_clear();
    else if (kstrcmp(argv[0], "about") == 0 || kstrcmp(argv[0], "uname") == 0) {
        console_write("BEE OS 0.3\nA small x86-64 educational operating system.\n");
        console_write("Kernel: custom C kernel   Boot: Limine   Machine: QEMU\n");
        console_write("Scheduler: cooperative kernel threads\n");
        console_write("Storage: ");
        console_write(fs_is_persistent() ? "IDE-backed snapshots\n" : "RAM only\n");
    } else if (kstrcmp(argv[0], "pwd") == 0) {
        char path[160]; if (fs_pwd(current_directory, path, sizeof(path))) { console_write(path); console_putc('\n'); }
    } else if (kstrcmp(argv[0], "ls") == 0) command_ls(argc > 1 ? argv[1] : 0);
    else if (kstrcmp(argv[0], "cd") == 0) {
        int id = fs_resolve(current_directory, argc > 1 ? argv[1] : "/");
        if (id < 0 || fs_node_type(id) != FS_TYPE_DIR) console_write_color("cd: directory not found\n", COLOR_ERROR);
        else current_directory = id;
    } else if (kstrcmp(argv[0], "mkdir") == 0) {
        if (argc < 2 || fs_mkdir(current_directory, argv[1]) < 0) console_write_color("mkdir: cannot create directory\n", COLOR_ERROR);
        else report_sync_warning();
    } else if (kstrcmp(argv[0], "touch") == 0) {
        if (argc < 2 || fs_touch(current_directory, argv[1]) < 0) console_write_color("touch: cannot create file\n", COLOR_ERROR);
        else report_sync_warning();
    } else if (kstrcmp(argv[0], "cat") == 0) {
        if (argc < 2) console_write_color("usage: cat <file>\n", COLOR_ERROR); else command_cat(argv[1]);
    } else if (kstrcmp(argv[0], "write") == 0) command_write(argv, argc);
    else if (kstrcmp(argv[0], "edit") == 0) command_edit(argc > 1 ? argv[1] : 0);
    else if (kstrcmp(argv[0], "rm") == 0) {
        int target = argc > 1 ? fs_resolve(current_directory, argv[1]) : -1;
        if (target >= 0 && fs_node_type(target) == FS_TYPE_DIR &&
            fs_is_ancestor(target, current_directory)) {
            console_write_color("rm: cannot remove the current directory or one of its parents\n", COLOR_ERROR);
        } else if (target < 0 || !fs_remove(current_directory, argv[1])) {
            console_write_color("rm: cannot remove path (directory may not be empty)\n", COLOR_ERROR);
        } else report_sync_warning();
    } else if (kstrcmp(argv[0], "stat") == 0) {
        if (argc < 2) console_write_color("usage: stat <path>\n", COLOR_ERROR);
        else {
            int id = fs_resolve(current_directory, argv[1]);
            if (id < 0) console_write_color("stat: path not found\n", COLOR_ERROR);
            else {
                console_write(fs_node_type(id) == FS_TYPE_DIR ? "directory  " : "file  ");
                const char *entry_name = fs_node_name(id);
                console_write(entry_name[0] ? entry_name : "/");
                console_write("  size: ");
                console_write_u64(fs_node_size(id));
                console_write(" bytes\n");
            }
        }
    } else if (kstrcmp(argv[0], "storage") == 0) {
        if (fs_is_persistent()) console_write_color("IDE disk storage is active; snapshots are saved automatically.\n", COLOR_ACCENT);
        else console_write_color("RAM-only filesystem; files are lost at shutdown.\n", COLOR_MUTED);
        if (!fs_last_sync_ok()) console_write_color("The most recent disk sync failed.\n", COLOR_ERROR);
    } else if (kstrcmp(argv[0], "sync") == 0) {
        if (!fs_is_persistent()) console_write_color("No persistent disk is mounted.\n", COLOR_ERROR);
        else if (fs_sync()) console_write_color("Filesystem snapshot saved.\n", COLOR_ACCENT);
        else console_write_color("Filesystem sync failed; previous snapshot was retained.\n", COLOR_ERROR);
    } else if (kstrcmp(argv[0], "history") == 0) command_history_show();
    else if (kstrcmp(argv[0], "mem") == 0) command_mem();
    else if (kstrcmp(argv[0], "heaptest") == 0) {
        char *sample = (char *)kmalloc(128);
        if (!sample) console_write_color("heap allocation failed\n", COLOR_ERROR);
        else {
            const char *message = "heap allocation and release work";
            kmemcpy(sample, message, kstrlen(message) + 1);
            console_write(sample); console_putc('\n');
            kfree(sample);
            console_write_color("heap block released\n", COLOR_MUTED);
        }
    }
    else if (kstrcmp(argv[0], "tasks") == 0 || kstrcmp(argv[0], "ps") == 0) command_tasks();
    else if (kstrcmp(argv[0], "run") == 0) {
        int steps = 100;
        if (argc > 2 && !kstrtoi(argv[2], &steps)) steps = 100;
        if (argc < 2 || kstrcmp(argv[1], "counter") != 0 || steps < 1) console_write_color("usage: run counter <steps>\n", COLOR_ERROR);
        else { int id = task_spawn_counter("counter", (uint64_t)steps); if (id < 0) console_write_color("task table full\n", COLOR_ERROR); else { console_write("started task "); console_write_u64((uint64_t)id); console_putc('\n'); } }
    } else if (kstrcmp(argv[0], "kill") == 0) {
        int id = 0; if (argc < 2 || !kstrtoi(argv[1], &id) || !task_kill((uint32_t)id)) console_write_color("kill: task not found or already finished\n", COLOR_ERROR);
    } else if (kstrcmp(argv[0], "uptime") == 0) {
        console_write("Uptime: "); console_write_u64(timer_ticks() / 100); console_write(" seconds\n");
    } else if (kstrcmp(argv[0], "echo") == 0) {
        for (int i = 1; i < argc; ++i) { if (i > 1) console_putc(' '); console_write(argv[i]); } console_putc('\n');
    } else if (kstrcmp(argv[0], "shutdown") == 0) {
        console_write("Powering off.\n");
        __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
        for (;;) __asm__ volatile ("hlt");
    } else console_write_color("command not found. Type help.\n", COLOR_ERROR);
}

void shell_run(void) {
    current_directory = 0;
    for (;;) {
        print_prompt();
        read_line(line_buffer, sizeof(line_buffer), 1);
        history_add(line_buffer);
        execute(line_buffer);
    }
}
