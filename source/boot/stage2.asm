; V-Gate OS -- 16-bit BIOS shell with FAT16, sudo elevation, and colour text.
; Hardware access: INT 10h (screen/colour), INT 13h/AH=42h (LBA disk),
; INT 16h (keyboard), INT 1Ah (clock), INT 12h (memory).
; No protected mode, GDT, IDT or controller drivers.
[BITS 16]
[ORG 0x7E00]

ROOT_START          equ 336
ROOT_SECTORS        equ 32
FAT_START           equ 80
DATA_START          equ 368
SECTORS_PER_CLUSTER equ 8
SECTORS_PER_FAT     equ 128
MAX_CLUSTER         equ 32723  ; final valid data cluster on this 128 MiB volume

; Colour attribute bytes (foreground | background<<4)
COL_NORMAL   equ 0x07   ; grey on black
COL_PROMPT   equ 0x0A   ; bright green on black
COL_ERROR    equ 0x0C   ; bright red on black
COL_SUCCESS  equ 0x0B   ; bright cyan on black
COL_SUDO     equ 0x0E   ; bright yellow on black
COL_BANNER   equ 0x0F   ; bright white on black
COL_EDITOR   equ 0x03   ; cyan on black

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7A00
    cld
    sti
    mov [boot_drive], dl
    mov ax, 0x0003
    int 0x10
    mov bl, COL_BANNER
    mov si, banner
    call cputs
    mov bl, COL_NORMAL
    mov si, banner2
    call cputs
    call load_root
    jc .mount_error
    call load_password
    mov bl, COL_SUCCESS
    mov si, mount_ok
    call cputs
    ; Genesis GE remains an ordinary VGE program.  Starting it from the
    ; system entry point gives a desktop-first boot while TEXT in the GE
    ; terminal still returns here to the regular VSH prompt.
    mov si, gui_system_name
    call parse_name83
    call find_file
    jc .legacy_gui
    test byte [file_attr], 0x10
    jz .legacy_gui
    mov ax, [file_cluster]
    call path_enter
    mov ax, [file_cluster]
    call enter_directory
.legacy_gui:
    mov si, ge_autostart
    call run_vge
    call load_root
    jmp main_loop
.mount_error:
    mov bl, COL_ERROR
    mov si, mount_fail
    call cputs

main_loop:
    mov byte [sudo_active], 0
    mov bl, COL_PROMPT
    mov si, path_prompt
    call cputs
    push ds
    pop es
    mov di, command_buffer
    call getline
    call save_command_history
    mov si, command_buffer
    call dispatch
    jmp main_loop

;--- colour console ---------------------------------------------------------
putcc:
    push ax
    push bx
    push cx
    cmp word [cs:console_callback+2], 0
    je .bios
    call far [cs:console_callback]
    jmp .done
.bios:
    ; AH=09 draws control bytes as visible glyphs. Let AH=0E handle CR, LF,
    ; backspace, and the other control characters by itself.
    cmp al, 32
    jb .control
    mov ah, 0x09
    mov bh, 0
    mov cx, 1
    int 0x10
.control:
    mov ah, 0x0E
    mov bh, 0
    int 0x10
.done:
    pop cx
    pop bx
    pop ax
    ret
cputs:
    lodsb
    test al, al
    jz .done
    call putcc
    jmp cputs
.done: ret

puts:
    push bx
    mov bl, COL_NORMAL
    call cputs
    pop bx
    ret

cnewline:
    push si
    mov si, crlf
    call cputs
    pop si
    ret

newline:
    push bx
    mov bl, COL_NORMAL
    call cnewline
    pop bx
    ret

getline:
    push bx
    mov bl, COL_NORMAL
    mov [line_start], di
    mov byte [history_view], 0xFF
    xor cx, cx
.read:
    xor ah, ah
    int 0x16
    cmp ah, 0x48
    je .history_up
    cmp ah, 0x50
    je .history_down
    cmp al, 13
    je .done
    cmp al, 8
    je .backspace
    cmp al, 32
    jb .read
    cmp cx, 62
    jae .read
    stosb
    inc cx
    call putcc
    jmp .read
.backspace:
    test cx, cx
    jz .read
    dec di
    dec cx
    mov al, 8
    call putcc
    mov al, ' '
    call putcc
    mov al, 8
    call putcc
    jmp .read
.history_up:
    call show_previous_history
    jmp .read
.history_down:
    call show_next_history
    jmp .read
.done:
    mov al, 0
    stosb
    call cnewline
    pop bx
    ret

; Four most-recent commands are kept in RAM for the current session.
; The newest entry is history_buffer; Up/Down replace the editable line.
save_command_history:
    cmp byte [command_buffer], 0
    je .done
    push ax
    push cx
    push si
    push di
    std
    mov si, history_buffer + 6*64 + 63
    mov di, history_buffer + 7*64 + 63
    mov cx, 7*64
    rep movsb
    cld
    mov si, command_buffer
    mov di, history_buffer
    mov cx, 64
    rep movsb
    cmp byte [history_count], 8
    jae .restore
    inc byte [history_count]
.restore:
    pop di
    pop si
    pop cx
    pop ax
.done:
    ret

show_previous_history:
    cmp byte [history_count], 0
    je .done
    cmp byte [history_view], 0xFF
    jne .older
    mov byte [history_view], 0
    jmp .show
.older:
    mov al, [history_view]
    inc al
    cmp al, [history_count]
    jae .done
    mov [history_view], al
.show:
    call replace_line_with_history
.done:
    ret

show_next_history:
    cmp byte [history_view], 0xFF
    je .done
    cmp byte [history_view], 0
    jne .newer
    mov byte [history_view], 0xFF
    call clear_command_line
    jmp .done
.newer:
    dec byte [history_view]
    call replace_line_with_history
.done:
    ret

clear_command_line:
    jcxz .reset
.erase:
    dec di
    dec cx
    mov al, 8
    call putcc
    mov al, ' '
    call putcc
    mov al, 8
    call putcc
    test cx, cx
    jnz .erase
.reset:
    mov di, [line_start]
    ret

replace_line_with_history:
    call clear_command_line
    push ax
    push bx
    push si
    xor ax, ax
    mov al, [history_view]
    shl ax, 6
    mov si, history_buffer
    add si, ax
.copy:
    lodsb
    test al, al
    jz .done
    stosb
    inc cx
    call putcc
    jmp .copy
.done:
    pop si
    pop bx
    pop ax
    ret

;--- command dispatcher -----------------------------------------------------
dispatch:
    mov bp, si
    cmp byte [ds:bp], 0
    je .done

    mov si, bp
    call is_sudo
    jnc .no_sudo
    mov si, bp
    add si, 5
    cmp byte [si], 0
    je .sudo_no_arg
    call do_sudo
    ret
.sudo_no_arg:
    mov bl, COL_ERROR
    mov si, sudo_usage
    call cputs
    ret
.no_sudo:
    mov si, bp
    mov di, cmd_su
    call strcmp
    jc .su
    mov si, bp
    mov di, cmd_root_exit
    call strcmp
    jc .root_exit

    mov si, bp
    mov di, cmd_help
    call strcmp
    jc .help
    mov si, bp
    mov di, cmd_ver
    call strcmp
    jc .ver
    mov si, bp
    mov di, cmd_uname
    call strcmp
    jc .ver
    mov si, bp
    mov di, cmd_ls
    call strcmp
    jc .dir
    mov si, bp
    mov di, cmd_pwd
    call strcmp
    jc .pwd
    mov si, bp
    mov di, cmd_whoami
    call strcmp
    jc .whoami
    mov si, bp
    mov di, cmd_clear
    call strcmp
    jc .clear
    mov si, bp
    mov di, cmd_cls
    call strcmp
    jc .clear
    mov si, bp
    mov di, cmd_dir
    call strcmp
    jc .dir
    mov si, bp
    call is_cd
    jc .cd
    mov si, bp
    call is_type
    jc .type
    mov si, bp
    call is_edit
    jc .edit
    mov si, bp
    call is_run
    jc .run
    mov si, bp
    call is_copy
    jc .copy
    mov si, bp
    call is_sys_edit
    jc .sys_edit
    mov si, bp
    call is_echo
    jc .echo
    mov si, bp
    mov di, cmd_mem
    call strcmp
    jc .mem
    mov si, bp
    mov di, cmd_time
    call strcmp
    jc .time
    mov si, bp
    mov di, cmd_disk
    call strcmp
    jc .disk
    mov si, bp
    mov di, cmd_reboot
    call strcmp
    jc .reboot
    ; privileged
    mov si, bp
    call is_del
    jc .del
    mov si, bp
    call is_rename
    jc .rename
    mov si, bp
    call is_mkdir
    jc .mkdir
    mov si, bp
    mov di, str_cmd_passwd
    call strcmp
    jc .passwd_cmd
    mov si, bp
    mov di, cmd_halt
    call strcmp
    jc .halt

    mov bl, COL_ERROR
    mov si, unknown
    call cputs
    ret

.help:
    mov bl, COL_NORMAL
    mov si, help_text
    call cputs
    ret
.pwd:
    mov bl, COL_NORMAL
    mov si, path_prompt
    call cputs
    call cnewline
    ret
.whoami:
    mov bl, COL_NORMAL
    mov si, whoami_text
    cmp byte [root_active], 0
    je .whoami_print
    mov si, root_name
.whoami_print:
    call cputs
    ret
.su:
    cmp byte [root_active], 1
    je .whoami
    mov bl, COL_SUDO
    mov si, root_password_prompt
    call cputs
    push ds
    pop es
    mov di, pw_input
    call getline_silent
    mov si, pw_input
    mov di, current_pw
    call strcmp
    jnc .su_wrong
    mov byte [root_active], 1
    jmp .whoami
