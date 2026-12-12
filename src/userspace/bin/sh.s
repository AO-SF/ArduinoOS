require lib/sys/sys.s

requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fget.s
requireend lib/std/io/fput.s
requireend lib/std/mem/memmove.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/getabspath.s
requireend lib/std/proc/getpwd.s
requireend lib/std/proc/pathnormalise.s
requireend lib/std/proc/openpath.s
requireend lib/std/proc/runpath.s
requireend lib/std/proc/thread.s
requireend lib/std/proc/waitpid.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strchr.s
requireend lib/std/str/strrchr.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strtrimnewline.s

db prompt '$ ', 0
db forkErrorStr 'could not fork\n', 0
db pipeErrorStr 'could not open pipe\n', 0
db execErrorStr 'could not exec: ', 0
db dirNotFoundErrorStr 'no such directory: ', 0
db lineTooLongErrorStr 'line too long\n', 0
db redirectErrorStr 'could not open: ', 0
db cdStr 'cd', 0
db exitStr 'exit', 0
db emptyStr 0
db homeDir '/home', 0

const inputBufLen 128
ab inputBuf inputBufLen
ab absBuf PathMax
ab pwdBuf PathMax
ab argc 1

ab interactiveMode 1
ab inputFd 1
aw readOffset 2 ; 32 bit int

ab runInBackground 1
ab peekByte 1 ; (see shellIsScriptEnd)

aw pipeRight 1 ; pointer to command after '|' in inputBuf (or 0 if no pipe)
ab pipeReadFd 1
ab pipeWriteFd 1
ab pipeLeftPid 1

ab childPid 1

aw redirectInPath 1 ; pointer to file name after '<' in inputBuf (or 0 if none)
aw redirectOutPath 1 ; pointer to file name after '>' or '>>' in inputBuf (or 0 if none)
ab redirectAppend 1 ; 1 if '>>' was used

ab suicideHandlerLock 1
ab interruptHandlerLock 1

; signal handler labels must be within first 256 bytes of executable, so put these 'trampoline' functions first
jmp start
label suicideHandlerTrampoline
jmp suicideHandler
label interruptHandlerTrampoline
jmp interruptHandler
label start

; Setup signal handler locks
mov r1 0
mov r0 suicideHandlerLock
store8 r0 r1
mov r0 interruptHandlerLock
store8 r0 r1

; Clear child PIDs
mov r0 childPid
mov r1 PidMax
store8 r0 r1
mov r0 pipeLeftPid
store8 r0 r1

; Register suicide signal handler
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdSuicide
mov r2 suicideHandlerTrampoline
syscall

; Register interrupt signal handler
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdInterrupt
mov r2 interruptHandlerTrampoline
syscall

; Script given? Run it (with any further arguments available as $1-$9), then exit
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp noScript
mov r1 FdModeRO
call openpath
mov r1 inputFd
store8 r1 r0
mov r0 0
mov r1 interactiveMode
store8 r1 r0
call shellRunFd
mov r0 SyscallIdClose
mov r1 inputFd
load8 r1 r1
syscall
jmp finish
label noScript

; Call shellRunFd on stdin fd
mov r0 FdStdin
mov r1 inputFd
store8 r1 r0

mov r0 1
mov r1 interactiveMode
store8 r1 r0

call shellRunFd

label finish
; Exit (success)
mov r0 0
call exit

; Exit (failure)
label exiterror
mov r0 1
call exit

; r0=shellInputIsPartialLine() - returns 1 if inputBuf was filled by fgets32 without reaching a newline, 0 otherwise
label shellInputIsPartialLine
mov r0 inputBuf
call strlen
mov r1 inputBufLen
dec r1
cmp r1 r0 r1
skipeq r1
jmp shellInputIsPartialLineFalse
mov r1 inputBuf
add r1 r1 r0
dec r1
load8 r1 r1
mov r2 '\n'
cmp r2 r1 r2
skipneq r2
jmp shellInputIsPartialLineFalse
mov r0 1
ret
label shellInputIsPartialLineFalse
mov r0 0
ret

