; Minimal polling ATAPI (IDE CD-ROM) driver + ISO9660 root directory lookup.
; Legacy IDE ports only (1F0h/170h); no IRQ, no DMA. Every wait is bounded.

; Finds the first ATAPI drive. CF=1 if there is none.
cd_detect:
    pushad
    mov si,cd_ports
.next:
    mov ax,[si]
    test ax,ax
    jz .none
    mov [cd_base],ax
    mov al,[si+2]
    mov [cd_drive],al
    add si,3
    call cd_select
    mov dx,[cd_base]
    add dx,7
    in al,dx
    cmp al,0xFF                 ; floating bus
    je .next
    mov al,0xA1                 ; IDENTIFY PACKET DEVICE
    out dx,al
    call cd_wait_drq
    jc .next
    mov dx,[cd_base]
    mov cx,256
.drain:
    in ax,dx
    loop .drain
    popad
    clc
    ret
.none:
    popad
    stc
    ret

cd_select:
    mov dx,[cd_base]
    add dx,6
    mov al,[cd_drive]
    out dx,al
    inc dx                      ; status: four reads = 400 ns settle
    in al,dx
    in al,dx
    in al,dx
    in al,dx
    ret

; Wait for BSY=0 and DRQ=1. CF=1 on error or timeout.
cd_wait_drq:
    mov dx,[cd_base]
    add dx,7
    mov ecx,4000000
.poll:
    in al,dx
    test al,0x80
    jnz .again
    test al,0x21                ; ERR or DF
    jnz .bad
    test al,0x08
    jnz .ok
.again:
    dec ecx
    jnz .poll
.bad:
    stc
    ret
.ok:
    clc
    ret

; EAX=LBA (2048-byte sectors), CX=count (1..16), data goes to BUF_SEG:0.
; Retries because a freshly inserted disc answers "unit attention" first.
cd_read:
    pushad
    push es
    mov [cd_cdb+7],ch
    mov [cd_cdb+8],cl
    bswap eax
    mov [cd_cdb+2],eax
    mov bp,6
.try:
    call cd_select
    mov dx,[cd_base]
    inc dx
    xor al,al
    out dx,al                   ; PIO
    mov dx,[cd_base]
    add dx,4
    xor al,al
    out dx,al
    inc dx
    mov al,8                    ; up to 2048 bytes per data block
    out dx,al
    add dx,2
    mov al,0xA0                 ; PACKET
    out dx,al
    call cd_wait_drq
    jc .retry
    mov dx,[cd_base]
    mov si,cd_cdb
    mov cx,6
    rep outsw
    mov ax,BUF_SEG
    mov es,ax
    xor di,di
    mov bx,[cd_cdb+7]
    xchg bl,bh                  ; sectors left
.block:
    call cd_wait_drq
    jc .retry
    mov dx,[cd_base]
    add dx,4
    in al,dx
    mov cl,al
    inc dx
    in al,dx
    mov ch,al                   ; bytes in this block
    cmp cx,2048
    jne .retry
    shr cx,1
    mov dx,[cd_base]
    rep insw
    dec bx
    jnz .block
    pop es
    popad
    clc
    ret
.retry:
    call hda_tick_wait
    dec bp
    jnz .try
    pop es
    popad
    stc
    ret

; Looks for SONG.PCM in the ISO9660 root. On success: [cd_lba], [cd_size], CF=0.
cd_find:
    pushad
    push es
    call cd_detect
    jc .fail
    mov eax,16                  ; primary volume descriptor
    mov cx,1
    call cd_read
    jc .fail
    mov ax,BUF_SEG
    mov es,ax
    cmp dword [es:1],'CD00'
    jne .fail
    mov eax,[es:158]            ; root extent
    mov [cd_lba],eax
    mov eax,[es:166]            ; root size
    add eax,2047
    shr eax,11
    mov [cd_dir_left],ax
.sector:
    cmp word [cd_dir_left],0
    je .fail
    mov eax,[cd_lba]
    mov cx,1
    call cd_read
    jc .fail
    mov ax,BUF_SEG
    mov es,ax
    xor bx,bx
.record:
    movzx ax,byte [es:bx]
    test ax,ax
    jz .nextsector
    cmp byte [es:bx+32],8       ; "SONG.PCM" optionally followed by ";1"
    jb .skip
    mov si,cd_name
    mov di,bx
    add di,33
    mov cx,8
.compare:
    mov dl,[es:di]
    cmp dl,'a'
    jb .upper
    and dl,0xDF
.upper:
    cmp dl,[si]
    jne .skip
    inc si
    inc di
    loop .compare
    mov eax,[es:bx+2]
    mov [cd_lba],eax
    mov eax,[es:bx+10]
    mov [cd_size],eax
    pop es
    popad
    clc
    ret
.skip:
    add bx,ax
    cmp bx,2048
    jb .record
.nextsector:
    inc dword [cd_lba]
    dec word [cd_dir_left]
    jmp .sector
.fail:
    pop es
    popad
    stc
    ret

cd_ports:    dw 0x1F0
             db 0xA0
             dw 0x1F0
             db 0xB0
             dw 0x170
             db 0xA0
             dw 0x170
             db 0xB0
             dw 0
cd_base:     dw 0
cd_drive:    db 0
cd_cdb:      db 0x28,0,0,0,0,0,0,0,0,0,0,0
cd_lba:      dd 0
cd_size:     dd 0
cd_dir_left: dw 0
cd_name:     db 'SONG.PCM'
