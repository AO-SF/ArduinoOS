require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strtoint.s
requireend lib/std/time/sleep.s

; ping slot host [count] - pings host (count times, default 4, a second apart) using the ATWINC1500 WiFi module in the given HW device slot

db usageStr 'usage: ping slot host [count]\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db startFailedStr 'could not start ping (check the network is joined, see wifi)\n',0
db dnsFailedStr 'could not find host\n',0
db replyStr 'reply from ',0
db timeStr ': time=',0
db msStr 'ms\n',0
db unreachableStr 'destination unreachable\n',0
db timeoutStr 'request timed out\n',0
db sentStr ' sent, ',0
db receivedStr ' received\n',0

ab slot 1
aw hostPtr 1
aw count 1
aw sent 1
aw received 1
ab result 6 ; IP address, 16 bit round trip time

; Register handler for ctrl+c to print the summary
; (handlers must be within the first 256 bytes of the program, so this is done first)
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdInterrupt
mov r2 signalHandler
syscall
jmp signalHandlerEnd
label signalHandler
jmp summary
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

; Grab host
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 hostPtr
store16 r1 r0

; Grab optional count (default 4)
mov r1 count
mov r0 4
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp pingLoop
call strtoint
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 count
store16 r1 r0

label pingLoop
; Start ping
mov r0 SyscallIdHwDeviceWinc1500PingStart
mov r1 slot
load8 r1 r1
mov r2 hostPtr
load16 r2 r2
syscall
cmp r0 r0 r0
skipneqz r0
jmp startFailed
mov r0 sent
load16 r1 r0
inc r1
store16 r0 r1

; Wait for result
label waitLoop
mov r0 SyscallIdHwDeviceWinc1500PingGetStatus
mov r1 slot
load8 r1 r1
mov r2 result
syscall
mov r1 255
and r1 r0 r1
mov r2 SyscallWinc1500PingStateDone
cmp r2 r1 r2
skipeq r2
jmp waitLoop

; Print result based on error (high byte)
mov r1 8
shr r0 r0 r1
mov r1 SyscallWinc1500PingErrorHostNotFound
cmp r1 r0 r1
skipneq r1
jmp dnsFailed
mov r1 SyscallWinc1500PingErrorUnreachable
cmp r1 r0 r1
skipneq r1
jmp printUnreachable
cmp r1 r0 r0
skipeqz r1
jmp printTimeout

; Reply - print IP and time
mov r0 received
load16 r1 r0
inc r1
store16 r0 r1
mov r0 replyStr
call puts0
call printIp
mov r0 timeStr
call puts0
mov r0 result
inc4 r0
load16 r0 r0
call putdec
mov r0 msStr
call puts0
jmp pingNext

label printUnreachable
mov r0 unreachableStr
call puts0
jmp pingNext

label printTimeout
mov r0 timeoutStr
call puts0

; More to send? If so wait a second first
label pingNext
mov r0 sent
load16 r0 r0
mov r1 count
load16 r1 r1
cmp r1 r0 r1
skiplt r1
jmp summary
mov r0 1
call sleep
jmp pingLoop

; Print summary and exit (status 0 if any replies)
label summary
mov r0 sent
load16 r0 r0
call putdec
mov r0 sentStr
call puts0
mov r0 received
load16 r0 r0
call putdec
mov r0 receivedStr
call puts0
mov r0 received
load16 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp exitFailure
mov r0 0
call exit

label dnsFailed
mov r0 dnsFailedStr
call puts0
jmp exitFailure

label startFailed
mov r0 startFailedStr
call puts0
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

; printIp() - prints the IP address in result as a dotted quad
label printIp
mov r0 result
load8 r0 r0
call putdec
mov r0 '.'
call putc0
mov r0 result
inc r0
load8 r0 r0
call putdec
mov r0 '.'
call putc0
mov r0 result
inc2 r0
load8 r0 r0
call putdec
mov r0 '.'
call putc0
mov r0 result
inc3 r0
load8 r0 r0
call putdec
ret
