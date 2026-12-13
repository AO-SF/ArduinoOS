require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

db minusNStr '-n', 0

ab newline 1
ab firstArg 1

; -n given as the first argument? Then do not print a newline at the end
mov r1 '\n'
store8 newline r1
mov r1 1
mov r0 SyscallIdArgvN
syscall
skipneq r0 0
jmp loopend
mov r1 minusNStr
call strcmp
mov r1 1 ; first argument to print
skipeq r0 0
jmp firstargset
mov r0 0
store8 newline r0
inc r1
label firstargset
store8 firstArg r1

label loopstart
; Get arg
push8 r1
mov r0 SyscallIdArgvN
syscall
pop8 r1

skipneq r0 0
jmp loopend

; Print a space before all but the first
push8 r1
push16 r0
load8 r2 firstArg
skipneq r1 r2
jmp loopnospace
mov r0 ' '
call putc0
label loopnospace
pop16 r0
call puts0
pop8 r1

; Move onto next argument
inc r1
jmp loopstart

label loopend

; Print newline (unless -n)
load8 r0 newline
skipeq r0 0
call putc0

; Exit
mov r0 0
call exit
