; logrange FILE FROM TO [POINTS] - prints the lines of FILE whose first field (a time, e.g. from dhtlog) is at least FROM and less than TO
; The file's lines must be in time order: the range is found by a binary search, so only a few lines are read however large the file is.
; With POINTS, prints at most that many lines spread evenly across the range (e.g. for a chart), rather than every line.

require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32cmp.s
requireend lib/std/int32/int32div.s
requireend lib/std/int32/int32get.s
requireend lib/std/int32/int32set.s
requireend lib/std/int32/int32shift.s
requireend lib/std/int32/int32str.s
requireend lib/std/int32/int32sub.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strtoint.s

const LineBufLen 48 ; longer lines are read in pieces

db usageStr 'usage: logrange FILE FROM TO [POINTS]\n',0
db openErrorStr 'could not open: ',0

ab fd 1
aw pathPtr 1
aw points 1
aw fileLen 2
aw fromTime 2
aw toTime 2
aw lineTime 2
aw lo 2
aw hi 2
aw mid 2
aw pos 2
aw startOff 2
aw endOff 2
aw step 2
aw target 2
ab lineBuf LineBufLen

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Args
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 pathPtr
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 r0
mov r0 fromTime
call int32fromStr
mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 r0
mov r0 toTime
call int32fromStr
mov r0 points
mov r1 0
store16 r0 r1
mov r0 SyscallIdArgvN
mov r1 4
syscall
cmp r1 r0 r0
skipneqz r1
jmp argsDone
call strtoint
mov r1 points
store16 r1 r0
label argsDone

; Open file and get its length
mov r0 SyscallIdOpen
mov r1 pathPtr
load16 r1 r1
mov r2 FdModeRO
syscall
cmp r1 r0 r0
skipneqz r1
jmp openError
mov r1 fd
store8 r1 r0
mov r0 SyscallIdGetFileLen32
mov r1 pathPtr
load16 r1 r1
mov r2 fileLen
syscall

; Find start of range (first line with time>=from) and end (first line with time>=to)
mov r0 fromTime
call findFirst
mov r0 startOff
mov r1 pos
call int32set32
mov r0 toTime
call findFirst
mov r0 endOff
mov r1 pos
call int32set32

; Every line wanted?
mov r0 points
load16 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp printAll

; step=(endOff-startOff)/points
mov r0 step
mov r1 endOff
call int32set32
mov r0 step
mov r1 startOff
call int32sub32
mov r0 step
mov r1 points
load16 r1 r1
call int32div16
mov r0 target
mov r1 startOff
call int32set32

; Print the line starting at or after each target
label pointsLoop
mov r0 points
load16 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp done
dec r0
mov r1 points
store16 r1 r0
mov r0 target
call nextLineStart
mov r0 pos
mov r1 endOff
call int32LessThan
cmp r0 r0 r0
skipneqz r0
jmp done
call printLine ; (leaves pos at the start of the next line)
; target=max(target+step, pos)
mov r0 target
mov r1 step
call int32add32
mov r0 target
mov r1 pos
call int32LessThan
cmp r0 r0 r0
skipneqz r0
jmp pointsLoop
mov r0 target
mov r1 pos
call int32set32
jmp pointsLoop

; Print every line in range
label printAll
mov r0 pos
mov r1 startOff
call int32set32
label printAllLoop
mov r0 pos
mov r1 endOff
call int32LessThan
cmp r0 r0 r0
skipneqz r0
jmp done
call printLine
jmp printAllLoop

label done
mov r0 0
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

label openError
mov r0 openErrorStr
call puts0
mov r0 pathPtr
load16 r0 r0
call puts0
mov r0 '\n'
call putc0
mov r0 1
call exit

; printLine() - prints the line at pos, advancing pos past it
label printLine
mov r0 fd
load8 r0 r0
mov r1 pos
mov r2 lineBuf
mov r3 LineBufLen
call fgets32
cmp r1 r0 r0
skipneqz r1
ret
push16 r0
mov r1 r0
mov r0 pos
call int32add16
pop16 r4
push16 r4
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
mov r3 lineBuf
syscall
pop16 r4
mov r0 lineBuf
add r0 r0 r4
dec r0
load8 r0 r0
mov r1 '\n'
cmp r0 r0 r1
skipeq r0
jmp printLine
ret

; nextLineStart(x=r0) - sets pos to the offset of the first line starting at or after offset x (fileLen if none)
label nextLineStart
mov r1 r0
mov r0 pos
call int32set32
mov r0 pos
call int32getUpper16
push16 r0
mov r0 pos
call int32getLower16
pop16 r1
or r0 r0 r1
cmp r0 r0 r0
skipneqz r0
ret ; 0 is always a line start
; Read from the byte before x up to the end of that line
mov r0 pos
mov r1 1
call int32sub16
label nextLineStartLoop
mov r0 fd
load8 r0 r0
mov r1 pos
mov r2 lineBuf
mov r3 LineBufLen
call fgets32
cmp r1 r0 r0
skipneqz r1
jmp nextLineStartEof
push16 r0
mov r1 r0
mov r0 pos
call int32add16
pop16 r0
mov r1 lineBuf
add r1 r1 r0
dec r1
load8 r1 r1
mov r2 '\n'
cmp r1 r1 r2
skipeq r1
jmp nextLineStartLoop
ret
label nextLineStartEof
mov r0 pos
mov r1 fileLen
call int32set32
ret

; r0=atOrAfter(x=r0, time=r1) - sets pos as nextLineStart(x) does, returning 1 if there is no line there or its time is at least the given time, otherwise 0
label atOrAfter
push16 r1
call nextLineStart
mov r0 pos
mov r1 fileLen
call int32LessThan
cmp r0 r0 r0
skipeqz r0
jmp atOrAfterRead
pop16 r1
mov r0 1
ret
label atOrAfterRead
mov r0 fd
load8 r0 r0
mov r1 pos
mov r2 lineBuf
mov r3 LineBufLen
call fgets32
mov r0 lineTime
mov r1 lineBuf
call int32fromStr
mov r0 lineTime
pop16 r1
call int32LessThan
mov r1 1
xor r0 r0 r1
ret

; findFirst(time=r0) - sets pos to the start of the first line whose time is at least the given time (fileLen if none)
; (binary search for the smallest offset x for which atOrAfter(x) holds - it always does for x=fileLen)
label findFirst
push16 r0
mov r0 lo
mov r1 0
call int32set16
mov r0 hi
mov r1 fileLen
call int32set32
label findFirstLoop
mov r0 lo
mov r1 hi
call int32LessThan
cmp r0 r0 r0
skipneqz r0
jmp findFirstDone
; mid=(lo+hi)/2
mov r0 mid
mov r1 lo
call int32set32
mov r0 mid
mov r1 hi
call int32add32
mov r0 mid
mov r1 1
call int32ShiftRight
; test mid
pop16 r1
push16 r1
mov r0 mid
call atOrAfter
cmp r0 r0 r0
skipneqz r0
jmp findFirstGoRight
mov r0 hi
mov r1 mid
call int32set32
jmp findFirstLoop
label findFirstGoRight
mov r0 lo
mov r1 mid
call int32set32
mov r0 lo
mov r1 1
call int32add16
jmp findFirstLoop
label findFirstDone
pop16 r1
mov r0 lo
call nextLineStart
ret
