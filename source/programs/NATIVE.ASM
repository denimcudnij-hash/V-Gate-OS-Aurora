%include "programs/VGE.INC"
vge_header start
start:
    vge_puts greeting
    ; A real machine-code loop, rather than interpreted shell commands.
    mov cx, 5
.count:
    mov al, '6'
    sub al, cl
    mov ah, 2
    int 0x60
    loop .count
    vge_puts prompt
    vge_getkey
    mov ah, 2
    int 0x60
    vge_puts farewell
    vge_exit
greeting: db 'Genesis native VGE: machine code!', 13, 10, 0
prompt: db 13, 10, 'Press a key: ', 0
farewell: db 13, 10, 'Returning to Genesis shell.', 13, 10, 0
vge_end
