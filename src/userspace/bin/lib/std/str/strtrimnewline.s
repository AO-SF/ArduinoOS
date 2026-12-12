require strlen.s

; strtrimnewline(r0=str addr) - trims newline from end (if exists), along with a carriage return before it (as sent by e.g. telnet clients)
label strtrimnewline
; Find addr of terminator
push16 r0
call strlen
mov r1 r0
pop16 r0
add r2 r0 r1

; Last character a newline? If so remove it
cmp r3 r2 r0
skipgt r3
ret
dec r2
load8 r3 r2
mov r4 '\n'
cmp r4 r3 r4
skipeq r4
ret
mov r3 0
store8 r2 r3

; Then a carriage return before it? If so remove that too
cmp r3 r2 r0
skipgt r3
ret
dec r2
load8 r3 r2
mov r4 '\r'
cmp r4 r3 r4
skipeq r4
ret
mov r3 0
store8 r2 r3
ret
