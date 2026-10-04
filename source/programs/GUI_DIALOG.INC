; Dialog 1=Create choice,2=Finder menu,3=name,4=shortcut target,
; 5=delete,6=task menu,7=protected exit,8=unsaved editor,9=error.
request_exit:
    mov byte [dialog], 7
    call clear_dialog_input
    mov byte [dirty], 1
    ret
clear_dialog_input:
    push es
    push ds
    pop es
    mov di, dialog_input
    mov cx, 64
    xor ax, ax
    rep stosb
    pop es
    mov byte [dialog_len], 0
    mov byte [dialog_error], 0
    ret
draw_dialog:
    mov word [clip_right], 272
    mov word [clip_bottom], 160
    mov ax, 48
    mov cx, 56
    mov bx, 224
    cmp byte [dialog], 1
    je .compact
    cmp byte [dialog], 2
    je .compact
    cmp byte [dialog], 6
    jne .width
.compact:
    mov bx, 144
    mov word [clip_right], 192
.width:
    mov dx, 104
    mov si, 0
    call rect
    inc ax
    inc cx
    sub bx, 2
    sub dx, 2
    mov si, 7
    call rect
    mov ax, 56
    mov dx, 64
    mov bl, 0
    mov si, create_question
    cmp byte [dialog], 1
    je .title
    mov si, finder_menu_text
    cmp byte [dialog], 2
    je .title
    mov si, name_question
    cmp byte [dialog], 3
    je .title
    mov si, target_question
    cmp byte [dialog], 4
    je .title
    mov si, delete_question
    cmp byte [dialog], 5
    je .title
    mov si, task_question
    cmp byte [dialog], 6
    je .title
    mov si, exit_question
    cmp byte [dialog], 7
    je .title
    mov si, unsaved_question
    cmp byte [dialog], 8
    je .title
    mov si, error_question
.title:
    call label
    mov dx, 80
    cmp byte [dialog], 1
    je .choice
    cmp byte [dialog], 2
    je .context
    cmp byte [dialog], 6
    je .task
    cmp byte [dialog], 8
    je .unsaved
    cmp byte [dialog], 9
    je .error
    cmp byte [dialog], 5
    je .delete
    cmp byte [dialog], 7
    je .password
    mov dx, 96
    mov si, dialog_input
    call label
    mov dx, 128
    mov si, ok_cancel
    call label
    jmp .done
.password:
    mov si, sudo_text
    call label
    xor cx, cx
    mov cl, [dialog_len]
    mov dx, 96
.stars:
    jcxz .password_error
    mov si, star_text
    call label
    add ax, 8
    loop .stars
.password_error:
    mov ax, 56
    cmp byte [dialog_error], 0
    je .password_buttons
    mov dx, 112
    mov bl, 4
    mov si, wrong_password
    call label
.password_buttons:
    mov dx, 128
    mov bl, 0
    mov si, leave_cancel
    call label
    jmp .done
.choice:
    mov si, text_choice
    call label
    add dx, 16
    mov si, folder_choice
    call label
    add dx, 16
    mov si, shortcut_choice
    call label
    jmp .cancel_hint
.context:
    mov si, create_text
    call label
    add dx, 16
    mov si, delete_text
    call label
    add dx, 16
    mov si, desktop_shortcut_text
    call label
    jmp .cancel_hint
.task:
    mov si, pin_text
    call label
    add dx, 16
    mov si, desktop_shortcut_text
    call label
    jmp .cancel_hint
.unsaved:
    mov si, unsaved_save
    call label
    add dx, 16
    mov si, unsaved_discard
    call label
    jmp .cancel_hint
.delete:
    mov si, file_name
    call label
    mov dx, 128
    mov si, ok_cancel
    call label
    jmp .done
.error:
    mov si, error_hint
    call label
.cancel_hint:
    mov dx, 144
    mov si, cancel_hint
    call label
.done:
    mov word [clip_right], 320
    mov word [clip_bottom], 200
    ret
dialog_key:
    cmp al, 27
    je dialog_cancel
    cmp byte [dialog], 1
    je .choice
    cmp byte [dialog], 2
    je .context
    cmp byte [dialog], 6
    je .task
    cmp byte [dialog], 8
    je .unsaved
    cmp byte [dialog], 9
    je dialog_cancel
    cmp al, 13
    je dialog_submit
    cmp byte [dialog], 5
    je .done
    cmp al, 8
    je .erase
    cmp al, 32
    jb .done
    cmp al, 126
    ja .done
    xor bx, bx
    mov bl, [dialog_len]
    cmp byte [dialog], 7
    je .password
    cmp al, 'a'
    jb .upper
    cmp al, 'z'
    ja .upper
    sub al, 32
