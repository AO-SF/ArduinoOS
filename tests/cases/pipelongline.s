; writes a 400 character line then a short one, to test reading lines through a pipe which are longer than both the pipe's
; buffer and the chunks readline copies them into the process with (so the reader has to wait part way through)
require lib/sys/sys.s

mov r4 8
label loop
push8 r4
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
mov r3 chunk
mov r4 50
syscall
pop8 r4
dec r4
cmp r0 r4 r4
skipeqz r0
jmp loop

mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
mov r3 tail
mov r4 7
syscall

mov r0 SyscallIdExit
mov r1 0
syscall

db chunk 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWX'
db tail '\nshort\n'
