require lib/sys/sys.s

requireend lib/std/io/fclose.s
requireend lib/std/io/fopen.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/mem/memcmp.s
requireend lib/std/net/netdevpath.s
requireend lib/std/proc/exit.s
requireend lib/std/str/strcat.s
requireend lib/std/str/strcpy.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strtoint.s

; httpget slot url [-k] - fetches a web page over HTTP or HTTPS (TLS done by the module) using the ATWINC1500 WiFi module in the given HW device slot, printing its body
; third argument (experiment): TLS flags as a number - 1 skips checking the certificate, 2 skips sending the host name (SNI)

const BufSize 64
const HostMax 63

db usageStr 'usage: httpget slot url [tlsflags]\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db badUrlStr 'bad URL (expected e.g. http://example.com/page)\n',0
db httpsStr 'https://',0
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
ab tls 1 ; 1 for https
aw tlsFlags 1 ; flags for the TLS open syscall (1 to skip checking the certificate)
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
mov r1 65535
store16 sockNum r1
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

skipneq r0 0
jmp usage
call strtoint
store8 slot r0
mov r1 r0
mov r0 SyscallIdHwDeviceGetType
syscall

skipeq r0 SyscallHwDeviceTypeWinc1500
jmp noDevice

; Grab URL argument (into r4 for parsing)
mov r0 SyscallIdArgvN
mov r1 2
syscall

skipneq r0 0
jmp usage
mov r4 r0

; https? (the third argument gives the TLS flags)
mov r0 0
store8 tls r0
store16 tlsFlags r0
push16 r4
mov r0 SyscallIdArgvN
mov r1 3
syscall
pop16 r4

skipneq r0 0
jmp tlsArgDone
push16 r4
call strtoint ; (experiment: flags as a number - 1 skips the certificate check, 2 skips SNI)
pop16 r4
store16 tlsFlags r0
label tlsArgDone
push16 r4
mov r0 r4
mov r1 httpsStr
mov r2 8
call memcmp
pop16 r4

skipeq r0 0
jmp notHttps
mov r0 1
store8 tls r0
inc8 r4
label notHttps

; Skip optional http://
push16 r4
mov r0 r4
mov r1 httpStr
mov r2 7
call memcmp
pop16 r4

skipneq r0 0
inc7 r4

; Copy host (up to ':', '/' or end) - r4 is the URL pointer, r3 the host pointer
mov r3 host
label hostLoop
load8 r0 r4

skipneq r0 0
jmp hostEnd

skipneq r0 ':'
jmp hostEnd

skipneq r0 '/'
jmp hostEnd
store8 r3 r0
inc r3
inc r4
mov r1 host
mov r2 HostMax
add r1 r1 r2

skiplt r3 r1
jmp badUrl ; host too long
jmp hostLoop
label hostEnd
mov r1 0
store8 r3 r1
mov r1 host

skipneq r3 r1
jmp badUrl ; empty host

; Port (default 80, or 443 for https)
mov r2 80
load8 r0 tls

skipeq r0 0
mov r2 443
store16 port r2
load8 r0 r4

skipeq r0 ':'
jmp portEnd
inc r4
mov r2 0 ; port value
label portLoop
load8 r0 r4

skipge r0 '0'
jmp portLoopEnd

skiple r0 '9'
jmp portLoopEnd
mul r2 r2 10
dec48 r0
add r2 r2 r0
inc r4
jmp portLoop
label portLoopEnd

skipneq r2 0
jmp badUrl ; no or zero port
store16 port r2
label portEnd

; Path (default /)
load8 r0 r4

skipneq r0 0
jmp pathRoot

skipeq r0 '/'
jmp badUrl ; junk after port
store16 pathPtr r4
jmp pathEnd
label pathRoot
mov r2 rootPathStr
store16 pathPtr r2
label pathEnd

; Build request
mov r0 req
mov r1 reqStr0
call strcpy
mov r0 req
load16 r1 pathPtr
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
load8 r1 tls

skipeq r1 0
mov r0 SyscallIdHwDeviceWinc1500TlsOpen
load8 r1 slot
mov r2 host
load16 r3 port
load16 r4 tlsFlags
syscall
store16 sockNum r0
mov r1 65535

skipneq r0 r1
jmp openFailed

; Build path of device file (e.g. /dev/tcp2) and open it
mov r0 devPath
mov r1 devPathStr
load16 r2 sockNum
call netdevpath
mov r0 devPath
mov r1 FdModeRW
call fopen
store8 fd r0

skipneq r0 0
jmp fileFailed

; Send request (waits until connected)
mov r0 req
call strlen
mov r4 r0
mov r0 SyscallIdWrite
load8 r1 fd
mov r2 0
mov r3 req
syscall

; Read response
mov r1 1
store8 inHeaders r1
label readLoop
mov r0 SyscallIdRead
load8 r1 fd
mov r2 0
mov r3 buf
mov r4 BufSize
syscall

skipneq r0 0
jmp readDone
store16 chunkLen r0
mov r0 0
store16 chunkPos r0

; Still in headers? If so scan them a byte at a time
load8 r0 inHeaders

skipneq r0 0
jmp writeRest
label headerLoop
load16 r0 chunkPos
load16 r1 chunkLen

skiplt r0 r1
jmp readLoop ; end of chunk
mov r1 buf
add r1 r1 r0
load8 r1 r1 ; r1 = byte
inc r0
store16 chunkPos r0
; newline?

skipeq r1 '\n'
jmp headerNotNewline
load8 r2 lineLen
cmp r2 r2 r2
skipneqz r2
jmp headersDone
mov r3 0
store8 lineLen r3
mov r3 1
store8 lineNum r3
jmp headerLoop
label headerNotNewline

skipneq r1 '\r'
jmp headerLoop
; status code is the 3 characters at 9-11 of the first line ('HTTP/1.x NNN')
load8 r2 lineNum

skipeq r2 0
jmp headerCountChar
load8 r2 lineLen

skipge r2 9
jmp headerCountChar

skiple r2 11
jmp headerCountChar
load16 r3 status
mul r3 r3 10
dec48 r1
add r3 r3 r1
store16 status r3
label headerCountChar
load8 r3 lineLen

skipeq r3 255
inc r3
store8 lineLen r3
jmp headerLoop

label headersDone
mov r1 0
store8 inHeaders r1
; Check status is 2xx
load16 r0 status

skipge r0 200
jmp badStatus
mov r1 299

skiple r0 r1
jmp badStatus

; Write rest of chunk (from chunkPos) to stdout
label writeRest
load16 r3 chunkPos
load16 r4 chunkLen
sub r4 r4 r3

skipneq r4 0
jmp readLoop ; nothing left in this chunk
mov r2 buf
add r3 r3 r2
mov r0 SyscallIdWrite
mov r1 FdStdout
mov r2 0
syscall

skipneq r0 0
jmp done ; stdout gone (e.g. reader of a pipe has exited)
jmp readLoop

label readDone
; Connection closed - if we never got past the headers, find out why
load8 r0 inHeaders

skipneq r0 0
jmp done
mov r0 SyscallIdHwDeviceWinc1500SocketGetStatus
load8 r1 slot
load16 r2 sockNum
syscall
shr r0 r0 8

skipneq r0 0
jmp badResponse

skipneq r0 255
jmp dnsFailed
; sign extend 8 bit error code
xor r0 r0 128
sub r0 r0 128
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
load16 r0 status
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
load16 r0 sockNum
mov r1 65535
cmp r1 r0 r1
skipneq r1
ret
load8 r0 fd

skipneq r0 0
jmp cleanupNoFile
call fclose
label cleanupNoFile
mov r0 SyscallIdHwDeviceWinc1500SocketClose
load8 r1 slot
load16 r2 sockNum
syscall
mov r0 sockNum
mov r1 65535
store16 r0 r1
ret
