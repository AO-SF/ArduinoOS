; Writes outside the valid parts of a process' memory must kill the process.
; Writing just past the end of the env var area (argv etc, mapped at 0xFC00) used to silently write into the process' general RAM instead.
; Run with an argument: 'w' writes past the env var area, 'r' reads RAM beyond its allocated size, 'p' writes to the last byte of read-only progmem.
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

db survivedStr 'survived',10,0
aw var 1

; Write to normal RAM first (so RAM is allocated)
mov r0 var
mov r1 1234
store16 r0 r1

; Grab mode argument
mov r0 SyscallIdArgvN
mov r1 1
syscall
load8 r0 r0

mov r1 'w'
cmp r1 r0 r1
skipneq r1
jmp writeEnv
mov r1 'r'
cmp r1 r0 r1
skipneq r1
jmp readRam
mov r1 'p'
cmp r1 r0 r1
skipneq r1
jmp writeProgmem
jmp done

label writeEnv
; 0xFC00+45 is just beyond the env vars here (argv, pwd and path total 42 bytes), so used to alias the start of general RAM
mov r0 64557 ; 0xFC00+45
mov r1 'x'
store8 r0 r1
jmp done

label readRam
mov r0 40960 ; 0xA000
load8 r0 r0
jmp done

label writeProgmem
mov r0 32767 ; 0x7FFF
mov r1 'x'
store8 r0 r1
jmp done

label done
mov r0 survivedStr
call puts0
mov r0 0
call exit
