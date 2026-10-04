; GUI paths are absolute FAT16 8.3 paths. Shell state is restored by each API.
api:
    push es
    push cs
    pop es
    int 0x60
    pop es
    ret
copy_string:
    push es
    push ds
    pop es
    call text_copy
    pop es
    ret
append_string:
    cmp byte [di], 0
    je copy_string
    inc di
    jmp append_string
; SI directory, filename in file_name -> io_path.
make_path:
    mov di, io_path
    call copy_string
    mov di, io_path
.end:
    cmp byte [di], 0
    je .slash
    inc di
    jmp .end
.slash:
    mov ax, di
    sub ax, io_path
    xor cx, cx
    mov si, file_name
.name_length:
    cmp byte [si], 0
    je .bound
    inc si
    inc cx
    jmp .name_length
.bound:
    add ax, cx
    cmp byte [di-1], 92
    je .length_ok
    inc ax
.length_ok:
    cmp ax, 63
    jbe .append
    mov byte [io_path], 0
    stc
    ret
.append:
    cmp byte [di-1], 92
    je .name
    mov byte [di], 92
    inc di
.name:
    mov si, file_name
    call copy_string
    ret
status_result:
    cmp ax, 0xFFFF
    jne .ok
    mov byte [dialog], 9
    mov byte [dirty], 1
    ret
.ok:
    mov byte [dialog], 0
    call desktop_refresh
    call finder_refresh
    mov byte [dirty], 1
    ret

finder_refresh:
    mov si, finder_path
    mov di, DIR_BUFFER
    mov cx, 512
    mov ah, 14
    call api
    cmp ax, 512
    jbe .valid
    xor ax, ax
.valid:
    mov bp, ax
    mov word [finder_count], 0
    mov word [finder_selected], 0xFFFF
    mov dx, 0x10
.pass:
    mov cx, bp
    mov si, DIR_BUFFER
    mov bx, [finder_count]
    shl bx, 1
.scan:
    jcxz .end_pass
    cmp byte [si], 0
    je .end_pass
    cmp byte [si], 0xE5
    je .next
    cmp byte [si], '.'
    je .next
    test byte [si+11], 8
    jnz .next
    mov al, [si+11]
    and al, 0x10
    cmp al, dl
    jne .next
    mov [DIR_INDEX+bx], si
    add bx, 2
    inc word [finder_count]
.next:
    add si, 32
    loop .scan
.end_pass:
    test dx, dx
    jz .done
    xor dx, dx
    jmp .pass
.done:
    mov word [finder_first], 0
    ret
fat_name:
    push es
    push ds
    pop es
    mov di, file_name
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
    je .skip_ext
    stosb
.skip_ext:
    loop .ext
.end:
    mov byte [di], 0
    pop es
    ret
finder_layout:
    mov ax, [win_x]
    add ax, 72
    mov [list_x], ax
    mov ax, [win_y]
    add ax, 32
    mov [list_y], ax
    mov ax, [win_h]
    sub ax, 40
    shr ax, 3
    mov [list_rows], ax
    mov bx, [finder_count]
    sub bx, ax
    jnc .max_first
    xor bx, bx
.max_first:
    cmp [finder_first], bx
    jbe .first_ok
    mov [finder_first], bx
.first_ok:
    mov ax, [win_x]
    add ax, [win_w]
    sub ax, 16
    mov [scroll_x], ax
    ret
draw_finder:
    call finder_layout
    mov ax, [win_x]
    add ax, 8
    mov dx, [win_y]
    add dx, 24
    mov bl, 0
    mov si, root_text
    call label
    add dx, 16
    mov si, up_text
    call label
    add dx, 16
    mov si, create_text
    call label
    mov ax, [win_x]
    add ax, 68
    mov cx, [win_y]
    add cx, 24
    mov bx, [win_w]
    sub bx, 88
    mov dx, [win_h]
    sub dx, 32
    mov si, 15
    call rect
    mov ax, [scroll_x]
    mov [clip_right], ax
    mov ax, [list_x]
    mov dx, [win_y]
    add dx, 24
    mov bl, 0
    mov si, finder_path
    call label
    mov bp, [finder_first]
    mov word [list_draw_row], 0
.row:
    cmp bp, [finder_count]
    jae .scroll
    mov ax, [list_draw_row]
    cmp ax, [list_rows]
    jae .scroll
    shl ax, 3
    add ax, [list_y]
    mov [list_draw_y], ax
    cmp bp, [finder_selected]
    jne .name
    mov cx, ax
    mov ax, [list_x]
    mov bx, [scroll_x]
    sub bx, ax
    mov dx, 8
    mov si, 7
    call rect
.name:
    mov bx, bp
    shl bx, 1
    mov si, [DIR_INDEX+bx]
    mov al, [si+11]
    mov [file_attr], al
    call fat_name
    mov ax, [list_x]
    mov dx, [list_draw_y]
    mov bl, 0
    test byte [file_attr], 0x10
    jz .file
    push dx
    mov cx, dx
    mov bx, 8
    mov dx, 6
    mov si, 14
    call rect
    pop dx
    mov bl, 1
.file:
    add ax, 16
    mov si, file_name
    call label
    inc bp
    inc word [list_draw_row]
    jmp .row
.scroll:
    mov word [clip_right], 320
    mov ax, [scroll_x]
    mov cx, [list_y]
    mov bx, 10
    mov dx, [list_rows]
    shl dx, 3
    mov [scroll_height], dx
    mov si, 8
    call rect
    mov ax, [scroll_height]
    mov bx, [finder_count]
    cmp bx, [list_rows]
    jbe .thumb
    mul word [list_rows]
    div bx
    cmp ax, 8
    jae .thumb
    mov ax, 8
.thumb:
    mov [thumb_h], ax
    mov bx, [scroll_height]
    sub bx, ax
    mov [scroll_range], bx
    xor ax, ax
    test bx, bx
    jz .top
    mov ax, [finder_first]
    mul bx
    mov bx, [finder_count]
    sub bx, [list_rows]
    div bx
.top:
    add ax, [list_y]
    mov [thumb_y], ax
    mov cx, ax
    mov ax, [scroll_x]
    inc ax
    mov bx, 8
    mov dx, [thumb_h]
    mov si, 15
    call rect
    ret
finder_select_mouse:
    call finder_layout
    mov ax, [cursor_x]
    cmp ax, [list_x]
    jb .done
    cmp ax, [scroll_x]
    jae .done
    mov ax, [cursor_y]
    sub ax, [list_y]
    jc .done
    shr ax, 3
    cmp ax, [list_rows]
    jae .done
    add ax, [finder_first]
    cmp ax, [finder_count]
    jae .done
    mov [finder_selected], ax
.done:
    ret
finder_click:
    call finder_layout
    mov ax, [cursor_x]
    cmp ax, [scroll_x]
    jb .sidebar
    mov ax, [cursor_y]
    cmp ax, [list_y]
    jb .done
    mov dx, [list_y]
    add dx, [scroll_height]
    cmp ax, dx
    jae .done
    mov byte [drag_mode], 4
    sub ax, [thumb_y]
    jc .outside
    cmp ax, [thumb_h]
    jb .offset
.outside:
    mov ax, [thumb_h]
    shr ax, 1
.offset:
    mov [scroll_offset], ax
    jmp finder_scroll_drag
.sidebar:
    cmp ax, [list_x]
    jae .entry
    mov ax, [cursor_y]
    sub ax, [win_y]
    cmp ax, 24
    jb .done
    cmp ax, 40
    jb .root
    cmp ax, 56
    jb .up
    cmp ax, 72
    jae .done
    mov byte [create_on_desktop], 0
    mov byte [dialog], 1
    ret
.root:
    mov word [finder_path], 92
    call finder_refresh
    ret
