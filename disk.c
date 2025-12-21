#include "disk.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "graphics.h"

extern void puts(const char*);
extern int cursor_y;

#define SECTOR_SIZE 512
#define MAX_FILES 64
#define FILENAME_SIZE 32
#define FAT32_SIGNATURE 0xAA55

// Add inline functions at the top
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile ("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

// MBR Partition Entry
typedef struct {
    uint8_t boot_indicator;
    uint8_t chs_start[3];
    uint8_t partition_type;
    uint8_t chs_end[3];
    uint32_t start_lba;
    uint32_t size_lba;
} __attribute__((packed)) mbr_partition_entry_t;

// FAT32 Boot Sector
typedef struct {
    uint8_t jump[3];
    uint8_t oem[8];
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t num_fats;
    uint16_t root_entries;  // 0 for FAT32
    uint16_t total_sectors_small;
    uint8_t media_descriptor;
    uint16_t sectors_per_fat_small;  // 0 for FAT32
    uint16_t sectors_per_track;
    uint16_t num_heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors;
    uint32_t sectors_per_fat;  // FAT32
    uint16_t flags;
    uint16_t version;
    uint32_t root_cluster;  // FAT32
    uint16_t fsinfo_sector;
    uint16_t backup_boot_sector;
    uint8_t reserved[12];
    uint8_t drive_number;
    uint8_t reserved2;
    uint8_t boot_signature;
    uint32_t volume_id;
    uint8_t volume_label[11];
    uint8_t fs_type[8];
    uint16_t signature;
} __attribute__((packed)) boot_sector_t;

// exFAT Boot Sector
typedef struct {
    uint8_t jump_boot[3];
    uint8_t file_system_name[8];
    uint8_t must_be_zero[53];
    uint64_t partition_offset;
    uint64_t volume_length;
    uint32_t fat_offset;
    uint32_t fat_length;
    uint32_t cluster_heap_offset;
    uint32_t cluster_count;
    uint32_t first_cluster_of_root_directory;
    uint32_t volume_serial_number;
    uint16_t file_system_revision;
    uint16_t volume_flags;
    uint8_t bytes_per_sector_shift;
    uint8_t sectors_per_cluster_shift;
    uint8_t number_of_fats;
    uint8_t drive_select;
    uint8_t percent_in_use;
    uint8_t reserved[7];
    uint8_t boot_code[390];
    uint16_t boot_signature;
} __attribute__((packed)) exfat_boot_sector_t;

// FAT32 Directory Entry
typedef struct {
    uint8_t name[11];
    uint8_t attributes;
    uint8_t nt_reserved;
    uint8_t creation_time_tenth;
    uint16_t creation_time;
    uint16_t creation_date;
    uint16_t access_date;
    uint16_t cluster_high;
    uint16_t write_time;
    uint16_t write_date;
    uint16_t cluster_low;
    uint32_t file_size;
} __attribute__((packed)) dir_entry_t;

// FAT32 file descriptor
typedef struct {
    char name[FILENAME_SIZE];
    uint32_t size;
    uint32_t start_cluster;
    uint8_t used;
} file_entry_t;

// Global FAT32 variables
static uint32_t fat32_start_lba = 0;
static boot_sector_t boot;
static exfat_boot_sector_t exfat_boot;
static int is_exfat = 0;
static file_entry_t file_table[MAX_FILES];
static uint32_t* fat_cache = NULL;  // Cached FAT table
static uint32_t fat_cache_size = 0;

void init_filesystem() {
    draw_string(10, 100, "Init filesystem...", VGA_WHITE);

    // Read MBR (sector 0)
    uint8_t sector0[SECTOR_SIZE];
    read_sector(0, sector0);
    
    draw_string(10, 115, "Reading MBR...", VGA_WHITE);

    // Parse MBR partition table and find FAT32 partition
    mbr_partition_entry_t* partitions = (mbr_partition_entry_t*)(sector0 + 446);
    
    // Debug: print partition types found
    int debug_y = 100;
    for (int i = 0; i < 4; i++) {
        uint8_t ptype = partitions[i].partition_type;
        if (ptype != 0) {
            char type_str[32];
            type_str[0] = 'P';
            type_str[1] = 'a';
            type_str[2] = 'r';
            type_str[3] = 't';
            type_str[4] = ' ';
            type_str[5] = '0' + i;
            type_str[6] = ':';
            type_str[7] = ' ';
            type_str[8] = '0';
            type_str[9] = 'x';
            type_str[10] = "0123456789ABCDEF"[(ptype >> 4) & 0xF];
            type_str[11] = "0123456789ABCDEF"[ptype & 0xF];
            type_str[12] = 0;
            draw_string(10, debug_y, type_str, VGA_WHITE);
            debug_y += 15;
        }
    }
    
    for (int i = 0; i < 4; i++) {
        if (partitions[i].partition_type == 0x0B || partitions[i].partition_type == 0x0C) {
            fat32_start_lba = partitions[i].start_lba;
            draw_string(10, 130, "FAT32 partition found!", VGA_GREEN);
            break;
        }
    }
    
    if (fat32_start_lba == 0) {
        draw_string(10, 130, "ERROR: No FAT32 partition found", VGA_RED);
        __asm__ volatile ("hlt");
    }

    // Read boot sector from partition start
    uint8_t boot_sector[SECTOR_SIZE];
    read_sector(fat32_start_lba, boot_sector);

    // Check signature
    uint16_t* sig = (uint16_t*)(boot_sector + 510);
    if (*sig != FAT32_SIGNATURE) {
        draw_string(10, 145, "ERROR: Invalid filesystem signature", VGA_RED);
        __asm__ volatile ( "hlt");
    }

    // Check if exFAT
    if (memcmp(boot_sector + 3, "EXFAT   ", 8) == 0) {
        is_exfat = 1;
        memcpy(&exfat_boot, boot_sector, sizeof(exfat_boot_sector_t));
        draw_string(10, 145, "exFAT detected!", VGA_GREEN);
    } else {
        is_exfat = 0;
        memcpy(&boot, boot_sector, sizeof(boot_sector_t));
        draw_string(10, 145, "FAT32 detected!", VGA_GREEN);
    }

    if (is_exfat) {
        // Validate exFAT
        if (exfat_boot.cluster_heap_offset == 0 || exfat_boot.fat_offset == 0) {
            draw_string(10, 160, "ERROR: Invalid exFAT parameters", VGA_RED);
            __asm__ volatile ( "hlt");
        }
    } else {
        // Validate FAT32
        if (boot.bytes_per_sector == 0) {
            draw_string(10, 160, "ERROR: Boot sector not read (empty)", VGA_RED);
            __asm__ volatile ( "hlt");
        }
        if (boot.sectors_per_fat == 0 || boot.reserved_sectors == 0 || boot.root_cluster < 2 || boot.sectors_per_cluster == 0) {
            draw_string(10, 160, "ERROR: Not a valid FAT32 partition", VGA_RED);
            __asm__ volatile ( "hlt");
        }
    }
    
    // For exFAT, full support not implemented yet
    if (is_exfat) {
        draw_string(10, 140, "exFAT detected, but operations not supported yet", VGA_YELLOW);
        __asm__ volatile ( "hlt");
    }

    // Load FAT table into memory
    if (fat_cache == NULL) {
        fat_cache_size = boot.sectors_per_fat * SECTOR_SIZE / 4;  // Number of 32-bit entries
        // In a real OS, we'd allocate this dynamically. For now, read on demand.
    }

    // Clear file table and scan root directory
    for (int i = 0; i < MAX_FILES; i++) {
        file_table[i].used = 0;
    }

    // Scan root directory
    uint32_t root_cluster = boot.root_cluster;
    uint32_t cluster_size = boot.sectors_per_cluster * SECTOR_SIZE;
    int file_count = 0;

    // Read root directory cluster
    uint32_t first_data_sector = boot.reserved_sectors + (boot.num_fats * boot.sectors_per_fat);
    uint32_t cluster_sector = first_data_sector + (root_cluster - 2) * boot.sectors_per_cluster;
    
    for (int sector_offset = 0; sector_offset < boot.sectors_per_cluster && file_count < MAX_FILES; sector_offset++) {
        uint8_t sector_buffer[SECTOR_SIZE];
        read_sector(fat32_start_lba + cluster_sector + sector_offset, sector_buffer);
        
        // Parse directory entries
        for (int i = 0; i < SECTOR_SIZE / 32 && file_count < MAX_FILES; i++) {
            dir_entry_t* entry = (dir_entry_t*)(sector_buffer + i * 32);
            
            // Stop at end of directory
            if (entry->name[0] == 0) {
                break;
            }
            
            // Skip deleted or LFN entries
            if (entry->name[0] == 0xE5 || (entry->attributes & 0x0F) == 0x0F) {
                continue;
            }
            
            // Skip directories for now
            if (entry->attributes & 0x10) {
                continue;
            }
            
            // Convert 8.3 name to regular filename
            char filename[FILENAME_SIZE];
            int name_len = 0;
            
            // Copy name part (8 chars)
            for (int j = 0; j < 8 && entry->name[j] != ' '; j++) {
                filename[name_len++] = entry->name[j];
            }
            
            // Add extension if present
            if (entry->name[8] != ' ') {
                filename[name_len++] = '.';
                for (int j = 8; j < 11 && entry->name[j] != ' '; j++) {
                    filename[name_len++] = entry->name[j];
                }
            }
            filename[name_len] = '\0';
            
            // Store file entry
            strncpy(file_table[file_count].name, filename, FILENAME_SIZE - 1);
            file_table[file_count].name[FILENAME_SIZE - 1] = '\0';
            file_table[file_count].size = entry->file_size;
            file_table[file_count].start_cluster = ((uint32_t)entry->cluster_high << 16) | entry->cluster_low;
            file_table[file_count].used = 1;
            
            file_count++;
        }
    }
}

// Helper function to get next cluster from FAT
static uint32_t get_next_cluster(uint32_t cluster) {
    uint32_t fat_offset = cluster * 4;  // 4 bytes per FAT32 entry
    uint32_t fat_sector = boot.reserved_sectors + (fat_offset / SECTOR_SIZE);
    uint32_t sector_offset = fat_offset % SECTOR_SIZE;
    
    uint8_t sector_buffer[SECTOR_SIZE];
    read_sector(fat32_start_lba + fat_sector, sector_buffer);
    
    uint32_t next_cluster = *(uint32_t*)(sector_buffer + sector_offset) & 0x0FFFFFFF;
    return next_cluster;
}

// Helper function to convert cluster to sector
static uint32_t cluster_to_sector(uint32_t cluster) {
    uint32_t first_data_sector = boot.reserved_sectors + (boot.num_fats * boot.sectors_per_fat);
    return first_data_sector + (cluster - 2) * boot.sectors_per_cluster;
}

// Helper function to set FAT entry
static void set_fat_entry(uint32_t cluster, uint32_t value) {
    uint32_t fat_offset = cluster * 4;  // 4 bytes per FAT32 entry
    uint32_t fat_sector = boot.reserved_sectors + (fat_offset / SECTOR_SIZE);
    uint32_t sector_offset = fat_offset % SECTOR_SIZE;
    
    uint8_t sector_buffer[SECTOR_SIZE];
    read_sector(fat32_start_lba + fat_sector, sector_buffer);
    
    // Set the value (preserve upper 4 bits for reserved)
    *(uint32_t*)(sector_buffer + sector_offset) = (value & 0x0FFFFFFF) | (*(uint32_t*)(sector_buffer + sector_offset) & 0xF0000000);
    
    // Write back both FAT copies
    write_sector(fat32_start_lba + fat_sector, sector_buffer);
    write_sector(fat32_start_lba + fat_sector + boot.sectors_per_fat, sector_buffer);  // FAT copy
}

// Helper function to find free clusters
static uint32_t find_free_cluster() {
    uint32_t fat_offset = 0;
    uint32_t cluster = 2;  // Clusters start at 2
    uint32_t max_clusters = boot.sectors_per_fat * SECTOR_SIZE / 4;
    
    while (cluster < max_clusters) {
        uint32_t next = get_next_cluster(cluster);
        if (next == 0) {
            return cluster;
        }
        cluster++;
    }
    return 0;  // No free cluster found
}

// Helper function to allocate cluster chain for file
static uint32_t allocate_clusters(uint32_t num_clusters, uint32_t* first_cluster) {
    uint32_t current_cluster = 0;
    uint32_t prev_cluster = 0;
    uint32_t allocated = 0;
    
    for (uint32_t i = 0; i < num_clusters; i++) {
        current_cluster = find_free_cluster();
        if (current_cluster == 0) {
            return 0;  // Failed to allocate
        }
        
        if (i == 0) {
            *first_cluster = current_cluster;
        } else {
            // Link previous cluster to this one
            set_fat_entry(prev_cluster, current_cluster);
        }
        
        prev_cluster = current_cluster;
        allocated++;
    }
    
    // Mark last cluster as end of chain
    if (current_cluster != 0) {
        set_fat_entry(current_cluster, 0x0FFFFFF8);
    }
    
    return allocated;
}

// Helper function to write to root directory
static int write_dir_entry(const char* filename, uint32_t start_cluster, uint32_t file_size) {
    uint32_t root_cluster = boot.root_cluster;
    uint32_t first_data_sector = boot.reserved_sectors + (boot.num_fats * boot.sectors_per_fat);
    uint32_t cluster_sector = first_data_sector + (root_cluster - 2) * boot.sectors_per_cluster;
    
    // Convert filename to 8.3 format
    char name_83[11];
    for (int i = 0; i < 11; i++) name_83[i] = ' ';
    
    int dot_pos = -1;
    int name_len = 0;
    while (filename[name_len] && name_len < 32) {
        if (filename[name_len] == '.') {
            dot_pos = name_len;
        }
        name_len++;
    }
    
    if (dot_pos == -1) dot_pos = name_len;
    
    // Copy name part
    int j = 0;
    for (int i = 0; i < dot_pos && i < 8; i++) {
        name_83[j++] = filename[i];
    }
    
    // Copy extension
    if (dot_pos < name_len) {
        j = 8;
        for (int i = dot_pos + 1; i < name_len && j < 11; i++) {
            name_83[j++] = filename[i];
        }
    }
    
    // Convert to uppercase
    for (int i = 0; i < 11; i++) {
        if (name_83[i] >= 'a' && name_83[i] <= 'z') {
            name_83[i] -= 32;
        }
    }
    
    // Find an empty directory entry slot
    for (int sector_offset = 0; sector_offset < boot.sectors_per_cluster; sector_offset++) {
        uint8_t sector_buffer[SECTOR_SIZE];
        read_sector(fat32_start_lba + cluster_sector + sector_offset, sector_buffer);
        
        for (int i = 0; i < SECTOR_SIZE / 32; i++) {
            dir_entry_t* entry = (dir_entry_t*)(sector_buffer + i * 32);
            
            // Found empty slot (name[0] == 0 or 0xE5)
            if (entry->name[0] == 0 || entry->name[0] == 0xE5) {
                // Clear entry
                for (int k = 0; k < 32; k++) {
                    sector_buffer[i * 32 + k] = 0;
                }
                
                entry = (dir_entry_t*)(sector_buffer + i * 32);
                
                // Fill in directory entry
                for (int k = 0; k < 11; k++) {
                    entry->name[k] = name_83[k];
                }
                entry->attributes = 0x20;  // Archive attribute
                entry->nt_reserved = 0;
                entry->creation_time_tenth = 0;
                entry->creation_time = 0;
                entry->creation_date = 0;
                entry->access_date = 0;
                entry->cluster_high = (start_cluster >> 16) & 0xFFFF;
                entry->write_time = 0;
                entry->write_date = 0;
                entry->cluster_low = start_cluster & 0xFFFF;
                entry->file_size = file_size;
                
                // Write sector back
                write_sector(fat32_start_lba + cluster_sector + sector_offset, sector_buffer);
                puts("INFO: Directory entry written successfully");
                
                return 1;
            }
        }
    }
    
    return 0;  // No space in directory
}


// Fixed read_file function
int read_file(const char* name, char* out, int max_size) {
    if (is_exfat) {
        return -1;  // Not supported
    }

    for (int i = 0; i < MAX_FILES; i++) {
        if (file_table[i].used && strcmp(name, file_table[i].name) == 0) {
            uint32_t cluster = file_table[i].start_cluster;
            uint32_t bytes_remaining = file_table[i].size;
            int bytes_read = 0;
            
            // Follow cluster chain
            while (cluster < 0x0FFFFFF8 && bytes_read < max_size && bytes_remaining > 0) {
                // Read all sectors in this cluster
                for (int sector_offset = 0; sector_offset < boot.sectors_per_cluster && bytes_read < max_size; sector_offset++) {
                    uint8_t sector_buffer[SECTOR_SIZE];
                    uint32_t sector = cluster_to_sector(cluster) + sector_offset;
                    
                    // FIX: sector already includes partition offset from cluster_to_sector
                    // Only add fat32_start_lba once
                    read_sector(fat32_start_lba + sector, sector_buffer);
                    
                    // Copy data from sector
                    int copy_size = (bytes_remaining > SECTOR_SIZE) ? SECTOR_SIZE : bytes_remaining;
                    if (copy_size > max_size - bytes_read) copy_size = max_size - bytes_read;
                    
                    for (int k = 0; k < copy_size; k++) {
                        out[bytes_read + k] = sector_buffer[k];
                    }
                    
                    bytes_read += copy_size;
                    bytes_remaining -= copy_size;
                }
                
                // Get next cluster in chain
                cluster = get_next_cluster(cluster);
            }
            
            return bytes_read;
        }
    }
    return -1;
}

static int diag_y = 100;  // Y position for diagnostic messages
static void zero_fill_clusters(uint32_t first_cluster, uint32_t num_clusters) {
    uint32_t cluster = first_cluster;
    uint32_t count = 0;
    
    while (cluster < 0x0FFFFFF8 && count < num_clusters) {
        for (int sector_offset = 0; sector_offset < boot.sectors_per_cluster; sector_offset++) {
            uint8_t zero_sector[SECTOR_SIZE] = {0};
            uint32_t sector = cluster_to_sector(cluster) + sector_offset;
            write_sector(fat32_start_lba + sector, zero_sector);
        }
        cluster = get_next_cluster(cluster);
        count++;
    }
}

int write_file(const char* name, const char* data, int size) {
    if (size <= 0 || name == NULL) {
        draw_string(10, diag_y, "ERROR: Invalid parameters for write_file", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }

    if (is_exfat) {
        draw_string(10, diag_y, "ERROR: Write not supported for exFAT", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }

    // Validate boot sector parameters
    if (boot.sectors_per_cluster == 0) {
        draw_string(10, diag_y, "ERROR: Invalid boot sector", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }
    
    // Calculate number of clusters needed
    uint32_t cluster_size = boot.sectors_per_cluster * SECTOR_SIZE;
    uint32_t num_clusters = (size + cluster_size - 1) / cluster_size;
    
    // Sanity check: limit to prevent allocation spam
    if (num_clusters > 10000) {
        draw_string(10, diag_y, "ERROR: File too large", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }
    
    draw_string(10, diag_y, "INFO: Starting file write...", VGA_GREEN);
    diag_y += 16;
    
    // Allocate clusters for the file
    uint32_t first_cluster = 0;
    if (allocate_clusters(num_clusters, &first_cluster) == 0) {
        draw_string(10, diag_y, "ERROR: Failed to allocate clusters", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }
    
    if (first_cluster < 2) {
        draw_string(10, diag_y, "ERROR: Invalid first cluster", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }
    
    draw_string(10, diag_y, "INFO: Clusters allocated ok", VGA_GREEN);
    diag_y += 16;
    
    // Zero fill clusters before writing actual data (optional but good practice)
    zero_fill_clusters(first_cluster, num_clusters);

    // Write file data to allocated clusters
    uint32_t cluster = first_cluster;
    uint32_t bytes_written = 0;
    uint32_t bytes_remaining = size;
    uint32_t cluster_chain_count = 0;  // Prevent infinite loops
    
    while (cluster < 0x0FFFFFF8 && bytes_written < (uint32_t)size && cluster_chain_count < num_clusters + 1) {
        // Validate cluster number
        if (cluster < 2) {
            draw_string(10, diag_y, "ERROR: Invalid cluster in chain", VGA_RED);
            diag_y += 16;
            __asm__ volatile("hlt");
        }
        
        cluster_chain_count++;
        
        // Write all sectors in this cluster
        for (int sector_offset = 0; sector_offset < boot.sectors_per_cluster && bytes_written < (uint32_t)size; sector_offset++) {
            uint8_t sector_buffer[SECTOR_SIZE] = {0};  // Zero initialize
            
            // Calculate how many bytes to write in this sector
            int copy_size = (bytes_remaining > SECTOR_SIZE) ? SECTOR_SIZE : bytes_remaining;
            if (copy_size < 0) copy_size = 0;  // Sanity check
            
            // Copy data into sector buffer
            for (int k = 0; k < copy_size; k++) {
                sector_buffer[k] = data[bytes_written + k];
            }
            
            uint32_t sector = cluster_to_sector(cluster) + sector_offset;
            
            // FIX: sector is already relative to partition start from cluster_to_sector
            // Only add fat32_start_lba once
            write_sector(fat32_start_lba + sector, sector_buffer);
            
            bytes_written += copy_size;
            bytes_remaining -= copy_size;
        }
        
        // Get next cluster in chain
        cluster = get_next_cluster(cluster);
    }
    
    if (cluster_chain_count > num_clusters + 1) {
        draw_string(10, diag_y, "ERROR: Cluster chain exceeds length", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }
    
    draw_string(10, diag_y, "INFO: File data written to disk", VGA_GREEN);
    diag_y += 16;
    
    // Create directory entry for the file
    if (!write_dir_entry(name, first_cluster, size)) {
        draw_string(10, diag_y, "ERROR: Failed to write directory", VGA_RED);
        diag_y += 16;
        __asm__ volatile("hlt");
    }
    
    draw_string(10, diag_y, "INFO: File write completed successfully", VGA_GREEN);
    diag_y += 16;
    
    // FIX: Add the file to file_table so it can be read later
    for (int i = 0; i < MAX_FILES; i++) {
        if (!file_table[i].used) {
            strncpy(file_table[i].name, name, FILENAME_SIZE - 1);
            file_table[i].name[FILENAME_SIZE - 1] = '\0';
            file_table[i].size = size;
            file_table[i].start_cluster = first_cluster;
            file_table[i].used = 1;
            break;
        }
    }
    
    return bytes_written;
}
void list_files() {
    for (int i = 0; i < MAX_FILES; i++) {
        if (file_table[i].used) {
            draw_string(10, cursor_y, file_table[i].name, VGA_WHITE);
            cursor_y += 16;
        }
    }
}

int get_file_name(int index, char* name) {
    if (index >= 0 && index < MAX_FILES && file_table[index].used) {
        int i = 0;
        while (file_table[index].name[i] && i < FILENAME_SIZE - 1) {
            name[i] = file_table[index].name[i];
            i++;
        }
        name[i] = 0;
        return 1;
    }
    return 0;
}

void write_sector(uint32_t lba, uint8_t* buffer) {
    int32_t timeout = 0;  // Use signed int for proper timeout detection
    uint8_t status = 0;

    // Prevent writing to boot sector
    if (lba == 0) {
        draw_string(10, diag_y, "ERROR: Attempt to write boot sector", VGA_RED);
        diag_y += 16;
        __asm__ volatile ( "hlt");
    }

    // Wait for drive to be ready with timeout
    timeout = 100000;
    while ((inb(0x1F7) & 0x80) && timeout > 0) {
        timeout--;
    }
    
    if (timeout <= 0) {
        draw_string(10, diag_y, "ERROR: Drive busy timeout", VGA_RED);
        diag_y += 16;
        __asm__ volatile ( "hlt");
    }
    
    // Set up LBA addressing (Master drive, LBA mode)
    outb(0x1F6, 0xE0 | ((lba >> 24) & 0x0F));
    outb(0x1F2, 1);  // Sector count
    outb(0x1F3, lba & 0xFF);
    outb(0x1F4, (lba >> 8) & 0xFF);
    outb(0x1F5, (lba >> 16) & 0xFF);
    outb(0x1F7, 0x30);  // Write command
    
    // Wait for drive ready to accept data with timeout
    timeout = 100000;
    while (timeout > 0) {
        status = inb(0x1F7);
        if (status & 0x01) {  // Check for error bit
            draw_string(10, diag_y, "ERROR: Drive write error", VGA_RED);
            diag_y += 16;
            return;
        }
        if (status & 0x08) {  // DRQ bit set, data ready
            break;
        }
        timeout--;
    }
    
    if (timeout <= 0) {
        draw_string(10, diag_y, "ERROR: Drive write timeout", VGA_RED);
        diag_y += 16;
        __asm__ volatile ( "hlt");
    }
    
    // Write 512 bytes
    for (int i = 0; i < 256; i++) {
        outw(0x1F0, ((uint16_t*)buffer)[i]);
    }
    
    // Wait for write operation to complete
    timeout = 100000;
    while (timeout > 0) {
        status = inb(0x1F7);
        if (status & 0x01) {  // Error bit set
            draw_string(10, diag_y, "ERROR: Write completion error", VGA_RED);
            diag_y += 16;
            return;
        }
        if (!(status & 0x80)) {  // BSY bit clear = operation complete
            break;
        }
        timeout--;
    }
    
    if (timeout <= 0) {
        draw_string(10, diag_y, "ERROR: Write completion timeout", VGA_RED);
        diag_y += 16;
        return;
    }
}

void read_sector(uint32_t lba, uint8_t* buffer) {
    int32_t timeout = 0;  // Use signed int for proper timeout detection
    uint8_t status = 0;
    
    // Wait for drive to be ready with timeout
    timeout = 100000;
    while ((inb(0x1F7) & 0x80) && timeout > 0) {
        timeout--;
    }
    
    if (timeout <= 0) {
        draw_string(10, diag_y, "ERROR: Drive busy timeout (read)", VGA_RED);
        diag_y += 16;
        return;
    }
    
    // Set up LBA addressing (Master drive, LBA mode)
    outb(0x1F6, 0xE0 | ((lba >> 24) & 0x0F));
    outb(0x1F2, 1);  // Sector count
    outb(0x1F3, lba & 0xFF);
    outb(0x1F4, (lba >> 8) & 0xFF);
    outb(0x1F5, (lba >> 16) & 0xFF);
    outb(0x1F7, 0x20);  // Read command (0x20 = READ SECTORS)
    
    // Wait for data ready with timeout
    timeout = 100000;
    while (timeout > 0) {
        status = inb(0x1F7);
        if (status & 0x01) {  // Check for error bit
            draw_string(10, diag_y, "ERROR: Drive read error", VGA_RED);
            diag_y += 16;
            __asm__ volatile ( "hlt");
        }
        if (status & 0x08) {  // DRQ bit set, data ready
            break;
        }
        timeout--;
    }
    
    if (timeout <= 0) {
        draw_string(10, diag_y, "ERROR: Drive read timeout", VGA_RED);
        diag_y += 16;
        __asm__ volatile ( "hlt");
    }
    
    // Read 512 bytes (256 words)
    for (int i = 0; i < 256; i++) {
        ((uint16_t*)buffer)[i] = inw(0x1F0);
    }
}
