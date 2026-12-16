; PLAY.VGE - plays \SONG.PCM (44.1 kHz, stereo, signed 16-bit) through Intel HDA.
; Run it from the text shell: the HDA unreal-mode bridge needs segment 4000h.
%include "programs/VGE.INC"
%define PLAYER
SONG_BASE equ 0x01000000          ; song is kept at 16 MiB
BUF_SEG   equ 0x5000              ; 32 KiB disk buffer
FAT_SEG   equ 0x5800              ; one FAT sector

    vge_header start
start:
    cld
    mov ax,cs
    cmp ax,0x4000
    jne .wrong_segment
    vge_puts msg_loading
    call hda_startup
    cmp byte [hda_status],5
    je .ok
    cmp byte [player_error],0
    jne .load_error
    cmp byte [hda_status],4        ; stopped by a key while playing
    je .stopped
    vge_puts msg_audio
    mov al,[hda_reason]
    add al,'0'
    vge_putchar al
    vge_puts msg_newline
    vge_exit
.load_error:
    vge_puts msg_load
    vge_exit
.stopped:
    vge_puts msg_stopped
    vge_exit
.ok:
    vge_puts msg_done
    vge_exit
.wrong_segment:
    vge_puts msg_segment
    vge_exit

; Loads \SONG.PCM above 1 MiB and fills the four DMA descriptors. CF=1 on error.
player_load:
    pushad
    push es
    mov byte [player_error],1
    in al,0x92                     ; A20 on
    or al,2
    and al,0xFE
    out 0x92,al
    ; how much memory is there above 16 MiB (64 KiB blocks)
    mov ax,0xE801
    xor bx,bx
    xor dx,dx
    int 0x15
    jc .fail
    test bx,bx
    jnz .have_mem
    mov bx,dx
.have_mem:
    movzx eax,bx
    cmp eax,16                     ; keep 1 MiB free at the top for firmware
    jbe .fail
    sub eax,16
    shl eax,16
    mov [mem_limit],eax
    call cd_find                   ; a disc with SONG.PCM wins over the disk
    jc .from_disk
    mov eax,[cd_size]
    call set_length
    jc .fail
    vge_puts msg_cd
.cd_chunk:
    mov eax,[cd_lba]
    mov cx,16
    cmp dword [bytes_left],32768
    jae .cd_count
    mov ecx,[bytes_left]
    add ecx,2047
    shr ecx,11
.cd_count:
    call cd_read
    jc .fail
    add dword [cd_lba],16
    mov ecx,32768
    cmp ecx,[bytes_left]
    jbe .cd_copy
    mov ecx,[bytes_left]
.cd_copy:
    call copy_high
    sub [bytes_left],ecx
    jnz .cd_chunk
    jmp .loaded
.from_disk:
    ; boot sector -> FAT16 geometry
    mov eax,0
    mov cx,1
    mov bx,BUF_SEG
    call read_sectors
    jc .fail
    mov ax,BUF_SEG
    mov es,ax
    cmp word [es:11],512
    jne .fail
    mov al,[es:13]
    mov [spc],al
    movzx eax,word [es:14]
    mov [fat_lba],eax
    movzx ebx,byte [es:16]
    movzx ecx,word [es:22]
    imul ebx,ecx
    add eax,ebx
    mov [root_lba],eax
    movzx ebx,word [es:17]
    shr ebx,4                      ; 16 entries per sector
    mov [root_left],bx
    add eax,ebx
    mov [data_lba],eax
.root_sector:
    cmp word [root_left],0
    je .fail
    mov eax,[root_lba]
    mov cx,1
    mov bx,BUF_SEG
    call read_sectors
    jc .fail
    mov ax,BUF_SEG
    mov es,ax
    xor di,di
.entry:
    mov si,song_name
    mov cx,11
    push di
    repe cmpsb
    pop di
    je .found
    add di,32
    cmp di,512
    jb .entry
    inc dword [root_lba]
    dec word [root_left]
    jmp .root_sector
.found:
    mov ax,[es:di+26]
    mov [cluster],ax
    mov eax,[es:di+28]
    call set_length
    jc .fail
    mov word [fat_cached],0xFFFF
