require pinnames.s
requireend ../std/str/inttostr.s

; pintostr(str=r0, pin=r1) - writes the Arduino name of the given kernel pin number into str (e.g. 'D26' or 'A2'), or the raw number if it has no name (str should be at least 5 bytes)
label pintostr
; Search digital table
mov r2 0 ; index
label pintostrDigitalLoop
mov r3 pinNamesDigitalArray
add r3 r3 r2
load8 r3 r3
cmp r3 r3 r1
skipneq r3
jmp pintostrDigitalFound
inc r2
mov r3 pinNamesDigitalCount
cmp r3 r2 r3
skipge r3
jmp pintostrDigitalLoop
; Search analogue table
mov r2 0
label pintostrAnalogueLoop
mov r3 pinNamesAnalogueArray
add r3 r3 r2
load8 r3 r3
cmp r3 r3 r1
skipneq r3
jmp pintostrAnalogueFound
inc r2
mov r3 pinNamesAnalogueCount
cmp r3 r2 r3
skipge r3
jmp pintostrAnalogueLoop
; No name - use raw number
mov r2 0
call inttostr
ret
label pintostrDigitalFound
mov r3 'D'
jmp pintostrFound
label pintostrAnalogueFound
mov r3 'A'
label pintostrFound
store8 r0 r3
inc r0
mov r1 r2
mov r2 0
call inttostr
ret
