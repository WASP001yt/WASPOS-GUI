#include "graphics.h"
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

// Multiboot VBE structures
typedef struct {
    uint16_t mode;
    uint16_t interface_seg;
    uint16_t interface_off;
    uint16_t interface_len;
} vbe_control_t;

typedef struct {
    uint16_t mode_attributes;
    uint8_t win_a_attributes;
    uint8_t win_b_attributes;
    uint16_t win_granularity;
    uint16_t win_size;
    uint16_t win_a_segment;
    uint16_t win_b_segment;
    uint32_t win_func_ptr;
    uint16_t pitch;
    uint16_t x_resolution;
    uint16_t y_resolution;
    uint8_t x_char_size;
    uint8_t y_char_size;
    uint8_t number_of_planes;
    uint8_t bits_per_pixel;
    uint8_t number_of_banks;
    uint8_t memory_model;
    uint8_t bank_size;
    uint8_t number_of_image_pages;
    uint8_t reserved0;
    uint8_t red_mask_size;
    uint8_t red_field_position;
    uint8_t green_mask_size;
    uint8_t green_field_position;
    uint8_t blue_mask_size;
    uint8_t blue_field_position;
    uint8_t rsvd_mask_size;
    uint8_t rsvd_field_position;
    uint8_t direct_color_mode_info;
    uint32_t phys_base_ptr;
    uint32_t off_screen_mem_off;
    uint16_t off_screen_mem_size;
    uint8_t reserved1[206];
} vbe_mode_info_t;

typedef struct {
    uint32_t flags;
    uint32_t mem_lower;
    uint32_t mem_upper;
    uint32_t boot_device;
    uint32_t cmdline;
    uint32_t mods_count;
    uint32_t mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length;
    uint32_t mmap_addr;
    uint32_t drives_length;
    uint32_t drives_addr;
    uint32_t config_table;
    uint32_t boot_loader_name;
    uint32_t apm_table;
    uint32_t vbe_control_info;
    uint32_t vbe_mode_info;
    uint16_t vbe_mode;
    uint16_t vbe_interface_seg;
    uint16_t vbe_interface_off;
    uint16_t vbe_interface_len;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t framebuffer_bpp;
    uint8_t framebuffer_type;
    uint8_t reserved[212];
} multiboot_info_t;

// Global framebuffer variables
volatile uint8_t* vesa_framebuffer = NULL;
uint32_t framebuffer_pitch = 0;
uint32_t screen_width = SCREEN_WIDTH;
uint32_t screen_height = SCREEN_HEIGHT;
volatile uint16_t* vga_text_buffer = (volatile uint16_t*)0xB8000;
int graphics_mode_active = 0;  // 0 = text mode, 1 = graphics mode
int framebuffer_use_bgr = 0;   // 1 if framebuffer uses BGR instead of RGB

// Swap RGB565 to BGR565 if needed
static uint16_t swap_rgb_bgr(uint16_t color) {
    if (!framebuffer_use_bgr) return color;
    
    // Extract RGB565 components
    uint16_t r = (color >> 11) & 0x1F;
    uint16_t g = (color >> 5) & 0x3F;
    uint16_t b = color & 0x1F;
    
    // Reassemble as BGR565
    return (b << 11) | (g << 5) | r;
}

// Convert RGB to RGB565 (16-bit)
uint16_t rgb_to_rgb565(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t r565 = (r >> 3) & 0x1F;
    uint16_t g565 = (g >> 2) & 0x3F;
    uint16_t b565 = (b >> 3) & 0x1F;
    return (r565 << 11) | (g565 << 5) | b565;
}

// Multiboot 2 tag structures
typedef struct {
    uint32_t type;
    uint32_t size;
} multiboot_tag_t;

typedef struct {
    uint32_t type;
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t framebuffer_bpp;
    uint8_t framebuffer_type;
    uint8_t color_info[0];
} multiboot_tag_framebuffer_t;

typedef struct {
    uint32_t total_size;
    uint32_t reserved;
    uint8_t tags[0];
} multiboot_info_mb2_t;

// Parse Multiboot 2 info and extract framebuffer data
void init_graphics(void* multiboot_info) {
    if (!multiboot_info) {
        graphics_mode_active = 0;
        return;
    }
    
    multiboot_info_mb2_t* mb_info = (multiboot_info_mb2_t*)multiboot_info;
    multiboot_tag_t* tag = (multiboot_tag_t*)&mb_info->tags[0];
    
    // Iterate through tags to find framebuffer tag (type 8)
    while (tag->type != 0) {  // 0 = end tag
        if (tag->type == 8) {  // Framebuffer tag
            multiboot_tag_framebuffer_t* fb_tag = (multiboot_tag_framebuffer_t*)tag;
            
            vesa_framebuffer = (volatile uint8_t*)(uintptr_t)(fb_tag->framebuffer_addr);
            framebuffer_pitch = fb_tag->framebuffer_pitch;
            screen_width = fb_tag->framebuffer_width;
            screen_height = fb_tag->framebuffer_height;
            
            // Validate framebuffer data
            if (vesa_framebuffer != NULL && framebuffer_pitch > 0 && 
                fb_tag->framebuffer_bpp > 0 && fb_tag->framebuffer_width > 0 && 
                fb_tag->framebuffer_height > 0 && fb_tag->framebuffer_bpp == 16) {
                
                // Check framebuffer type and color format
                // Type 1 = RGB framebuffer
                if (fb_tag->framebuffer_type == 1) {
                    // Could parse color info here if needed
                    framebuffer_use_bgr = 0;  // Default to RGB
                }
                
                graphics_mode_active = 1;
                return;
            }
        }
        
        // Move to next tag (tags are 8-byte aligned)
        tag = (multiboot_tag_t*)((uintptr_t)tag + ((tag->size + 7) & ~7));
    }
    
    // No valid framebuffer tag found - use text mode
    graphics_mode_active = 0;
    vesa_framebuffer = NULL;
    framebuffer_pitch = 0;
    screen_width = SCREEN_WIDTH;
    screen_height = SCREEN_HEIGHT;
}

uint32_t get_screen_width(void) {
    return screen_width;
}

uint32_t get_screen_height(void) {
    return screen_height;
}

// Set a pixel at (x, y) with 16-bit color
void set_pixel(int x, int y, uint16_t color) {
    if (vesa_framebuffer == NULL || x < 0 || (uint32_t)x >= screen_width ||
        y < 0 || (uint32_t)y >= screen_height) {
        return;
    }
    
    volatile uint16_t* fb = (volatile uint16_t*)vesa_framebuffer;
    uint32_t offset = y * (framebuffer_pitch / BYTES_PER_PIXEL) + x;
    fb[offset] = swap_rgb_bgr(color);
}

// Get pixel color at (x, y)
uint16_t get_pixel(int x, int y) {
    if (vesa_framebuffer == NULL || x < 0 || (uint32_t)x >= screen_width ||
        y < 0 || (uint32_t)y >= screen_height) {
        return 0;
    }
    
    volatile uint16_t* fb = (volatile uint16_t*)vesa_framebuffer;
    uint32_t offset = y * (framebuffer_pitch / BYTES_PER_PIXEL) + x;
    return fb[offset];
}

// Clear entire screen with specified color
void clear_graphics(uint16_t color) {
    if (vesa_framebuffer == NULL || !graphics_mode_active) {
        // If VESA not available, fall back to VGA text mode
        return;
    }
    
    // Fast fill using memset-like approach
    volatile uint16_t* fb = (volatile uint16_t*)vesa_framebuffer;
    uint32_t pixels_per_scanline = framebuffer_pitch / BYTES_PER_PIXEL;
    uint32_t total_pixels = screen_height * pixels_per_scanline;
    uint16_t final_color = swap_rgb_bgr(color);
    
    for (uint32_t i = 0; i < total_pixels; i++) {
        fb[i] = final_color;
    }
}

