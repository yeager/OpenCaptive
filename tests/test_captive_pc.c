#include "captive_pc.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Two small DOS programs written for this test stand in for the game:
bits 16
cpu 186
org 0
start:
  push cs
  pop ds
  mov ah,4Ah          ; shrink (ES = PSP)
  mov bx,40h
  int 21h
  jc fail
  mov ax,cs
  mov es,ax
  mov dx,child        ; run GM.EXE, which leaves 77 at 0:4F8
  mov bx,0
  mov ax,4B00h
  int 21h
  jc fail
  xor ax,ax
  mov es,ax
  cmp word [es:4F8h],77
  jne fail
  mov ah,48h          ; the whole of memory is too much
  mov bx,0FFFFh
  int 21h
  jnc fail
  mov ah,48h
  mov bx,100h
  int 21h
  jc fail
  mov es,ax
  mov ah,49h
  int 21h
  jc fail
  mov ax,0A000h
  mov es,ax
  mov byte [es:321],5
  mov dx,3C8h
  mov al,5
  out dx,al
  inc dx
  mov al,63
  out dx,al
  mov al,0
  out dx,al
  mov al,21
  out dx,al
  mov ax,2509h        ; keyboard handler
  mov dx,keys
  int 21h
  mov ax,2508h        ; timer handler
  mov dx,timer
  int 21h
  mov al,36h
  out 43h,al
  mov ax,11932        ; 100 a second
  out 40h,al
  mov al,ah
  out 40h,al
  sti
.wait:
  cmp byte [last],0
  je .wait
  mov ah,3Ch          ; save the key and the ticks
  xor cx,cx
  mov dx,save
  int 21h
  jc fail
  mov bx,ax
  mov ah,40h
  mov cx,3
  mov dx,last
  int 21h
  jc fail
  mov ah,3Eh
  int 21h
  jc fail
  mov ax,3D00h
  mov dx,nofile
  int 21h
  jnc fail
  mov ax,5
  xor bx,bx
  int 33h             ; the button was pressed once
  cmp bx,1
  jne fail
  mov ax,4C00h
  int 21h
fail:
  mov ah,0FFh         ; not a DOS call: the machine reports it
  int 21h
keys:
  push ax
  in al,60h
  mov [cs:last],al
  mov al,20h
  out 20h,al
  pop ax
  iret
timer:
  push ax
  inc word [cs:ticks]
  mov al,20h
  out 20h,al
  pop ax
  iret
child db "GM.EXE",0
save db "TEST.SAV",0
nofile db "NONE",0
last db 0
ticks dw 0
 */
static const uint8_t main_code[] = {
    0x0E, 0x1F, 0xB4, 0x4A, 0xBB, 0x40, 0x00, 0xCD, 0x21, 0x73, 0x03, 0xE9, 0xBD, 0x00, 0x8C, 0xC8,
    0x8E, 0xC0, 0xBA, 0xE8, 0x00, 0xBB, 0x00, 0x00, 0xB8, 0x00, 0x4B, 0xCD, 0x21, 0x73, 0x03, 0xE9,
    0xA9, 0x00, 0x31, 0xC0, 0x8E, 0xC0, 0x26, 0x83, 0x3E, 0xF8, 0x04, 0x4D, 0x74, 0x03, 0xE9, 0x9A,
    0x00, 0xB4, 0x48, 0xBB, 0xFF, 0xFF, 0xCD, 0x21, 0x72, 0x03, 0xE9, 0x8E, 0x00, 0xB4, 0x48, 0xBB,
    0x00, 0x01, 0xCD, 0x21, 0x73, 0x03, 0xE9, 0x82, 0x00, 0x8E, 0xC0, 0xB4, 0x49, 0xCD, 0x21, 0x72,
    0x7A, 0xB8, 0x00, 0xA0, 0x8E, 0xC0, 0x26, 0xC6, 0x06, 0x41, 0x01, 0x05, 0xBA, 0xC8, 0x03, 0xB0,
    0x05, 0xEE, 0x42, 0xB0, 0x3F, 0xEE, 0xB0, 0x00, 0xEE, 0xB0, 0x15, 0xEE, 0xB8, 0x09, 0x25, 0xBA,
    0xCF, 0x00, 0xCD, 0x21, 0xB8, 0x08, 0x25, 0xBA, 0xDC, 0x00, 0xCD, 0x21, 0xB0, 0x36, 0xE6, 0x43,
    0xB8, 0x9C, 0x2E, 0xE6, 0x40, 0x88, 0xE0, 0xE6, 0x40, 0xFB, 0x80, 0x3E, 0xFD, 0x00, 0x00, 0x74,
    0xF9, 0xB4, 0x3C, 0x31, 0xC9, 0xBA, 0xEF, 0x00, 0xCD, 0x21, 0x72, 0x2F, 0x89, 0xC3, 0xB4, 0x40,
    0xB9, 0x03, 0x00, 0xBA, 0xFD, 0x00, 0xCD, 0x21, 0x72, 0x21, 0xB4, 0x3E, 0xCD, 0x21, 0x72, 0x1B,
    0xB8, 0x00, 0x3D, 0xBA, 0xF8, 0x00, 0xCD, 0x21, 0x73, 0x11, 0xB8, 0x05, 0x00, 0x31, 0xDB, 0xCD,
    0x33, 0x83, 0xFB, 0x01, 0x75, 0x05, 0xB8, 0x00, 0x4C, 0xCD, 0x21, 0xB4, 0xFF, 0xCD, 0x21, 0x50,
    0xE4, 0x60, 0x2E, 0xA2, 0xFD, 0x00, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF, 0x50, 0x2E, 0xFF, 0x06,
    0xFE, 0x00, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF, 0x47, 0x4D, 0x2E, 0x45, 0x58, 0x45, 0x00, 0x54,
    0x45, 0x53, 0x54, 0x2E, 0x53, 0x41, 0x56, 0x00, 0x4E, 0x4F, 0x4E, 0x45, 0x00, 0x00, 0x00, 0x00,
};
/* mov word [0:4F8h],77 and exit */
static const uint8_t child_code[] = {
    0x31, 0xC0, 0x8E, 0xD8, 0xC7, 0x06, 0xF8, 0x04, 0x4D, 0x00, 0xB8, 0x00, 0x4C, 0xCD, 0x21,
};

