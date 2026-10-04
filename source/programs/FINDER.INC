; Finder's window shares GE's event loop and VSH filesystem state.
finder_entries equ 0x3000
finder_indices equ 0x7000

finder_refresh:
    push es
    push ds
    pop es
    mov di, finder_entries
    mov cx, 512
    mov ah, 6
    int 0x60
    pop es
    cmp ax, 512
    jbe .available
    xor ax, ax
.available:
    mov bp, ax
    mov dx, 0x10
.pass:
    mov cx, bp
    mov si, finder_entries
    xor bx, bx
    cmp dx, 0x10
    jne .continue_files
    mov word [finder_selected], 0xFFFF
    mov word [finder_count], 0
.continue_files:
    mov bx, [finder_count]
    shl bx, 1
.scan:
    jcxz .done
    cmp byte [si], 0
    je .done
    cmp byte [si], 0xE5
    je .next
    cmp byte [si], '.'
    je .next
    test byte [si+11], 0x08
    jnz .next
    mov al, [si+11]
    and al, 0x10
    cmp al, dl
    jne .next
    mov [finder_indices+bx], si
    add bx, 2
    inc word [finder_count]
.next:
    add si, 32
    loop .scan
.done:
    test dx, dx
    jz .finished
    xor dx, dx
    jmp .pass
.finished:
    ret

finder_name:
    ; SI points to a raw FAT entry, DI to a 13-byte output buffer.
    push es
    push ds
    pop es
    mov cx, 8
.base:
    lodsb
    cmp al, ' '
    je .skip
    stosb
.skip:
    loop .base
    cmp byte [si], ' '
    je .end
    mov al, '.'
    stosb
    mov cx, 3
.ext:
    lodsb
    cmp al, ' '
    je .ext_skip
    stosb
.ext_skip:
    loop .ext
.end:
    xor al, al
    stosb
    pop es
    ret

draw_finder:
    mov di, 42*320+36
    mov bx, 248
    mov dx, 126
    mov al, 15
    call fill_rect
    mov di, 44*320+38
    mov bx, 244
    mov dx, 14
    mov al, 1
    call fill_rect
    mov di, 58*320+38
    mov bx, 70
    mov dx, 108
    mov al, 7
    call fill_rect
    mov di, 46*320+262
    mov bx, 18
    mov dx, 10
    mov al, 7
    call fill_rect
    mov word [clip_right], 280
    mov word [clip_bottom], 166
    mov dh, 6
    mov dl, 7
    mov bl, 15
    mov si, finder_label
    call print_at
    mov dh, 6
    mov dl, 33
    mov bl, 0
    mov si, terminal_close_text
    call print_at
    mov dh, 9
    mov dl, 6
    mov si, finder_root_text
    call print_at
    mov dh, 11
    mov si, finder_up_text
    call print_at
    mov dh, 13
    mov si, finder_new_text
    call print_at
    mov bp, [finder_first]
    mov dh, 8
.row:
    cmp bp, [finder_count]
    jae .done
    cmp dh, 20
    jae .done
    cmp bp, [finder_selected]
    jne .unselected
    push dx
    mov ax, dx
    shr ax, 8
    shl ax, 3
    mov bx, 320
    mul bx
    add ax, 110
    mov di, ax
    mov bx, 168
    mov dx, 8
    mov al, 7
    call fill_rect
    pop dx
.unselected:
    mov bx, bp
    shl bx, 1
    mov si, [finder_indices+bx]
    push dx
    mov al, [si+11]
    mov [finder_attr], al
    mov di, finder_filename
    call finder_name
    pop dx
    mov dl, 16
    mov bl, 0
    test byte [finder_attr], 0x10
    jz .file
    push dx
    mov al, dh
    xor ah, ah
    shl ax, 3
    mov bx, 320
    mul bx
    add ax, 112
    mov di, ax
    mov bx, 10
    mov dx, 6
    mov al, 14
    call fill_rect
    pop dx
    mov bl, 1
.file:
    mov si, finder_filename
    call print_at
    inc dh
    inc bp
    jmp .row
.done:
    call finder_draw_scrollbar
    call finder_draw_dialog
    mov word [clip_right], 320
    mov word [clip_bottom], 200
    ret