.su_wrong:
    mov si, sudo_wrong
    mov bl, COL_ERROR
    call cputs
    ret
.root_exit:
    mov byte [root_active], 0
    jmp .whoami
.ver:
    mov bl, COL_SUCCESS
    mov si, version_text
    call cputs
    ret
.clear:
    cmp word [console_callback+2], 0
    je .bios_clear
    mov al, 12
    call putcc
    ret
.bios_clear:
    mov ax, 0x0003
    int 0x10
    ret
.dir:
    call list_root
    ret
.cd:
    add si, 3
    call cmd_cd
    ret
.type:
    add si, 5
    call parse_name83
    jc .bad_name
    call find_file
    jc .not_found
    call print_file
    ret
.edit:
    add si, 5
    mov [native_editor_arg], si
    mov si, edit_program
    call run_vge
    ret
.run:
    add si, 4
    call run_program
    ret
.copy:
    add si, 5
    call cmd_copy
    ret
.sys_edit:
    add si, 9
    cmp byte [si], '$'
    jne .sys_edit_open
    cmp byte [si+1], '1'
    jne .sys_edit_open
    cmp byte [si+2], 0
    jne .sys_edit_open
    mov si, [vgs_args]
.sys_edit_open:
    call editor_open
    ret
.echo:
    add si, 5
    call echo_command
    ret

.mem:
    int 0x12
    push ax
    mov bl, COL_NORMAL
    mov si, mem_text
    call cputs
    pop ax
    call print_u16
    mov si, kb_text
    call cputs
    ret
.time:
    mov ah, 0
    int 0x1A
    mov ax, dx
    push ax
    mov bl, COL_NORMAL
    mov si, tick_text
    call cputs
    pop ax
    call print_u16
    call newline
    ret
.disk:
    mov bx, 0x55AA
    mov dl, [boot_drive]
    mov ah, 0x41
    int 0x13
    jc .no_edd
    cmp bx, 0xAA55
    jne .no_edd
    mov bl, COL_SUCCESS
    mov si, disk_lba
    call cputs
    ret
.no_edd:
    mov bl, COL_ERROR
    mov si, disk_no_lba
    call cputs
    ret
.reboot:
    int 0x19
    ret
.halt:
    call require_sudo
    jc .done
    mov bl, COL_SUDO
    mov si, halt_text
    call cputs
    cli
.halt_loop: hlt
    jmp .halt_loop
.del:
    add si, 4
    call require_sudo
    jc .done
    call cmd_del
    ret
.rename:
    add si, 7
    call require_sudo
    jc .done
    call cmd_rename
    ret
.mkdir:
    add si, 6
    call require_sudo
    jc .done
    call cmd_mkdir
    ret
.passwd_cmd:
    call require_sudo
    jc .done
    call cmd_passwd
    ret
.bad_name:
    mov bl, COL_ERROR
    mov si, type_usage
    call cputs
    ret
.not_found:
    mov bl, COL_ERROR
    mov si, file_not_found
    call cputs
    ret
.done: ret

;--- sudo -------------------------------------------------------------------
echo_command:
    mov [echo_text], si
    mov di, si
.scan:
    cmp byte [di], 0
    je .console
    cmp byte [di], '>'
    je .redirect
    inc di
    jmp .scan
.console:
    mov bl, COL_NORMAL
    call cputs
    call cnewline
    ret
.redirect:
    mov bx, di
.trim:
    cmp bx, si
    je .length
    cmp byte [bx-1], ' '
    jne .length
    dec bx
    jmp .trim
.length:
    sub bx, si
    cmp bx, 8190
    ja .usage
    mov [echo_length], bx
    lea si, [di+1]
.spaces:
    cmp byte [si], ' '
    jne .target
    inc si
    jmp .spaces
.target:
    mov di, si
    cmp byte [di], 0
    je .usage
.validate:
    mov al, [di]
    test al, al
    jz .parse
    cmp al, ' '
    je .trailing
    cmp al, '.'
    je .valid_char
    cmp al, '_'
    je .valid_char
    cmp al, '-'
    je .valid_char
    call uppercase
    cmp al, '0'
    jb .usage
    cmp al, '9'
    jbe .valid_char
    cmp al, 'A'
    jb .usage
    cmp al, 'Z'
    ja .usage
.valid_char:
    inc di
    jmp .validate
.trailing:
    inc di
    cmp byte [di], ' '
    je .trailing
    cmp byte [di], 0
    jne .usage
.parse:
    call parse_name83
    jc .usage
    push ds
    pop es
    mov si, name83
    mov di, editor_name
    mov cx, 11
    rep movsb
    mov byte [editor_existing], 0
    mov word [editor_old_cluster], 0
    call find_file
    jc .new
    test byte [file_attr], 0x19
    jnz .protected
    mov byte [editor_existing], 1
    mov ax, [file_cluster]
    mov [editor_old_cluster], ax
    jmp .write
.new:
    call find_empty_entry
    jc .error
.write:
    call clear_editor
    push ds
    pop es
    mov si, [echo_text]
    mov di, editor_buffer
    mov cx, [echo_length]
    rep movsb
    mov ax, 0x0A0D
    stosw
    mov ax, [echo_length]
    add ax, 2
    mov [editor_len], ax
    call save_editor
    jc .error
    ret
.usage:
    mov si, echo_usage
    jmp .message
.protected:
    mov si, echo_protected
    jmp .message
.error:
    mov si, write_error
.message:
    mov bl, COL_ERROR
    call cputs
    ret

do_sudo:
    cmp byte [root_active], 1
    jne .password
    mov si, bp
    add si, 5
    call dispatch
    ret
.password:
    mov bl, COL_SUDO
    mov si, sudo_prompt
    call cputs
    push ds
    pop es
    mov di, pw_input
    call getline_silent
    mov si, pw_input
    mov di, current_pw
    call strcmp
    jnc .wrong
    mov byte [sudo_active], 1
    mov si, bp
    add si, 5
    call dispatch
    mov byte [sudo_active], 0
    ret
.wrong:
    mov bl, COL_ERROR
    mov si, sudo_wrong
    call cputs
    ret

require_sudo:
    cmp byte [root_active], 1
    je .ok
    cmp byte [sudo_active], 1
    je .ok
    mov bl, COL_ERROR
    mov si, sudo_required
    call cputs
    stc
    ret
.ok:
    clc
    ret

getline_silent:
    push bx
    mov bl, COL_SUDO
    xor cx, cx
.read:
    cmp word [console_callback+2], 0
    je .read_key
    mov al, 30
    call putcc
.read_key:
    xor ah, ah
    int 0x16
    cmp al, 13
    je .done
    cmp al, 8
    je .backspace
    cmp al, 32
    jb .read
    cmp cx, 30
    jae .read
    stosb
    inc cx
    mov al, '*'
    call putcc
    jmp .read
.backspace:
    test cx, cx
    jz .read
    dec di
    dec cx
    mov al, 8
    call putcc
    mov al, ' '
    call putcc
    mov al, 8
    call putcc
    jmp .read
.done:
    mov al, 0
    stosb
    call cnewline
    pop bx
    ret

;--- passwd -----------------------------------------------------------------
cmd_passwd:
    mov bl, COL_SUDO
    mov si, pw_new_prompt
    call cputs
    push ds
    pop es
    mov di, pw_input
    call getline_silent
    mov si, pw_confirm_prompt
    call cputs
    mov di, pw_confirm
    call getline_silent
    mov si, pw_input
    mov di, pw_confirm
    call strcmp
    jnc .mismatch
    mov si, pw_input
    mov di, current_pw
    mov cx, 31
.copy:
    lodsb
    stosb
    test al, al
    jz .copied
    loop .copy
.copied:
    call save_password
    jc .disk_err
    mov bl, COL_SUCCESS
    mov si, pw_changed
    call cputs
    ret
.mismatch:
    mov bl, COL_ERROR
    mov si, pw_mismatch
    call cputs
    ret
.disk_err:
    mov bl, COL_ERROR
    mov si, write_error
    call cputs
    ret

; Current directories occupy one cluster. Refuse non-empty or malformed
; directories; read their entries in scratch memory without changing cwd.
directory_empty:
    push bx
    push cx
    push dx
    push si
    push di
    push es
    mov ax, [file_cluster]
    cmp ax, 2
    jb .io_error
    cmp ax, MAX_CLUSTER
    ja .io_error
    call read_fat_link
    jc .io_error
    cmp ax, 0xFFF8
    jb .occupied
    movzx eax, word [file_cluster]
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    mov dx, 0x3000
    mov es, dx
    xor bx, bx
    mov di, SECTORS_PER_CLUSTER
.sector:
    call read_lba
    jc .io_error
    xor si, si
    mov cx, 16
.entry:
    cmp byte es:[si], 0
    je .empty
    cmp byte es:[si], 0xE5
    je .next
    test byte es:[si+11], 0x08
    jnz .next
    cmp byte es:[si], '.'
    jne .occupied
    cmp byte es:[si+1], ' '
    je .next
    cmp byte es:[si+1], '.'
    jne .occupied
    cmp byte es:[si+2], ' '
    jne .occupied
.next:
    add si, 32
    loop .entry
    inc eax
    dec di
    jnz .sector
.empty:
    xor ax, ax
    jmp .done
.occupied:
    mov ax, 1
    jmp .done
.io_error:
    mov ax, 2
.done:
    pop es
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    ret

;--- password persistence ---------------------------------------------------
load_password:
    mov si, pw_filename
    call parse_name83
    jc .done
    call find_file
    jc .done
    push ds
    pop es
    mov bx, pw_disk_buf
    call read_file_buffer
    jc .done
    mov si, pw_disk_buf
    mov di, current_pw
    mov cx, 31
