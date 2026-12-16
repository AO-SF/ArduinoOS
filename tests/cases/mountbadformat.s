; The mount syscall must fail for an unknown format (before, it reported success without mounting anything, keeping a mount slot and the device open),
; including formats above 255 (which the Arduino's 8 bit enums would otherwise wrap round to a valid one)
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db dev '/etc/startup',0
db dir '/media/x',0
db nl 10,0

mov r1 9
call domount
mov r1 255
call domount
mov r1 256
call domount
mov r1 0xFFFF
call domount

mov r0 0
call exit

; domount(format=r1) - prints the result
label domount
mov r0 SyscallIdMount
mov r2 dev
mov r3 dir
syscall
call putdec
mov r0 nl
call puts0
ret