.up:
    mov si, finder_path
    call path_parent_gui
    call finder_refresh
    ret
.entry:
    mov ax, [finder_selected]
    mov [old_selection], ax
    call finder_select_mouse
    mov ax, [finder_selected]
    cmp ax, [old_selection]
    je finder_open_selected
.done:
    ret
finder_scroll_drag:
    mov al, 1
    call set_window_context
    call finder_layout
    mov ax, [cursor_y]
    sub ax, [list_y]
    sub ax, [scroll_offset]
    jns .positive
    xor ax, ax
.positive:
    cmp ax, [scroll_range]
    jbe .bounded
    mov ax, [scroll_range]
.bounded:
    mov bx, [finder_count]
    sub bx, [list_rows]
    jbe .done
    mul bx
    mov bx, [scroll_range]
    test bx, bx
    jz .done
    div bx
    mov [finder_first], ax
.done:
    ret
finder_key:
    cmp ah, 0x3F
    je finder_refresh
    cmp ah, 0x53
    je finder_delete
    cmp al, 'n'
    je .create
    cmp al, 'N'
    je .create
    cmp al, 13
    je finder_open_selected
    ret
.create:
    mov byte [create_on_desktop], 0
    mov byte [dialog], 1
    mov byte [dirty], 1
    ret
finder_selected_name:
    mov bx, [finder_selected]
    cmp bx, [finder_count]
    jae .bad
    shl bx, 1
    mov si, [DIR_INDEX+bx]
    mov al, [si+11]
    mov [file_attr], al
    call fat_name
    mov si, finder_path
    call make_path
    clc
    ret
.bad:
    stc
    ret
finder_open_selected:
    call finder_selected_name
    jc .done
    test byte [file_attr], 0x10
    jz .file
    mov si, io_path
    mov di, finder_path
    call copy_string
    call finder_refresh
    jmp .dirty
.file:
    mov si, io_path
    call open_path
.dirty:
    mov byte [dirty], 1
.done:
    ret
finder_delete:
    call finder_selected_name
    jc .done
    mov byte [dialog], 5
    mov byte [dirty], 1
.done:
    ret
path_parent_gui:
    mov di, si
.end:
    cmp byte [di], 0
    je .back
    inc di
    jmp .end
.back:
    cmp di, si
    je .root
    dec di
    cmp byte [di], 92
    jne .back
    cmp di, si
    je .root
    mov byte [di], 0
    ret
.root:
    mov byte [si], 92
    mov byte [si+1], 0
    ret

; Opening text goes to the graphical editor; .LNK stores an absolute target.
open_path:
    mov di, open_target
    call copy_string
    mov si, open_target
    cmp byte [si], '@'
    je open_builtin
    call try_open_directory
    jc .done
    mov di, open_target
.extension:
    cmp byte [di], 0
    je .type
    inc di
    jmp .extension
.type:
    sub di, 4
    cmp dword [di], '.LNK'
    jne .binary
    mov si, open_target
    mov di, IO_BUFFER
    mov cx, 72
    mov ah, 8
    call api
    cmp ax, 8
    jb .done
    cmp ax, 0xFFFF
    je .done
    cmp dword [IO_BUFFER], 'VGL1'
    jne .done
    mov byte [IO_BUFFER+71], 0
    mov si, IO_BUFFER+8
    mov di, open_target
    call copy_string
    mov si, open_target
    cmp byte [si], '@'
    je open_builtin
    call try_open_directory
    jc .done
    mov si, open_target
    ; One level only: malformed/cyclic shortcuts cannot recurse forever.
    mov di, si
.find_ext:
    cmp byte [di], 0
    je .target_type
    inc di
    jmp .find_ext
.target_type:
    sub di, 4
    cmp dword [di], '.LNK'
    je .done
.binary:
    cmp word [di+1], 'VG'
    jne .text
    mov al, 2
    call open_app
    mov si, open_target
    push es
    push cs
    pop es
    mov di, console_callback
    mov ah, 15
    int 0x60
    pop es
    mov byte [dirty], 1
    ret
