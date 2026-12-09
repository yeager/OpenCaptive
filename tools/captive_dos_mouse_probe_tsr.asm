; Diagnostic-only DOS TSR for exercising DOSBox-X mouse integration while
; guest execution is running. It never writes CAPPO memory. After the
; original startup window, it sends relative motion and button state through
; DOSBox-X's integration I/O register. Assemble into a temporary .COM file;
; do not ship the binary.

bits 16
org 0x100

; A local run observed the authentic Mission 0001 first dump at TSR tick 627.
; Start just after that boundary so CAPPO has initialized its navigation view.
; Diagnostic route probes can override the delay to click during orbit.
%ifndef STARTUP_TIMER_TICKS
%define STARTUP_TIMER_TICKS 650
%endif
%ifndef MOUSE_DX
%define MOUSE_DX 40
%endif
%ifndef MOUSE_DY
%define MOUSE_DY 20
%endif
%ifndef MOUSE_CLICK_DELAY_TICKS
%define MOUSE_CLICK_DELAY_TICKS 0
%endif
%ifdef MOUSE_POINTER_X
%ifndef MOUSE_POINTER_Y
%error "MOUSE_POINTER_Y must be provided with MOUSE_POINTER_X"
%endif
%endif
%ifdef MOUSE_POINTER_X2
%ifndef MOUSE_POINTER_Y2
%error "MOUSE_POINTER_Y2 must be provided with MOUSE_POINTER_X2"
%endif
%ifndef MOUSE_POINTER_X
%error "MOUSE_POINTER_X/Y must define the first click in a pointer sequence"
%endif
%endif
%ifdef MOUSE_POINTER_X3
%ifndef MOUSE_POINTER_Y3
%error "MOUSE_POINTER_Y3 must be provided with MOUSE_POINTER_X3"
%endif
%endif
%ifdef MOUSE_POINTER_X4
%ifndef MOUSE_POINTER_Y4
%error "MOUSE_POINTER_Y4 must be provided with MOUSE_POINTER_X4"
%endif
%endif
%ifdef CAPPO_WAIT_FOR_MAP_X
%ifndef CAPPO_WAIT_FOR_MAP_Y
%error "CAPPO_WAIT_FOR_MAP_Y must be provided with CAPPO_WAIT_FOR_MAP_X"
%endif
%ifndef CAPPO_WAIT_FOR_FRONT_TILE
%define CAPPO_WAIT_FOR_FRONT_TILE 0x44
%endif
%ifndef CAPPO_WAIT_FOR_CALLBACK
%define CAPPO_WAIT_FOR_CALLBACK 1
%endif
%ifndef CAPPO_NAV_DS
%error "CAPPO_NAV_DS must be provided with CAPPO_WAIT_FOR_MAP_X"
%endif
%assign CAPPO_WAIT_REQUIRED_MASK 0x03
%if CAPPO_WAIT_FOR_CALLBACK
%assign CAPPO_WAIT_REQUIRED_MASK CAPPO_WAIT_REQUIRED_MASK | 0x04
%endif
%if CAPPO_WAIT_FOR_FRONT_TILE != 0
%assign CAPPO_WAIT_REQUIRED_MASK CAPPO_WAIT_REQUIRED_MASK | 0x08
%endif
%ifdef CAPPO_WAIT_FOR_COMPONENT
%assign CAPPO_WAIT_REQUIRED_MASK CAPPO_WAIT_REQUIRED_MASK | 0x10
%endif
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

    inc word [cs:nav_ticks]
%ifdef CAPPO_WAIT_FOR_MAP_X
    cmp byte [cs:iris_started], 0
    jne .iris_events
    mov byte [cs:probe_wait_mask], 0
    push ax
    push es
    mov ax, [cs:nav_ds_override]
    or ax, ax
    jnz .nav_ds_ready
    mov ax, CAPPO_NAV_DS
.nav_ds_ready:
    mov es, ax
    cmp word [es:0x5E80], CAPPO_WAIT_FOR_MAP_X
    jne .wait_y
    or byte [cs:probe_wait_mask], 0x01
.wait_y:
    cmp word [es:0x5E82], CAPPO_WAIT_FOR_MAP_Y
    jne .wait_callback
    or byte [cs:probe_wait_mask], 0x02
