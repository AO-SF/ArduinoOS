; The assembler fuses 'skipXX rN' + 'jmp label' into a 3 byte branch (if label is within 128 bytes, otherwise leaving them as they
; are) and 'mov r0 id' + 'syscall' into a syscall with id - check each case behaves as the unfused instructions would.
; Prints one line per check: the letter, then 'ok' or 'BAD'.
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

; a: branch taken (bit clear) and not taken (bit set), forwards
mov r0 'a'
call show
mov r1 5
cmp r2 r1 r1
skipeq r2 ; equal bit set - jmp not taken
jmp bad
skipneq r2 ; not-equal bit clear - jmp taken
jmp aok
jmp bad
label aok
call ok

; b: backwards branch (a loop counting down from 5 to 0)
mov r0 'b'
call show
mov r1 5
mov r3 0
label bloop
inc r3
dec r1
cmp r2 r1 r1
skipeqz r2
jmp bloop
mov r4 5
cmp r2 r3 r4
skipeq r2
jmp bad
call ok

; c: branch target too far away (more than 128 bytes) - left as skip and jmp
mov r0 'c'
call show
mov r1 0
cmp r2 r1 r1
skipneqz r2
jmp cfar
jmp bad
label cback
call ok

; d: a skip before a skip+jmp pair skips only the skip, so the jmp still runs (must not be fused)
mov r0 'd'
call show
mov r1 0
cmp r2 r1 r1 ; equal bit set
skipeq r2 ; skips the next skip...
skipeq r2
jmp dok ; ...so this runs
jmp bad
label dok
call ok

; e: a label between the skip and the jmp (something else jumps to the jmp) - must not be fused
mov r0 'e'
call show
jmp ejmp
mov r1 0
cmp r2 r1 r1
skipeq r2
label ejmp
jmp eok
jmp bad
label eok
call ok

; f: syscall with id (getpid returns a pid > 0), and a skip before 'mov r0 id' + 'syscall' (must not be fused)
mov r0 'f'
call show
mov r0 SyscallIdGetPid
syscall
cmp r1 r0 r0
skipneqz r1
jmp bad
mov r1 0
cmp r2 r1 r1
mov r0 SyscallIdGetPid
skipeq r2 ; skips just the mov, so the syscall is getpid - if the mov and syscall were fused this would skip the syscall, leaving r0 as getpid's id (1)
mov r0 SyscallIdExit
syscall
mov r1 SyscallIdGetPid
cmp r2 r0 r1
skipneq r2
jmp bad
call ok

mov r0 0
call exit

label bad
mov r0 str_bad
call puts0
mov r0 1
call exit

label ok
mov r0 str_ok
call puts0
ret

; show(r0) - prints the character in r0 then a space
label show
call putc0
mov r0 ' '
call putc0
ret

; padding so that cfar is beyond the range of a branch
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
nop
label cfar
jmp cback

db str_ok 'ok\n',0
db str_bad 'BAD\n',0
