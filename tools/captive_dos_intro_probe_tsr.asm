; Diagnostic-only TSR that enters the original Captive INTRO choices during
; normal DOSBox-X runtime. It queues BIOS keyboard events in the standard
; 0040h ring buffer; it never writes game memory or game files.
; Assemble into a temporary .COM file and keep it outside the repository.

bits 16
org 0x100

%ifndef INTRO_DELAY_TICKS
; CAPTIVE.BAT loads the INTRO prompt after the TSR has already become
; resident. Leave enough guest time for the video-mode keyboard reader to be
; ready before queuing its first BIOS key; shorter delays can lose that key.
%define INTRO_DELAY_TICKS 600
%endif
%ifndef KEY_DELAY_TICKS
; The debugger harness spends 24 ticks on each make and each break scan.
; BIOS ring-buffer insertion has no break event, so preserve the same 48-tick
; spacing between successive key presses.
%define KEY_DELAY_TICKS 48
%endif
%ifndef FILEPLAY_DELAY_TICKS
%define FILEPLAY_DELAY_TICKS 120
%endif
%ifndef CAPPO_DELAY_TICKS
%define CAPPO_DELAY_TICKS 240
%endif

start:
    cli
    xor ax, ax
    mov es, ax
    mov ax, [es:0x70]             ; INT 1Ch vector offset
    mov [cs:old_timer], ax
    mov ax, [es:0x72]             ; INT 1Ch vector segment
    mov [cs:old_timer + 2], ax

    push cs
    pop ds
    mov dx, timer_handler
    mov ax, 0x251C
    int 0x21
    sti

    mov dx, resident_paragraphs
    mov ax, 0x3100                ; DOS keep-process-resident
    int 0x21

timer_handler:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    push ds
    push es
    pushf
    call far [cs:old_timer]

    cmp byte [cs:finished], 0
    jne .done
    inc word [cs:tick_count]
    cmp word [cs:delay_count], 0
    jne .count_delay

    mov si, [cs:key_index]
    cmp si, key_count
    jae .space_wait
    mov bx, si
    shl bx, 1
    mov ax, [cs:key_events + bx]
    call queue_bios_key
    inc word [cs:key_index]
    mov word [cs:delay_count], KEY_DELAY_TICKS
    jmp .done

.space_wait:
    cmp byte [cs:space_sent], 0
    jne .del_wait
    cmp byte [cs:fileplay_wait_started], 0
    jne .queue_space
    mov byte [cs:fileplay_wait_started], 1
    mov word [cs:delay_count], FILEPLAY_DELAY_TICKS
    jmp .done
.queue_space:
    mov ax, 0x3920                ; ASCII space / XT scan 39
    call queue_bios_key
    mov byte [cs:space_sent], 1
    mov word [cs:delay_count], FILEPLAY_DELAY_TICKS
    jmp .done

.del_wait:
    cmp byte [cs:del_sent], 0
    jne .finish_wait
    mov ax, 0x5300                ; BIOS ASCII 00 / XT scan 53 (DEL)
    call queue_bios_key
    mov byte [cs:del_sent], 1
    mov word [cs:delay_count], CAPPO_DELAY_TICKS
    jmp .done

.finish_wait:
    mov byte [cs:finished], 1
    jmp .done

.count_delay:
    dec word [cs:delay_count]

.done:
    pop es
    pop ds
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    iret

; AX = BIOS key word (ASCII in AH, scan byte in AL), as stored in the BDA.
queue_bios_key:
    push ax
    push bx
    push dx
    push es
    mov dx, ax
    mov ax, 0x0040
    mov es, ax
    mov bx, [es:0x001C]           ; tail
    mov ax, bx
    add ax, 2
    cmp ax, 0x003E
    jb .have_next
    mov ax, 0x001E
.have_next:
    cmp ax, [es:0x001A]           ; head; reject a full ring
    je .full
    mov [es:bx], dx
    mov [es:0x001C], ax
.full:
    pop es
    pop dx
    pop bx
    pop ax
    ret

old_timer       dd 0
tick_count      dw 0
delay_count     dw INTRO_DELAY_TICKS
key_index       dw 0
fileplay_wait_started db 0
space_sent      db 0
del_sent        db 0
finished        db 0
key_events:
    dw 0x0231                      ; '1'
    dw 0x1C0D                      ; Enter
    dw 0x0434                      ; '4'
    dw 0x1C0D                      ; Enter
    dw 0x0433                      ; '3'
    dw 0x1C0D                      ; Enter
    dw 0x0433                      ; '3'
    dw 0x1C0D                      ; Enter
key_count equ ($ - key_events) / 2
resident_end:
resident_paragraphs equ (resident_end - $$ + 0x10F) / 16
