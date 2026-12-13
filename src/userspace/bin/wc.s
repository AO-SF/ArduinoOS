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
db usageStr 'usage: wc [-l] [-w] [-c] [FILE ...]\n',0
db optionChars 'lwc',0 ; option letters, in the order of their bits in show

ab show 1 ; which counts to print: bit 0 lines, bit 1 words, bit 2 bytes
ab firstArg 1
ab printedCount 1 ; (for the spaces between counts)

ab fd 1
aw lineCount 1
aw wordCount 1
ab inWord 1
aw fileOffset 2 ; 32 bit int, the lower 16 bits of which are printed as the byte count

const BufLen 64 ; input is read a line (or piece of a long line) at a time
ab buf BufLen

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Parse options (arguments starting with '-', each holding one or more option letters) - with none, all counts are shown
mov r0 0
store8 show r0
mov r1 1
label optionsLoop
push8 r1
mov r0 SyscallIdArgvN
syscall
pop8 r1
skipneq r0 0
jmp optionsEnd
load8 r2 r0
skipeq r2 '-'
jmp optionsEnd
inc r0
load8 r2 r0
skipneq r2 0
jmp optionsEnd ; (a lone '-' means stdin)
label optionLetterLoop
load8 r2 r0
skipneq r2 0
jmp optionsNext
mov r3 optionChars
mov r4 1
label optionFindLoop
load8 r5 r3
skipneq r5 0
jmp usage
skipneq r5 r2 ; (no calls in this loop, so r5 is free)
jmp optionFound
inc r3
add r4 r4 r4
jmp optionFindLoop
label optionFound
load8 r3 show
or r3 r3 r4
store8 show r3
inc r0
jmp optionLetterLoop
label optionsNext
inc r1
jmp optionsLoop
label optionsEnd
store8 firstArg r1
load8 r0 show
skipneq r0 0
mov r0 7
store8 show r0

; No file arguments? Use stdin
mov r0 SyscallIdArgc
syscall

load8 r1 firstArg
skiple r0 r1
jmp wcArgs
mov r0 dashStr
call wcPath
jmp done

; Loop over args in turn
label wcArgs
load8 r0 firstArg
label wcArgsLoop
push8 r0
mov r1 r0
mov r0 SyscallIdArgvN
syscall

skipneq r0 0
jmp done
call wcPath
pop8 r0
inc r0
jmp wcArgsLoop

label done
mov r0 0
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

; wcPrintCount(x=r0, bit=r1) - prints x (preceded by a space if not the first) if bit is set in show
label wcPrintCount
load8 r2 show
and r2 r2 r1
skipneq r2 0
ret
push16 r0
load8 r0 printedCount
skipeq r0 0
call wcPrintSpace
mov r0 1
store8 printedCount r0
pop16 r0
jmp putdec
label wcPrintSpace
mov r0 ' '
jmp putc0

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
store8 fd r0

; Reset counts
mov r0 0
store16 lineCount r0
store16 wordCount r0
store8 inWord r0
mov r0 fileOffset
mov r1 0
call int32set16

; Read lines until end of file
label wcLoop
load8 r0 fd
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

skiplt r3 r4
jmp wcLoop
load8 r0 r3
inc r3

; Newline?
cmp r1 r0 '\n'
skipeq r1
jmp wcNotNewline
mov r2 lineCount
load16 r1 r2
inc r1
store16 r2 r1
label wcNotNewline

; Whitespace (any control character or space)?
mov r1 ' '

skipgt r0 r1
jmp wcSpace

; Non-whitespace - start of a new word?
mov r2 inWord
load8 r1 r2

skipeq r1 0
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
mov r0 0
store8 printedCount r0
load16 r0 lineCount
mov r1 1
call wcPrintCount
load16 r0 wordCount
mov r1 2
call wcPrintCount
mov r0 fileOffset
inc2 r0
load16 r0 r0
mov r1 4
call wcPrintCount

; Print path and close file (unless stdin)
load8 r0 fd
cmp r1 r0 FdStdin
skipneq r1
jmp wcPathStdin
mov r0 ' '
call putc0
pop16 r0
call puts0
mov r0 SyscallIdClose
load8 r1 fd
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
