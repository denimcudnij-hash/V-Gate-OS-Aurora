; Real-mode port of BleskOS hda.c (MIT), pinned in third_party/bleskos.
; Copyright (c) 2023-2025 BleskOS developers; see bundled LICENSE.
; DMA: 70000 CORB, 70400 RIRB, 70C00 BDL; four PCM buffers at
; 50000,60000,71000,80000. Wallpaper/backbuffer are loaded after playback.
%ifndef HDA_PCH_DEVICE_ID
%define HDA_PCH_DEVICE_ID 0x1C208086
%endif
%ifdef PLAYER
 %define HDA_STEREO 1
%else
 %define HDA_STEREO 0
%endif
%macro hr 1
 mov edi,[hda_base]
 add edi,%1
 %if %1 = 0x4E || %1 = 0x5E
 call hda_read8
 %elif %1 = 0 || %1 = 0x0E || %1 = 0x4A || %1 = 0x58
 call hda_read16
 %else
 call hda_read
 %endif
%endmacro
%macro hw 2
 mov edi,[hda_base]
 add edi,%1
 mov eax,%2
 call hda_write
%endmacro
hda_startup:
 pushad
 push es
 mov byte [hda_status],0
 mov byte [hda_reason],10
 mov ax,cs
 mov [hda_execution_segment],ax
 int 0x12
 mov [hda_conventional_kib],ax
 cmp word [hda_execution_segment],0x4000
 jne .done
 mov byte [hda_reason],1
 cmp ax,576
 jb .done
 mov byte [hda_reason],2
%ifdef PLAYER
 call player_load
 jc .done
%else
 xor bx,bx
 mov dword [hda_pcm_len],0
.load_pcm:
 mov ax,[hda_pcm_segments+bx]
 mov es,ax
 xor di,di
 mov si,[hda_pcm_paths+bx]
 mov cx,56000
 push bx
 mov ah,18
 int 0x60
 pop bx
 cmp ax,0xFFFF
 je .done
 cmp ax,1024
 jb .done
 test ax,1
 jnz .done
 movzx eax,ax
 mov di,bx
 shl di,1
 mov [hda_lengths+di],eax
 add [hda_pcm_len],eax
 add bx,2
 cmp bx,8
 jb .load_pcm
%endif
 mov ax,0x7000
 mov es,ax
 xor ax,ax
 xor di,di
 mov cx,0x800
 rep stosw
 mov byte [hda_reason],3
 mov ebx,0x80000000
.scan:
 mov eax,ebx
 call hda_pci_read
 cmp ax,0xFFFF
 je .next
 mov eax,ebx
 add eax,8
 call hda_pci_read
 shr eax,16
 cmp ax,0x0403
 je .found
.next:
 add ebx,0x100
 cmp ebx,0x81000000
 jb .scan
 jmp .done
.found:
 mov [hda_pci],ebx
 mov eax,ebx
 call hda_pci_read
 mov [hda_pci_id],eax
 mov eax,ebx
 add eax,0x10
 call hda_pci_read
 test al,1
 jnz .done
 mov ecx,eax
 and eax,0xFFFFFFF0
 test eax,eax
 jz .done
 mov [hda_base],eax
 and cl,6
 cmp cl,4
 jne .enable
 mov eax,ebx
 add eax,0x14
 call hda_pci_read
 test eax,eax
 jnz .done
