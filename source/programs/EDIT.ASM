; Native editor launcher. The shared system editor service supplies FAT16
; storage and text input; GE redirects its console into the terminal window.
%include "programs/VGE.INC"
vge_header start
start:
    mov ah, 5
    int 0x60
    vge_exit
vge_end