.copy:
    lodsb
    cmp al, 13
    je .term
    cmp al, 10
    je .term
    test al, al
    jz .term
    stosb
    loop .copy
.term:
    mov byte [di], 0
.done:
    ret

save_password:
    push ds
    pop es
    mov di, pw_disk_buf
    mov cx, 4096
    xor ax, ax
    rep stosb
    mov si, current_pw
    mov di, pw_disk_buf
.fill:
    lodsb
    test al, al
    jz .term
    stosb
    jmp .fill
.term:
    mov byte [di], 13
    mov byte [di+1], 10
    ; find or create PASSWD.SYS
    mov si, pw_filename
    call parse_name83
    jc .error
    call find_file
    jc .new_file
    jmp .write_cluster
.new_file:
    call allocate_cluster
    jc .error
    mov [file_cluster], ax
    call find_empty_entry
    jc .error
    mov ax, 0x2000
    mov es, ax
    mov si, [file_entry_offset]
    push si
    mov di, si
    mov cx, 16
    xor ax, ax
.zero:
    mov es:[di], ax
    add di, 2
    loop .zero
    pop si
    mov bx, 0
.name_loop:
    mov al, [name83+bx]
    mov es:[si+bx], al
    inc bx
    cmp bx, 11
    jb .name_loop
    mov byte es:[si+11], 0x20
    mov ax, [file_cluster]
    mov es:[si+26], ax
    ; compute size
    xor cx, cx
    mov di, current_pw
.len:
    cmp byte [di], 0
    je .len_done
    inc di
    inc cx
    jmp .len
.len_done:
    add cx, 2
    mov di, [file_entry_offset]
    mov es:[di+28], cx
    mov word es:[di+30], 0
    ; flush dir sector
    mov bx, di
    and bx, 0xFE00
    mov ax, [file_entry_offset]
    shr ax, 9
    add ax, ROOT_START
    movzx eax, ax
    push ds
    pop es
    call write_lba
    jc .error
.write_cluster:
    movzx eax, word [file_cluster]
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    push ds
    pop es
    mov bx, pw_disk_buf
    mov di, SECTORS_PER_CLUSTER
.sec:
    call write_lba
    jc .error
    inc eax
    add bx, 512
    dec di
    jnz .sec
    clc
    ret
.error:
    stc
    ret

;--- del, rename, mkdir -----------------------------------------------------
cmd_del:
    call parse_name83
    jc .usage
    call find_file
    jc .not_found
    test byte [file_attr], 0x09
    jnz .protected
    test byte [file_attr], 0x10
    jz .remove
    call directory_empty
    cmp ax, 2
    je .disk_err
    test ax, ax
    jnz .not_empty
.remove:
    mov ax, 0x2000
    mov es, ax
    mov si, [file_entry_offset]
    mov byte es:[si], 0xE5
    call write_current_dir_sector
    jc .disk_err
    mov ax, [file_cluster]
    cmp ax, 2
    jb .deleted
    call free_cluster_chain
    jc .disk_err
.deleted:
    mov bl, COL_SUCCESS
    mov si, del_ok
    call cputs
    ret
.usage:
    mov bl, COL_ERROR
    mov si, del_usage
    call cputs
    ret
.not_found:
    mov bl, COL_ERROR
    mov si, file_not_found
    call cputs
    ret
.protected:
    mov bl, COL_ERROR
    mov si, del_protected
    call cputs
    ret
.not_empty:
    mov bl, COL_ERROR
    mov si, directory_not_empty
    call cputs
    ret
.disk_err:
    mov bl, COL_ERROR
    mov si, write_error
    call cputs
    ret

cmd_rename:
    ; SI already points past "rename "
    ; parse first name into name83
    call parse_name83
    jc .usage
    ; save as old_name83
    push es
    push ds
    pop es
    mov si, name83
    mov di, old_name83
    mov cx, 11
    rep movsb
    pop es
    ; skip first word to find space
    mov si, bp
    add si, 7
.skip1:
    cmp byte [si], ' '
    je .sp
    cmp byte [si], 0
    je .usage
    inc si
    jmp .skip1
.sp:
    inc si
    cmp byte [si], 0
    je .usage
    ; parse second name into name83
    call parse_name83
    jc .usage
    ; save new name as name83_tmp
    push di
    push es
    push ds
    pop es
    mov si, name83
    mov di, name83_tmp
    mov cx, 11
    rep movsb
    pop es
    pop di
    ; find file by old name
    push es
    push ds
    pop es
    mov si, old_name83
    mov di, name83
    mov cx, 11
    rep movsb
    pop es
    call find_file
    jc .not_found
    ; overwrite name in dir entry with new name
    mov ax, 0x2000
    mov es, ax
    mov si, [file_entry_offset]
    mov bx, 0
.wn:
    mov al, [name83_tmp+bx]
    mov es:[si+bx], al
    inc bx
    cmp bx, 11
    jb .wn
    call write_current_dir_sector
    jc .disk_err
    mov bl, COL_SUCCESS
    mov si, rename_ok
    call cputs
    ret
.usage:
    mov bl, COL_ERROR
    mov si, rename_usage
    call cputs
    ret
.not_found:
    mov bl, COL_ERROR
    mov si, file_not_found
    call cputs
    ret
.disk_err:
    mov bl, COL_ERROR
    mov si, write_error
    call cputs
    ret

; Copy one regular file into the current directory. The buffer and writer use
; the same two-cluster limit as EDIT and the VGS runtime.
cmd_copy:
    call parse_name83
    jc .usage
    cmp byte [si-1], ' '
    jne .usage
    mov [copy_dest_ptr], si
    call find_file
    jc .not_found
    test byte [file_attr], 0x10
    jnz .is_directory
    mov ax, [file_remaining]
    cmp ax, 8192
    ja .too_large
    mov [copy_size], ax
    mov ax, [file_cluster]
    mov [copy_source_cluster], ax
    call clear_editor
    push ds
    pop es
    mov bx, editor_buffer
    call read_file_buffer
    jc .disk_err
    mov si, [copy_dest_ptr]
    call parse_name83
    jc .usage
    call find_file
    jnc .already_exists
    call find_empty_entry
    jc .full
    mov word [copy_first_cluster], 0
    mov word [copy_second_cluster], 0
    cmp word [copy_size], 0
    je .write_entry
    call allocate_cluster
    jc .disk_err
    mov [copy_first_cluster], ax
    cmp word [copy_size], 4096
    jbe .write_data
    call allocate_cluster
    jc .disk_err
    mov [copy_second_cluster], ax
    mov dx, ax
    mov ax, [copy_first_cluster]
    call set_fat_link
    jc .disk_err
.write_data:
    mov ax, [copy_first_cluster]
    mov bx, editor_buffer
    call write_editor_cluster
    jc .disk_err
    cmp word [copy_size], 4096
    jbe .write_entry
    mov ax, [copy_second_cluster]
    mov bx, editor_buffer+4096
    call write_editor_cluster
    jc .disk_err
.write_entry:
    mov ax, 0x2000
    mov es, ax
    mov si, [file_entry_offset]
    mov di, si
    mov cx, 16
    xor ax, ax
.zero:
    mov es:[di], ax
    add di, 2
    loop .zero
    mov bx, 0
.name:
    mov al, [name83+bx]
    mov es:[si+bx], al
    inc bx
    cmp bx, 11
    jb .name
    mov byte es:[si+11], 0x20
    mov ax, [copy_first_cluster]
    mov es:[si+26], ax
    mov ax, [copy_size]
    mov es:[si+28], ax
    mov word es:[si+30], 0
    call write_current_dir_sector
    jc .disk_err
    mov bl, COL_SUCCESS
    mov si, copy_ok
    call cputs
    ret
.usage:
    mov bl, COL_ERROR
    mov si, copy_usage
    call cputs
    ret
.not_found:
    mov bl, COL_ERROR
    mov si, file_not_found
    call cputs
    ret
.is_directory:
    mov bl, COL_ERROR
    mov si, copy_directory
    call cputs
    ret
.too_large:
    mov bl, COL_ERROR
    mov si, copy_large
    call cputs
    ret
.already_exists:
    mov bl, COL_ERROR
    mov si, copy_exists
    call cputs
    ret
.full:
    mov bl, COL_ERROR
    mov si, root_full
    call cputs
    ret
.disk_err:
    mov bl, COL_ERROR
    mov si, write_error
    call cputs
    ret

cmd_mkdir:
    call parse_name83
    jc .usage
    call find_file
    jnc .exists
    call find_empty_entry
    jc .full
    call allocate_cluster
    jc .disk_err
    mov [new_dir_cluster], ax
    mov ax, 0x2000
    mov es, ax
    mov di, [file_entry_offset]
    mov si, di
    mov cx, 16
    xor ax, ax
.zero:
    mov es:[di], ax
    add di, 2
    loop .zero
    mov bx, 0
.name:
    mov al, [name83+bx]
    mov es:[si+bx], al
    inc bx
    cmp bx, 11
    jb .name
    mov byte es:[si+11], 0x10
    mov ax, [new_dir_cluster]
    mov es:[si+26], ax
    mov dword es:[si+28], 0
    call write_current_dir_sector
    jc .disk_err
    call initialize_directory
    jc .disk_err
    mov bl, COL_SUCCESS
    mov si, mkdir_ok
    call cputs
    ret
.usage:
    mov bl, COL_ERROR
    mov si, mkdir_usage
    call cputs
    ret
.exists:
    mov bl, COL_ERROR
    mov si, copy_exists
    call cputs
    ret
.full:
    mov bl, COL_ERROR
    mov si, root_full
    call cputs
    ret
.disk_err:
    mov bl, COL_ERROR
    mov si, write_error
    call cputs
    ret