.enable:
 in al,0x92
 or al,2
 and al,0xFE
 out 0x92,al
 mov eax,ebx
 add eax,4
 call hda_pci_read
 and eax,0xFFFF
 mov [hda_old_command],ax
 or ax,6
 mov ecx,eax
 mov eax,ebx
 add eax,4
 call hda_pci_write
 ; Intel 6/C200 PCH (the tested HP): ordinary WB RAM needs snooped DMA.
 ; DEVC[11] is No-Snoop Enable, default 1; TCSEL[2:0] selects traffic class.
 ; Byte/word writes avoid modifying adjacent PCI status registers.
 cmp dword [hda_pci_id],HDA_PCH_DEVICE_ID
 jne .pci_ready
 mov byte [hda_pch_configured],1
 mov eax,[hda_pci]
 add eax,0x44
 call hda_pci_read
 mov [hda_old_tcsel],al
 movzx ecx,al
 and cl,0xF8
 mov eax,[hda_pci]
 add eax,0x44
 call hda_pci_write8
 mov eax,[hda_pci]
 add eax,0x78
 call hda_pci_read
 mov [hda_old_devc],ax
 movzx ecx,ax
 and cx,0xF7FF
 mov eax,[hda_pci]
 add eax,0x78
 call hda_pci_write16
 mov eax,[hda_pci]
 add eax,0x78
 call hda_pci_read
 movzx eax,ax
 mov [hda_devc_active],eax
 mov eax,[hda_pci]
 add eax,0x44
 call hda_pci_read
 movzx eax,al
 mov [hda_tcsel_active],eax
.pci_ready:
 ; Publish cleared ring memory before enabling either DMA engine.
 call hda_dma_publish
 mov byte [hda_status],1
 mov byte [hda_reason],4
 hw 0x20,0
 hw 8,0
 mov cx,10000
.reset0:
 hr 8
 test al,1
 jz .release
 loop .reset0
 jmp .stop
.release:
 call hda_tick_wait
 hw 8,1
 mov cx,10000
.reset1:
 hr 8
 test al,1
 jnz .ready
 loop .reset1
 jmp .stop
.ready:
    call hda_tick_wait
 hr 0
 mov [hda_gcap],eax
 mov ebx,eax
 shr ebx,8
 and ebx,15
 shl ebx,5
 add ebx,0x80
 mov [hda_stream],bx
 shr eax,12
 and eax,15
 jz .stop
 hw 0x70,0
 hw 0x74,0
 hw 0x34,0
 hw 0x38,0
 mov edi,[hda_base]
 add edi,0x4C
 xor eax,eax
 call hda_write8
 add edi,0x10
 call hda_write8
 hr 0x4E
 test al,0x40
 jz .stop
 hr 0x5E
 test al,0x40
 jz .stop
 hw 0x40,0x70000
 hw 0x44,0
 hw 0x50,0x70400
 hw 0x54,0
 mov edi,[hda_base]
 add edi,0x4E
 mov eax,2
 call hda_write8
 add edi,0x10
 call hda_write8
 mov edi,[hda_base]
 add edi,0x4A
 mov eax,0x8000
 call hda_write16
 mov cx,10000
.corb_reset:
 hr 0x4A
 test ax,0x8000
 jnz .corb_clear
 loop .corb_reset
 jmp .stop
.corb_clear:
 mov edi,[hda_base]
 add edi,0x4A
 xor eax,eax
 call hda_write16
 mov cx,10000
.corb_normal:
 hr 0x4A
 test ax,0x8000
 jz .rings
 loop .corb_normal
 jmp .stop
.rings:
 mov edi,[hda_base]
 add edi,0x48
 xor eax,eax
 call hda_write16
 add edi,0x10
 mov eax,0x8000
 call hda_write16
 mov byte [hda_wp],0
 mov edi,[hda_base]
 add edi,0x5A
 mov eax,1
 call hda_write16
 mov edi,[hda_base]
 add edi,0x5C
 mov eax,3
 call hda_write8
 sub edi,0x10
 mov eax,2
 call hda_write8
 mov byte [hda_status],2
 mov byte [hda_reason],5
 hr 0x0E
 mov [hda_codec_mask],ax
 mov byte [hda_codec],0
