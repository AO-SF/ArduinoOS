require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strtoint.s

const DefaultLines 10

db dashStr '-',0
db dashNStr '-n',0
db openErrorStr 'could not open: ',0

ab fd 1
aw linesLeft 1
aw fileOffset 2 ; 32 bit int
ab argIndex 1

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Default line count and first file argument
mov r0 linesLeft
mov r1 DefaultLines
store16 r0 r1
mov r0 argIndex
mov r1 1
store8 r0 r1

; Check for '-n COUNT' option
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp useStdin
mov r1 dashNStr
call strcmp
cmp r0 r0 r0
skipeqz r0
jmp parseFile
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp done ; '-n' without count
call strtoint
mov r1 linesLeft
store16 r1 r0
mov r0 argIndex
mov r1 3
store8 r0 r1

; File given?
label parseFile
mov r0 SyscallIdArgvN
mov r1 argIndex
load8 r1 r1
syscall
cmp r1 r0 r0
skipeqz r1
jmp gotPath
label useStdin
mov r0 dashStr
label gotPath
call headPath

label done
mov r0 0
call exit

; headPath(path=r0) - print first lines of given file (or stdin if path is '-')
label headPath
push16 r0

; Dash means stdin
mov r1 dashStr
call strcmp
cmp r1 r0 r0
mov r0 FdStdin
skipeqz r1
jmp headPathOpen
jmp headPathGotFd

; Otherwise open file (the kernel resolves relative paths)
label headPathOpen
pop16 r1
push16 r1
mov r0 SyscallIdOpen
mov r2 FdModeRO
syscall
cmp r1 r0 r0
skipneqz r1
jmp headPathOpenError

label headPathGotFd
mov r1 fd
store8 r1 r0
mov r0 fileOffset
mov r1 0
call int32set16

; Copy characters until enough lines or end of file
label headLoop
mov r0 linesLeft
load16 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp headLoopEnd
mov r0 fd
load8 r0 r0
mov r1 fileOffset
call fgetc32
mov r1 256
cmp r1 r0 r1
skipneq r1
jmp headLoopEnd
push8 r0
call putc0
cmp r0 r0 r0
pop8 r1
skipneqz r0
jmp done ; write failed (e.g. reader of our output has gone)
mov r0 '\n'
cmp r0 r0 r1
skipeq r0
jmp headNext
mov r1 linesLeft
load16 r0 r1
dec r0
store16 r1 r0
label headNext
mov r0 fileOffset
call int32inc
jmp headLoop
label headLoopEnd

; Close file (unless stdin)
pop16 r0
mov r0 SyscallIdClose
mov r1 fd
load8 r1 r1
mov r2 FdStdin
cmp r2 r1 r2
skipeq r2
syscall
ret

label headPathOpenError
mov r0 openErrorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
mov r0 1
call exit
