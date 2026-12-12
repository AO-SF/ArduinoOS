require lib/sys/sys.s

requireend lib/pin/pintostr.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

db typeStrUnused 'unused',0
db typeStrKeypad 'keypad',0
db typeStrSdCardReader 'SD card reader',0
db typeStrDht22 'DHT22 Sensor',0
db typeStrWinc1500 'ATWINC1500 WiFi',0
db typeStrUnknown 'unknown',0

ab pins HwDevicePinMax
ab pinStr 6

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Loop over all devices
mov r1 0
label loopstart

; Print id
push8 r1

mov r0 r1
call putdec

mov r0 ' '
call putc0

pop8 r1

; Get type and print associated string
push8 r1
mov r0 SyscallIdHwDeviceGetType
syscall

mov r1 SyscallHwDeviceTypeUnused
cmp r1 r0 r1
skipneq r1
jmp printTypeUnused

mov r1 SyscallHwDeviceTypeKeypad
cmp r1 r0 r1
skipneq r1
jmp printTypeKeypad

mov r1 SyscallHwDeviceTypeSdCardReader
cmp r1 r0 r1
skipneq r1
jmp printTypeSdCardReader

mov r1 SyscallHwDeviceTypeDht22
cmp r1 r0 r1
skipneq r1
jmp printTypeDht22

mov r1 SyscallHwDeviceTypeWinc1500
cmp r1 r0 r1
skipneq r1
jmp printTypeWinc1500

mov r0 typeStrUnknown
call puts0
jmp printTypeEnd

label printTypeUnused
mov r0 typeStrUnused
call puts0
jmp printTypeEnd

label printTypeKeypad
mov r0 typeStrKeypad
call puts0
jmp printTypeEnd

label printTypeSdCardReader
mov r0 typeStrSdCardReader
call puts0
jmp printTypeEnd

label printTypeDht22
mov r0 typeStrDht22
call puts0
jmp printTypeEnd

label printTypeWinc1500
mov r0 typeStrWinc1500
call puts0
jmp printTypeEnd

label printTypeEnd

; Print pins (if any), e.g. ' (D22 D23)'
mov r0 SyscallIdHwDeviceGetPins
pop8 r1
push8 r1
mov r2 pins
syscall
cmp r0 r0 r0
skipneqz r0
jmp printPinsEnd
mov r0 ' '
call putc0
mov r0 '('
call putc0
mov r4 0 ; index into pins
mov r3 0 ; printed any yet?
label printPinsLoop
mov r0 pins
add r0 r0 r4
load8 r1 r0
mov r0 PinInvalid
cmp r0 r0 r1
skipneq r0
jmp printPinsNext
push8 r4
push8 r3
cmp r3 r3 r3
skipneqz r3
jmp printPinsNoSpace
mov r0 ' '
call putc0
label printPinsNoSpace
mov r0 pinStr
mov r1 pins
pop8 r3
pop8 r4
push8 r4
add r1 r1 r4
load8 r1 r1
call pintostr
mov r0 pinStr
call puts0
pop8 r4
mov r3 1
label printPinsNext
inc r4
mov r0 HwDevicePinMax
cmp r0 r4 r0
skipge r0
jmp printPinsLoop
mov r0 ')'
call putc0
label printPinsEnd

; Print newline
mov r0 '\n'
call putc0

; Increment device id and check for max
pop8 r1
inc r1
mov r4 SyscallHwDeviceIdMax
cmp r4 r1 r4
skiplt r4
jmp loopend

; Jump back to start of loop
jmp loopstart
label loopend

; Exit
mov r0 0
call exit
