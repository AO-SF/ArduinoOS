require ../str/strcpy.s
require ../str/strlen.s
require ../str/inttostr.s

; netdevpath(buf=r0, prefix=r1, n=r2) - writes prefix followed by n in decimal into buf, e.g. '/dev/tcp' and 12 give '/dev/tcp12' (buf should be at least 12 bytes)
label netdevpath
push16 r2
push16 r0
call strcpy
pop16 r0
push16 r0
call strlen
pop16 r1
add r0 r0 r1 ; end of prefix
pop16 r1
mov r2 0
call inttostr
ret
