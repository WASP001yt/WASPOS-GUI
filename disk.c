#include <stddef.h>
#include <stdint.h>
#include "disk.h"
#include "ff.h"
#include "graphics.h"
#include "string.h"

#define MAX_FILES 64
#define FILE_NAME_SIZE (FF_LFN_BUF + 1)
#define FAT_ATTR_VOLUME 0x08

extern int cursor_y;

typedef struct {
    char name[FILE_NAME_SIZE];
    uint8_t used;
} file_entry_t;

static FATFS fat_volume;
static file_entry_t file_table[MAX_FILES];
static int filesystem_mounted;

static int ensure_mounted(void) {
    if (filesystem_mounted) {
        return 1;
    }

    if (f_mount(&fat_volume, "0:", 1) != FR_OK) {
        return 0;
    }
    filesystem_mounted = 1;
    return 1;
}

static int refresh_file_table(void) {
    DIR directory;
    FILINFO info;
    FRESULT result;
    int count = 0;

    memset(file_table, 0, sizeof(file_table));
    result = f_opendir(&directory, "0:/");
    if (result != FR_OK) {
        return 0;
    }

    while (count < MAX_FILES) {
        result = f_readdir(&directory, &info);
        if (result != FR_OK || info.fname[0] == '\0') {
            break;
        }
        if (info.fattrib & (AM_DIR | FAT_ATTR_VOLUME)) {
            continue;
        }

        strncpy(file_table[count].name, info.fname, FILE_NAME_SIZE - 1);
        file_table[count].name[FILE_NAME_SIZE - 1] = '\0';
        file_table[count].used = 1;
        count++;
    }

    if (f_closedir(&directory) != FR_OK || result != FR_OK) {
        memset(file_table, 0, sizeof(file_table));
        return 0;
    }
    return 1;
}

void init_filesystem(void) {
    memset(file_table, 0, sizeof(file_table));
    filesystem_mounted = 0;

    if (!ensure_mounted()) {
        draw_string(10, 100, "ERROR: FAT32 volume unavailable", VGA_RED);
        return;
    }
    if (!refresh_file_table()) {
        draw_string(10, 100, "ERROR: Cannot read root directory", VGA_RED);
        return;
    }
    draw_string(10, 100, "FAT32 volume ready", VGA_GREEN);
}

int read_file(const char* name, char* out, int max_size) {
    FIL file;
    FSIZE_t file_size;
    FRESULT result;
    FRESULT close_result;
    UINT bytes_to_read;
    UINT bytes_read = 0;

    if (!name || max_size < 0 || (max_size > 0 && !out) || !ensure_mounted()) {
        return -1;
    }

    result = f_open(&file, name, FA_READ);
    if (result != FR_OK) {
        return -1;
    }

    file_size = f_size(&file);
    bytes_to_read = (UINT)max_size;
    if (file_size < bytes_to_read) {
        bytes_to_read = (UINT)file_size;
    }
    result = bytes_to_read ? f_read(&file, out, bytes_to_read, &bytes_read) : FR_OK;
    close_result = f_close(&file);
    if (result != FR_OK || close_result != FR_OK) {
        return -1;
    }
    return (int)bytes_read;
}

int write_file(const char* name, const char* data, int size) {
    FIL file;
    FRESULT result;
    FRESULT sync_result;
    FRESULT close_result;
    UINT bytes_written = 0;
    const char* source = data ? data : "";

    if (!name || size < 0 || (size > 0 && !data) || !ensure_mounted()) {
        return -1;
    }

    result = f_open(&file, name, FA_WRITE | FA_CREATE_ALWAYS);
    if (result != FR_OK) {
        return -1;
    }

    result = f_write(&file, source, (UINT)size, &bytes_written);
    sync_result = result == FR_OK && bytes_written == (UINT)size ? f_sync(&file) : result;
    close_result = f_close(&file);
    if (result != FR_OK || sync_result != FR_OK || close_result != FR_OK ||
        bytes_written != (UINT)size) {
        return -1;
    }

    refresh_file_table();
    return (int)bytes_written;
}

void list_files(void) {
    if (!ensure_mounted() || !refresh_file_table()) {
        draw_string(10, cursor_y, "Unable to list FAT32 files", VGA_RED);
        cursor_y += 16;
        return;
    }

    for (int i = 0; i < MAX_FILES; i++) {
        if (file_table[i].used) {
            draw_string(10, cursor_y, file_table[i].name, VGA_WHITE);
            cursor_y += 16;
        }
    }
}

int get_file_name(int index, char* name, size_t name_capacity) {
    size_t i = 0;

    if (index < 0 || index >= MAX_FILES || !name || name_capacity == 0 ||
        !file_table[index].used) {
        return 0;
    }

    while (i + 1 < name_capacity && file_table[index].name[i]) {
        name[i] = file_table[index].name[i];
        i++;
    }
    name[i] = '\0';
    return file_table[index].name[i] == '\0';
}
