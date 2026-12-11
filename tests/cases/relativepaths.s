; File syscalls resolve relative paths against the process' working directory (pwd), and openat resolves them against an open directory.
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db binDir '/bin',0
db rootDir '/',0
db shName 'sh',0
db usrName 'usr',0
db upName '../usr/bin/man',0
db missingName 'nosuchfile',0
db absName '/dev/null',0
db shPath '/bin/sh',0
db nl 10,0

; pwd is /bin (shell's directory when the test starts)
; fileexists('sh') - expect 1
mov r0 SyscallIdFileExists
mov r1 shName
syscall
call printr0
; fileexists('../usr/bin/man') - expect 1
mov r0 SyscallIdFileExists
mov r1 upName
syscall
call printr0
; fileexists('nosuchfile') - expect 0
mov r0 SyscallIdFileExists
mov r1 missingName
syscall
call printr0

; change pwd to '/' and check 'usr' is a directory - expect 1
mov r0 SyscallIdEnvSetPwd
mov r1 rootDir
syscall
mov r0 SyscallIdIsDir
mov r1 usrName
syscall
call printr0

; openat: open /bin as a directory then 'sh' relative to it - expect non-zero fd
mov r0 SyscallIdOpen
mov r1 binDir
mov r2 FdModeRO
syscall
push8 r0
mov r1 r0
mov r0 SyscallIdOpenAt
mov r2 shName
mov r3 FdModeRO
syscall
cmp r1 r0 r0
mov r0 0
skipeqz r1
mov r0 1
call printr0
; openat 'nosuchfile' relative to /bin - expect 0
pop8 r1
push8 r1
mov r0 SyscallIdOpenAt
mov r2 missingName
mov r3 FdModeRO
syscall
call printr0
; openat with an absolute path ignores the dir fd - expect non-zero
pop8 r1
mov r0 SyscallIdOpenAt
mov r2 absName
mov r3 FdModeRO
syscall
cmp r1 r0 r0
mov r0 0
skipeqz r1
mov r0 1
call printr0
; openat relative to a non-directory fd (stdout) - expect 0
mov r0 SyscallIdOpenAt
mov r1 FdStdout
mov r2 shName
mov r3 FdModeRO
syscall
call printr0

mov r0 0
call exit

label printr0
call putdec
mov r0 nl
call puts0
ret
