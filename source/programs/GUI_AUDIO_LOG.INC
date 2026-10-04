; Readable report for diagnosing the actual motherboard after boot.
hda_diagnostic:
 pushad
 push es
 push cs
 pop es
 mov di,hda_report
 mov si,hda_report_header
 call hda_report_text
 mov si,hda_label_stage
 movzx eax,byte [hda_status]
 call hda_report_number
 mov si,hda_label_reason
 movzx eax,byte [hda_reason]
 call hda_report_number
 mov si,hda_label_segment
 movzx eax,word [hda_execution_segment]
 call hda_report_number
 mov si,hda_label_memory
 movzx eax,word [hda_conventional_kib]
 call hda_report_number
 mov si,hda_label_pci
 mov eax,[hda_pci_id]
 call hda_report_number
 mov si,hda_label_bar
 mov eax,[hda_base]
 call hda_report_number
 mov si,hda_label_codec
 mov eax,[hda_codec_id]
 call hda_report_number
 mov si,hda_label_mask
 movzx eax,word [hda_codec_mask]
 call hda_report_number
 mov si,hda_label_pin
 movzx eax,byte [hda_pin]
 call hda_report_number
 mov si,hda_label_dac
 movzx eax,byte [hda_dac]
 call hda_report_number
 mov si,hda_label_caps
 mov eax,[hda_dac_pcm]
 call hda_report_number
 mov si,hda_label_dma
 mov eax,[hda_last_position]
 call hda_report_number
 mov si,hda_label_length
 mov eax,[hda_pcm_len]
 call hda_report_number
 mov si,hda_label_gcap
 mov eax,[hda_gcap]
 call hda_report_number
 mov si,hda_label_ctl
 mov eax,[hda_sdctl]
 call hda_report_number
 mov si,hda_label_cbl
 mov eax,[hda_cbl_read]
 call hda_report_number
 mov si,hda_label_lvi
 mov eax,[hda_lvi_read]
 call hda_report_number
 mov si,hda_label_fmt
 mov eax,[hda_fmt_read]
 call hda_report_number
 mov si,hda_label_bdl
 mov eax,[hda_bdl_read]
 call hda_report_number
 mov si,hda_label_cmd
 mov eax,[hda_command_read]
 call hda_report_number
 mov si,hda_label_pch
 movzx eax,byte [hda_pch_configured]
 call hda_report_number
 mov si,hda_label_devc_before
 movzx eax,word [hda_old_devc]
 call hda_report_number
 mov si,hda_label_tcsel_before
 movzx eax,byte [hda_old_tcsel]
 call hda_report_number
 mov si,hda_label_devc_active
 mov eax,[hda_devc_active]
 call hda_report_number
 mov si,hda_label_tcsel_active
 mov eax,[hda_tcsel_active]
 call hda_report_number
 mov si,hda_label_fifo_size
 mov eax,[hda_fifo_size]
 call hda_report_number
 mov si,hda_label_converter_format
 mov eax,[hda_converter_format]
 call hda_report_number
 mov si,hda_label_converter_stream
 mov eax,[hda_converter_stream]
 call hda_report_number
 mov si,hda_label_stopped
 mov eax,[hda_sdctl_after_stop]
 call hda_report_number
 mov si,hda_report_help
 call hda_report_text
 mov byte [di],0
 mov cx,di
 sub cx,hda_report
 mov di,hda_report
 mov si,hda_report_path
 mov ah,9
 int 0x60
 mov [hda_report_result],ax
 pop es
 popad
 ret
hda_report_text:
 lodsb
 test al,al
 jz .done
 stosb
 jmp hda_report_text
.done:
 ret
hda_report_number:
 push eax
 call hda_report_text
 pop eax
 mov cx,8
.digit:
 rol eax,4
 mov dl,al
 and dl,15
 add dl,'0'
 cmp dl,'9'
 jbe .store
 add dl,7
.store:
 mov [di],dl
 inc di
 loop .digit
 mov word [di],0x0A0D
 add di,2
 ret
hda_report_path: db '\SYSTEM\HDA.LOG',0
hda_report_header: db 'V-Gate HDA diagnostic v6; values are hexadecimal',13,10,0
hda_label_stage: db 'Stage: ',0
hda_label_reason: db 'Reason: ',0
hda_label_segment: db 'GE execution segment: ',0
hda_label_memory: db 'Conventional memory KiB (hex): ',0
hda_label_pci: db 'PCI device/vendor: ',0
hda_label_bar: db 'MMIO BAR: ',0
hda_label_codec: db 'Codec ID: ',0
hda_label_mask: db 'Codec mask: ',0
hda_label_pin: db 'Analog pin: ',0
hda_label_dac: db 'DAC node: ',0
hda_label_caps: db 'DAC PCM capabilities: ',0
hda_label_dma: db 'DMA position: ',0
hda_label_length: db 'PCM bytes: ',0
hda_label_gcap: db 'GCAP: ',0
hda_label_ctl: db 'Stream control/status: ',0
hda_label_cbl: db 'CBL readback: ',0
hda_label_lvi: db 'LVI readback: ',0
hda_label_fmt: db 'Format readback: ',0
hda_label_bdl: db 'BDL address readback: ',0
hda_label_cmd: db 'PCI command readback: ',0
hda_label_pch: db 'Intel PCH workaround applied: ',0
hda_label_devc_before: db 'Intel DEVC before setup: ',0
hda_label_tcsel_before: db 'Intel TCSEL before setup: ',0
hda_label_devc_active: db 'Intel DEVC during DMA: ',0
hda_label_tcsel_active: db 'Intel TCSEL during DMA: ',0
hda_label_fifo_size: db 'FIFO size readback: ',0
hda_label_converter_format: db 'Codec format readback: ',0
hda_label_converter_stream: db 'Codec stream readback: ',0
hda_label_stopped: db 'Stream control after stop: ',0
hda_report_help:
 db 'Stage 5 = DMA reached end; it does not prove audible output.',13,10
 db 'Reason 0=completed, 1=memory, 2=PCM file, 3=no PCI HDA,',13,10
 db '4=controller/rings, 5=codec communication, 6=analog route,',13,10
 db '7=stream setup, 8=DMA timeout, 9=stream reset, 10=GE segment, 11=DMA stop.',13,10,0
hda_report_result: dw 0xFFFF
hda_report: times 1536 db 0
