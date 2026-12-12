require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strtoint.s
requireend lib/std/time/sleep.s

; wifi slot - print status of the ATWINC1500 WiFi module registered in the given HW device slot
; wifi slot ssid [password] - join a network, waiting until an IP address is given (or it fails)
; wifi slot -d - leave the current network

const ConnectTimeout 30 ; seconds
const ConnectAttempts 3 ; joining sometimes fails for no clear reason (the module reports a wrong password about 1 time in 8, then succeeds when tried again), so failures are retried

db usageStr 'usage: wifi slot [ssid [password]]\n       wifi slot -d\n',0
db disconnectArgStr '-d',0
db stateStrDisconnected 'disconnected',0
db stateStrConnecting 'connecting',0
db stateStrConnected 'connected, waiting for IP address',0
db stateStrOnline 'connected, IP address ',0
db errorStr ' (error ',0
db errorStr1 ' (network not found)',0
db errorStr2 ' (could not join network)',0
db errorStr3 ' (wrong password)',0
db errorStr4 ' (could not associate with network)',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db connectFailedStr 'could not connect (check slot, SSID and password)\n',0
db disconnectFailedStr 'could not disconnect\n',0
db timeoutStr 'timed out: ',0
db signalStr ', signal ',0
db signalStrExcellent 'dBm (excellent)',0
db signalStrGood 'dBm (good)',0
db signalStrFair 'dBm (fair)',0
db signalStrWeak 'dBm (weak)',0

ab slot 1
ab ipBuf 4
ab tries 1
ab attempts 1
aw ssidPtr 1
aw passwordPtr 1

; Grab slot argument
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
call strtoint
mov r1 slot
store8 r1 r0

; Check slot contains a WiFi module
mov r1 r0
mov r0 SyscallIdHwDeviceGetType
syscall
mov r1 SyscallHwDeviceTypeWinc1500
cmp r1 r0 r1
skipeq r1
jmp noDevice

; Grab second argument - if none then just print status
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp statusOnly

; Disconnect?
push16 r0
mov r1 disconnectArgStr
call strcmp
cmp r1 r0 r0
pop16 r0
skipneqz r1
jmp disconnect

; Otherwise connect - r0 is the SSID, grab optional password (0 if none)
mov r1 ssidPtr
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 3
syscall
mov r1 passwordPtr
store16 r1 r0
mov r0 tries
mov r1 ConnectTimeout
store8 r0 r1
mov r0 attempts
mov r1 ConnectAttempts
store8 r0 r1

label connectAttempt
mov r0 SyscallIdHwDeviceWinc1500Connect
mov r1 slot
load8 r1 r1
mov r2 ssidPtr
load16 r2 r2
mov r3 passwordPtr
load16 r3 r3
syscall
cmp r0 r0 r0
skipneqz r0
jmp connectFailed

; Wait for result, checking once a second (up to ConnectTimeout seconds in total, across all attempts)
label waitLoop
mov r0 1
call sleep
call getStatus
mov r1 255
and r0 r0 r1
mov r1 SyscallWinc1500StateOnline
cmp r1 r0 r1
skipneq r1
jmp success
mov r1 SyscallWinc1500StateDisconnected
cmp r1 r0 r1
skipneq r1
jmp attemptFailed
mov r0 tries
load8 r1 r0
dec r1
store8 r0 r1
cmp r1 r1 r1
skipeqz r1
jmp waitLoop

; Timed out
mov r0 timeoutStr
call puts0
call printStatus
mov r0 1
call exit

label success
call printStatus
mov r0 0
call exit

; Failed - try again if any attempts left
label attemptFailed
mov r0 attempts
load8 r1 r0
dec r1
store8 r0 r1
cmp r1 r1 r1
skipeqz r1
jmp connectAttempt

label failure
call printStatus
mov r0 1
call exit

label statusOnly
call printStatus
mov r0 0
call exit

label disconnect
mov r0 SyscallIdHwDeviceWinc1500Disconnect
mov r1 slot
load8 r1 r1
syscall
cmp r0 r0 r0
skipneqz r0
jmp disconnectFailed
mov r0 0
call exit

