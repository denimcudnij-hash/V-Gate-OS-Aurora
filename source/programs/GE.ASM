%include "programs/VGE.INC"
vge_header init
%define W_X 0
%define W_Y 2
%define W_W 4
%define W_H 6
%define W_OPEN 8
%define W_MIN 9
%define W_MAX 10
%define W_SAVE 12
%define W_SIZE 20
DIR_BUFFER equ 0x8000
DIR_INDEX equ 0xC000
EDIT_BUFFER equ 0xC800
IO_BUFFER equ 0xE800

init:
    mov ax, 0x1130
    mov bh, 3
    int 0x10
    mov [font_offset], bp
    mov [font_segment], es
    mov ax, 0x13
    int 0x10
    mov ax, 0xA000
    mov es, ax
    mov fs, ax
    mov ax, [font_segment]
    mov gs, ax
    cld
    call mouse_init
    mov ax, 0x1010
    mov bx, 3
    xor dh, dh
    mov ch, 32
    mov cl, 32
    int 0x10
    push cs
    pop es
    mov di, editor_callback
    mov ah, 11
    int 0x60
    mov ax, 0xA000
    mov es, ax
    call render_init
    call boot_logo
    call hda_startup
    call boot_logo_delay
    call hda_diagnostic
    call load_wallpaper
    call login_screen
    mov ah, 20
    int 0x60
    call load_pins
    call desktop_refresh
    mov al, 4
    call open_app
    call finder_refresh
    mov word [terminal_input], "cd"
    mov byte [terminal_input+2], 32
    mov byte [terminal_input+3], 92
    mov byte [terminal_input+4], 0
    call terminal_execute
    mov byte [dirty], 1
.loop:
    cmp byte [exit_requested], 1
    je .exit
    cmp byte [dirty], 0
    je .events
    call redraw
    mov byte [dirty], 0
.events:
    call mouse_poll
    cmp byte [editor_pending], 1
    jne .keyboard
    mov byte [editor_pending], 0
    call editor_request
.keyboard:
    mov ah, 1
    int 0x16
    jz .loop
    mov ah, 2
    int 0x16
    mov [key_flags], al
    xor ah, ah
    int 0x16
    mov byte [dirty], 1
    cmp byte [dialog], 0
    jne .dialog
    cmp byte [gate_open], 1
    jne .shortcuts
    cmp al, 27
    je .close_gate
    cmp ah, 0x5B
    je .close_gate
.shortcuts:
    cmp ah, 0x5B
    je .gate
    cmp ah, 0x3B
    je .gate
    cmp al, 27
    jne .terminal_shortcut
    test byte [key_flags], 4
    jnz .gate
    mov al, [focus]
    call close_app
    jmp .loop
.terminal_shortcut:
    cmp ah, 0x14
    jne .app
    mov bl, [key_flags]
    and bl, 12
    cmp bl, 12
    jne .app
    mov al, 2
    call open_app
    jmp .loop
.app:
    cmp byte [focus], 1
    je .finder
    cmp byte [focus], 2
    je .terminal
    cmp byte [focus], 3
    je .editor
    jmp .loop
.finder:
    call finder_key
    jmp .loop
.terminal:
    call terminal_key
    jmp .loop
.editor:
    call editor_key
    jmp .loop
.dialog:
    call dialog_key
    jmp .loop
.gate:
    xor byte [gate_open], 1
    mov byte [dirty], 1
    jmp .loop
.close_gate:
    mov byte [gate_open], 0
    mov byte [dirty], 1
    jmp .loop

.exit:
    mov ah, 20
    int 0x60
    xor ax, ax
    mov es, ax
    xor di, di
    mov ah, 11
    int 0x60
    call mouse_shutdown
    mov ax, 3
    int 0x10
    retf

; AL app -> BX window descriptor. Five independent window rectangles.
window_ptr:
    xor ah, ah
    dec ax
    mov bx, W_SIZE
    mul bx
    mov bx, ax
    add bx, windows
    ret
open_app:
    push ax
    call task_add
    pop ax
    mov [focus], al
    call window_ptr
    mov byte [bx+W_OPEN], 1
    mov byte [bx+W_MIN], 0
    mov byte [gate_open], 0
    mov byte [dirty], 1
    ret
close_app:
    test al, al
    jz .done
    push ax
    cmp al, 3
    jne .close
    cmp byte [edit_dirty], 0
    je .close
    mov byte [dialog], 8
    mov byte [dirty], 1
    pop ax
    ret
.close:
    cmp al, 2
    jne .close_window
    push ax
    mov ah, 20
    int 0x60
    pop ax
.close_window:
    call window_ptr
    mov byte [bx+W_OPEN], 0
    mov byte [bx+W_MIN], 0
    pop ax
    call task_remove
    call focus_previous
    mov byte [dirty], 1
.done:
    ret
focus_previous:
    mov byte [focus], 0
    xor cx, cx
    mov cl, [task_count]
    mov si, tasks
.next:
    jcxz .done
    lodsb
    push si
    push cx
    push ax
    call window_ptr
    cmp byte [bx+W_OPEN], 0
    je .skip
    cmp byte [bx+W_MIN], 0
    jne .skip
    pop ax
    push ax
    mov [focus], al
.skip:
    pop ax
    pop cx
    pop si
    loop .next
.done:
    ret
minimize_app:
    call window_ptr
    mov byte [bx+W_MIN], 1
    call focus_previous
    mov byte [dirty], 1
    ret
maximize_app:
    call window_ptr
    xor byte [bx+W_MAX], 1
    cmp byte [bx+W_MAX], 0
    je .restore
    mov ax, [bx]
    mov [bx+12], ax
    mov ax, [bx+2]
    mov [bx+14], ax
    mov ax, [bx+4]
    mov [bx+16], ax
    mov ax, [bx+6]
    mov [bx+18], ax
    mov word [bx], 0
    mov word [bx+2], 0
    mov word [bx+4], 320
    mov word [bx+6], 176
    jmp .done
.restore:
    mov ax, [bx+12]
    mov [bx], ax
    mov ax, [bx+14]
    mov [bx+2], ax
    mov ax, [bx+16]
    mov [bx+4], ax
    mov ax, [bx+18]
    mov [bx+6], ax
.done:
    mov byte [dirty], 1
    ret

task_add:
    cmp al, 4
    jae .ignore
    pusha
    mov dl, al
    xor cx, cx
    mov cl, [task_count]
    mov si, tasks
.scan:
    jcxz .add
    lodsb
    cmp al, dl
    je .done
    loop .scan
.add:
    cmp byte [task_count], 5
    jae .done
    mov [si], dl
    inc byte [task_count]
.done:
    popa
    ret
.ignore:
    ret
task_remove:
    cmp al, 4
    jae .ignore
    pusha
    mov dl, al
    mov cl, al
    dec cl
    mov bl, 1
    shl bl, cl
    test [pin_mask], bl
    jnz .done
    mov si, tasks
    xor cx, cx
    mov cl, [task_count]
.find:
    jcxz .done
    cmp [si], dl
    je .remove
    inc si
    loop .find
.remove:
    dec byte [task_count]
    dec cx
.shift:
    jcxz .done
    mov al, [si+1]
    mov [si], al
    inc si
    loop .shift
.done:
    popa
    ret

.ignore:
    ret
redraw:
    call restore_cursor
    call damage_collect
    mov ax, [damage_left]
    cmp ax, [damage_right]
    jae .no_damage
    call render_begin
    xor ax, ax
    xor cx, cx
    mov bx, 320
    mov dx, 200
    mov si, 3
    call rect
    call paint_wallpaper
    mov word [clip_right], 320
    mov word [clip_bottom], 200
    call draw_desktop
    mov al, 4
    call draw_window
    mov al, 5
    call draw_window
    xor bp, bp
.windows:
    xor ax, ax
    mov al, [task_count]
    cmp bp, ax
    jae .focused
    mov si, tasks
    add si, bp
    mov al, [si]
    cmp al, [focus]
    je .next
    call draw_window
.next:
    inc bp
    jmp .windows
.focused:
    mov al, [focus]
    test al, al
    jz .bar
    call draw_window
.bar:
    call draw_taskbar
    cmp byte [gate_open], 0
    je .dialog
    call draw_gate
.dialog:
    cmp byte [dialog], 0
    je .cursor
    call draw_dialog
.cursor:
    call render_present
    call damage_save