finder_command:
    push es
    push cs
    pop es
    mov di, finder_sink
    mov ah, 4
    int 0x60
    pop es
    ret
finder_sink:
    retf

draw_finder_task_button:
    mov di, 180*320+80
    mov bx, 22
    mov dx, 16
    mov al, 8
    cmp byte [about_open], 0
    je .frame
    mov al, 15
.frame:
    call fill_rect
    mov di, 182*320+82
    mov bx, 9
    mov dx, 12
    mov al, 9
    call fill_rect
    mov di, 182*320+91
    mov al, 15
    call fill_rect
    mov di, 185*320+85
    mov bx, 1
    mov dx, 2
    mov al, 0
    call fill_rect
    mov di, 185*320+96
    call fill_rect
    mov di, 190*320+85
    mov bx, 12
    mov dx, 1
    call fill_rect
    ret

finder_click:
    cmp byte [finder_dialog], 0
    jne finder_dialog_click
    cmp word [cursor_x], 268
    jb .normal
    cmp word [cursor_x], 282
    ja .normal
    cmp word [cursor_y], 64
    jb .normal
    cmp word [cursor_y], 159
    ja .normal
    jmp finder_scroll_click
.normal:
    cmp word [cursor_x], 282
    ja .done
    cmp word [cursor_y], 44
    jb .done
    cmp word [cursor_y], 58
    ja .body
    cmp word [cursor_x], 262
    jb .done
    mov byte [mouse_action], 10
    ret
.body:
    cmp word [cursor_y], 166
    ja .done
    cmp word [cursor_x], 108
    jae .entry
    cmp word [cursor_x], 38
    jb .done
    mov ax, [cursor_y]
    mov si, finder_root_command
    cmp ax, 80
    jb .navigate
    mov si, finder_up_command
    cmp ax, 104
    jb .navigate
    cmp ax, 112
    jb finder_new
    ret
.navigate:
    call finder_command
    mov word [finder_first], 0
    call finder_refresh
.redraw:
    mov byte [mouse_action], 11
    ret
.entry:
    mov ax, [cursor_y]
    cmp ax, 64
    jb .done
    sub ax, 64
    shr ax, 3
    add ax, [finder_first]
    cmp ax, [finder_count]
    jae .done
    cmp ax, [finder_selected]
    je .open_selected
    mov [finder_selected], ax
    jmp .redraw
.open_selected:
    shl ax, 1
    mov bx, ax
    mov si, [finder_indices+bx]
    mov al, [si+11]
    mov [finder_attr], al
    mov di, finder_filename
    call finder_name
    mov si, finder_filename
    mov di, terminal_buffer+5
    test byte [finder_attr], 0x10
    jz .text_file
    mov word [terminal_buffer], 'cd'
    mov byte [terminal_buffer+2], ' '
    mov di, terminal_buffer+3
    call .copy_name
    mov si, terminal_buffer
    jmp .navigate
.text_file:
    ; Preview text/configuration files; executing binaries needs a launcher.
    mov bx, [finder_indices+bx]
    cmp word [bx+8], 'VG'
    je .done
    mov dword [terminal_buffer], 'type'
    mov byte [terminal_buffer+4], ' '
    call .copy_name
    mov byte [mouse_action], 12
.done:
    ret
.copy_name:
    push es
    push ds
    pop es
    call text_copy
    pop es
    ret

finder_open: db 0
finder_count: dw 0
finder_first: dw 0
finder_attr: db 0
finder_filename: times 13 db 0
finder_root_text: db 'Root',0
finder_up_text: db 'Up',0
finder_prev_text: db 'Prev',0
finder_next_text: db 'Next',0
finder_root_command: db 'cd ',92,0
finder_up_command: db 'cd ..',0

; Modal input is handled by the normal GE loop, never in an interrupt.
finder_new:
    mov byte [finder_dialog], 1
    mov byte [finder_input], 0
    mov byte [finder_input_len], 0
    jmp finder_redraw
finder_context:
    cmp byte [finder_dialog], 0
    jne finder_cancel
    cmp word [cursor_x], 108
    jb .menu
    cmp word [cursor_x], 282
    ja .done
    cmp word [cursor_y], 166
    ja .done
    mov ax, [cursor_y]
    sub ax, 64
    jc .menu
    shr ax, 3
    add ax, [finder_first]
    cmp ax, [finder_count]
    jae .menu
    mov [finder_selected], ax