; Allocate and initialize one FAT16 directory cluster with . and .. entries.
initialize_directory:
    push ds
    pop es
    mov di, dir_init_buffer
    xor ax, ax
    mov cx, 2048
    rep stosw
    mov di, dir_init_buffer
    mov al, ' '
    mov cx, 11
    rep stosb
    mov di, dir_init_buffer+32
    mov cx, 11
    rep stosb
    mov byte [dir_init_buffer], '.'
    mov byte [dir_init_buffer+11], 0x10
    mov ax, [new_dir_cluster]
    mov [dir_init_buffer+26], ax
    mov byte [dir_init_buffer+32], '.'
    mov byte [dir_init_buffer+33], '.'
    mov byte [dir_init_buffer+32+11], 0x10
    mov ax, [current_dir_cluster]
    mov [dir_init_buffer+32+26], ax
    movzx eax, word [new_dir_cluster]
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    mov bx, dir_init_buffer
    mov di, SECTORS_PER_CLUSTER
.sector:
    call write_lba
    jc .error
    inc eax
    add bx, 512
    dec di
    jnz .sector
    clc
    ret
.error: stc
    ret

;--- string helpers ---------------------------------------------------------
strcmp:
.next:
    mov al, [si]
    cmp al, [di]
    jne .diff
    test al, al
    jz .same
    inc si
    inc di
    jmp .next
.same: stc
    ret
.diff: clc
    ret

is_echo:
    cmp byte [si], 'e'
    jne .no
    cmp byte [si+1], 'c'
    jne .no
    cmp byte [si+2], 'h'
    jne .no
    cmp byte [si+3], 'o'
    jne .no
    cmp byte [si+4], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_sudo:
    cmp byte [si], 's'
    jne .no
    cmp byte [si+1], 'u'
    jne .no
    cmp byte [si+2], 'd'
    jne .no
    cmp byte [si+3], 'o'
    jne .no
    cmp byte [si+4], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_type:
    cmp byte [si], 't'
    jne .no
    cmp byte [si+1], 'y'
    jne .no
    cmp byte [si+2], 'p'
    jne .no
    cmp byte [si+3], 'e'
    jne .no
    cmp byte [si+4], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_cd:
    cmp byte [si], 'c'
    jne .no
    cmp byte [si+1], 'd'
    jne .no
    cmp byte [si+2], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_edit:
    cmp byte [si], 'e'
    jne .no
    cmp byte [si+1], 'd'
    jne .no
    cmp byte [si+2], 'i'
    jne .no
    cmp byte [si+3], 't'
    jne .no
    cmp byte [si+4], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_run:
    cmp byte [si], 'r'
    jne .no
    cmp byte [si+1], 'u'
    jne .no
    cmp byte [si+2], 'n'
    jne .no
    cmp byte [si+3], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_copy:
    cmp byte [si], 'c'
    jne .no
    cmp byte [si+1], 'o'
    jne .no
    cmp byte [si+2], 'p'
    jne .no
    cmp byte [si+3], 'y'
    jne .no
    cmp byte [si+4], ' '
    jne .no
    stc
    ret
.no: clc
    ret

; VGS applications use this small ABI for services that need direct keyboard
; or disk access. The application itself remains an ordinary .VGS file.
is_sys_edit:
    cmp byte [si], 's'
    jne .no
    cmp byte [si+1], 'y'
    jne .no
    cmp byte [si+2], 's'
    jne .no
    cmp byte [si+3], ' '
    jne .no
    cmp byte [si+4], 'e'
    jne .no
    cmp byte [si+5], 'd'
    jne .no
    cmp byte [si+6], 'i'
    jne .no
    cmp byte [si+7], 't'
    jne .no
    cmp byte [si+8], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_del:
    cmp byte [si], 'd'
    jne .no
    cmp byte [si+1], 'e'
    jne .no
    cmp byte [si+2], 'l'
    jne .no
    cmp byte [si+3], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_rename:
    cmp byte [si], 'r'
    jne .no
    cmp byte [si+1], 'e'
    jne .no
    cmp byte [si+2], 'n'
    jne .no
    cmp byte [si+3], 'a'
    jne .no
    cmp byte [si+4], 'm'
    jne .no
    cmp byte [si+5], 'e'
    jne .no
    cmp byte [si+6], ' '
    jne .no
    stc
    ret
.no: clc
    ret

is_mkdir:
    cmp byte [si], 'm'
    jne .no
    cmp byte [si+1], 'k'
    jne .no
    cmp byte [si+2], 'd'
    jne .no
    cmp byte [si+3], 'i'
    jne .no
    cmp byte [si+4], 'r'
    jne .no
    cmp byte [si+5], ' '
    jne .no
    stc
    ret
.no: clc
    ret

;--- number output ----------------------------------------------------------
print_u16:
    push bx
    push ax
    mov bx, 10
    xor cx, cx
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
    mov bl, COL_NORMAL
.emit:
    pop dx
    add dl, '0'
    mov al, dl
    call putcc
    loop .emit
    pop ax
    pop bx
    ret

;--- FAT16 ------------------------------------------------------------------
read_lba:
    pushad
    mov [dap_lba], eax
    mov dword [dap_lba+4], 0
    mov [dap_offset], bx
    mov ax, es
    mov [dap_segment], ax
    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    popad
    ret

write_lba:
    pushad
    mov [dap_lba], eax
    mov dword [dap_lba+4], 0
    mov [dap_offset], bx
    mov ax, es
    mov [dap_segment], ax
    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x43
    xor al, al
    int 0x13
    popad
    ret

load_root:
    mov word [current_dir_cluster], 0
    mov dword [current_dir_lba], ROOT_START
    mov word [current_dir_entries], 512
    mov word [current_dir_sectors], ROOT_SECTORS
    call set_root_path
    jmp load_current_dir

; Load the selected FAT16 directory into 2000:0000. Root has 512 entries;
; a subdirectory occupies one 4 KiB cluster and has 128 entries.
load_current_dir:
    mov ax, 0x2000
    mov es, ax
    xor bx, bx
    mov eax, [current_dir_lba]
    mov cx, [current_dir_sectors]
.next:
    call read_lba
    jc .error
    inc eax
    add bx, 512
    loop .next
    clc
    ret
.error: stc
    ret

enter_directory:
    mov [current_dir_cluster], ax
    movzx eax, ax
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    mov [current_dir_lba], eax
    mov word [current_dir_entries], 128
    mov word [current_dir_sectors], SECTORS_PER_CLUSTER
    jmp load_current_dir

cmd_cd:
    cmp byte [si], 92
    je .root
    cmp byte [si], '.'
    jne .name
    cmp byte [si+1], '.'
    jne .name
    cmp byte [si+2], 0
    jne .name
    cmp word [current_dir_cluster], 0
    je .root
    mov ax, 0x2000
    mov es, ax
    mov ax, es:[32+26]
    cmp ax, 0
    je .root
    call path_parent
    call enter_directory
    ret
.root:
    call load_root
    ret
.name:
    call parse_name83
    jc .usage
    call find_file
    jc .missing
    test byte [file_attr], 0x10
    jz .not_dir
    mov ax, [file_cluster]
    push ax
    call path_enter
    pop ax
    call enter_directory
    ret
.usage:
    mov bl, COL_ERROR
    mov si, cd_usage
    call cputs
    ret
.missing:
    mov bl, COL_ERROR
    mov si, file_not_found
    call cputs
    ret
.not_dir:
    mov bl, COL_ERROR
    mov si, not_directory
    call cputs
    ret

set_root_path:
    mov byte [path_prompt], 'C'
    mov byte [path_prompt+1], ':'
    mov byte [path_prompt+2], 92
    mov byte [path_prompt+3], '>'
    mov byte [path_prompt+4], ' '
    mov byte [path_prompt+5], 0
    ret

; Append the current 8.3 base name to C:\...\> before entering a directory.
path_enter:
    mov di, path_prompt
.find_end:
    cmp byte [di], '>'
    je .write
    inc di
    jmp .find_end
.write:
    mov si, name83
    mov cx, 8
.char:
    mov al, [si]
    inc si
    cmp al, ' '
    je .finish_name
    mov [di], al
    inc di
    loop .char
.finish_name:
    mov byte [di], 92
    mov byte [di+1], '>'
    mov byte [di+2], ' '
    mov byte [di+3], 0
    ret

path_parent:
    mov di, path_prompt
.find_end:
    cmp byte [di], '>'
    je .back
    inc di
    jmp .find_end
.back:
    sub di, 2
.scan:
    cmp byte [di], 92
    je .trim
    dec di
    jmp .scan
.trim:
    mov byte [di+1], '>'
    mov byte [di+2], ' '
    mov byte [di+3], 0
    ret

list_root:
    mov ax, 0x2000
    mov es, ax
    xor si, si
    mov cx, [current_dir_entries]
.entry:
    mov al, es:[si]
    test al, al
    jz .done
    cmp al, 0xE5
    je .skip
    test byte es:[si+11], 0x08
    jnz .skip
    push cx
    push si
    test byte es:[si+11], 0x10
    jnz .is_dir
    mov bl, COL_NORMAL
    jmp .print_name
.is_dir:
    mov bl, COL_SUCCESS
.print_name:
    mov di, si
    mov cx, 8
.name:
    mov al, es:[di]
    inc di
    cmp al, ' '
    je .name_next
    call putcc
.name_next:
    loop .name
    cmp byte es:[si+8], ' '
    je .no_ext
    mov al, '.'
    call putcc
    mov di, si
    add di, 8
    mov cx, 3
.ext:
    mov al, es:[di]
    inc di
    cmp al, ' '
    je .ext_next
    call putcc
