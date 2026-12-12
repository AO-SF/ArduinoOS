require lib/sys/sys.s

requireend lib/std/io/fclose.s
requireend lib/std/io/fget.s
requireend lib/std/io/fopen.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/net/netdevpath.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/waitpid.s
requireend lib/std/str/strtoint.s
requireend lib/std/time/sleep.s

; telnetd slot password [port] - remote shell: listens on the given port (2323 by default) using the ATWINC1500 WiFi module in the given HW device slot,
; and after the password is given runs a shell with its input and output connected to the network (one connection at a time)
; Note: nothing is encrypted (including the password)

const LineMax 66

db usageStr 'usage: telnetd slot password [port]\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db listenFailedStr 'could not listen (check the network is joined, see wifi)\n',0
db listeningStr 'listening on port ',0
db listenerClosedStr 'stopped listening (network lost?)\n',0
db devPathStr '/dev/tcp',0
db passwordPromptStr 'password: ',0
db wrongPasswordStr 'wrong password\n',0
db welcomeStr 'logged in to ArduinoOS (type exit or close the connection to log out)\n',0
db logLoginStr 'login\n',0
db logLogoutStr 'logout\n',0
db logWrongStr 'wrong password given\n',0
db shPathStr '/bin/sh',0
db forkFailedStr 'could not start shell\n',0

ab slot 1
aw passwordPtr 1
aw port 1
aw listenNum 1 ; 65535 if not listening
ab listenFd 1
ab connNum 1 ; 255 if no connection
ab connFd 1
ab devPath 12
ab line LineMax

; Register handlers for ctrl+c (interrupt) and kill (suicide) which close the sockets before exiting
; (handlers must be within the first 256 bytes of the program, so this is done first)
mov r0 listenNum
mov r1 65535
store16 r0 r1
mov r0 connNum
mov r1 255
store8 r0 r1
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdInterrupt
mov r2 signalHandler
syscall
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdSuicide
mov r2 signalHandler
syscall
jmp signalHandlerEnd
label signalHandler
jmp exitClose
label signalHandlerEnd

; Parse slot argument and check it contains a WiFi module
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
call strtoint
mov r1 slot
store8 r1 r0
mov r1 r0
mov r0 SyscallIdHwDeviceGetType
syscall
mov r1 SyscallHwDeviceTypeWinc1500
cmp r1 r0 r1
skipeq r1
jmp noDevice

; Grab password
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 passwordPtr
store16 r1 r0

; Grab optional port (default 2323 - not 23, so that telnet clients do not try to negotiate options, which we do not support)
mov r1 port
mov r0 2323
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp portDone
call strtoint
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 port
store16 r1 r0
label portDone

; Listen, and open the listening socket's file (reading it gives accepted connections)
mov r0 SyscallIdHwDeviceWinc1500TcpListen
mov r1 slot
load8 r1 r1
mov r2 port
load16 r2 r2
syscall
mov r1 listenNum
store16 r1 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp listenFailed
mov r0 devPath
mov r1 devPathStr
mov r2 listenNum
load16 r2 r2
call netdevpath
mov r0 devPath
mov r1 FdModeRO
call fopen
mov r1 listenFd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp listenFailed

mov r0 listeningStr
call puts0
mov r0 port
load16 r0 r0
call putdec
mov r0 '\n'
call putc0

; Wait for a connection (read gives its device number)
label acceptLoop
mov r0 SyscallIdRead
mov r1 listenFd
load8 r1 r1
mov r2 0
mov r3 line
mov r4 1
syscall
cmp r0 r0 r0
skipneqz r0
jmp listenerClosed
mov r0 line
load8 r0 r0
mov r1 connNum
store8 r1 r0

; Open connection's file
mov r2 r0
mov r0 devPath
mov r1 devPathStr
call netdevpath
mov r0 devPath
mov r1 FdModeRW
call fopen
mov r1 connFd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp connDone

; Ask for password
mov r0 passwordPromptStr
call connPuts
mov r0 connFd
load8 r0 r0
mov r1 0
mov r2 line
mov r3 LineMax
call fgets
cmp r1 r0 r0
skipneqz r1
jmp connDone
; Terminate at CR or newline
mov r0 line
label trimLoop
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp trimDone
mov r2 '\r'
cmp r2 r1 r2
skipneq r2
jmp trimDone
mov r2 '\n'
cmp r2 r1 r2
skipneq r2
jmp trimDone
inc r0
jmp trimLoop
label trimDone
mov r1 0
store8 r0 r1
; Check it
mov r0 SyscallIdStrCmp
mov r1 line
mov r2 passwordPtr
load16 r2 r2
syscall
cmp r0 r0 r0
skipneqz r0
jmp passwordOk
mov r0 wrongPasswordStr
call connPuts
mov r0 logWrongStr
call puts0
mov r0 2 ; slow down guessing
call sleep
jmp connDone

label passwordOk
mov r0 welcomeStr
call connPuts
mov r0 logLoginStr
call puts0

; Run shell in a child, with stdin and stdout replaced by the connection
mov r0 SyscallIdFork
syscall
mov r1 PidMax
cmp r1 r0 r1
skipneq r1
jmp forkFailed
cmp r1 r0 r0
skipneqz r1
jmp shellChild

; Parent - wait for the shell to exit, then close the connection
call waitpid
mov r0 logLogoutStr
call puts0
jmp connDone

label shellChild
; (open uses the lowest free fd, so closing stdin then opening gives stdin, and the same for stdout)
mov r0 SyscallIdClose
mov r1 FdStdin
syscall
mov r0 devPath
mov r1 FdModeRO
call fopen
mov r0 SyscallIdClose
mov r1 FdStdout
syscall
mov r0 devPath
mov r1 FdModeWO
call fopen
mov r0 connFd
load8 r0 r0
call fclose
mov r0 listenFd
load8 r0 r0
call fclose
mov r0 SyscallIdExec
mov r1 1
mov r2 shPathStr
mov r3 SyscallExecPathFlagLiteral
syscall
mov r0 1 ; exec only returns on failure
call exit

label forkFailed
mov r0 forkFailedStr
call connPuts

; Finished with connection - close it and wait for the next
label connDone
call connClose
jmp acceptLoop

label listenerClosed
mov r0 listenerClosedStr
call puts0
jmp exitClose

label listenFailed
mov r0 listenFailedStr
call puts0
label exitClose
call connClose
mov r0 listenNum
load16 r0 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp exitFailure
mov r0 listenFd
load8 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp exitCloseNoFile
call fclose
label exitCloseNoFile
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 listenNum
load16 r2 r2
syscall
jmp exitFailure

label noDevice
mov r0 noDeviceStr
call puts0
jmp exitFailure

label usage
mov r0 usageStr
call puts0
label exitFailure
mov r0 1
call exit

; connPuts(str=r0) - writes string to the connection
label connPuts
mov r2 r0
mov r0 connFd
load8 r0 r0
mov r1 0
call fputs
ret

; connClose() - closes the current connection (if any)
label connClose
mov r0 connNum
load8 r0 r0
mov r1 255
cmp r1 r0 r1
skipneq r1
ret
mov r0 connFd
load8 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp connCloseNoFile
call fclose
label connCloseNoFile
mov r0 connFd
mov r1 0
store8 r0 r1
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 connNum
load8 r2 r2
syscall
mov r0 connNum
mov r1 255
store8 r0 r1
ret
