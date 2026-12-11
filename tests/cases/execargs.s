; exec with arguments too long to fit in the kernel's buffers should fail (returning to the caller) rather than overflowing them
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

; 7 arguments of 63 bytes each (including terminator) - more than the 256 byte argv buffer
db args1 '/bin/true',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0
; 252 bytes of arguments which fit in the argv buffer, but not alongside pwd and path (255 bytes max)
db args2 '/bin/true',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0,'bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb',0
db failedStr 'exec failed',10,0

mov r0 SyscallIdExec
mov r1 7
mov r2 args1
mov r3 0
syscall
mov r0 failedStr
call puts0

mov r0 SyscallIdExec
mov r1 5
mov r2 args2
mov r3 0
syscall
mov r0 failedStr
call puts0

mov r0 0
call exit