.ext_next:
    loop .ext
.no_ext:
    test byte es:[si+11], 0x10
    jz .no_dir_tag
    mov bl, COL_SUCCESS
    mov si, dir_tag
    call cputs
.no_dir_tag:
    push bx
    mov bl, COL_NORMAL
    call cnewline
    pop bx
    pop si
    pop cx
.skip:
    add si, 32
    loop .entry
.done: ret

parse_name83:
    push di
    push es
    push ds
    pop es
    mov di, name83
    mov cx, 11
    mov al, ' '
    rep stosb
    pop es
    pop di
    xor bx, bx
.base:
    lodsb
    test al, al
    jz .finish
    cmp al, ' '
    je .finish
    cmp al, '.'
    je .ext_start
    cmp bx, 8
    jae .invalid
    call uppercase
    mov [name83+bx], al
    inc bx
    jmp .base
.ext_start:
    xor bx, bx
.ext:
    lodsb
    test al, al
    jz .finish
    cmp al, ' '
    je .finish
    cmp al, '.'
    je .invalid
    cmp bx, 3
    jae .invalid
    call uppercase
    mov [name83+8+bx], al
    inc bx
    jmp .ext
.finish:
    cmp byte [name83], ' '
    je .invalid
    clc
    ret
.invalid: stc
    ret

uppercase:
    cmp al, 'a'
    jb .done
    cmp al, 'z'
    ja .done
    sub al, 32
.done: ret

find_file:
    mov ax, 0x2000
    mov es, ax
    xor si, si
    mov cx, [current_dir_entries]
.entry:
    cmp byte es:[si], 0
    je .missing
    cmp byte es:[si], 0xE5
    je .next
    test byte es:[si+11], 0x08
    jnz .next
    push cx
    push si
    mov di, name83
    mov dx, 11
.compare:
    mov al, [di]
    cmp al, es:[si]
    jne .different
    inc di
    inc si
    dec dx
    jnz .compare
    pop si
    pop cx
    mov ax, es:[si+26]
    mov [file_cluster], ax
    mov ax, es:[si+28]
    mov [file_remaining], ax
    mov [file_entry_offset], si
    mov al, es:[si+11]
    mov [file_attr], al
    clc
    ret
.different:
    pop si
    pop cx
.next:
    add si, 32
    loop .entry
.missing: stc
    ret

print_file:
    cmp word [file_remaining], 0
    je .done
.cluster:
    mov ax, [file_cluster]
    cmp ax, 2
    jb .error
    cmp ax, 0xFFF8
    jae .done
    movzx eax, ax
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    mov di, SECTORS_PER_CLUSTER
.sector:
    cmp word [file_remaining], 0
    je .done
    push eax
    mov ax, 0x3000
    mov es, ax
    xor bx, bx
    pop eax
    call read_lba
    jc .error
    push eax
    mov cx, [file_remaining]
    cmp cx, 512
    jbe .short
    mov cx, 512
    jmp .print
.short:
.print:
    call print_buffer
    pop eax
    sub [file_remaining], cx
    inc eax
    dec di
    jnz .sector
    call next_cluster
    jc .error
    jmp .cluster
.error:
    mov bl, COL_ERROR
    mov si, read_error
    call cputs
.done:
    call newline
    ret

print_buffer:
    push cx
    push bx
    xor si, si
    mov bl, COL_NORMAL
.next:
    mov al, es:[si]
    inc si
    call putcc
    loop .next
    pop bx
    pop cx
    ret

next_cluster:
    push bx
    push es
    mov ax, [file_cluster]
    mov bx, ax
    shr bx, 8
    xor eax, eax
    mov ax, bx
    add eax, FAT_START
    push eax
    mov ax, 0x2800
    mov es, ax
    xor bx, bx
    pop eax
    call read_lba
    jc .error
    mov bx, [file_cluster]
    and bx, 0x00FF
    shl bx, 1
    mov ax, es:[bx]
    mov [file_cluster], ax
    pop es
    pop bx
    clc
    ret
.error:
    pop es
    pop bx
    stc
    ret

;--- editor -----------------------------------------------------------------
editor_open:
    call parse_name83
    jc .usage
    push es
    push ds
    pop es
    mov si, name83
    mov di, editor_name
    mov cx, 11
    rep movsb
    pop es
    call find_file
    jc .new_file
    mov ax, [file_remaining]
    cmp ax, 8192
    ja .too_large
    mov [editor_len], ax
    mov ax, [file_cluster]
    mov [editor_first_cluster], ax
    mov [editor_old_cluster], ax
    mov byte [editor_existing], 1
    call clear_editor
    push ds
    pop es
    mov bx, editor_buffer
    call read_file_buffer
    jc .disk_error
    mov ax, [editor_first_cluster]
    mov [file_cluster], ax
    jmp .screen
.new_file:
    mov word [file_cluster], 0
    mov word [file_entry_offset], 0
    mov word [editor_len], 0
    mov word [editor_old_cluster], 0
    mov byte [editor_existing], 0
    call clear_editor
.screen:
    cmp word [console_callback+2], 0
    je .bios_screen
    mov al, 12
    call putcc
    jmp .title
.bios_screen:
    mov ax, 0x0003
    int 0x10
.title:
    mov bl, COL_EDITOR
    mov si, editor_title
    call cputs
    push ds
    pop es
    mov si, editor_buffer
    mov cx, [editor_len]
.show:
    jcxz .edit_loop
    lodsb
    push bx
    mov bl, COL_NORMAL
    call putcc
    pop bx
    loop .show
.edit_loop:
    xor ah, ah
    int 0x16
    cmp al, 24
    je .done
    cmp al, 27
    je .done
    cmp al, 19
    je .save
    cmp al, 8
    je .backspace
    cmp al, 13
    je .enter
    cmp al, 32
    jb .edit_loop
    cmp word [editor_len], 8190
    jae .edit_loop
    mov bx, [editor_len]
    mov [editor_buffer+bx], al
    inc word [editor_len]
    push bx
    mov bl, COL_NORMAL
    call putcc
    pop bx
    jmp .edit_loop
.enter:
    cmp word [editor_len], 8189
    jae .edit_loop
    mov bx, [editor_len]
    mov byte [editor_buffer+bx], 13
    mov byte [editor_buffer+bx+1], 10
    add word [editor_len], 2
    call newline
    jmp .edit_loop
.backspace:
    cmp word [editor_len], 0
    je .edit_loop
    dec word [editor_len]
    push bx
    mov bl, COL_NORMAL
    mov al, 8
    call putcc
    mov al, ' '
    call putcc
    mov al, 8
    call putcc
    pop bx
    jmp .edit_loop
.save:
    call save_editor
    jc .disk_error
    mov bl, COL_SUCCESS
    mov si, editor_saved
    call cputs
    jmp .edit_loop
.usage:
    mov bl, COL_ERROR
    mov si, edit_usage
    call cputs
    ret
.too_large:
    mov bl, COL_ERROR
    mov si, edit_large
    call cputs
    ret
.disk_error:
    mov bl, COL_ERROR
    mov si, write_error
    call cputs
.done: ret

clear_editor:
    push es
    push ds
    pop es
    mov di, editor_buffer
    xor ax, ax
    mov cx, 4096
    rep stosw
    pop es
    ret

clear_vgs:
    push es
    push ds
    pop es
    mov di, vgs_buffer
    xor ax, ax
    mov cx, 4096
    rep stosw
    pop es
    ret

read_file_buffer:
    mov ax, [file_remaining]
    mov [io_remaining], ax
    test ax, ax
    jz .done
.cluster:
    mov ax, [file_cluster]
    cmp ax, 2
    jb .error
    cmp ax, MAX_CLUSTER
    ja .error
    movzx eax, ax
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    mov di, SECTORS_PER_CLUSTER
.sector:
    cmp word [io_remaining], 0
    je .done
    call read_lba
    jc .error
    inc eax
    add bx, 512
    cmp word [io_remaining], 512
    jbe .last_sector
    sub word [io_remaining], 512
    dec di
    jnz .sector
    call next_cluster
    jc .error
    jmp .cluster
.last_sector:
    mov word [io_remaining], 0
.done:
    clc
    ret
.error: stc
    ret

save_editor:
    call allocate_cluster
    jc .error
    mov [editor_first_cluster], ax
    mov [file_cluster], ax
    cmp word [editor_len], 4096
    jbe .clusters_ready
    call allocate_cluster
    jc .error
    mov [editor_second_cluster], ax
    mov dx, ax
    mov ax, [editor_first_cluster]
    call set_fat_link
    jc .error
.clusters_ready:
    cmp byte [editor_existing], 0
    jne .have_entry
    call find_empty_entry
    jc .error
.have_entry:
    mov ax, [editor_first_cluster]
    mov bx, editor_buffer
    call write_editor_cluster
    jc .error
    cmp word [editor_len], 4096
    jbe .update_entry
    mov ax, [editor_second_cluster]
    mov bx, editor_buffer+4096
    call write_editor_cluster
    jc .error
.update_entry:
    mov ax, 0x2000
    mov es, ax
    mov si, [file_entry_offset]
    xor bx, bx
.name:
    mov al, [editor_name+bx]
    mov es:[si+bx], al
    inc bx
    cmp bx, 11
    jb .name
    mov byte es:[si+11], 0x20
    mov ax, [editor_first_cluster]
    mov es:[si+26], ax
    mov ax, [editor_len]
    mov es:[si+28], ax
    mov word es:[si+30], 0
    call write_current_dir_sector
    jc .error
    cmp byte [editor_existing], 0
    je .saved
    mov ax, [editor_old_cluster]
    cmp ax, 2
    jb .saved
    call free_cluster_chain
    jc .error