.menu:
    mov byte [finder_dialog], 3
    jmp finder_redraw
.done:
    ret
finder_delete:
    cmp word [finder_selected], 0xFFFF
    je finder_cancel
    mov bx, [finder_selected]
    shl bx, 1
    mov si, [finder_indices+bx]
    mov di, finder_filename
    call finder_name
    mov byte [finder_dialog], 2
    jmp finder_redraw
finder_cancel:
    mov byte [finder_dialog], 0
finder_redraw:
    mov byte [mouse_action], 11
    ret
finder_dialog_click:
    cmp word [cursor_y], 72
    jb finder_cancel
    cmp word [cursor_y], 128
    ja finder_cancel
    cmp word [cursor_x], 80
    jb finder_cancel
    cmp word [cursor_x], 264
    ja finder_cancel
    cmp byte [finder_dialog], 3
    jne .confirm
    cmp word [cursor_x], 184
    ja finder_cancel
    cmp word [cursor_y], 96
    jb finder_new
    jmp finder_delete
.confirm:
    cmp word [cursor_y], 104
    jb .done
    cmp word [cursor_x], 176
    jae finder_cancel
    jmp finder_submit
.done:
    ret
finder_key:
    cmp ah, 1
    jne .key
    cmp byte [finder_dialog], 0
    jne finder_cancel
    mov byte [mouse_action], 10
    ret
.key:
    cmp byte [finder_dialog], 0
    jne .dialog_key
    cmp ah, 0x3F
    jne .dialog_key
    mov word [finder_first], 0
    call finder_refresh
    jmp finder_redraw
.dialog_key:
    cmp byte [finder_dialog], 1
    je .input
    cmp byte [finder_dialog], 2
    je .confirmation
    cmp ah, 0x53
    je finder_delete
    cmp al, 'n'
    je finder_new
    cmp al, 'N'
    je finder_new
    cmp ah, 0x1C
    jne .done
    mov ax, [finder_selected]
    cmp ax, 0xFFFF
    je .done
    sub ax, [finder_first]
    shl ax, 3
    add ax, 64
    mov [cursor_y], ax
    mov word [cursor_x], 120
    jmp finder_click
.confirmation:
    cmp al, 'y'
    je finder_submit
    cmp al, 'Y'
    je finder_submit
    cmp al, 13
    je finder_submit
    jmp finder_cancel
.input:
    cmp al, 13
    je finder_submit
    xor bx, bx
    mov bl, [finder_input_len]
    cmp al, 8
    jne .character
    test bx, bx
    jz .done
    dec bx
    jmp .terminate
.character:
    cmp bx, 8
    jae .done
    cmp al, 'a'
    jb .valid
    cmp al, 'z'
    ja .valid
    sub al, 32
.valid:
    cmp al, 'A'
    jb .digit
    cmp al, 'Z'
    jbe .store
.digit:
    cmp al, '0'
    jb .underscore
    cmp al, '9'
    jbe .store
.underscore:
    cmp al, '_'
    jne .done
.store:
    mov [finder_input+bx], al
    inc bx
.terminate:
    mov byte [finder_input+bx], 0
    mov [finder_input_len], bl
    jmp finder_redraw
.done:
    ret
finder_submit:
    cmp byte [finder_dialog], 1
    jne .delete
    cmp byte [finder_input_len], 0
    je .done
    mov si, finder_mkdir_command
    mov di, terminal_buffer
    call finder_copy
    mov si, finder_input
    mov di, terminal_buffer+11
    jmp .name
.delete:
    mov bx, [finder_selected]
    cmp bx, [finder_count]
    jae .done
    shl bx, 1
    mov si, [finder_indices+bx]
    mov di, finder_filename
    call finder_name
    mov si, finder_del_command
    mov di, terminal_buffer
    call finder_copy
    mov si, finder_filename
    mov di, terminal_buffer+9
.name:
    call finder_copy
    mov byte [finder_dialog], 0
    mov byte [mouse_action], 12
.done:
    ret
finder_copy:
    push es
    push ds
    pop es
    call text_copy
    pop es
    ret
