[bits 32]
global start

extern kmain

start:
    cli
    mov esp, 0x90000
    
    ; EAX contains Multiboot 2 magic (0x36d76289)
    ; EBX contains pointer to multiboot 2 info structure
    push ebx        ; Pass multiboot info pointer as argument
    call kmain

hang:
    cli
    hlt
    jmp hang