.no_damage:
    call save_cursor
    call draw_cursor
    ret

; AX=x CX=y BX=width DX=height SI=colour, all registers preserved.
rect:
    pusha
    call damage_clip
    jc .empty
    mov bp, ax
    push dx
    mov ax, cx
    mov di, 320
    mul di
    pop dx
    add ax, bp
    mov di, ax
    mov ax, si
    call fill_rect
.empty:
    popa
    ret
; AX=x DX=y SI=text BL=colour (8-pixel aligned text, clipped per window).
label:
    pusha
    shr ax, 3
    mov cl, al
    shr dx, 3
    mov dh, dl
    mov dl, cl
    call print_at
    popa
    ret
set_window_context:
    mov [draw_app], al
    call window_ptr
    mov [draw_descriptor], bx
    mov ax, [bx]
    mov [win_x], ax
    mov ax, [bx+2]
    mov [win_y], ax
    mov ax, [bx+4]
    mov [win_w], ax
    mov ax, [bx+6]
    mov [win_h], ax
    ret
draw_window:
    pusha
    call set_window_context
    cmp byte [bx+W_OPEN], 0
    je .done
    cmp byte [bx+W_MIN], 0
    jne .done
    mov ax, [win_x]
    mov cx, [win_y]
    mov bx, [win_w]
    mov dx, [win_h]
    mov si, 0
    call rect
    inc ax
    inc cx
    sub bx, 2
    sub dx, 2
    mov si, 7
    call rect
    mov ax, [win_x]
    add ax, 2
    mov cx, [win_y]
    add cx, 2
    mov bx, [win_w]
    sub bx, 4
    mov dx, 14
    mov si, 8
    mov al, [draw_app]
    cmp al, [focus]
    jne .title
    mov si, 1
.title:
    mov ax, [win_x]
    add ax, 2
    call rect
    mov ax, [win_x]
    add ax, [win_w]
    sub ax, 52
    mov [clip_right], ax
    mov ax, [win_y]
    add ax, [win_h]
    sub ax, 8
    mov [clip_bottom], ax
    xor bx, bx
    mov bl, [draw_app]
    dec bx
    shl bx, 1
    mov si, [app_titles+bx]
    mov ax, [win_x]
    add ax, 8
    mov dx, [win_y]
    add dx, 8
    mov bl, 15
    call label
    mov ax, [win_x]
    add ax, [win_w]
    sub ax, 48
    mov cx, [win_y]
    add cx, 4
    mov bx, 44
    mov dx, 10
    mov si, 7
    call rect
    mov word [clip_right], 320
    mov ax, [win_x]
    add ax, [win_w]
    sub ax, 48
    mov dx, [win_y]
    add dx, 8
    mov bl, 0
    mov si, controls_text
    call label
    mov ax, [win_x]
    add ax, [win_w]
    sub ax, 8
    mov [clip_right], ax
    cmp byte [draw_app], 1
    je .finder
    cmp byte [draw_app], 2
    je .terminal
    cmp byte [draw_app], 3
    je .editor
    mov ax, [win_x]
    add ax, 8
    mov dx, [win_y]
    add dx, 32
    mov si, welcome_text
    cmp byte [draw_app], 4
    je .welcome
    mov si, about_text
.welcome:
    mov bl, 0
    call label
    add dx, 16
    mov si, welcome_hint
    call label
    add dx, 16
    mov si, welcome_create
    call label
    jmp .done
.finder:
    call draw_finder
    jmp .done
.terminal:
    call draw_terminal
    jmp .done
.editor:
    call draw_editor
.done:
    mov word [clip_right], 320
    mov word [clip_bottom], 200
    popa
    ret

draw_taskbar:
    mov ax, 0
    mov cx, 178
    mov bx, 320
    mov dx, 22
    mov si, 7
    call rect
    mov ax, 4
    mov cx, 180
    mov bx, 44
    mov dx, 16
    mov si, 15
    call rect
    mov ax, 8
    mov dx, 184
    mov bl, 0
    mov si, gate_text
    call label
    xor bp, bp
.tasks:
    xor ax, ax
    mov al, [task_count]
    cmp bp, ax
    jae .done
    mov ax, bp
    mov bx, 26
    mul bx
    add ax, 54
    mov cx, 180
    mov bx, 22
    mov dx, 16
    mov si, 15
    mov di, tasks
    add di, bp
    mov dl, [di]
    cmp dl, [focus]
    jne .frame
    mov si, 8
