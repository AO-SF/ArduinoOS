require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db usageStr 'usage: rm PATH...\n', 0
db errorStr 'rm: could not remove ', 0

ab status 1
ab argN 1

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

mov r0 0
store8 status r0
mov r0 1
store8 argN r0

; Need at least one path
mov r0 SyscallIdArgc
syscall
skipge r0 2
jmp showUsage

; Delete each path in turn
label loop
mov r0 SyscallIdArgvN
load8 r1 argN
syscall
skipneq r0 0
jmp done
push16 r0
mov r1 r0
mov r0 SyscallIdDelete
syscall
pop16 r1
skipeq r0 0
jmp next
; Failed - report it
push16 r1
mov r0 errorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
mov r0 1
store8 status r0
label next
load8 r0 argN
inc r0
store8 argN r0
jmp loop

label done
load8 r0 status
call exit

label showUsage
mov r0 usageStr
call puts0
mov r0 1
call exit
