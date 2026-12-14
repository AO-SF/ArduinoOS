require lib/sys/sys.s

requireend lib/std/int32/int32str.s
requireend lib/std/mem/memcmp.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/getabspath.s
requireend lib/std/proc/getpwd.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strcpy.s
requireend lib/std/str/strlen.s

db longStr '-l', 0
db devStr '/dev/'
db pipeStr '/dev/pipe'
db errorStr 'ls: no such file or directory: ', 0

ab queryDir PathMax
ab queryDirFd 1
ab queryDirLen 1
ab longMode 1 ; -l given?
ab separator 1 ; printed after each name (' ' or '\n')
aw fileLen 2 ; 32 bit
ab numBuf int32toStrBufSize

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; -l option?
mov r0 0
store8 longMode r0
mov r0 ' '
store8 separator r0
; One name per line unless the output is a terminal (a device file other than a pipe - e.g. /dev/ttyS0 or a telnet connection), as for files and pipes (e.g. ls | wc -l) that is easier to process
mov r0 SyscallIdGetPath
mov r1 FdStdout
mov r2 queryDir
syscall
skipneq r0 0
jmp outputChecked
mov r0 queryDir
mov r1 pipeStr
mov r2 9
call memcmp
skipneq r0 0
jmp outputNotTerminal
mov r0 queryDir
mov r1 devStr
mov r2 5
call memcmp
skipneq r0 0
jmp outputChecked
label outputNotTerminal
mov r0 '\n'
store8 separator r0
label outputChecked
mov r0 SyscallIdArgvN
mov r1 1
syscall
skipneq r0 0
jmp noArg
mov r1 longStr
call strcmp
mov r1 1 ; index of path argument
skipeq r0 0
jmp gotOptions
mov r0 1
store8 longMode r0
mov r0 '\n'
store8 separator r0
mov r1 2
label gotOptions

; Check for path argument, otherwise use pwd
mov r0 SyscallIdArgvN
syscall

cmp r1 r0 r0
skipneqz r1
jmp noArg

mov r1 r0
mov r0 queryDir
call getabspath
jmp gotArg

label noArg
call getpwd
mov r1 r0
mov r0 queryDir
call strcpy
label gotArg

; Not a directory? Then list just the file itself, if it exists
mov r0 SyscallIdIsDir
mov r1 queryDir
syscall
skipeq r0 0
jmp isDir
mov r0 SyscallIdFileExists
mov r1 queryDir
syscall
skipneq r0 0
jmp notFound
mov r0 queryDir
call printEntry
mov r0 '\n'
call putc0
jmp success
label isDir

; Attempt to open queryDir
mov r0 SyscallIdOpen
mov r1 queryDir
mov r2 FdModeRO
syscall

store8 queryDirFd r0

; Check for bad fd
skipneq r0 0
jmp notFound

; Read path back from fd (to handle user passing relative paths for example)
mov r0 SyscallIdGetPath
load8 r1 queryDirFd
mov r2 queryDir
syscall

; Find queryDir length
mov r0 queryDir
call strlen
store8 queryDirLen r0

; Loop calling getChildN and printing results
mov r2 0
push8 r2

label loopStart
mov r0 SyscallIdDirGetChildN
load8 r1 queryDirFd
pop8 r2
mov r3 queryDir
syscall
inc r2

; End of children?

skipneq r0 0
jmp endOfList

push8 r2

; Strip queryDir from front of child path (queryDir now holds the child's full path)
mov r0 queryDir
load8 r1 queryDirLen
add r0 r0 r1

cmp r2 r1 1
skiple r2
inc r0

; Print child followed by a separator
call printEntry
load8 r0 separator
call putc0

; Loop again to look for another child
jmp loopStart

; Success - terminate list with newline (unless one entry per line)
label endOfList
load8 r0 separator
skipeq r0 '\n'
call newline

label success
; Exit (queryDir closed by OS)
mov r0 0
call exit

label newline
mov r0 '\n'
call putc0
ret

; printEntry(name=r0) - prints name, preceded in long mode by its type ('d' for a directory, '-' otherwise) and size, using the full path in queryDir
label printEntry
load8 r1 longMode
skipneq r1 0
jmp puts0
push16 r0
mov r0 SyscallIdIsDir
mov r1 queryDir
syscall
skipneq r0 0
jmp printEntryFile
mov r0 'd'
call putc0
mov r0 numBuf ; (no size for a directory)
mov r1 0
store8 r0 r1
jmp printEntrySize
label printEntryFile
mov r0 '-'
call putc0
mov r0 SyscallIdGetFileLen32
mov r1 queryDir
mov r2 fileLen
syscall
mov r0 numBuf
mov r1 fileLen
call int32toStr
label printEntrySize
; size right aligned in 7 characters, then a space
mov r0 numBuf
call strlen
mov r1 8
sub r0 r1 r0
label printEntryPad
push8 r0
mov r0 ' '
call putc0
pop8 r0
dec r0
skipeq r0 0
skiplt r0 128 ; (in case the size is longer than 7 digits)
jmp printEntryPadDone
jmp printEntryPad
label printEntryPadDone
mov r0 numBuf
call puts0
mov r0 ' '
call putc0
pop16 r0
jmp puts0

; Error
label notFound
mov r0 errorStr
call puts0
mov r0 queryDir
call puts0
mov r0 '\n'
call putc0
mov r0 1
call exit