.text:
    mov si, open_target
    mov di, pending_edit_path
    call copy_string
    call editor_request
.done:
    ret
try_open_directory:
    mov si, open_target
    mov di, DIR_BUFFER
    mov cx, 512
    mov ah, 14
    call api
    cmp ax, 0xFFFF
    je .file
    mov si, open_target
    mov di, finder_path
    call copy_string
    call finder_refresh
    mov al, 1
    call open_app
    stc
    ret
.file:
    clc
    ret
open_builtin:
    mov al, 1
    cmp byte [si+1], 'F'
    je open_app
    mov al, 2
    cmp byte [si+1], 'T'
    je open_app
    mov al, 3
    cmp byte [si+1], 'E'
    je .edit
    ret
.edit:
    cmp byte [windows+2*W_SIZE+W_OPEN], 1
    je open_app
    mov si, default_edit_path
    mov di, edit_path
    call copy_string
    mov si, edit_path
    mov di, EDIT_BUFFER
    mov cx, 8192
    mov ah, 8
    call api
    cmp ax, 0xFFFF
    jne .edit_length
    xor ax, ax
.edit_length:
    mov [edit_len], ax
    mov word [edit_cursor], 0
    mov word [edit_view], 0
    mov byte [edit_dirty], 0
    mov al, 3
    call open_app
    ret

; Terminal uses the real VSH dispatcher and persistent character cells.
draw_terminal:
    mov ax, [win_x]
    add ax, 8
    mov cx, [win_y]
    add cx, 24
    mov bx, [win_w]
    sub bx, 16
    mov dx, [win_h]
    sub dx, 32
    mov si, 0
    call rect
    mov ax, bx
    shr ax, 3
    cmp ax, [console_cols]
    je .same_width
    call console_reflow
.same_width:
    mov [console_cols], ax
    mov ax, dx
    shr ax, 3
    mov [console_rows], ax
    mov ax, [console_row]
    inc ax
    sub ax, [console_rows]
    jns .start
    xor ax, ax
.start:
    mov [console_view], ax
    mov bp, ax
    mov word [console_draw_row], 0
.row:
    cmp bp, 16
    jae .input_cursor
    mov ax, [console_draw_row]
    cmp ax, [console_rows]
    jae .input_cursor
    mov bx, 76
    mov ax, bp
    mul bx
    mov si, console_cells
    add si, ax
    xor cx, cx
.col:
    cmp cx, [console_cols]
    jae .next_row
    mov al, [si]
    mov [char_text], al
    mov bl, [si+1]
    mov ax, cx
    shl ax, 3
    add ax, [win_x]
    add ax, 8
    mov dx, [console_draw_row]
    shl dx, 3
    add dx, [win_y]
    add dx, 24
    push si
    mov si, char_text
    call label
    pop si
    add si, 2
    inc cx
    jmp .col
.next_row:
    inc bp
    inc word [console_draw_row]
    jmp .row
.input_cursor:
    mov ax, [console_col]
    cmp ax, [console_cols]
    jae .done
    shl ax, 3
    add ax, [win_x]
    add ax, 8
    mov cx, [console_row]
    sub cx, [console_view]
    shl cx, 3
    add cx, [win_y]
    add cx, 30
    mov bx, 8
    mov dx, 1
    mov si, 15
    call rect
.done:
    ret
console_reflow:
    pusha
    mov [reflow_new_cols], ax
    mov ax, [console_cols]
    mov [reflow_old_cols], ax
    mov ax, [console_row]
    mov [reflow_last_row], ax
    mov ax, [console_col]
    mov [reflow_last_col], ax
    push es
    push ds
    pop es
    mov si, console_cells
    mov di, IO_BUFFER
    mov cx, 608
    rep movsw
    pop es
    mov ax, [reflow_new_cols]
    mov [console_cols], ax
    mov al, 12
    call console_putc
    xor bp, bp