label shellRunFd
mov r0 readOffset
mov r1 0
call int32set16
label shellRunFdInputLoopStart

; Only print prompt in interactive mode
mov r0 interactiveMode
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp shellRunFdInputPromptEnd

; Print pwd (reuse inputBuf to save space)
call getpwd
call puts0

; Print prompt
mov r0 prompt
call puts0
label shellRunFdInputPromptEnd

; Read input
mov r0 inputFd
load8 r0 r0
mov r1 readOffset
mov r2 inputBuf
mov r3 inputBufLen
call fgets32

; Update read offset for next time
push16 r0
mov r1 r0
mov r0 readOffset
call int32add16
pop16 r0

; If empty read then EOF
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdInputNoEof
mov r0 1 ; continue onto next input file
ret
label shellRunFdInputNoEof

; Line too long? (buffer filled without reaching a newline)
call shellInputIsPartialLine
cmp r0 r0 r0
skipneqz r0
jmp shellRunFdInputLenOk

; Discard rest of line (until newline or EOF) and print error
label shellRunFdInputDiscard
mov r0 inputFd
load8 r0 r0
mov r1 readOffset
mov r2 inputBuf
mov r3 inputBufLen
call fgets32
push16 r0
mov r1 r0
mov r0 readOffset
call int32add16
pop16 r0
cmp r1 r0 r0
skipneqz r1
jmp shellRunFdInputTooLong ; EOF
call shellInputIsPartialLine
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdInputDiscard
label shellRunFdInputTooLong
mov r0 lineTooLongErrorStr
call puts0
jmp shellRunFdInputLoopStart
label shellRunFdInputLenOk

; Parse input - clear argc
mov r0 argc
mov r1 1 ; initially set to 1 as we always require a command (so can avoid an increment operation)
store8 r0 r1

; Parse input - trim trailing newline (if any)
mov r0 inputBuf
call strtrimnewline

; Substitute $1-$9 with the script's arguments (empty if not given)
mov r0 inputBuf
label shellSubstLoop
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp shellSubstEnd
inc r0
mov r2 '$'
cmp r2 r1 r2
skipeq r2
jmp shellSubstLoop
load8 r1 r0 ; character after '$'
mov r2 '1'
cmp r2 r1 r2
skipge r2
jmp shellSubstLoop
mov r2 '9'
cmp r2 r1 r2
skiple r2
jmp shellSubstLoop
dec r0 ; back to '$'
push16 r0
dec48 r1 ; argument number (argv[1] is the script itself)
inc r1
mov r0 SyscallIdArgvN
syscall
mov r1 r0
cmp r2 r1 r1
skipneqz r2
mov r1 emptyStr
pop16 r0
call shellSubst
cmp r1 r0 r0
skipeqz r1
jmp shellSubstLoop
mov r0 lineTooLongErrorStr
call puts0
jmp shellRunFdInputLoopStart
label shellSubstEnd

; Trim trailing comment (if any)
mov r0 inputBuf
mov r1 '#'
call strrchr
cmp r1 r0 r0
skipneqz r1
jmp shellRunFdInputCommentRemoved
mov r1 0
store8 r0 r1
label shellRunFdInputCommentRemoved

; Check for an empty line
mov r0 inputBuf
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp shellRunFdInputLoopStart

; Parse input - check for trailing '&' to indicate background
mov r0 runInBackground
mov r1 0
store8 r0 r1

mov r0 inputBuf
call strlen
cmp r1 r0 r0
skipneqz r1
jmp shellRunFdInputBackgroundCheckEnd
mov r1 inputBuf
add r0 r0 r1
dec r0
load8 r3 r0

mov r1 '&'
cmp r2 r3 r1
skipeq r2
jmp shellRunFdInputBackgroundCheckEnd
mov r1 0 ; remove & from inputBuf
store8 r0 r1
mov r0 runInBackground
mov r1 1
store8 r0 r1

label shellRunFdInputBackgroundCheckEnd

; Parse input - check for a pipe ('|'), splitting the line into two commands if found
mov r0 pipeRight
mov r1 0
store16 r0 r1

