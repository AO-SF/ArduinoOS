; A process which grows its RAM (causing the kernel to close, resize and re-open its proc file, possibly with a different fd) and then exits in the same tick
; used to cause the kernel to close the wrong fd and delete an uninitialised path (when RAM was a separate file whose fd was read from the stale proc data file).
; To get a different fd we wait until a background 'sleep 2' (started by the .in file) has exited and freed lower fds.
require lib/sys/syscall.s


; busy-wait until 4 seconds since boot without touching RAM
mov r4 4
label loop
mov r0 SyscallIdTimeMonotonic16s
syscall
cmp r1 r0 r4
skipge r1
jmp loop

; grow RAM then exit in the same tick
push16 r0
mov r0 SyscallIdExit
mov r1 0
syscall