.row:
    cmp bp, [reflow_last_row]
    ja .done
    mov ax, bp
    mov bx, 76
    mul bx
    mov si, IO_BUFFER
    add si, ax
    mov cx, [reflow_old_cols]
    cmp bp, [reflow_last_row]
    jne .trim
    mov cx, [reflow_last_col]
    jmp .emit
.trim:
    test cx, cx
    jz .emit
    mov bx, cx
    dec bx
    shl bx, 1
    cmp byte [si+bx], ' '
    jne .emit
    dec cx
    jmp .trim
.emit:
    jcxz .next
    mov al, [si]
    mov bl, [si+1]
    call console_putc
    add si, 2
    loop .emit
.next:
    cmp bp, [reflow_last_row]
    je .done
    cmp word [console_col], 0
    je .advance
    mov al, 13
    call console_putc
    mov al, 10
    call console_putc
.advance:
    inc bp
    jmp .row
.done:
    popa
    ret
reflow_new_cols: dw 38
reflow_old_cols: dw 38
reflow_last_row: dw 0
reflow_last_col: dw 0
console_callback:
    pushf
    pushad
    push ds
    push es
    push cs
    pop ds
    cmp al, 30
    jne .character
    mov ax, 0xA000
    mov es, ax
    call redraw
    jmp .done
.character:
    call console_putc
.done:
    pop es
    pop ds
    popad
    popf
    retf
console_putc:
    pusha
    cmp al, 12
    je .clear
    cmp al, 13
    je .cr
    cmp al, 10
    je .lf
    cmp al, 8
    je .bs
    cmp al, 32
    jb .done
    mov [console_char], ax
    mov ax, [console_row]
    mov di, 76
    mul di
    mov di, [console_col]
    shl di, 1
    add di, ax
    add di, console_cells
    mov ax, [console_char]
    mov [di], al
    mov [di+1], bl
    inc word [console_col]
    mov ax, [console_col]
    cmp ax, [console_cols]
    jb .done
    mov word [console_col], 0
    jmp .lf
.cr:
    mov word [console_col], 0
    jmp .done
.lf:
    inc word [console_row]
    cmp word [console_row], 16
    jb .done
    push es
    push ds
    pop es
    mov si, console_cells+76
    mov di, console_cells
    mov cx, 15*38
    rep movsw
    mov ax, 0x0720
    mov cx, 38
    rep stosw
    pop es
    mov word [console_row], 15
    jmp .done
.bs:
    cmp word [console_col], 0
    je .done
    dec word [console_col]
    jmp .done
.clear:
    push es
    push ds
    pop es
    mov di, console_cells
    mov ax, 0x0720
    mov cx, 16*38
    rep stosw
    pop es
    mov word [console_row], 0
    mov word [console_col], 0
.done:
    mov byte [dirty], 1
    popa
    ret
terminal_execute:
    mov si, terminal_input
    push es
    push cs
    pop es
    mov di, console_callback
    mov ah, 4
    int 0x60
    pop es
    mov word [terminal_length], 0
    mov byte [terminal_input], 0
    ret
terminal_key:
    cmp al, 13
    je .run
    cmp al, 8
    je .erase
    cmp ah, 0x48
    je .history
    cmp al, 32
    jb .done
    cmp word [terminal_length], 63
    jae .done
    mov bx, [terminal_length]
    mov [terminal_input+bx], al
    inc bx
    mov word [terminal_length], bx
    mov byte [terminal_input+bx], 0
    mov bl, 15
    call console_putc
    ret
.erase:
    cmp word [terminal_length], 0
    je .done
    dec word [terminal_length]
    mov bx, [terminal_length]
    mov byte [terminal_input+bx], 0
    mov al, 8
    call console_putc
    mov al, ' '
    call console_putc
    mov al, 8
    call console_putc
    ret