.codec:
 movzx ecx,byte [hda_codec]
 bt [hda_codec_mask],cx
 jnc .nextcodec
 xor edx,edx
 mov eax,0xF0000
 call hda_verb
 jc .nextcodec
 test eax,eax
 jz .nextcodec
 mov [hda_codec_id],eax
 mov eax,0xF0004
 call hda_verb
 jc .nextcodec
 mov [hda_groups],al
 shr eax,16
 mov [hda_node],al
.group:
 movzx edx,byte [hda_node]
 mov eax,0xF0005
 call hda_verb
 jc .nextcodec
 and al,0x7F
 cmp al,1
 je .afg
 inc byte [hda_node]
 dec byte [hda_groups]
 jnz .group
.nextcodec:
 inc byte [hda_codec]
 cmp byte [hda_codec],16
 jb .codec
 jmp .stop
.afg:
 mov eax,0x7FF00
 call hda_verb
 call hda_tick_wait
 mov eax,0xF0012
 call hda_verb
 mov [hda_afg_out_amp],eax
 mov eax,0xF000D
 call hda_verb
 mov [hda_afg_in_amp],eax
 mov eax,0xF000A
 call hda_verb
 mov [hda_afg_pcm],eax
 mov eax,0xF000B
 call hda_verb
 mov [hda_afg_format],eax
 mov eax,0x70500
 call hda_verb
 mov eax,0x70800
 call hda_verb
 call hda_tick_wait
 mov eax,0xF0004
 call hda_verb
 jc .stop
 mov [hda_nodes],al
 shr eax,16
 mov [hda_node],al
.widget:
 mov byte [hda_reason],6
 movzx edx,byte [hda_node]
 mov eax,0xF0009
 call hda_verb
 jc .stop
 shr eax,20
 and eax,15
 cmp al,4
 jne .nextwidget
 mov eax,0xF000C
 call hda_verb
 test al,0x10
 jz .nextwidget
 mov eax,0xF1C00
 call hda_verb
 mov ecx,eax
 shr ecx,30
 cmp cl,1
 je .nextwidget
 shr eax,20
 and eax,15
 cmp al,2
 ja .nextwidget
 mov [hda_pin],dl
 mov byte [hda_depth],0
 mov si,hda_visited
 mov cx,128
.clearvisited:
 mov byte [si],0
 inc si
 loop .clearvisited
 call hda_route
 jnc .routefound
.nextwidget:
 inc byte [hda_node]
 dec byte [hda_nodes]
 jnz .widget
 jmp .stop
.routefound:
 mov byte [hda_status],3
 mov byte [hda_reason],7
 movzx edx,byte [hda_pin]
 mov eax,0x707C0
 call hda_verb
 mov eax,0x70C02
 call hda_verb
 call hda_tick_wait
 movzx edx,byte [hda_dac]
 mov eax,0x70610
 call hda_verb
 mov eax,0x24010+HDA_STEREO
 call hda_verb
 jc .stop
 mov edi,0x70C00
 xor si,si
.bdl_entry:
 mov eax,[hda_addresses+si]
 call hda_write
 add edi,4
 xor eax,eax
 call hda_write
 add edi,4
 mov eax,[hda_lengths+si]
 call hda_write
 add edi,4
 xor eax,eax
 cmp si,12
 jne .bdl_flags
 inc eax
.bdl_flags:
 call hda_write
 add edi,4
 add si,4
 cmp si,16
 jb .bdl_entry
 ; Publish all four PCM buffers and BDLEs to RAM, as in upstream BleskOS.
 call hda_dma_publish
 movzx ebx,word [hda_stream]
 add ebx,[hda_base]
 ; Observe both reset acknowledgements; delay alone is not a handshake.
 mov byte [hda_reason],9
 mov edi,ebx
 xor eax,eax
 call hda_write
 mov cx,10000
.wait_stopped:
 call hda_read8
 test al,2
 jz .assert_srst
 loop .wait_stopped
 jmp .stream_error
.assert_srst:
 mov eax,1
 call hda_write8
 mov cx,10000
