; Syscalls taking a pid or fd must check the whole 16 bit register rather than the low 8 bits (before, write to fd 258 wrote to
; fd 2, getpidpath 257 gave pid 1's path, argvn 257 gave argv[1], and getpathglobal with a global fd of 64-255 read past the kernel's fd table).
; Each test prints its result in decimal: all should be 0.
requireend lib/std/io/fputdec.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

ab buf 64

; write 2 bytes to local fd 258 (which was stdout)
mov r0 SyscallIdWrite
mov r1 258
mov r2 0
mov r3 text
mov r4 2
syscall
call show
; getpidpath 257
mov r0 SyscallIdGetPidPath
mov r1 257
mov r2 buf
syscall
call show
; getpidstate 257
mov r0 SyscallIdGetPidState
mov r1 257
mov r2 buf
syscall
call show
; getpidfdn pid 257 fd 1, then pid 0 fd 257
mov r0 SyscallIdGetPidFdN
mov r1 257
mov r2 1
syscall
call show
mov r0 SyscallIdGetPidFdN
mov r1 0
mov r2 257
syscall
call show
; getpathglobal 100, then 257
mov r0 SyscallIdGetPathGlobal
mov r1 100
mov r2 buf
syscall
call show
mov r0 SyscallIdGetPathGlobal
mov r1 257
mov r2 buf
syscall
call show
; getpidram 257 (pid 1 exists)
mov r0 SyscallIdGetPidRam
mov r1 257
syscall
call show
; argvn 257 (argv[1] exists, see the .in file)
mov r0 SyscallIdArgvN
mov r1 257
syscall
call show
mov r0 '\n'
call putc0
mov r0 0
call exit

label show
call putdec
mov r0 ' '
call putc0
ret

db text 'X\n'
