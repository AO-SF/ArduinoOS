# CLAUDE.md

Guidance for working in this repository. Read this before changing code.

## What this project is

ArduinoOS is a small Unix-like operating system for the **Arduino Mega 2560** (8 KB RAM, 4 KB EEPROM, 256 KB flash), which can also be built and run on a normal PC for development.

The kernel does not run native code. User programs are written in a custom assembly language, assembled to a compact **16-bit bytecode**, and interpreted by the kernel's VM (`src/kernel/procman.c`). The kernel provides preemptive multitasking, a virtual filesystem with mountable volumes and device files, pipes, signals and hardware drivers (SD card, keypad, DHT22, ATWINC1500 WiFi module, GPIO pins).

There is no C library for userspace and no compiler in this repo (a separate compiler lives at <https://github.com/AO-SF/AOSCompiler>). Everything in `/bin`, `/usr/bin` etc. is assembly from `src/userspace/bin/*.s`.

## Layout

```
Makefile              top-level: `make pc`, `make arduino`, `make upload`, `make test`, `make clean`
builder               bash script: assembles userspace, builds the read-only volumes and the EEPROM image
builderprogmem        bash script (called by builder): generates tmp/progmemdata/commonprogmem.h
src/kernel/           the kernel (C, gnu11). Built for PC (clang) or AVR (avr-gcc, -DARDUINO)
src/tools/            host tools: assembler, disassembler, emulator, minifsbuilder, diskcreator
src/userspace/bin/    all userspace programs (*.s) and the assembly library (lib/)
src/userspace/man/    man pages, by section (1 = commands, 2 = syscalls, 3 = library, 6 = games, 7 = misc); `builtin` lists the few built into flash on the Arduino. Section 1 is too big for one 32 KB MiniFs volume, so `builder` puts pages n-z in `/usr/man/1b`, which `man` also searches
src/userspace/home/   files intended for the user's home directory
src/userspace/usrgames/ data files for games (e.g. sokoban levels)
packages/             optional extra programs, each a directory with an `install` script run by builder (see packages/README; none are in the repo now, but local-only ones can be listed in .git/info/exclude)
tests/                regression tests (see Testing)
images/               diagrams used by README and the wiki
```

Generated (git-ignored): `bin/` (tools and kernel), `tmp/` (mockup filesystem + generated progmem headers), `eeprom` (EEPROM image), `extras/` (every man page, to copy onto an SD card - `man` looks in `/media/sd/extras/man` for pages not built in), `kernel.log`.

## Building and running

- `make pc` - builds tools, runs `builder`, then the PC kernel at `bin/kernel`.
- `make arduino` - same but cross-compiles the kernel with avr-gcc and produces `bin/kernel.hex`. `make upload` flashes it (and the `eeprom` image) via avrdude on `/dev/ttyACM0`.
- Run the PC kernel **from the repo root** (it opens `./eeprom` and writes `./kernel.log`): `./bin/kernel`. Useful options: `--Winfo` (verbose log), `--profile`, `--mountfile /media/x hostfile` (expose a host file read-only inside the VM - handy for running a freshly assembled test binary; `--mountfilerw` is the same but writable), `--noecho` (don't echo terminal input; used by the tests), `--fast` (skip the 10 ms minimum tick time, `kernelTickMinTimeMs`, so CPU-bound programs run flat out - but uses a whole host core even when idle).
- The kernel's build always needs `builder` to have run first because it `#include`s the generated `tmp/progmemdata/*.h`.
- The top-level Makefile runs `make clean` in `src/kernel` between tool and kernel builds because both share object file names; don't remove that.

## Architecture

### The VM (`bytecode.h/.c`, `procman.c`)
- 8 registers r0-r7, all 16 bit. r5 is a scratch register used by the assembler (e.g. for `call`), r6 is the stack pointer, r7 the instruction pointer.
- Instructions are 1, 2 or 3 bytes; the top bits of the first byte give the length (see `bytecodeInstructionParseLength`). Groups: memory (load8/store8/set4), ALU (add, cmp, skip, push/pop/call via "extra" ops...), misc (syscall, set8, set16, nop, debug...).
- Comparison is done with `cmp` (which sets a bitmask in the destination register) followed by `skipXX` (which skips the next N instructions if a bit is set). `cmp` is unsigned; `cmps` (ALU type 14, `BytecodeInstructionAluTypeCmpSigned`) sets the same bits comparing as signed values. 3 byte instructions 0xC8-0xCB are 'ALU immediate' (an ALU op whose operand B is an 8 bit constant, e.g. `and r1 r0 0x77`) and 0xCC-0xCF absolute load8/load16/store8/store16 (e.g. `load16 r0 counter`, for RAM addresses 0x8000-0x9FFF, `BytecodeAbsAddrMax`) - both save a `mov` into a scratch register. The only spare encodings left are ALU type 15 and the 1 byte 0xC5-0xC7.
- **Process address space (64 KB)**: `0x0000-0x7FFF` is read-only and maps directly onto the executable file ("progmem"); `0x8000` upwards is RAM, which grows on demand as it is written; the top 1 KB (`0xFC00-0xFFFF`, `ProcManEnvVarsVirtualOffset`) is mapped to the env-var area holding argv, pwd and PATH strings. See `images/ArdOsBytecodeMemoryLayoutV2.png`.
- Exec limits: each argument, and the PATH and pwd env vars, must fit in `KernelFsPathMax` bytes and argv+pwd+PATH together in 255 bytes (`ProcManEnvVarDataLenMax`, since `envVarDataLen` is 8 bits); otherwise exec fails and returns to the caller.
- `/etc/startup` (from `src/userspace/bin/startup.sh`, in the 1 KB EEPROM `/etc` volume) is kept short so lines can be appended with `echo ... >> /etc/startup` - e.g. `sdmount` (a script in `/usr/bin`) and `sh /media/sd/extras/datalog.sh NETWORK PASSWORD`. `sh SCRIPT ARGS...` runs one script, replacing `$1`-`$9` in each line with its arguments, then exits. The script's last command (unless in the background or piped) is exec'd in place of the shell, saving a process (httpd's CGI scripts need this to fit in /tmp).
- Executables start with the magic bytes `//` (which also decode as a harmless instruction). Files starting with `#!` are run via the named interpreter (e.g. `#!/bin/sh`), which receives the script's absolute path as argv[1] followed by the original arguments.

### Processes (`procman.c`)
- Up to `ProcManPidMax` (16) processes. PID 0 is always `/bin/init` (fork relies on 0 meaning "child").
- **Process state lives in files, not kernel RAM**: each process has one file, `/tmp/procN`, holding `ProcManProcessProcData` (registers, fd table, signal handlers...), then the env-var area, then the process's RAM (only the RAM part grows; `ProcManProcFileEnvOffset` is where the env vars start). `/tmp` is a MiniFs volume stored in `kernelRamData` (`KernelRamSize`, 2.5 KB) and exposed as `/dev/ram`. Reads of a process's read-only half (instruction fetches through a 32 byte prefetch buffer, and data loads) are copied straight from flash when the executable is in a built-in volume (`kernelFsFileGetFlash`, cached per executable fd by `procManProgmemFlashGet`; ~20x faster on the Arduino than going through MiniFs). Every VM RAM load/store is a filesystem read/write - except that when the proc file is stored contiguously in RAM (`/tmp` backed by `/dev/ram`, the usual case) procman accesses it directly via `kernelFsFileGetDirect`, caching the region until `kernelFsLayoutGeneration` changes (any file create/delete/resize or device change). If `/tmp` is remounted elsewhere (e.g. `remount customminifs /dev/eeprom /tmp`) it falls back to the normal file functions. Device functors return false for `KernelFsDeviceFunctorTypeBlockGetDirect` unless they really are plain RAM.
- Each scheduler tick loads a process's proc data, runs up to `procManProcessInstructionsPerTick` (160) instructions (`procManProcessRunInstructions`), then stores it back. That loop is the hot path: instructions are fetched straight from flash when possible, and `procManProcessExecInstructionFast` (inlined) runs the common cases - ALU ops (including the immediate forms), set4/8/16, and loads/stores (including absolute ones)/push/pop/call within RAM that already exists, through a pointer cached for the tick - without any function calls; anything else (syscalls, div, RAM growth, the env var area, executables not in flash...) falls back to `procManProcessExecInstruction`, after which the cached RAM pointer is dropped as it may have moved. Keep both paths in step when changing an instruction's behaviour (`make test` and the chess engine's perft exercise them), and measure speed in simavr rather than guessing - small changes to the loop easily push its locals out of registers. While a process is running, its *in-memory* `procData` is the truth and the file is stale - any code that reads the proc file for the currently running process (e.g. via `procManProcessLoadProcData*`) must take that into account.
- Blocking syscalls (read/write/readline on a character device, waitpid) put the process into a waiting state; the tick loop retries them. `fgets`/`fgets32` are thin wrappers around the `readline` syscall, which reads a whole line per syscall (block reads for files, byte at a time in C for character devices, waiting part way through a line with its progress in `stateData.waitingReadLine.done`) - prefer it over `fgetc` loops, as each VM syscall is expensive. A write which fills a character device part way through waits too, with its progress in `stateData.waitingWrite.written`, so writes always complete (otherwise e.g. lines written into a pipe were cut short). If a resumed syscall has to wait again, the tick returns without running any instructions.
- Signals are only marked as pending by `procManProcessSendSignal` (bits in `ProcManProcess`); they are delivered at the start of the target's next tick, interrupting any blocking syscall if a handler is registered. This keeps it safe to signal the currently running process.
- Fds: each process has local fds 1-8 mapping to global kernel fds (`KernelFsFd`, max 64). 0 is invalid in both. Programs generally do not track an offset for stdout, so for the shell's `>`/`>>` redirection a local fd can be opened in append mode (`ProcManOpenModeAppendFlag`, a bit in `appendFds`), which makes every write go through `kernelFsFileAppend` (grow then write at the old end).

### Syscalls
- ABI: syscall id in r0, arguments in r1-r4, result in r0. Ids are `(group<<8)|n` - see the `BytecodeSyscallId` enum in `bytecode.h` and the matching constants in `src/userspace/bin/lib/sys/syscall.s`. **Keep these two in sync** (and the emulator in `src/tools/emulator/emulator.c`).
- A syscall handler returning `false` kills the process. Reserve that for genuinely bad state (e.g. the process passed a pointer it cannot access); for bad arguments prefer returning an error value in r0.

### Filesystem (`kernelfs.c`, `minifs.c`, `fat.c`, `kernelmount.c`)
- A flat table of **device files** (`KernelFsDevicesMax`): directories, character devices and block devices. Block devices have a format: MiniFs (a directory of files), flat file, or FAT.
- **MiniFs** is the project's own tiny filesystem: no sub-directories, files allocated in 128-byte blocks (`MINIFSFACTOR`), max 32 KB volume. Used for all the built-in read-only volumes (stored in flash), `/etc` (EEPROM), `/home` (EEPROM, mounted from `/dev/eeprom` by `/etc/startup`) and `/tmp`.
- **FAT** (`fat.c`): FAT12/FAT16 only (FAT32 is refused at mount). Read-write: files and directories can be created (8.3 names only, as long-name entries are not written; `fatDirCreate`/`kernelFsDirectoryCreate`, the `mkdir` syscall), written within their size, resized (which allocates/frees clusters and updates every FAT copy) and deleted. Unlike MiniFs it has sub-directories, so kernelfs looks FAT paths up with `kernelFsGetFatDeviceFromPath` rather than splitting into dirname/basename. A `Fat` struct is mounted (BPB read) for every operation, like MiniFs, but kernelfs keeps the last result (`kernelFsFatMountFast`, until `kernelFsLayoutGeneration` changes), `fat.c` caches the last path lookup (cleared by `fatLookupCacheInvalidate` on any layout change other than an fd being opened, and when entries are created or deleted) and `kernelmount.c` the last partition's offset - otherwise every small read of a file on an SD card re-read the boot sector, partition table and each directory, evicting the block it wanted from the reader's one block cache.
- `kernelmount.c` implements the `mount` syscall: mounting a file as MiniFs, flat file, FAT, an MBR partition, or a circular buffer (character device - this is how pipes work: `/tmp/pipeN` backing file mounted at `/dev/pipeN`).
- Paths are always absolute and normalised inside the kernel. Max path length is `KernelFsPathMax` (64 bytes including the terminator; `PathMax` in userspace). File syscalls read user paths with `procManProcessMemoryReadPathAbs`, which resolves relative paths against the process's pwd (and `openat` against an open directory's path), so userspace does not need to build absolute paths. A path that does not fit is replaced by the empty string (always invalid) so the syscall fails - never truncated.
- The read-only volumes are generated at build time: `builder` assembles programs into `tmp/mockups/*`, `aosf-minifsbuilder` turns each into a C header in `tmp/progmemdata/`, and `builderprogmem` writes `commonprogmem.h` which `kernelBoot` uses to mount them. To add a new volume, add a line to `builder`; no kernel changes are needed. `make arduino` runs `./builder arduino`, which skips the `/lib` volumes.

### Strings (`kstr.h`)
- `KStr` is a tagged string that can live in flash (Arduino `PROGMEM`), a static buffer, the heap, or be an offset into another KStr. On PC `kstrP` simply points at the string literal (stored as a static KStr), and its argument must be a literal on both platforms.
- All log format strings must be wrapped in `kstrP("...")` so they live in flash on the Arduino. `kernelLog` frees the KStr it is given.
- Spare bits in a KStr are used by kernelfs to store an fd's mode and reference count.

### Other modules
`tty.c` (serial terminal at `SERIALBAUD` (115200, in `src/kernel/Makefile`), line buffering, ctrl+c; raw mode - an ioctl, `cursesSetRaw` - passes every byte straight through for full-screen programs, sends ctrl+c's interrupt only to the process which turned it on, and is turned off when that process exits), `ktime.c` (monotonic/real time), `hwdevice.c` + `sd.c` + `winc.c` + `spi.c` + `pins.c` (hardware; an SD card reader can be given its own bus - CS, DI, DO and CLK pins, bit-banged by `sdSpiTransfer` - as common reader modules never release MISO, which stops other SPI devices such as the WiFi module working; CS pins idle high; `hwreg` registers a device type in one of 4 slots with the pins it uses - pin numbers are the kernel's own port-based numbers from `pins.h` (e.g. D22 is 0), but commands taking pins accept Arduino names like D22 or A2 via `lib/pin/strtopin.s`, whose tables (`lib/pin/pinnames.s`) `tests/checkpintable` checks against `pins.h`; `winc.c` is the start of an ATWINC1500 WiFi driver, which so far resets the module, sets up its SPI protocol with CRCs turned off, checks the chip id, starts the module's firmware, and joins networks via the module's message protocol ('HIF': messages are written straight into buffers in the module rather than built in RAM, and replies are handled from hwDeviceTick when the module pulls its interrupt pin low) - it claims to be Microchip's host driver 19.5.2, whose protocol it follows; tested on hardware with firmware 19.5.2; `wifi` is the userspace command. TCP connections, UDP sockets and listening sockets (`wincSocketOpen`, `wincTcpListen`; 4 in total per module, each storing the module's own id for it - TCP 0-6, UDP 7-10 - as the module picks the ids of accepted connections) are character devices /dev/tcpN and /dev/udpN (reading a listener's file gives the number of each accepted connection; writes wait while `WincSendsPendingMax` sends are unanswered, so the module's buffers are not exhausted); received data is left in the module's memory, holding the message (`rxHeldSocket`, which stops the module sending any other) until it has been read through a 16 byte cache, so no receive buffer is needed - `tcp`, `udp`, `httpget`, `httpd` (web server, which can run CGI scripts from `DIR/cgi-bin`) and `telnetd` (remote shell) are the userspace commands (in their own volume, `/usr/net`, as `/usr/bin` reached MiniFs's 32 KB limit), building device paths with `lib/std/net/netdevpath.s`. The driver asks for the signal strength (RSSI) every 5 s while online. Pings use the module's own ICMP ping (`wincPingStart`, the `ping` command). Note that load16/store16 are big endian, so 16 bit values a syscall writes into user memory must be too. The module also reports the time from its SNTP client once online, which sets the kernel's real time via `ktimeSetRealMs`), `log.c` (kernel log - stdout on Arduino, `kernel.log` on PC), `ptable.c` (MBR partition tables), `circbuf.c` (byte ring buffer for tty).

## Constraints and gotchas

- **RAM is the scarcest resource on the Arduino.** Static RAM is ~5.8 KB of 8 KB (including the 129 byte terminal input buffer, `ttyCircBufSize`, sized so lines of up to 127 characters can be typed) (`make arduino` prints it), leaving ~1 KB between heap and stack on a busy system. Avoid new global buffers and large stack locals. The deepest call chain is exec'ing (or reading) a file on a FAT partition of an SD card - scheduler tick, syscall, exec, file read, FAT lookup, then a file read on the partition and again on the card - which overflowed into the heap on hardware: so exec is handled outside `procManProcessExecSyscall` (a ~250 byte frame), `kernelLog` checks the level before calling `kernelLogV`, and buffers on that path are in scratch buffers or non-inlined helpers. The log's `frNNNN` column is the free RAM between heap and stack when logging (65xxx means they collided); `-fstack-usage` (with `-flto -flto-partition=one -save-temps` for the real frames) shows each function's frame. Reuse the procman scratch buffers (`procManScratchBufPath0-2`, `procManScratchBuf256`) where possible - but they are not re-entrant, so check no callee uses the same one.
- **Flash**: the kernel plus the built-in read-only volumes (programs and man pages) use ~212 KB of the 248 KB usable (256 KB minus the 8 KB bootloader). Only the man pages listed in `src/userspace/man/builtin` are built in on the Arduino (`builder arduino` removes the rest, ~33 KB); they all go in the `extras/` folder for the SD card. Running programs from the SD card would be very slow (every instruction fetch would be a file read, through the SD reader's one block cache), so programs stay in flash. The `/lib` volumes (assembly library sources, ~69 KB) are only built for the PC (`builder arduino` leaves them out), as nothing inside the OS can use them. The kernel is built without `-mcall-prologues`, which makes it ~11% faster for ~3.4 KB more flash.
- `assert` is compiled out on the Arduino (`-DNDEBUG`) but active on PC. Never use an assert to validate anything a user program controls - validate and fail gracefully instead.
- On AVR `int`/`unsigned` are 16 bits and pointers are 16 bits; use `uint32_t` explicitly for anything that may exceed 65535. `uint16_t + uint16_t` can wrap on AVR but not on PC.
- Flash strings: use `kstrP`, `PROGMEM`, `pgm_read_*` - plain string literals cost RAM on AVR.
- Kernel code must never trust userspace pointers or lengths: go through `procManProcessMemoryRead*/Write*`, which bounds-check against the process's address space.
- Only `make pc` can be built without an AVR toolchain. When changing anything AVR-specific, say so if you could not compile it.

## Code style

- C (gnu11), tabs for indentation, `camelCase` with a module prefix for functions (`kernelFsFileOpen`, `procManProcessKill`, `miniFsFileRead`) and `PascalCase` for types and constants/macros (`KernelFsFd`, `ProcManPidMax`).
- Each module has a header with the public API; private functions are prototyped at the top of the .c file under a "Private prototypes" banner.
- Use `STATICASSERT` for compile-time checks.
- Commit messages are short, past tense, capitalised: "Added X", "Fixed bug in Y where Z".
- Assembly: `require` pulls a file in at that point, `requireend` appends it at the end (use for library functions). `db`/`dw` define read-only data (strings support the escapes `\n \t \r \0 \\`; items can also be numbers, including negative and 0x hex, or symbols such as labels - `mov` and `const` take 0x hex too; a line holds at most 1 KB, and consecutive lines are laid out one after another, so long tables can be split over several), `ab`/`aw` reserve RAM, `const` defines a constant, `label` marks a jump target.

## Testing

`make test` (after `make pc`) builds a separate sanitizer-instrumented kernel (ASan + UBSan) into `tmp/tests/` and runs every case in `tests/cases/`:

- `NAME.in` - lines typed into the shell (`shutdown` is appended automatically). A line `#wait N` pauses for N seconds instead of being typed.
- `NAME.s` - optional test program, assembled with `-Isrc/userspace/bin` and mounted at `/media/t`.
- `NAME.bin` - optional raw file to mount at `/media/t` instead of a program (`NAME.rwbin` to mount it writable, e.g. a FAT image for write tests; the case gets its own copy). If there is also a `NAME.s`, the `.rwbin` is mounted at `/media/d` instead.
- `NAME.expected` - expected terminal output (input is not echoed).

A case fails if the output differs, the kernel crashes, a sanitizer reports an error (including memory leaks), or it times out. To create the expected output for a new case, run `tests/run --update NAME` and **check the result by hand** before committing it. Add a test for every bug fix.

`make test` also runs `tests/checkpintable` (see above), `tests/checkscriptlines` (no line of a built-in shell script may exceed the 127 characters sh accepts - comments included) and `tests/checklogformats`, which checks every `kernelLog`/`kernelFatalError` call's arguments against its `kstrP` format string (with clang, and with avr-gcc if installed, where `int` is 16 bits - use `PRIu32` etc. for 32-bit values). On the Arduino formats are handled by `vfprintf_PF` (`avrlib.c`), which supports only `u i d x X c s p %` with an optional `0` flag, single-digit width and `l` (plus `llu`).

Arduino-only behaviour (timers, EEPROM, SPI, interrupts) cannot be tested this way.

## Documentation to keep up to date

When behaviour changes, update the matching docs in the same commit: the man pages in `src/userspace/man/` (section 2 for syscalls), the README, comments next to the code, and this file. The project wiki (<https://github.com/AO-SF/ArduinoOS/wiki>) is outside this repo - mention in your summary if it probably needs updating.
