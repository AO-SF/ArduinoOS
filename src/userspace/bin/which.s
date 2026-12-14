require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/getpath.s
requireend lib/std/proc/pathnormalise.s

db usageStr 'usage: which command...\n', 0
db errorStr 'which: no ', 0
db newlineStr '\n', 0

ab pathBuf PathMax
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

; Look up each command as the shell would, printing its path if it exists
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
mov r0 pathBuf
call getpath
mov r0 SyscallIdFileExists
mov r1 pathBuf
syscall
pop16 r1
skipneq r0 0
jmp notFound
mov r0 pathBuf
call pathnormalise
mov r0 pathBuf
call puts0
mov r0 newlineStr
call puts0
jmp loop
label notFound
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