.frame:
    mov dx, 16
    call rect
    add ax, 3
    mov cx, 180
    mov byte [icon_dimension], 16
    mov dl, [di]
    call draw_app_icon
    inc bp
    jmp .tasks
.done:
    ret
draw_gate:
    mov ax, 4
    mov cx, 80
    mov bx, 112
    mov dx, 96
    mov si, 0
    call rect
    mov ax, 5
    mov cx, 81
    mov bx, 110
    mov dx, 94
    mov si, 7
    call rect
    mov ax, 16
    mov dx, 88
    mov bl, 0
    mov si, finder_title
    call label
    add dx, 16
    mov si, terminal_title
    call label
    add dx, 16
    mov si, editor_title
    call label
    add dx, 16
    mov si, about_title
    call label
    add dx, 16
    mov si, textmode_text
    call label
    ret

; Mouse BIOS callback only accumulates packets. UI actions are cooperative.
mouse_poll:
    cmp byte [mouse_dirty], 0
    je .done
    pushf
    cli
    mov ax, [mouse_dx]
    mov [mouse_step_x], ax
    mov ax, [mouse_dy]
    mov [mouse_step_y], ax
    mov al, [mouse_buttons]
    mov [mouse_step_buttons], al
    mov word [mouse_dx], 0
    mov word [mouse_dy], 0
    mov byte [mouse_dirty], 0
    popf
    call restore_cursor
    mov ax, [cursor_x]
    add ax, [mouse_step_x]
    jns .xpos
    xor ax, ax
.xpos:
    cmp ax, 311
    jbe .xok
    mov ax, 311
.xok:
    mov [cursor_x], ax
    mov ax, [cursor_y]
    sub ax, [mouse_step_y]
    jns .ypos
    xor ax, ax
.ypos:
    cmp ax, 187
    jbe .yok
    mov ax, 187
.yok:
    mov [cursor_y], ax
    mov al, [mouse_step_buttons]
    mov ah, [mouse_previous_buttons]
    mov [mouse_previous_buttons], al
    test al, 1
    jz .release
    test ah, 1
    jnz .drag
    call left_click
    mov byte [dirty], 1
    jmp .paint
.drag:
    cmp byte [drag_mode], 0
    je .paint
    call drag_update
    mov byte [dirty], 1
    jmp .paint
.release:
    cmp byte [drag_mode], 0
    je .release_buttons
    mov byte [dirty], 1
.release_buttons:
    cmp byte [drag_mode], 3
    jne .end_drag
    call save_dragged_icon
.end_drag:
    mov byte [drag_mode], 0
    test al, 2
    jz .paint
    test ah, 2
    jnz .paint
    call right_click
    mov byte [dirty], 1
.paint:
    cmp byte [dirty], 0
    jne .done
    call save_cursor
    call draw_cursor
.done:
    ret

; Returns AL frontmost window under the pointer, zero for desktop.
hit_window:
    mov al, [focus]
    test al, al
    jz .others
    call hit_app
    jc .done
.others:
    xor cx, cx
    mov cl, [task_count]
    mov si, tasks
    add si, cx
.next:
    jcxz .none
    dec si
    mov al, [si]
    push si
    push cx
    call hit_app
    pop cx
    pop si
    jc .done
    loop .next
.none:
    mov al, 5
    call hit_app
    jc .done
    mov al, 4
    call hit_app
    jc .done
    xor al, al
.done:
    ret
hit_app:
    push ax
    call window_ptr
    cmp byte [bx+W_OPEN], 0
    je .no
    cmp byte [bx+W_MIN], 0
    jne .no
    mov ax, [cursor_x]
    sub ax, [bx]
    jc .no
    cmp ax, [bx+4]
    jae .no
    mov ax, [cursor_y]
    sub ax, [bx+2]
    jc .no
    cmp ax, [bx+6]
    jae .no
    pop ax
    stc
    ret
.no:
    pop ax
    clc
    ret
