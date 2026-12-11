; A process should be able to use all 8 of its local fds (stdin and stdout are already open as 1 and 2), and opening a 9th should fail cleanly.
; Also checks an invalid open mode (4) is rejected.
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db path '/dev/null',0
db sep ' ',0
db nl 10,0

; Bad mode - expect 0
mov r0 SyscallIdOpen
mov r1 path
mov r2 4
syscall
call putdec
mov r0 nl
call puts0

; Open until failure (at most 8 attempts) - expect 3 4 5 6 7 8 0
mov r5 8
label loop
push8 r5
mov r0 SyscallIdOpen
mov r1 path
mov r2 FdModeRO
syscall
push8 r0
call putdec
mov r0 sep
call puts0
pop8 r0
pop8 r5
cmp r0 r0 r0
skipneqz r0
jmp done
dec r5
cmp r0 r5 r5
skipeqz r0
jmp loop

label done
mov r0 nl
call puts0
mov r0 0
call exit
