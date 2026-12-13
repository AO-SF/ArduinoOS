; ed [-s] FILE - line editor, a subset of the standard Unix ed (see man 1 ed)
; Unlike ed, changes are made to the file straight away (shifting the rest of the file along as needed), rather than in a copy
; held in memory until written, so that only a line buffer and a copy buffer are needed whatever the file's size.
; Errors (see edFail) jump straight back to the command loop, restoring the stack pointer saved there.
require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strtrimnewline.s

const LineMax 130 ; buffer size: a line of up to 127 characters, plus newline, terminator and a spare byte
const LineLenMax 128 ; longest line (including its newline) edReadLine can read, also the copy chunk size

db usageStr 'usage: ed [-s] FILE\n',0
db newFileStr 'new file\n',0
db questionStr '?\n',0
db newlineStr '\n',0
db errTooLargeStr 'file too large (max 65534 bytes)',0
db errOpenStr 'cannot open file',0
db errIsDirStr 'is a directory',0
db errAddrStr 'invalid address',0
db errCmdStr 'unknown command',0
db errSuffixStr 'invalid command suffix',0
db errNoMatchStr 'no match',0
db errNoPatStr 'no pattern',0
db errLongStr 'line too long',0
db errReadOnlyStr 'file is read-only',0
db errIOStr 'read or write failed',0

ab line LineMax ; command (or input) line
ab text LineMax ; a line of the file (see edReadLine), also used as the copy buffer
aw stdinOffset 2 ; 32 bit (so that commands can come from a file, e.g. ed FILE < SCRIPT)
aw savedSp 1
aw pathPtr 1
aw errPtr 1 ; last error message, or 0
aw fileLen 1
aw lineCount 1
aw cur 1 ; current line
aw addr1 1
aw addr2 1
aw parsePtr 1
aw cacheLine 1 ; a line number whose start offset is known (see edLineOffset)
aw cacheOff 1
aw resizeSize 1
aw resizeOk 1
aw frOff 1
aw frOld 1
aw frData 1
aw frNew 1
aw frFileLen 1
aw frSrc 1
aw frDest 1
aw loN 1
aw loL 1
aw loOff 1
aw rlK 1
aw rlStart 1
aw rlLen 1
aw plOff 1
aw plEnd 1
aw cmdK 1
aw dStart 1
aw inLine 1
aw inOff 1
aw inLen 1
aw paVal 1
aw paPat 1
aw paK 1
aw paCount 1
aw fsNeedle 1
aw sPat 1
aw sRepl 1
aw sPatLen 1
aw sReplLen 1
aw sK 1
aw sIdx 1
ab fd 1 ; 0 if not open (new file)
ab naddr 1
ab silent 1
ab readOnly 1
ab promptOn 1
ab verbose 1
ab plNum 1
ab plLast 1
ab inAtStart 1
ab sG 1
ab sMatched 1

; Initialise variables
mov r0 0
mov r1 stdinOffset
store16 r1 r0
inc2 r1
store16 r1 r0
store16 errPtr r0
mov r1 fd
store8 r1 r0
store8 silent r0
mov r1 readOnly
store8 r1 r0
store8 promptOn r0
mov r1 verbose
store8 r1 r0
store16 cacheOff r0
mov r0 1
mov r1 cacheLine
store16 r1 r0

; Parse arguments: ed [-s] FILE
mov r0 SyscallIdArgc
syscall
cmp r1 r0 2
skipneq r1
jmp edArgsOne
cmp r1 r0 3
skipeq r1
jmp edUsage
; Three arguments - the first must be -s
mov r0 SyscallIdArgvN
mov r1 1
syscall
load8 r1 r0
cmp r2 r1 '-'
skipeq r2
jmp edUsage
inc r0
load8 r1 r0
cmp r2 r1 's'
skipeq r2
jmp edUsage
inc r0
load8 r1 r0
cmp r2 r1 r1
skipeqz r2
jmp edUsage
mov r0 1
store8 silent r0
mov r1 2
jmp edArgsPath
label edArgsOne
mov r1 1
label edArgsPath
mov r0 SyscallIdArgvN
syscall
store16 pathPtr r0

; Refuse directories
mov r0 SyscallIdIsDir
mov r1 pathPtr
load16 r1 r1
syscall
cmp r0 r0 r0
skipneqz r0
jmp edNotDir
mov r0 errIsDirStr
jmp edFatal
label edNotDir

; New file? (it is created by the first change)
mov r0 SyscallIdFileExists
load16 r1 pathPtr
syscall
cmp r0 r0 r0
skipneqz r0
jmp edNewFile

; Existing file - check its size, open it and count lines
mov r0 SyscallIdGetFileLen
load16 r1 pathPtr
syscall
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp edTooLarge
mov r1 fileLen
store16 r1 r0
call edOpen
call edCheckReadOnly
call edCountLines
load8 r0 silent
cmp r0 r0 r0
skipeqz r0
jmp edStart
load16 r0 fileLen
call putdec
mov r0 '\n'
call putc0
jmp edStart

