; Compare-and-skip ('skipXX rA rB' and 'skipXX rA constant'), the relative call, and the assembler's checks.
; For each condition prints one digit per pair of values: 1 if the instruction skipped, 0 if not.
; The expected output was generated from the same pairs with Python's own comparisons.
require lib/sys/sys.s

requireend lib/std/io/fput.s
requireend lib/std/proc/exit.s

mov r1 0
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skipeq r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipeq r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipeq r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipeq r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipeq r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipeq r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipeq r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skipneq r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipneq r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipneq r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipneq r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipneq r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipneq r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipneq r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skiplt r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplt r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplt r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplt r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplt r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplt r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplt r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skiple r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiple r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiple r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiple r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiple r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiple r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiple r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skipgt r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgt r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgt r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgt r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgt r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgt r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgt r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skipge r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipge r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipge r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipge r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipge r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipge r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipge r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skiplts r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplts r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplts r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplts r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplts r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplts r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiplts r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skipges r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipges r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipges r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipges r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipges r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipges r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipges r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skipgts r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgts r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgts r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgts r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgts r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgts r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skipgts r1 254
mov r0 '0'
call putc0
call newline
mov r1 0
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 0
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 1
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 5
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 127
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 128
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 255
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 256
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32767
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 32768
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 0
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 1
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 5
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 127
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 128
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 255
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 256
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32767
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 32768
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
mov r1 65535
mov r2 65535
mov r0 '1'
skiples r1 r2
mov r0 '0'
call putc0
call newline
mov r1 0
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 0
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 1
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 5
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 127
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 128
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 255
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 256
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 32767
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 32768
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiples r1 0
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiples r1 1
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiples r1 5
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiples r1 127
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiples r1 128
mov r0 '0'
call putc0
mov r1 65535
mov r0 '1'
skiples r1 254
mov r0 '0'
call putc0
call newline

; a skipped call and jmp (one instruction each)
mov r1 3
skipeq r1 3
call fail
skipneq r1 3
jmp skippedjmp
jmp fail
label skippedjmp
; labels between the skip and its instruction are ignored
skiplt r1 4
label between
call fail
; registers other than r5 survive a call (it no longer uses r5 for the address)
mov r5 123
call nothing
skipeq r5 123
jmp fail
mov r0 str_ok
call puts0
mov r0 0
call exit

label fail
mov r0 str_fail
call puts0
mov r0 1
call exit

label nothing
ret

label newline
mov r0 '\n'
call putc0
ret

db str_ok 'ok\n',0
db str_fail 'fail\n',0
