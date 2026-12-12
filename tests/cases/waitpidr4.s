; waitpid (the library function) used to compare the syscall's result against r4 rather than the 'interrupted' status - so it called the syscall again if r4 happened to equal the child's exit status, losing it (and did not retry interrupted waits)
require lib/sys/sys.s

requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/waitpid.s
requireend lib/std/time/sleep.s

mov r0 SyscallIdFork
syscall
cmp r1 r0 r0
skipneqz r1
jmp child
; Parent - wait with r4 equal to the child's exit status, then print the status
mov r4 3
call waitpid
call putdec
mov r0 '\n'
call putc0
mov r0 0
call exit

label child
mov r0 1
call sleep
mov r0 3
call exit