label edNewFile
mov r0 0
store16 fileLen r0
mov r1 lineCount
store16 r1 r0
load8 r0 silent
cmp r0 r0 r0
skipeqz r0
jmp edStart
mov r0 newFileStr
call puts0

label edStart
load16 r0 lineCount
mov r1 cur
store16 r1 r0

; Command loop
label edLoop
store16 savedSp r6
mov r0 promptOn
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp edLoopRead
mov r0 '*'
call putc0
label edLoopRead
mov r0 FdStdin
mov r1 stdinOffset
mov r2 line
mov r3 LineMax
call fgets32
cmp r1 r0 r0
skipneqz r1
jmp edQuit ; end of input
mov r1 r0
mov r0 stdinOffset
call int32add16
mov r0 line
call strtrimnewline
call edCommand
jmp edLoop

label edUsage
mov r0 usageStr
call puts0
mov r0 1
call exit

label edTooLarge
mov r0 errTooLargeStr
; fall through into edFatal

; edFatal(r0=message) - prints message and exits with status 1
label edFatal
call puts0
mov r0 '\n'
call putc0
mov r0 1
call exit

; edFail(r0=message) - prints '?' (and the message, in verbose mode) then returns to the command loop
label edFail
store16 errPtr r0
mov r1 savedSp
load16 r6 r1
mov r0 questionStr
call puts0
load8 r0 verbose
cmp r0 r0 r0
skipneqz r0
jmp edLoop
load16 r0 errPtr
call puts0
mov r0 '\n'
call putc0
jmp edLoop

label edFailIO
mov r0 errIOStr
jmp edFail
label edFailAddr
mov r0 errAddrStr
jmp edFail
label edFailSuffix
mov r0 errSuffixStr
jmp edFail
label edFailNoMatch
mov r0 errNoMatchStr
jmp edFail
label edFailNoPat
mov r0 errNoPatStr
jmp edFail

; Quit, flushing the file (e.g. so that it is written to an SD card)
label edQuit
load8 r0 fd
cmp r0 r0 r0
skipneqz r0
jmp edQuitExit
mov r0 SyscallIdFlush
load16 r1 pathPtr
syscall
label edQuitExit
mov r0 0
call exit

; edCommand - parses and runs the command in line
label edCommand
mov r0 line
store16 parsePtr r0
mov r0 0
mov r1 naddr
store8 r1 r0
; A lone ',' (or one starting the addresses) means 1,$
load8 r0 line
cmp r1 r0 ','
skipeq r1
jmp edCmdAddrs
mov r0 line
inc r0
store16 parsePtr r0
mov r0 1
mov r1 addr1
store16 r1 r0
load16 r0 lineCount
store16 addr2 r0
mov r0 2
mov r1 naddr
store8 r1 r0
call edParseAddr
cmp r1 r1 r1
skipneqz r1
jmp edCmdChar
mov r1 addr2
store16 r1 r0
jmp edCmdChar
label edCmdAddrs
call edParseAddr
cmp r1 r1 r1
skipneqz r1
jmp edCmdChar
store16 addr1 r0
mov r1 addr2
store16 r1 r0
mov r0 1
store8 naddr r0
mov r0 parsePtr
load16 r0 r0
load8 r1 r0
cmp r2 r1 ','
skipeq r2
jmp edCmdChar
inc r0
store16 parsePtr r0
mov r0 2
mov r1 naddr
store8 r1 r0
call edParseAddr
cmp r1 r1 r1
skipneqz r1
jmp edCmdChar
mov r1 addr2
store16 r1 r0
label edCmdChar
; Grab command character (advancing past it unless at the end)
load16 r1 parsePtr
load8 r0 r1
cmp r2 r0 r0
skipneqz r2
jmp edCmdNone
inc r1
mov r2 parsePtr
store16 r2 r1
cmp r1 r0 'p'
skipneq r1
jmp edCmdP
cmp r1 r0 'n'
skipneq r1
jmp edCmdN
cmp r1 r0 'd'
skipneq r1
jmp edCmdD
cmp r1 r0 'a'
skipneq r1
jmp edCmdA
cmp r1 r0 'i'
skipneq r1
jmp edCmdI
cmp r1 r0 'c'
skipneq r1
jmp edCmdC
cmp r1 r0 's'
skipneq r1
jmp edCmdS
cmp r1 r0 '='
skipneq r1
jmp edCmdEq
cmp r1 r0 'w'
skipneq r1
jmp edCmdW
cmp r1 r0 'q'
skipneq r1
jmp edCmdQ
cmp r1 r0 'Q'
skipneq r1
jmp edCmdQ
cmp r1 r0 'h'
skipneq r1
jmp edCmdHelp
cmp r1 r0 'H'
skipneq r1
jmp edCmdHelpMode
cmp r1 r0 'P'
skipneq r1
jmp edCmdPrompt
mov r0 errCmdStr
jmp edFail

