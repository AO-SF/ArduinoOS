require lib/sys/sys.s

requireend lib/std/io/fclose.s
requireend lib/std/io/fopen.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strtoint.s

; tcp slot host port - opens a TCP connection using the ATWINC1500 WiFi module in the given HW device slot,
; sends everything read from stdin, then prints everything received until the other end closes the connection

const BufSize 64

db usageStr 'usage: tcp slot host port\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db openFailedStr 'could not open connection (check the network is joined, see wifi)\n',0
db devPathStr '/dev/tcp',0
db fileFailedStr 'could not open connection file\n',0
db dnsFailedStr 'could not find host\n',0
db failedStr 'connection failed (error ',0

ab slot 1
aw hostPtr 1
aw port 1
aw sockNum 1
aw inOffset 1 ; offset into stdin (ignored if it is a character device, but needed if it is a file)
ab fd 1
ab path 12
ab buf BufSize

; Register handlers for ctrl+c (interrupt) and kill (suicide) which close the socket before exiting
; (handlers must be within the first 256 bytes of the program, so this is done first)
mov r0 sockNum
mov r1 65535
store16 r0 r1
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
jmp signalExit
label signalHandlerEnd

; Parse arguments
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
call strtoint
mov r1 slot
store8 r1 r0

mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 hostPtr
store16 r1 r0

mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
call strtoint
mov r1 port
store16 r1 r0

; Check slot contains a WiFi module
mov r0 SyscallIdHwDeviceGetType
mov r1 slot
load8 r1 r1
syscall
mov r1 SyscallHwDeviceTypeWinc1500
cmp r1 r0 r1
skipeq r1
jmp noDevice

; Open connection
mov r0 SyscallIdHwDeviceWinc1500TcpOpen
mov r1 slot
load8 r1 r1
mov r2 hostPtr
load16 r2 r2
mov r3 port
load16 r3 r3
syscall
mov r1 sockNum
store16 r1 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp openFailed

; Build path of device file (/dev/tcpN, where N is a single digit)
mov r0 path
mov r1 devPathStr
label copyPathLoop
load8 r2 r1
store8 r0 r2
inc r0
inc r1
cmp r3 r2 r2
skipeqz r3
jmp copyPathLoop
dec r0 ; back to terminator
mov r1 sockNum
load16 r1 r1
mov r2 '0'
add r1 r1 r2
store8 r0 r1
inc r0
mov r1 0
store8 r0 r1

; Open device file
mov r0 path
mov r1 FdModeRW
call fopen
mov r1 fd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp fileFailed

; Send stdin until end of file (writes wait until connected)
label sendLoop
mov r0 SyscallIdRead
mov r1 FdStdin
mov r2 inOffset
load16 r2 r2
mov r3 buf
mov r4 BufSize
syscall
cmp r1 r0 r0
skipneqz r1
jmp sendDone
mov r4 r0
mov r1 inOffset
load16 r2 r1
add r2 r2 r0
store16 r1 r2
mov r0 SyscallIdWrite
mov r1 fd
load8 r1 r1
mov r2 0
mov r3 buf
push16 r4
syscall
pop16 r4
cmp r1 r0 r4
skipneq r1
jmp sendLoop ; whole buffer written
label sendDone

; Print received data until end of file
label recvLoop
mov r0 SyscallIdRead
mov r1 fd
load8 r1 r1
mov r2 0
mov r3 buf
mov r4 BufSize
syscall
cmp r1 r0 r0
skipneqz r1
jmp recvDone
mov r4 r0
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
mov r3 buf
syscall
cmp r1 r0 r0
skipneqz r1
jmp recvDone ; stdout gone (e.g. reader of a pipe has exited)
jmp recvLoop
label recvDone

; Close file
mov r0 fd
load8 r0 r0
call fclose

; Report any error (high byte of status)
mov r0 SyscallIdHwDeviceWinc1500SocketGetStatus
mov r1 slot
load8 r1 r1
mov r2 sockNum
load16 r2 r2
syscall
mov r1 8
shr r0 r0 r1
cmp r1 r0 r0
skipneqz r1
jmp closeSocket
mov r1 255
cmp r1 r0 r1
skipneq r1
jmp dnsFailed
; sign extend 8 bit error code
mov r1 128
xor r0 r0 r1
sub r0 r0 r1
push16 r0
mov r0 failedStr
call puts0
pop16 r0
call putdecsigned
mov r0 ')'
call putc0
mov r0 '\n'
call putc0
jmp closeSocketFailed

label dnsFailed
mov r0 dnsFailedStr
call puts0
jmp closeSocketFailed

label closeSocket
call tcpClose
mov r0 0
call exit

label closeSocketFailed
call tcpClose
mov r0 1
call exit

label signalExit
mov r0 sockNum
load16 r0 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp signalExitNoSocket
mov r0 fd
load8 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp signalExitNoFile
call fclose
label signalExitNoFile
call tcpClose
label signalExitNoSocket
mov r0 1
call exit

label fileFailed
mov r0 fileFailedStr
call puts0
jmp closeSocketFailed

label openFailed
mov r0 openFailedStr
call puts0
mov r0 1
call exit

label noDevice
mov r0 noDeviceStr
call puts0
mov r0 1
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

; tcpClose() - closes the socket (removing its device file)
label tcpClose
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 sockNum
load16 r2 r2
syscall
ret
