; test EXPR - evaluates a condition for scripts (e.g. 'test -d /media/sd && echo mounted'), exiting with 0 if true, 1 if false, 2 if EXPR is not understood
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strtoint.s

db usageStr 'usage: test [!] [STR | -e/-f/-d/-z/-n ARG | A =/!= B | A -eq/-ne/-lt/-le/-gt/-ge B]\n', 0
db notStr '!', 0
db eqStr '=', 0
db neStr '!=', 0
db numOps 'eq', 0, 'ne', 2, 'lt', 4, 'le', 5, 'gt', 6, 'ge', 7, 0 ; (two characters then the cmp result bit giving true)

ab negate 1
ab first 1 ; index of first argument of the expression
aw argA 1
aw argB 1

; Leading '!'?
mov r0 0
store8 negate r0
mov r0 1
store8 first r0
mov r1 0
call getarg
skipneq r0 0
jmp false ; no arguments
mov r1 notStr
call strcmp
skipeq r0 0
jmp countargs
mov r0 1
store8 negate r0
mov r0 2
store8 first r0

; Number of arguments in the expression
label countargs
mov r0 SyscallIdArgc
syscall
load8 r1 first
sub r0 r0 r1
skipneq r0 0
jmp false
skipneq r0 1
jmp onearg
skipneq r0 2
jmp twoargs
skipneq r0 3
jmp threeargs
jmp usage

; STR - true if not empty
label onearg
mov r1 0
call getarg
load8 r0 r0
skipneq r0 0
jmp false
jmp true

; -e/-f/-d/-z/-n ARG
label twoargs
mov r1 1
call getarg
store16 argB r0
mov r1 0
call getarg
load8 r1 r0
skipeq r1 '-'
jmp usage
inc r0
load8 r1 r0
inc r0
load8 r0 r0
skipeq r0 0
jmp usage
load16 r0 argB
skipneq r1 'z'
jmp testz
skipneq r1 'n'
jmp testn
skipneq r1 'e'
jmp teste
skipneq r1 'd'
jmp testd
skipneq r1 'f'
jmp testf
jmp usage
label testz
load8 r0 r0
skipneq r0 0
jmp true
jmp false
label testn
load8 r0 r0
skipneq r0 0
jmp false
jmp true
label teste
mov r1 r0
mov r0 SyscallIdFileExists
syscall
skipneq r0 0
jmp false
jmp true
label testd
mov r1 r0
mov r0 SyscallIdIsDir
syscall
skipneq r0 0
jmp false
jmp true
label testf ; exists and is not a directory
mov r1 r0
mov r0 SyscallIdFileExists
syscall
skipneq r0 0
jmp false
mov r0 SyscallIdIsDir
load16 r1 argB
syscall
skipneq r0 0
jmp true
jmp false

; A OP B
label threeargs
mov r1 0
call getarg
store16 argA r0
mov r1 2
call getarg
store16 argB r0
mov r1 1
call getarg
push16 r0
mov r1 eqStr
call strcmp
skipeq r0 0
jmp threeargsnoteq
pop16 r0
call compareab
skipneq r0 0
jmp true
jmp false
label threeargsnoteq
mov r0 r6
dec2 r0
load16 r0 r0
mov r1 neStr
call strcmp
skipeq r0 0
jmp threeargsnum
pop16 r0
call compareab
skipneq r0 0
jmp false
jmp true
; numeric comparison - find operator in numOps
label threeargsnum
pop16 r0
load8 r1 r0
skipeq r1 '-'
jmp usage
inc r0
load8 r1 r0 ; first character
inc r0
load8 r2 r0 ; second character
inc r0
load8 r0 r0
skipeq r0 0
jmp usage
mov r0 numOps
label numopsloop
load8 r3 r0
skipneq r3 0
jmp usage
inc r0
load8 r4 r0
inc r0
skipeq r3 r1
jmp numopsnext
skipeq r4 r2
jmp numopsnext
load8 r0 r0 ; bit to test
push8 r0
load16 r0 argA
call strtoint
push16 r0
load16 r0 argB
call strtoint
pop16 r1
cmp r0 r1 r0
pop8 r1
shr r0 r0 r1
and r0 r0 1
skipeq r0 0
jmp true
jmp false
label numopsnext
inc r0
jmp numopsloop

; r0=compareab() - strcmp(argA, argB)
label compareab
load16 r0 argA
load16 r1 argB
call strcmp
ret

; r0=getarg(r1=n) - pointer to argument n of the expression (0 if none)
label getarg
load8 r0 first
add r1 r1 r0
mov r0 SyscallIdArgvN
syscall
ret

label true
mov r0 0
jmp done
label false
mov r0 1
label done
load8 r1 negate
xor r0 r0 r1
call exit

label usage
mov r0 usageStr
call puts0
mov r0 2
call exit