.saved:
    mov byte [editor_existing], 1
    mov ax, [editor_first_cluster]
    mov [editor_old_cluster], ax
    clc
    ret
.error: stc
    ret

; Write all sectors of one 4 KiB cluster. AX is the cluster and BX is the
; offset of its data inside DS.
write_editor_cluster:
    movzx eax, ax
    sub eax, 2
    shl eax, 3
    add eax, DATA_START
    push ds
    pop es
    mov di, SECTORS_PER_CLUSTER
.sector:
    call write_lba
    jc .error
    inc eax
    add bx, 512
    dec di
    jnz .sector
    clc
    ret
.error:
    stc
    ret


; GUI file services. Absolute FAT 8.3 paths; preserve shell cwd. Read/write
; reserve a full 8 KiB destination because BIOS reads whole disk sectors.
; AH8 read, AH9 write, AH10 mkdir, AH14 directory listing. AX=FFFF on error.
gui_file_api:
    mov [cs:gui_operation], ah
    mov [cs:gui_dest], di
    mov [cs:gui_dest+2], es
    mov [cs:gui_length], cx
    pushad
    push ds
    push es
    xor ax, ax
    mov es, ax
    mov di, gui_path
    mov cx, 63
.copy_path:
    lodsb
    stosb
    test al, al
    jz .path_copied
    loop .copy_path
    mov byte es:[di], 0
.path_copied:
    xor ax, ax
    mov ds, ax
    mov ax, [current_dir_cluster]
    mov [gui_saved_cluster], ax
    mov si, path_prompt
    mov di, gui_saved_prompt
    mov cx, 128
    rep movsb
    mov word [gui_result], 0xFFFF
    call load_root
    jc .restore
    mov si, gui_path
    cmp byte [si+1], ':'
    jne .slashes
    add si, 2
.slashes:
    cmp byte [si], 92
    jne .component
    inc si
    jmp .slashes
.component:
    mov [gui_component], si
    mov di, si
.find_separator:
    cmp byte [di], 0
    je .last
    cmp byte [di], 92
    je .directory_component
    inc di
    jmp .find_separator
.directory_component:
    mov byte [di], 0
    inc di
    mov [gui_next_component], di
    call .enter_component
    jc .restore
    mov si, [gui_next_component]
    jmp .component
.last:
    cmp byte [gui_operation], 14
    jne .file
    cmp byte [si], 0
    je .list
    call .enter_component
    jc .restore
.list:
    mov ax, [current_dir_entries]
    cmp ax, [gui_length]
    jbe .list_bounded
    mov ax, [gui_length]
.list_bounded:
    mov [gui_result], ax
    mov cx, ax
    shl cx, 4
    mov ax, 0x2000
    mov ds, ax
    les di, [cs:gui_dest]
    xor si, si
    rep movsw
    xor ax, ax
    mov ds, ax
    jmp .restore
.file:
    cmp byte [gui_operation], 15
    je .launch
    call parse_name83
    jc .restore
    cmp byte [gui_operation], 10
    je .mkdir
    cmp byte [gui_operation], 16
    je .delete
    mov si, name83
    mov di, editor_name
    push ds
    pop es
    mov cx, 11
    rep movsb
    call find_file
    jc .missing
    cmp byte [gui_operation], 17
    je .restore
    test byte [file_attr], 0x18
    jnz .restore
    cmp byte [gui_operation], 8
    je .read
    cmp byte [gui_operation], 18
    je .read
    test byte [file_attr], 1
    jnz .restore
    mov byte [editor_existing], 1
    mov ax, [file_cluster]
    mov [editor_old_cluster], ax
    jmp .write
.missing:
    cmp byte [gui_operation], 8
    je .restore
    call find_empty_entry
    jc .restore
    mov byte [editor_existing], 0
    mov word [editor_old_cluster], 0
.write:
    mov ax, [gui_length]
    cmp ax, 8192
    ja .restore
    mov [editor_len], ax
    call clear_editor
    mov cx, ax
    ; clear_editor may change AX: load length explicitly.
    mov cx, [gui_length]
    mov ax, [gui_dest+2]
    mov ds, ax
    mov si, [cs:gui_dest]
    xor ax, ax
    mov es, ax
    mov di, editor_buffer
    rep movsb
    mov ds, ax
    call save_editor
    jc .restore
    mov word [gui_result], 0
    jmp .restore
.read:
    cmp word es:[si+30], 0
    jne .restore
    mov ax, [file_remaining]
    cmp ax, [gui_length]
    ja .restore
    cmp byte [gui_operation], 18
    je .wallpaper_limit
    cmp ax, 8192
    ja .restore
    jmp .read_bounded
.wallpaper_limit:
    cmp ax, 60000
    ja .restore
.read_bounded:
    mov [gui_result], ax
    les bx, [gui_dest]
    call read_file_buffer
    jnc .restore
    mov word [gui_result], 0xFFFF
    jmp .restore
.delete:
    mov si, [gui_component]
    call cmd_del
    mov si, [gui_component]
    call parse_name83
    call find_file
    jnc .restore
    mov word [gui_result], 0
    jmp .restore
.launch:
    mov ax, [gui_dest]
    mov [console_callback], ax
    mov ax, [gui_dest+2]
    mov [console_callback+2], ax
    sti
    call run_program
    mov word [console_callback+2], 0
    mov word [gui_result], 0
    jmp .restore
.mkdir:
    call find_file
    jnc .restore
    mov si, [gui_component]
    ; Existing shell routine initializes '.' and '..' and writes both FATs.
    call cmd_mkdir
    mov si, [gui_component]
    call parse_name83
    call find_file
    jc .restore
    test byte [file_attr], 0x10
    jz .restore
    mov word [gui_result], 0
.restore:
    xor ax, ax
    mov ds, ax
    mov ax, [gui_saved_cluster]
    test ax, ax
    jz .restore_root
    call enter_directory
    jmp .restore_prompt
.restore_root:
    call load_root
.restore_prompt:
    push ds
    pop es
    mov si, gui_saved_prompt
    mov di, path_prompt
    mov cx, 128
    rep movsb
    pop es
    pop ds
    popad
    mov ax, [cs:gui_result]
    ret
.enter_component:
    call parse_name83
    jc .enter_error
    call find_file
    jc .enter_error
    test byte [file_attr], 0x10
    jz .enter_error
    mov ax, [file_cluster]
    push ax
    call path_enter
    pop ax
    call enter_directory
    ret
.enter_error:
    stc
    ret

gui_editor_callback: dw 0,0
gui_system_name: db 'SYSTEM',0
gui_operation: db 0
gui_dest: dw 0,0
gui_length: dw 0
gui_result: dw 0
gui_saved_cluster: dw 0
gui_component: dw 0
gui_next_component: dw 0
gui_path: times 64 db 0
gui_saved_prompt: times 128 db 0

;--- VGS1 runner ------------------------------------------------------------
; Select the executable format using the 8.3 extension.
run_program:
    push si
    call parse_name83
    pushf
    cmp byte [si-1], 0
    jne .arguments
    dec si
.arguments:
    mov [native_editor_arg], si
    popf
    pop si
    jc .usage
    cmp byte [name83+8], 'V'
    jne .usage
    cmp word [name83+9], 0x4547
    je run_vge
    cmp word [name83+9], 0x5347
    jne .usage
    jmp run_vgs
.usage:
    mov bl, COL_ERROR
    mov si, native_usage
    call cputs
    ret

; VGE1: 16-byte header followed by 16-bit machine code, ORG 0.
; Native programs use a separate 64 KiB segment and stack at 4000:FFFE.
run_vge:
    call parse_name83
    jc .invalid
    call find_file
    jc .missing
    test byte [file_attr], 0x18
    jnz .invalid
    cmp word es:[si+30], 0
    jne .invalid
    mov ax, [file_remaining]
    cmp ax, 16
    jb .invalid
    cmp ax, 32768
    ja .invalid
    mov [native_size], ax
    int 0x12
    cmp ax, 448
    jb .invalid
    mov ax, 0x4000
    cmp word [console_callback+2], 0
    je .segment_ready
    mov ax, 0x5000                 ; GUI remains resident at 4000:0000
.segment_ready:
    mov [native_entry+2], ax
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, 32768
    rep stosw
    xor bx, bx
    call read_file_buffer
    jc .invalid
    cmp dword es:[0], 0x31454756
    jne .invalid
    cmp word es:[4], 1
    jne .invalid
    mov ax, es:[8]
    cmp ax, [native_size]
    jne .invalid
    cmp word es:[10], 0
    jne .invalid
    cmp dword es:[12], 0
    jne .invalid
    mov ax, es:[6]
    cmp ax, 16
    jb .invalid
    cmp ax, [native_size]
    jae .invalid
    mov [native_entry], ax
    ; Each native invocation owns its saved shell stack and interrupt vector.
    ; Preserve the parent's state when a GUI launches a console VGE child.
    push dword [native_old_vector]
    push word [native_ss]
    push word [native_sp]
    pushf
    pushad
    push ds
    push es
    cli
    mov eax, [0x60*4]
    mov [native_old_vector], eax
    mov word [0x60*4], native_api
    mov word [0x60*4+2], 0
    mov [native_ss], ss
    mov [native_sp], sp
    mov ax, [native_entry+2]
    mov ss, ax
    mov sp, 0xFFFE
    mov ds, ax
    mov es, ax
    sti
    cld
    call far [cs:native_entry]
    cli
    mov ss, [cs:native_ss]
    mov sp, [cs:native_sp]
    xor ax, ax
    mov ds, ax
    mov eax, [native_old_vector]
    mov [0x60*4], eax
    pop es
    pop ds
    popad
    popf
    pop word [native_sp]
    pop word [native_ss]
    pop dword [native_old_vector]
    cld
    ret