.wait_srst:
 call hda_read8
 test al,1
 jnz .clear_srst
 loop .wait_srst
 jmp .stream_error
.clear_srst:
 call hda_tick_wait
 xor eax,eax
 call hda_write8
 mov cx,10000
.wait_reset_done:
 call hda_read8
 test al,1
 jz .stream_ready
 loop .wait_reset_done
 jmp .stream_error
.stream_ready:
 call hda_tick_wait
 mov byte [hda_reason],7
 mov edi,ebx
 add edi,3
 mov eax,0x1C
 call hda_write8
 mov edi,ebx
 add edi,0x18
 mov eax,0x70C00
 call hda_write
 add edi,4
 xor eax,eax
 call hda_write
 mov edi,ebx
 add edi,8
 mov eax,[hda_pcm_len]
 call hda_write
 mov edi,ebx
 add edi,0x0C
 mov eax,3
 call hda_write16
 mov edi,ebx
 add edi,0x12
 mov eax,0x4010+HDA_STEREO
 call hda_write16
 mov edi,ebx
 add edi,2
 mov eax,0x10
 call hda_write8
 mov edi,ebx
 mov eax,2
 call hda_write8
 call hda_capture_stream
 mov byte [hda_status],4
 mov byte [hda_reason],8
 push ds
 xor ax,ax
 mov ds,ax
 mov ax,[0x46C]
 pop ds
 mov [hda_begin_tick],ax
.play:
 mov edi,ebx
 add edi,4
 call hda_read
 mov [hda_last_position],eax
 mov ecx,[hda_pcm_len]
 sub ecx,256
 cmp eax,ecx
 jae .played
%ifdef PLAYER
 ; position went backwards: the ring wrapped, song is over
 cmp eax,[hda_previous]
 jb .played
 mov [hda_previous],eax
 mov ah,1
 int 0x16
 jz .play
 xor ah,ah
 int 0x16
 jmp .stop
%else
 push ds
 xor ax,ax
 mov ds,ax
 mov ax,[0x46C]
 pop ds
 sub ax,[hda_begin_tick]
 cmp ax,55
 jb .play
 jmp .stop
%endif
.played:
 mov byte [hda_status],5
 mov byte [hda_reason],0
 jmp .stop
.stream_error:
 call hda_capture_stream
 jmp .stop_stream
.stop:
 cmp byte [hda_status],4
 jb .ringsstop
 call hda_capture_stream
.stop_stream:
 mov edi,ebx
 xor eax,eax
 call hda_write8
 mov cx,10000
.wait_dma_stop:
 call hda_read8
 test al,2
 jz .dma_stopped
 loop .wait_dma_stop
 mov byte [hda_stop_failed],1
 mov byte [hda_reason],11
 ; Never reuse the sample RAM with a still-running engine: disable BME below.
.dma_stopped:
 mov [hda_sdctl_after_stop],eax
.ringsstop:
 ; acknowledge the last response so the next init does not start stalled
 mov edi,[hda_base]
 add edi,0x5D
 mov eax,5
 call hda_write8
 mov edi,[hda_base]
 add edi,0x4C
 xor eax,eax
 call hda_write8
 add edi,0x10
 call hda_write8
 ; Explicitly revoke bus mastering before returning RAM ownership to the GUI.
 movzx ecx,word [hda_old_command]
 and cx,0xFFFB
 mov eax,[hda_pci]
 add eax,4
 call hda_pci_write
 ; Ring engines are stopped before restoring PCH's cache policy.
 cmp byte [hda_pch_configured],1
 jne .restore_command
 movzx ecx,word [hda_old_devc]
 mov eax,[hda_pci]
 add eax,0x78
 call hda_pci_write16
 movzx ecx,byte [hda_old_tcsel]
 mov eax,[hda_pci]
 add eax,0x44
 call hda_pci_write8
.restore_command:
 movzx ecx,word [hda_old_command]
 cmp byte [hda_stop_failed],0
 je .restore_enabled
 and cx,0xFFFB
