mouse_init:
    push es
    cmp byte [mouse_installed], 1
    je .done
    mov bh, 3                        ; packet size: three bytes
    mov ax, 0xC205                   ; set PS/2 packet size
    int 0x15
    jc .done
    mov bh, 3                        ; default reporting resolution
    mov ax, 0xC203
    int 0x15
    jc .done
    push cs
    pop es
    mov bx, mouse_callback
    mov ax, 0xC207                   ; ES:BX = far packet callback
    int 0x15
    jc .done
    mov bh, 1                        ; enable auxiliary device
    mov ax, 0xC200
    int 0x15
    jc .done
    mov byte [mouse_installed], 1
.done:
    pop es
    ret

mouse_shutdown:
    cmp byte [mouse_installed], 0
    je .done
    mov bh, 0
    mov ax, 0xC200                   ; disable auxiliary device
    int 0x15
    push es
    push cs
    pop es
    xor bx, bx
    mov ax, 0xC207
    int 0x15
    pop es
    mov byte [mouse_installed], 0
.done:
    ret

; The BIOS invokes this through a FAR CALL.  Its stack carries Y at +26,
; X at +28 and status/buttons at +30 after our two segment pushes and PUSHA.
; Do not use IRET here.
mouse_callback:
    push ds
    push es
    pusha
    push cs
    pop ds
    mov bp, sp
    mov ax, [ss:bp+28]
    cbw
    add [mouse_dx], ax
    mov ax, [ss:bp+26]
    cbw
    add [mouse_dy], ax
    mov al, [ss:bp+30]
    and al, 3
    mov [mouse_buttons], al
    mov byte [mouse_dirty], 1
    popa
    pop es
    pop ds
    retf

fill_rect:
    push cx
    push si
    push bp
    mov si, bx
    mov bp, dx
.row:
    mov cx, si
    rep stosb
    add di, 320
    sub di, si
    dec bp
    jnz .row
    pop bp
    pop si
    pop cx
    ret

; The GE cursor saves the eight pixels below each of its eight rows, paints a
; white arrow, then restores the saved pixels before it moves again. FS=A000.
cursor_offset:
    mov ax, [cursor_y]
    mov bx, 320
    mul bx
    add ax, [cursor_x]
    mov di, ax
    ret

save_cursor:
    push ax
    push bx
    push cx
    push si
    call cursor_offset
    mov si, cursor_backing
    mov bx, 12
.save_row:
    mov cx, 8
.save_pixel:
    mov al, [fs:di]
    mov [si], al
    inc di
    inc si
    loop .save_pixel
    add di, 312
    dec bx
    jnz .save_row
    pop si
    pop cx
    pop bx
    pop ax
    ret

restore_cursor:
    push ax
    push bx
    push cx
    push si
    call cursor_offset
    mov si, cursor_backing
    mov bx, 12
.restore_row:
    mov cx, 8
.restore_pixel:
    mov al, [si]
    mov [fs:di], al
    inc di
    inc si
    loop .restore_pixel
    add di, 312
    dec bx
    jnz .restore_row
    pop si
    pop cx
    pop bx
    pop ax
    ret


draw_cursor:
    push ax
    push bx
    push cx
    push dx
    push si
    call cursor_offset
    mov si, cursor_shape
    mov bx, 12
.draw_row:
    lodsb
    mov ah, al
    lodsb
    mov dl, al
    mov cx, 8
.draw_pixel:
    shl ah, 1
    jnc .skip_pixel
    mov byte [fs:di], 0
    test dl, 0x80
    jz .skip_pixel
    mov byte [fs:di], 15
.skip_pixel:
    shl dl, 1
    inc di
    loop .draw_pixel
    add di, 312
    dec bx
    jnz .draw_row
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    ret


text_equal:
    mov al, [si]
    cmp al, [di]
    jne .different
    test al, al
    jz .same
    inc si
    inc di
    jmp text_equal
.same:
    stc
    ret
.different:
    clc
    ret

; Carry set when DI is a prefix of SI. On success SI points at the remainder.
text_prefix:
    mov al, [di]
    test al, al
    jz .same
    cmp al, [si]
    jne .different
    inc di
    inc si
    jmp text_prefix
.same:
    stc
    ret
.different:
    clc
    ret

; Copy a zero-terminated command. AL returns its character count.
text_copy:
    xor cx, cx
.next:
    lodsb
    stosb
    test al, al
    jz .done
    inc cx
    jmp .next
.done:
    mov ax, cx
    ret

; DS:SI points at zero-terminated text. DH=row, DL=column, BL=colour.
print_at:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    xor ax, ax
    mov al, dl
    shl ax, 3
    mov [text_x], ax
    xor ax, ax
    mov al, dh
    shl ax, 3
    mov [text_y], ax
.next:
    lodsb
    test al, al
    jz .done
    mov di, [text_x]
    add di, 8
    cmp di, [clip_right]
    ja .done
    mov di, [text_y]
    add di, 8
    cmp di, [clip_bottom]
    ja .done
    xor ah, ah
    shl ax, 3
    mov bp, [font_offset]
    add bp, ax
.glyph:
    mov word [glyph_row], 0
.row:
    mov ah, [gs:bp]
    inc bp
    xor cx, cx
.pixel:
    shl ah, 1
    jnc .skip_pixel
    push ax                         ; keep the remaining glyph bits intact
    mov ax, [text_y]
    add ax, [glyph_row]
    cmp ax, [damage_top]
    jb .clipped_pixel
    cmp ax, [damage_bottom]
    jae .clipped_pixel
    mov di, ax
    mov dx, di
    shl di, 8
    shl dx, 6
    add di, dx
    add di, [text_x]
    add di, cx
    mov ax, [text_x]
    add ax, cx
    cmp ax, [damage_left]
    jb .clipped_pixel
    cmp ax, [damage_right]
    jae .clipped_pixel
    mov [fs:di], bl
.clipped_pixel:
    pop ax
.skip_pixel:
    inc cx
    cmp cx, 8
    jb .pixel
    inc word [glyph_row]
    cmp word [glyph_row], 8
    jb .row
    add word [text_x], 8
    jmp .next
.done:
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    ret
