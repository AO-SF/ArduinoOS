require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db usageStr 'usage: touch file...\n', 0
db errorStr 'touch: could not create ', 0
db newlineStr '\n', 0

ab argN 1
ab status 1

; Check there is at least one argument
mov r0 SyscallIdArgc
syscall
skipge r0 2
jmp usage

mov r0 1
store8 argN r0
mov r0 0
store8 status r0

; Create each file which does not already exist (the kernel resolves relative paths)
label loop
mov r0 SyscallIdArgvN
load8 r1 argN
syscall
skipneq r0 0
jmp done
load8 r1 argN
inc r1
store8 argN r1
push16 r0
mov r1 r0
mov r0 SyscallIdFileExists
syscall
pop16 r1
skipeq r0 0
jmp loop
push16 r1
mov r0 SyscallIdResizeFile
mov r2 0
syscall
pop16 r1
skipeq r0 0
jmp loop
; Failed
push16 r1
mov r0 errorStr
call puts0
pop16 r0
call puts0
mov r0 newlineStr
call puts0
mov r0 1
store8 status r0
jmp loop

label done
load8 r0 status
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit
