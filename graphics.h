#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>

#define SCREEN_WIDTH 1280
#define SCREEN_HEIGHT 720
#define BYTES_PER_PIXEL 2  // 16-bit color

// 16-bit RGB565 color definitions
#define VGA_BLACK 0x0000
#define VGA_BLUE 0x001F
#define VGA_GREEN 0x07E0
#define VGA_CYAN 0x07FF
#define VGA_RED 0xF800
#define VGA_MAGENTA 0xF81F
#define VGA_BROWN 0xA000
#define VGA_LIGHT_GREY 0xBDF7
#define VGA_DARK_GREY 0x7BEF
#define VGA_LIGHT_BLUE 0x041F
#define VGA_LIGHT_GREEN 0x07E0
#define VGA_LIGHT_CYAN 0x07FF
#define VGA_LIGHT_RED 0xF800
#define VGA_LIGHT_MAGENTA 0xF81F
#define VGA_YELLOW 0xFFE0
#define VGA_WHITE 0xFFFF

typedef enum {
	BUTTON_PRESET_TOOLBAR,
	BUTTON_PRESET_MENU,
	BUTTON_PRESET_ACTION
} button_preset_t;

typedef struct {
	int x;
	int y;
	int width;
	int height;
	const char* label;
	button_preset_t preset;
} ui_button_t;

// Global framebuffer pointer (set by init_graphics)
extern volatile uint8_t* vesa_framebuffer;
extern uint32_t framebuffer_pitch;
extern int graphics_mode_active;
extern uint32_t screen_width;
extern uint32_t screen_height;

// Function prototypes
void init_graphics(void* multiboot_info);
uint16_t rgb_to_rgb565(uint8_t r, uint8_t g, uint8_t b);
void draw_cursor(int x, int y);
void clear_graphics(uint16_t color);
void draw_string(int x, int y, const char* str, uint16_t color);
void draw_char(int x, int y, char c, uint16_t color);
void set_pixel(int x, int y, uint16_t color);
void draw_line(int x1, int y1, int x2, int y2, uint16_t color);
void draw_rect(int x, int y, int width, int height, uint16_t color);
void fill_rect(int x, int y, int width, int height, uint16_t color);
void draw_button(const ui_button_t* button);
int button_contains(const ui_button_t* button, int x, int y);
uint16_t get_pixel(int x, int y);
uint32_t get_screen_width(void);
uint32_t get_screen_height(void);

#endif