.history:
    cmp word [terminal_length], 0
    je .copy_history
    call .erase
    jmp .history
.copy_history:
    mov si, terminal_last
    mov di, terminal_input
    call copy_string
    mov [terminal_length], ax
    mov si, terminal_input
.echo:
    lodsb
    test al, al
    jz .done
    mov bl, 15
    call console_putc
    jmp .echo
.run:
    mov si, terminal_input
    mov di, textmode_command
    call text_equal
    jc request_exit
    mov si, terminal_input
    mov di, exit_command
    call text_equal
    jnc .dispatch
    mov ah, 19
    int 0x60
    test ax, ax
    jz .close
.dispatch:
    mov si, terminal_input
    mov di, terminal_last
    call copy_string
    mov al, 13
    call console_putc
    mov al, 10
    call console_putc
    call terminal_execute
.done:
    ret
.close:
    mov al, 2
    call close_app
    ret

; The existing EDIT.VGE launcher requests this graphical editor via AH5.
editor_callback:
    pushf
    pushad
    push ds
    push es
    push cs
    pop es
    mov di, pending_edit_path
    mov cx, 50
.path:
    mov al, [bx]
    inc bx
    cmp al, '>'
    je .filename
    stosb
    loop .path
.filename:
    cmp byte es:[di-1], 92
    je .name
    mov al, 92
    stosb
.name:
    mov cx, 12
.copy:
    lodsb
    stosb
    test al, al
    jz .copied
    loop .copy
    mov byte es:[di], 0
.copied:
    mov byte [cs:editor_pending], 1
    pop es
    pop ds
    popad
    popf
    retf
editor_request:
    cmp byte [edit_dirty], 0
    je .load
    mov byte [editor_replace], 1
    mov byte [dialog], 8
    mov byte [dirty], 1
    ret
.load:
    mov byte [editor_replace], 0
    mov si, pending_edit_path
    mov di, edit_path
    call copy_string
    jmp editor_load
editor_load:
    mov si, edit_path
    mov di, EDIT_BUFFER
    mov cx, 8192
    mov ah, 8
    call api
    cmp ax, 0xFFFF
    jne .loaded
    mov byte [dialog], 9
    mov byte [dirty], 1
    ret
.loaded:
    mov [edit_len], ax
    mov word [edit_cursor], 0
    mov word [edit_view], 0
    mov byte [edit_dirty], 0
    mov al, 3
    call open_app
    ret
editor_save:
    mov si, edit_path
    mov di, EDIT_BUFFER
    mov cx, [edit_len]
    mov ah, 9
    call api
    cmp ax, 0xFFFF
    je .error
    mov byte [edit_dirty], 0
    call desktop_refresh
    call finder_refresh
    ret
.error:
    mov byte [dialog], 9
    ret
editor_key:
    cmp al, 24
    jne .key
    mov al, 3
    call close_app
    ret
.key:
    cmp al, 19
    je editor_save
    cmp ah, 0x4B
    je .left
    cmp ah, 0x4D
    je .right
    cmp ah, 0x47
    je .home
    cmp ah, 0x4F
    je .end
    cmp ah, 0x48
    je .up
    cmp ah, 0x50
    je .down
    cmp ah, 0x53
    je .delete
    cmp al, 8
    je .backspace
    cmp al, 13
    je .insert
    cmp al, 32
    jb .done
    cmp al, 126
    ja .done
.insert:
    cmp word [edit_len], 8191
    jae .done
    cmp al, 13
    jne .character
    mov al, 10
.character:
    mov [edit_char], al
    mov bx, [edit_len]
    mov dx, [edit_cursor]
.shift:
    cmp bx, dx
    jbe .store
    mov al, [EDIT_BUFFER+bx-1]
    mov [EDIT_BUFFER+bx], al
    dec bx
    jmp .shift
.store:
    mov al, [edit_char]
    mov [EDIT_BUFFER+bx], al
    inc word [edit_len]
    inc word [edit_cursor]
    mov byte [edit_dirty], 1
    jmp .done
