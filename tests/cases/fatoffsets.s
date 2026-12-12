; Reads and writes to a FAT file at offsets which span cluster boundaries (the test image has 512 byte clusters).
; Accesses which started part way through a cluster and continued into the next used to use the wrong offset within the second cluster.
; Run with the path of BIG.TXT (1200 bytes of 21 byte lines, on clusters 2,5,3) as the argument.
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

require lib/sys/syscall.s
require lib/sys/io.s

db nlStr 10,0
db writeData 'XXXXXXXX'
aw offset32 2
ab fd 1
ab buf 33

; Open file given as argument
mov r0 SyscallIdArgvN
mov r1 1
syscall
mov r1 r0
mov r0 SyscallIdOpen
mov r2 FdModeRW
syscall
mov r1 fd
store8 r1 r0

; Read 32 bytes at offset 500 (spanning first and second clusters)
mov r0 500
call readAndPrint

; Write 8 bytes at offset 1020 (spanning second and third clusters)
mov r0 offset32
mov r1 0
store16 r0 r1
inc2 r0
mov r1 1020
store16 r0 r1
mov r0 SyscallIdWrite32
mov r1 fd
load8 r1 r1
mov r2 offset32
mov r3 writeData
mov r4 8
syscall

; Read back 32 bytes at offset 1010
mov r0 1010
call readAndPrint

mov r0 0
call exit

; readAndPrint(offset=r0) - reads 32 bytes at given offset and prints them followed by a newline
label readAndPrint
mov r1 offset32
mov r2 0
store16 r1 r2
inc2 r1
store16 r1 r0
mov r0 SyscallIdRead32
mov r1 fd
load8 r1 r1
mov r2 offset32
mov r3 buf
mov r4 32
syscall
mov r1 buf
add r1 r1 r0
mov r0 0
store8 r1 r0
mov r0 buf
call puts0
mov r0 nlStr
call puts0
ret
