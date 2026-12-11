; Block device accesses must be clamped to the device's size.
; /dev/eeprom is 3072 bytes: a write overlapping the end should be truncated, and reads/writes beyond the end should do nothing.
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db path '/dev/eeprom',0
db buf 'XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX',0
db nl 10,0
aw fd 1

; open
mov r0 SyscallIdOpen
mov r1 path
mov r2 FdModeRW
syscall
mov r1 fd
store16 r1 r0

; write 64 bytes at 3070 - expect 2
mov r2 3070
call dowrite
; write at 40000 - expect 0
mov r2 40000
call dowrite
; read at 40000 - expect 0
mov r0 SyscallIdRead
mov r1 fd
load16 r1 r1
mov r2 40000
mov r3 buf
mov r4 64
syscall
call printr0

mov r0 0
call exit

; dowrite(offset=r2)
label dowrite
mov r0 SyscallIdWrite
mov r1 fd
load16 r1 r1
mov r3 buf
mov r4 64
syscall
call printr0
ret

label printr0
call putdec
mov r0 nl
call puts0
ret
