; dhtlog SLOT|fake FILE [INTERVAL] - appends a CSV line 'time,temperature,humidity' to FILE every INTERVAL seconds (default 60)
; e.g. '1765560000,21.3,45.2' - time is in seconds since 1970 (UTC), temperature in degrees C, humidity in percent
; 'fake' instead of a slot makes up plausible values, for testing without a sensor

require lib/sys/sys.s

requireend lib/dht22/dht22.s
requireend lib/std/int32/int32str.s
requireend lib/std/int32/int32time.s
requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s
requireend lib/std/rand/rand.s
requireend lib/std/str/inttostr.s
requireend lib/std/str/strcmp.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strtoint.s
requireend lib/std/time/sleep.s

db usageStr 'usage: dhtlog SLOT|fake FILE [INTERVAL]\n',0
db fakeStr 'fake',0
db writeErrorStr 'dhtlog: could not write to file\n',0

const FakeSlot 255
const DefaultInterval 60

ab slot 1
aw interval 1
aw pathPtr 1
aw fakeTemperature 1 ; degrees C times 10
aw fakeHumidity 1 ; percent times 10
aw timeInt32 2
ab lineBuf 40

; Register simple suicide handler
require lib/std/proc/suicidehandler.s

; Slot (or 'fake')
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
push16 r0
mov r1 fakeStr
call strcmp
pop16 r1
cmp r0 r0 r0
skipneqz r0
jmp slotIsFake
mov r0 r1
call strtoint
mov r1 slot
store8 r1 r0
jmp slotDone
label slotIsFake
mov r0 slot
mov r1 FakeSlot
store8 r0 r1
mov r0 fakeTemperature
mov r1 210
store16 r0 r1
mov r0 fakeHumidity
mov r1 450
store16 r0 r1
label slotDone

; File
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 pathPtr
store16 r1 r0

; Interval (optional, at least 1)
mov r0 interval
mov r1 DefaultInterval
store16 r0 r1
mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp intervalDone
call strtoint
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 interval
store16 r1 r0
label intervalDone

; A real sensor needs a couple of seconds after registering before its first reading
mov r0 slot
load8 r0 r0
mov r1 FakeSlot
cmp r0 r0 r1
skipneq r0
jmp loopStart
mov r0 3
call sleep

label loopStart
; Time
mov r0 timeInt32
call int32gettimereal
mov r0 lineBuf
mov r1 timeInt32
call int32toStr
mov r0 lineBuf
call strlen
mov r1 lineBuf
add r0 r0 r1
mov r1 ','
store8 r0 r1
inc r0
push16 r0

; Read values (temperature in r0, humidity in r1, both times 10)
mov r0 slot
load8 r0 r0
mov r1 FakeSlot
cmp r0 r0 r1
skipneq r0
jmp readFake
mov r0 slot
load8 r0 r0
call dht22GetTemperature
push16 r0
mov r0 slot
load8 r0 r0
call dht22GetHumidity
mov r1 r0
pop16 r0
jmp readDone
label readFake
call fakeStep
mov r0 fakeTemperature
load16 r0 r0
mov r1 fakeHumidity
load16 r1 r1
label readDone

; Append values to line
pop16 r2 ; line end
push16 r1
mov r1 r0
mov r0 r2
call putFixed1
mov r1 ','
store8 r0 r1
inc r0
pop16 r1
call putFixed1
mov r1 '\n'
store8 r0 r1
inc r0
mov r1 lineBuf
sub r2 r0 r1 ; length

; Append line to file
mov r0 pathPtr
load16 r0 r0
mov r1 lineBuf
call fputappend
cmp r0 r0 r0
skipneqz r0
jmp writeError

; Wait for next sample
mov r0 interval
load16 r0 r0
call sleep
jmp loopStart

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

label writeError
mov r0 writeErrorStr
call puts0
mov r0 1
call exit

; putFixed1(str=r0, x=r1) - writes signed x/10 with one decimal place (e.g. -53 as '-5.3') into str, returning a pointer to the end of it (no null terminator) in r0
label putFixed1
; Negative?
mov r2 32768
cmp r2 r1 r2
skipge r2
jmp putFixed1Positive
mov r2 '-'
store8 r0 r2
inc r0
mov r2 0
sub r1 r2 r1
label putFixed1Positive
; Whole part
mov r2 10
div r3 r1 r2
mul r4 r3 r2
sub r4 r1 r4 ; fraction digit
push8 r4
mov r1 r3
mov r2 0
call inttostr
; Decimal point and fraction
mov r1 '.'
store8 r0 r1
inc r0
pop8 r1
inc48 r1
store8 r0 r1
inc r0
ret

; fakeStep - moves the fake values a small random step, within plausible indoor ranges
label fakeStep
mov r0 7
call randN
dec3 r0
mov r1 fakeTemperature
load16 r1 r1
add r0 r0 r1
mov r1 150
mov r2 280
call clamp
mov r1 fakeTemperature
store16 r1 r0
mov r0 11
call randN
dec5 r0
mov r1 fakeHumidity
load16 r1 r1
add r0 r0 r1
mov r1 300
mov r2 650
call clamp
mov r1 fakeHumidity
store16 r1 r0
ret

; clamp(x=r0, min=r1, max=r2) - returns x limited to [min,max] (all positive)
label clamp
cmp r3 r0 r1
skipge r3
mov r0 r1
cmp r3 r0 r2
skiple r3
mov r0 r2
ret
