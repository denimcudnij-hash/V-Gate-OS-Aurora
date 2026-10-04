; Damage bounds are exclusive. Retained scene at 9000 is updated in-place.
damage_add:
    pusha
    cmp ax, [damage_left]
    jae .y
    mov [damage_left], ax
.y:
    cmp cx, [damage_top]
    jae .right
    mov [damage_top], cx
.right:
    add ax, bx
    cmp ax, 320
    jbe .rclip
    mov ax, 320
.rclip:
    cmp ax, [damage_right]
    jbe .bottom
    mov [damage_right], ax
.bottom:
    add cx, dx
    cmp cx, 200
    jbe .bclip
    mov cx, 200
.bclip:
    cmp cx, [damage_bottom]
    jbe .done
    mov [damage_bottom], cx
.done:
    popa
    ret
damage_window:
    cmp byte [si+W_OPEN], 0
    je .done
    cmp byte [si+W_MIN], 0
    jne .done
    mov ax, [si]
    mov cx, [si+2]
    mov bx, [si+4]
    mov dx, [si+6]
    call damage_add
.done:
    ret
damage_collect:
    pusha
    push es
    push ds
    pop es
    mov word [damage_left], 320
    mov word [damage_top], 200
    mov word [damage_right], 0
    mov word [damage_bottom], 0
    cmp byte [damage_valid], 0
    je .full
    cmp word [render_segment], 0xA000
    je .full
    mov si, windows
    mov di, damage_windows
    mov bp, 5
.window:
    push si
    push di
    mov cx, W_SIZE/2
    repe cmpsw
    pop di
    pop si
    je .nextwindow
    call damage_window
    push si
    mov si, di
    call damage_window
    pop si
    mov ax, [si+W_OPEN]
    cmp ax, [di+W_OPEN]
    je .nextwindow
    call damage_bar
.nextwindow:
    add si, W_SIZE
    add di, W_SIZE
    dec bp
    jnz .window
    mov al, [focus]
    cmp al, [damage_focus]
    je .content
    call damage_bar
    mov al, [damage_focus]
    call damage_app
.content:
    mov al, [focus]
    call damage_app
    mov si, icons
    mov di, damage_icons
    mov bp, 12
.icon:
    push si
    push di
    mov cx, ICON_SIZE/2
    repe cmpsw
    pop di
    pop si
    jne .iconchanged
    mov ax, [selected_icon]
    cmp ax, [damage_selection]
    je .nexticon
    mov ax, 12
    sub ax, bp
    cmp ax, [selected_icon]
    je .iconchanged
    cmp ax, [damage_selection]
    jne .nexticon
.iconchanged:
    call damage_icon
    push si
    mov si, di
    call damage_icon
    pop si
.nexticon:
    add si, ICON_SIZE
    add di, ICON_SIZE
    dec bp
    jnz .icon
    mov al, [gate_open]
    or al, [damage_gate]
    jz .dialog
    mov ax, 4
    mov cx, 80
    mov bx, 112
    mov dx, 96
    call damage_add
    call damage_bar
.dialog:
    mov al, [dialog]
    or al, [damage_dialog]
    jz .done
    mov ax, 48
    mov cx, 56
    mov bx, 224
    mov dx, 104
    call damage_add
    jmp .done
.full:
    mov word [damage_left], 0
    mov word [damage_top], 0
    mov word [damage_right], 320
    mov word [damage_bottom], 200
.done:
    pop es
    popa
    ret
damage_app:
    test al, al
    jz .done
    push si
    call window_ptr
    mov si, bx
    call damage_window
    pop si
.done:
    ret
damage_icon:
    mov ax, [si+144]
    mov cx, [si+146]
    mov bx, 64
    mov dx, 32
    call damage_add
    ret
damage_bar:
    pusha
    xor ax, ax
    mov cx, 178
    mov bx, 320
    mov dx, 22
    call damage_add
    popa
    ret
damage_save:
    pusha
    push es
    push ds
    pop es
    mov si, windows
    mov di, damage_windows
    mov cx, 5*W_SIZE/2
    rep movsw
    mov si, icons
    mov di, damage_icons
    mov cx, 12*ICON_SIZE/2
    rep movsw
    mov al, [focus]
    mov [damage_focus], al
    mov al, [gate_open]
    mov [damage_gate], al
    mov al, [dialog]
    mov [damage_dialog], al
    mov ax, [selected_icon]
    mov [damage_selection], ax
    mov byte [damage_valid], 1
    pop es
    popa
    ret
; Intersect AX,CX,BX,DX rectangle; carry if empty. Caller saves registers.
damage_clip:
    mov bp, ax
    add bp, bx
    cmp bp, [damage_right]
    jbe .right
    mov bp, [damage_right]
.right:
    cmp ax, [damage_left]
    jae .left
    mov ax, [damage_left]
.left:
    sub bp, ax
    jbe .empty
    mov bx, bp
    mov bp, cx
    add bp, dx
    cmp bp, [damage_bottom]
    jbe .bottom
    mov bp, [damage_bottom]
.bottom:
    cmp cx, [damage_top]
    jae .top
    mov cx, [damage_top]
.top:
    sub bp, cx
    jbe .empty
    mov dx, bp
    clc
    ret
.empty:
    stc
    ret
damage_left: dw 0
damage_top: dw 0
damage_right: dw 320
damage_bottom: dw 200
damage_valid: db 0
damage_focus: db 0
damage_gate: db 0
damage_dialog: db 0
damage_selection: dw 0xFFFF
damage_windows: times 5*W_SIZE db 0
damage_icons: times 12*ICON_SIZE db 0
