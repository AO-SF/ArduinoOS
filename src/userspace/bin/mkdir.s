require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db usageStr 'usage: mkdir dir...\n', 0
db errorStr 'could not create directory: ', 0

ab argIndex 1
ab exitStatus 1

; Need at least one argument
mov r0 SyscallIdArgc
syscall
mov r1 2
cmp r1 r0 r1
skipge r1
jmp usage

mov r0 argIndex
mov r1 1
store8 r0 r1
mov r0 exitStatus
mov r1 0
store8 r0 r1

; Loop over arguments, creating a directory for each (the kernel resolves relative paths)
label loopStart
mov r0 SyscallIdArgvN
mov r1 argIndex
load8 r1 r1
syscall
cmp r1 r0 r0
skipneqz r1
jmp done

push16 r0
mov r1 r0
mov r0 SyscallIdMkdir
syscall
pop16 r1
cmp r0 r0 r0
skipeqz r0
jmp next

; Failed - print error and remember to exit with failure
push16 r1
mov r0 errorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
mov r0 exitStatus
mov r1 1
store8 r0 r1

label next
mov r0 argIndex
load8 r1 r0
inc r1
store8 r0 r1
jmp loopStart

label done
mov r0 exitStatus
load8 r0 r0
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit
