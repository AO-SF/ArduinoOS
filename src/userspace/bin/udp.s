require lib/sys/sys.s

requireend lib/std/io/fclose.s
requireend lib/std/io/fget.s
requireend lib/std/io/fopen.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strtoint.s

; udp slot host port [wait] - opens a UDP socket using the ATWINC1500 WiFi module in the given HW device slot,
; then sends each line read from stdin to the host and port as a datagram, after each printing everything received until nothing has arrived for wait seconds (default 2)

const BufSize 128
const WaitDefault 2
const WaitMax 60

db usageStr 'usage: udp slot host port [wait]\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db openFailedStr 'could not open connection (check the network is joined, see wifi)\n',0
db devPathStr '/dev/udp',0
db fileFailedStr 'could not open connection file\n',0
db dnsFailedStr 'could not find host\n',0
db failedStr 'connection failed (error ',0

ab slot 1
aw hostPtr 1
aw port 1
aw sockNum 1
aw inOffset 1 ; offset into stdin (ignored if it is a character device, but needed if it is a file)
aw waitMs 1
aw lastRecvTime 1 ; (16 bit) monotonic time in ms when we sent or last received data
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

mov r1 waitMs
mov r0 WaitDefault
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 4
syscall
cmp r1 r0 r0
skipneqz r1
jmp waitArgDone
call strtoint
mov r1 WaitMax
cmp r1 r0 r1
skiple r1
jmp usage
mov r1 waitMs
store16 r1 r0
label waitArgDone
mov r1 waitMs
load16 r0 r1
mov r2 1000
mul r0 r0 r2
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
mov r0 SyscallIdHwDeviceWinc1500UdpOpen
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

; Build path of device file (/dev/udpN, where N is a single digit)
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

; Send each line of stdin as a datagram (writes wait until the socket is ready)
label sendLoop
mov r0 FdStdin
mov r1 inOffset
load16 r1 r1
mov r2 buf
mov r3 BufSize
call fgets
cmp r1 r0 r0
skipneqz r1
jmp done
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
syscall
cmp r1 r0 r0
skipneqz r1
jmp sendFailed

; Print received data until nothing has arrived for the wait time
call timeNow
mov r1 lastRecvTime
store16 r1 r0
label recvLoop
mov r0 SyscallIdTryReadByte
mov r1 fd
load8 r1 r1
syscall
mov r1 256
cmp r1 r0 r1
skipneq r1
jmp recvNone
call putc0
call timeNow
mov r1 lastRecvTime
store16 r1 r0
jmp recvLoop
label recvNone
call timeNow
mov r1 lastRecvTime
load16 r1 r1
sub r0 r0 r1 ; elapsed ms (wrapping is fine as wait is at most 60s)
mov r1 waitMs
load16 r1 r1
cmp r1 r0 r1
skipge r1
jmp recvLoop
jmp sendLoop

label done
mov r0 fd
load8 r0 r0
call fclose
label closeSocket
call socketClose
mov r0 0
call exit

; Send failed - report why (high byte of status)
label sendFailed
mov r0 fd
load8 r0 r0
call fclose
mov r0 SyscallIdHwDeviceWinc1500SocketGetStatus
mov r1 slot
load8 r1 r1
mov r2 sockNum
load16 r2 r2
syscall
mov r1 8
shr r0 r0 r1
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

label closeSocketFailed
call socketClose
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
call socketClose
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

; socketClose() - closes the socket (removing its device file)
label socketClose
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 sockNum
load16 r2 r2
syscall
ret

; r0=timeNow() - returns (16 bit) monotonic time in ms
label timeNow
mov r0 SyscallIdTimeMonotonic16ms
syscall
ret
