#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
// ACPI registers and offsets
#define ACPI_PM1_CNT_BLK    0x404   // PM1 Control Block (adjust for your system)
#define ACPI_PM1_STS_BLK    0x400   // PM1 Status Block
#define ACPI_SLP_TYP_SHIFT  10      // Sleep Type field shift
#define ACPI_SLP_EN         (1 << 13) // Sleep Enable bit

// Sleep states
#define ACPI_S0             0       // Working state
#define ACPI_S1             1       // Sleep with CPU and RAM on
#define ACPI_S3             3       // Suspend to RAM
#define ACPI_S4             4       // Suspend to disk
#define ACPI_S5             5       // Soft power off

// Port I/O functions (you'll need to implement these for your platform)
static inline void outw(uint16_t port, uint16_t value) {
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

// ACPI DSDT parsing structures (simplified)
typedef struct {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed)) acpi_sdt_header_t;

typedef struct {
    acpi_sdt_header_t header;
    uint32_t firmware_ctrl;
    uint32_t dsdt;
    uint8_t reserved;
    uint8_t preferred_pm_profile;
    uint16_t sci_int;
    uint32_t smi_cmd;
    uint8_t acpi_enable;
    uint8_t acpi_disable;
    uint8_t s4bios_req;
    uint8_t pstate_cnt;
    uint32_t pm1a_evt_blk;
    uint32_t pm1b_evt_blk;
    uint32_t pm1a_cnt_blk;
    uint32_t pm1b_cnt_blk;
    uint32_t pm2_cnt_blk;
    uint32_t pm_tmr_blk;
    uint32_t gpe0_blk;
    uint32_t gpe1_blk;
    uint8_t pm1_evt_len;
    uint8_t pm1_cnt_len;
    uint8_t pm2_cnt_len;
    uint8_t pm_tmr_len;
    uint8_t gpe0_blk_len;
    uint8_t gpe1_blk_len;
    uint8_t gpe1_base;
    uint8_t cst_cnt;
    uint16_t p_lvl2_lat;
    uint16_t p_lvl3_lat;
    uint16_t flush_size;
    uint16_t flush_stride;
    uint8_t duty_offset;
    uint8_t duty_width;
    uint8_t day_alrm;
    uint8_t mon_alrm;
    uint8_t century;
    uint16_t iapc_boot_arch;
    uint8_t reserved2;
    uint32_t flags;
} __attribute__((packed)) acpi_fadt_t;

// Global ACPI variables
static acpi_fadt_t *fadt = NULL;
static uint16_t pm1a_cnt_blk = 0;
static uint16_t pm1b_cnt_blk = 0;
static uint16_t slp_typa = 0;
static uint16_t slp_typb = 0;

// Initialize ACPI (you'll need to find FADT from RSDP first)
bool acpi_init(acpi_fadt_t *fadt_table) {
    if (!fadt_table) {
        return false;
    }
    
    fadt = fadt_table;
    pm1a_cnt_blk = fadt->pm1a_cnt_blk;
    pm1b_cnt_blk = fadt->pm1b_cnt_blk;
    
    // You would typically parse the DSDT here to find _S5 package
    // For this example, we'll use common values
    slp_typa = 5;  // Common value for S5 state
    slp_typb = 5;
    
    return true;
}

// Parse _S5 package from DSDT (simplified version)
bool parse_s5_package(uint8_t *dsdt_data, uint32_t dsdt_length) {
    // This is a very simplified parser - you'll need a more robust implementation
    // Look for "_S5_" signature in DSDT
    for (uint32_t i = 0; i < dsdt_length - 4; i++) {
        if (dsdt_data[i] == '_' && dsdt_data[i+1] == 'S' && 
            dsdt_data[i+2] == '5' && dsdt_data[i+3] == '_') {
            
            // Parse the package following _S5_ (simplified)
            // In real implementation, you need to parse AML bytecode
            uint8_t *ptr = &dsdt_data[i + 4];
            
            // Skip to package data (this is very simplified)
            while (*ptr != 0x12 && ptr < dsdt_data + dsdt_length) ptr++; // Package op
            if (ptr >= dsdt_data + dsdt_length) return false;
            
            ptr += 3; // Skip package header
            slp_typa = *ptr++;
            slp_typb = *ptr++;
            
            return true;
        }
    }
    return false;
}