// Draw a line using Bresenham's algorithm
void draw_line(int x1, int y1, int x2, int y2, uint16_t color) {
    int dx = x2 - x1;
    int dy = y2 - y1;
    int steps = (dx > dy) ? (dx > -dx ? dx : -dx) : (dy > -dy ? dy : -dy);
    
    if (steps == 0) {
        set_pixel(x1, y1, color);
        return;
    }
    
    float x_inc = (float)dx / steps;
    float y_inc = (float)dy / steps;
    
    float x = x1;
    float y = y1;
    
    for (int i = 0; i <= steps; i++) {
        set_pixel((int)x, (int)y, color);
        x += x_inc;
        y += y_inc;
    }
}

// Draw rectangle outline
void draw_rect(int x, int y, int width, int height, uint16_t color) {
    // Top and bottom lines
    for (int i = 0; i < width; i++) {
        set_pixel(x + i, y, color);
        set_pixel(x + i, y + height - 1, color);
    }
    // Left and right lines
    for (int i = 0; i < height; i++) {
        set_pixel(x, y + i, color);
        set_pixel(x + width - 1, y + i, color);
    }
}

// Fill rectangle with color
void fill_rect(int x, int y, int width, int height, uint16_t color) {
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            set_pixel(x + i, y + j, color);
        }
    }
}

void draw_button(const ui_button_t* button) {
    if (!button || button->width <= 0 || button->height <= 0) {
        return;
    }

    uint16_t background = VGA_LIGHT_GREY;
    uint16_t foreground = VGA_BLACK;
    if (button->preset == BUTTON_PRESET_ACTION) {
        background = VGA_DARK_GREY;
        foreground = VGA_WHITE;
    }
    fill_rect(button->x, button->y, button->width, button->height, background);

    if (!button->label) {
        return;
    }

    int label_length = 0;
    while (button->label[label_length]) {
        label_length++;
    }
    int label_x = button->x + 5;
    if (button->preset != BUTTON_PRESET_MENU) {
        label_x = button->x + (button->width - label_length * 8) / 2;
        if (label_x < button->x + 2) {
            label_x = button->x + 2;
        }
    }
    int label_y = button->y + (button->height - 8) / 2;
    draw_string(label_x, label_y, button->label, foreground);
}

int button_contains(const ui_button_t* button, int x, int y) {
    return button && x >= button->x && y >= button->y &&
           x < button->x + button->width && y < button->y + button->height;
}

