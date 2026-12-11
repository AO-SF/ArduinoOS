; Paths containing a component starting with '..' (such as '/..foo') are not parent directory references, and used to hang the kernel when normalised.
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db dotPath '/..foo/../bin',0
db dotPath2 '/bin/..x',0
db nl 10,0

; isdir('/..foo/../bin') - expect 1
mov r0 SyscallIdIsDir
mov r1 dotPath
syscall
call printr0

; fileexists('/bin/..x') - expect 0
mov r0 SyscallIdFileExists
mov r1 dotPath2
syscall
call printr0

mov r0 0
call exit

label printr0
call putdec
mov r0 nl
call puts0
ret