left_click:
    cmp byte [dialog], 0
    jne dialog_click
    cmp word [cursor_y], 178
    jae task_click
    cmp byte [gate_open], 0
    je .window
    cmp word [cursor_x], 116
    ja .close_gate
    mov ax, [cursor_y]
    sub ax, 80
    jc .close_gate
    shr ax, 4
    cmp ax, 4
    ja .close_gate
    cmp ax, 4
    je request_exit
    inc al
    cmp al, 4
    jne .gate_app
    mov al, 5
.gate_app:
    call open_app
    ret
.close_gate:
    mov byte [gate_open], 0
.window:
    call hit_window
    test al, al
    jz desktop_click
    mov [focus], al
    mov [drag_app], al
    call window_ptr
    mov ax, [cursor_y]
    sub ax, [bx+2]
    cmp ax, 16
    jae .body
    mov ax, [cursor_x]
    sub ax, [bx]
    mov dx, [bx+4]
    sub dx, 16
    cmp ax, dx
    jae .close
    sub dx, 16
    cmp ax, dx
    jae .maximize
    sub dx, 16
    cmp ax, dx
    jae .minimize
    mov byte [drag_mode], 1
    jmp drag_begin
.close:
    mov al, [focus]
    call close_app
    ret
.maximize:
    mov al, [focus]
    call maximize_app
    ret
.minimize:
    mov al, [focus]
    call minimize_app
    ret
.body:
    mov ax, [cursor_x]
    sub ax, [bx]
    mov dx, [bx+4]
    sub dx, 16
    cmp ax, dx
    jb .content
    mov ax, [cursor_y]
    sub ax, [bx+2]
    mov dx, [bx+6]
    sub dx, 16
    cmp ax, dx
    jb .content
    mov byte [drag_mode], 2
    mov byte [bx+W_MAX], 0
    jmp drag_begin
.content:
    mov al, [focus]
    call set_window_context
    cmp byte [focus], 1
    je finder_click
    cmp byte [focus], 3
    je editor_click
    ret

drag_begin:
    mov ax, [cursor_x]
    mov [drag_x], ax
    mov ax, [cursor_y]
    mov [drag_y], ax
    mov ax, [bx]
    mov [drag_old_x], ax
    mov ax, [bx+2]
    mov [drag_old_y], ax
    mov ax, [bx+4]
    mov [drag_old_w], ax
    mov ax, [bx+6]
    mov [drag_old_h], ax
    ret
drag_update:
    cmp byte [drag_mode], 0
    je .done
    cmp byte [drag_mode], 3
    je drag_icon
    cmp byte [drag_mode], 4
    je finder_scroll_drag
    mov al, [drag_app]
    call window_ptr
    mov ax, [cursor_x]
    sub ax, [drag_x]
    mov dx, [cursor_y]
    sub dx, [drag_y]
    cmp byte [drag_mode], 2
    je .resize
    add ax, [drag_old_x]
    jns .move_x
    xor ax, ax
.move_x:
    mov cx, 320
    sub cx, [bx+4]
    cmp ax, cx
    jbe .move_x_ok
    mov ax, cx
.move_x_ok:
    and ax, 0xFFF8
    mov [bx], ax
    mov ax, dx
    add ax, [drag_old_y]
    jns .move_y
    xor ax, ax
.move_y:
    mov cx, 176
    sub cx, [bx+6]
    cmp ax, cx
    jbe .move_y_ok
    mov ax, cx
.move_y_ok:
    and ax, 0xFFF8
    mov [bx+2], ax
    jmp .done
.resize:
    add ax, [drag_old_w]
    cmp ax, 128
    jge .size_x
    mov ax, 128
.size_x:
    mov cx, 320
    sub cx, [bx]
    cmp ax, cx
    jbe .size_x_ok
    mov ax, cx
.size_x_ok:
    and ax, 0xFFF8
    mov [bx+4], ax
    mov ax, dx
    add ax, [drag_old_h]
    cmp ax, 80
    jge .size_y
    mov ax, 80
.size_y:
    mov cx, 176
    sub cx, [bx+2]
    cmp ax, cx
    jbe .size_y_ok
    mov ax, cx
.size_y_ok:
    and ax, 0xFFF8
    mov [bx+6], ax
.done:
    ret

task_click:
    cmp word [cursor_x], 48
    ja .app
    xor byte [gate_open], 1
    ret