// 8x8 font bitmap
static const uint8_t font_8x8[95][8] = {
    // Space (32)
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    // ! (33)
    {0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00},
    // " (34)
    {0x36, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    // # (35)
    {0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00},
    // $ (36)
    {0x0C, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x0C, 0x00},
    // % (37)
    {0x00, 0x63, 0x33, 0x18, 0x0C, 0x66, 0x63, 0x00},
    // & (38)
    {0x1C, 0x36, 0x1C, 0x6E, 0x3B, 0x33, 0x6E, 0x00},
    // ' (39)
    {0x06, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00},
    // ( (40)
    {0x18, 0x0C, 0x06, 0x06, 0x06, 0x0C, 0x18, 0x00},
    // ) (41)
    {0x06, 0x0C, 0x18, 0x18, 0x18, 0x0C, 0x06, 0x00},
    // * (42)
    {0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00},
    // + (43)
    {0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00, 0x00},
    // , (44)
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x06, 0x00},
    // - (45)
    {0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00},
    // . (46)
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00},
    // / (47)
    {0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x01, 0x00},
    // 0 (48)
    {0x3E, 0x63, 0x73, 0x7B, 0x6F, 0x67, 0x3E, 0x00},
    // 1 (49)
    {0x0C, 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x00},
    // 2 (50)
    {0x1E, 0x33, 0x30, 0x1C, 0x06, 0x33, 0x3F, 0x00},
    // 3 (51)
    {0x1E, 0x33, 0x30, 0x1C, 0x30, 0x33, 0x1E, 0x00},
    // 4 (52)
    {0x38, 0x3C, 0x36, 0x33, 0x7F, 0x30, 0x78, 0x00},
    // 5 (53)
    {0x3F, 0x03, 0x1F, 0x30, 0x30, 0x33, 0x1E, 0x00},
    // 6 (54)
    {0x1C, 0x06, 0x03, 0x1F, 0x33, 0x33, 0x1E, 0x00},
    // 7 (55)
    {0x3F, 0x33, 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x00},
    // 8 (56)
    {0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E, 0x00},
    // 9 (57)
    {0x1E, 0x33, 0x33, 0x3E, 0x30, 0x18, 0x0E, 0x00},
    // : (58)
    {0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x00},
    // ; (59)
    {0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x06, 0x00},
    // < (60)
    {0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18, 0x00},
    // = (61)
    {0x00, 0x00, 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x00},
    // > (62)
    {0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00},
    // ? (63)
    {0x1E, 0x33, 0x30, 0x18, 0x0C, 0x00, 0x0C, 0x00},
    // @ (64)
    {0x3E, 0x63, 0x7B, 0x7B, 0x7B, 0x03, 0x1E, 0x00},
    // A (65)
    {0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00},
    // B (66)
    {0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00},
    // C (67)
    {0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00},
    // D (68)
    {0x1F, 0x36, 0x66, 0x66, 0x66, 0x36, 0x1F, 0x00},
    // E (69)
    {0x7F, 0x46, 0x16, 0x1E, 0x16, 0x46, 0x7F, 0x00},
    // F (70)
    {0x7F, 0x46, 0x16, 0x1E, 0x16, 0x06, 0x0F, 0x00},
    // G (71)
    {0x3C, 0x66, 0x03, 0x03, 0x73, 0x66, 0x7C, 0x00},
    // H (72)
    {0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33, 0x00},
    // I (73)
    {0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},
    // J (74)
    {0x78, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E, 0x00},
    // K (75)
    {0x67, 0x66, 0x36, 0x1E, 0x36, 0x66, 0x67, 0x00},
    // L (76)
    {0x0F, 0x06, 0x06, 0x06, 0x46, 0x66, 0x7F, 0x00},
    // M (77)
    {0x63, 0x77, 0x7F, 0x7F, 0x6B, 0x63, 0x63, 0x00},
    // N (78)
    {0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x00},
    // O (79)
    {0x1C, 0x36, 0x63, 0x63, 0x63, 0x36, 0x1C, 0x00},
    // P (80)
    {0x3F, 0x66, 0x66, 0x3E, 0x06, 0x06, 0x0F, 0x00},
    // Q (81)
    {0x1E, 0x33, 0x33, 0x33, 0x3B, 0x1E, 0x38, 0x00},
    // R (82)
    {0x3F, 0x66, 0x66, 0x3E, 0x36, 0x66, 0x67, 0x00},
    // S (83)
    {0x1E, 0x33, 0x07, 0x0E, 0x38, 0x33, 0x1E, 0x00},
    // T (84)
    {0x3F, 0x2D, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},
    // U (85)
    {0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x3F, 0x00},
    // V (86)
    {0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00},
    // W (87)
    {0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00},
    // X (88)
    {0x63, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00},
    // Y (89)
    {0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x1E, 0x00},
    // Z (90)
    {0x7F, 0x63, 0x31, 0x18, 0x4C, 0x66, 0x7F, 0x00},
    // [ (91)
    {0x1E, 0x06, 0x06, 0x06, 0x06, 0x06, 0x1E, 0x00},
    // \ (92)
    {0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00},
    // ] (93)
    {0x1E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1E, 0x00},
    // ^ (94)
    {0x08, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00, 0x00},
    // _ (95)
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF},
    // ` (96)
    {0x0C, 0x0C, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00},
    // a (97)
    {0x00, 0x00, 0x1E, 0x30, 0x3E, 0x33, 0x6E, 0x00},
    // b (98)
    {0x07, 0x06, 0x06, 0x3E, 0x66, 0x66, 0x3B, 0x00},
    // c (99)
    {0x00, 0x00, 0x1E, 0x33, 0x03, 0x33, 0x1E, 0x00},
    // d (100)
    {0x38, 0x30, 0x30, 0x3e, 0x33, 0x33, 0x6E, 0x00},
    // e (101)
    {0x00, 0x00, 0x1E, 0x33, 0x3f, 0x03, 0x1E, 0x00},
    // f (102)
    {0x1C, 0x36, 0x06, 0x0f, 0x06, 0x06, 0x0F, 0x00},
    // g (103)
    {0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x1F},
    // h (104)
    {0x07, 0x06, 0x36, 0x6E, 0x66, 0x66, 0x67, 0x00},
    // i (105)
    {0x0C, 0x00, 0x0E, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},
    // j (106)
    {0x30, 0x00, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E},
    // k (107)
    {0x07, 0x06, 0x66, 0x36, 0x1E, 0x36, 0x67, 0x00},
    // l (108)
    {0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00},
    // m (109)
    {0x00, 0x00, 0x33, 0x7F, 0x7F, 0x6B, 0x63, 0x00},
    // n (110)
    {0x00, 0x00, 0x1F, 0x33, 0x33, 0x33, 0x33, 0x00},
    // o (111)
    {0x00, 0x00, 0x1E, 0x33, 0x33, 0x33, 0x1E, 0x00},
    // p (112)
    {0x00, 0x00, 0x3B, 0x66, 0x66, 0x3E, 0x06, 0x0F},
    // q (113)
    {0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x78},
    // r (114)
    {0x00, 0x00, 0x3B, 0x6E, 0x66, 0x06, 0x0F, 0x00},
    // s (115)
    {0x00, 0x00, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x00},
    // t (116)
    {0x08, 0x0C, 0x3E, 0x0C, 0x0C, 0x2C, 0x18, 0x00},
    // u (117)
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x6E, 0x00},
    // v (118)
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00},
    // w (119)
    {0x00, 0x00, 0x63, 0x6B, 0x7F, 0x7F, 0x36, 0x00},
    // x (120)
    {0x00, 0x00, 0x63, 0x36, 0x1C, 0x36, 0x63, 0x00},
    // y (121)
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x3E, 0x30, 0x1F},
    // z (122)
    {0x00, 0x00, 0x3F, 0x19, 0x0C, 0x26, 0x3F, 0x00},
    // { (123)
    {0x38, 0x0C, 0x0C, 0x07, 0x0C, 0x0C, 0x38, 0x00},
    // | (124)
    {0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00},
    // } (125)
    {0x07, 0x0C, 0x0C, 0x38, 0x0C, 0x0C, 0x07, 0x00},
    // ~ (126)
    {0x6E, 0x3B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}
};

