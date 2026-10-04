ICON_SIZE equ 160
load_pins:
    mov si, pins_path
    mov di, IO_BUFFER
    mov cx, 1
    mov ah, 8
    call api
    cmp ax, 1
    jne .done
    mov al, [IO_BUFFER]
    and al, 7
    mov [pin_mask], al
    mov bp, 1
.each:
    mov ax, bp
    mov cx, bp
    dec cx
    mov bl, 1
    shl bl, cl
    test [pin_mask], bl
    jz .next
    call task_add
.next:
    inc bp
    cmp bp, 4
    jb .each
.done:
    ret
save_pins:
    mov al, [pin_mask]
    mov [IO_BUFFER], al
    mov si, pins_path
    mov di, IO_BUFFER
    mov cx, 1
    mov ah, 9
    call api
    ret
desktop_refresh:
    mov byte [icon_count], 0
    mov word [selected_icon], 0xFFFF
    mov si, desktop_path
    mov di, DIR_BUFFER
    mov cx, 128
    mov ah, 14
    call api
    cmp ax, 128
    ja .done
    mov [desktop_capacity], ax
    mov word [desktop_entry], DIR_BUFFER
.each:
    cmp word [desktop_capacity], 0
    je .done
    cmp byte [icon_count], 12
    jae .done
    mov si, [desktop_entry]
    cmp byte [si], 0
    je .done
    cmp byte [si], 0xE5
    je .next
    cmp byte [si], '.'
    je .next
    test byte [si+11], 8
    jnz .next
    mov al, [si+11]
    mov [desktop_attr], al
    call fat_name
    xor ax, ax
    mov al, [icon_count]
    mov bx, ICON_SIZE
    mul bx
    add ax, icons
    mov [desktop_record], ax
    mov di, ax
    mov si, file_name
    call copy_string
    mov si, desktop_path
    call make_path
    mov si, io_path
    mov di, [desktop_record]
    add di, 80
    call copy_string
    mov si, io_path
    mov di, [desktop_record]
    add di, 16
    call copy_string
    mov bx, [desktop_record]
    mov al, [desktop_attr]
    mov [bx+148], al
    mov byte [bx+149], 0
    xor ax, ax
    mov al, [icon_count]
    xor dx, dx
    mov cx, 3
    div cx
    imul ax, 80
    add ax, 8
    mov [bx+144], ax
    imul dx, 56
    add dx, 8
    mov [bx+146], dx
    mov si, [desktop_entry]
    cmp word [si+8], 'LN'
    jne .added
    cmp byte [si+10], 'K'
    jne .added
    mov si, io_path
    mov di, IO_BUFFER
    mov cx, 72
    mov ah, 8
    call api
    cmp ax, 72
    jne .added
    cmp dword [IO_BUFFER], 'VGL1'
    jne .added
    mov bx, [desktop_record]
    mov ax, [IO_BUFFER+4]
    cmp ax, 280
    ja .added
    mov [bx+144], ax
    mov ax, [IO_BUFFER+6]
    cmp ax, 136
    ja .added
    mov [bx+146], ax
    mov byte [IO_BUFFER+71], 0
    mov si, IO_BUFFER+8
    mov di, bx
    add di, 16
    call copy_string
    mov byte [bx+149], 1
.added:
    inc byte [icon_count]
.next:
    add word [desktop_entry], 32
    dec word [desktop_capacity]
    jmp .each
.done:
    ret
draw_desktop:
    xor bp, bp
.each:
    xor ax, ax
    mov al, [icon_count]
    cmp bp, ax
    jae .done
    mov ax, bp
    mov bx, ICON_SIZE
    mul bx
    add ax, icons
    mov [icon_drawing], ax
    mov di, ax
    mov ax, [di+144]
    mov cx, [di+146]
    mov byte [icon_dimension], 24
    mov dl, 3
    test byte [di+148], 0x10
    jnz .folder_icon
    mov si, di
    add si, 16
    cmp byte [si], '@'
    jne .draw_icon
    mov dl, 1
    cmp byte [si+1], 'F'
    je .draw_icon
    mov dl, 2
    cmp byte [si+1], 'T'
    je .draw_icon
    mov dl, 3
    jmp .draw_icon
.folder_icon:
    mov dl, 6
.draw_icon:
    call draw_app_icon
    mov di, [icon_drawing]
    push es
    push ds
    pop es
    mov si, di
    mov di, icon_label
    mov cx, 8
.copy_label:
    lodsb
    test al, al
    jz .end_label
    cmp al, '.'
    je .end_label
    stosb
    loop .copy_label
.end_label:
    mov byte [di], 0
    pop es
    mov di, [icon_drawing]
    mov ax, [di+144]
    mov cx, [di+146]
    add cx, 24
    mov bx, 64
    mov dx, 8
    mov si, 3
    cmp bp, [selected_icon]
    jne .label_background
    mov si, 1
