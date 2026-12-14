require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

; Clears the terminal (VT100 'erase display' and 'cursor home' escape sequences)
db clearStr 27, '[2J', 27, '[H', 0

mov r0 clearStr
call puts0
mov r0 0
call exit