// Draw single character
void draw_char(int x, int y, char c, uint16_t color) {
    if (c < 32 || c > 126) return;
    
    const uint8_t* glyph = font_8x8[c - 32];
    for (int row = 0; row < 8; row++) {
        uint8_t line = glyph[row];
        for (int col = 0; col < 8; col++) {
            if (line & (0x01 << col)) {
                set_pixel(x + col, y + row, color);
            }
        }
    }
}

// Draw string of characters
void draw_string(int x, int y, const char* str, uint16_t color) {
    int current_x = x;
    for (int i = 0; str[i]; i++) {
        if (str[i] == '\n') {
            y += 8;
            current_x = x;
        } else {
            draw_char(current_x, y, str[i], color);
            current_x += 8;
        }
    }
}

// Draw cursor
void draw_cursor(int x, int y) {
    static const int arrow_cursor[12][12] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {1,1,0,0,0,0,0,0,0,0,0,0},
        {1,2,1,0,0,0,0,0,0,0,0,0},
        {1,2,2,1,0,0,0,0,0,0,0,0},
        {1,2,2,2,1,0,0,0,0,0,0,0},
        {1,2,2,2,2,1,0,0,0,0,0,0},
        {1,2,2,2,2,2,1,0,0,0,0,0},
        {1,2,2,2,2,2,2,1,0,0,0,0},
        {1,2,2,2,2,1,1,1,0,0,0,0},
        {1,2,2,1,2,1,0,0,0,0,0,0},
        {1,2,1,0,1,2,1,0,0,0,0,0},
        {1,1,0,0,0,1,1,0,0,0,0,0}
    };
    
    for (int row = 0; row < 12; row++) {
        for (int col = 0; col < 12; col++) {
            int pixel_value = arrow_cursor[row][col];
            if (pixel_value == 2) {
                set_pixel(x + col, y + row, VGA_WHITE);
            } else if (pixel_value == 1) {
                set_pixel(x + col, y + row, VGA_BLACK);
            }
        }
    }
}
