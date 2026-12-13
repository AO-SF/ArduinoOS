; exec right at the start of a program, so the instruction prefetch buffer still holds this program's
; first bytes when the new program starts at address 0 (it used to run those stale bytes)
require lib/sys/sys.s

mov r0 SyscallIdExec
mov r1 2
mov r2 args
mov r3 SyscallExecPathFlagLiteral
syscall
mov r0 SyscallIdExit
mov r1 1
syscall

db args '/bin/echo\0exec ok',0