static uint8_t saved[16];
static size_t saved_size;
static int saves;
static bool missing_child, allow_save = true;

/* A plain EXE file around the code: 32-byte header, 256 bytes of stack. */
static uint8_t *make_exe(const uint8_t *code, size_t code_size, size_t *size) {
    *size = 32 + code_size;
    uint8_t *exe = calloc(1, *size);
    assert(exe);
    uint16_t header[14] = { 0x5A4D, (uint16_t)(*size % 512), (uint16_t)((*size + 511) / 512),
                            0, 2, 0x40, 0xFFFF, (uint16_t)((code_size + 15) / 16), 256,
                            0, 0, 0, 28, 0 };
    for (int i = 0; i < 14; i++) {
        exe[i * 2] = (uint8_t)header[i];
        exe[i * 2 + 1] = (uint8_t)(header[i] >> 8);
    }
    memcpy(exe + 32, code, code_size);
    return exe;
}

static uint8_t *read_file(void *user, const char *name, size_t *size) {
    assert(user == saved);
    if (!strcmp(name, "CAPPO.EXE")) return make_exe(main_code, sizeof(main_code), size);
    if (!strcmp(name, "GM.EXE") && !missing_child)
        return make_exe(child_code, sizeof(child_code), size);
    return NULL;
}

static bool write_file(void *user, const char *name, const uint8_t *data, size_t size) {
    assert(user == saved && !strcmp(name, "TEST.SAV") && size <= sizeof(saved));
    memcpy(saved, data, size);
    saved_size = size;
    saves++;
    return allow_save;
}

static const CaptivePcFiles files = { saved, read_file, write_file };

static void test_program_runs(void) {
    CaptivePc *pc = captive_pc_create(&files, false, 44100, true, true);
    assert(pc && captive_pc_program(pc) != 0);
    captive_pc_mouse(pc, 10, 10, true, false);
    captive_pc_mouse(pc, 10, 10, false, false);
    for (int i = 0; i < 10; i++)
        if (captive_pc_run(pc, 0.1) != CAPTIVE_PC_RUNNING) {
            fprintf(stderr, "%s, child left %u\n", captive_pc_error(pc), captive_pc_memory(pc)[0x4F8]);
            abort();
        }
    static uint32_t pixels[CAPTIVE_PC_WIDTH * CAPTIVE_PC_HEIGHT];
    captive_pc_picture(pc, pixels);
    assert(pixels[321] == 0xFFFF0055u && pixels[320] == 0xFF000000u);
    static int16_t samples[50000];
    size_t made = captive_pc_audio(pc, samples, 50000);
    assert(made >= 32000 && made <= 44200); /* the queue holds 32768 */

    captive_pc_key(pc, 0x48, true);
    CaptivePcStatus status = CAPTIVE_PC_RUNNING;
    for (int i = 0; i < 10 && status == CAPTIVE_PC_RUNNING; i++) status = captive_pc_run(pc, 0.02);
    if (status != CAPTIVE_PC_ENDED) printf("%s\n", captive_pc_error(pc));
    assert(status == CAPTIVE_PC_ENDED && saves == 1);
    assert(saved_size == 3 && saved[0] == 0x48);
    int ticks = saved[1] | saved[2] << 8;
    assert(ticks >= 98 && ticks <= 104);
    /* Nothing more happens, and that is no error. */
    assert(captive_pc_run(pc, 0.1) == CAPTIVE_PC_ENDED);
    captive_pc_destroy(pc);
}

static void test_missing_and_failing_files(void) {
    missing_child = true;
    CaptivePc *pc = captive_pc_create(&files, false, 44100, true, true);
    assert(pc && captive_pc_run(pc, 0.1) == CAPTIVE_PC_FAILED);
    assert(strstr(captive_pc_error(pc), "GM.EXE"));
    captive_pc_destroy(pc);
    missing_child = false;

    /* The title program is not there at all. */
    pc = captive_pc_create(&files, true, 44100, true, true);
    assert(pc && captive_pc_run(pc, 0.1) == CAPTIVE_PC_FAILED);
    assert(strstr(captive_pc_error(pc), "FILEPLAY.EXE"));
    captive_pc_destroy(pc);

    /* A saved game that cannot be written is reported to the program, which
     * answers with a call DOS does not have. */
    allow_save = false;
    pc = captive_pc_create(&files, false, 44100, false, false);
    captive_pc_mouse(pc, 10, 10, true, false);
    assert(captive_pc_run(pc, 0.05) == CAPTIVE_PC_RUNNING); /* its key handler is in place */
    captive_pc_key(pc, 0x48, true);
    assert(pc && captive_pc_run(pc, 0.1) == CAPTIVE_PC_FAILED);
    assert(strstr(captive_pc_error(pc), "FF"));
    captive_pc_destroy(pc);
    allow_save = true;
    assert(!captive_pc_create(NULL, false, 44100, true, true));
    captive_pc_destroy(NULL);
}

int main(void) {
    test_program_runs();
    test_missing_and_failing_files();
    printf("All captive_pc tests passed\n");
    return 0;
}