.wait_callback:
%if CAPPO_WAIT_FOR_CALLBACK
    cmp word [es:0x8D5B], 0x44CE
    jne .wait_front_tile
    or byte [cs:probe_wait_mask], 0x04
.wait_front_tile:
%endif
%if CAPPO_WAIT_FOR_FRONT_TILE != 0
    cmp byte [es:(0x7CB3 + ((CAPPO_WAIT_FOR_MAP_Y + 1) * 64) + CAPPO_WAIT_FOR_MAP_X)], CAPPO_WAIT_FOR_FRONT_TILE
    jne .wait_component
    or byte [cs:probe_wait_mask], 0x08
.wait_component:
%endif
%ifdef CAPPO_WAIT_FOR_COMPONENT
    cmp word [es:0x8DB7], CAPPO_WAIT_FOR_COMPONENT
    jne .wait_complete
    or byte [cs:probe_wait_mask], 0x10
.wait_complete:
%endif
    cmp byte [cs:probe_wait_mask], CAPPO_WAIT_REQUIRED_MASK
    jne .not_iris_position
    mov ax, [cs:nav_ticks]
    mov [cs:iris_start_tick], ax
    mov byte [cs:iris_started], 1
.not_iris_position:
    pop es
    pop ax
    cmp byte [cs:iris_started], 0
    je .done
.iris_events:
    mov ax, [cs:nav_ticks]
    sub ax, [cs:iris_start_tick]
    cmp ax, MOUSE_CLICK_DELAY_TICKS
    je .button_down
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 5
    je .button_up
%ifdef MOUSE_POINTER_X2
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 10
    je .button2_down
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 15
    je .button2_up
%endif
%ifdef MOUSE_POINTER_X3
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 20
    je .button3_down
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 25
    je .button3_up
%endif
%ifdef MOUSE_POINTER_X4
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 30
    je .button4_down
    cmp ax, MOUSE_CLICK_DELAY_TICKS + 35
    je .button4_up
%endif
    jmp .done
%else
    mov ax, [cs:nav_ticks]
    cmp ax, STARTUP_TIMER_TICKS
    je .move_x
    cmp ax, STARTUP_TIMER_TICKS + 5
    je .move_y
    cmp ax, STARTUP_TIMER_TICKS + 10
    je .button_down
    cmp ax, STARTUP_TIMER_TICKS + 15
    je .button_up
%ifdef MOUSE_POINTER_X2
    cmp ax, STARTUP_TIMER_TICKS + 20
    je .button2_down
    cmp ax, STARTUP_TIMER_TICKS + 25
    je .button2_up
%endif
%ifdef MOUSE_POINTER_X3
    cmp ax, STARTUP_TIMER_TICKS + 30
    je .button3_down
    cmp ax, STARTUP_TIMER_TICKS + 35
    je .button3_up
%endif
%ifdef MOUSE_POINTER_X4
    cmp ax, STARTUP_TIMER_TICKS + 40
    je .button4_down
    cmp ax, STARTUP_TIMER_TICKS + 45
    je .button4_up
%endif
    jmp .done
%endif

.move_x:
    call send_mouse_x
    or byte [cs:probe_state], 1
    jmp .done
.move_y:
    call send_mouse_y
    or byte [cs:probe_state], 2
    jmp .done
.button_down:
%ifdef MOUSE_POINTER_X
    ; Diagnostic-only: place the DOS mouse driver pointer through the
    ; original INT 33h API before delivering the emulated button event.
    ; This distinguishes a real CAPPO hit-test from a paused debugger click
    ; whose pointer never moved. It does not write CAPPO memory.
    mov ax, 0x0004
    mov cx, MOUSE_POINTER_X
    mov dx, MOUSE_POINTER_Y
    int 0x33
    call save_mouse_state
%endif
    mov eax, 0x00000880
    call write_mouse_register
%ifdef MOUSE_POINTER_X
    ; Read the DOS driver's button state after the integration event has been
    ; delivered. The earlier pre-event sample could only prove pointer setup.
    call save_mouse_state
%endif
    or byte [cs:probe_state], 4
    jmp .done
.button_up:
    mov eax, 0x00000800
    call write_mouse_register