; No command: print the addressed line (or the next line, if no address) and make it current
label edCmdNone
load8 r0 naddr
cmp r0 r0 r0
skipeqz r0
jmp edCmdNoneAddr
load16 r0 cur
inc r0
jmp edCmdNoneCheck
label edCmdNoneAddr
load16 r0 addr2
label edCmdNoneCheck
cmp r1 r0 r0
skipneqz r1
jmp edFailAddr
load16 r1 lineCount
cmp r1 r0 r1
skiple r1
jmp edFailAddr
store16 cur r0
mov r1 0
mov r2 plNum
store8 r2 r1
jmp edPrintLine

; p and n: print lines (n with their numbers)
label edCmdP
mov r0 0
jmp edCmdPrintCommon
label edCmdN
mov r0 1
label edCmdPrintCommon
mov r1 plNum
store8 r1 r0
call edCheckEnd
call edDefaultRange
load16 r0 addr1
mov r1 cmdK
store16 r1 r0
label edCmdPrintLoop
load16 r0 cmdK
call edPrintLine
load16 r0 cmdK
load16 r1 addr2
cmp r1 r0 r1
skiplt r1
jmp edCmdPrintDone
inc r0
mov r1 cmdK
store16 r1 r0
jmp edCmdPrintLoop
label edCmdPrintDone
mov r1 cur
store16 r1 r0
ret

; d: delete lines
label edCmdD
call edCheckEnd
call edDefaultRange
call edCheckWritable
call edDeleteRange
; The line after the deleted ones becomes current (or the last line, if they were at the end)
load16 r0 addr1
load16 r1 lineCount
cmp r2 r0 r1
skiple r2
mov r0 r1
mov r1 cur
store16 r1 r0
ret

; a: append lines after the addressed line
label edCmdA
call edCheckEnd
call edSingleAddr
inc r0
jmp edInput

; i: insert lines before the addressed line
label edCmdI
call edCheckEnd
call edSingleAddr
cmp r1 r0 r0
skipneqz r1
inc r0 ; (0i means before the first line)
jmp edInput

; c: change lines (delete them, then insert the input in their place)
label edCmdC
call edCheckEnd
call edDefaultRange
call edCheckWritable
call edDeleteRange
load16 r0 addr1
jmp edInput

; =: print the line number of the addressed line (or the number of lines)
label edCmdEq
call edCheckEnd
load8 r0 naddr
cmp r0 r0 r0
skipeqz r0
jmp edCmdEqAddr
load16 r0 lineCount
jmp edCmdEqPrint
label edCmdEqAddr
load16 r0 addr2
label edCmdEqPrint
call putdec
mov r0 '\n'
call putc0
ret

; w: changes are already in the file, so just flush it and print its size (wq also quits)
label edCmdW
load16 r0 parsePtr
load8 r1 r0
cmp r2 r1 'q'
skipeq r2
jmp edCmdWNoQ
inc r0
mov r1 parsePtr
store16 r1 r0
call edCheckEnd
call edCmdWWrite
jmp edQuit
label edCmdWNoQ
call edCheckEnd
label edCmdWWrite
load8 r0 fd
cmp r0 r0 r0
skipneqz r0
jmp edCmdWPrint
mov r0 SyscallIdFlush
load16 r1 pathPtr
syscall
label edCmdWPrint
load8 r0 silent
cmp r0 r0 r0
skipeqz r0
ret
load16 r0 fileLen
call putdec
mov r0 '\n'
call putc0
ret

; q and Q: quit
label edCmdQ
call edCheckEnd
jmp edQuit

; h: print the last error message
label edCmdHelp
call edCheckEnd
label edCmdHelpPrint
load16 r0 errPtr
cmp r1 r0 r0
skipneqz r1
ret
call puts0
mov r0 '\n'
call putc0
ret

; H: toggle printing error messages (printing the last one when turned on)
label edCmdHelpMode
call edCheckEnd
mov r1 verbose
load8 r0 r1
mov r2 1
xor r0 r0 r2
store8 r1 r0
cmp r0 r0 r0
skipeqz r0
jmp edCmdHelpPrint
ret

; P: toggle the '*' prompt
label edCmdPrompt
call edCheckEnd
mov r1 promptOn
load8 r0 r1
mov r2 1
xor r0 r0 r2
store8 r1 r0
ret

