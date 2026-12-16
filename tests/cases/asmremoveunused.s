; The assembler removes code which cannot be reached and db/dw data which is never referenced (assemblerProgramRemoveUnused),
; so this checks that what is used survives: a function only called through a pointer, a jump table of labels in dw, a table split
; over several db lines and read through, a jmp which a skip can skip (so the code after it is reached), and code after a db line.
; The size of the executable (printed by the .in file) shows unusedFunction and unusedData were removed (but not anything after
; 'call exit', as the assembler does not know it never returns, nor a db line straight after a used one, which might be part of a table).
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db table 'ab'
db tablePart2 'cd',0
dw jumpTable caseA,caseB
db nl 10,0

; Function pointer
mov r1 viaPointer
call r1
db unusedData 'this string is never used and should not be in the executable',0

; Jump table: call caseB via the table
mov r1 jumpTable
inc2 r1
load16 r1 r1
call r1

; Table split over two db lines, read past the end of the first
mov r0 table
call puts0
mov r0 nl
call puts0

; A jmp which a skip can skip, so the code after it is reachable
mov r1 1
skipeq r1 1
jmp afterSkip
mov r0 'S'
call putc0
label afterSkip
mov r0 nl
call puts0

mov r0 0
call exit

label viaPointer
mov r0 'P'
call putc0
ret

label unusedFunction
mov r0 'U'
call putc0
ret

label caseA
mov r0 'A'
call putc0
ret

label caseB
mov r0 'B'
call putc0
ret
