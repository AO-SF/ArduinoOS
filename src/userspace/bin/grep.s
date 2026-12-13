require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/mem/memcmp.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strlen.s

const LineLenMax 127 ; longer lines are truncated (for both matching and printing)

db dashStr '-',0
db usageStr 'usage: grep [-i] [-v] [-c] [-n] PATTERN [FILE ...]\n',0
db optionChars 'ivcn',0 ; option letters, in the order of their bits in flags

const FlagIgnoreCase 1
const FlagInvert 2
const FlagCount 4
const FlagNumbers 8
db openErrorStr 'could not open: ',0

ab fd 1
ab flags 1 ; Flag* constants
ab firstFileArg 1
ab multiFile 1 ; more than one file given? (then lines are prefixed by the file's path)
aw curPath 1
aw lineNum 1
aw matchCount 1
ab matched 1 ; set once any line matches
aw patternPtr 1
aw patternLen 1
aw lineLen 1
aw fileOffset 2 ; 32 bit int
ab lineBuf 128 ; LineLenMax+1

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Parse options (arguments starting with '-', each holding one or more option letters)
mov r0 0
store8 flags r0
mov r1 1
label optionsLoop
push8 r1
mov r0 SyscallIdArgvN
syscall
pop8 r1
skipneq r0 0
jmp usage
load8 r2 r0
skipeq r2 '-'
jmp optionsEnd
inc r0
load8 r2 r0
skipneq r2 0
jmp optionsEnd ; (a lone '-' is a pattern)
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
load8 r3 flags
or r3 r3 r4
store8 flags r3
inc r0
jmp optionLetterLoop
label optionsNext
inc r1
jmp optionsLoop
label optionsEnd
inc r1
store8 firstFileArg r1
push8 r1

; More than one file?
mov r0 SyscallIdArgc
syscall
pop8 r1
sub r0 r0 r1
mov r1 0
skiplt r0 2
mov r1 1
store8 multiFile r1

; Grab pattern
mov r0 SyscallIdArgvN
load8 r1 firstFileArg
dec r1
syscall
store16 patternPtr r0
call strlen
store16 patternLen r0
mov r1 0
store8 matched r1

; No file arguments? Use stdin
mov r0 SyscallIdArgc
syscall

load8 r1 firstFileArg
skiple r0 r1
jmp grepArgs
mov r0 dashStr
call grepPath
jmp done

; Loop over file args in turn
label grepArgs
load8 r0 firstFileArg
label grepArgsLoop
push8 r0
mov r1 r0
mov r0 SyscallIdArgvN
syscall

skipneq r0 0
jmp done
call grepPath
pop8 r0
inc r0
jmp grepArgsLoop

; Exit with status 0 if any line matched, otherwise 1
label done
load8 r0 matched
xor r0 r0 1
call exit

label usage
mov r0 usageStr
call puts0
mov r0 2
call exit

; grepPath(path=r0) - print lines of given file (or stdin if path is '-') which contain the pattern
label grepPath
push16 r0
store16 curPath r0
mov r1 0
store16 lineNum r1
store16 matchCount r1

; Dash means stdin
mov r1 dashStr
call strcmp
cmp r1 r0 r0
mov r0 FdStdin
skipeqz r1
jmp grepPathOpen
jmp grepPathGotFd

; Otherwise open file (the kernel resolves relative paths)
label grepPathOpen
pop16 r1
push16 r1
mov r0 SyscallIdOpen
mov r2 FdModeRO
syscall

skipneq r0 0
jmp grepPathOpenError

label grepPathGotFd
store8 fd r0
mov r0 fileOffset
mov r1 0
call int32set16

; Read lines until end of file
label grepLineStart
call grepReadPiece

skipneq r0 0
jmp grepEof
; Complete line? If so remove the newline and check it
mov r1 lineBuf
add r1 r1 r0
dec r1
load8 r2 r1
cmp r3 r2 '\n'
skipeq r3
jmp grepLongOrLastLine
dec r0
store16 lineLen r0
call grepCheckLine
jmp grepLineStart

; Otherwise this is either the start of a long line (which is truncated) or a final line without a newline - check it, then skip the rest of the line (if any)
label grepLongOrLastLine
store16 lineLen r0
call grepCheckLine
label grepSkipLoop
call grepReadPiece

skipneq r0 0
jmp grepEof
mov r1 lineBuf
add r1 r1 r0
dec r1
load8 r2 r1
cmp r3 r2 '\n'
skipeq r3
jmp grepSkipLoop
jmp grepLineStart

label grepEof
; Print count if asked
load8 r0 flags
and r0 r0 FlagCount
skipneq r0 0
jmp grepEofClose
call grepPrintPrefix
load16 r0 matchCount
call putdec
mov r0 '\n'
call putc0
label grepEofClose
; Close file (unless stdin)
pop16 r0
mov r0 SyscallIdClose
load8 r1 fd
cmp r2 r1 FdStdin
skipeq r2
syscall
ret

label grepPathOpenError
mov r0 openErrorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
mov r0 2
call exit

; r0=grepReadPiece() - reads the next line (or up to LineLenMax bytes of a long line) into lineBuf, advancing fileOffset, returns length read (0 at end of file)
label grepReadPiece
load8 r0 fd
mov r1 fileOffset
mov r2 lineBuf
mov r3 LineLenMax
inc r3
call fgets32
push16 r0
mov r1 r0
mov r0 fileOffset
call int32add16
pop16 r0
ret

; grepCheckLine - print line in lineBuf (of length lineLen) if it contains the pattern (or does not, with -v)
label grepCheckLine
load16 r0 lineNum
inc r0
store16 lineNum r0

; Add null terminator
mov r0 lineBuf
load16 r1 lineLen
add r0 r0 r1
mov r1 0
store8 r0 r1

; Look for pattern - trying each offset in turn
mov r0 0
label grepCheckLoop
load16 r1 patternLen
add r1 r1 r0
load16 r2 lineLen
cmp r2 r1 r2
skiple r2
jmp grepCheckNoMatch ; pattern would extend past end of line
push16 r0
mov r1 lineBuf
add r0 r1 r0
call grepMatchAt
pop16 r0
skipeq r1 0
jmp grepCheckFound
inc r0
jmp grepCheckLoop

label grepCheckNoMatch
mov r0 0
jmp grepCheckResult
label grepCheckFound
mov r0 1
label grepCheckResult
; Reverse result for -v
load8 r1 flags
and r1 r1 FlagInvert
skipeq r1 0
xor r0 r0 1
skipneq r0 0
ret

; Match - count it, and print the line unless just counting
mov r1 1
store8 matched r1
load16 r0 matchCount
inc r0
store16 matchCount r0
load8 r0 flags
and r0 r0 FlagCount
skipeq r0 0
ret
call grepPrintPrefix
load8 r0 flags
and r0 r0 FlagNumbers
skipneq r0 0
jmp grepCheckPrintLine
load16 r0 lineNum
call putdec
mov r0 ':'
call putc0
label grepCheckPrintLine
mov r0 lineBuf
call puts0
mov r0 '\n'
call putc0
cmp r0 r0 r0
skipneqz r0
jmp done ; write failed (e.g. reader of our output has gone)
ret

; grepPrintPrefix - prints the current file's path and a ':' if more than one file was given
label grepPrintPrefix
load8 r0 multiFile
skipneq r0 0
ret
load16 r0 curPath
call puts0
mov r0 ':'
jmp putc0

; r1=grepMatchAt(str=r0) - returns 1 if the pattern is at the start of str, 0 otherwise (str must have at least patternLen characters)
label grepMatchAt
load8 r1 flags
and r1 r1 FlagIgnoreCase
skipeq r1 0
jmp grepMatchAtIgnoreCase
load16 r1 patternPtr
load16 r2 patternLen
call memcmp
mov r1 0
skipneq r0 0
mov r1 1
ret
label grepMatchAtIgnoreCase
load16 r1 patternPtr
load16 r2 patternLen
label grepMatchAtLoop
skipneq r2 0
jmp grepMatchAtYes
load8 r3 r0
call grepToLower
mov r4 r3
load8 r3 r1
call grepToLower
skipeq r3 r4
jmp grepMatchAtNo
inc r0
inc r1
dec r2
jmp grepMatchAtLoop
label grepMatchAtYes
mov r1 1
ret
label grepMatchAtNo
mov r1 0
ret

; r3=grepToLower(r3)
label grepToLower
skipge r3 'A'
ret
skiple r3 'Z'
ret
add r3 r3 32
ret