mov r0 inputBuf
mov r1 '|'
call strchr
cmp r1 r0 r0
skipneqz r1
jmp shellRunFdInputPipeCheckEnd
mov r1 0 ; terminate first command
store8 r0 r1
inc r0
call shellSkipSpaces
mov r1 pipeRight
store16 r1 r0
label shellRunFdInputPipeCheckEnd

; Parse input - check for redirections ('<', '>' and '>>') in each command, removing them from the commands
mov r0 redirectInPath
mov r1 0
store16 r0 r1
mov r0 redirectOutPath
store16 r0 r1
mov r0 inputBuf
call shellParseRedirects
mov r0 pipeRight
load16 r0 r0
cmp r1 r0 r0
skipeqz r1
call shellParseRedirects

; Parse input - remove trailing spaces (e.g. before a removed '&', comment or redirection)
mov r0 inputBuf
call shellTrimSpaces
mov r0 pipeRight
load16 r0 r0
cmp r1 r0 r0
skipeqz r1
call shellTrimSpaces

; Parse input - split into args
mov r0 inputBuf
call shellParseArgs
mov r1 argc
store8 r1 r0

; Exec input (inputBuf contains argv combined string)
label shellRunFdExecInput

; Check for cd builtin
mov r0 inputBuf
mov r1 cdStr
call strcmp
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdBuiltinNoCd
call shellCd
jmp shellRunFdInputLoopStart
label shellRunFdBuiltinNoCd
; Check for exit builtin
mov r0 inputBuf
mov r1 exitStr
call strcmp
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdBuiltinNoExit
mov r0 0 ; exit
ret
label shellRunFdBuiltinNoExit

; Otherwise try to run as program (or pair of programs if piped)
mov r0 pipeRight
load16 r0 r0
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdExecPipe
; The last line of a script (unless in the background) is run in place of the shell, rather than in a child, saving a process (and memory in /tmp) - e.g. for httpd's CGI scripts
call shellIsScriptEnd
cmp r0 r0 r0
skipeqz r0
jmp shellForkExecForkChild
call shellForkExec
jmp shellRunFdInputLoopStart
label shellRunFdExecPipe
call shellRunPipe

; Loop back to read next line
jmp shellRunFdInputLoopStart

; r0=shellIsScriptEnd() - returns 1 if running a script, not in the background, and there is nothing after the current line
label shellIsScriptEnd
mov r0 interactiveMode
load8 r0 r0
cmp r0 r0 r0
skipeqz r0
jmp shellIsScriptEndFalse
mov r0 runInBackground
load8 r0 r0
cmp r0 r0 r0
skipeqz r0
jmp shellIsScriptEndFalse
; Try to read a byte after the current line
mov r0 SyscallIdRead32
mov r1 inputFd
load8 r1 r1
mov r2 readOffset
mov r3 peekByte
mov r4 1
syscall
cmp r0 r0 r0
skipeqz r0
jmp shellIsScriptEndFalse
mov r0 1
ret
label shellIsScriptEndFalse
mov r0 0
ret

label shellForkExec
; Fork
mov r0 SyscallIdFork
syscall
mov r1 childPid
store8 r1 r0

mov r1 PidMax
cmp r1 r0 r1
skipneq r1
jmp shellForkExecError
skipneqz r1
jmp shellForkExecForkChild
jmp shellForkExecForkParent

label shellForkExecForkChild
; Apply any redirections
call shellApplyRedirectIn
call shellApplyRedirectOut

; Call exec
mov r0 argc
load8 r0 r0
mov r1 inputBuf
call runpath

; exec only returns in error
mov r0 execErrorStr
call puts0
mov r0 inputBuf
call puts0
mov r0 '\n'
call putc0
mov r0 SyscallIdExit
mov r1 1
syscall

label shellForkExecForkParent
; Wait for child to terminate (unless background set to true)
mov r1 runInBackground
load8 r1 r1
cmp r1 r1 r1
skipeqz r1
jmp shellRunFdRet

call waitpid ; childs PID in r0