.missing:
    mov si, file_not_found
    jmp .message
.invalid:
    mov si, native_invalid
.message:
    mov bl, COL_ERROR
    call cputs
    ret

; INT 60h ABI 1: AH=0 version; AH=1 puts DS:SI; AH=2 putchar AL;
; AH=3 blocking key input (AX=BIOS key). Other functions return AX=FFFF.
; Preserve all 16-bit registers except AX; caller returns with RETF.
native_api:
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    push ds
    push es
    cld
    cmp ah, 0
    je .version
    cmp ah, 1
    je .puts
    cmp ah, 2
    je .char
    cmp ah, 3
    je .key
    cmp ah, 4
    je .command
    cmp ah, 5
    je .editor
    cmp ah, 6
    je .directory
    cmp ah, 7
    je .authenticate
    cmp ah, 8
    je .gui_io
    cmp ah, 9
    je .gui_io
    cmp ah, 10
    je .gui_io
    cmp ah, 11
    je .gui_register
    cmp ah, 14
    je .gui_io
    cmp ah, 15
    je .gui_io
    cmp ah, 16
    je .gui_io
    cmp ah, 17
    je .gui_io
    cmp ah, 18
    je .gui_io
    cmp ah, 19
    je .root_query
    cmp ah, 20
    je .root_reset
    mov ax, 0xFFFF
    jmp .done
.version:
    mov ax, 0x0100
    jmp .done
.root_query:
    xor ax, ax
    mov al, [cs:root_active]
    jmp .done
.root_reset:
    mov byte [cs:root_active], 0
    xor ax, ax
    jmp .done
.puts:
    mov cx, 8192
    mov bl, COL_NORMAL
.next:
    lodsb
    test al, al
    jz .success
    call putcc
    loop .next
    mov ax, 0xFFFF
    jmp .done
.char:
    mov bl, COL_NORMAL
    call putcc
.success:
    xor ax, ax
    jmp .done
.key:
    cmp word [cs:console_callback+2], 0
    je .key_wait
    mov al, 30
    call putcc
.key_wait:
    sti
    xor ah, ah
    int 0x16
    jmp .done
.command:
    ; DS:SI command (max 63 bytes), ES:DI FAR output callback.
    ; Callback receives AL=byte and BL=colour; AL=12 clears the console.
    ; It must preserve all registers/segments and return with RETF.
    cmp word [cs:console_callback+2], 0
    jne .unsupported
    pushad
    mov [cs:console_callback], di
    mov [cs:console_callback+2], es
    xor ax, ax
    mov es, ax
    mov di, command_buffer
    mov cx, 63
.copy:
    lodsb
    stosb
    test al, al
    jz .copied
    loop .copy
    mov byte es:[di], 0
.copied:
    xor ax, ax
    mov ds, ax
    mov byte [sudo_active], 0
    call save_command_history
    mov si, command_buffer
    sti
    call dispatch
    call cnewline
    mov bl, COL_PROMPT
    mov si, path_prompt
    call cputs
    mov word [console_callback+2], 0
    mov byte [sudo_active], 0
    popad
    xor ax, ax
    jmp .done
.editor:
    cmp word [cs:gui_editor_callback+2], 0
    je .text_editor
    xor ax, ax
    mov ds, ax
    mov si, [native_editor_arg]
    mov bx, path_prompt
    call far [gui_editor_callback]
    xor ax, ax
    jmp .done
.text_editor:
    pushad
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov si, [native_editor_arg]
    sti
    call editor_open
    popad
    xor ax, ax
    jmp .done
.unsupported:
    mov ax, 0xFFFF
    jmp .done
.gui_register:
    mov [cs:gui_editor_callback], di
    mov [cs:gui_editor_callback+2], es
    xor ax, ax
    jmp .done
.gui_io:
    call gui_file_api
    jmp .done
.authenticate:
    ; Check caller DS:SI against the same current password used by sudo.
    mov di, current_pw
    mov cx, 31
.auth_byte:
    lodsb
    cmp al, [cs:di]
    jne .unsupported
    test al, al
    jz .success
    inc di
    loop .auth_byte
    jmp .unsupported
.directory:
    ; ES:DI receives up to CX raw FAT entries; AX returns entry capacity.
    mov ax, cx
    cmp ax, [cs:current_dir_entries]
    jbe .bounded
    mov ax, [cs:current_dir_entries]
.bounded:
    push ax
    pushad
    mov cx, ax
    shl cx, 4
    mov ax, 0x2000
    mov ds, ax
    xor si, si
    rep movsw
    popad
    pop ax
.done:
    pop es
    pop ds
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    iret

run_vgs:
    call parse_name83
    jc .usage
    cmp byte [vgs_args_fixed], 0
    jne .args_ready
    mov [vgs_args], si
.args_ready:
    mov byte [vgs_args_fixed], 0
    call find_file
    jnc .found
    cmp word [current_dir_cluster], 0
    je .missing
    mov ax, [current_dir_cluster]
    mov [vgs_restore_cluster], ax
    mov byte [vgs_restore_dir], 1
    push es
    push ds
    pop es
    mov si, path_prompt
    mov di, vgs_restore_path
    mov cx, 64
    rep movsb
    pop es
    call load_root
    call find_file
    jc .missing
.found:
    mov ax, [file_remaining]
    cmp ax, 8192
    ja .invalid
    push ds
    pop es
    mov bx, vgs_buffer
    call clear_vgs
    mov bx, vgs_buffer
    call read_file_buffer
    jc .invalid
    mov byte [vgs_buffer+8192], 0
    call restore_vgs_directory
.restored:
    cmp byte [vgs_buffer], 'V'
    jne .invalid
    cmp byte [vgs_buffer+1], 'G'
    jne .invalid
    cmp byte [vgs_buffer+2], 'S'
    jne .invalid
    cmp byte [vgs_buffer+3], '1'
    jne .invalid
    mov si, vgs_buffer+4
.skip_nl:
    cmp byte [si], 13
    jne .line
    inc si
    cmp byte [si], 10
    jne .line
    inc si
.line:
    cmp byte [si], 0
    je .done
    mov di, si
.find_end:
    cmp byte [di], 0
    je .execute
    cmp byte [di], 13
    je .term
    cmp byte [di], 10
    je .term
    inc di
    jmp .find_end
.term:
    mov byte [di], 0
    inc di
    cmp byte [di], 10
    jne .execute
    inc di
.execute:
    mov [vgs_next], di
    push si
    call dispatch
    pop si
    mov si, [vgs_next]
    jmp .line
.done:
    mov bl, COL_SUCCESS
    mov si, vgs_done
    call cputs
    ret
.usage:
    mov bl, COL_ERROR
    mov si, run_usage
    call cputs
    ret
.missing:
    call restore_vgs_directory
    mov bl, COL_ERROR
    mov si, file_not_found
    call cputs
    ret
.invalid:
    call restore_vgs_directory
    mov bl, COL_ERROR
    mov si, vgs_invalid
    call cputs
    ret

restore_vgs_directory:
    cmp byte [vgs_restore_dir], 0
    je .done
    mov ax, [vgs_restore_cluster]
    call enter_directory
    push es
    push ds
    pop es
    mov si, vgs_restore_path
    mov di, path_prompt
    mov cx, 64
    rep movsb
    pop es
    mov byte [vgs_restore_dir], 0
.done: ret

;--- cluster / dir allocation -----------------------------------------------
allocate_cluster:
    mov word [alloc_cluster], 2
    mov word [alloc_sector], 0xFFFF
.scan:
    mov ax, [alloc_cluster]
    cmp ax, MAX_CLUSTER
    ja .error
    mov bx, ax
    shr bx, 8
    cmp bx, [alloc_sector]
    je .loaded
    mov [alloc_sector], bx
    movzx eax, bx
    add eax, FAT_START
    push eax
    mov ax, 0x2800
    mov es, ax
    xor bx, bx
    pop eax
    call read_lba
    jc .error
.loaded:
    mov bx, [alloc_cluster]
    and bx, 0x00FF
    shl bx, 1
    cmp word es:[bx], 0
    je .found
    inc word [alloc_cluster]
    jmp .scan
.found:
    mov ax, [alloc_cluster]
    mov dx, 0xFFFF
    call set_fat_link
    jc .error
    mov ax, [alloc_cluster]
    clc
    ret
.error: stc
    ret

; Set a FAT16 entry in both FAT copies. AX is the cluster, DX is its next
; cluster (zero means free; FFFF marks end of a chain).
set_fat_link:
    push bx
    push cx
    push es
    mov cx, ax
    mov bx, ax
    shr bx, 8
    movzx eax, bx
    add eax, FAT_START
    push eax
    mov ax, 0x2800
    mov es, ax
    xor bx, bx
    pop eax
    call read_lba
    jc .error
    mov bx, cx
    and bx, 0x00FF
    shl bx, 1
    mov es:[bx], dx
    movzx eax, cx
    shr eax, 8
    add eax, FAT_START
    xor bx, bx
    call write_lba
    jc .error
    add eax, SECTORS_PER_FAT
    call write_lba
    jc .error
    pop es
    pop cx
    pop bx
    clc
    ret
.error:
    pop es
    pop cx
    pop bx
    stc
    ret

; Read a FAT16 entry without changing file_cluster. AX contains the cluster
; on entry and its next link on success.
read_fat_link:
    push bx
    push cx
    push es
    mov cx, ax
    mov bx, ax
    shr bx, 8
    movzx eax, bx
    add eax, FAT_START
    push eax
    mov ax, 0x2800
    mov es, ax
    xor bx, bx
    pop eax
    call read_lba
    jc .error
    mov bx, cx
    and bx, 0x00FF
    shl bx, 1
    mov ax, es:[bx]
    pop es
    pop cx
    pop bx
    clc
    ret
