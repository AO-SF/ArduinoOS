require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/mem/memcmp.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strlen.s

const LineLenMax 127 ; longer lines are truncated (for both matching and printing)

db dashStr '-',0
db usageStr 'usage: grep PATTERN [FILE ...]\n',0
db openErrorStr 'could not open: ',0

ab fd 1
ab matched 1 ; set once any line matches
aw patternPtr 1
aw patternLen 1
aw lineLen 1
aw fileOffset 2 ; 32 bit int
ab lineBuf 128 ; LineLenMax+1

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Grab pattern
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 patternPtr
store16 r1 r0
call strlen
mov r1 patternLen
store16 r1 r0
mov r0 matched
mov r1 0
store8 r0 r1

; No file arguments? Use stdin
mov r0 SyscallIdArgc
syscall
mov r1 3
cmp r1 r0 r1
skiplt r1
jmp grepArgs
mov r0 dashStr
call grepPath
jmp done

; Loop over file args in turn
label grepArgs
mov r0 2
label grepArgsLoop
push8 r0
mov r1 r0
mov r0 SyscallIdArgvN
syscall
cmp r1 r0 r0
skipneqz r1
jmp done
call grepPath
pop8 r0
inc r0
jmp grepArgsLoop

; Exit with status 0 if any line matched, otherwise 1
label done
mov r0 matched
load8 r0 r0
mov r1 1
xor r0 r0 r1
call exit

label usage
mov r0 usageStr
call puts0
mov r0 2
call exit

; grepPath(path=r0) - print lines of given file (or stdin if path is '-') which contain the pattern
label grepPath
push16 r0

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
cmp r1 r0 r0
skipneqz r1
jmp grepPathOpenError

label grepPathGotFd
mov r1 fd
store8 r1 r0
mov r0 fileOffset
mov r1 0
call int32set16

; Read lines until end of file
label grepLineStart
call grepReadPiece
cmp r1 r0 r0
skipneqz r1
jmp grepEof
; Complete line? If so remove the newline and check it
mov r1 lineBuf
add r1 r1 r0
dec r1
load8 r2 r1
mov r3 '\n'
cmp r3 r2 r3
skipeq r3
jmp grepLongOrLastLine
dec r0
mov r1 lineLen
store16 r1 r0
call grepCheckLine
jmp grepLineStart

; Otherwise this is either the start of a long line (which is truncated) or a final line without a newline - check it, then skip the rest of the line (if any)
label grepLongOrLastLine
mov r1 lineLen
store16 r1 r0
call grepCheckLine
label grepSkipLoop
call grepReadPiece
cmp r1 r0 r0
skipneqz r1
jmp grepEof
mov r1 lineBuf
add r1 r1 r0
dec r1
load8 r2 r1
mov r3 '\n'
cmp r3 r2 r3
skipeq r3
jmp grepSkipLoop
jmp grepLineStart

label grepEof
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
mov r0 fd
load8 r0 r0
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

; grepCheckLine - print line in lineBuf (of length lineLen) if it contains the pattern
label grepCheckLine
; Add null terminator
mov r0 lineBuf
mov r1 lineLen
load16 r1 r1
add r0 r0 r1
mov r1 0
store8 r0 r1

; Try each offset in turn
mov r0 0
label grepCheckLoop
mov r1 patternLen
load16 r1 r1
add r1 r1 r0
mov r2 lineLen
load16 r2 r2
cmp r2 r1 r2
skiple r2
ret ; pattern would extend past end of line - no match
push16 r0
mov r1 lineBuf
add r0 r1 r0
mov r1 patternPtr
load16 r1 r1
mov r2 patternLen
load16 r2 r2
call memcmp
cmp r1 r0 r0
pop16 r0
skipneqz r1
jmp grepCheckMatch
inc r0
jmp grepCheckLoop

; Match - print line
label grepCheckMatch
mov r0 matched
mov r1 1
store8 r0 r1
mov r0 lineBuf
call puts0
mov r0 '\n'
call putc0
cmp r0 r0 r0
skipneqz r0
jmp done ; write failed (e.g. reader of our output has gone)
ret
