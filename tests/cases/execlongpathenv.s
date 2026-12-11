; exec with a PATH env var longer than the kernel allows should fail (returning to the caller) rather than silently dropping PATH
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db longPath '/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:/bin:',0
db shortPath '/bin:',0
db args 'echo',0,'ok',0
db failedStr 'exec failed',10,0

; Too long PATH
mov r0 SyscallIdEnvSetPath
mov r1 longPath
syscall
mov r0 SyscallIdExec
mov r1 2
mov r2 args
mov r3 1
syscall
mov r0 failedStr
call puts0

; Valid PATH (should succeed via PATH search)
mov r0 SyscallIdEnvSetPath
mov r1 shortPath
syscall
mov r0 SyscallIdExec
mov r1 2
mov r2 args
mov r3 1
syscall
mov r0 failedStr
call puts0

mov r0 0
call exit
