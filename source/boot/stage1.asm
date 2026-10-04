; V-Gate OS BIOS edition: FAT16 hard-disk volume boot record.
; Load 65 sectors into 0000:7E00..FFFF, one sector per BIOS request.
[BITS 16]
[ORG 0x7C00]

    jmp short start
    nop
oem_name:        db 'VGATEOS '
bytes_sector:    dw 512
sectors_cluster: db 8
reserved:        dw 80
fats:            db 2
root_entries:    dw 512
total_sectors:   dw 0
media:           db 0xF8
sectors_fat:     dw 128
sectors_track:   dw 63
heads:           dw 255
hidden:          dd 0
total_large:     dd 262144
drive_number:    db 0x80
reserved1:       db 0
boot_signature:  db 0x29
volume_id:       dd 0x56474154
volume_label:    db 'V-GATE BIOS '
fs_type:         db 'FAT16   '

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld
    sti
    mov [boot_drive], dl

    mov bx, 0x55AA
    mov ah, 0x41
    int 0x13
    jc disk_error
    cmp bx, 0xAA55
    jne disk_error
    test cx, 1
    jz disk_error

    ; Enhanced Disk Drive (EDD): load stage 2 from LBA 1 to 0000:7E00.
    mov cx, 65
.load:
    push cx
    mov byte [retries], 3
.retry:
    mov word [dap_count], 1
    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x42
    stc
    int 0x13
    jnc .loaded
    mov dl, [boot_drive]
    xor ah, ah
    int 0x13
    dec byte [retries]
    jnz .retry
    pop cx
    jmp disk_error
.loaded:
    pop cx
    add word [dap_offset], 512
    inc dword [dap_lba]
    loop .load
    mov dl, [boot_drive]
    jmp 0x0000:0x7E00

disk_error:
    mov si, disk_error_text
.print:
    lodsb
    test al, al
    jz .hang
    mov ah, 0x0E
    int 0x10
    jmp .print
.hang:
    cli
    hlt
    jmp .hang

boot_drive:      db 0
retries:         db 0
disk_error_text: db 'V-Gate: EDD/LBA disk read failed', 0
align 4
dap:
    db 0x10, 0
dap_count: dw 1
dap_offset: dw 0x7E00
    dw 0
dap_lba: dq 1
times 510-($-$$) db 0
dw 0xAA55
