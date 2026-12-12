; escape sequences in db strings
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/str/strlen.s
requireend lib/std/proc/exit.s

db str 'a\\b\tc\r\n',0
db twoStrs 'x\0y',0

mov r0 str
call puts0
mov r0 str
call strlen
call putdec
mov r0 '\n'
call putc0
mov r0 twoStrs
call puts0
mov r0 twoStrs
inc2 r0
call puts0
mov r0 '\n'
call putc0
mov r0 0
call exit