.backspace:
    cmp word [edit_cursor], 0
    je .done
    dec word [edit_cursor]
.delete:
    mov bx, [edit_cursor]
    cmp bx, [edit_len]
    jae .done
.shift_left:
    mov al, [EDIT_BUFFER+bx+1]
    mov [EDIT_BUFFER+bx], al
    inc bx
    cmp bx, [edit_len]
    jb .shift_left
    dec word [edit_len]
    mov byte [edit_dirty], 1
    jmp .done
.left:
    cmp word [edit_cursor], 0
    je .done
    dec word [edit_cursor]
    jmp .done
.right:
    mov ax, [edit_cursor]
    cmp ax, [edit_len]
    jae .done
    inc word [edit_cursor]
    jmp .done
.home:
    test byte [key_flags], 4
    jnz .document_home
    call editor_cursor_coordinates
    mov ax, [edit_visual_row]
    mov [edit_click_row], ax
    mov word [edit_click_col], 0
    call editor_seek
    jmp .done
.document_home:
    mov word [edit_cursor], 0
    jmp .done
.end:
    test byte [key_flags], 4
    jnz .document_end
    call editor_cursor_coordinates
    mov ax, [edit_visual_row]
    mov [edit_click_row], ax
    mov word [edit_click_col], 0xFFFF
    call editor_seek
    jmp .done
.document_end:
    mov ax, [edit_len]
    mov [edit_cursor], ax
    jmp .done
.up:
    call editor_cursor_coordinates
    mov ax, [edit_visual_row]
    test ax, ax
    jz .done
    dec ax
    jmp .seek
.down:
    call editor_cursor_coordinates
    mov ax, [edit_visual_row]
    inc ax
.seek:
    mov [edit_click_row], ax
    mov ax, [edit_visual_col]
    mov [edit_click_col], ax
    call editor_seek
.done:
    mov byte [dirty], 1
    ret
; Visual lines wrap at the client width; edit_view follows the insertion cursor.
draw_editor:
    mov ax, [win_x]
    add ax, 8
    mov dx, [win_y]
    add dx, 24
    mov bl, 0
    mov si, save_text
    call label
    add ax, 48
    mov si, edit_path
    call label
    mov ax, [win_x]
    add ax, 8
    mov cx, [win_y]
    add cx, 40
    mov bx, [win_w]
    sub bx, 16
    mov dx, [win_h]
    sub dx, 48
    mov si, 15
    call rect
    shr bx, 3
    mov [edit_cols], bx
    shr dx, 3
    mov [edit_rows], dx
    call editor_cursor_coordinates
    mov ax, [edit_visual_row]
    cmp ax, [edit_view]
    jae .below_top
    mov [edit_view], ax
.below_top:
    mov dx, [edit_view]
    add dx, [edit_rows]
    cmp ax, dx
    jb .paint
    sub ax, [edit_rows]
    inc ax
    mov [edit_view], ax
.paint:
    xor bp, bp
    xor cx, cx
    xor di, di
.scan:
    cmp bp, [edit_len]
    jae .cursor
    mov al, [EDIT_BUFFER+bp]
    cmp al, 13
    je .advance
    cmp al, 10
    je .newline
    mov [char_text], al
    cmp di, [edit_view]
    jb .column
    mov dx, di
    sub dx, [edit_view]
    cmp dx, [edit_rows]
    jae .cursor
    shl dx, 3
    add dx, [win_y]
    add dx, 40
    mov ax, cx
    shl ax, 3
    add ax, [win_x]
    add ax, 8
    mov si, char_text
    mov bl, 0
    call label
.column:
    inc cx
    cmp cx, [edit_cols]
    jb .advance
.newline:
    xor cx, cx
    inc di
.advance:
    inc bp
    jmp .scan