.restore_enabled:
 mov eax,[hda_pci]
 add eax,4
 call hda_pci_write
.done:
 pop es
 popad
 ret

 ; Read back real register state before stopping DMA.
hda_capture_stream:
 pushad
 movzx edx,byte [hda_dac]
 mov eax,0xA0000
 call hda_verb
 mov [hda_converter_format],eax
 mov eax,0xF0600
 call hda_verb
 mov [hda_converter_stream],eax
 mov edi,ebx
 add edi,0x10
 call hda_read16
 mov [hda_fifo_size],eax
 mov edi,ebx
 call hda_read
 mov [hda_sdctl],eax
 add edi,8
 call hda_read
 mov [hda_cbl_read],eax
 add edi,4
 call hda_read16
 mov [hda_lvi_read],eax
 add edi,6
 call hda_read16
 mov [hda_fmt_read],eax
 add edi,6
 call hda_read
 mov [hda_bdl_read],eax
 mov eax,[hda_pci]
 add eax,4
 call hda_pci_read
 and eax,0xFFFF
 mov [hda_command_read],eax
 popad
 ret
hda_stop_failed: db 0
hda_pch_configured: db 0
hda_old_tcsel: db 0
hda_old_devc: dw 0
hda_devc_active: dd 0
hda_tcsel_active: dd 0
hda_sdctl_after_stop: dd 0
hda_converter_format: dd 0
hda_converter_stream: dd 0
hda_fifo_size: dd 0
hda_execution_segment: dw 0
hda_conventional_kib: dw 0
hda_gcap: dd 0
hda_sdctl: dd 0
hda_cbl_read: dd 0
hda_lvi_read: dd 0
hda_fmt_read: dd 0
hda_bdl_read: dd 0
hda_command_read: dd 0

; Adapt upstream connection traversal, with range expansion and cycle guards.
hda_route:
 cmp dl,128
 jae .fail
 movzx si,dl
 cmp byte [hda_visited+si],1
 je .fail
 mov byte [hda_visited+si],1
 cmp byte [hda_depth],16
 jae .fail
 inc byte [hda_depth]
 push edx
 mov eax,0x70500
 call hda_verb
 mov eax,0xF0009
 call hda_verb
 jc .bad
 mov ebp,eax
 shr eax,20
 and eax,15
 test eax,eax
 jnz .connections
 mov eax,0xF000A
 call hda_verb
 test eax,eax
 jnz .pcm_caps
 mov eax,[hda_afg_pcm]
.pcm_caps:
 mov [hda_dac_pcm],eax
 test eax,0x20
 jz .bad
 test eax,0x20000
 jz .bad
.dacok:
 mov eax,0xF000B
 call hda_verb
 test eax,eax
 jnz .stream_caps
 mov eax,[hda_afg_format]
.stream_caps:
 test al,1
 jz .bad
 mov [hda_dac],dl
 jmp .success
.connections:
 mov eax,0xF000E
 call hda_verb
 jc .bad
 mov ebx,eax
 and ebx,0xFF
 xor ecx,ecx
 xor edi,edi
.each:
 mov eax,ebx
 and eax,0x7F
 cmp ecx,eax
 jae .bad
 push ebx
 push ecx
 push edi
 mov eax,ecx
 test bl,0x80
 jz .short
 and eax,0xFFFFFFFE
 or eax,0xF0200
 call hda_verb
 test cl,1
 jz .longlow
 shr eax,16
.longlow:
 and eax,0xFFFF
 mov esi,eax
 and esi,0x7FFF
 test ax,0x8000
 jmp .entry
.short:
 and eax,0xFFFFFFFC
 or eax,0xF0200
 call hda_verb
 push ecx
 and ecx,3
 shl ecx,3
 shr eax,cl
 pop ecx
 and eax,0xFF
 mov esi,eax
 and esi,0x7F
 test al,0x80
