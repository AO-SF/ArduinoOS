; RAM a process has not written to yet should read as zero, rather than containing whatever an earlier process left in /tmp
; Run with 'fill' to fill a buffer with non-zero bytes, then without to count how many non-zero bytes the buffer starts with
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

const Size 400

ab buf Size

; Grab argument
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipeqz r1
jmp fill

; Write last byte only, so the whole buffer is allocated, then count non-zero bytes
mov r0 buf
mov r1 Size
add r0 r0 r1
dec r0
mov r1 0
store8 r0 r1
mov r0 buf ; pointer
mov r2 0 ; count
label countLoop
load8 r1 r0
cmp r1 r1 r1
skipeqz r1
inc r2
inc r0
mov r1 buf
mov r3 Size
add r1 r1 r3
cmp r1 r0 r1
skipge r1
jmp countLoop
mov r0 r2
call putdec
mov r0 '\n'
call putc0
mov r0 0
call exit

; Fill buffer with 0xAA
label fill
mov r0 buf
mov r2 170
label fillLoop
store8 r0 r2
inc r0
mov r1 buf
mov r3 Size
add r1 r1 r3
cmp r1 r0 r1
skipge r1
jmp fillLoop
mov r0 0
call exit
