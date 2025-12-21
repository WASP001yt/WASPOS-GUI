[bits 32]
section .multiboot
align 8

; Multiboot 2 header
multiboot_header:
    dd 0xe85250d6                  ; Magic number (Multiboot 2)
    dd 0                           ; Architecture (0 = 32-bit i386)
    dd multiboot_header_end - multiboot_header  ; Header length
    dd -(0xe85250d6 + 0 + (multiboot_header_end - multiboot_header))  ; Checksum
    
    ; Tag: Information Request (type=1)
    align 8
    dw 1                           ; Type
    dw 0                           ; Flags (optional=0)
    dd 12                          ; Size (8 bytes header + 4 bytes content)
    dd 8                           ; Requested tag type (8 = framebuffer)
    
    ; Tag: Framebuffer (type=5)
    align 8
    dw 5                           ; Type
    dw 0                           ; Flags (optional=0)
    dd 20                          ; Size (8 bytes header + 12 bytes content)
    dd 1920                        ; Width
    dd 1080                        ; Height
    dd 16                          ; Depth
    
    ; Tag: End (type=0)
    align 8
    dw 0                           ; Type
    dw 0                           ; Flags
    dd 8                           ; Size

multiboot_header_end:

section .text
