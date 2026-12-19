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
requireend lib/std/int32/int32get.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/inttostr.s
requireend lib/std/str/strtoint.s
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
db rootStr '/', 0
db whileErrorStr 'while can only be used in scripts\n', 0
db shellKeywords 'if', 0, 'else', 0, 'fi', 0, 'while', 0, 'done', 0, 0 ; (see shellKeyword)
const KeywordIf 1
const KeywordElse 2
const KeywordFi 3
const KeywordWhile 4
const KeywordDone 5
const WhileDepthMax 3
db shellQuoteSpecials ' ;|<>&#$*', 0 ; characters given special codes 1-9 while quoted (see shellQuote)
db spaceStr 32, 0
db shellQuoteBoundaries ' ;|<>&', 0 ; characters which end a word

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

aw cmdStart 1 ; start of the current command in inputBuf (a line can hold several, separated by ';', '&', '&&' or '||')
aw segEnd 1 ; end of the current command (its null terminator)
aw segNext 1 ; start of the next command on the line (or 0 if none)
ab segOp 1 ; how the current command was joined to the previous one: 0 for ';' or '&' (always run), 1 for '&&' (run if it succeeded), 2 for '||' (run if it failed)
ab nextOp 1 ; as segOp, for the next command
aw lastStatus 1 ; exit status of the last command run, for $? (and the shell's own exit status)
aw tempWord 1 ; used by shellQuote (where the current quote was opened), shellReplace (removeLen) and shellGlobMatch (where in the pattern the last '*' was)
aw globWord 1 ; the word being expanded (see shellGlob)
ab globLen 1
ab globNameOff 1 ; offset of the part of the word after its last '/' (0 if none)
ab globFd 1
ab globN 1
ab globCount 1
aw globStarN 1

ab skipDepth 1 ; if non-zero, lines are being skipped (an 'if' or 'while' condition failed), until the matching 'fi'/'done' takes this back to 0
ab skipElse 1 ; 1 if an 'else' at skipDepth 1 should stop the skipping (the 'if' condition failed)
ab condType 1 ; KeywordIf or KeywordWhile if the line being run is a condition (0 otherwise)
aw lineStart 1 ; offset of the line being run (while loops only work in a script's first 64 KB)
ab whileDepth 1
aw whileStack WhileDepthMax ; offsets of the 'while' lines of the loops being run

aw redirectInPath 1 ; pointer to file name after '<' in inputBuf (or 0 if none)
aw redirectOutPath 1 ; pointer to file name after '>' or '>>' in inputBuf (or 0 if none)
ab redirectAppend 1 ; 1 if '>>' was used

ab suicideHandlerLock 1
ab interruptHandlerLock 1
ab interruptFlag 1 ; set by interruptHandler, so a read it interrupted (ctrl+c at the prompt) is not taken as end of input

; signal handler labels must be within first 256 bytes of executable, so put these 'trampoline' functions first
jmp start
label suicideHandlerTrampoline
jmp suicideHandler
label interruptHandlerTrampoline
jmp interruptHandler
label start

; Setup signal handler locks
mov r1 0
store8 suicideHandlerLock r1
store8 interruptHandlerLock r1

mov r1 0
store16 lastStatus r1
store8 skipDepth r1
store8 condType r1
store8 whileDepth r1

; Clear child PIDs
mov r1 PidMax
store8 childPid r1
store8 pipeLeftPid r1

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

skipneq r0 0
jmp noScript
mov r1 FdModeRO
call openpath
store8 inputFd r0
mov r0 0
store8 interactiveMode r0
call shellRunFd
mov r0 SyscallIdClose
load8 r1 inputFd
syscall
jmp finish
label noScript

; Call shellRunFd on stdin fd
mov r0 FdStdin
store8 inputFd r0

mov r0 1
store8 interactiveMode r0

call shellRunFd

label finish
; Exit with the last command's status
load16 r0 lastStatus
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
cmp r2 r1 '\n'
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
call shellFlowEndOfLine

; Only print prompt in interactive mode
load8 r0 interactiveMode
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

; Read input (remembering where the line starts, for while loops)
mov r0 0
store8 interruptFlag r0
mov r0 readOffset
call int32getLower16
store16 lineStart r0
load8 r0 inputFd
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

; Interrupted (ctrl+c at the prompt)? Then forget the input and start a new line rather than taking an empty read as end of input
load8 r1 interruptFlag

skipneq r1 1
jmp shellRunFdInputInterrupted

; If empty read then EOF
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdInputNoEof
mov r0 1 ; continue onto next input file
ret
label shellRunFdInputNoEof

; Line too long? (buffer filled without reaching a newline)
call shellInputIsPartialLine

skipneq r0 0
jmp shellRunFdInputLenOk

; Discard rest of line (until newline or EOF) and print error
label shellRunFdInputDiscard
load8 r0 inputFd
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

skipeq r0 0
jmp shellRunFdInputDiscard
label shellRunFdInputTooLong
mov r0 lineTooLongErrorStr
call puts0
jmp shellRunFdInputLoopStart
label shellRunFdInputInterrupted
mov r0 '\n'
call putc0
jmp shellRunFdInputLoopStart
label shellRunFdInputLenOk

; Parse input - clear argc
mov r1 1 ; initially set to 1 as we always require a command (so can avoid an increment operation)
store8 argc r1

; Parse input - trim trailing newline (if any)
mov r0 inputBuf
call strtrimnewline

; Flow control (if/else/fi and while/done)
call shellFlowControl
skipeq r0 0
jmp shellRunFdInputLoopStart

; Substitute $1-$9 with the script's arguments (empty if not given)
mov r0 inputBuf
label shellSubstLoop
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp shellSubstEnd
inc r0

skipeq r1 '$'
jmp shellSubstLoop
load8 r1 r0 ; character after '$'

skipge r1 '1'
jmp shellSubstLoop
cmp r2 r1 '9'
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

; Handle quotes (so that the special characters within them become plain text) and remove any comment
mov r0 inputBuf
call shellQuote
mov r0 inputBuf
call shellStripComment

; Check for an empty line
load8 r0 inputBuf

skipneq r0 0
jmp shellRunFdInputLoopStart

; Run each command on the line in turn
mov r0 inputBuf
store16 segNext r0
mov r0 0
store8 segOp r0
label shellSegLoop
load16 r0 segNext
skipneq r0 0
jmp shellRunFdInputLoopStart
call shellSkipSpaces
store16 cmdStart r0

; Substitute $? with the last command's exit status, and expand words containing '*'
call shellSubstStatus
skipneq r0 0
jmp shellSegTooLong
load16 r0 cmdStart
call shellGlob
skipeq r0 0
jmp shellSegSubstOk
label shellSegTooLong
mov r0 lineTooLongErrorStr
call puts0
jmp shellRunFdInputLoopStart
label shellSegSubstOk

; Find the end of this command (also deciding whether it is to run in the background)
load16 r0 cmdStart
call shellSplit

; Skip it if joined by '&&' and the previous command failed, or by '||' and it succeeded
load8 r0 segOp
load8 r1 nextOp
store8 segOp r1
skipneq r0 0
jmp shellSegRun
load16 r1 lastStatus
skipneq r0 1
jmp shellSegAnd
skipneq r1 0
jmp shellSegLoop
jmp shellSegRun
label shellSegAnd
skipeq r1 0
jmp shellSegLoop
label shellSegRun

; Ignore empty commands (e.g. after a trailing ';')
load16 r0 cmdStart
load8 r0 r0
skipneq r0 0
jmp shellSegLoop

; Parse input - check for a pipe ('|'), splitting the line into two commands if found
mov r1 0
store16 pipeRight r1

load16 r0 cmdStart
mov r1 '|'
call strchr

skipneq r0 0
jmp shellRunFdInputPipeCheckEnd
mov r1 0 ; terminate first command
store8 r0 r1
inc r0
call shellSkipSpaces
store16 pipeRight r0
label shellRunFdInputPipeCheckEnd

; Parse input - check for redirections ('<', '>' and '>>') in each command, removing them from the commands
mov r1 0
store16 redirectInPath r1
store16 redirectOutPath r1
load16 r0 cmdStart
call shellParseRedirects
load16 r0 pipeRight

skipeq r0 0
call shellParseRedirects

; Parse input - remove trailing spaces (e.g. before a removed '&', comment or redirection)
load16 r0 cmdStart
call shellTrimSpaces
load16 r0 pipeRight
cmp r1 r0 r0
skipeqz r1
call shellTrimSpaces

; Parse input - split into args, then restore any quoted special characters (those in the second command of a pipe are restored by its child, after splitting)
load16 r0 cmdStart
call shellParseArgs
store8 argc r0
load16 r0 cmdStart
load16 r1 pipeRight
skipneq r1 0
load16 r1 segEnd
call shellUnquote

; Exec input (inputBuf contains argv combined string)
label shellRunFdExecInput

; Check for cd builtin
load16 r0 cmdStart
mov r1 cdStr
call strcmp

skipeq r0 0
jmp shellRunFdBuiltinNoCd
call shellCd
store16 lastStatus r0
jmp shellSegLoop
label shellRunFdBuiltinNoCd
; Check for exit builtin (with an optional exit status, otherwise the last command's)
load16 r0 cmdStart
mov r1 exitStr
call strcmp

skipeq r0 0
jmp shellRunFdBuiltinNoExit
load8 r1 argc
skipge r1 2
ret ; (r0 is 0: exit)
load16 r0 cmdStart
inc5 r0 ; skip 'exit' and its terminator
call strtoint
store16 lastStatus r0
mov r0 0 ; exit
ret
label shellRunFdBuiltinNoExit

; Otherwise try to run as program (or pair of programs if piped)
load16 r0 pipeRight
cmp r0 r0 r0
skipeqz r0
jmp shellRunFdExecPipe
; The last line of a script (unless in the background) is run in place of the shell, rather than in a child, saving a process (and memory in /tmp) - e.g. for httpd's CGI scripts
call shellIsScriptEnd

skipeq r0 0
jmp shellForkExecForkChild
call shellForkExec
jmp shellSegLoop
label shellRunFdExecPipe
call shellRunPipe

; Loop back for the next command on the line (then the next line)
jmp shellSegLoop

; r0=shellIsScriptEnd() - returns 1 if running a script, not in the background, and there is nothing after the current command
label shellIsScriptEnd
load16 r0 segNext
skipeq r0 0
jmp shellIsScriptEndFalse
load8 r0 condType
skipeq r0 0
jmp shellIsScriptEndFalse
load8 r0 interactiveMode

skipeq r0 0
jmp shellIsScriptEndFalse
load8 r0 runInBackground

skipeq r0 0
jmp shellIsScriptEndFalse
; Try to read a byte after the current line
mov r0 SyscallIdRead32
load8 r1 inputFd
mov r2 readOffset
mov r3 peekByte
mov r4 1
syscall

skipeq r0 0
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
store8 childPid r0

cmp r1 r0 PidMax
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
load8 r0 argc
load16 r1 cmdStart
call runpath

; exec only returns in error
mov r0 execErrorStr
call puts0
load16 r0 cmdStart
call puts0
mov r0 '\n'
call putc0
mov r0 SyscallIdExit
mov r1 1
syscall

label shellForkExecForkParent
; Wait for child to terminate (unless background set to true)
mov r1 0
store16 lastStatus r1
load8 r1 runInBackground
cmp r1 r1 r1
skipeqz r1
jmp shellRunFdRet

call waitpid ; childs PID in r0
store16 lastStatus r0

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
mov r0 1
store16 lastStatus r0
mov r0 forkErrorStr
call puts0

ret

; pos=shellSubst(pos=r0, arg=r1) - replaces the 2 characters at pos in inputBuf (e.g. '$1') with the string arg, returning a pointer to just after it (or 0 if the line would be too long)
label shellSubst
mov r2 2

; pos=shellReplace(pos=r0, str=r1, removeLen=r2) - replaces removeLen characters at pos in inputBuf with str, returning a pointer to just after it (or 0 if the line would be too long)
label shellReplace
store16 tempWord r2
push16 r0
push16 r1
mov r0 r1
call strlen
push16 r0 ; str length
mov r0 r6
dec6 r0
load16 r0 r0 ; pos
load16 r1 tempWord
add r0 r0 r1
call strlen
inc r0 ; rest of line's length (after the characters removed), including terminator
; Check it fits: pos-inputBuf+strLen+restLen<=inputBufLen
pop16 r3 ; strLen
pop16 r1 ; str
pop16 r4 ; pos
mov r2 inputBuf
sub r2 r4 r2
add r2 r2 r3
add r2 r2 r0
push16 r4
push16 r1
push16 r3
cmp r1 r2 inputBufLen
skiple r1
jmp shellReplaceTooLong
; Move rest of line, then copy str into the gap
mov r2 r0
mov r0 r4
add r0 r0 r3
mov r1 r4
load16 r3 tempWord
add r1 r1 r3
call memmove
pop16 r2 ; strLen
pop16 r1 ; str
pop16 r0 ; pos
push16 r0
push16 r2
call memmove
pop16 r2
pop16 r0
add r0 r0 r2
ret
label shellReplaceTooLong
pop16 r0
pop16 r0
pop16 r0
mov r0 0
ret

; shellQuote(str=r0) - removes quotes (single or double) from str, replacing the special characters within them (see shellQuoteSpecials) by codes 1-9, so that they are not treated as special. shellUnquote restores them once a command has been split into arguments.
label shellQuote
mov r2 0 ; quote character we are within (0 if none)
label shellQuoteLoop
load8 r1 r0
skipneq r1 0
ret
skipneq r1 '"'
jmp shellQuoteChar
skipneq r1 39 ; single quote
jmp shellQuoteChar
skipneq r2 0
jmp shellQuoteNext
; Within quotes - replace special characters by their codes
mov r3 shellQuoteSpecials
label shellQuoteMapLoop
load8 r4 r3
skipneq r4 0
jmp shellQuoteNext
inc r3
skipeq r4 r1
jmp shellQuoteMapLoop
mov r4 shellQuoteSpecials
sub r4 r3 r4
store8 r0 r4
label shellQuoteNext
inc r0
jmp shellQuoteLoop
label shellQuoteChar
; A quote character opens a quote, closes the current one, or is plain text within the other kind
skipeq r2 0
jmp shellQuoteInside
mov r2 r1
store16 tempWord r0
jmp shellQuoteRemove
label shellQuoteInside
skipeq r2 r1
jmp shellQuoteNext
mov r2 0
; Empty quotes forming a whole word (e.g. '""' or "$1" with no argument given) become code 11, which shellParseArgs turns into an empty argument
load16 r3 tempWord
skipeq r3 r0
jmp shellQuoteRemove
mov r3 r0
inc r3
load8 r3 r3
skipneq r3 0
jmp shellQuoteEmptyNextOk
mov r4 shellQuoteBoundaries
label shellQuoteBoundaryLoop
load8 r1 r4
skipneq r1 0
jmp shellQuoteRemove ; followed by part of the same word
inc r4
skipeq r1 r3
jmp shellQuoteBoundaryLoop
label shellQuoteEmptyNextOk
mov r3 inputBuf
skipneq r0 r3
jmp shellQuoteEmpty
mov r3 r0
dec r3
load8 r3 r3
skipeq r3 32 ; (space)
jmp shellQuoteRemove
label shellQuoteEmpty
mov r3 11
store8 r0 r3
jmp shellQuoteNext
label shellQuoteRemove
push8 r2
push16 r0
inc r0
call strlen
inc r0 ; (including terminator)
mov r2 r0
pop16 r0
push16 r0
mov r1 r0
inc r1
call memmove
pop16 r0
pop8 r2
jmp shellQuoteLoop

; shellUnquote(start=r0, end=r1) - restores the special characters replaced by shellQuote between start and end
label shellUnquote
skiplt r0 r1
ret
load8 r2 r0
skipge r2 1
jmp shellUnquoteNext
skiple r2 9
jmp shellUnquoteNext
mov r3 shellQuoteSpecials
add r3 r3 r2
dec r3
load8 r2 r3
store8 r0 r2
label shellUnquoteNext
inc r0
jmp shellUnquote

; shellStripComment(str=r0) - removes a comment from str: from a '#' at the start of a word to the end
label shellStripComment
mov r2 ' ' ; previous character (the start of the line counts as a space)
label shellStripCommentLoop
load8 r1 r0
skipneq r1 0
ret
skipeq r1 '#'
jmp shellStripCommentNext
skipeq r2 32 ; (space)
jmp shellStripCommentNext
mov r1 0
store8 r0 r1
ret
label shellStripCommentNext
mov r2 r1
inc r0
jmp shellStripCommentLoop

; r0=shellSubstStatus(str=r0) - replaces each '$?' in the command starting at str (up to a ';', '&' or '||') by lastStatus, returning 0 if the line would be too long (non-zero otherwise)
label shellSubstStatus
load8 r1 r0
skipneq r1 0
jmp shellSubstStatusDone
skipneq r1 ';'
jmp shellSubstStatusDone
skipneq r1 '&'
jmp shellSubstStatusDone
mov r2 r0
inc r2
load8 r2 r2 ; next character
skipeq r1 '|'
jmp shellSubstStatusNotBar
skipneq r2 '|'
jmp shellSubstStatusDone
label shellSubstStatusNotBar
skipeq r1 '$'
jmp shellSubstStatusNext
skipeq r2 '?'
jmp shellSubstStatusNext
push16 r0
mov r0 absBuf
load16 r1 lastStatus
mov r2 0
call inttostr
pop16 r0
mov r1 absBuf
call shellSubst
skipneq r0 0
ret
jmp shellSubstStatus
label shellSubstStatusNext
inc r0
jmp shellSubstStatus
label shellSubstStatusDone
mov r0 1
ret

; r0=shellFlowControl() - handles if/else/fi and while/done at the start of the line in inputBuf, returning 1 if the line is not to be run (as it is being skipped, or was a keyword which has been dealt with), 0 otherwise - with any 'if' or 'while' removed from the start of the line, its condition being checked once the line has run (see shellFlowEndOfLine)
label shellFlowControl
mov r0 inputBuf
call shellSkipSpaces
call shellKeyword
load8 r2 skipDepth
skipeq r2 0
jmp shellFlowSkipping
skipneq r1 0
jmp shellFlowRun
skipneq r1 KeywordIf
jmp shellFlowCondition
skipneq r1 KeywordWhile
jmp shellFlowWhile
skipneq r1 KeywordElse
jmp shellFlowElse
skipneq r1 KeywordDone
jmp shellFlowDone
jmp shellFlowSkipLine ; fi - nothing to do
label shellFlowRun
mov r0 0
ret

; 'else' reached while running an 'if' branch - skip to the matching 'fi'
label shellFlowElse
mov r0 1
store8 skipDepth r0
mov r0 0
store8 skipElse r0
jmp shellFlowSkipLine

; 'while' - only in scripts (as the loop is repeated by reading the script again from the 'while' line)
label shellFlowWhile
load8 r2 interactiveMode
skipneq r2 0
jmp shellFlowCondition
mov r0 whileErrorStr
call puts0
jmp shellFlowSkipLine

; 'if' or 'while' - remove it from the line, noting that the condition is to be checked once the line has run
label shellFlowCondition
store8 condType r1
push16 r0
call strlen
inc r0
mov r2 r0
pop16 r1
mov r0 inputBuf
call memmove
mov r0 0
ret

; 'done' - go back to the start of the loop, to check its condition again
label shellFlowDone
load8 r0 whileDepth
skipneq r0 0
jmp shellFlowSkipLine
dec r0
store8 whileDepth r0
add r0 r0 r0
mov r1 whileStack
add r1 r1 r0
load16 r1 r1
mov r0 readOffset
call int32set16
jmp shellFlowSkipLine

; Skipping lines - follow any nested blocks, stopping at the matching 'fi'/'done' (or 'else' after an 'if' whose condition failed)
label shellFlowSkipping
skipeq r1 KeywordIf
skipneq r1 KeywordWhile
jmp shellFlowSkipNest
skipeq r1 KeywordFi
skipneq r1 KeywordDone
jmp shellFlowSkipUnnest
skipeq r1 KeywordElse
jmp shellFlowSkipLine
skipeq r2 1
jmp shellFlowSkipLine
load8 r3 skipElse
skipneq r3 0
jmp shellFlowSkipLine
mov r2 0
store8 skipDepth r2
jmp shellFlowSkipLine
label shellFlowSkipNest
inc r2
store8 skipDepth r2
jmp shellFlowSkipLine
label shellFlowSkipUnnest
dec r2
store8 skipDepth r2
label shellFlowSkipLine
mov r0 1
ret

; shellFlowEndOfLine - once a line starting with 'if' or 'while' has run, either skips the block (if it failed) or, for a 'while', remembers where the loop starts
label shellFlowEndOfLine
load8 r1 condType
skipneq r1 0
ret
mov r0 0
store8 condType r0
load16 r0 lastStatus
skipeq r0 0
jmp shellFlowEndOfLineFalse
skipeq r1 KeywordWhile
ret
load8 r0 whileDepth
skiplt r0 WhileDepthMax
ret ; (too deeply nested - the loop runs once)
inc r0
store8 whileDepth r0
dec r0
add r0 r0 r0
mov r1 whileStack
add r0 r1 r0
load16 r1 lineStart
store16 r0 r1
ret
label shellFlowEndOfLineFalse
mov r0 1
store8 skipDepth r0
mov r0 0
skipneq r1 KeywordIf
mov r0 1
store8 skipElse r0
ret

; r1=shellKeyword(str=r0) - if str starts with one of shellKeywords as a whole word, returns its number (1 for the first) in r1 and a pointer to what follows it (after any spaces) in r0, otherwise returns 0 in r1
label shellKeyword
mov r2 shellKeywords
mov r1 1
label shellKeywordLoop
load8 r3 r2
skipneq r3 0
jmp shellKeywordNone
mov r3 r0
label shellKeywordCmp
load8 r4 r2
inc r2
skipneq r4 0
jmp shellKeywordEndOfKeyword
push8 r1
load8 r1 r3
inc r3
skipeq r1 r4
jmp shellKeywordMismatch
pop8 r1
jmp shellKeywordCmp
label shellKeywordMismatch
pop8 r1
label shellKeywordSkipRest
load8 r4 r2
inc r2
skipeq r4 0
jmp shellKeywordSkipRest
inc r1
jmp shellKeywordLoop
label shellKeywordEndOfKeyword
load8 r4 r3
skipeq r4 0
skipneq r4 32 ; (space)
jmp shellKeywordFound
inc r1
jmp shellKeywordLoop
label shellKeywordFound
push8 r1
mov r0 r3
call shellSkipSpaces
pop8 r1
ret
label shellKeywordNone
mov r1 0
ret

; r0=shellGlob(str=r0) - replaces each word containing '*' in the command starting at str (up to a ';', '&' or '||') by the paths which match it - names in the current directory, or full paths if the word has a directory part (e.g. /tmp/*.txt). A '*' matches any characters, and only the part after the last '/' can have one. Words with no matches are left as they are. Returns 0 if the line would be too long (non-zero otherwise).
label shellGlob
call shellSkipSpaces
load8 r1 r0
skipneq r1 0
jmp shellGlobDone
skipneq r1 ';'
jmp shellGlobDone
skipneq r1 '&'
jmp shellGlobDone
skipeq r1 '|'
jmp shellGlobNotOr
mov r2 r0
inc r2
load8 r2 r2
skipneq r2 '|'
jmp shellGlobDone
label shellGlobNotOr
; Find end of word (into r4), noting whether it has a '*' (r2) and the address after its last '/' (r3, 0 if none)
store16 globWord r0
mov r2 0
mov r3 0
mov r4 r0
label shellGlobScan
load8 r1 r4
push8 r1
call shellIsWordEnd
skipeq r1 0
jmp shellGlobScanEnd
pop8 r1
skipneq r1 '*'
mov r2 1
skipeq r1 '/'
jmp shellGlobScanNext
mov r3 r4
inc r3
label shellGlobScanNext
inc r4
jmp shellGlobScan
label shellGlobScanEnd
pop8 r1
load16 r0 globWord
sub r1 r4 r0
skipeq r1 0
jmp shellGlobWordNotEmpty
inc r4 ; (an operator such as a single '|' or '<' - step over it)
label shellGlobWordNotEmpty
store8 globLen r1
mov r0 r4
skipneq r2 0
jmp shellGlob ; no '*' - on to the next word
load16 r0 globWord
mov r1 0
skipeq r3 0
sub r1 r3 r0
store8 globNameOff r1
; Open the directory: the word up to its last '/' ('/' itself if that is the word's first character), or the current directory
skipneq r1 0
jmp shellGlobOpenPwd
skipneq r1 1
jmp shellGlobOpenRoot
add r1 r0 r1
dec r1 ; the last '/', temporarily replaced by a terminator
push16 r1
mov r2 0
store8 r1 r2
mov r1 r0
mov r0 SyscallIdOpen
mov r2 FdModeRO
syscall
pop16 r1
mov r2 '/'
store8 r1 r2
jmp shellGlobOpened
label shellGlobOpenRoot
mov r1 rootStr
jmp shellGlobOpenPath
label shellGlobOpenPwd
call getpwd
mov r1 r0
label shellGlobOpenPath
mov r0 SyscallIdOpen
mov r2 FdModeRO
syscall
label shellGlobOpened
store8 globFd r0
skipneq r0 0
jmp shellGlobNoMatches
mov r0 0
store8 globN r0
store8 globCount r0
; Check each entry in the directory in turn
label shellGlobChildLoop
mov r0 SyscallIdDirGetChildN
load8 r1 globFd
load8 r2 globN
mov r3 absBuf
syscall
skipneq r0 0
jmp shellGlobChildrenDone
load8 r2 globN
inc r2
store8 globN r2
mov r0 absBuf
mov r1 '/'
call strrchr
inc r0 ; name
push16 r0
load16 r1 globWord
load8 r2 globNameOff
add r1 r1 r2
load16 r2 globWord
load8 r3 globLen
add r2 r2 r3
call shellGlobMatch
pop16 r1
skipneq r0 0
jmp shellGlobChildLoop
; Matched - insert the name (or the full path, if the word has a directory part) and a space before the word
load8 r0 globNameOff
skipeq r0 0
mov r1 absBuf
load16 r0 globWord
mov r2 0
call shellReplace
skipneq r0 0
jmp shellGlobTooLong
mov r1 spaceStr
mov r2 0
call shellReplace
skipneq r0 0
jmp shellGlobTooLong
store16 globWord r0
load8 r0 globCount
inc r0
store8 globCount r0
jmp shellGlobChildLoop
label shellGlobChildrenDone
mov r0 SyscallIdClose
load8 r1 globFd
syscall
load8 r0 globCount
skipneq r0 0
jmp shellGlobNoMatches
; Remove the word itself
load16 r0 globWord
mov r1 emptyStr
load8 r2 globLen
call shellReplace
jmp shellGlob
label shellGlobNoMatches
load16 r0 globWord
load8 r1 globLen
add r0 r0 r1
jmp shellGlob
label shellGlobTooLong
mov r0 SyscallIdClose
load8 r1 globFd
syscall
mov r0 0
ret
label shellGlobDone
mov r0 1
ret

; r0=shellGlobMatch(name=r0, pattern=r1, patternEnd=r2) - returns 1 if name matches the pattern (in which '*' matches any characters), 0 otherwise
label shellGlobMatch
mov r3 0
store16 tempWord r3
label shellGlobMatchLoop
skiplt r1 r2
jmp shellGlobMatchPatternEnd
load8 r3 r1
skipeq r3 '*'
jmp shellGlobMatchChar
inc r1
store16 tempWord r1
store16 globStarN r0
jmp shellGlobMatchLoop
label shellGlobMatchChar
load8 r4 r0
skipeq r4 r3
jmp shellGlobMatchMismatch
inc r0
inc r1
jmp shellGlobMatchLoop
label shellGlobMatchPatternEnd
load8 r4 r0
skipneq r4 0
jmp shellGlobMatchYes
label shellGlobMatchMismatch
; Let the last '*' match one more character, if there is one
load16 r3 tempWord
skipneq r3 0
jmp shellGlobMatchNo
load16 r0 globStarN
load8 r4 r0
skipneq r4 0
jmp shellGlobMatchNo
inc r0
store16 globStarN r0
mov r1 r3
jmp shellGlobMatchLoop
label shellGlobMatchYes
mov r0 1
ret
label shellGlobMatchNo
mov r0 0
ret

; r1=shellIsWordEnd(c=r1) - returns 1 if c ends a word (the end of the string, a space or an operator), 0 otherwise. Preserves other registers.
label shellIsWordEnd
skipneq r1 0
jmp shellIsWordEndYes
push16 r2
push16 r3
mov r2 shellQuoteBoundaries
label shellIsWordEndLoop
load8 r3 r2
skipneq r3 0
jmp shellIsWordEndNo
inc r2
skipeq r3 r1
jmp shellIsWordEndLoop
pop16 r3
pop16 r2
label shellIsWordEndYes
mov r1 1
ret
label shellIsWordEndNo
pop16 r3
pop16 r2
mov r1 0
ret

; shellSplit(str=r0) - finds the end of the command starting at str (a ';', '&', '&&' or '||', or the end of the line) and null-terminates it, setting segEnd, segNext (0 if no more commands), nextOp and runInBackground
label shellSplit
mov r1 0
store8 runInBackground r1
store8 nextOp r1
label shellSplitLoop
load8 r1 r0
skipneq r1 0
jmp shellSplitEndOfLine
skipneq r1 ';'
jmp shellSplitOne
skipneq r1 '&'
jmp shellSplitAmp
skipneq r1 '|'
jmp shellSplitBar
label shellSplitNext
inc r0
jmp shellSplitLoop
label shellSplitBar
; '||' (a single '|' is a pipe, handled later)
mov r2 r0
inc r2
load8 r1 r2
skipeq r1 '|'
jmp shellSplitNext
mov r1 2
store8 nextOp r1
jmp shellSplitTwo
label shellSplitAmp
mov r2 r0
inc r2
load8 r1 r2
skipeq r1 '&'
jmp shellSplitBackground
mov r1 1
store8 nextOp r1
label shellSplitTwo
mov r1 0
store8 r0 r1
store16 segEnd r0
inc2 r0
store16 segNext r0
ret
label shellSplitBackground
mov r1 1
store8 runInBackground r1
label shellSplitOne
mov r1 0
store8 r0 r1
store16 segEnd r0
inc r0
store16 segNext r0
ret
label shellSplitEndOfLine
store16 segEnd r0
mov r1 0
store16 segNext r1
ret

; argc=shellParseArgs(str=r0) - splits str in place into the combined argv string format (arguments separated by null terminators), returning the number of args. A run of spaces separates two arguments, and code 11 (from empty quotes - see shellQuote) is dropped, leaving its argument empty. str must not start or end with a space.
label shellParseArgs
mov r1 r0 ; write pointer (r0 reads)
mov r2 1 ; we always have at least a command
label shellParseArgsLoop
load8 r3 r0
inc r0
skipneq r3 11 ; empty quotes - nothing to write
jmp shellParseArgsLoop
skipeq r3 32 ; (space)
jmp shellParseArgsWrite
label shellParseArgsSpaces
load8 r3 r0
skipeq r3 32 ; (space)
jmp shellParseArgsSeparator
inc r0
jmp shellParseArgsSpaces
label shellParseArgsSeparator
mov r3 0
store8 r1 r3
inc r1
inc r2
jmp shellParseArgsLoop
label shellParseArgsWrite
store8 r1 r3
inc r1
skipeq r3 0
jmp shellParseArgsLoop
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

skipeq r0 0
jmp shellRunPipeOpened
mov r0 pipeErrorStr
call puts0
ret
label shellRunPipeOpened

; Grab pipe's path, so that the children can re-open it as their stdin/stdout
mov r0 SyscallIdGetPath
load8 r1 pipeWriteFd
mov r2 absBuf
syscall

; Fork for first command (which writes into the pipe)
mov r0 SyscallIdFork
syscall
cmp r1 r0 PidMax
skipneq r1
jmp shellRunPipeForkError
skipneqz r1
jmp shellRunPipeLeftChild
store8 pipeLeftPid r0
mov r1 childPid
store8 r1 r0

; Fork for second command (which reads from the pipe)
mov r0 SyscallIdFork
syscall
cmp r1 r0 PidMax
skipneq r1
jmp shellRunPipeForkError
skipneqz r1
jmp shellRunPipeRightChild
store8 childPid r0

; Parent - close our copies of the pipe (so the reader sees end of file once the writer is done)
call shellRunPipeCloseFds

; Wait for children to terminate (unless background set to true) - the exit status is the second command's
mov r1 0
store16 lastStatus r1
load8 r1 runInBackground
cmp r1 r1 r1
skipeqz r1
jmp shellRunPipeRet

load8 r0 childPid
call waitpid
store16 lastStatus r0

load8 r0 pipeLeftPid
store8 childPid r0
call waitpid

mov r0 PidMax
store8 childPid r0
mov r1 pipeLeftPid
store8 r1 r0

; release interrupt lock (if set)
mov r0 interruptHandlerLock
call lockpost

label shellRunPipeRet
ret

label shellRunPipeForkError
mov r0 1
store16 lastStatus r0
mov r0 forkErrorStr
call puts0
; close pipe (any child already started will see end of file/a broken pipe) and wait for writer if started
call shellRunPipeCloseFds
load8 r0 childPid
cmp r1 r0 PidMax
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

skipeq r0 FdStdout
jmp shellRunPipeChildError
; Apply any input redirection (output goes into the pipe)
call shellApplyRedirectIn
; Exec (args already parsed)
load8 r0 argc
load16 r1 cmdStart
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
cmp r1 r0 FdStdin
skipeq r1
jmp shellRunPipeChildError
; Parse args, restore any quoted special characters, apply any output redirection (input comes from the pipe), then exec
load16 r0 pipeRight
call shellParseArgs
push8 r0
load16 r0 pipeRight
load16 r1 segEnd
call shellUnquote
call shellApplyRedirectOut
pop8 r0
load16 r1 pipeRight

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
load8 r1 pipeReadFd
syscall
mov r0 SyscallIdClose
load8 r1 pipeWriteFd
syscall
ret

; shellParseRedirects(str=r0) - finds redirections ('<', '>' or '>>' each followed by a file name) in str, null-terminating the command before the first and each file name, and pointing redirectInPath/redirectOutPath at the file names
label shellParseRedirects
; Look for the next '<' or '>'
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
ret

skipneq r1 '<'
jmp shellParseRedirectsFound

skipneq r1 '>'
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
cmp r2 r1 '<'
skipneq r2
jmp shellParseRedirectsName
mov r3 redirectOutPath
mov r2 redirectAppend
mov r4 0
store8 r2 r4
load8 r1 r0
cmp r4 r1 '>'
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

skipneq r1 '<'
jmp shellParseRedirects
cmp r2 r1 '>'
skipneq r2
jmp shellParseRedirects
mov r2 ' '

skipeq r1 r2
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
load16 r0 redirectInPath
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
load16 r0 redirectOutPath
cmp r1 r0 r0
skipneqz r1
ret
push16 r0
; Create or empty file (unless appending to an existing file). Failure is ignored here as e.g. character devices cannot be resized, but open will still catch any real problem.
mov r1 r0
load8 r0 redirectAppend

skipneq r0 0
jmp shellApplyRedirectOutResize
mov r0 SyscallIdFileExists
syscall

skipeq r0 0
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
mov r3 FdModeAppend
or r2 r3 FdModeWO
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
cmp r4 r3 FdStdout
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
load8 r0 argc

skipneq r0 0
jmp shellCdHome

load16 r0 cmdStart ; grab path
inc3 r0 ; skip 'cd' and its terminator
call strlen

skipneq r0 0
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
load16 r1 cmdStart
inc3 r1
call getabspath

mov r0 absBuf
call pathnormalise

; Ensure path is a directory
label shellCdIsDir
mov r0 SyscallIdIsDir
mov r1 absBuf
syscall


skipeq r0 0
jmp shellCdUpdateEnvVars

mov r0 dirNotFoundErrorStr
call puts0
mov r0 absBuf
call puts0
mov r0 '\n'
call putc0
mov r0 1 ; failure status
ret

; Update environment variables
label shellCdUpdateEnvVars
mov r0 pwdBuf
mov r1 absBuf
call strcpy

mov r0 SyscallIdEnvSetPwd
mov r1 pwdBuf
syscall

mov r0 0 ; success status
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
; note that we were called (see interruptFlag)
mov r0 1
store8 interruptFlag r0
; are we already doing this?
mov r0 interruptHandlerLock
call lockwaittry

skipneq r0 0
jmp interruptHandlerRet
; if running a pipe, first stop the writer (the other child is in childPid)
load8 r1 pipeLeftPid
load8 r0 childPid

skipneq r0 r1 ; skip if writer is already the main child (i.e. the reader has finished)
jmp interruptHandlerPipeEnd
call interruptHandlerStopChild
label interruptHandlerPipeEnd
load8 r1 childPid
; do we not even have a child?

skipneq r1 PidMax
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
cmp r0 r1 PidMax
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

skipneq r0 r2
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
