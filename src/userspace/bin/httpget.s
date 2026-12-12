require lib/sys/sys.s

requireend lib/std/io/fclose.s
requireend lib/std/io/fopen.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/mem/memcmp.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcat.s
requireend lib/std/str/strcpy.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strtoint.s

; httpget slot url - fetches a web page over HTTP using the ATWINC1500 WiFi module in the given HW device slot, printing its body

const BufSize 64
const HostMax 63

db usageStr 'usage: httpget slot url\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db badUrlStr 'bad URL (expected e.g. http://example.com/page)\n',0
db httpsStr 'https://',0
db httpsUnsupportedStr 'https is not supported\n',0
db httpStr 'http://',0
db rootPathStr '/',0
db reqStr0 'GET ',0
db reqStr1 ' HTTP/1.0\r\nHost: ',0
db reqStr2 '\r\nConnection: close\r\n\r\n',0
db openFailedStr 'could not open connection (check the network is joined, see wifi)\n',0
db devPathStr '/dev/tcp',0
db fileFailedStr 'could not open connection file\n',0
db dnsFailedStr 'could not find host\n',0
db failedStr 'connection failed (error ',0
db statusStr 'server returned status ',0
db badResponseStr 'bad response from server\n',0

ab slot 1
aw sockNum 1
ab fd 1
aw port 1
aw pathPtr 1
aw status 1 ; HTTP status code
ab inHeaders 1 ; 1 until the blank line after the headers
ab lineNum 1 ; header line number (capped at 1, we only care about the first)
ab lineLen 1 ; length of current header line so far (capped at 255)
aw chunkLen 1
aw chunkPos 1
ab host 64 ; HostMax+1
ab devPath 12
ab req 192
ab buf BufSize

; Register handlers for ctrl+c (interrupt) and kill (suicide) which close the socket before exiting
; (handlers must be within the first 256 bytes of the program, so this is done first)
mov r0 sockNum
mov r1 65535
store16 r0 r1
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdInterrupt
mov r2 signalHandler
syscall
mov r0 SyscallIdRegisterSignalHandler
mov r1 SignalIdSuicide
mov r2 signalHandler
syscall
jmp signalHandlerEnd
label signalHandler
jmp failedClose
label signalHandlerEnd

; Parse slot argument and check it contains a WiFi module
mov r0 SyscallIdArgvN
mov r1 1
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
call strtoint
mov r1 slot
store8 r1 r0
mov r1 r0
mov r0 SyscallIdHwDeviceGetType
syscall
mov r1 SyscallHwDeviceTypeWinc1500
cmp r1 r0 r1
skipeq r1
jmp noDevice

; Grab URL argument (into r4 for parsing)
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r4 r0

; https is not supported
push16 r4
mov r0 r4
mov r1 httpsStr
mov r2 8
call memcmp
pop16 r4
cmp r0 r0 r0
skipneqz r0
jmp httpsUnsupported

; Skip optional http://
push16 r4
mov r0 r4
mov r1 httpStr
mov r2 7
call memcmp
pop16 r4
cmp r0 r0 r0
skipneqz r0
inc7 r4

; Copy host (up to ':', '/' or end) - r4 is the URL pointer, r3 the host pointer
mov r3 host
label hostLoop
load8 r0 r4
cmp r1 r0 r0
skipneqz r1
jmp hostEnd
mov r1 ':'
cmp r1 r0 r1
skipneq r1
jmp hostEnd
mov r1 '/'
cmp r1 r0 r1
skipneq r1
jmp hostEnd
store8 r3 r0
inc r3
inc r4
mov r1 host
mov r2 HostMax
add r1 r1 r2
cmp r1 r3 r1
skiplt r1
jmp badUrl ; host too long
jmp hostLoop
label hostEnd
mov r1 0
store8 r3 r1
mov r1 host
cmp r1 r3 r1
skipneq r1
jmp badUrl ; empty host

; Port (default 80)
mov r1 port
mov r2 80
store16 r1 r2
load8 r0 r4
mov r1 ':'
cmp r1 r0 r1
skipeq r1
jmp portEnd
inc r4
mov r2 0 ; port value
label portLoop
load8 r0 r4
mov r1 '0'
cmp r1 r0 r1
skipge r1
jmp portLoopEnd
mov r1 '9'
cmp r1 r0 r1
skiple r1
jmp portLoopEnd
mov r1 10
mul r2 r2 r1
dec48 r0
add r2 r2 r0
inc r4
jmp portLoop
label portLoopEnd
cmp r1 r2 r2
skipneqz r1
jmp badUrl ; no or zero port
mov r1 port
store16 r1 r2
label portEnd

; Path (default /)
load8 r0 r4
cmp r1 r0 r0
skipneqz r1
jmp pathRoot
mov r1 '/'
cmp r1 r0 r1
skipeq r1
jmp badUrl ; junk after port
mov r1 pathPtr
store16 r1 r4
jmp pathEnd
label pathRoot
mov r1 pathPtr
mov r2 rootPathStr
store16 r1 r2
label pathEnd

; Build request
mov r0 req
mov r1 reqStr0
call strcpy
mov r0 req
mov r1 pathPtr
load16 r1 r1
call strcat
mov r0 req
mov r1 reqStr1
call strcat
mov r0 req
mov r1 host
call strcat
mov r0 req
mov r1 reqStr2
call strcat

; Open connection
mov r0 SyscallIdHwDeviceWinc1500TcpOpen
mov r1 slot
load8 r1 r1
mov r2 host
mov r3 port
load16 r3 r3
syscall
mov r1 sockNum
store16 r1 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp openFailed

; Build path of device file (/dev/tcpN, where N is a single digit) and open it
mov r0 devPath
mov r1 devPathStr
call strcpy
mov r0 devPath
inc8 r0
mov r1 sockNum
load16 r1 r1
mov r2 '0'
add r1 r1 r2
store8 r0 r1
inc r0
mov r1 0
store8 r0 r1
mov r0 devPath
mov r1 FdModeRW
call fopen
mov r1 fd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp fileFailed

; Send request (waits until connected)
mov r0 req
call strlen
mov r4 r0
mov r0 SyscallIdWrite
mov r1 fd
load8 r1 r1
mov r2 0
mov r3 req
syscall

; Read response
mov r0 inHeaders
mov r1 1
store8 r0 r1
label readLoop
mov r0 SyscallIdRead
mov r1 fd
load8 r1 r1
mov r2 0
mov r3 buf
mov r4 BufSize
syscall
cmp r1 r0 r0
skipneqz r1
jmp readDone
mov r1 chunkLen
store16 r1 r0
mov r1 chunkPos
mov r0 0
store16 r1 r0

; Still in headers? If so scan them a byte at a time
mov r0 inHeaders
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp writeRest
label headerLoop
mov r0 chunkPos
load16 r0 r0
mov r1 chunkLen
load16 r1 r1
cmp r1 r0 r1
skiplt r1
jmp readLoop ; end of chunk
mov r1 buf
add r1 r1 r0
load8 r1 r1 ; r1 = byte
inc r0
mov r2 chunkPos
store16 r2 r0
; newline?
mov r2 '\n'
cmp r2 r1 r2
skipeq r2
jmp headerNotNewline
mov r2 lineLen
load8 r2 r2
cmp r2 r2 r2
skipneqz r2
jmp headersDone
mov r2 lineLen
mov r3 0
store8 r2 r3
mov r2 lineNum
mov r3 1
store8 r2 r3
jmp headerLoop
label headerNotNewline
mov r2 '\r'
cmp r2 r1 r2
skipneq r2
jmp headerLoop
; status code is the 3 characters at 9-11 of the first line ('HTTP/1.x NNN')
mov r2 lineNum
load8 r2 r2
cmp r2 r2 r2
skipeqz r2
jmp headerCountChar
mov r2 lineLen
load8 r2 r2
mov r3 9
cmp r3 r2 r3
skipge r3
jmp headerCountChar
mov r3 11
cmp r3 r2 r3
skiple r3
jmp headerCountChar
mov r2 status
load16 r3 r2
mov r0 10
mul r3 r3 r0
dec48 r1
add r3 r3 r1
store16 r2 r3
label headerCountChar
mov r2 lineLen
load8 r3 r2
mov r0 255
cmp r0 r3 r0
skipeq r0
inc r3
store8 r2 r3
jmp headerLoop

label headersDone
mov r0 inHeaders
mov r1 0
store8 r0 r1
; Check status is 2xx
mov r0 status
load16 r0 r0
mov r1 200
cmp r1 r0 r1
skipge r1
jmp badStatus
mov r1 299
cmp r1 r0 r1
skiple r1
jmp badStatus

; Write rest of chunk (from chunkPos) to stdout
label writeRest
mov r3 chunkPos
load16 r3 r3
mov r4 chunkLen
load16 r4 r4
sub r4 r4 r3
cmp r1 r4 r4
skipneqz r1
jmp readLoop ; nothing left in this chunk
mov r2 buf
add r3 r3 r2
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
syscall
cmp r1 r0 r0
skipneqz r1
jmp done ; stdout gone (e.g. reader of a pipe has exited)
jmp readLoop

label readDone
; Connection closed - if we never got past the headers, find out why
mov r0 inHeaders
load8 r0 r0
cmp r0 r0 r0
skipneqz r0
jmp done
mov r0 SyscallIdHwDeviceWinc1500SocketGetStatus
mov r1 slot
load8 r1 r1
mov r2 sockNum
load16 r2 r2
syscall
mov r1 8
shr r0 r0 r1
cmp r1 r0 r0
skipneqz r1
jmp badResponse
mov r1 255
cmp r1 r0 r1
skipneq r1
jmp dnsFailed
; sign extend 8 bit error code
mov r1 128
xor r0 r0 r1
sub r0 r0 r1
push16 r0
mov r0 failedStr
call puts0
pop16 r0
call putdecsigned
mov r0 ')'
call putc0
mov r0 '\n'
call putc0
jmp failedClose

label done
call cleanup
mov r0 0
call exit

label badStatus
mov r0 statusStr
call puts0
mov r0 status
load16 r0 r0
call putdec
mov r0 '\n'
call putc0
jmp failedClose

label badResponse
mov r0 badResponseStr
call puts0
jmp failedClose

label dnsFailed
mov r0 dnsFailedStr
call puts0
jmp failedClose

label fileFailed
mov r0 fileFailedStr
call puts0
jmp failedClose

label failedClose
call cleanup
mov r0 1
call exit

label openFailed
mov r0 openFailedStr
call puts0
mov r0 1
call exit

label httpsUnsupported
mov r0 httpsUnsupportedStr
call puts0
mov r0 1
call exit

label badUrl
mov r0 badUrlStr
call puts0
mov r0 1
call exit

label noDevice
mov r0 noDeviceStr
call puts0
mov r0 1
call exit

label usage
mov r0 usageStr
call puts0
mov r0 1
call exit

; cleanup() - closes the device file and socket, if open
label cleanup
mov r0 sockNum
load16 r0 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
ret
mov r0 fd
load8 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp cleanupNoFile
call fclose
label cleanupNoFile
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 sockNum
load16 r2 r2
syscall
mov r0 sockNum
mov r1 65535
store16 r0 r1
ret