.label_background:
    call rect
    mov dx, cx
    mov si, icon_label
    mov bl, 15
    call label
    inc bp
    jmp .each
.done:
    ret
desktop_click:
    xor bp, bp
.each:
    xor ax, ax
    mov al, [icon_count]
    cmp bp, ax
    jae .empty
    mov ax, bp
    mov bx, ICON_SIZE
    mul bx
    add ax, icons
    mov bx, ax
    mov ax, [cursor_x]
    sub ax, [bx+144]
    jc .next
    cmp ax, 64
    jae .next
    mov ax, [cursor_y]
    sub ax, [bx+146]
    jc .next
    cmp ax, 40
    jae .next
    cmp bp, [selected_icon]
    je .open
    mov [selected_icon], bp
    mov [drag_icon_record], bx
    mov byte [drag_mode], 3
    mov ax, [cursor_x]
    mov [drag_x], ax
    mov ax, [cursor_y]
    mov [drag_y], ax
    mov ax, [bx+144]
    mov [drag_old_x], ax
    mov ax, [bx+146]
    mov [drag_old_y], ax
    ret
.open:
    mov byte [focus], 0
    test byte [bx+148], 0x10
    jz .file
    mov si, bx
    add si, 80
    mov di, finder_path
    call copy_string
    call finder_refresh
    mov al, 1
    call open_app
    ret
.file:
    mov si, bx
    add si, 16
    call open_path
    ret
.next:
    inc bp
    jmp .each
.empty:
    mov byte [focus], 0
    mov word [selected_icon], 0xFFFF
    ret
drag_icon:
    mov bx, [drag_icon_record]
    cmp byte [bx+149], 1
    jne .done
    mov ax, [cursor_x]
    sub ax, [drag_x]
    add ax, [drag_old_x]
    jns .x
    xor ax, ax
.x:
    cmp ax, 280
    jbe .xok
    mov ax, 280
.xok:
    mov [bx+144], ax
    mov ax, [cursor_y]
    sub ax, [drag_y]
    add ax, [drag_old_y]
    jns .y
    xor ax, ax
.y:
    cmp ax, 136
    jbe .yok
    mov ax, 136
.yok:
    mov [bx+146], ax
.done:
    ret
save_dragged_icon:
    pusha
    mov bx, [drag_icon_record]
    cmp byte [bx+149], 1
    jne .done
    mov dword [IO_BUFFER], 'VGL1'
    mov ax, [bx+144]
    mov [IO_BUFFER+4], ax
    mov ax, [bx+146]
    mov [IO_BUFFER+6], ax
    mov si, bx
    add si, 16
    mov di, IO_BUFFER+8
    call copy_string
    mov si, bx
    add si, 80
    mov di, IO_BUFFER
    mov cx, 72
    mov ah, 9
    call api
.done:
    popa
    ret
create_app_shortcut:
    xor bx, bx
    mov bl, [context_app]
    dec bx
    shl bx, 1
    mov si, [app_link_names+bx]
    mov di, file_name
    call copy_string
    mov si, desktop_path
    call make_path
    mov dword [IO_BUFFER], 'VGL1'
    mov word [IO_BUFFER+4], 88
    mov word [IO_BUFFER+6], 8
    xor bx, bx
    mov bl, [context_app]
    dec bx
    shl bx, 1
    mov si, [app_targets+bx]
    mov di, IO_BUFFER+8
    call copy_string
    mov si, io_path
    mov di, IO_BUFFER
    mov cx, 72
    mov ah, 9
    call api
    call status_result
    ret
icons: times 12*ICON_SIZE db 0
icon_count: db 0
selected_icon: dw 0xFFFF
icon_drawing: dw 0
icon_label: times 9 db 0
drag_icon_record: dw 0
desktop_record: dw 0
desktop_attr: db 0
desktop_capacity: dw 0
desktop_entry: dw 0
desktop_path: db 92,'DESKTOP',0
pins_path: db 92,'SYSTEM',92,'TASKBAR.CFG',0
app_targets: dw finder_target,terminal_target,editor_target,welcome_target,about_target
app_link_names: dw finder_link,terminal_link,editor_link,welcome_link,about_link
finder_target: db '@FINDER',0
terminal_target: db '@TERMINAL',0
editor_target: db '@EDIT',0
welcome_target: db '@WELCOME',0
about_target: db '@ABOUT',0
finder_link: db 'FINDER.LNK',0
terminal_link: db 'TERMINAL.LNK',0
editor_link: db 'EDIT.LNK',0
welcome_link: db 'WELCOME.LNK',0
about_link: db 'ABOUT.LNK',0

