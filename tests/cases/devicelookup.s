; Paths must be resolved to the device whose mount point matches whole path components
; ('/usr/man' is mounted, but '/usr/manx' should not be treated as part of it).
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db p1 '/usr/manx',0
db p2 '/usr/man',0
db p3 '/usr/bin/man',0
db nl 10,0

; isdir(/usr/manx) - expect 0
mov r0 SyscallIdIsDir
mov r1 p1
syscall
call printr0
; isdir(/usr/man) - expect 1
mov r0 SyscallIdIsDir
mov r1 p2
syscall
call printr0
; fileexists(/usr/bin/man) - expect 1
mov r0 SyscallIdFileExists
mov r1 p3
syscall
call printr0

mov r0 0
call exit

label printr0
call putdec
mov r0 nl
call puts0
ret
