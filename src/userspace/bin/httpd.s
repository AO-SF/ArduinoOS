require lib/sys/sys.s

requireend lib/std/io/fclose.s
requireend lib/std/io/fget.s
requireend lib/std/io/fopen.s
requireend lib/std/int32/int32add.s
requireend lib/std/int32/int32set.s
requireend lib/std/io/fput.s
requireend lib/std/io/fputdec.s
requireend lib/std/mem/memcmp.s
requireend lib/std/net/netdevpath.s
requireend lib/std/proc/exit.s
requireend lib/std/proc/runpath.s
requireend lib/std/proc/waitpid.s
requireend lib/std/str/strcat.s
requireend lib/std/str/strcpy.s
requireend lib/std/str/strlen.s
requireend lib/std/str/strrchr.s
requireend lib/std/str/strtoint.s

; httpd slot dir [port] - serves files from dir over HTTP (port 80 by default) using the ATWINC1500 WiFi module in the given HW device slot, one request at a time
; Requests for /cgi-bin/NAME?ARG1&ARG2 run the program or script dir/cgi-bin/NAME with those arguments, sending its output as plain text

const LineMax 80
const FullPathMax 128 ; dir plus the path from the request line, plus index.html (or, for CGI, the query string's arguments) - kept small (as are the other buffers), as running a CGI program forks this process, and process memory lives in /tmp's 2.5 KB
const BufSize 48

db usageStr 'usage: httpd slot dir [port]\n',0
db noDeviceStr 'no WiFi module registered in that slot (see hwreg)\n',0
db listenFailedStr 'could not listen (check the network is joined, see wifi)\n',0
db listeningStr 'listening on port ',0
db listenerClosedStr 'stopped listening (network lost?)\n',0
db devPathStr '/dev/tcp',0
db getStr 'GET ',0
db indexStr 'index.html',0
db cgiPrefixStr '/cgi-bin/',0
; Content types by extension (anything else is sent as text/plain)
db typeTable '.html',0,'text/html',0,'.htm',0,'text/html',0,'.css',0,'text/css',0,'.js',0,'text/javascript',0,'.csv',0,'text/csv',0,'.svg',0,'image/svg+xml',0,0
db response200Str 'HTTP/1.0 200 OK\r\nConnection: close\r\nContent-Type: ',0
db typePlainStr 'text/plain',0
db headerEndStr '\r\n\r\n',0
db response400Str 'HTTP/1.0 400 Bad Request\r\nConnection: close\r\nContent-Type: text/plain\r\n\r\nbad request\n',0
db response404Str 'HTTP/1.0 404 Not Found\r\nConnection: close\r\nContent-Type: text/plain\r\n\r\nnot found\n',0
db log200Str ' 200\n',0
db log400Str 'bad request\n',0
db log404Str ' 404\n',0
db logCgiFailedStr ' could not run\n',0

ab slot 1
aw dirPtr 1
aw port 1
aw listenNum 1 ; 65535 if not listening
ab listenFd 1
ab connNum 1 ; 255 if no connection
ab connFd 1
ab fileFd 1
aw fileOffset 2 ; 32 bit
aw queryPtr 1 ; query string (after '?') in line, or 0 if none
ab line LineMax
ab fullPath FullPathMax
ab devPath 12
ab buf BufSize

; Register handlers for ctrl+c (interrupt) and kill (suicide) which close the sockets before exiting
; (handlers must be within the first 256 bytes of the program, so this is done first)
mov r0 listenNum
mov r1 65535
store16 r0 r1
mov r0 connNum
mov r1 255
store8 r0 r1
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
jmp exitClose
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

; Grab dir
mov r0 SyscallIdArgvN
mov r1 2
syscall
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 dirPtr
store16 r1 r0

; Grab optional port (default 80)
mov r1 port
mov r0 80
store16 r1 r0
mov r0 SyscallIdArgvN
mov r1 3
syscall
cmp r1 r0 r0
skipneqz r1
jmp portDone
call strtoint
cmp r1 r0 r0
skipneqz r1
jmp usage
mov r1 port
store16 r1 r0
label portDone

; Listen, and open the listening socket's file (reading it gives accepted connections)
mov r0 SyscallIdHwDeviceWinc1500TcpListen
mov r1 slot
load8 r1 r1
mov r2 port
load16 r2 r2
syscall
mov r1 listenNum
store16 r1 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp listenFailed
mov r0 devPath
mov r1 devPathStr
mov r2 listenNum
load16 r2 r2
call netdevpath
mov r0 devPath
mov r1 FdModeRO
call fopen
mov r1 listenFd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp listenFailed

mov r0 listeningStr
call puts0
mov r0 port
load16 r0 r0
call putdec
mov r0 '\n'
call putc0

; Wait for a connection (read gives its device number)
label acceptLoop
mov r0 SyscallIdRead
mov r1 listenFd
load8 r1 r1
mov r2 0
mov r3 buf
mov r4 1
syscall
cmp r0 r0 r0
skipneqz r0
jmp listenerClosed
mov r0 buf
load8 r0 r0
mov r1 connNum
store8 r1 r0

; Open connection's file
mov r2 r0
mov r0 devPath
mov r1 devPathStr
call netdevpath
mov r0 devPath
mov r1 FdModeRW
call fopen
mov r1 connFd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp connDone

; Read request line (e.g. 'GET /index.html HTTP/1.1')
mov r0 connFd
load8 r0 r0
mov r1 0
mov r2 line
mov r3 LineMax
call fgets
cmp r1 r0 r0
skipneqz r1
jmp connDone
; Only GET is supported
mov r0 line
mov r1 getStr
mov r2 4
call memcmp
cmp r0 r0 r0
skipeqz r0
jmp badRequest
; Terminate path at the first space, '?', CR or newline (and the query string after any '?' likewise)
mov r0 queryPtr
mov r1 0
store16 r0 r1
mov r0 line
inc4 r0
label pathEndLoop
load8 r1 r0
mov r2 ' '
cmp r2 r1 r2
skipneq r2
jmp pathEndFound
mov r2 '?'
cmp r2 r1 r2
skipneq r2
jmp pathQuery
mov r2 '\r'
cmp r2 r1 r2
skipneq r2
jmp pathEndFound
mov r2 '\n'
cmp r2 r1 r2
skipneq r2
jmp pathEndFound
cmp r2 r1 r1
skipneqz r2
jmp pathEndFound
inc r0
jmp pathEndLoop
label pathEndFound
mov r1 0
store8 r0 r1
jmp pathTerminated
; Query string - only letters, digits and - . _ , : are allowed in its arguments (separated by '&'), as they may end up in shell command lines
label pathQuery
mov r1 0
store8 r0 r1
inc r0
mov r1 queryPtr
store16 r1 r0
label queryEndLoop
load8 r1 r0
mov r2 ' '
cmp r2 r1 r2
skipneq r2
jmp queryEndFound
mov r2 '\r'
cmp r2 r1 r2
skipneq r2
jmp queryEndFound
mov r2 '\n'
cmp r2 r1 r2
skipneq r2
jmp queryEndFound
cmp r2 r1 r1
skipneqz r2
jmp queryEndFound
push16 r0
mov r0 r1
call queryCharAllowed
cmp r1 r0 r0
pop16 r0
skipneqz r1
jmp badRequest
inc r0
jmp queryEndLoop
label queryEndFound
mov r1 0
store8 r0 r1
label pathTerminated
; Path must start with '/' and not contain '..' (which could escape dir)
mov r0 line
inc4 r0
load8 r1 r0
mov r2 '/'
cmp r2 r1 r2
skipeq r2
jmp badRequest
label dotDotLoop
load8 r1 r0
cmp r2 r1 r1
skipneqz r2
jmp dotDotDone
inc r0
mov r2 '.'
cmp r2 r1 r2
skipeq r2
jmp dotDotLoop
load8 r1 r0
mov r2 '.'
cmp r2 r1 r2
skipneq r2
jmp badRequest
jmp dotDotLoop
label dotDotDone

; Skip remaining request headers (until a blank line, or end of file)
label headerLoop
mov r0 connFd
load8 r0 r0
mov r1 0
mov r2 fullPath ; (used as a scratch buffer)
mov r3 LineMax
call fgets
cmp r1 r0 r0
skipneqz r1
jmp headersDone
mov r0 fullPath
load8 r0 r0
mov r1 '\r'
cmp r1 r0 r1
skipneq r1
jmp headersDone
mov r1 '\n'
cmp r1 r0 r1
skipneq r1
jmp headersDone
jmp headerLoop
label headersDone

; Check the full path will fit (dir, the path, and index.html plus the terminator)
mov r0 dirPtr
load16 r0 r0
call strlen
push16 r0
mov r0 line
inc4 r0
call strlen
pop16 r1
add r0 r0 r1
mov r1 11
add r0 r0 r1
mov r1 FullPathMax
cmp r1 r0 r1
skipgt r1
jmp fullPathFits
jmp badRequest
label fullPathFits

; Build full path: dir then the path, adding index.html if it ends in '/'
mov r0 fullPath
mov r1 dirPtr
load16 r1 r1
call strcpy
mov r0 fullPath
mov r1 line
inc4 r1
call strcat
mov r0 fullPath
call strlen
mov r1 fullPath
add r0 r0 r1
dec r0
load8 r0 r0
mov r1 '/'
cmp r1 r0 r1
skipeq r1
jmp fullPathDone
mov r0 fullPath
mov r1 indexStr
call strcat
label fullPathDone

; CGI?
mov r0 line
inc4 r0
mov r1 cgiPrefixStr
mov r2 9
call memcmp
cmp r0 r0 r0
skipneqz r0
jmp runCgi

; Open file
mov r0 fullPath
mov r1 FdModeRO
call fopen
mov r1 fileFd
store8 r1 r0
cmp r1 r0 r0
skipneqz r1
jmp notFound

; Send headers, with content type based on the extension
mov r0 response200Str
call connPuts
mov r0 fullPath
mov r1 '.'
call strrchr
mov r4 r0
cmp r0 r4 r4
skipneqz r0
jmp typeDefault
mov r3 typeTable
label typeLoop
load8 r0 r3
cmp r0 r0 r0
skipneqz r0
jmp typeDefault
push16 r3
push16 r4
mov r0 r4
mov r1 r3
call strequal
pop16 r4
pop16 r3
label typeSkipExt
load8 r1 r3
inc r3
cmp r1 r1 r1
skipeqz r1
jmp typeSkipExt
cmp r0 r0 r0
skipeqz r0
jmp typeFound
label typeSkipType
load8 r1 r3
inc r3
cmp r1 r1 r1
skipeqz r1
jmp typeSkipType
jmp typeLoop
label typeFound
mov r0 r3
jmp sendType
label typeDefault
mov r0 typePlainStr
label sendType
call connPuts
mov r0 headerEndStr
call connPuts

; Send file
mov r0 fileOffset
mov r1 0
call int32set16
label sendLoop
mov r0 SyscallIdRead32
mov r1 fileFd
load8 r1 r1
mov r2 fileOffset
mov r3 buf
mov r4 BufSize
syscall
cmp r1 r0 r0
skipneqz r1
jmp sendDone
push16 r0
mov r1 r0
mov r0 fileOffset
call int32add16
pop16 r4
mov r0 SyscallIdWrite
mov r1 connFd
load8 r1 r1
mov r2 0
mov r3 buf
push16 r4
syscall
pop16 r4
cmp r1 r0 r4
skipneq r1
jmp sendLoop ; whole buffer written - otherwise connection lost
label sendDone
mov r0 fileFd
load8 r0 r0
call fclose
mov r0 line
inc4 r0
call puts0
mov r0 log200Str
call puts0
jmp connDone

; Run CGI program: fullPath followed by the query's arguments make up its argv
label runCgi
mov r0 SyscallIdFileExists
mov r1 fullPath
syscall
cmp r0 r0 r0
skipneqz r0
jmp notFound
; Check the arguments fit after the path
mov r0 fullPath
call strlen
inc r0
push16 r0
mov r0 queryPtr
load16 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp cgiNoQuery
call strlen
pop16 r1
push16 r1
add r0 r0 r1
inc r0
mov r1 FullPathMax
cmp r1 r0 r1
skipgt r1
jmp cgiArgsFit
pop16 r0
jmp badRequest
label cgiNoQuery
pop16 r0
mov r4 1 ; argc
jmp cgiArgsDone
label cgiArgsFit
; Copy the query after the path, splitting at each '&'
pop16 r0
mov r1 fullPath
add r0 r0 r1 ; dest
mov r1 queryPtr
load16 r1 r1 ; src
mov r4 2 ; argc
label cgiCopyLoop
load8 r2 r1
inc r1
cmp r3 r2 r2
skipneqz r3
jmp cgiCopyEnd
mov r3 '&'
cmp r3 r2 r3
skipeq r3
jmp cgiCopyChar
mov r2 0 ; '&' ends an argument
inc r4
label cgiCopyChar
store8 r0 r2
inc r0
jmp cgiCopyLoop
label cgiCopyEnd
store8 r0 r2
label cgiArgsDone
push8 r4
; Send headers
mov r0 response200Str
call connPuts
mov r0 typePlainStr
call connPuts
mov r0 headerEndStr
call connPuts
; Run it in a child, with stdout replaced by the connection
mov r0 SyscallIdFork
syscall
mov r1 PidMax
cmp r1 r0 r1
skipneq r1
jmp cgiFailed
cmp r1 r0 r0
skipneqz r1
jmp cgiChild
; Parent - wait for it to finish, then close the connection
pop8 r1
call waitpid
mov r0 line
inc4 r0
call puts0
mov r0 log200Str
call puts0
jmp connDone
label cgiChild
; (open uses the lowest free fd, so closing stdout then opening gives stdout)
mov r0 SyscallIdClose
mov r1 FdStdout
syscall
mov r0 devPath
mov r1 FdModeWO
call fopen
mov r0 connFd
load8 r0 r0
call fclose
mov r0 listenFd
load8 r0 r0
call fclose
pop8 r0 ; argc
mov r1 fullPath
call runpath
mov r0 1 ; exec only returns on failure
call exit
label cgiFailed
pop8 r0
mov r0 line
inc4 r0
call puts0
mov r0 logCgiFailedStr
call puts0
jmp connDone

label notFound
mov r0 response404Str
call connPuts
mov r0 line
inc4 r0
call puts0
mov r0 log404Str
call puts0
jmp connDone

label badRequest
mov r0 response400Str
call connPuts
mov r0 log400Str
call puts0

; Finished with connection - close it and wait for the next
label connDone
call connClose
jmp acceptLoop

label listenerClosed
mov r0 listenerClosedStr
call puts0
jmp exitClose

label listenFailed
mov r0 listenFailedStr
call puts0
label exitClose
call connClose
mov r0 listenNum
load16 r0 r0
mov r1 65535
cmp r1 r0 r1
skipneq r1
jmp exitFailure
mov r0 listenFd
load8 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp exitCloseNoFile
call fclose
label exitCloseNoFile
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 listenNum
load16 r2 r2
syscall
jmp exitFailure

label noDevice
mov r0 noDeviceStr
call puts0
jmp exitFailure

label usage
mov r0 usageStr
call puts0
label exitFailure
mov r0 1
call exit

; connPuts(str=r0) - writes string to the connection
label connPuts
mov r2 r0
mov r0 connFd
load8 r0 r0
mov r1 0
call fputs
ret

; connClose() - closes the current connection (if any)
label connClose
mov r0 connNum
load8 r0 r0
mov r1 255
cmp r1 r0 r1
skipneq r1
ret
mov r0 connFd
load8 r0 r0
cmp r1 r0 r0
skipneqz r1
jmp connCloseNoFile
call fclose
label connCloseNoFile
mov r0 connFd
mov r1 0
store8 r0 r1
mov r0 SyscallIdHwDeviceWinc1500SocketClose
mov r1 slot
load8 r1 r1
mov r2 connNum
load8 r2 r2
syscall
mov r0 connNum
mov r1 255
store8 r0 r1
ret

; r0=queryCharAllowed(c=r0) - returns 1 if c is allowed in a query string (letters, digits, - . _ , : and the & separator), otherwise 0
label queryCharAllowed
mov r1 r0
mov r0 1
mov r2 'a'
cmp r2 r1 r2
skipge r2
jmp queryCharNotLower
mov r2 'z'
cmp r2 r1 r2
skipgt r2
ret
label queryCharNotLower
mov r2 'A'
cmp r2 r1 r2
skipge r2
jmp queryCharNotUpper
mov r2 'Z'
cmp r2 r1 r2
skipgt r2
ret
label queryCharNotUpper
mov r2 '0'
cmp r2 r1 r2
skipge r2
jmp queryCharNotDigit
mov r2 '9'
cmp r2 r1 r2
skipgt r2
ret
label queryCharNotDigit
mov r3 queryCharsStr
label queryCharLoop
load8 r2 r3
cmp r4 r2 r2
skipneqz r4
jmp queryCharNo
cmp r4 r1 r2
skipneq r4
ret
inc r3
jmp queryCharLoop
label queryCharNo
mov r0 0
ret
db queryCharsStr '-._,:&',0

; r0=strequal(a=r0, b=r1) - returns 1 if the strings are equal, otherwise 0
label strequal
mov r2 r0
mov r0 SyscallIdStrCmp
syscall
cmp r1 r0 r0
mov r0 0
skipneqz r1
mov r0 1
ret