; s/PATTERN/REPLACEMENT/[g]: replace the first (or with g, every) occurrence of PATTERN in each line (plain text, not a regular expression)
label edCmdS
call edDefaultRange
; Split command into pattern and replacement, at the delimiter (the character after the s)
load16 r0 parsePtr
load8 r4 r0 ; delimiter
cmp r1 r4 r4
skipneqz r1
jmp edFailNoPat
inc r0
mov r1 sPat
store16 r1 r0
label edCmdSPat
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edFailNoPat
cmp r2 r1 r4
skipneq r2
jmp edCmdSPatEnd
inc r0
jmp edCmdSPat
label edCmdSPatEnd
mov r1 0
store8 r0 r1
inc r0
mov r1 sRepl
store16 r1 r0
label edCmdSRepl
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edCmdSFlags
cmp r2 r1 r4
skipneq r2
jmp edCmdSReplEnd
inc r0
jmp edCmdSRepl
label edCmdSReplEnd
mov r1 0
store8 r0 r1
inc r0
label edCmdSFlags
mov r1 0
store8 sG r1
load8 r1 r0
mov r2 'g'
cmp r2 r1 r2
skipeq r2
jmp edCmdSFlagsDone
mov r1 1
mov r2 sG
store8 r2 r1
inc r0
label edCmdSFlagsDone
mov r1 parsePtr
store16 r1 r0
call edCheckEnd
load16 r0 sPat
load8 r1 r0
cmp r1 r1 r1
skipneqz r1
jmp edFailNoPat
call strlen
mov r1 sPatLen
store16 r1 r0
load16 r0 sRepl
call strlen
mov r1 sReplLen
store16 r1 r0
call edCheckWritable
; Loop over lines
mov r0 0
store8 sMatched r0
mov r0 addr1
load16 r0 r0
mov r1 sK
store16 r1 r0
label edCmdSLine
mov r0 0
mov r1 sIdx
store16 r1 r0
label edCmdSFind
load16 r0 sK
call edReadLine
mov r0 text
load16 r1 sIdx
add r0 r0 r1
load16 r1 sPat
call edFindSub
cmp r1 r0 r0
skipneqz r1
jmp edCmdSNext
; Replace this occurrence (in the file), keeping the line's start offset cached
mov r1 text
sub r0 r0 r1
store16 sIdx r0
mov r1 rlStart
load16 r1 r1
add r0 r0 r1
load16 r1 sPatLen
load16 r2 sRepl
load16 r3 sReplLen
call edReplace
load16 r0 sK
store16 cacheLine r0
mov r1 cur
store16 r1 r0
load16 r0 rlStart
store16 cacheOff r0
mov r0 1
mov r1 sMatched
store8 r1 r0
load8 r0 sG
cmp r0 r0 r0
skipneqz r0
jmp edCmdSNext
; Global - search again after the replacement
load16 r0 sIdx
load16 r1 sReplLen
add r0 r0 r1
mov r1 sIdx
store16 r1 r0
jmp edCmdSFind
label edCmdSNext
load16 r0 sK
load16 r1 addr2
cmp r1 r0 r1
skiplt r1
jmp edCmdSDone
inc r0
mov r1 sK
store16 r1 r0
jmp edCmdSLine
label edCmdSDone
load8 r0 sMatched
cmp r0 r0 r0
skipneqz r0
jmp edFailNoMatch
ret

; edCheckEnd - fails unless the command line has been parsed to its end
label edCheckEnd
load16 r0 parsePtr
load8 r0 r0
cmp r0 r0 r0
skipeqz r0
jmp edFailSuffix
ret

; edDefaultRange - uses the current line if no addresses were given, then checks 1<=addr1<=addr2<=lineCount
label edDefaultRange
load8 r0 naddr
cmp r0 r0 r0
skipeqz r0
jmp edCheckRange
load16 r0 cur
store16 addr1 r0
mov r1 addr2
store16 r1 r0
label edCheckRange
load16 r0 addr1
cmp r1 r0 r0
skipneqz r1
jmp edFailAddr
load16 r1 addr2
cmp r2 r0 r1
skiple r2
jmp edFailAddr
load16 r0 lineCount
cmp r2 r1 r0
skiple r2
jmp edFailAddr
ret

; r0=edSingleAddr() - the addressed line (or the current line), which may be 0, failing if past the end
label edSingleAddr
load8 r0 naddr
cmp r0 r0 r0
skipeqz r0
jmp edSingleAddrGiven
load16 r0 cur
jmp edSingleAddrCheck
label edSingleAddrGiven
load16 r0 addr2
label edSingleAddrCheck
load16 r1 lineCount
cmp r1 r0 r1
skiple r1
jmp edFailAddr
ret

; edCheckWritable - fails if the file is read-only, and creates it if new
label edCheckWritable
load8 r0 readOnly
cmp r0 r0 r0
skipneqz r0
jmp edCheckWritableNotRO
mov r0 errReadOnlyStr
jmp edFail
label edCheckWritableNotRO
load8 r0 fd
cmp r0 r0 r0
skipeqz r0
ret
mov r0 0
jmp edResize

