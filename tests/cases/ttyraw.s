; Terminal raw mode: bytes (including backspace 127, CR, ctrl+d) are read unchanged, one at a time without waiting for a newline.
; Exits without turning raw mode off, which the kernel should then do itself (so the shell still works).
require lib/sys/sys.s

requireend lib/curses/curses.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

ab byte 1
ab count 1

mov r0 1
call cursesSetRaw
mov r0 0
mov r1 count
store8 r1 r0
label loop
mov r0 SyscallIdRead
mov r1 FdStdin
mov r2 0
mov r3 byte
mov r4 1
syscall
mov r0 byte
load8 r0 r0
call putdec
mov r0 ' '
call putc0
mov r1 count
load8 r0 r1
inc r0
store8 r1 r0
mov r1 6
cmp r1 r0 r1
skipeq r1
jmp loop
mov r0 '\n'
call putc0
mov r0 0
call exit