mov r0 PidMax
mov r1 childPid
store8 r1 r0

; release interrupt lock (if set)
mov r0 interruptHandlerLock
call lockpost

label shellRunFdRet
ret

label shellForkExecError
; Print error
mov r0 forkErrorStr
call puts0

ret

; pos=shellSubst(pos=r0, arg=r1) - replaces the 2 characters at pos in inputBuf (e.g. '$1') with the string arg, returning a pointer to just after it (or 0 if the line would be too long)
label shellSubst
push16 r0
push16 r1
mov r0 r1
call strlen
push16 r0 ; arg length
mov r0 r6
dec6 r0
load16 r0 r0 ; pos
inc2 r0
call strlen
inc r0 ; rest of line's length, including terminator
; Check it fits: pos-inputBuf+argLen+restLen<=inputBufLen
pop16 r3 ; argLen
pop16 r1 ; arg
pop16 r4 ; pos
mov r2 inputBuf
sub r2 r4 r2
add r2 r2 r3
add r2 r2 r0
push16 r4
push16 r1
push16 r3
mov r1 inputBufLen
cmp r1 r2 r1
skiple r1
jmp shellSubstTooLong
; Move rest of line, then copy arg into the gap
mov r2 r0
mov r0 r4
add r0 r0 r3
mov r1 r4
inc2 r1
call memmove
pop16 r2 ; argLen
pop16 r1 ; arg
pop16 r0 ; pos
push16 r0
push16 r2
call memmove
pop16 r2
pop16 r0
add r0 r0 r2
ret
label shellSubstTooLong
pop16 r0
pop16 r0
pop16 r0
mov r0 0
ret

; argc=shellParseArgs(str=r0) - splits str in place at spaces (into the combined argv string format), returning number of args
label shellParseArgs
mov r2 1 ; we always have at least a command
label shellParseArgsLoop
push8 r2
mov r1 ' '
call strchr
pop8 r2
cmp r1 r0 r0 ; no more spaces?
skipneqz r1
jmp shellParseArgsEnd
mov r1 0 ; add null terminator (which acts as separator in argv string)
store8 r0 r1
inc r0
inc r2
jmp shellParseArgsLoop
label shellParseArgsEnd
mov r0 r2
ret

; ptr=shellSkipSpaces(str=r0) - returns pointer to first non-space character in str
label shellSkipSpaces
load8 r1 r0
mov r2 ' '
cmp r2 r1 r2
skipeq r2
jmp shellSkipSpacesEnd
inc r0
jmp shellSkipSpaces
label shellSkipSpacesEnd
ret

; shellTrimSpaces(str=r0) - removes any trailing spaces from str
label shellTrimSpaces
push16 r0
call strlen
pop16 r1
label shellTrimSpacesLoop
cmp r2 r0 r0 ; empty?
skipneqz r2
jmp shellTrimSpacesEnd
add r2 r1 r0 ; check last character
dec r2
load8 r3 r2
mov r4 ' '
cmp r4 r3 r4
skipeq r4
jmp shellTrimSpacesEnd
mov r3 0
store8 r2 r3
dec r0
jmp shellTrimSpacesLoop
label shellTrimSpacesEnd
ret

; shellRunPipe - runs the commands in inputBuf (already split into args) and pipeRight, with the first's stdout connected to the second's stdin
label shellRunPipe
; Open pipe
mov r0 SyscallIdPipeOpen
mov r1 pipeReadFd
mov r2 pipeWriteFd
syscall
cmp r0 r0 r0
skipeqz r0
jmp shellRunPipeOpened
mov r0 pipeErrorStr
call puts0
ret
label shellRunPipeOpened

; Grab pipe's path, so that the children can re-open it as their stdin/stdout
mov r0 SyscallIdGetPath
mov r1 pipeWriteFd
load8 r1 r1
mov r2 absBuf
syscall

; Fork for first command (which writes into the pipe)
mov r0 SyscallIdFork
syscall
mov r1 PidMax
cmp r1 r0 r1
skipneq r1
jmp shellRunPipeForkError
skipneqz r1
jmp shellRunPipeLeftChild
mov r1 pipeLeftPid
store8 r1 r0
mov r1 childPid
store8 r1 r0

