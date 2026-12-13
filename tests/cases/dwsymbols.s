; dw/db lists can contain symbols (labels, other data, constants) as well as numbers (decimal, negative or hex) and strings
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

const Seven 7
dw handlers handlerA,handlerB, handlerC ; jump table of labels
dw misc Seven,0x10,-1,greeting
db bytes Seven,'x'0x41,255
db greeting 'hi\n',0

; call each handler through the table
mov r0 0
label loop
push16 r0
mov r1 handlers
add r1 r1 r0
add r1 r1 r0
load16 r1 r1
call r1
pop16 r0
inc r0
mov r1 3
cmp r1 r0 r1
skipeq r1
jmp loop

; print misc words: 7 16 65535, then the string pointed to
mov r1 misc
load16 r0 r1
call putdec
mov r0 ' '
call putc0
mov r1 misc
inc2 r1
load16 r0 r1
call putdec
mov r0 ' '
call putc0
mov r1 misc
inc4 r1
load16 r0 r1
call putdec
mov r0 ' '
call putc0
mov r1 misc
inc6 r1
load16 r0 r1
call puts0

; print bytes: 7 120 65 255
mov r4 0
label byteLoop
mov r1 bytes
add r1 r1 r4
load8 r0 r1
push16 r4
call putdec
mov r0 ' '
call putc0
pop16 r4
inc r4
mov r1 4
cmp r1 r4 r1
skipeq r1
jmp byteLoop
mov r0 '\n'
call putc0
mov r0 0
call exit

label handlerA
mov r0 'A'
call putc0
ret
label handlerB
mov r0 'B'
call putc0
ret
label handlerC
mov r0 'C'
call putc0
mov r0 '\n'
call putc0
ret
