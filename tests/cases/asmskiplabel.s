; A skip instruction followed by a label should skip the next real instruction (this used to crash the assembler)
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db skippedStr 'skipped ok\n',0
db notSkippedStr 'not skipped\n',0

mov r0 0
cmp r1 r0 r0
skipeqz r1
label target
jmp notSkipped
mov r0 skippedStr
call puts0
mov r0 0
call exit

label notSkipped
mov r0 notSkippedStr
call puts0
mov r0 0
call exit