// Enable ACPI mode
void acpi_enable(void) {
    if (fadt && fadt->smi_cmd && fadt->acpi_enable) {
        outb(fadt->smi_cmd, fadt->acpi_enable);
        
        // Wait for ACPI to be enabled
        while (!(inw(fadt->pm1a_cnt_blk) & 1)) {
            // Wait loop
        }
    }
}

// Perform ACPI shutdown
void acpi_shutdown(void) {
    if (!fadt) {
        // Fallback to legacy shutdown methods
        outw(0x604, 0x2000);  // QEMU/Bochs
        outw(0xB004, 0x2000); // VirtualBox
        outb(0xf4, 0x00);     // Some older systems
        return;
    }
    
    // Disable interrupts
    __asm__ volatile ("cli");
    
    // Enable ACPI if not already enabled
    acpi_enable();
    
    // Send shutdown command to PM1a
    if (pm1a_cnt_blk) {
        uint16_t pm1a_cnt = inw(pm1a_cnt_blk);
        pm1a_cnt &= ~(7 << ACPI_SLP_TYP_SHIFT);  // Clear sleep type
        pm1a_cnt |= (slp_typa << ACPI_SLP_TYP_SHIFT);
        pm1a_cnt |= ACPI_SLP_EN;  // Set sleep enable
        outw(pm1a_cnt_blk, pm1a_cnt);
    }
    
    // Send shutdown command to PM1b if it exists
    if (pm1b_cnt_blk) {
        uint16_t pm1b_cnt = inw(pm1b_cnt_blk);
        pm1b_cnt &= ~(7 << ACPI_SLP_TYP_SHIFT);  // Clear sleep type
        pm1b_cnt |= (slp_typb << ACPI_SLP_TYP_SHIFT);
        pm1b_cnt |= ACPI_SLP_EN;  // Set sleep enable
        outw(pm1b_cnt_blk, pm1b_cnt);
    }
    
    // If we reach here, ACPI shutdown failed
    // Try legacy methods as fallback
    outw(0x604, 0x2000);  // QEMU/Bochs shutdown
    outw(0xB004, 0x2000); // VirtualBox shutdown
    
    // Halt the CPU
    __asm__ volatile ("hlt");
    
    // If even halt fails, infinite loop
    while (1) {
        __asm__ volatile ("hlt");
    }
}

// Alternative simple shutdown for testing
void simple_shutdown(void) {
    // Disable interrupts
    __asm__ volatile ("cli");
    
    // Try various shutdown methods
    outw(0x604, 0x2000);   // QEMU
    outw(0xB004, 0x2000);  // VirtualBox  
    outw(0x4004, 0x3400);  // Some Bochs versions
    
    // APM shutdown attempt
    __asm__ volatile (
        "mov $0x5301, %%ax\n"    // APM installation check
        "xor %%bx, %%bx\n"
        "int $0x15\n"
        "mov $0x530E, %%ax\n"    // APM version
        "xor %%bx, %%bx\n"
        "mov $0x0102, %%cx\n"
        "int $0x15\n"
        "mov $0x5307, %%ax\n"    // APM set power state
        "mov $0x0001, %%bx\n"    // All devices
        "mov $0x0003, %%cx\n"    // Power off
        "int $0x15\n"
        ::: "ax", "bx", "cx"
    );
    
    // Final halt
    while (1) {
        __asm__ volatile ("hlt");
    }
}

// Example usage function
void os_shutdown(void) {
    // Perform any cleanup here
    // - Save important data
    // - Notify processes
    // - Sync filesystems
    // - etc.
    
    // Attempt ACPI shutdown
    acpi_shutdown();
}