; Fork for second command (which reads from the pipe)
mov r0 SyscallIdFork
syscall
mov r1 PidMax
cmp r1 r0 r1
skipneq r1
jmp shellRunPipeForkError
skipneqz r1
jmp shellRunPipeRightChild
mov r1 childPid
store8 r1 r0

; Parent - close our copies of the pipe (so the reader sees end of file once the writer is done)
call shellRunPipeCloseFds

; Wait for children to terminate (unless background set to true)
mov r1 runInBackground
load8 r1 r1
cmp r1 r1 r1
skipeqz r1
jmp shellRunPipeRet

mov r0 childPid ; reader first (ctrl+c is sent to childPid)
load8 r0 r0
call waitpid

mov r0 pipeLeftPid ; then writer
load8 r0 r0
mov r1 childPid
store8 r1 r0
call waitpid

mov r0 PidMax
mov r1 childPid
store8 r1 r0
mov r1 pipeLeftPid
store8 r1 r0

; release interrupt lock (if set)
mov r0 interruptHandlerLock
call lockpost

label shellRunPipeRet
ret

label shellRunPipeForkError
mov r0 forkErrorStr
call puts0
; close pipe (any child already started will see end of file/a broken pipe) and wait for writer if started
call shellRunPipeCloseFds
mov r0 childPid
load8 r0 r0
mov r1 PidMax
cmp r1 r0 r1
skipneq r1
jmp shellRunPipeRet
call waitpid
mov r0 PidMax
mov r1 childPid
store8 r1 r0
ret

label shellRunPipeLeftChild
; Replace stdout with the write end of the pipe (open uses the lowest free fd, which is stdout once closed)
mov r0 SyscallIdClose
mov r1 FdStdout
syscall
mov r0 SyscallIdOpen
mov r1 absBuf
mov r2 FdModeWO
syscall
push8 r0
call shellRunPipeCloseFds
pop8 r0
mov r1 FdStdout
cmp r1 r0 r1
skipeq r1
jmp shellRunPipeChildError
; Apply any input redirection (output goes into the pipe)
call shellApplyRedirectIn
; Exec (args already parsed)
mov r0 argc
load8 r0 r0
mov r1 inputBuf
jmp shellRunPipeChildExec

label shellRunPipeRightChild
; Replace stdin with the read end of the pipe
mov r0 SyscallIdClose
mov r1 FdStdin
syscall
mov r0 SyscallIdOpen
mov r1 absBuf
mov r2 FdModeRO
syscall
push8 r0
call shellRunPipeCloseFds
pop8 r0
mov r1 FdStdin
cmp r1 r0 r1
skipeq r1
jmp shellRunPipeChildError
; Apply any output redirection (input comes from the pipe)
call shellApplyRedirectOut
; Parse args then exec
mov r0 pipeRight
load16 r0 r0
push16 r0
call shellParseArgs
pop16 r1

; exec (argc=r0, argv=r1) - only returns on error
label shellRunPipeChildExec
push16 r1
call runpath
mov r0 execErrorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
label shellRunPipeChildError
mov r0 SyscallIdExit
mov r1 1
syscall

label shellRunPipeCloseFds
mov r0 SyscallIdClose
mov r1 pipeReadFd
load8 r1 r1
syscall
mov r0 SyscallIdClose
mov r1 pipeWriteFd
load8 r1 r1
syscall
ret

