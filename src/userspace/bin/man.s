require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/runpath.s
requireend lib/std/str/strcat.s
requireend lib/std/str/strcpy.s

db usageStr 'usage: man section page\n',0
db notFoundStr 'error: no such manual entry (most are in the extras on the SD card - see: man 7 sdcard)\n',0
db execStr 'error: could not display manual\n',0
db basePath '/usr/man/',0
db extrasBasePath '/media/sd/extras/man/',0
db slashStr '/',0
db bSlashStr 'b/',0
db catPath 'cat',0

aw sectionArg 1
aw pageArg 1

ab pathBuf 160 ; enough for the longest base path plus the section and page args (which can each be up to ArgLenMax), as strcat does not check lengths
ab argvBuffer 68 ; 'cat' plus null terminator, then the path (which must be shorter than PathMax to exist)

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Get args
mov r0 SyscallIdArgvN ; section number as string
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 sectionArg
store16 r1 r0

mov r0 SyscallIdArgvN ; page
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 pageArg
store16 r1 r0

; Look for the page in the built-in manuals first (section 1 is split over two volumes, /usr/man/1 and /usr/man/1b, as it is too big for one), then in the extras on the SD card (see man 7 sdcard)
mov r0 basePath
mov r1 slashStr
call tryPath
mov r0 basePath
mov r1 bSlashStr
call tryPath
mov r0 extrasBasePath
mov r1 slashStr
call tryPath
jmp notFound

; tryPath(base=r0, sep=r1) - builds base+section+sep+page in pathBuf and, if the file exists, displays it (otherwise returns)
label tryPath
push16 r1
mov r1 r0
mov r0 pathBuf
call strcpy
mov r0 pathBuf
mov r1 sectionArg
load16 r1 r1
call strcat
mov r0 pathBuf
pop16 r1
call strcat
mov r0 pathBuf
mov r1 pageArg
load16 r1 r1
call strcat

; Check file exists (an empty path means it was too long)
mov r0 SyscallIdFileExists
mov r1 pathBuf
syscall
cmp r0 r0 r0
skipneqz r0
ret

; create argv for exec call to cat
mov r0 argvBuffer ; start with 'cat' with a terminating null byte
mov r1 catPath
call strcpy

mov r0 argvBuffer ; append path as argument
inc4 r0
mov r1 pathBuf
call strcpy

; exec to cat to display file
mov r0 2
mov r1 argvBuffer
call runpath

; Exec only fails on error
mov r0 execStr
call puts0
mov r0 1
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

label notFound
mov r0 notFoundStr
call puts0
mov r0 1
call exit