%ifdef MOUSE_POINTER_X
    ; Record the state after release as well; the latest sample must not be
    ; the preceding button-down event.
    call save_mouse_state
%endif
    or byte [cs:probe_state], 8
    jmp .done

%ifdef MOUSE_POINTER_X2
.button2_down:
    mov ax, 0x0004
    mov cx, MOUSE_POINTER_X2
    mov dx, MOUSE_POINTER_Y2
    int 0x33
    call save_mouse_state
    mov eax, 0x00000880
    call write_mouse_register
    call save_mouse_state
    inc byte [cs:iris_sequence_steps]
    jmp .done
.button2_up:
    mov eax, 0x00000800
    call write_mouse_register
    call save_mouse_state
    inc byte [cs:iris_sequence_steps]
    jmp .done
%endif

%ifdef MOUSE_POINTER_X3
.button3_down:
    mov ax, 0x0004
    mov cx, MOUSE_POINTER_X3
    mov dx, MOUSE_POINTER_Y3
    int 0x33
    call save_mouse_state
    mov eax, 0x00000880
    call write_mouse_register
    call save_mouse_state
    inc byte [cs:iris_sequence_steps]
    jmp .done
.button3_up:
    mov eax, 0x00000800
    call write_mouse_register
    call save_mouse_state
    inc byte [cs:iris_sequence_steps]
    jmp .done
%endif

%ifdef MOUSE_POINTER_X4
.button4_down:
    mov ax, 0x0004
    mov cx, MOUSE_POINTER_X4
    mov dx, MOUSE_POINTER_Y4
    int 0x33
    call save_mouse_state
    mov eax, 0x00000880
    call write_mouse_register
    call save_mouse_state
    inc byte [cs:iris_sequence_steps]
    jmp .done
.button4_up:
    mov eax, 0x00000800
    call write_mouse_register
    call save_mouse_state
    inc byte [cs:iris_sequence_steps]
    jmp .done
%endif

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

send_mouse_x:
%if MOUSE_DX > 0
    mov eax, (((MOUSE_DX + 1) << 24) | 0x0900)
    jmp write_mouse_register
%elif MOUSE_DX < 0
    mov cx, -MOUSE_DX
.negative_x:
    mov eax, 0x00000900            ; one authentic -1 mickey step
    call write_mouse_register
    loop .negative_x
%endif
    ret

send_mouse_y:
%if MOUSE_DY > 0
    mov eax, (((MOUSE_DY + 1) << 24) | 0x0A00)
    jmp write_mouse_register
%elif MOUSE_DY < 0
    mov cx, -MOUSE_DY
.negative_y:
    mov eax, 0x00000A00            ; one authentic -1 mickey step
    call write_mouse_register
    loop .negative_y
%endif
    ret

%ifdef MOUSE_POINTER_X
save_mouse_state:
    push ax
    push bx
    push cx
    push dx
    push ds
    push cs
    pop ds
    mov ax, 0x0003
    int 0x33
    mov [probe_int33_buttons], bx
    mov [probe_int33_x], cx
    mov [probe_int33_y], dx
    pop ds
    pop dx
    pop cx
    pop bx
    pop ax
    ret
%endif

write_mouse_register:
    push ax
    push dx
    push eax
    mov eax, 0x00804200
    mov dx, 0x28
    out dx, al
    shr eax, 8
    out dx, al
    shr eax, 8
    out dx, al
    shr eax, 8
    out dx, al
    pop eax
    mov dx, 0x29
    out dx, al
    shr eax, 8
    out dx, al
    shr eax, 8
    out dx, al
    shr eax, 8
    out dx, al
    pop dx
    pop ax
    ret

old_timer       dd 0
nav_ticks       dw 0
probe_magic     db 'OCMOUSE1'
probe_state     db 0
probe_int33_buttons dw 0
probe_int33_x  dw 0
probe_int33_y  dw 0
iris_sequence_steps db 0
iris_started    db 0
iris_start_tick dw 0
; Filled by the read-only DOSBox-X harness after it reads this run's CAPPO DS.
nav_ds_override dw 0
probe_wait_mask db 0
resident_end:
; Include the 256-byte PSP before the COM image in DOS's resident-size count.
resident_paragraphs equ (resident_end - $$ + 0x10F) / 16