; shellParseRedirects(str=r0) - finds redirections ('<', '>' or '>>' each followed by a file name) in str, null-terminating the command before the first and each file name, and pointing redirectInPath/redirectOutPath at the file names
label shellParseRedirects
; Look for the next '<' or '>'
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
ret
mov r2 '<'
cmp r2 r1 r2
skipneq r2
jmp shellParseRedirectsFound
mov r2 '>'
cmp r2 r1 r2
skipneq r2
jmp shellParseRedirectsFound
inc r0
jmp shellParseRedirects
label shellParseRedirectsFound
; Terminate whatever came before (the command or a previous file name)
mov r2 0
store8 r0 r2
inc r0
; Decide which file name this is ('<', '>' or '>>')
mov r3 redirectInPath
mov r2 '<'
cmp r2 r1 r2
skipneq r2
jmp shellParseRedirectsName
mov r3 redirectOutPath
mov r2 redirectAppend
mov r4 0
store8 r2 r4
load8 r1 r0
mov r4 '>'
cmp r4 r1 r4
skipeq r4
jmp shellParseRedirectsName
inc r0
mov r4 1
store8 r2 r4
label shellParseRedirectsName
; Store pointer to file name
push16 r3
call shellSkipSpaces
pop16 r3
store16 r3 r0
; Find end of file name (a space, the next redirection or the end of the string)
label shellParseRedirectsNameLoop
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
ret
mov r2 '<'
cmp r2 r1 r2
skipneq r2
jmp shellParseRedirects
mov r2 '>'
cmp r2 r1 r2
skipneq r2
jmp shellParseRedirects
mov r2 ' '
cmp r2 r1 r2
skipeq r2
jmp shellParseRedirectsNameNext
mov r1 0
store8 r0 r1
inc r0
jmp shellParseRedirects
label shellParseRedirectsNameNext
inc r0
jmp shellParseRedirectsNameLoop

; shellApplyRedirectIn - if there was a '<', replaces stdin with the given file (exiting on failure). Only used in children about to exec.
label shellApplyRedirectIn
mov r0 redirectInPath
load16 r0 r0
cmp r1 r0 r0
skipneqz r1
ret
push16 r0
mov r0 SyscallIdClose
mov r1 FdStdin
syscall
mov r0 SyscallIdOpen
pop16 r1
mov r2 FdModeRO
mov r3 FdStdin
jmp shellApplyRedirectOpen

; shellApplyRedirectOut - if there was a '>' or '>>', replaces stdout with the given file, creating it if needed and emptying it first unless appending (exiting on failure). Only used in children about to exec.
label shellApplyRedirectOut
mov r0 redirectOutPath
load16 r0 r0
cmp r1 r0 r0
skipneqz r1
ret
push16 r0
; Create or empty file (unless appending to an existing file). Failure is ignored here as e.g. character devices cannot be resized, but open will still catch any real problem.
mov r1 r0
mov r0 redirectAppend
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp shellApplyRedirectOutResize
mov r0 SyscallIdFileExists
syscall
cmp r0 r0 r0
skipeqz r0
jmp shellApplyRedirectOutOpen
mov r0 r6
dec2 r0
load16 r1 r0
label shellApplyRedirectOutResize
mov r0 SyscallIdResizeFile
mov r2 0
syscall
label shellApplyRedirectOutOpen
mov r0 SyscallIdGetPath ; save stdout's path so we can reopen it to report an error
mov r1 FdStdout
mov r2 absBuf
syscall
mov r0 SyscallIdClose
mov r1 FdStdout
syscall
mov r0 SyscallIdOpen
pop16 r1
mov r2 FdModeWO
mov r3 FdModeAppend
or r2 r2 r3
mov r3 FdStdout

; open path (r1) with mode r2, checking it became the fd in r3 (open uses the lowest free fd, which is the one just closed)
label shellApplyRedirectOpen
push16 r1
push8 r3
syscall
pop8 r3
pop16 r1
cmp r4 r0 r3
skipneq r4
ret
; Failed - if stdout was closed, reopen it (path saved in absBuf) to report the error
push16 r1
mov r4 FdStdout
cmp r4 r3 r4
skipeq r4
jmp shellApplyRedirectError
mov r0 SyscallIdOpen
mov r1 absBuf
mov r2 FdModeWO
syscall
label shellApplyRedirectError
mov r0 redirectErrorStr
call puts0
pop16 r0
call puts0
mov r0 '\n'
call putc0
mov r0 SyscallIdExit
mov r1 1
syscall

label shellCd
; If path is missing or empty, use '/home'
mov r0 argc ; check if we have more than 0 args
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp shellCdHome