.upper:
    cmp byte [dialog], 3
    jne .target
    cmp bx, 12
    jae .done
    cmp al, ' '
    je .done
    cmp al, 92
    je .done
    cmp al, ':'
    je .done
.target:
    cmp bx, 63
    jae .done
    jmp .store
.password:
    cmp bx, 30
    jae .done
.store:
    mov [dialog_input+bx], al
    inc bx
    mov [dialog_len], bl
    mov byte [dialog_input+bx], 0
    mov byte [dirty], 1
    ret
.erase:
    cmp byte [dialog_len], 0
    je .done
    dec byte [dialog_len]
    xor bx, bx
    mov bl, [dialog_len]
    mov byte [dialog_input+bx], 0
    mov byte [dirty], 1
    ret
.choice:
    sub al, '1'
    cmp al, 2
    ja .done
    inc al
    jmp choose_create
.context:
    cmp al, '1'
    je .create
    cmp al, '2'
    je .delete
    cmp al, '3'
    je shortcut_selected
    ret
.create:
    mov byte [dialog], 1
    mov byte [create_on_desktop], 0
    mov byte [dirty], 1
    ret
.delete:
    mov byte [dialog], 0
    jmp finder_delete
.task:
    cmp al, '1'
    je toggle_pin
    cmp al, '2'
    je create_app_shortcut
    ret
.unsaved:
    cmp al, 's'
    je .save_close
    cmp al, 'S'
    je .save_close
    cmp al, 'd'
    je .discard
    cmp al, 'D'
    je .discard
    ret
.save_close:
    call editor_save
    cmp byte [edit_dirty], 0
    jne .done
.discard:
    mov byte [edit_dirty], 0
    mov byte [dialog], 0
    cmp byte [editor_replace], 1
    je editor_request
    mov al, 3
    call close_app
.done:
    ret
dialog_click:
    mov ax, [cursor_x]
    cmp ax, 48
    jb dialog_cancel
    mov dx, 272
    cmp byte [dialog], 1
    je .compact_click
    cmp byte [dialog], 2
    je .compact_click
    cmp byte [dialog], 6
    jne .click_width
.compact_click:
    mov dx, 192
.click_width:
    cmp ax, dx
    ja dialog_cancel
    mov ax, [cursor_y]
    cmp ax, 56
    jb dialog_cancel
    cmp ax, 160
    ja dialog_cancel
    cmp ax, 144
    jae dialog_cancel
    cmp byte [dialog], 1
    je .choice
    cmp byte [dialog], 2
    je .context
    cmp byte [dialog], 6
    je .task
    cmp byte [dialog], 8
    je .unsaved
    cmp ax, 128
    jb .done
    cmp word [cursor_x], 160
    jae dialog_cancel
    jmp dialog_submit
.choice:
    sub ax, 80
    jc .done
    shr ax, 4
    cmp ax, 2
    ja .done
    inc al
    jmp choose_create
.context:
    cmp ax, 80
    jb .done
    cmp ax, 96
    jb .create
    cmp ax, 112
    jb .delete
    cmp ax, 128
    jb shortcut_selected
    ret
.create:
    mov byte [create_on_desktop], 0
    mov byte [dialog], 1
    ret
.delete:
    mov byte [dialog], 0
    jmp finder_delete
.task:
    cmp ax, 80
    jb .done
    cmp ax, 96
    jb toggle_pin
    cmp ax, 112
    jb create_app_shortcut
    ret
.unsaved:
    cmp ax, 80
    jb .done
    cmp ax, 96
    jb .save
    cmp ax, 112
    jae dialog_cancel
    mov al, 'd'
    jmp dialog_key
.save:
    mov al, 's'
    jmp dialog_key
.done:
    ret
choose_create:
    mov [create_kind], al
    mov byte [dialog], 3
    call clear_dialog_input
    mov byte [dirty], 1
    ret
dialog_cancel:
    mov byte [editor_replace], 0
    call clear_dialog_input
    mov byte [dialog], 0
    mov byte [dirty], 1
    ret
dialog_submit:
    cmp byte [dialog], 7
    je .exit
    cmp byte [dialog], 5
    je .delete
    cmp byte [dialog], 3
    je .name
    cmp byte [dialog], 4
    je .shortcut
    ret
.exit:
    mov si, dialog_input
    mov ah, 7
    int 0x60
    test ax, ax
    jz .exit_ok
    call clear_dialog_input
    mov byte [dialog_error], 1
    mov byte [dirty], 1
    ret
.exit_ok:
    call clear_dialog_input
    mov byte [exit_requested], 1
    ret
