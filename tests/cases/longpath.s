; Syscalls given a path which is too long (>=PathMax bytes including terminator) should fail gracefully rather than reading past the kernel's buffer or using a truncated path.
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db longPath '/pppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppppp',0
; 63 chars + terminator = exactly PathMax, should still be accepted
db maxPath '/bin/../bin/../bin/../bin/../bin/../bin/../bin/../bin/../bin/sh',0
db nl 10,0

; open long path - expect 0 (FdInvalid)
mov r0 SyscallIdOpen
mov r1 longPath
mov r2 FdModeRO
syscall
call printr0

; fileexists/isdir long path - expect 0
mov r0 SyscallIdFileExists
mov r1 longPath
syscall
call printr0
mov r0 SyscallIdIsDir
mov r1 longPath
syscall
call printr0

; fileexists on maximum length path - expect 1
mov r0 SyscallIdFileExists
mov r1 maxPath
syscall
call printr0

mov r0 0
call exit

label printr0
call putdec
mov r0 nl
call puts0
ret
