; Consecutive db/dw lines are laid out one after another, so a table can be split over several lines
; (identical lines used to be merged, silently removing part of such a table)
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db table 1,2,3
db tablePart2 1,2,3
db tablePart3 'abc',0
db tablePart4 'bc',0

mov r4 0
label loop
mov r1 table
add r1 r1 r4
load8 r0 r1
push16 r4
call putdec
mov r0 ' '
call putc0
pop16 r4
inc r4
mov r1 13
cmp r1 r4 r1
skipeq r1
jmp loop
mov r0 '\n'
call putc0
mov r0 0
call exit