.delete:
    call finder_selected_name
    jc .done
    mov si, io_path
    mov ah, 16
    call api
    call status_result
    ret
.name:
    cmp byte [dialog_len], 0
    je .done
    mov si, dialog_input
    mov di, file_name
    call copy_string
    cmp byte [create_kind], 2
    je .path
    mov si, file_name
.check_ext:
    lodsb
    cmp al, '.'
    je .path
    test al, al
    jnz .check_ext
    cmp byte [dialog_len], 8
    ja .bad
    mov si, txt_extension
    cmp byte [create_kind], 3
    jne .extension
    mov si, lnk_extension
.extension:
    mov di, file_name
    call append_string
.path:
    mov si, finder_path
    cmp byte [create_on_desktop], 0
    je .make
    mov si, desktop_path
.make:
    call make_path
    cmp byte [create_kind], 3
    je .target
    mov si, io_path
    mov ah, 10
    cmp byte [create_kind], 2
    je .execute
    mov ah, 17
    mov di, IO_BUFFER
    xor cx, cx
.execute:
    call api
    push ax
    cmp byte [create_kind], 1
    jne .result
    cmp ax, 0xFFFF
    je .result
    mov si, io_path
    mov di, pending_edit_path
    call copy_string
.result:
    pop ax
    call status_result
    cmp byte [create_kind], 1
    jne .done
    cmp byte [dialog], 9
    je .done
    call editor_request
    ret
.target:
    mov si, io_path
    mov di, new_link_path
    call copy_string
    mov byte [dialog], 4
    call clear_dialog_input
    ret
.shortcut:
    cmp byte [dialog_len], 0
    je .done
    mov dword [IO_BUFFER], 'VGL1'
    call new_shortcut_position
    mov si, dialog_input
    mov di, IO_BUFFER+8
    call copy_string
    mov si, new_link_path
    mov di, IO_BUFFER
    mov cx, 72
    mov ah, 17
    call api
    call status_result
    call clear_dialog_input
    ret
.bad:
    mov byte [dialog], 9
.done:
    ret
toggle_pin:
    mov al, [context_app]
    mov cl, al
    dec cl
    mov bl, 1
    shl bl, cl
    xor [pin_mask], bl
    call save_pins
    mov byte [dialog], 0
    mov byte [dirty], 1
    ret
shortcut_selected:
    call finder_selected_name
    jc .done
    mov si, io_path
    mov di, shortcut_target
    call copy_string
    ; The filename stem is reused with .LNK, target remains absolute.
    mov di, file_name
.end:
    cmp byte [di], 0
    je .extension
    cmp byte [di], '.'
    je .extension
    inc di
    jmp .end
.extension:
    mov dword [di], '.LNK'
    mov byte [di+4], 0
    mov si, desktop_path
    call make_path
    mov dword [IO_BUFFER], 'VGL1'
    mov word [IO_BUFFER+4], 88
    mov word [IO_BUFFER+6], 64
    mov si, shortcut_target
    mov di, IO_BUFFER+8
    call copy_string
    mov si, io_path
    mov di, IO_BUFFER
    mov cx, 72
    mov ah, 17
    call api
    call status_result
.done:
    ret

dialog: db 0
dialog_len: db 0
dialog_error: db 0
dialog_input: times 64 db 0
context_app: db 1
create_on_desktop: db 0
create_kind: db 1
exit_requested: db 0
new_link_path: times 64 db 0
shortcut_target: times 64 db 0
create_question: db 'What to create?',0
finder_menu_text: db 'Finder actions',0
name_question: db 'Name (FAT 8.3):',0
target_question: db 'Target path or @EDIT:',0
delete_question: db 'Delete selected?',0
task_question: db 'Taskbar actions',0
exit_question: db 'Leave GUI for text mode?',0
unsaved_question: db 'Unsaved changes',0
error_question: db 'Operation failed',0
error_hint: db 'Check name/path/disk.',0
text_choice: db '1 Text file',0
folder_choice: db '2 Folder',0
shortcut_choice: db '3 Shortcut',0
delete_text: db 'Delete',0
desktop_shortcut_text: db 'Desktop shortcut',0
pin_text: db 'Pin / unpin',0
sudo_text: db 'Sudo password:',0
star_text: db '*',0
wrong_password: db 'Wrong password',0
leave_cancel: db 'Leave        Cancel',0
ok_cancel: db 'OK           Cancel',0
cancel_hint: db 'Esc: cancel',0
unsaved_save: db 'S Save and close',0
unsaved_discard: db 'D Discard changes',0
txt_extension: db '.TXT',0
lnk_extension: db '.LNK',0
