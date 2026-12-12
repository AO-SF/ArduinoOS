; cmps compares as signed 16 bit values (cmp as unsigned); prints one line per pair: lt le gt ge eq flags as 0/1
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

; pairs of values to compare (a then b)
dw pairs 65535,1, 1,65535, 32768,32767, 32767,32768, 65526,65516, 5,5, 0,65535, 65535,65535
const pairCount 8

ab i 1

mov r0 0
mov r1 i
store8 r1 r0
label loop
mov r1 i
load8 r1 r1
mov r2 4
mul r1 r1 r2
mov r2 pairs
add r1 r1 r2
load16 r3 r1 ; a
inc2 r1
load16 r4 r1 ; b
; signed, then unsigned for comparison (both compared before printing, which clobbers registers)
cmps r2 r3 r4
cmp r3 r3 r4
push16 r3
call printFlags
mov r0 ' '
call putc0
pop16 r2
call printFlags
mov r0 '\n'
call putc0
mov r1 i
load8 r0 r1
inc r0
store8 r1 r0
mov r1 pairCount
cmp r1 r0 r1
skipeq r1
jmp loop
mov r0 0
call exit

; printFlags(r2=cmp result) - prints lt le gt ge eq bits
label printFlags
mov r0 '0'
mov r1 r2
skiplt r1
jmp printFlagsLe
mov r0 '1'
label printFlagsLe
push16 r2
call putc0
pop16 r2
mov r0 '0'
mov r1 r2
skiple r1
jmp printFlagsGt
mov r0 '1'
label printFlagsGt
push16 r2
call putc0
pop16 r2
mov r0 '0'
mov r1 r2
skipgt r1
jmp printFlagsGe
mov r0 '1'
label printFlagsGe
push16 r2
call putc0
pop16 r2
mov r0 '0'
mov r1 r2
skipge r1
jmp printFlagsEq
mov r0 '1'
label printFlagsEq
push16 r2
call putc0
pop16 r2
mov r0 '0'
mov r1 r2
skipeq r1
jmp printFlagsDone
mov r0 '1'
label printFlagsDone
call putc0
ret
