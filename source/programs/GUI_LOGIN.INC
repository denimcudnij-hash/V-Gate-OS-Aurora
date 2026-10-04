boot_logo:
    push ds
    xor ax, ax
    mov ds, ax
    mov ax, [0x46C]
    pop ds
    mov [boot_logo_tick], ax
    call render_begin
    xor di, di
    xor ax, ax
    mov cx, 32000
    rep stosw
    push es
    mov ax, 0x6000
    mov es, ax
    xor di, di
    mov si, boot_logo_path
    mov cx, 60000
    mov ah, 18
    int 0x60
    cmp ax, 57688
    jne .fallback
    cmp dword es:[0], 'VGP1'
    jne .fallback
    cmp word es:[4], 320
    jne .fallback
    cmp word es:[6], 178
    jne .fallback
    mov ax, 0x1012
    mov bx, 16
    mov cx, 240
    mov dx, 8
    int 0x10
    pop es
    push ds
    mov ax, 0x6000
    mov ds, ax
    mov si, 728
    mov di, 3520
    mov cx, 28480
    rep movsw
    pop ds
    jmp .present
.fallback:
    pop es
    mov ax, 88
    mov dx, 96
    mov si, login_os_name
    mov bl, 9
    call label
.present:
    call render_present
    ret
boot_logo_path: db 92,'SYSTEM',92,'BOOTLOGO.VGP',0
boot_logo_delay:
    push ds
    xor ax, ax
    mov ds, ax
    mov ax, [0x46C]
    pop ds
    sub ax, [boot_logo_tick]
    cmp ax, 18
    jb boot_logo_delay
    ret
login_screen:
    mov byte [login_length], 0
    mov byte [login_error], 0
    mov byte [login_mouse_previous], 0
    mov byte [login_dirty], 1
.loop:
    cmp byte [login_dirty], 0
    je .events
    call login_draw
    mov byte [login_dirty], 0
.events:
    call login_mouse
    cmp byte [login_submit], 1
    je .submit
    mov ah, 1
    int 0x16
    jz .loop
    xor ah, ah
    int 0x16
    mov byte [login_dirty], 1
    cmp al, 13
    je .submit
    cmp al, 8
    je .backspace
    cmp al, 27
    je .clear
    cmp al, 32
    jb .loop
    cmp byte [login_length], 15
    jae .loop
    movzx bx, byte [login_length]
    mov [login_input+bx], al
    mov byte [login_mask+bx], '*'
    inc bx
    mov byte [login_input+bx], 0
    mov byte [login_mask+bx], 0
    inc byte [login_length]
    jmp .loop
.backspace:
    cmp byte [login_length], 0
    je .loop
    dec byte [login_length]
    movzx bx, byte [login_length]
    mov byte [login_input+bx], 0
    mov byte [login_mask+bx], 0
    jmp .loop
.clear:
    mov byte [login_length], 0
    mov byte [login_mask], 0
    mov byte [login_input], 0
    jmp .loop
.submit:
    mov byte [login_submit], 0
    mov si, login_input
    mov di, login_password
    call text_equal
    jc .accepted
    mov byte [login_error], 1
    jmp .clear
.accepted:
    mov si, login_input
    mov cx, 16
.wipe:
    mov byte [si], 0
    mov byte [si+16], 0
    inc si
    loop .wipe
    mov byte [mouse_previous_buttons], 0
    ret
login_draw:
    call render_begin
    xor di, di
    xor ax, ax
    mov cx, 32000
    rep stosw
    call paint_wallpaper
    mov ax, 48
    mov cx, 32
    mov bx, 224
    mov dx, 144
    mov si, 0
    call rect
    inc ax
    inc cx
    sub bx, 2
    sub dx, 2
    mov si, 7
    call rect
    mov ax, 56
    mov cx, 40
    mov bx, 208
    mov dx, 16
    mov si, 1
    call rect
    mov ax, 64
    mov dx, 40
    mov si, login_title
    mov bl, 15
    call label
    mov ax, 64
    mov cx, 64
    mov bx, 192
    mov dx, 24
    mov si, 9
    call rect
    mov ax, 128
    mov dx, 72
    mov si, login_name
    mov bl, 15
    call label
    mov ax, 64
    mov dx, 96
    mov si, login_password_label
    mov bl, 0
    call label
    mov ax, 144
    mov cx, 96
    mov bx, 112
    mov dx, 16
    mov si, 15
    call rect
    mov ax, 144
    mov dx, 96
    mov si, login_mask
    mov bl, 0
    call label
    mov ax, 144
    mov cx, 128
    mov bx, 104
    mov dx, 16
    mov si, 15
    call rect
    mov ax, 160
    mov dx, 128
    mov si, login_button
    mov bl, 0
    call label
    cmp byte [login_error], 0
    je .cursor
    mov ax, 64
    mov dx, 152
    mov si, login_wrong
    mov bl, 4
    call label
.cursor:
    call render_present
    call save_cursor
    call draw_cursor
    ret
login_mouse:
    pushf
    cli
    mov ax, [mouse_dx]
    mov dx, [mouse_dy]
    mov word [mouse_dx], 0
    mov word [mouse_dy], 0
    mov bl, [mouse_buttons]
    popf
    test ax, ax
    jnz .changed
    test dx, dx
    jz .buttons_only
.changed:
    pusha
    call restore_cursor
    popa
    mov byte [login_cursor_moved], 1
    jmp .nochange
.buttons_only:
    mov byte [login_cursor_moved], 0
.nochange:
    add ax, [cursor_x]
    jns .xpositive
    xor ax, ax
.xpositive:
    cmp ax, 312
    jbe .xok
    mov ax, 312
.xok:
    mov [cursor_x], ax
    mov ax, [cursor_y]
    sub ax, dx
    jns .ypositive
    xor ax, ax
.ypositive:
    cmp ax, 188
    jbe .yok
    mov ax, 188
.yok:
    mov [cursor_y], ax
    mov al, [login_mouse_previous]
    mov [login_mouse_previous], bl
    test al, 1
    jnz .done
    test bl, 1
    jz .done
    cmp word [cursor_x], 144
    jb .done
    cmp word [cursor_x], 248
    ja .done
    cmp word [cursor_y], 128
    jb .done
    cmp word [cursor_y], 144
    ja .done
    mov byte [login_submit], 1
.done:
    cmp byte [login_cursor_moved], 0
    je .return
    pusha
    call save_cursor
    call draw_cursor
    popa
.return:
    ret
login_cursor_moved: db 0
login_os_name: db 'V-Gate OS Aurora',0
login_title: db 'Choose your account',0
login_name: db 'Denys',0
login_password_label: db 'Password:',0
login_button: db 'Log in',0
login_wrong: db 'Incorrect password',0
login_password: db 'osdev',0
login_length: db 0
login_error: db 0
login_submit: db 0
login_mouse_previous: db 0
login_dirty: db 0
boot_logo_tick: dw 0
login_input: times 16 db 0
login_mask: times 16 db 0