; Native bitmap icons: Finder face, console prompt, paper, and FAT folders.
draw_app_icon:
    pusha
    mov [icon_origin_x], ax
    mov [icon_origin_y], cx
    mov [icon_app], dl
    xor bx, bx
    mov bl, [icon_dimension]
    mov dx, bx
    mov si, 0
    call rect
    inc ax
    inc cx
    sub bx, 2
    sub dx, 2
    mov si, 15
    cmp byte [icon_app], 2
    jne .background
    mov si, 0
.background:
    call rect
    cmp byte [icon_app], 1
    je .finder
    cmp byte [icon_app], 2
    je .terminal
    cmp byte [icon_app], 6
    je .folder
    xor bp, bp
.lines:
    mov ax, [icon_origin_x]
    add ax, 3
    mov cx, bp
    imul cx, 3
    add cx, [icon_origin_y]
    add cx, 4
    xor bx, bx
    mov bl, [icon_dimension]
    sub bx, 6
    mov dx, 1
    mov si, 8
    call rect
    inc bp
    cmp bp, 3
    jb .lines
    jmp .done
.finder:
    mov ax, [icon_origin_x]
    inc ax
    mov cx, [icon_origin_y]
    inc cx
    xor bx, bx
    mov bl, [icon_dimension]
    mov dx, bx
    sub dx, 2
    shr bx, 1
    dec bx
    mov si, 9
    call rect
    mov ax, [icon_origin_x]
    add ax, 4
    mov cx, [icon_origin_y]
    add cx, 5
    mov bx, 1
    mov dx, 2
    mov si, 0
    call rect
    xor bx, bx
    mov bl, [icon_dimension]
    sub bx, 5
    mov ax, [icon_origin_x]
    add ax, bx
    mov bx, 1
    call rect
    mov ax, [icon_origin_x]
    add ax, 4
    mov cx, [icon_origin_y]
    xor bx, bx
    mov bl, [icon_dimension]
    sub bx, 5
    add cx, bx
    mov bl, [icon_dimension]
    sub bx, 8
    mov dx, 1
    call rect
    jmp .done
.terminal:
    xor bp, bp
.arrow:
    mov ax, [icon_origin_x]
    add ax, 4
    add ax, bp
    mov cx, [icon_origin_y]
    add cx, 4
    add cx, bp
    mov bx, 1
    mov dx, 1
    mov si, 15
    call rect
    mov cx, [icon_origin_y]
    add cx, 10
    sub cx, bp
    call rect
    inc bp
    cmp bp, 4
    jb .arrow
    mov ax, [icon_origin_x]
    add ax, 9
    mov cx, [icon_origin_y]
    add cx, 10
    mov bx, 4
    call rect
    jmp .done
.folder:
    mov ax, [icon_origin_x]
    add ax, 2
    mov cx, [icon_origin_y]
    add cx, 2
    xor bx, bx
    mov bl, [icon_dimension]
    shr bx, 1
    mov dx, 4
    mov si, 14
    call rect
    add cx, 3
    mov bl, [icon_dimension]
    sub bx, 4
    mov dx, bx
    sub dx, 3
    call rect
.done:
    popa
    ret
icon_dimension: db 16
icon_app: db 0
icon_origin_x: dw 0
icon_origin_y: dw 0
load_wallpaper:
    push es
    mov ax, 0x6000
    mov es, ax
    xor di, di
    mov si, wallpaper_path
    mov cx, 60000
    mov ah, 18
    int 0x60
    cmp ax, 57688
    jne .done
    cmp dword es:[0], 'VGP1'
    jne .done
    cmp word es:[4], 320
    jne .done
    cmp word es:[6], 178
    jne .done
    mov ax, 0x1012
    mov bx, 16
    mov cx, 240
    mov dx, 8
    int 0x10
    mov byte [wallpaper_loaded], 1
.done:
    pop es
    ret
paint_wallpaper:
    cmp byte [wallpaper_loaded], 1
    jne .done
    push ds
    pusha
    mov bp, [damage_bottom]
    cmp bp, 178
    jbe .bottom
    mov bp, 178
.bottom:
    sub bp, [damage_top]
    jbe .restore
    mov ax, [damage_top]
    mov bx, 320
    mul bx
    add ax, [damage_left]
    mov di, ax
    mov si, ax
    add si, 728
    mov bx, [damage_right]
    sub bx, [damage_left]
    mov ax, 0x6000
    mov ds, ax
.row:
    mov cx, bx
    rep movsb
    add si, 320
    sub si, bx
    add di, 320
    sub di, bx
    dec bp
    jnz .row
.restore:
    popa
    pop ds
.done:
    ret
wallpaper_loaded: db 0
wallpaper_path: db 92,'SYSTEM',92,'WALLPAPR.VGP',0

new_shortcut_position:
    xor ax, ax
    mov al, [icon_count]
    xor dx, dx
    mov bx, 3
    div bx
    imul ax, 80
    add ax, 8
    mov [IO_BUFFER+4], ax
    imul dx, 56
    add dx, 8
    mov [IO_BUFFER+6], dx
    ret
