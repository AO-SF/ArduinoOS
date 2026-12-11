; A process sending a signal to itself should have its handler called.
; This used to be lost, as the kernel modified the (stale) proc data file while the process was running.
require lib/sys/sys.s

; register handler for User1 (must be within the first 256 bytes)
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdUser1
mov r2 handler
syscall
jmp main

; handler - print message and return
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
; send User1 to ourself
mov r0 SyscallIdGetPid
syscall
mov r1 r0
mov r0 SyscallIdSignal
mov r2 SignalIdUser1
syscall

; busy loop for a while so the signal is delivered before we exit
mov r5 1000
label loop
dec r5
cmp r4 r5 r5
skipeqz r4
jmp loop

mov r0 doneStr
call puts0
mov r0 0
call exit

db handledStr 'handled',10,0
db doneStr 'done',10,0

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
