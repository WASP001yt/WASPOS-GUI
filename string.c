#include "string.h"
#include <stddef.h>

int strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return *(const unsigned char*)a - *(const unsigned char*)b;
}

int strncmp(const char* a, const char* b, int n) {
    while (n-- && *a && (*a == *b)) {
        a++;
        b++;
    }
    if (n < 0) return 0;
    return *(const unsigned char*)a - *(const unsigned char*)b;
}
int parse_rect_cmd(const char* cmd, int* x, int* y, int* width, int* height, int* color) {
    if (strncmp(cmd, "rect", 4) != 0) {
        return 0;
    }
    
    const char* ptr = cmd + 4;
    
    while (*ptr == ' ' || *ptr == '\t') {
        ptr++;
    }
    
    if (!parse_int(&ptr, x)) return 0;
    
    if (!parse_int(&ptr, y)) return 0;
    
    if (!parse_int(&ptr, width)) return 0;
    
    if (!parse_int(&ptr, height)) return 0;
    
    if (!parse_int(&ptr, color)) return 0;
    
    if (*color < 0x00 || *color > 0xFF) {
        return 0;
    }
    
    return 1;
}
int parse_bg_cmd(const char* cmd, int* color) {
    if (strncmp(cmd, "bg", 2) != 0) {
        return 0;
    }
    
    const char* ptr = cmd + 2;
    
    while (*ptr == ' ' || *ptr == '\t') {
        ptr++;
    }
    
    if (!parse_int(&ptr, color)) return 0;
    
    if (*color < 0x00 || *color > 0xFF) {
        return 0;
    }
    
    return 1;
}

int parse_fg_cmd(const char* cmd, int* color) {
    if (strncmp(cmd, "fg", 2) != 0) {
        return 0;
    }
    
    const char* ptr = cmd + 2;
    
    while (*ptr == ' ' || *ptr == '\t') {
        ptr++;
    }
    
    if (!parse_int(&ptr, color)) return 0;
    
    if (*color < 0x00 || *color > 0xFF) {
        return 0;
    }
    
    return 1;
}
int parse_cube_cmd(const char* cmd, int* x, int* y, int* width, int* height, int* color, int* darkcolor, int* brightcolor) {
    if (strncmp(cmd, "cube", 4) != 0) {
        return 0;
    }
    
    const char* ptr = cmd + 4;
    
    while (*ptr == ' ' || *ptr == '\t') {
        ptr++;
    }
    
    if (!parse_int(&ptr, x)) return 0;
    
    if (!parse_int(&ptr, y)) return 0;
    
    if (!parse_int(&ptr, width)) return 0;
    
    if (!parse_int(&ptr, height)) return 0;
    
    if (!parse_int(&ptr, color)) return 0;
    
    if (!parse_int(&ptr, darkcolor)) return 0;
    
    if (!parse_int(&ptr, brightcolor)) return 0;
    
    if (*color < 0x00 || *color > 0xFF) {
        return 0;
    }
    
    return 1;
}

int parse_int(const char** ptr, int* result) {
    while (**ptr == ' ' || **ptr == '\t') {
        (*ptr)++;
    }
    
    if (**ptr == '\0') return 0;
    
    int value = 0;
    int negative = 0;
    
    if (**ptr == '-') {
        negative = 1;
        (*ptr)++;
    }
    
    if (**ptr < '0' || **ptr > '9') return 0;
    
    while (**ptr >= '0' && **ptr <= '9') {
        value = value * 10 + (**ptr - '0');
        (*ptr)++;
    }
    
    if (negative) value = -value;
    *result = value;
    
    return 1;
}

char* strcpy(char* dest, const char* src) {
    char* original_dest = dest;
    while (*src) {
        *dest++ = *src++;
    }
    *dest = '\0';
    return original_dest;
}

char* strncpy(char* dest, const char* src, size_t n) {
    char* original_dest = dest;
    size_t i = 0;
    while (i < n && src[i]) {
        dest[i] = src[i];
        i++;
    }
    while (i < n) {
        dest[i++] = '\0';
    }
    return original_dest;
}

char* strchr(const char* str, int character) {
    unsigned char target = (unsigned char)character;
    do {
        if ((unsigned char)*str == target) {
            return (char*)str;
        }
    } while (*str++);
    return 0;
}

char* strstr(const char* haystack, const char* needle) {
    if (!*needle) return (char*)haystack;
    
    while (*haystack) {
        const char* h = haystack;
        const char* n = needle;
        
        while (*h && *n && *h == *n) {
            h++;
            n++;
        }
        
        if (!*n) return (char*)haystack;
        haystack++;
    }
    
    return 0;
}

int memcmp(const void* s1, const void* s2, size_t n) {
    const unsigned char* p1 = s1;
    const unsigned char* p2 = s2;
    for (size_t i = 0; i < n; i++) {
        if (p1[i] != p2[i]) {
            return p1[i] < p2[i] ? -1 : 1;
        }
    }
    return 0;
}

void* memset(void* dest, int value, size_t n) {
    unsigned char* bytes = dest;
    for (size_t i = 0; i < n; i++) {
        bytes[i] = (unsigned char)value;
    }
    return dest;
}

void* memcpy(void* dest, const void* src, size_t n) {
    unsigned char* d = dest;
    const unsigned char* s = src;
    for (size_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
    return dest;
}



