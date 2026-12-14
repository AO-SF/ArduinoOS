require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32cmp.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/getabspath.s
requireend lib/std/proc/getpath.s
requireend lib/std/proc/openpath.s
requireend lib/std/str/strcat.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strrchr.s

; This is also built as mv (detected from argv[0]), which removes the source once it has been copied
db usageStr 'usage: cp/mv SOURCE DEST (DEST can be a directory)\n', 0
db mvStr 'mv', 0
db errorStrRemove 'could not remove source\n', 0
db errorStrMoveDir 'could not move directory\n', 0
const PathMaxMinus1 63 ; (leaving room for the '/' added)
db errorStrBadSource 'could not open source\n', 0
db errorStrBadDest 'could not create/open dest\n', 0
db errorStrDestSize 'could not create dest at the size of source (out of space?)\n', 0
db errorStrRead 'could not read source\n', 0
db errorStrWrite 'could not write dest\n', 0

ab buf PathMax
ab srcBuf PathMax
ab moveMode 1
ab sourceFd 1
ab destFd 1

aw fileOffset 2 ; 32 bit integer
aw sourceLen 2 ; 32 bit integer

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Run as mv?
mov r0 SyscallIdArgvN
mov r1 0
syscall
push16 r0
mov r1 '/'
call strrchr
pop16 r1
skipeq r0 0
inc r0
skipneq r0 0
mov r0 r1
mov r1 mvStr
call strcmp
skipeq r0 0
mov r0 1
xor r0 r0 1
store8 moveMode r0

; Get source argument and call getpath on it
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp showUsage

mov r1 r0
mov r0 srcBuf
call getpath

; Open source file
mov r0 srcBuf
mov r1 FdModeRO
call openpath
cmp r1 r0 r0
skipneqz r1
jmp couldNotOpenSource
store8 sourceFd r0

; Grab size of source
mov r0 SyscallIdGetFileLen32
mov r1 srcBuf
mov r2 fileOffset
syscall

; Get dest argument and call getpath on it
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp showUsage

mov r1 r0
mov r0 buf
call getpath

; If dest is a directory, copy into it (with the source's file name)
mov r0 SyscallIdIsDir
mov r1 buf
syscall
skipneq r0 0
jmp destNotDir
mov r0 SyscallIdArgvN
mov r1 1
syscall
push16 r0
mov r1 '/'
call strrchr
skipneq r0 0
jmp destBaseFound
inc r0
mov r1 r6
dec2 r1
store16 r1 r0 ; replace source argument with its base name
label destBaseFound
mov r0 buf
call strlen
push16 r0
mov r0 r6
dec4 r0
load16 r0 r0
call strlen
pop16 r1
add r0 r0 r1
skiplt r0 PathMaxMinus1
jmp couldNotOpenDest ; (too long)
mov r0 buf
call strlen
mov r1 buf
add r0 r0 r1
dec r0
load8 r1 r0
skipneq r1 '/' ; (dest is '/' or ends in one)
jmp destSlashAdded
inc r0
mov r1 '/'
store8 r0 r1
inc r0
mov r1 0
store8 r0 r1
label destSlashAdded
mov r0 buf
pop16 r1
call strcat
label destNotDir

; Moving a file onto itself? Nothing to do
load8 r0 moveMode
skipneq r0 0
jmp notSamePath
mov r0 srcBuf
mov r1 buf
call strcmp
skipneq r0 0
jmp success
label notSamePath

; Moving? Try renaming first, which is quicker and keeps the data where it is (but only works within a volume), replacing any existing file
load8 r0 moveMode
skipneq r0 0
jmp notRenamed
mov r0 SyscallIdClose
load8 r1 sourceFd
syscall
mov r0 SyscallIdIsDir
mov r1 buf
syscall
skipeq r0 0
jmp renameTry
mov r0 SyscallIdDelete
mov r1 buf
syscall
label renameTry
mov r0 SyscallIdRename
mov r1 srcBuf
mov r2 buf
syscall
skipeq r0 0
jmp success
; Rename failed (e.g. a different volume) - copy instead (unless a directory, which cannot be copied)
mov r0 SyscallIdIsDir
mov r1 srcBuf
syscall
skipeq r0 0
jmp couldNotMoveDir
mov r0 srcBuf
mov r1 FdModeRO
call openpath
cmp r1 r0 r0
skipneqz r1
jmp couldNotOpenSource
store8 sourceFd r0
label notRenamed

; Create/resize dest path
mov r2 r0
mov r0 SyscallIdResizeFile32
mov r1 buf
mov r2 fileOffset
syscall

skipneq r0 0
jmp couldNotSizeDest

; Open dest
mov r0 buf
mov r1 FdModeWO
call openpath
cmp r1 r0 r0
skipneqz r1
jmp couldNotOpenDest
store8 destFd r0

; Copy source file to dest file, a buffer at a time
mov r0 sourceLen
mov r1 fileOffset
call int32set32
mov r0 fileOffset
mov r1 0
call int32set16
label cpCopyLoopStart
; Read a chunk from source (fewer bytes, or none, at the end)
mov r0 SyscallIdRead32
load8 r1 sourceFd
mov r2 fileOffset
mov r3 buf
mov r4 PathMax
syscall

skipneq r0 0
jmp cpCopyLoopEnd
; Write it, checking it was all written
mov r4 r0
push16 r4
mov r0 SyscallIdWrite32
load8 r1 destFd
mov r2 fileOffset
mov r3 buf
syscall
pop16 r4
cmp r1 r0 r4
skipeq r1
jmp couldNotWrite
; Advance and loop again for the next chunk
mov r0 fileOffset
mov r1 r4
call int32add16
jmp cpCopyLoopStart
label cpCopyLoopEnd
; Check all of the source was read (a failed read looks like the end of the file)
mov r0 fileOffset
mov r1 sourceLen
call int32Equal

skipneq r0 0
jmp couldNotRead

; Remove source if moving (closing it first)
load8 r0 moveMode
skipneq r0 0
jmp success
mov r0 SyscallIdClose
load8 r1 sourceFd
syscall
mov r0 SyscallIdClose
load8 r1 destFd
syscall
mov r0 SyscallIdDelete
mov r1 srcBuf
syscall
skipeq r0 0
jmp success
mov r0 errorStrRemove
call puts0
mov r0 1
call exit

; Exit (note: no need to close files as they are reclaimed by the OS automatically)
label success
mov r0 0
call exit

; Errors
label showUsage
mov r0 usageStr
call puts0
mov r0 1
call exit
label couldNotMoveDir
mov r0 errorStrMoveDir
call puts0
mov r0 1
call exit
label couldNotOpenSource
mov r0 errorStrBadSource
call puts0
mov r0 1
call exit
label couldNotOpenDest
mov r0 errorStrBadDest
call puts0
mov r0 1
call exit
label couldNotSizeDest
mov r0 errorStrDestSize
call puts0
mov r0 1
call exit
label couldNotRead
mov r0 errorStrRead
call puts0
mov r0 1
call exit
label couldNotWrite
mov r0 errorStrWrite
call puts0
mov r0 1
call exit