finder_draw_dialog:
    cmp byte [finder_dialog], 0
    je .done
    mov bx, 184
    mov word [clip_right], 264
    cmp byte [finder_dialog], 3
    jne .width
    mov bx, 104
    mov word [clip_right], 182
.width:
    push bx
    mov di, 72*320+80
    mov dx, 56
    mov al, 0
    call fill_rect
    pop bx
    sub bx, 2
    mov di, 73*320+81
    mov dx, 54
    mov al, 7
    call fill_rect
    mov dh, 10
    mov dl, 11
    mov bl, 0
    mov si, finder_delete_text
    cmp byte [finder_dialog], 2
    je .title
    mov si, finder_new_text
.title:
    call print_at
    mov dh, 12
    mov dl, 11
    mov si, finder_input
    cmp byte [finder_dialog], 1
    je .body
    mov si, finder_del_text
    cmp byte [finder_dialog], 3
    je .body
    mov si, finder_confirm_text
.body:
    call print_at
    cmp byte [finder_dialog], 2
    jne .hint
    mov dh, 13
    mov dl, 11
    mov si, finder_filename
    call print_at
.hint:
    mov dh, 14
    mov dl, 11
    mov si, finder_dialog_hint
    cmp byte [finder_dialog], 3
    jne .print_hint
    mov si, finder_context_hint
.print_hint:
    call print_at
.done:
    ret
finder_selected: dw 0xFFFF
finder_dialog: db 0
finder_input_len: db 0
finder_input: times 9 db 0
finder_new_text: db 'New',0
finder_delete_text: db 'Delete selected?',0
finder_del_text: db 'Delete',0
finder_confirm_text: db 'Enter/Y: confirm',0
finder_dialog_hint: db 'OK         Cancel',0
finder_mkdir_command: db 'sudo mkdir ',0
finder_del_command: db 'sudo del ',0

finder_context_hint: db 'Esc: cancel',0

; Scroll position is an entry offset, not a page number.
finder_draw_scrollbar:
    mov di, 64*320+270
    mov bx, 10
    mov dx, 96
    mov al, 8
    call fill_rect
    mov ax, 96
    cmp word [finder_count], 12
    jbe .size
    mov ax, 1152
    xor dx, dx
    div word [finder_count]
    cmp ax, 8
    jae .size
    mov ax, 8
.size:
    mov [finder_thumb_size], ax
    mov bx, 96
    sub bx, ax
    mov [finder_track_range], bx
    xor ax, ax
    test bx, bx
    jz .position
    mov ax, [finder_first]
    mul bx
    mov bx, [finder_count]
    sub bx, 12
    div bx
.position:
    add ax, 64
    mov [finder_thumb_top], ax
    mov bx, 320
    mul bx
    add ax, 271
    mov di, ax
    mov bx, 8
    mov dx, [finder_thumb_size]
    mov al, 15
    call fill_rect
    ret
finder_scroll_click:
    cmp word [finder_count], 12
    jbe .done
    mov byte [finder_dragging], 1
    mov ax, [cursor_y]
    sub ax, [finder_thumb_top]
    jc .outside
    cmp ax, [finder_thumb_size]
    jb .offset
.outside:
    mov ax, [finder_thumb_size]
    shr ax, 1
.offset:
    mov [finder_drag_offset], ax
    jmp finder_scroll_drag
.done:
    ret
finder_scroll_drag:
    cmp byte [finder_dragging], 1
    jne .done
    cmp byte [finder_open], 1
    jne .done
    mov ax, [cursor_y]
    sub ax, 64
    sub ax, [finder_drag_offset]
    jns .positive
    xor ax, ax
.positive:
    cmp ax, [finder_track_range]
    jbe .bounded
    mov ax, [finder_track_range]
.bounded:
    mov bx, [finder_count]
    sub bx, 12
    mul bx
    mov bx, [finder_track_range]
    test bx, bx
    jz .done
    div bx
    cmp ax, [finder_first]
    je .done
    mov [finder_first], ax
    mov byte [mouse_action], 11
.done:
    ret
finder_dragging: db 0
finder_drag_offset: dw 0
finder_thumb_size: dw 96
finder_thumb_top: dw 64
finder_track_range: dw 0