.app:
    mov ax, [cursor_x]
    sub ax, 54
    jc .done
    xor dx, dx
    mov bx, 26
    div bx
    xor bx, bx
    mov bl, [task_count]
    cmp ax, bx
    jae .done
    mov si, tasks
    add si, ax
    mov al, [si]
    cmp al, [focus]
    je minimize_app
    call open_app
.done:
    ret
right_click:
    cmp byte [dialog], 0
    je .normal
    jmp dialog_cancel
.normal:
    cmp word [cursor_y], 178
    jb .window
    mov ax, [cursor_x]
    sub ax, 54
    jc .done
    xor dx, dx
    mov bx, 26
    div bx
    xor bx, bx
    mov bl, [task_count]
    cmp ax, bx
    jae .done
    mov si, tasks
    add si, ax
    mov al, [si]
    mov [context_app], al
    mov byte [dialog], 6
    ret
.window:
    call hit_window
    cmp al, 1
    jne .desktop
    mov [focus], al
    call set_window_context
    call finder_select_mouse
    mov byte [dialog], 2
    ret
.desktop:
    mov byte [create_on_desktop], 1
    mov byte [dialog], 1
.done:
    ret

%include "programs/GUI_APPS.INC"
%include "programs/GUI_CORE.INC"
%include "programs/GUI_HDA.INC"
%include "programs/GUI_LOGIN.INC"
%include "programs/GUI_RENDER.INC"
%include "programs/GUI_DAMAGE.INC"
%include "programs/GUI_AUDIO_LOG.INC"

windows:
    dw 32,32,256,136
    db 0,0,0,0
    dw 0,0,0,0
    dw 8,16,304,160
    db 0,0,0,0
    dw 0,0,0,0
    dw 16,24,288,144
    db 0,0,0,0
    dw 0,0,0,0
    dw 40,40,240,120
    db 0,0,0,0
    dw 0,0,0,0
    dw 48,48,224,96
    db 0,0,0,0
    dw 0,0,0,0
app_titles: dw finder_title,terminal_title,editor_title,welcome_title,about_title
app_symbols: dw finder_symbol,terminal_symbol,editor_symbol,welcome_symbol,about_symbol
finder_title: db 'Finder',0
terminal_title: db 'Terminal',0
editor_title: db 'Edit',0
welcome_title: db 'Welcome',0
about_title: db 'About',0
finder_symbol: db 'F',0
terminal_symbol: db '>',0
editor_symbol: db 'E',0
welcome_symbol: db 'W',0
about_symbol: db '?',0
controls_text: db '_ O X',0
gate_text: db 'Gate',0
textmode_text: db 'Text mode',0
welcome_text: db 'Welcome to Aurora',0
welcome_hint: db 'Ctrl+Alt+T: terminal',0
welcome_create: db 'Finder: Create files',0
about_text: db 'V-Gate OS Aurora',0
focus: db 0
task_count: db 0
tasks: times 5 db 0
pin_mask: db 0
dirty: db 1
gate_open: db 0
key_flags: db 0
draw_app: db 0
draw_descriptor: dw 0
win_x: dw 0
win_y: dw 0
win_w: dw 0
win_h: dw 0
drag_mode: db 0
drag_app: db 0
drag_x: dw 0
drag_y: dw 0
drag_old_x: dw 0
drag_old_y: dw 0
drag_old_w: dw 0
drag_old_h: dw 0
font_segment: dw 0
font_offset: dw 0
clip_right: dw 320
clip_bottom: dw 200
text_x: dw 0
text_y: dw 0
glyph_row: dw 0
mouse_installed: db 0
mouse_dx: dw 0
mouse_dy: dw 0
mouse_buttons: db 0
mouse_previous_buttons: db 0
mouse_dirty: db 0
mouse_step_x: dw 0
mouse_step_y: dw 0
mouse_step_buttons: db 0
cursor_x: dw 160
cursor_y: dw 100
cursor_backing: times 96 db 0
cursor_shape: db 0x80,0,0xC0,0,0xE0,0x40,0xF0,0x60
              db 0xF8,0x70,0xFC,0x78,0xFE,0x7C,0xFF,0x60
              db 0xF8,0x50,0xDC,0x08,0x9C,0x08,0x0C,0
vge_end

