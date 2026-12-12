; In raw mode, ctrl+c should only interrupt the process which turned raw mode on (so its handler runs and it carries on),
; not the shell waiting for it (which used to then kill it).
require lib/sys/sys.s

; register handler for Interrupt (must be within the first 256 bytes)
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdInterrupt
mov r2 handler
syscall
jmp main

label handler
push16 r0
push16 r1
push16 r2
push16 r3
push16 r4
mov r0 handledStr
call puts0
pop16 r4
pop16 r3
pop16 r2
pop16 r1
pop16 r0
ret

label main
mov r0 1
call cursesSetRaw
; read and print bytes until an 'x' (ctrl+c is not read; the handler interrupts the read, which then returns 0 bytes)
label loop
mov r0 SyscallIdRead
mov r1 FdStdin
mov r2 0
mov r3 byte
mov r4 1
syscall
cmp r0 r0 r0
skipneqz r0
jmp loop
mov r0 byte
load8 r0 r0
call putdec
mov r0 '\n'
call putc0
mov r0 byte
load8 r0 r0
mov r1 'x'
cmp r0 r0 r1
skipeq r0
jmp loop
mov r0 0
call exit

db handledStr 'interrupted\n',0
ab byte 1

requireend lib/curses/curses.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
