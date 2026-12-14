require lib/sys/sys.s

requireend lib/std/int32/int32str.s
requireend lib/std/int32/int32set.s
requireend lib/std/int32/int32sub.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strlen.s

db usageStr 'usage: df [-a] [PATH...]\n', 0
db headerStr '      Size       Used       Free Path\n', 0
db allStr '-a', 0
db errorStr 'df: no volume found for ', 0
db newlineStr '\n', 0

ab pathBuf PathMax
aw space 4 ; total and free (32 bit each, as given by the getvolumespace syscall)
aw used 2 ; 32 bit
ab numBuf int32toStrBufSize
ab allMode 1
ab argN 1
ab volN 1
ab status 1

mov r0 0
store8 allMode r0
store8 status r0
mov r0 1
store8 argN r0

; -a option?
mov r0 SyscallIdArgvN
mov r1 1
syscall
skipneq r0 0
jmp listVolumes
mov r1 allStr
call strcmp
skipeq r0 0
jmp checkPaths
mov r0 1
store8 allMode r0
mov r0 2
store8 argN r0

; Paths given? Show the volume containing each
label checkPaths
mov r0 SyscallIdArgvN
load8 r1 argN
syscall
skipneq r0 0
jmp listVolumes
mov r0 headerStr
call puts0
label pathLoop
mov r0 SyscallIdArgvN
load8 r1 argN
syscall
skipneq r0 0
jmp done
load8 r1 argN
inc r1
store8 argN r1
call printVolume
jmp pathLoop

; Otherwise list every writable volume (or every volume with -a)
label listVolumes
mov r0 headerStr
call puts0
mov r0 0
store8 volN r0
label volumeLoop
mov r0 SyscallIdGetVolumeN
load8 r1 volN
mov r2 pathBuf
syscall
load8 r1 volN
inc r1
store8 volN r1
skipneq r0 0
jmp done
load8 r1 allMode
skipneq r1 0
skipeq r0 1 ; read-only
jmp volumeShow
jmp volumeLoop
label volumeShow
mov r0 pathBuf
call printVolume
jmp volumeLoop

label done
load8 r0 status
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

; printVolume(path=r0) - prints a line for the volume containing path (or an error)
label printVolume
push16 r0
mov r1 r0
mov r0 SyscallIdGetVolumeSpace
mov r2 space
syscall
skipneq r0 0
jmp printVolumeError
; Size, used, free
mov r0 space
call printNum
mov r0 used
mov r1 space
call int32set32
mov r0 used
mov r1 space
inc4 r1
call int32sub32
mov r0 used
call printNum
mov r0 space
inc4 r0
call printNum
; Path
mov r0 ' '
call putc0
pop16 r0
call puts0
mov r0 newlineStr
jmp puts0
label printVolumeError
mov r0 errorStr
call puts0
pop16 r0
call puts0
mov r0 newlineStr
call puts0
mov r0 1
store8 status r0
ret

; printNum(x=r0) - prints the 32 bit value pointed to by x, right aligned in 11 characters
label printNum
mov r1 r0
mov r0 numBuf
call int32toStr
mov r0 numBuf
call strlen
mov r1 11
sub r0 r1 r0
label printNumPad
skipge r0 1
jmp printNumPadDone
skiplt r0 128 ; (in case the number is longer than 11 digits)
jmp printNumPadDone
push8 r0
mov r0 ' '
call putc0
pop8 r0
dec r0
jmp printNumPad
label printNumPadDone
mov r0 numBuf
jmp puts0
