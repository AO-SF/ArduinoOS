require pindef.s
require pinnames.s

; str=r0, returns the kernel's pin number in r0, or PinInvalid if the string is not one of the following forms:
; * Dx - digital pin (x in range [0,53]), e.g. D26
; * Ax - analogue pin (x in range [0,15]), e.g. A2
; * x - the kernel's raw pin number (x in range [0,255], although not all are valid)
; (the prefix can also be lowercase)
label strtopin
; Check for analogue prefix
load8 r1 r0
mov r2 'A'
cmp r2 r1 r2
skipneq r2
jmp strtopinAnalogue
mov r2 'a'
cmp r2 r1 r2
skipneq r2
jmp strtopinAnalogue
; Check for digital prefix
mov r2 'D'
cmp r2 r1 r2
skipneq r2
jmp strtopinDigital
mov r2 'd'
cmp r2 r1 r2
skipneq r2
jmp strtopinDigital
; Otherwise raw number
call strtopinNum
mov r1 256
cmp r1 r0 r1
skiplt r1
jmp strtopinBadPin
ret
; Analogue pin - look up in table
label strtopinAnalogue
inc r0 ; skip 'A'
call strtopinNum
mov r1 pinNamesAnalogueCount
cmp r1 r0 r1
skiplt r1
jmp strtopinBadPin
mov r1 pinNamesAnalogueArray
add r0 r0 r1
load8 r0 r0
ret
; Digital pin - look up in table
label strtopinDigital
inc r0 ; skip 'D'
call strtopinNum
mov r1 pinNamesDigitalCount
cmp r1 r0 r1
skiplt r1
jmp strtopinBadPin
mov r1 pinNamesDigitalArray
add r0 r0 r1
load8 r0 r0
ret
; Bad value
label strtopinBadPin
mov r0 PinInvalid
ret

; strtopinNum(str=r0) - returns the decimal number in str, or 65535 if it is empty or contains anything other than digits
label strtopinNum
mov r1 0 ; value
mov r3 r0 ; start, to check for empty string
label strtopinNumLoop
load8 r2 r0
cmp r4 r2 r2
skipneqz r4
jmp strtopinNumEnd
mov r4 '0'
cmp r4 r2 r4
skipge r4
jmp strtopinNumBad
mov r4 '9'
cmp r4 r2 r4
skiple r4
jmp strtopinNumBad
dec48 r2
mov r4 10
mul r1 r1 r4
add r1 r1 r2
mov r4 1000 ; stop before overflowing (anything this large is invalid anyway)
cmp r4 r1 r4
skiplt r4
jmp strtopinNumBad
inc r0
jmp strtopinNumLoop
label strtopinNumEnd
cmp r4 r0 r3
skipneq r4
jmp strtopinNumBad
mov r0 r1
ret
label strtopinNumBad
mov r0 65535
ret