.error:
    pop es
    pop cx
    pop bx
    stc
    ret

; Release every cluster in the chain beginning at AX. The directory entry is
; already updated when this runs, so a successful new copy is never lost.
free_cluster_chain:
    mov [chain_cluster], ax
.next:
    mov ax, [chain_cluster]
    cmp ax, 2
    jb .done
    cmp ax, MAX_CLUSTER
    ja .error
    call read_fat_link
    jc .error
    mov [chain_next], ax
    mov ax, [chain_cluster]
    xor dx, dx
    call set_fat_link
    jc .error
    mov ax, [chain_next]
    cmp ax, 0xFFF8
    jae .done
    mov [chain_cluster], ax
    jmp .next
.done:
    clc
    ret
.error:
    stc
    ret

find_empty_entry:
    mov ax, 0x2000
    mov es, ax
    xor si, si
    mov cx, [current_dir_entries]
.scan:
    cmp byte es:[si], 0
    je .found
    cmp byte es:[si], 0xE5
    je .found
    add si, 32
    loop .scan
    stc
    ret
.found:
    mov [file_entry_offset], si
    clc
    ret

; Write the 512-byte sector in the loaded current directory containing the
; file entry at file_entry_offset.
write_current_dir_sector:
    mov bx, [file_entry_offset]
    and bx, 0xFE00
    mov ax, [file_entry_offset]
    shr ax, 9
    movzx eax, ax
    add eax, [current_dir_lba]
    call write_lba
    ret

;--- data -------------------------------------------------------------------
boot_drive:        db 0
native_size:       dw 0
native_entry:      dw 0, 0x4000
native_ss:         dw 0
native_sp:         dw 0
native_old_vector: dd 0
console_callback:  dd 0
native_editor_arg: dw 0
native_usage:      db 'Usage: run FILE.VGS or FILE.VGE', 13, 10, 0
native_invalid:    db 'Invalid/unsupported VGE file or insufficient memory.', 13, 10, 0
sudo_active:       db 0
root_active:       db 0
file_cluster:      dw 0
file_remaining:    dw 0
io_remaining:      dw 0
file_entry_offset: dw 0
file_attr:         db 0
current_dir_cluster: dw 0
current_dir_lba:   dd ROOT_START
current_dir_entries: dw 512
current_dir_sectors: dw ROOT_SECTORS
new_dir_cluster:   dw 0
editor_len:        dw 0
editor_first_cluster: dw 0
editor_second_cluster: dw 0
editor_old_cluster: dw 0
editor_existing:    db 0
chain_cluster:      dw 0
chain_next:         dw 0
copy_dest_ptr:      dw 0
copy_size:          dw 0
copy_source_cluster: dw 0
copy_first_cluster: dw 0
copy_second_cluster: dw 0
alloc_cluster:     dw 0
alloc_sector:      dw 0
vgs_next:          dw 0
vgs_args:          dw 0
vgs_args_fixed:    db 0
vgs_restore_dir:   db 0
vgs_restore_cluster: dw 0
vgs_restore_path:  times 64 db 0
name83:            times 11 db ' '
old_name83:        times 11 db ' '
name83_tmp:        times 11 db ' '
editor_name:       times 11 db ' '
echo_text:         dw 0
echo_length:       dw 0
echo_usage:        db 'Usage: echo text > FILE.EXT (no >> or paths)', 13, 10, 0
echo_protected:    db 'Cannot overwrite a directory or read-only file.', 13, 10, 0
command_buffer:    times 64 db 0
ge_autostart:      db 'GE.VGE', 0
ge_searching: db 0
line_start:        dw 0
history_count:     db 0
history_view:      db 0xFF
history_buffer:    times 8*64 db 0
pw_input:          times 32 db 0
pw_confirm:        times 32 db 0
; default password "vgate" padded to 32 bytes
current_pw:        db 'vgate', 0
                   times 26 db 0
pw_filename:       db 'PASSWD.SYS', 0
pw_disk_buf:       times 4096 db 0
editor_buffer:     times 8192 db 0
vgs_buffer:        times 8193 db 0
; Reserved low RAM 0000:1000..1FFF. Always cleared before initialization;
; outside IVT/BDA, the 7A00 shell stack, and the 7C00 boot sector.
dir_init_buffer equ 0x1000

crlf:              db 13, 10, 0
banner:            db 'V-Gate OS Aurora', 13, 10, 0
banner2:           db '16-bit BIOS + FAT16 real mode', 13, 10, 0
mount_ok:          db 'FAT16 mounted. Type "help" for commands.', 13, 10, 13, 10, 0
mount_fail:        db 'FAT16 root read failed.', 13, 10, 0
path_prompt:       times 128 db 0
cmd_sudo:          db 'sudo ', 0
cmd_help:          db 'help', 0
cmd_ver:           db 'ver', 0
cmd_uname:         db 'uname', 0
cmd_clear:         db 'clear', 0
cmd_cls:           db 'cls', 0
cmd_dir:           db 'dir', 0
cmd_ls:            db 'ls', 0
cmd_pwd:           db 'pwd', 0
cmd_whoami:        db 'whoami', 0
cmd_mem:           db 'mem', 0
cmd_time:          db 'time', 0
cmd_disk:          db 'disk', 0
cmd_reboot:        db 'reboot', 0
cmd_halt:          db 'halt', 0
edit_program:      db 'EDIT.VGE', 0
str_cmd_passwd:    db 'passwd', 0
help_text:         db 'Commands:', 13, 10
                   db '  help  ver/uname  clear  cls  dir/ls  pwd  whoami', 13, 10
                   db '  cd <DIR>  type <FILE>  copy <OLD> <NEW>  edit <FILE>  run <FILE.VGS|VGE>', 13, 10
                   db '  echo <text> [> FILE.EXT]', 13, 10
                   db 'Privileged (prefix with sudo):', 13, 10
                   db '  del <FILE>  rename <OLD> <NEW>  mkdir <DIR>  passwd  halt', 13, 10, 0
version_text:      db 'V-Gate OS Aurora   |  16-bit BIOS + FAT16', 13, 10, 0
whoami_text:       db 'Denys', 13, 10, 0
root_name:         db 'root', 13, 10, 0
root_password_prompt: db 'Password for root: ', 0
cmd_su:            db 'su', 0
cmd_root_exit:     db 'exit', 0
mem_text:          db 'Conventional memory: ', 0
kb_text:           db ' KiB', 13, 10, 0
tick_text:         db 'Ticks since midnight: ', 0
disk_lba:          db 'EDD/LBA: available', 13, 10, 0
disk_no_lba:       db 'EDD/LBA: unavailable', 13, 10, 0
type_usage:        db 'Usage: type FILE.EXT', 13, 10, 0
cd_usage:          db 'Usage: cd DIRECTORY, cd .., or cd \\', 13, 10, 0
not_directory:     db 'Not a directory.', 13, 10, 0
file_not_found:    db 'File not found.', 13, 10, 0
read_error:        db 'Disk read error.', 13, 10, 0
write_error:       db 'Disk write error.', 13, 10, 0
unknown:           db 'Unknown command. Type "help".', 13, 10, 0
halt_text:         db 'System halted.', 13, 10, 0
dir_tag:           db '  <DIR>', 0
del_ok:            db 'Deleted.', 13, 10, 0
del_usage:         db 'Usage: sudo del FILE.EXT', 13, 10, 0
del_protected:     db 'Cannot delete a protected file or directory.', 13, 10, 0
directory_not_empty: db 'Directory is not empty.', 13, 10, 0
rename_ok:         db 'Renamed.', 13, 10, 0
rename_usage:      db 'Usage: sudo rename OLD.EXT NEW.EXT', 13, 10, 0
mkdir_ok:          db 'Directory created.', 13, 10, 0
mkdir_usage:       db 'Usage: sudo mkdir DIRNAME', 13, 10, 0
root_full:         db 'Root directory is full.', 13, 10, 0
sudo_prompt:       db 'Password: ', 0
sudo_wrong:        db 'Wrong password.', 13, 10, 0
sudo_required:     db 'Permission denied. Use: sudo <command>', 13, 10, 0
sudo_usage:        db 'Usage: sudo <command>', 13, 10, 0
pw_new_prompt:     db 'New password: ', 0
pw_confirm_prompt: db 'Confirm: ', 0
pw_changed:        db 'Password changed and saved to PASSWD.SYS.', 13, 10, 0
pw_mismatch:       db 'Passwords do not match.', 13, 10, 0
edit_usage:        db 'Usage: edit FILE.EXT', 13, 10, 0
edit_large:        db 'File too large (max 8192 bytes).', 13, 10, 0
editor_title:      db '[EDIT] Ctrl+S Save  Ctrl+X/Esc Exit', 13, 10
                   db '--------------------------------------', 13, 10, 0
editor_saved:      db 13, 10, '[Saved]', 13, 10, 0
run_usage:         db 'Usage: run FILE.VGS', 13, 10, 0
vgs_invalid:       db 'Invalid VGS file (missing VGS1 header).', 13, 10, 0
vgs_done:          db '[VGS done]', 13, 10, 0
copy_usage:        db 'Usage: copy SOURCE.EXT DEST.EXT', 13, 10, 0
copy_ok:           db 'Copied.', 13, 10, 0
copy_exists:       db 'Destination already exists.', 13, 10, 0
copy_directory:    db 'Cannot copy a directory.', 13, 10, 0
copy_large:        db 'File too large (max 8192 bytes).', 13, 10, 0

align 4
dap:
    db 0x10, 0
    dw 1
dap_offset:  dw 0
dap_segment: dw 0
dap_lba:     dq 0