.entry:
 jz .single
 inc edi
 jmp .child
.single:
 mov edi,esi
.child:
 push ebp
 push edx
 push ecx
 push esi
 push edi
 mov edx,edi
 call hda_route
 pop edi
 pop esi
 pop ecx
 pop edx
 pop ebp
 jnc .select
 inc edi
 cmp edi,esi
 jbe .child
 pop edi
 pop ecx
 pop ebx
 inc ecx
 mov edi,esi
 jmp .each
.select:
 mov [hda_amp_index],cl
 mov eax,ecx
 or eax,0x70100
 call hda_verb
 pop edi
 pop ecx
 pop ebx
.success:
 test ebp,4
 jz .inputamp
 mov eax,0xF0012
 call hda_verb
 test eax,eax
 jnz .out_caps
 mov eax,[hda_afg_out_amp]
.out_caps:
 and eax,0x7F
 or eax,0x3B000
 call hda_verb
.inputamp:
 test ebp,2
 jz .good
 mov eax,0xF000D
 call hda_verb
 test eax,eax
 jnz .in_caps
 mov eax,[hda_afg_in_amp]
.in_caps:
 and eax,0x7F
 or eax,0x37000
 push ecx
 movzx ecx,byte [hda_amp_index]
 and ecx,15
 shl ecx,8
 or eax,ecx
 pop ecx
 call hda_verb
.good:
 pop edx
 dec byte [hda_depth]
 clc
 ret
.bad:
 pop edx
 dec byte [hda_depth]
.fail:
 stc
 ret

hda_verb:
 push ebx
 push ecx
 push edi
 push esi
 push eax
 mov edi,[hda_base]
 add edi,0x5D
 mov eax,5
 call hda_write8
 pop eax
 mov edi,eax
 mov eax,edx
 shl eax,20
 or edi,eax
 movzx eax,byte [hda_codec]
 shl eax,28
 or eax,edi
 inc byte [hda_wp]
 movzx edi,byte [hda_wp]
 shl edi,2
 add edi,0x70000
 call hda_write
 call hda_dma_publish
 mov edi,[hda_base]
 add edi,0x48
 movzx eax,byte [hda_wp]
 call hda_write16
 mov cx,30000
.wait:
 hr 0x58
 cmp al,[hda_wp]
 je .response
 loop .wait
 stc
 jmp .done
.response:
 call hda_dma_publish
 movzx edi,byte [hda_wp]
 shl edi,3
 add edi,0x70400
 call hda_read
 clc
.done:
 pop esi
 pop edi
 pop ecx
 pop ebx
 ret
hda_dma_publish:
 pushf
 cli
 wbinvd
 popf
 ret
hda_pci_write8:
 push dx
 mov dx,0xCF8
 out dx,eax
 mov dx,0xCFC
 mov eax,ecx
 out dx,al
 pop dx
 ret
hda_pci_write16:
 push dx
 mov dx,0xCF8
 out dx,eax
 mov dx,0xCFC
 mov eax,ecx
 out dx,ax
 pop dx
 ret
hda_pci_read:
 push dx
 mov dx,0xCF8
 out dx,eax
 mov dx,0xCFC
 in eax,dx
 pop dx
 ret
hda_pci_write:
 push dx
 mov dx,0xCF8
 out dx,eax
 mov dx,0xCFC
 mov eax,ecx
 out dx,eax
 pop dx
 ret
hda_tick_wait:
 pushad
 push es
 push ds
 mov ax,0x8600
 xor cx,cx
 mov dx,10000
 int 0x15
 pop ds
 pop es
 popad
 jnc .wait_done
 push ax
 push dx
 push ds
 xor ax,ax
 mov ds,ax
 mov dx,[0x46C]
 mov ax,0xFFFF
.wait:
 cmp dx,[0x46C]
 jne .done
 dec ax
 jnz .wait