label disconnectFailed
mov r0 disconnectFailedStr
call puts0
mov r0 1
call exit

label connectFailed
mov r0 connectFailedStr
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

; getStatus() - returns status word in r0 (state in low byte, error in high byte)
label getStatus
mov r0 SyscallIdHwDeviceWinc1500GetStatus
mov r1 slot
load8 r1 r1
syscall
ret

; printStatus() - prints state (and IP address or error code if relevant) followed by a newline
label printStatus
call getStatus
push16 r0
mov r1 255
and r0 r0 r1

mov r1 SyscallWinc1500StateConnecting
cmp r1 r0 r1
skipneq r1
jmp printStatusConnecting
mov r1 SyscallWinc1500StateConnected
cmp r1 r0 r1
skipneq r1
jmp printStatusConnected
mov r1 SyscallWinc1500StateOnline
cmp r1 r0 r1
skipneq r1
jmp printStatusOnline

; Disconnected - print error code if any
mov r0 stateStrDisconnected
call puts0
pop16 r0
mov r1 8
shr r0 r0 r1
cmp r1 r0 r0
skipneqz r1
jmp printStatusEnd
mov r1 1
cmp r1 r0 r1
skipneq r1
jmp printStatusError1
mov r1 2
cmp r1 r0 r1
skipneq r1
jmp printStatusError2
mov r1 3
cmp r1 r0 r1
skipneq r1
jmp printStatusError3
mov r1 4
cmp r1 r0 r1
skipneq r1
jmp printStatusError4
push16 r0
mov r0 errorStr
call puts0
pop16 r0
call putdec
mov r0 ')'
call putc0
jmp printStatusEnd

label printStatusError1
mov r0 errorStr1
jmp printStatusErrorStr
label printStatusError2
mov r0 errorStr2
jmp printStatusErrorStr
label printStatusError3
mov r0 errorStr3
jmp printStatusErrorStr
label printStatusError4
mov r0 errorStr4
label printStatusErrorStr
call puts0
jmp printStatusEnd

label printStatusConnecting
pop16 r0
mov r0 stateStrConnecting
call puts0
jmp printStatusEnd

label printStatusConnected
pop16 r0
mov r0 stateStrConnected
call puts0
jmp printStatusEnd

label printStatusOnline
pop16 r0
mov r0 stateStrOnline
call puts0
mov r0 SyscallIdHwDeviceWinc1500GetIpAddr
mov r1 slot
load8 r1 r1
mov r2 ipBuf
syscall
mov r0 ipBuf
load8 r0 r0
call putdec
mov r0 '.'
call putc0
mov r0 ipBuf
inc r0
load8 r0 r0
call putdec
mov r0 '.'
call putc0
mov r0 ipBuf
inc2 r0
load8 r0 r0
call putdec
mov r0 '.'
call putc0
mov r0 ipBuf
inc3 r0
load8 r0 r0
call putdec

; Signal strength (if known yet), with a rough description
mov r0 SyscallIdHwDeviceWinc1500GetRssi
mov r1 slot
load8 r1 r1
syscall
cmp r1 r0 r0
skipneqz r1
jmp printStatusEnd
push16 r0
mov r0 signalStr
call puts0
pop16 r0
push16 r0
call putdecsigned
pop16 r0
mov r1 0
sub r0 r1 r0 ; negate to get a positive value, e.g. 55 for -55dBm
mov r1 signalStrExcellent
mov r2 50
cmp r2 r0 r2
skipgt r2
jmp printStatusSignal
mov r1 signalStrGood
mov r2 60
cmp r2 r0 r2
skipgt r2
jmp printStatusSignal
mov r1 signalStrFair
mov r2 70
cmp r2 r0 r2
skipgt r2
jmp printStatusSignal
mov r1 signalStrWeak
label printStatusSignal
mov r0 r1
call puts0

label printStatusEnd
mov r0 '\n'
call putc0
ret
