; tail [-n COUNT] FILE - prints the last COUNT (default 10) lines of FILE
; (reads backwards from the end, so only the lines printed are read, however large the file)

require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32get.s
requireend lib/std/int32/int32set.s
requireend lib/std/int32/int32sub.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strtoint.s

const DefaultLines 10
const ChunkSize 32

db usageStr 'usage: tail [-n COUNT] FILE\n',0
db dashNStr '-n',0
db openErrorStr 'could not open: ',0

ab fd 1
aw linesLeft 1
aw pathPtr 1
aw pos 2 ; 32 bit offset of the current chunk
aw chunkLen 1
ab skipLast 1 ; 1 while the file's final byte is still to be skipped (a newline there does not start a new line)
ab buf ChunkSize

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Parse args: [-n COUNT] FILE
mov r0 linesLeft
mov r1 DefaultLines
store16 r0 r1
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
push16 r0
mov r1 dashNStr
call strcmp
pop16 r1
cmp r0 r0 r0
skipneqz r0
jmp parseCount
mov r0 pathPtr
store16 r0 r1
jmp parseDone
label parseCount
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
call strtoint
mov r1 linesLeft
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 pathPtr
store16 r1 r0
label parseDone

; Open file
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

; Start at the end
mov r0 SyscallIdGetFileLen32
mov r1 pathPtr
load16 r1 r1
mov r2 pos
syscall
mov r0 skipLast
mov r1 1
store8 r0 r1

; No lines wanted?
mov r0 linesLeft
load16 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp done

; Read chunks backwards until enough newlines have been seen, or the start is reached
label chunkLoop
; chunkLen=min(ChunkSize, pos)
mov r0 pos
call int32getUpper16
cmp r0 r0 r0
skipeqz r0
jmp chunkFull
mov r0 pos
call int32getLower16
cmp r1 r0 r0
skipneqz r1
jmp printFrom ; at start of file (pos is 0)
mov r1 ChunkSize
cmp r1 r0 r1
skipge r1
jmp chunkLenSet
label chunkFull
mov r0 ChunkSize
label chunkLenSet
mov r1 chunkLen
store16 r1 r0
; pos-=chunkLen, then read chunk
mov r1 r0
mov r0 pos
call int32sub16
mov r0 SyscallIdRead32
mov r1 fd
load8 r1 r1
mov r2 pos
mov r3 buf
mov r4 chunkLen
load16 r4 r4
syscall
mov r1 chunkLen
load16 r1 r1
cmp r1 r0 r1
skipeq r1
jmp done ; read failed
; Scan chunk backwards (r3 is index)
mov r3 chunkLen
load16 r3 r3
mov r0 skipLast
load8 r0 r0
sub r3 r3 r0 ; skip final byte of the file
mov r1 skipLast
mov r0 0
store8 r1 r0
label scanLoop
cmp r0 r3 r3
skipneqz r0
jmp chunkLoop ; finished this chunk
dec r3
mov r0 buf
add r0 r0 r3
load8 r0 r0
mov r1 '\n'
cmp r0 r0 r1
skipeq r0
jmp scanLoop
; newline - is this the start of the last line we want?
mov r1 linesLeft
load16 r0 r1
dec r0
store16 r1 r0
cmp r0 r0 r0
skipeqz r0
jmp scanLoop
; yes - print from just after it
inc r3
mov r0 pos
mov r1 r3
call int32add16

; Print from pos to the end of the file
label printFrom
mov r0 SyscallIdRead32
mov r1 fd
load8 r1 r1
mov r2 pos
mov r3 buf
mov r4 ChunkSize
syscall
cmp r1 r0 r0
skipneqz r1
jmp done
push16 r0
mov r1 r0
mov r0 pos
call int32add16
pop16 r4
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
mov r3 buf
syscall
cmp r0 r0 r0
skipeqz r0
jmp printFrom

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