mov r0 inputBuf ; grab path
inc3 r0 ; skip 'cd '
call strlen
cmp r0 r0 r0
skipneqz r0
jmp shellCdHome

; Otherwise use given argument
jmp shellCdMakeAbs

label shellCdHome
mov r0 absBuf
mov r1 homeDir
call strcpy
jmp shellCdIsDir

; Make sure path is absolute
label shellCdMakeAbs
mov r0 absBuf
mov r1 inputBuf
inc3 r1
call getabspath

mov r0 absBuf
call pathnormalise

; Ensure path is a directory
label shellCdIsDir
mov r0 SyscallIdIsDir
mov r1 absBuf
syscall

cmp r0 r0 r0
skipeqz r0
jmp shellCdUpdateEnvVars

mov r0 dirNotFoundErrorStr
call puts0
mov r0 absBuf
call puts0
mov r0 '\n'
call putc0
ret

; Update environment variables
label shellCdUpdateEnvVars
mov r0 pwdBuf
mov r1 absBuf
call strcpy

mov r0 SyscallIdEnvSetPwd
mov r1 pwdBuf
syscall

ret

label suicideHandler
; TODO: Fix hack - we assume lock functions only modify r0 and r1 (and call modifies r5)
push16 r0
push16 r1
push16 r5
; already doing this? Note: we never release this lock as we exit during anyways
mov r0 suicideHandlerLock
call lockwaittry
cmp r0 r0 r0
skipneqz r0
jmp suicideHandlerRet
; Simulate an interrupt to kill child (if any)
call interruptHandler
; Jump to finish label which calls exit, so we do not need to return from this handler
jmp finish
label suicideHandlerRet
pop16 r5
pop16 r1
pop16 r0
ret

label interruptHandler
; TODO: Fix hack - we assume lock functions only modify r0 and r1 (and call modifies r2, r5)
push16 r0
push16 r1
push16 r2
push16 r5
; are we already doing this?
mov r0 interruptHandlerLock
call lockwaittry
cmp r0 r0 r0
skipneqz r0
jmp interruptHandlerRet
; if running a pipe, first stop the writer (the other child is in childPid)
mov r1 pipeLeftPid
load8 r1 r1
mov r0 childPid
load8 r0 r0
cmp r0 r0 r1 ; skip if writer is already the main child (i.e. the reader has finished)
skipneq r0
jmp interruptHandlerPipeEnd
call interruptHandlerStopChild
label interruptHandlerPipeEnd
mov r1 childPid
load8 r1 r1
; do we not even have a child?
mov r0 PidMax
cmp r0 r1 r0
skipneq r0
jmp interruptHandlerReleaseLock
call interruptHandlerStopChild
; note: in this case lock is released when we return from waitpid
jmp interruptHandlerRet
; release lock
label interruptHandlerReleaseLock
mov r0 interruptHandlerLock
call lockpost
; done
label interruptHandlerRet
pop16 r5
pop16 r2
pop16 r1
pop16 r0
ret

; interruptHandlerStopChild(pid=r1) - sends suicide signal to the given child, killing it if it has not exited after 5s (does nothing if pid is PidMax)
label interruptHandlerStopChild
mov r0 PidMax
cmp r0 r1 r0
skipneq r0
jmp interruptHandlerStopChildRet
; send child suicide signal
mov r0 SyscallIdSignal
mov r2 SignalIdSuicide
syscall
; call waitpid with a 5s timeout
label interruptHandlerWaitPidLoopStart
mov r0 SyscallIdWaitPid
mov r2 5
syscall
; interrupted by another signal? if so, try again
mov r2 SyscallWaitpidStatusInterrupted
cmp r2 r0 r2
skipneq r2
jmp interruptHandlerWaitPidLoopStart
; if not timed out, no need to kill
mov r2 SyscallWaitpidStatusTimeout
cmp r2 r0 r2
skipeq r2
jmp interruptHandlerStopChildRet
; kill child
mov r0 SyscallIdKill
syscall
label interruptHandlerStopChildRet
ret
