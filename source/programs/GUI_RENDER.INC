; Retain the desktop in RAM and present only the changed rectangle.
; 89000..989FF follows PCM DMA storage and requires >=611 KiB.
render_init:
    int 0x12
    cmp ax, 611
    jb .done
    mov word [render_segment], 0x8900
.done:
    ret
render_begin:
    mov ax, [render_segment]
    mov es, ax
    mov fs, ax
    ret
render_present:
    push ax
    push bx
    push bp
    push cx
    push dx
    push si
    push di
    push ds
    cmp word [cs:render_segment], 0xA000
    je .done
    ; Bounded retrace wait: absent/nonstandard VGA must never stall the GUI.
    mov dx, 0x3DA
    mov cx, 0xFFFF
.end_retrace:
    in al, dx
    test al, 8
    jz .wait_start
    loop .end_retrace
.wait_start:
    mov cx, 0xFFFF
.start_retrace:
    in al, dx
    test al, 8
    jnz .copy
    loop .start_retrace
.copy:
    mov ax, [cs:render_segment]
    mov ds, ax
    mov ax, 0xA000
    mov es, ax
    mov ax, [cs:damage_top]
    mov bx, 320
    mul bx
    add ax, [cs:damage_left]
    mov si, ax
    mov di, ax
    mov bx, [cs:damage_right]
    sub bx, [cs:damage_left]
    mov bp, [cs:damage_bottom]
    sub bp, [cs:damage_top]
    mov ax, bx
    mul bp
    mov [cs:render_last_pixels], ax
    cld
.row:
    mov cx, bx
    rep movsb
    add si, 320
    sub si, bx
    add di, 320
    sub di, bx
    dec bp
    jnz .row
.done:
    mov ax, 0xA000
    mov es, ax
    mov fs, ax
    inc word [cs:render_frames]
    pop ds
    pop di
    pop si
    pop dx
    pop cx
    pop bp
    pop bx
    pop ax
    ret
render_segment: dw 0xA000
render_frames: dw 0
render_last_pixels: dw 0

