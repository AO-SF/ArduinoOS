require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s

db dashStr '-',0
db openErrorStr 'could not open: ',0

ab fd 1
aw lineCount 1
aw wordCount 1
ab inWord 1
aw fileOffset 2 ; 32 bit int, the lower 16 bits of which are printed as the byte count

const BufLen 64 ; input is read a line (or piece of a long line) at a time
ab buf BufLen

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; No file arguments? Use stdin
mov r0 SyscallIdArgc
syscall
mov r1 2
cmp r1 r0 r1
skiplt r1
jmp wcArgs
mov r0 dashStr
call wcPath
jmp done

; Loop over args in turn
label wcArgs
mov r0 1 ; 0 is program name
label wcArgsLoop
push8 r0
mov r1 r0
mov r0 SyscallIdArgvN
syscall
cmp r1 r0 r0
skipneqz r1
jmp done
call wcPath
pop8 r0
inc r0
jmp wcArgsLoop

label done
mov r0 0
call exit

; wcPath(path=r0) - count lines, words and bytes in given file (or stdin if path is '-'), and print them
label wcPath
push16 r0 ; save path for printing later

; Dash means stdin
mov r1 dashStr
call strcmp
cmp r1 r0 r0
mov r0 FdStdin
skipeqz r1
jmp wcPathOpen
jmp wcPathGotFd

; Otherwise open file (the kernel resolves relative paths)
label wcPathOpen
pop16 r1
push16 r1
mov r0 SyscallIdOpen
mov r2 FdModeRO
syscall
cmp r1 r0 r0
skipneqz r1
jmp wcPathOpenError

label wcPathGotFd
mov r1 fd
store8 r1 r0

; Reset counts
mov r0 0
mov r1 lineCount
store16 r1 r0
mov r1 wordCount
store16 r1 r0
mov r1 inWord
store8 r1 r0
mov r0 fileOffset
mov r1 0
call int32set16

; Read lines until end of file
label wcLoop
mov r0 fd
load8 r0 r0
mov r1 fileOffset
mov r2 buf
mov r3 BufLen
call fgets32
cmp r1 r0 r0
skipneqz r1
jmp wcLoopEnd
push16 r0
mov r1 r0
mov r0 fileOffset
call int32add16
pop16 r4
mov r3 buf
add r4 r4 r3 ; end pointer

; Loop over characters (r3 points to the next one)
label wcCharLoop
cmp r0 r3 r4
skiplt r0
jmp wcLoop
load8 r0 r3
inc r3

; Newline?
mov r1 '\n'
cmp r1 r0 r1
skipeq r1
jmp wcNotNewline
mov r2 lineCount
load16 r1 r2
inc r1
store16 r2 r1
label wcNotNewline

; Whitespace (any control character or space)?
mov r1 ' '
cmp r1 r0 r1
skipgt r1
jmp wcSpace

; Non-whitespace - start of a new word?
mov r2 inWord
load8 r1 r2
cmp r1 r1 r1
skipeqz r1
jmp wcNext
mov r1 1
store8 r2 r1
mov r2 wordCount
load16 r1 r2
inc r1
store16 r2 r1
jmp wcNext

label wcSpace
mov r2 inWord
mov r1 0
store8 r2 r1

label wcNext
jmp wcCharLoop
label wcLoopEnd

; Print counts
mov r0 lineCount
load16 r0 r0
call putdec
mov r0 ' '
call putc0
mov r0 wordCount
load16 r0 r0
call putdec
mov r0 ' '
call putc0
mov r0 fileOffset
inc2 r0
load16 r0 r0
call putdec

; Print path and close file (unless stdin)
mov r0 fd
load8 r0 r0
mov r1 FdStdin
cmp r1 r0 r1
skipneq r1
jmp wcPathStdin
mov r0 ' '
call putc0
pop16 r0
call puts0
mov r0 SyscallIdClose
mov r1 fd
load8 r1 r1
syscall
jmp wcPathEnd
label wcPathStdin
pop16 r0
label wcPathEnd
mov r0 '\n'
call putc0
ret

label wcPathOpenError
mov r0 openErrorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
mov r0 1
call exit