.cluster:
    movzx eax,word [cluster]
    cmp eax,2
    jb .fail
    cmp eax,0xFFF8
    jae .fail
    sub eax,2
    movzx ecx,byte [spc]
    imul eax,ecx
    add eax,[data_lba]
    mov bx,BUF_SEG
    call read_sectors              ; CX = sectors per cluster
    jc .fail
    movzx ecx,byte [spc]
    shl ecx,9
    cmp ecx,[bytes_left]
    jbe .count_ok
    mov ecx,[bytes_left]
.count_ok:
    call copy_high
    sub [bytes_left],ecx
    jz .loaded
    ; next cluster from the FAT
    mov ax,[cluster]
    movzx eax,ah                   ; FAT sector index
    cmp ax,[fat_cached]
    je .cached
    mov [fat_cached],ax
    add eax,[fat_lba]
    mov cx,1
    mov bx,FAT_SEG
    call read_sectors
    jc .fail
.cached:
    mov bx,[cluster]
    and bx,0x00FF
    shl bx,1
    mov ax,FAT_SEG
    mov es,ax
    mov ax,[es:bx]
    mov [cluster],ax
    jmp .cluster
.loaded:
    mov byte [player_error],0
    vge_puts msg_playing
    pop es
    popad
    clc
    ret
.fail:
    pop es
    popad
    stc
    ret

; EAX=file size. Fills the DMA descriptors. CF=1 if the file is too small.
set_length:
    cmp eax,[mem_limit]
    jbe .ok
    mov eax,[mem_limit]            ; too long: play what fits
.ok:
    and eax,0xFFFFFE00             ; four equal parts, each a multiple of 128
    cmp eax,4096
    jb .bad
    mov [hda_pcm_len],eax
    mov [bytes_left],eax
    mov ebx,eax
    shr ebx,2
    mov ecx,SONG_BASE
    xor si,si
.descriptor:
    mov [hda_addresses+si],ecx
    mov [hda_lengths+si],ebx
    add ecx,ebx
    add si,4
    cmp si,16
    jb .descriptor
    mov dword [destination],SONG_BASE
    clc
    ret
.bad:
    stc
    ret

; EAX=LBA, CX=sector count, BX=destination segment. CF=1 on BIOS error.
read_sectors:
    pushad
    mov [dap_lba],eax
    mov [dap_count],cx
    mov [dap_segment],bx
    mov si,dap
    mov ah,0x42
    mov dl,0x80
    int 0x13
    popad
    ret

; Copy ECX bytes from BUF_SEG:0 to [destination] and advance it.
copy_high:
    pushad
    push es
    push fs
    pushf
    cli
    add ecx,3
    shr ecx,2
    mov edi,[destination]
    call hda_flat
    mov ax,BUF_SEG
    mov es,ax
    xor esi,esi
.dword:
    mov eax,[es:esi]
    mov [fs:edi],eax
    add esi,4
    add edi,4
    dec ecx
    jnz .dword
    call hda_unflat
    popf
    mov [destination],edi
    pop fs
    pop es
    popad
    ret

song_name:   db 'SONG    PCM'
dap:         db 16,0
dap_count:   dw 0
             dw 0
dap_segment: dw 0
dap_lba:     dd 0,0
player_error: db 0
spc:         db 0
cluster:     dw 0
fat_cached:  dw 0
root_left:   dw 0
fat_lba:     dd 0
root_lba:    dd 0
data_lba:    dd 0
mem_limit:   dd 0
bytes_left:  dd 0
destination: dd 0
hda_previous: dd 0
msg_loading: db 'Loading SONG.PCM...',13,10,0
msg_playing: db 'Playing. Press any key to stop.',13,10,0
msg_cd:      db 'Reading from CD...',13,10,0
msg_done:    db 'Done.',13,10,0
msg_stopped: db 'Stopped.',13,10,0
msg_load:    db 'Cannot load \SONG.PCM (missing, or not enough RAM).',13,10,0
msg_audio:   db 'HDA error, reason ',0
msg_newline: db 13,10,0
msg_segment: db 'Exit the GUI first, then run PLAY.VGE.',13,10,0

%include "programs/ATAPI.INC"
%include "programs/GUI_HDA.INC"
    vge_end
