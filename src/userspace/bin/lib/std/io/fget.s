require ../../sys/syscall.s

requireend ../int32/int32set.s

aw fgets32ScratchInt 2

; r=gets0(buf=r0, len=r1)=fgets(stdin, 0, buf, len)
label gets0
; Prepare registers for fgets
mov r2 r0
mov r3 r1
mov r0 FdStdin
mov r1 0
; Jump to fgets to do most of the work
jmp fgets ; ret in fgets will return us correctly

; r=fgets(fd=r0, offset=r1, buf=r2, len=r3) reads up to and including first newline (stopping early if len-1 bytes are read, len must be at least 1), always null-terminates buf (potentially to be 0 length if could not read), returns number of bytes read from file
label fgets
; Copy offset into scratch int, then use fgets32
push8 r0
push16 r2
push16 r3
mov r0 fgets32ScratchInt
call int32set16
pop16 r3
pop16 r2
pop8 r0
mov r1 fgets32ScratchInt
; fall through into fgets32

; r=fgets32(fd=r0, offsetPtr=r1, buf=r2, len=r3) reads up to and including first newline (stopping early if len-1 bytes are read, len must be at least 1), always null-terminates buf (potentially to be 0 length if could not read), returns number of bytes read from file
; (the kernel does the work via the readline syscall: for character devices such as pipes it waits until it has a whole line, as if reading a byte at a time)
label fgets32
mov r4 r3
mov r3 r2
mov r2 r1
mov r1 r0
mov r0 SyscallIdReadLine
syscall
ret

; r0=fgetc(fd=r0, offset=r1), returns 256 on failure
label fgetc
; read single character onto stack
mov r2 r1
mov r1 r0
mov r0 SyscallIdRead
mov r3 r6
inc r6
mov r4 1
syscall
; check for failure
cmp r0 r0 r0
skipeqz r0
jmp fgetcDone
; failed
dec r6 ; fix stack
mov r0 256
ret
; success
label fgetcDone
pop8 r0 ; pop read character off stack
ret

; r0=fgetc32(fd=r0, offsetPtr=r1), returns 256 on failure
label fgetc32
; read single character onto stack
mov r2 r1
mov r1 r0
mov r0 SyscallIdRead32
mov r3 r6
inc r6
mov r4 1
syscall
; check for failure
cmp r0 r0 r0
skipeqz r0
jmp fgetc32Done
; failed
dec r6 ; fix stack
mov r0 256
ret
; success
label fgetc32Done
pop8 r0 ; pop read character off stack
ret
