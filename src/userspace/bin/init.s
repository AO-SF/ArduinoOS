; init - run startup file followed by a shell, while continuing to run indefintely with pid 0

requireend lib/std/proc/exit.s
requireend lib/std/proc/forkexec.s
requireend lib/std/proc/forkexecwait.s

db ttyPath '/dev/ttyS0', 0
db startupPath '/etc/startup', 0
db shutdownPath '/etc/shutdown', 0
db shellPath '/bin/sh', 0

jmp start

; signal handler labels must be within first 256 bytes of executable, so put this function first
label suicideHandler
; call forkexecwait to run shutdown file and wait for it to complete
mov r0 1
mov r1 shutdownPath
call forkexecwait
; Exit ASAP
mov r0 0
call exit

; ensure we have pid 0 (otherwise init should already be running)
label start
mov r0 SyscallIdGetPid
syscall

skipeq r0 0
jmp error

; Register suicide signal handler
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdSuicide
mov r2 suicideHandler
syscall

; Open stdin and stdout (these will naturally use fds 1 and 2)
mov r0 SyscallIdOpen
mov r1 ttyPath
mov r2 FdModeRO ; read only for stdin
syscall

mov r0 SyscallIdOpen
mov r1 ttyPath
mov r2 FdModeWO ; write only for stdout
syscall

; call forkexecwait to run startup file and wait for it to complete
mov r0 1
mov r1 startupPath
call forkexecwait

; call forkexec to start shell - and start another whenever it exits (e.g. 'exit' or ctrl+d at the prompt), as otherwise nothing would read the terminal
label shellLoop
mov r0 1
mov r1 shellPath
call forkexec

; error forking?

skipneq r0 0
jmp error

; wait for the shell to exit
mov r1 r0
label shellWait
mov r0 SyscallIdWaitPid
mov r2 0 ; infinite timeout
syscall
mov r2 SyscallWaitpidStatusInterrupted

skipneq r0 r2
jmp shellWait

; pause for a second before starting another (so a shell which cannot start does not use all the CPU) - by waiting on our own pid, which never exits
mov r0 SyscallIdWaitPid
mov r1 0
mov r2 1
syscall
jmp shellLoop

; forkexec error
label error
mov r0 1
call exit