; edDeleteRange - deletes lines addr1 to addr2
label edDeleteRange
load16 r0 addr1
call edLineOffset
mov r1 dStart
store16 r1 r0
load16 r0 addr2
inc r0
call edLineOffset
load16 r1 dStart
sub r1 r0 r1
load16 r0 dStart
mov r2 0
mov r3 0
call edReplace
; Update line count and cache (the first deleted line's offset is now that of the line after them)
load16 r0 lineCount
load16 r1 addr2
sub r0 r0 r1
load16 r1 addr1
add r0 r0 r1
dec r0
store16 lineCount r0
mov r2 cacheLine
store16 r2 r1
load16 r0 dStart
mov r1 cacheOff
store16 r1 r0
ret

; edInput(r0=line number) - reads lines from stdin until a '.' line, inserting them before the given line (lineCount+1 for the end)
label edInput
mov r1 inLine
store16 r1 r0
call edCheckWritable
load16 r0 inLine
call edLineOffset
store16 inOff r0
; If inserting at the end of a file whose last line has no newline, add one first
mov r1 fileLen
load16 r1 r1
cmp r2 r0 r1
skipeq r2
jmp edInputStart
cmp r2 r1 r1
skipneqz r2
jmp edInputStart
call edLastIsNewline
cmp r0 r0 r0
skipeqz r0
jmp edInputStart
load16 r0 fileLen
mov r1 0
mov r2 newlineStr
mov r3 1
call edReplace
load16 r0 fileLen
mov r1 inOff
store16 r1 r0
label edInputStart
mov r0 1
mov r1 inAtStart
store8 r1 r0
label edInputLoop
mov r0 FdStdin
mov r1 stdinOffset
mov r2 line
mov r3 LineMax
call fgets32
cmp r1 r0 r0
skipneqz r1
jmp edInputEof
store16 inLen r0
mov r1 r0
mov r0 stdinOffset
call int32add16
; Turn a CR LF line ending (e.g. from telnet) into LF
load16 r0 inLen
cmp r1 r0 2
skipge r1
jmp edInputNoCr
mov r1 line
add r1 r1 r0
dec r1
load8 r2 r1
cmp r3 r2 '\n'
skipeq r3
jmp edInputNoCr
dec r1
load8 r2 r1
cmp r3 r2 '\r'
skipeq r3
jmp edInputNoCr
mov r2 '\n'
store8 r1 r2
inc r1
mov r2 0
store8 r1 r2
dec r0
mov r1 inLen
store16 r1 r0
label edInputNoCr
; A line of just '.' ends input
load8 r0 inAtStart
cmp r0 r0 r0
skipneqz r0
jmp edInputInsert
mov r0 line
load8 r1 r0
cmp r2 r1 '.'
skipeq r2
jmp edInputInsert
inc r0
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edInputDone
cmp r2 r1 '\n'
skipneq r2
jmp edInputDone
label edInputInsert
load16 r0 inOff
mov r1 0
mov r2 line
load16 r3 inLen
call edReplace
load16 r0 inOff
load16 r1 inLen
add r0 r0 r1
mov r2 inOff
store16 r2 r0
; Line complete? (a long line may be read in parts)
mov r0 line
add r0 r0 r1
dec r0
load8 r0 r0
cmp r1 r0 '\n'
skipneq r1
jmp edInputLineDone
mov r0 0
mov r1 inAtStart
store8 r1 r0
jmp edInputLoop
label edInputLineDone
call edInputCountLine
jmp edInputLoop
label edInputEof
; End of input part way through a line - end it
load8 r0 inAtStart
cmp r0 r0 r0
skipeqz r0
jmp edInputDone
load16 r0 inOff
mov r1 0
mov r2 newlineStr
mov r3 1
call edReplace
load16 r0 inOff
inc r0
mov r1 inOff
store16 r1 r0
call edInputCountLine
label edInputDone
; The last inserted line becomes current (or the line before the insertion point, if none were)
load16 r0 inLine
dec r0
mov r1 cur
store16 r1 r0
ret

; edInputCountLine - a whole line has been inserted: count it and move on to the next line number
label edInputCountLine
mov r0 1
store8 inAtStart r0
mov r0 lineCount
load16 r0 r0
inc r0
mov r1 lineCount
store16 r1 r0
load16 r0 inLine
inc r0
store16 inLine r0
mov r1 cacheLine
store16 r1 r0
load16 r0 inOff
mov r1 cacheOff
store16 r1 r0
ret

; edParseAddr - parses an address at parsePtr (a number, '.', '$', '/TEXT/', or '+'/'-', each optionally followed by +N/-N), returning r0=line number and r1=1 if found, or r1=0 if there is none
label edParseAddr
load16 r0 parsePtr
load8 r1 r0
cmp r2 r1 '0'
skipge r2
jmp edPANotDigit
cmp r2 r1 '9'
skiple r2
jmp edPANotDigit
call edParseNum
jmp edPAOffsets
label edPANotDigit
cmp r2 r1 '.'
skipeq r2
jmp edPANotDot
inc r0
mov r1 parsePtr
store16 r1 r0
load16 r0 cur
jmp edPAOffsets
label edPANotDot
cmp r2 r1 '$'
skipeq r2
jmp edPANotDollar
inc r0
mov r1 parsePtr
store16 r1 r0
load16 r0 lineCount
jmp edPAOffsets
label edPANotDollar
cmp r2 r1 '/'
skipneq r2
jmp edPASearch
cmp r2 r1 '+'
skipneq r2
jmp edPARelative
cmp r2 r1 '-'
skipneq r2
jmp edPARelative
mov r1 0 ; no address
ret
label edPARelative
load16 r0 cur
; fall through into edPAOffsets
label edPAOffsets
mov r1 paVal
store16 r1 r0
label edPAOffsetLoop
load16 r0 parsePtr
load8 r1 r0
cmp r2 r1 '+'
skipneq r2
jmp edPAOffsetSign
cmp r2 r1 '-'
skipeq r2
jmp edPADone
label edPAOffsetSign
push8 r1
inc r0
store16 parsePtr r0
load8 r1 r0
mov r0 1 ; (a sign without a number means 1)
mov r2 '0'
cmp r2 r1 r2
skipge r2
jmp edPAOffsetApply
cmp r2 r1 '9'
skiple r2
jmp edPAOffsetApply
call edParseNum
label edPAOffsetApply
pop8 r1
mov r2 paVal
load16 r3 r2
cmp r4 r1 '+'
skipneq r4
jmp edPAOffsetAdd
sub r3 r3 r0 ; (going below 0 wraps to a large number, which then fails as an invalid address)
jmp edPAOffsetStore
label edPAOffsetAdd
add r3 r3 r0
label edPAOffsetStore
store16 r2 r3
jmp edPAOffsetLoop
label edPADone
load16 r0 paVal
mov r1 1
ret
; '/TEXT/' - the next line (wrapping round) containing TEXT
label edPASearch
inc r0
mov r1 paPat
store16 r1 r0
label edPASearchEnd
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edPASearchEndFound
cmp r2 r1 '/'
skipneq r2
jmp edPASearchSlash
inc r0
jmp edPASearchEnd
label edPASearchSlash
mov r1 0
store8 r0 r1
inc r0
label edPASearchEndFound
mov r1 parsePtr
store16 r1 r0
load16 r0 paPat
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp edFailNoPat
load16 r0 lineCount
store16 paCount r0
mov r0 cur
load16 r0 r0
mov r1 paK
store16 r1 r0
label edPASearchLoop
load16 r0 paCount
cmp r1 r0 r0
skipneqz r1
jmp edFailNoMatch
dec r0
store16 paCount r0
mov r0 paK
load16 r0 r0
inc r0
mov r1 lineCount
load16 r1 r1
cmp r1 r0 r1
skiple r1
mov r0 1
mov r1 paK
store16 r1 r0
call edReadLine
mov r0 text
load16 r1 paPat
call edFindSub
cmp r0 r0 r0
skipneqz r0
jmp edPASearchLoop
load16 r0 paK
jmp edPAOffsets

; r0=edParseNum() - parses decimal digits at parsePtr, advancing it
label edParseNum
load16 r1 parsePtr
mov r0 0
label edParseNumLoop
load8 r2 r1
mov r3 '0'
cmp r4 r2 r3
skipge r4
jmp edParseNumDone
mov r3 '9'
cmp r4 r2 r3
skiple r4
jmp edParseNumDone
mul r0 r0 10
mov r3 '0'
sub r2 r2 r3
add r0 r0 r2
inc r1
jmp edParseNumLoop
label edParseNumDone
mov r2 parsePtr
store16 r2 r1
ret

; r0=edFindSub(haystack=r0, needle=r1) - returns the address of the first occurrence of needle (non-empty) in haystack, or 0
label edFindSub
mov r2 fsNeedle
store16 r2 r1
label edFindSubStart
mov r1 r0
load16 r2 fsNeedle
label edFindSubCmp
load8 r4 r2
cmp r3 r4 r4
skipneqz r3
ret ; end of needle - found at r0
load8 r3 r1
cmp r3 r3 r4
skipeq r3
jmp edFindSubNext
inc r1
inc r2
jmp edFindSubCmp
label edFindSubNext
load8 r3 r0
cmp r3 r3 r3
skipneqz r3
jmp edFindSubNone
inc r0
jmp edFindSubStart
label edFindSubNone
mov r0 0
ret

; edPrintLine(r0=line number) - prints the line (preceded by its number and a tab if plNum is set)
label edPrintLine
store16 cmdK r0
mov r1 plNum
load8 r1 r1
cmp r1 r1 r1
skipneqz r1
jmp edPrintLineText
call putdec
mov r0 9 ; tab
call putc0
label edPrintLineText
load16 r0 cmdK
call edLineOffset
mov r1 plOff
store16 r1 r0
load16 r0 cmdK
inc r0
call edLineOffset
store16 plEnd r0
mov r0 '\n'
mov r1 plLast
store8 r1 r0
label edPrintLineLoop
load16 r0 plOff
load16 r1 plEnd
cmp r2 r0 r1
skipneq r2
jmp edPrintLineDone
sub r1 r1 r0
mov r2 LineLenMax
cmp r3 r1 r2
skiple r3
mov r1 r2
push16 r1
call edReadText
pop16 r4
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
mov r3 text
push16 r4
syscall
pop16 r4
mov r0 text
add r0 r0 r4
dec r0
load8 r0 r0
store8 plLast r0
mov r0 plOff
load16 r0 r0
add r0 r0 r4
mov r1 plOff
store16 r1 r0
jmp edPrintLineLoop
label edPrintLineDone
load8 r0 plLast
cmp r1 r0 '\n'
skipneq r1
ret
mov r0 '\n'
call putc0
ret

; edReadLine(r0=line number) - reads the line into text (without its newline, null-terminated), setting rlStart to its offset and rlLen to its length (including newline), failing if too long
label edReadLine
mov r1 rlK
store16 r1 r0
call edLineOffset
mov r1 rlStart
store16 r1 r0
load16 r0 rlK
inc r0
call edLineOffset
load16 r1 rlStart
sub r1 r0 r1
store16 rlLen r1
mov r2 LineLenMax
cmp r2 r1 r2
skiple r2
jmp edReadLineLong
load16 r0 rlStart
call edReadText
load16 r0 rlLen
mov r1 text
add r1 r1 r0
mov r2 0
store8 r1 r2
cmp r2 r0 r0
skipneqz r2
ret
dec r1
load8 r2 r1
cmp r3 r2 '\n'
skipeq r3
ret
mov r2 0
store8 r1 r2
ret
label edReadLineLong
mov r0 errLongStr
jmp edFail

; r0=edLineOffset(r0=line number) - returns the offset of the start of the given line (or the file length, for lines past the end)
; Starts from the cached line if possible, and caches the result
label edLineOffset
store16 loN r0
mov r1 cacheLine
load16 r1 r1
load16 r2 cacheOff
cmp r3 r0 r1
skiplt r3
jmp edLOStore
mov r1 1
mov r2 0
label edLOStore
store16 loL r1
mov r3 loOff
store16 r3 r2
label edLOLoop
load16 r0 loL
load16 r1 loN
cmp r2 r0 r1
skiplt r2
jmp edLOFound
; Read next chunk
load16 r0 loOff
load16 r1 fileLen
sub r1 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edLOEnd
mov r2 LineLenMax
cmp r3 r1 r2
skiple r3
mov r1 r2
push16 r1
call edReadText
pop16 r1
; Scan it for newlines: r0=index, r1=chunk length, r2=line number
mov r0 0
load16 r2 loL
label edLOScan
cmp r3 r0 r1
skipneq r3
jmp edLOChunkDone
mov r3 text
add r3 r3 r0
load8 r3 r3
inc r0
cmp r4 r3 '\n'
skipeq r4
jmp edLOScan
inc r2
load16 r3 loN
cmp r3 r2 r3
skipeq r3
jmp edLOScan
; Found the start of the line
store16 loL r2
mov r1 loOff
load16 r1 r1
add r1 r1 r0
mov r2 loOff
store16 r2 r1
jmp edLOFound
label edLOChunkDone
store16 loL r2
mov r3 loOff
load16 r0 r3
add r0 r0 r1
store16 r3 r0
jmp edLOLoop
label edLOFound
load16 r0 loL
store16 cacheLine r0
mov r0 loOff
load16 r0 r0
mov r1 cacheOff
store16 r1 r0
label edLOEnd
load16 r0 loOff
ret

; edReadText(r0=offset, r1=length) - reads from the file into text, failing on a short read
label edReadText
mov r4 r1
mov r2 r0
mov r0 SyscallIdRead
load8 r1 fd
mov r3 text
push16 r4
syscall
pop16 r4
cmp r4 r0 r4
skipeq r4
jmp edFailIO
ret

; edWriteData(r0=offset, r1=data, r2=length) - writes to the file, failing on a short write
label edWriteData
mov r4 r2
mov r3 r1
mov r2 r0
mov r0 SyscallIdWrite
load8 r1 fd
push16 r4
syscall
pop16 r4
cmp r4 r0 r4
skipeq r4
jmp edFailIO
ret

; r0=edLastIsNewline() - 1 if the file is empty or ends in a newline, 0 otherwise
label edLastIsNewline
load16 r0 fileLen
cmp r1 r0 r0
skipneqz r1
jmp edLastIsNewlineTrue
dec r0
mov r1 1
call edReadText
load8 r0 text
cmp r1 r0 '\n'
skipeq r1
jmp edLastIsNewlineFalse
label edLastIsNewlineTrue
mov r0 1
ret
label edLastIsNewlineFalse
mov r0 0
ret

; edCountLines - sets lineCount by counting the file's newlines (and a final line without one)
label edCountLines
mov r0 0
store16 lineCount r0
mov r1 frSrc
store16 r1 r0
label edCountLinesLoop
load16 r0 frSrc
load16 r1 fileLen
sub r1 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edCountLinesEnd
mov r2 LineLenMax
cmp r3 r1 r2
skiple r3
mov r1 r2
push16 r1
call edReadText
pop16 r1
load16 r2 frSrc
add r2 r2 r1
store16 frSrc r2
mov r0 0
load16 r2 lineCount
label edCountLinesScan
cmp r3 r0 r1
skipneq r3
jmp edCountLinesChunkDone
mov r3 text
add r3 r3 r0
load8 r3 r3
inc r0
cmp r4 r3 '\n'
skipneq r4
inc r2
jmp edCountLinesScan
label edCountLinesChunkDone
mov r0 lineCount
store16 r0 r2
jmp edCountLinesLoop
label edCountLinesEnd
call edLastIsNewline
cmp r0 r0 r0
skipeqz r0
ret
mov r0 lineCount
load16 r1 r0
inc r1
store16 r0 r1
ret

; edOpen - opens the file (read-write, or read-only if that fails), exiting if it cannot be opened
label edOpen
mov r0 SyscallIdOpen
load16 r1 pathPtr
mov r2 FdModeRW
syscall
cmp r1 r0 r0
skipeqz r1
jmp edOpenDone
mov r0 SyscallIdOpen
load16 r1 pathPtr
mov r2 FdModeRO
syscall
cmp r1 r0 r0
skipneqz r1
jmp edOpenFail
mov r1 1
mov r2 readOnly
store8 r2 r1
label edOpenDone
mov r1 fd
store8 r1 r0
ret
label edOpenFail
mov r0 errOpenStr
jmp edFatal

; edCheckReadOnly - sets readOnly if the file cannot be written (read-only volumes still allow opening for writing), by writing its first byte back
label edCheckReadOnly
load16 r0 fileLen
cmp r0 r0 r0
skipneqz r0
ret
mov r0 0
mov r1 1
call edReadText
mov r0 SyscallIdWrite
load8 r1 fd
mov r2 0
mov r3 text
mov r4 1
syscall
cmp r0 r0 r0
skipeqz r0
ret
mov r0 1
mov r1 readOnly
store8 r1 r0
ret

; edResize(r0=new size) - resizes (or creates) the file, which must be closed to do so, then reopens it
label edResize
store16 resizeSize r0
mov r1 fd
load8 r1 r1
cmp r0 r1 r1
skipneqz r0
jmp edResizeClosed
mov r0 SyscallIdClose
syscall
label edResizeClosed
mov r0 SyscallIdResizeFile
load16 r1 pathPtr
load16 r2 resizeSize
syscall
mov r1 resizeOk
store16 r1 r0
call edOpen
load16 r0 resizeOk
cmp r0 r0 r0
skipneqz r0
jmp edFailIO
ret

; edReplace(r0=offset, r1=old length, r2=data, r3=new length) - replaces old length bytes of the file at offset with the given data,
; growing or shrinking the file and moving everything after them along as needed
label edReplace
store16 frOff r0
mov r4 frOld
store16 r4 r1
store16 frData r2
mov r4 frNew
store16 r4 r3
cmp r4 r3 r1
skipgt r4
jmp edReplaceNotGrow
; Growing - check the size (which must stay below 65535)
sub r3 r3 r1
load16 r0 fileLen
add r1 r0 r3
cmp r2 r1 r0
skipgt r2
jmp edReplaceTooLarge
mov r2 65535
cmp r2 r1 r2
skipneq r2
jmp edReplaceTooLarge
mov r2 frFileLen
store16 r2 r1
mov r1 frSrc
store16 r1 r0 ; (frSrc is the end of the data still to move)
load16 r0 frFileLen
call edResize
; Move the rest of the file along, a chunk at a time from the end
label edReplaceGrowLoop
load16 r0 frOff
load16 r1 frOld
add r0 r0 r1
load16 r1 frSrc
sub r1 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edReplaceGrowDone
mov r2 LineLenMax
cmp r3 r1 r2
skiple r3
mov r1 r2
load16 r2 frSrc
sub r2 r2 r1
store16 frSrc r2
mov r0 r2
push16 r1
call edReadText
pop16 r2
load16 r0 frSrc
load16 r1 frNew
add r0 r0 r1
load16 r1 frOld
sub r0 r0 r1
mov r1 text
call edWriteData
jmp edReplaceGrowLoop
label edReplaceGrowDone
load16 r0 frFileLen
mov r1 fileLen
store16 r1 r0
jmp edReplaceWrite
label edReplaceNotGrow
cmp r4 r3 r1
skipneq r4
jmp edReplaceWrite
; Shrinking - move the rest of the file back, a chunk at a time from the start, then shrink the file
load16 r0 frOff
add r1 r0 r1
add r0 r0 r3
store16 frSrc r1
mov r2 frDest
store16 r2 r0
label edReplaceShrinkLoop
load16 r0 frSrc
load16 r1 fileLen
sub r1 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp edReplaceShrinkDone
mov r2 LineLenMax
cmp r3 r1 r2
skiple r3
mov r1 r2
push16 r1
call edReadText
pop16 r2
push16 r2
load16 r0 frDest
mov r1 text
call edWriteData
pop16 r2
load16 r1 frSrc
add r1 r1 r2
store16 frSrc r1
mov r0 frDest
load16 r1 r0
add r1 r1 r2
store16 r0 r1
jmp edReplaceShrinkLoop
label edReplaceShrinkDone
load16 r0 fileLen
load16 r1 frOld
sub r0 r0 r1
load16 r1 frNew
add r0 r0 r1
mov r1 fileLen
store16 r1 r0
call edResize
label edReplaceWrite
load16 r0 frOff
load16 r1 frData
load16 r2 frNew
jmp edWriteData
label edReplaceTooLarge
mov r0 errTooLargeStr
jmp edFail
