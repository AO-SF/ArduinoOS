; Each int32 syscall (add/sub/mul/div with a 16 or 32 bit operand, shl, shr), printing the high and low 16 bits of each result
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

aw a 2
aw b 2
aw r 2
db sp ' ',0
db nl 10,0

; add16: 100000+50000
call seta
mov r0 SyscallIdInt32Add16
mov r1 a
mov r2 50000
syscall
call printa
; add32: 100000+0x00012345
call seta
call setb
mov r0 SyscallIdInt32Add32
mov r1 a
mov r2 b
syscall
call printa
; sub16: 100000-60000
call seta
mov r0 SyscallIdInt32Sub16
mov r1 a
mov r2 60000
syscall
call printa
; sub32: 100000-0x00012345 (wraps)
call seta
call setb
mov r0 SyscallIdInt32Sub32
mov r1 a
mov r2 b
syscall
call printa
; mul16: 100000*3
call seta
mov r0 SyscallIdInt32Mul16
mov r1 a
mov r2 3
syscall
call printa
; mul32: 100000*0x00012345 (wraps)
call seta
call setb
mov r0 SyscallIdInt32Mul32
mov r1 a
mov r2 b
syscall
call printa
; div16: 100000/7, remainder returned
call seta
mov r0 SyscallIdInt32Div16
mov r1 a
mov r2 7
syscall
call putdec
mov r0 sp
call puts0
call printa
; div32: 100000/0x00001234, remainder at r
call seta
mov r0 b
mov r1 0
store16 r0 r1
mov r0 b
inc2 r0
mov r1 0x1234
store16 r0 r1
mov r0 SyscallIdInt32Div32
mov r1 a
mov r2 b
mov r3 r
syscall
mov r0 r
inc2 r0
load16 r0 r0
call putdec
mov r0 sp
call puts0
call printa
; shl: 100000<<5
call seta
mov r0 SyscallIdInt32Shl
mov r1 a
mov r2 5
syscall
call printa
; shr: 100000>>9
call seta
mov r0 SyscallIdInt32Shr
mov r1 a
mov r2 9
syscall
call printa

mov r0 0
call exit

; a=100000 (0x000186A0, stored big endian like load16/store16)
label seta
mov r0 a
mov r1 1
store16 r0 r1
mov r0 a
inc2 r0
mov r1 0x86A0
store16 r0 r1
ret

; b=0x00012345
label setb
mov r0 b
mov r1 1
store16 r0 r1
mov r0 b
inc2 r0
mov r1 0x2345
store16 r0 r1
ret

label printa
mov r0 a
load16 r0 r0
call putdec
mov r0 sp
call puts0
mov r0 a
inc2 r0
load16 r0 r0
call putdec
mov r0 nl
call puts0
ret