.cursor:
    mov ax, [edit_visual_col]
    shl ax, 3
    add ax, [win_x]
    add ax, 8
    mov cx, [edit_visual_row]
    sub cx, [edit_view]
    shl cx, 3
    add cx, [win_y]
    add cx, 46
    mov bx, 8
    mov dx, 1
    mov si, 0
    call rect
    ret
editor_cursor_coordinates:
    xor bx, bx
    xor dx, dx
    xor cx, cx
.scan:
    cmp bx, [edit_cursor]
    jae .done
    mov al, [EDIT_BUFFER+bx]
    inc bx
    cmp al, 13
    je .scan
    cmp al, 10
    je .line
    inc cx
    cmp cx, [edit_cols]
    jb .scan
.line:
    xor cx, cx
    inc dx
    jmp .scan
.done:
    mov [edit_visual_row], dx
    mov [edit_visual_col], cx
    ret
editor_click:
    mov ax, [cursor_y]
    sub ax, [win_y]
    cmp ax, 40
    jae .position
    mov ax, [cursor_x]
    sub ax, [win_x]
    cmp ax, 48
    jb editor_save
    ret
.position:
    sub ax, 40
    shr ax, 3
    add ax, [edit_view]
    mov [edit_click_row], ax
    mov ax, [cursor_x]
    sub ax, [win_x]
    sub ax, 8
    jc .done
    shr ax, 3
    mov [edit_click_col], ax
    jmp editor_seek
.done:
    ret
editor_seek:
    xor bx, bx
    xor dx, dx
    xor cx, cx
.scan:
    cmp bx, [edit_len]
    jae .found
    cmp dx, [edit_click_row]
    jne .next
    cmp cx, [edit_click_col]
    jae .found
    cmp byte [EDIT_BUFFER+bx], 10
    je .found
    cmp cx, [edit_cols]
    jae .found
.next:
    mov al, [EDIT_BUFFER+bx]
    inc bx
    cmp al, 13
    je .scan
    cmp al, 10
    je .line
    inc cx
    cmp cx, [edit_cols]
    jb .scan
.line:
    xor cx, cx
    inc dx
    jmp .scan
.found:
    mov [edit_cursor], bx
.done:
    ret

%include "programs/GUI_DESKTOP.INC"
%include "programs/GUI_DIALOG.INC"

finder_path: db 92,0
    times 62 db 0
finder_count: dw 0
finder_first: dw 0
finder_selected: dw 0xFFFF
old_selection: dw 0
file_attr: db 0
file_name: times 13 db 0
io_path: times 64 db 0
open_target: times 64 db 0
root_text: db 'Root',0
up_text: db 'Up',0
create_text: db 'Create',0
list_x: dw 0
list_y: dw 0
list_rows: dw 0
list_draw_row: dw 0
list_draw_y: dw 0
scroll_x: dw 0
scroll_height: dw 0
thumb_h: dw 0
thumb_y: dw 0
scroll_range: dw 0
scroll_offset: dw 0
terminal_input: times 64 db 0
terminal_last: times 64 db 0
terminal_length: dw 0
console_row: dw 0
console_col: dw 0
console_cols: dw 38
console_rows: dw 16
console_view: dw 0
console_draw_row: dw 0
console_char: dw 0
console_cells: times 16*38 dw 0x0720
char_text: db 0,0
textmode_command: db 'textmode',0
exit_command: db 'exit',0
editor_pending: db 0
editor_replace: db 0
pending_edit_path: times 64 db 0
edit_path: db 92,'DESKTOP',92,'UNTITLED.TXT',0
    times 42 db 0
default_edit_path: db 92,'DESKTOP',92,'UNTITLED.TXT',0
edit_len: dw 0
edit_cursor: dw 0
edit_dirty: db 0
edit_view: dw 0
edit_cols: dw 32
edit_rows: dw 12
edit_visual_row: dw 0
edit_visual_col: dw 0
edit_click_row: dw 0
edit_click_col: dw 0
edit_char: db 0
save_text: db 'Save',0
