; VGE1 SDK for NASM. Native 16-bit programs, assembled with -f bin.
%macro vge_header 1
    bits 16
    org 0
    db 'VGE1'
    dw 1, %1, vge_file_end, 0, 0, 0
%endmacro
%macro vge_puts 1
    mov si, %1
    mov ah, 1
    int 0x60
%endmacro
%macro vge_putchar 1
    mov al, %1
    mov ah, 2
    int 0x60
%endmacro
%macro vge_getkey 0
    mov ah, 3
    int 0x60
%endmacro
%macro vge_video_mode 1
    mov ax, %1
    int 0x10
%endmacro
%macro vge_text_mode 0
    vge_video_mode 0x0003
%endmacro
%macro vge_exit 0
    retf
%endmacro
%macro vge_end 0
vge_file_end:
    %if ($-$$) > 32768
        %error VGE file exceeds 32768 bytes
    %endif
%endmacro