.done:
 pop ds
 pop dx
 pop ax
.wait_done:
 ret
; Flat FS exists only under CLI; original FS restored before BIOS/IRQs.
hda_flat:
 push eax
 mov ax,fs
 movzx eax,ax
 shl eax,4
 mov [hda_gdt+26],ax
 shr eax,16
 mov [hda_gdt+28],al
 sgdt [hda_old_gdtr]
 lgdt [hda_gdtr]
 mov eax,cr0
 or al,1
 mov cr0,eax
 jmp 0x10:.protected
.protected:
 mov ax,8
 mov fs,ax
 mov eax,cr0
 and al,0xFE
 mov cr0,eax
 jmp 0x4000:.real
.real:
 pop eax
 ret
hda_unflat:
 push eax
 mov eax,cr0
 or al,1
 mov cr0,eax
 jmp 0x10:.protected
.protected:
 mov ax,0x18
 mov fs,ax
 mov eax,cr0
 and al,0xFE
 mov cr0,eax
 jmp 0x4000:.real
.real:
 lgdt [hda_old_gdtr]
 pop eax
 ret
hda_read:
 pushf
 cli
 push fs
 call hda_flat
 mov eax,[fs:edi]
 call hda_unflat
 pop fs
 popf
 ret
hda_write:
 pushf
 cli
 push fs
 call hda_flat
 mov [fs:edi],eax
 call hda_unflat
 pop fs
 popf
 ret
hda_read8:
 pushf
 cli
 push fs
 call hda_flat
 movzx eax,byte [fs:edi]
 call hda_unflat
 pop fs
 popf
 ret
hda_read16:
 pushf
 cli
 push fs
 call hda_flat
 movzx eax,word [fs:edi]
 call hda_unflat
 pop fs
 popf
 ret
hda_write8:
 pushf
 cli
 push fs
 call hda_flat
 mov [fs:edi],al
 call hda_unflat
 pop fs
 popf
 ret
hda_write16:
 pushf
 cli
 push fs
 call hda_flat
 mov [fs:edi],ax
 call hda_unflat
 pop fs
 popf
 ret
align 8
hda_gdt: dq 0
 dq 0x00CF92000000FFFF
 dw 0xFFFF,0
 db 4,0x9A,0,0
 dw 0xFFFF,0
 db 0,0x92,0,0
hda_gdtr: dw 31
 dd 0x40000+hda_gdt
hda_old_gdtr: times 6 db 0
hda_sound_path: db '\SYSTEM\STARTUP.PCM',0
hda_sound3_path: db '\SYSTEM\STARTUP3.PCM',0
hda_sound4_path: db '\SYSTEM\STARTUP4.PCM',0
hda_pcm_paths: dw hda_sound_path,hda_sound2_path,hda_sound3_path,hda_sound4_path
hda_pcm_segments: dw 0x5000,0x6000,0x7100,0x8000
hda_addresses: dd 0x50000,0x60000,0x71000,0x80000
hda_lengths: times 4 dd 0
hda_dac_pcm: dd 0
hda_sound2_path: db '\SYSTEM\STARTUP2.PCM',0
hda_base: dd 0
hda_pci: dd 0
hda_old_command: dw 0
hda_pcm_len: dd 0
hda_half: dd 0
hda_stream: dw 0
hda_begin_tick: dw 0
hda_last_position: dd 0
hda_codec_id: dd 0
hda_pci_id: dd 0
hda_reason: db 0
hda_codec_mask: dw 0
hda_status: db 0
hda_wp: db 0
hda_codec: db 0
hda_node: db 0
hda_nodes: db 0
hda_groups: db 0
hda_pin: db 0
hda_dac: db 0
hda_depth: db 0
hda_amp_index: db 0
hda_afg_out_amp: dd 0
hda_afg_in_amp: dd 0
hda_afg_pcm: dd 0
hda_afg_format: dd 0
hda_visited: times 128 db 0
