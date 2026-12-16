; A syscall which fails kills the process (logging the syscall by name - see procManLogSyscallFailed), as does an unknown syscall, and the shell carries on
requireend lib/std/proc/exit.s
; argv[1] picks the test: 'a' strcmp with an unreadable pointer, 'b' unknown syscall in a known group, 'c' unknown group, 'd' gap in group 2, 'e' last syscall
mov r0 SyscallIdArgvN
mov r1 1
syscall
load8 r0 r0
skipneq r0 'a'
jmp ta
skipneq r0 'b'
jmp tb
skipneq r0 'c'
jmp tc
skipneq r0 'd'
jmp td
jmp te
label ta
mov r0 SyscallIdStrCmp
mov r1 0xF000
mov r2 0xF000
syscall
jmp done
label tb
mov r0 1290
syscall
jmp done
label tc
mov r0 0x4000
syscall
jmp done
label td
mov r0 513
syscall
jmp done
label te
mov r0 SyscallIdInt32Div16
mov r1 0xF000
mov r2 0
syscall
label done
mov r0 0
call exit
