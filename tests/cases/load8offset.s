; load8 with an offset (load8 rD rA OFFSET: rD=*(rA+OFFSET)) and load8step (rA+=OFFSET, then rD=*rA), from flash and RAM
; (prints one line for each, compare with the expected output by hand: see the comments)
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/proc/exit.s

const three 3
db table 10, 11, 12, 13, 14, 15, 16, 17, 18, 19
ab bigArray 600 ; so ramBytes is beyond RAM which exists yet (the first loads from it grow it, through the general path)
ab ramBytes 130

; From flash (the read-only half)
mov r1 table
load8 r0 r1 0
call show ; 10
load8 r0 r1 three
call show ; 13
inc9 r1
load8 r0 r1 -9
call show ; 10
load8 r0 r1 +0
call show ; 19
load8 r0 r1 -0x2
call show ; 17
mov r0 r1
call showdiff ; 9 (r1 unchanged)
mov r1 table
load8step r0 r1 4
call show ; 14
mov r0 r1
call showdiff ; 4 (r1 stepped)
load8step r0 r1 -1
call show ; 13
mov r0 r1
call showdiff ; 3
load8step r1 r1 2 ; dest is the address register: it gets the value
mov r0 r1
call show ; 15

; From RAM which does not exist yet (general path), then which does (fast path)
mov r1 ramBytes
load8 r0 r1 63
call show ; 0
mov r1 ramBytes
mov r0 200
store8 r1 r0
inc63 r1
inc1 r1
mov r0 201
store8 r1 r0 ; ramBytes+64
inc63 r1
mov r0 202
store8 r1 r0 ; ramBytes+127
mov r1 ramBytes
inc64 r1
load8 r0 r1 -64
call show ; 200
load8 r0 r1 63
call show ; 202
load8 r0 r1 0
call show ; 201
load8step r0 r1 63
call show ; 202
load8step r0 r1 -64
call show ; 0 (ramBytes+63)
load8step r0 r1 -63
call show ; 200
mov r0 r1
mov r1 ramBytes
sub r0 r0 r1
call show ; 0 (back at ramBytes)

mov r0 0
call exit

; showdiff(r0) - prints r0-table then a newline
label showdiff
mov r2 table
sub r0 r0 r2
; show(r0) - prints r0 then a newline (preserving r1)
label show
push16 r1
call putdec
mov r0 '\n'
call putc0
pop16 r1
ret
