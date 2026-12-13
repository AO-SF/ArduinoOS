; ALU instructions with a constant operand, and loads/stores at absolute addresses
; (prints one line for each, compare with the expected output by hand: see the comments)
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

const seven 7
ab bigArray 600 ; so the variables after it are beyond RAM which exists yet (their first stores must grow it)
aw word1 1
ab byte1 1
aw word2 1

; ALU immediate
mov r1 1000
add r0 r1 200
call show ; 1200
sub r0 r1 seven
call show ; 993
mul r0 r1 3
call show ; 3000
div r0 r1 0x10
call show ; 62
xor r0 r1 255
call show ; 791 (1000^255=0x3E8^0xFF=0x317)
or r0 r1 'A'
call show ; 1001 (1000|65)
and r0 r1 0x77
call show ; 96 (0x3E8&0x77=0x60)
shl r0 r1 3
call show ; 8000
shr r0 r1 4
call show ; 62
mov r1 5
cmp r0 r1 9
call show ; 60 (not equal, not equal zero, less than, less equal)
mov r1 65535
cmp r0 r1 9
call show ; 204 (unsigned: -1 is greater)
cmps r0 r1 9
call show ; 60 (signed: -1 is less)
cmp r0 r1 255
skipgt r0
jmp fail
mov r1 0
cmp r0 r1 0
call show ; 163 (equal, equal zero, less equal, greater equal)

; Absolute stores (the first of each grows RAM, so goes through the general path) then loads
mov r1 12345
store16 word1 r1
mov r1 200
store8 byte1 r1
mov r1 54321
store16 word2 r1
load16 r0 word1
call show ; 12345
load8 r0 byte1
call show ; 200
load16 r0 word2
call show ; 54321
; again now that RAM exists (the fast path)
mov r1 111
store16 word1 r1
load16 r0 word1
call show ; 111
mov r1 0x1234
store8 byte1 r1 ; only the low byte
load8 r0 byte1
call show ; 52
; absolute and register forms see the same memory
mov r1 word2
load16 r0 r1
call show ; 54321

mov r0 0
call exit

label fail
mov r0 1
call exit

; show(r0) - prints r0 then a newline (preserving r1)
label show
push16 r1
call putdec
mov r0 '\n'
call putc0
pop16 r1
ret
