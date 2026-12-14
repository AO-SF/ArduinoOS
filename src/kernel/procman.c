#include <assert.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef ARDUINO
#include <alloca.h>
#include <avr/pgmspace.h>
#else
#include <libgen.h>
#include <unistd.h>
#endif

#include "hwdevice.h"
#include "winc.h"
#include "kernel.h"
#include "kernelmount.h"
#include "ktime.h"
#include "log.h"
#include "pins.h"
#include "procman.h"
#include "profile.h"
#include "spi.h"
#include "tty.h"
#include "util.h"

#define procManProcessInstructionCounterMax (65500u) // largest 16 bit unsigned number, less a small safety margin
#define procManProcessInstructionsPerTick 160 // generally a higher value causes faster execution, but decreased responsiveness if many processes running
#define procManTicksPerInstructionCounterReset (procManProcessInstructionCounterMax/procManProcessInstructionsPerTick)

#define ProcManSignalHandlerInvalid 0

#define ProcManArgLenMax 64
#define ProcManEnvVarPathMax 128
#define ProcManPipeSize 128
#define ProcManMaxPipes 64

#define ProcManEnvVarsVirtualOffset ((BytecodeWord)64512u) // =63k - we map things like argv in to last 1kb of process memory
#define ProcManEnvVarDataLenMax UINT8_MAX // argv, pwd and path strings combined (envVarDataLen is stored in 8 bits)

typedef enum {
	ProcManProcessStateUnused,
	ProcManProcessStateActive,
	ProcManProcessStateWaitingWaitpid,
	ProcManProcessStateWaitingRead,
	ProcManProcessStateWaitingRead32,
	ProcManProcessStateWaitingWrite,
	ProcManProcessStateWaitingWrite32,
	ProcManProcessStateWaitingReadLine,
	ProcManProcessStateExiting,
	ProcManProcessStateExited, // as unused (the pid is free), but holding the exit status for a waitpid made after the process died (e.g. by a shell, after a short command has already exited)
	ProcManProcessStateNB,
} ProcManProcessState;

#define ARGVMAX 255 // this is due to using 8 bits for argc

// Each process has a single file in /tmp, /tmp/procN, laid out as:
// [ProcManProcessProcData][env var data (argv, pwd, path), envVarDataLen bytes][general RAM, ramLen bytes]
// Only the RAM part grows, so the fixed size proc data can always live at the start.
// (This used to be two files, /tmp/procN and /tmp/ramN, but each MiniFs file is padded to 128 bytes so one file saves space.)
struct ProcManProcessProcData {
	// Process data
	BytecodeWord regs[BytecodeRegisterNB];
	uint8_t signalHandlers[BytecodeSignalIdNB]; // pointers to functions to run on signals (restricted to first 256 bytes)
	uint16_t ramLen;
	uint8_t envVarDataLen;
	// this table stores the actual 'global' fds in use by the process (the fds the process sees in userspace are actually the indexes into this table)
	// as localfd=0 is invalid we need one less entry than it would seem
	KernelFsFd fds[ProcManMaxFds-1];
	uint8_t appendFds; // bit localFd-1 is set if that fd was opened with ProcManOpenModeAppendFlag

	uint8_t argc; // argument count (argv is stored with pwd and path in 'pre-space' in ram file)

	// The following fields are pointers into the the process memory space.
	uint16_t pwd; // set to '/' when init is called
	uint16_t path; // set to '/usr/games:/usr/bin:/usr/net:/bin:' when init is called
};
#define ProcManProcFileEnvOffset ((KernelFsFileOffset)sizeof(ProcManProcessProcData)) // offset of env var data within the /tmp/procN file

typedef struct {
	uint64_t pid:8;
	uint64_t timeoutTime:48; // set to 0 if infinite. note: we take the lowest 48 bits of the time, which is zero for the first ~8900 years after the system is booted
} ProcManProcessStateWaitingWaitpidData;

typedef struct {
	KernelFsFd globalFd;
} ProcManProcessStateWaitingReadData;

typedef struct {
	KernelFsFd globalFd;
} ProcManProcessStateWaitingRead32Data;

typedef struct {
	KernelFsFd globalFd;
	uint16_t done; // bytes read so far - the readline syscall waits part way through a line on character devices until it has a whole line
} ProcManProcessStateWaitingReadLineData;

typedef struct {
	KernelFsFd globalFd;
	uint16_t written; // bytes written so far - writes to character devices (e.g. pipes) wait for space until everything has been written
} ProcManProcessStateWaitingWriteData; // used for both write and write32

typedef struct {
	uint16_t status;
} ProcManProcessStateExitedData;

typedef struct {
	uint16_t instructionCounter; // reset regularly
	KernelFsFd progmemFd, procFd;
	uint8_t state:4; // ProcManProcessState
	uint8_t pendingSignals:4; // bitmask of signals sent to this process but not yet delivered (see procManProcessSendSignal)
	union {
		ProcManProcessStateWaitingWaitpidData waitingWaitpid;
		ProcManProcessStateWaitingReadData waitingRead;
		ProcManProcessStateWaitingRead32Data waitingRead32;
		ProcManProcessStateWaitingWriteData waitingWrite; // also used by ProcManProcessStateWaitingWrite32
		ProcManProcessStateWaitingReadLineData waitingReadLine;
		ProcManProcessStateExitedData exited;
	} stateData;
#ifndef ARDUINO
	ProfileCounter profilingCounts[BytecodeMemoryProgmemSize];
#endif
} ProcManProcess;
STATICASSERT(ProcManProcessStateNB<=16); // state is stored in 4 bits
STATICASSERT(BytecodeSignalIdNB<=4); // pendingSignals is 4 bits
STATICASSERT(ProcManMaxFds-1<=8); // appendFds has one bit per local fd

typedef struct {
	ProcManProcess processes[ProcManPidMax];
	uint16_t ticksSinceLastInstructionCounterReset;
} ProcMan;
ProcMan procManData;

char procManScratchBufPath0[KernelFsPathMax];
char procManScratchBufPath1[KernelFsPathMax];
char procManScratchBufPath2[KernelFsPathMax];
char procManScratchBuf256[256];
// Converts a C comparison result (memcmp etc) to -1, 0 or 1 for a 16 bit register. The C result only has to have the right sign, and may not fit in 16 bits (e.g. 0x10000 would become 0, i.e. 'equal').
static inline BytecodeWord procManCmpResult(int result) {
	return (result<0 ? (BytecodeWord)-1 : (result>0 ? 1 : 0));
}

STATICASSERT(KernelFsPathMax>WincSsidMax+1); // for winc1500 connect syscall
STATICASSERT(256>WincPasswordMax+1); // for winc1500 connect syscall
STATICASSERT(256>WincHostMax+1); // for winc1500 TCP open syscall

// Cache for direct access to a proc file (see kernelFsFileGetDirect), to avoid the long filesystem call chain on every VM load/store.
// When /tmp is backed by /dev/ram (the usual case) the proc file is simply a region of kernelRamData. If /tmp has been remounted elsewhere,
// direct access is unavailable and we fall back to the regular file functions.
// The cache is keyed on the fd and the filesystem layout generation, so is recomputed whenever any file is created, deleted or resized (which may move files).
typedef struct {
	KernelFsDirectRegion region; // region.ptr is NULL if direct access is unavailable
	uint16_t generation;
	KernelFsFd fd;
} ProcManDirectCache;
ProcManDirectCache procManDirectCache={.fd=KernelFsFdInvalid};

// Cache of the flash regions holding recently run executables (see kernelFsFileGetFlash), so that instructions and other reads
// of a process' read-only memory can be copied straight from flash, rather than going through the filesystem (which took ~1ms per read on the Arduino).
// Keyed by the executable's (global) fd, entries are cleared when such an fd is closed (see procManProgmemFdClose).
#define ProcManProgmemFlashCacheSize 4
typedef struct {
	KernelFsFd fd; // KernelFsFdInvalid if unused
	bool isFlash; // false if the file is not in flash (so the regular read functions must be used)
	KernelFsFlashRegion region;
} ProcManProgmemFlashCacheEntry;
ProcManProgmemFlashCacheEntry procManProgmemFlashCache[ProcManProgmemFlashCacheSize];
uint8_t procManProgmemFlashCacheNext=0;

const KernelFsFlashRegion *procManProgmemFlashGet(KernelFsFd fd); // returns NULL if not in flash
void procManProgmemFdClose(KernelFsFd fd); // closes a process' executable fd, clearing any cache entry for it

#define ProcManPrefetchDataBufferSize 32
typedef enum {
	ProcManPrefetchFlashUnknown, // not looked up yet
	ProcManPrefetchFlashNo, // executable is not in flash
	ProcManPrefetchFlashYes, // executable is in flash, see flash field
} ProcManPrefetchFlashState;

typedef struct {
	uint8_t buffer[ProcManPrefetchDataBufferSize];
	uint16_t baseAddr, len;
	uint8_t flashState; // ProcManPrefetchFlashState - if the executable is in flash, instructions are fetched straight from it instead of via the buffer
	KernelFsFlashAddr flashAddr;
	uint16_t flashLen; // (limited to BytecodeMemoryProgmemSize)
	uint8_t *ram; // process' RAM, if its proc file is stored directly in memory, for procManProcessExecInstructionFast - NULL if not looked up (yet). Cleared after any instruction which is not handled by procManProcessExecInstructionFast, as those may move or resize it.
	uint16_t ramLen;
} ProcManPrefetchData;

ProcManPrefetchData procManPrefetchData; // only used by procManProcessRunInstructions, but static rather than on the stack, which keeps that function's frame small enough to address directly (it is on the stack in the deepest call chains anyway, so this costs no RAM overall)

void procManPrefetchDataClear(ProcManPrefetchData *pd);
bool procManPrefetchDataReadByte(ProcManPrefetchData *pd, ProcManProcess *process, ProcManProcessProcData *procData, uint16_t addr, uint8_t *value);

////////////////////////////////////////////////////////////////////////////////
// Private prototypes
////////////////////////////////////////////////////////////////////////////////

ProcManProcess *procManGetProcessByPid(ProcManPid pid);
ProcManPid procManGetPidFromProcess(const ProcManProcess *process);
const char *procManGetExecPathFromProcess(const ProcManProcess *process);

ProcManPid procManFindUnusedPid(void);

bool procManProcessLoadProcData(const ProcManProcess *process, ProcManProcessProcData *procData);
bool procManProcessStoreProcData(ProcManProcess *process, ProcManProcessProcData *procData);

bool procManProcessLoadProcDataRamLen(const ProcManProcess *process, uint16_t *value);
bool procManProcessLoadProcDataEnvVarDataLen(const ProcManProcess *process, uint8_t *value);
bool procManProcessSaveProcDataReg(const ProcManProcess *process, BytecodeRegister reg, BytecodeWord value);

bool procManProcessMemoryReadByte(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, uint8_t *value);
bool procManProcessMemoryReadWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeWord *value);
bool procManProcessMemoryReadDoubleWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeDoubleWord *value);
bool procManProcessMemoryReadStr(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *str, uint16_t len); // str is only null-terminated if a terminator is found within len bytes
bool procManProcessMemoryReadPath(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *path); // path should be KernelFsPathMax bytes, set to empty string (an invalid path) if too long, returns false only if memory could not be read
bool procManProcessMemoryReadPathAbs(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *path); // like procManProcessMemoryReadPath but relative paths are resolved against the process' working directory (pwd)
bool procManProcessMemoryReadPathAppend(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *path); // path should already contain an absolute directory path, which the relative path at addr is appended to (with a separating slash), path set to empty string if result is too long
bool procManProcessMemoryReadBlock(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, uint8_t *data, uint16_t len, bool verbose); // block should not cross split in memory between two types
bool procManProcessMemoryWriteByte(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, uint8_t value);
bool procManProcessMemoryWriteWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeWord value);
bool procManProcessMemoryWriteDoubleWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeDoubleWord value);
bool procManProcessMemoryWriteStr(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, const char *str);
bool procManProcessMemoryWriteBlock(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, const uint8_t *data, uint16_t len); // Note: addr with len should not cross over the boundary between the two parts of memory.

bool procManProcessGetArgvNAddr(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t n, BytecodeWord *addr); // Sets addr to 0 to indicate no such arg
bool procManProcessGetArgvNStr(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t n, char *str);

static inline bool procManProcessGetInstruction(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeInstruction3Byte *instruction) __attribute__((always_inline)); // hot, so the common case (instruction already in the prefetch buffer) is inlined
bool procManProcessGetInstructionSlow(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeInstruction3Byte *instruction) __attribute__((noinline));
typedef enum {
	ProcManFastResultNotHandled, // instruction must be executed by procManProcessExecInstruction instead
	ProcManFastResultDone,
	ProcManFastResultError, // process should be killed
} ProcManFastResult;
static inline ProcManFastResult procManProcessExecInstructionFast(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t byte0, uint8_t byte1, uint8_t byte2, ProcManPrefetchData *prefetchData) __attribute__((always_inline)); // executes the most common instructions in the simplest cases (e.g. loads and stores to RAM which already exists), without any function calls, for speed
static inline bool procManProcessFastRead(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeWord addr, uint8_t *data, uint8_t len) __attribute__((always_inline)); // len is 1 or 2, returns false if not a simple case
static inline uint8_t *procManProcessFastRamPtr(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeWord addr, uint8_t len) __attribute__((always_inline)); // returns NULL if not a simple case
bool procManProcessFastRamLookup(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData) __attribute__((noinline));
bool procManProcessRunInstructions(ProcManProcess *process, ProcManProcessProcData *procData, ProcManExitStatus *exitStatus) __attribute__((noinline)); // runs up to procManProcessInstructionsPerTick instructions, returns false if the process should be killed
bool procManProcessExecInstruction(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeInstruction3Byte instruction, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus);
bool procManProcessExecInstructionMemory(ProcManProcess *process, ProcManProcessProcData *procData, const BytecodeInstructionInfo *info, ProcManExitStatus *exitStatus);
bool procManProcessExecInstructionAlu(ProcManProcess *process, ProcManProcessProcData *procData, const BytecodeInstructionInfo *info, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus);
bool procManProcessExecInstructionMisc(ProcManProcess *process, ProcManProcessProcData *procData, const BytecodeInstructionInfo *info, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus);
bool procManProcessExecSyscall(ProcManProcess *process, ProcManProcessProcData *procData, ProcManExitStatus *exitStatus) __attribute__((noinline));
bool procManProcessExecSyscallExec(ProcManProcess *process, ProcManProcessProcData *procData) __attribute__((noinline)); // the exec and exec2 syscalls (see procManProcessExecInstructionMisc)
bool procManProcessDeliverSignals(ProcManProcess *process, ProcManProcessProcData *procData); // calls handlers for any pending signals (clearing them), returns false on failure (process should be killed)
void procManMakeIdPath(char *buf, KStr prefix, uint8_t id); // writes prefix followed by id in decimal (e.g. '/tmp/proc' and 3 gives '/tmp/proc3'), avoiding format strings in RAM on the Arduino
const KernelFsDirectRegion *procManProcessGetDirect(const ProcManProcess *process); // returns region covering the whole proc file if direct access is possible, otherwise NULL
bool procManProcessResizeProcFile(ProcManProcess *process, KernelFsFileOffset newSize); // closes, resizes and re-opens the process' proc file (leaving procFd invalid if re-opening fails), returns false on failure
bool procManProcessHasDeliverableSignal(const ProcManProcess *process, const ProcManProcessProcData *procData); // true if any pending signal has a registered handler

void procManProcessFork(ProcManProcess *process, ProcManProcessProcData *procData);
bool procManProcessExec(ProcManProcess *process, ProcManProcessProcData *procData); // Returns false only on critical error (e.g. segfault), i.e. may return true even though exec operation itself failed
bool procManProcessExec2(ProcManProcess *process, ProcManProcessProcData *procData); // See procManProcessExec
bool procManProcessExecCommon(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t argc, char *argv);

KernelFsFd procManProcessLoadProgmemFile(ProcManProcess *process, uint8_t *argc, char *argvStart, uint16_t argvSize, const char *envPath, const char *envPwd); // argvSize is the size of the buffer at argvStart (which may grow if an interpreter is used). Loads executable tiles, reading the magic byte (and potentially recursing), before returning fd of final executable (or KernelFsFdInvalid on failure)

bool procManProcessMemoryStrlen(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord strAddr, BytecodeWord *len);
bool procManProcessMemmove(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord destAddr, BytecodeWord srcAddr, BytecodeWord size);

bool procManProcessRead(ProcManProcess *process, ProcManProcessProcData *procData);
bool procManProcessRead32(ProcManProcess *process, ProcManProcessProcData *procData);
bool procManProcessReadCommon(ProcManProcess *process, ProcManProcessProcData *procData, KernelFsFileOffset offset);
bool procManProcessReadLine(ProcManProcess *process, ProcManProcessProcData *procData); // reads up to and including a newline (see readline syscall), carrying on from stateData.waitingReadLine.done and entering ProcManProcessStateWaitingReadLine if a character device has no data yet. returns false only if the process should be killed

bool procManProcessWrite(ProcManProcess *process, ProcManProcessProcData *procData);
bool procManProcessWrite32(ProcManProcess *process, ProcManProcessProcData *procData);
bool procManProcessWriteCommon(ProcManProcess *process, ProcManProcessProcData *procData, KernelFsFileOffset offset, ProcManProcessState waitState); // if a character device fills up part way through, enters waitState (with progress stored in stateData.waitingWrite) to carry on later

bool procManOpenModeIsValid(BytecodeWord mode); // checks a mode as passed to the open/openat syscalls (a KernelFsFdMode, optionally with ProcManOpenModeAppendFlag)
ProcManLocalFd procManProcessOpenFile(ProcManProcess *process, ProcManProcessProcData *procData, const char *path, uint8_t mode); // attempts to open given path, if successful adds to the fd table. mode can include ProcManOpenModeAppendFlag
void procManProcessCloseFile(ProcManProcess *process, ProcManProcessProcData *procData, ProcManLocalFd localFd);
KernelFsFd procManProcessGetGlobalFdFromLocal(ProcManProcess *process, ProcManProcessProcData *procData, ProcManLocalFd localFd);
KernelFsFd procManProcessGetGlobalFdFromLocalWithPid(ProcManPid pid, ProcManLocalFd localFd); // note: information may be out of date if called from within procManProcessTick with pid of the currently running process

void procManResetInstructionCounters(void);

void procManProcessDebug(ProcManProcess *process, ProcManProcessProcData *procData);

char *procManArgvStringGetArgN(uint8_t argc, char *argvStart, uint8_t n);
const char *procManArgvStringGetArgNConst(uint8_t argc, const char *argvStart, uint8_t n);
int procManArgvStringGetTotalSize(uint8_t argc, const char *argvStart); // total size used for entire combined string, including all null bytes
void procManArgvStringPathNormaliseArg0(uint8_t argc, char *argvStart);
bool procManProcessLoadInterpreter(ProcManProcess *process, KernelFsFd newProgmemFd, uint8_t *argc, char *argvStart, uint16_t argvSize, const char *loopExecFile) __attribute__((noinline)); // used by procManProcessLoadProgmemFile for '#!' files - reads the interpreter path and updates the arguments (closing newProgmemFd either way), returning false on failure. Separate so that its buffer is not on the stack while the file's first bytes are read, which can need a deep stack
bool procManArgvUpdateForInterpreter(uint8_t *argc, char *argvStart, uint16_t argvSize, const char *interpreterPath, const char *scriptPath); // replaces argv[0] with interpreter path and script path, keeping other arguments, returns false if they do not fit in argvSize bytes
bool procManPathAppend(char *path, const char *name); // appends '/' and name to path (a KernelFsPathMax sized buffer), returning false (leaving path unchanged) if the result would not fit
void procManArgvDebug(uint8_t argc, const char *argvStart);

////////////////////////////////////////////////////////////////////////////////
// Public functions
////////////////////////////////////////////////////////////////////////////////

void procManInit(void) {
	// Clear executable flash region cache
	for(uint8_t i=0; i<ProcManProgmemFlashCacheSize; ++i)
		procManProgmemFlashCache[i].fd=KernelFsFdInvalid;

	// Clear processes table
	for(ProcManPid i=0; i<ProcManPidMax; ++i) {
		procManData.processes[i].state=ProcManProcessStateUnused;
		procManData.processes[i].progmemFd=KernelFsFdInvalid;
		procManData.processes[i].procFd=KernelFsFdInvalid;
		procManData.processes[i].instructionCounter=0;
	}

	// Clear other fields
	procManData.ticksSinceLastInstructionCounterReset=0;
}

void procManQuit(void) {
	// Kill all processes
	procManKillAll();
}

void procManTickAll(void) {
	// Run single tick for each process
	ProcManPid pid;
	for(pid=0; pid<ProcManPidMax; ++pid)
		procManProcessTick(pid);

	// Have we ran enough ticks to reset the instruction counters? (they are about to overflow)
	++procManData.ticksSinceLastInstructionCounterReset;
	if (procManData.ticksSinceLastInstructionCounterReset>=procManTicksPerInstructionCounterReset) {
		procManData.ticksSinceLastInstructionCounterReset=0;
		procManResetInstructionCounters();
	}
}

ProcManPid procManGetProcessCount(void) {
	ProcManPid count=0;
	ProcManPid pid;
	for(pid=0; pid<ProcManPidMax; ++pid)
		count+=(procManGetProcessByPid(pid)!=NULL);
	return count;
}

ProcManPid procManProcessNew(const char *programPath) {
	assert(programPath!=NULL);

#define procPath procManScratchBufPath0
#define tempPath procManScratchBufPath2
#define envVarData procManScratchBuf256 // TODO: Should be larger for worst-case
	ProcManProcessProcData procData;

	kernelLog(LogTypeInfo, kstrP("attempting to create new process at '%s'\n"), programPath);

	// Find a PID for the new process
	ProcManPid pid=procManFindUnusedPid();
	if (pid==ProcManPidMax) {
		kernelLog(LogTypeWarning, kstrP("could not create new process - no spare PIDs\n"));
		return ProcManPidMax;
	}

	// Construct tmp path
	procManMakeIdPath(procPath, kstrP("/tmp/proc"), pid);

	// Load program (handling magic bytes)
	uint8_t argc=1;
	char argvStart[2*KernelFsPathMax]; // spare space is due to potential interpreter path added by procManProcessLoadProgmemFile
	strcpy(argvStart, programPath);

	procManData.processes[pid].progmemFd=procManProcessLoadProgmemFile(&procManData.processes[pid], &argc, argvStart, sizeof(argvStart), NULL, NULL);
	if (procManData.processes[pid].progmemFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not create new process - could not open progmem file ('%s')\n"), argvStart);
		goto error;
	}

	// Create env vars data
	uint8_t envVarDataLen=0;

	procData.argc=argc;
	assert(envVarDataLen==0); // always place argv at the start so we dont have to store an offset (given that argv can never change once after process creation, unlike the other env vars)
	int argvTotalSize=procManArgvStringGetTotalSize(argc, argvStart);
	memcpy(envVarData+envVarDataLen, argvStart, argvTotalSize);
	envVarDataLen+=argvTotalSize;

	char tempPwd[KernelFsPathMax];
	strcpy(tempPwd, programPath);
	char *dirname, *basename;
	kernelFsPathSplit(tempPwd, &dirname, &basename);
	assert(dirname==tempPwd);
	procData.pwd=ProcManEnvVarsVirtualOffset+envVarDataLen;
	strcpy(envVarData+envVarDataLen, dirname);
	envVarDataLen+=strlen(dirname)+1;

	kstrStrcpy(tempPath, kstrP("/usr/games:/usr/bin:/usr/net:/bin:"));
	procData.path=ProcManEnvVarsVirtualOffset+envVarDataLen;
	strcpy(envVarData+envVarDataLen, tempPath);
	envVarDataLen+=strlen(tempPath)+1;

	// Attempt to create and open proc file
	if (!kernelFsFileCreateWithSize(procPath, ProcManProcFileEnvOffset+envVarDataLen)) {
		kernelLog(LogTypeWarning, kstrP("could not create new process - could not create process data file at '%s' of size %u\n"), procPath, (unsigned)(ProcManProcFileEnvOffset+envVarDataLen));
		goto error;
	}

	procManData.processes[pid].procFd=kernelFsFileOpen(procPath, KernelFsFdModeRW);
	if (procManData.processes[pid].procFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not create new process - could not open process data file at '%s'\n"), procPath);
		goto error;
	}

	// Initialise state
	procManData.processes[pid].state=ProcManProcessStateActive;
	procManData.processes[pid].pendingSignals=0;
	procManData.processes[pid].instructionCounter=0;
#ifndef ARDUINO
	memset(procManData.processes[pid].profilingCounts, 0, sizeof(procManData.processes[pid].profilingCounts[0])*BytecodeMemoryProgmemSize);
#endif

	// Initialise proc file (proc data and env var data)
	procData.regs[BytecodeRegisterIP]=0;
	for(BytecodeSignalId i=0; i<BytecodeSignalIdNB; ++i)
		procData.signalHandlers[i]=ProcManSignalHandlerInvalid;
	for(ProcManLocalFd localFd=1; localFd<ProcManMaxFds; ++localFd)
		procData.fds[localFd-1]=ProcManLocalFdInvalid;
	procData.appendFds=0;
	procData.envVarDataLen=envVarDataLen;
	procData.ramLen=0;

	if (kernelFsFileWriteOffset(procManData.processes[pid].procFd, ProcManProcFileEnvOffset, (uint8_t *)envVarData, envVarDataLen)!=envVarDataLen) {
		kernelLog(LogTypeWarning, kstrP("could not create new process - could not write env var data into proc file '%s' (tried %u bytes)\n"), procPath, envVarDataLen);
		goto error;
	}

	if (!procManProcessStoreProcData(&procManData.processes[pid], &procData)) {
		kernelLog(LogTypeWarning, kstrP("could not create new process - could not save process data file\n"));
		goto error;
	}

	kernelLog(LogTypeInfo, kstrP("created new process '%s' with PID %u\n"), programPath, pid);

	return pid;

	error:
	if (pid!=ProcManPidMax) {
		procManProgmemFdClose(procManData.processes[pid].progmemFd);
		procManData.processes[pid].progmemFd=KernelFsFdInvalid;
		kernelFsFileClose(procManData.processes[pid].procFd);
		procManData.processes[pid].procFd=KernelFsFdInvalid;
		kernelFsFileDelete(procPath); // TODO: If we fail to even open the programPath then this may delete a file which has nothing to do with us
		procManData.processes[pid].state=ProcManProcessStateUnused;
		procManData.processes[pid].instructionCounter=0;
	}

	return ProcManPidMax;
#undef procPath
#undef tempPath
#undef envVarData
}

void procManKillAll(void) {
	for(ProcManPid i=0; i<ProcManPidMax; ++i)
		if (procManGetProcessByPid(i)!=NULL)
			procManProcessKill(i, ProcManExitStatusKilled, NULL);
}

void procManProcessKill(ProcManPid pid, ProcManExitStatus exitStatus, ProcManProcessProcData *procDataGiven) {
	assert(pid<ProcManPidMax);

	// Write to log
	kernelLog(LogTypeInfo, kstrP("attempting to kill process %u with exit status %u\n"), pid, exitStatus);

	// Not even open?
	ProcManProcess *process=procManGetProcessByPid(pid);
	if (process==NULL) {
		kernelLog(LogTypeWarning, kstrP("could not kill process %u - no such process\n"), pid);
		return;
	}

#ifndef ARDUINO
	// Save profiling counts to file before we start clearing things
	if (kernelFlagProfile) {
		char profilingFilePath[1024]; // TODO: this better
		char profilingExecBaseNameRaw[1024]="unknown"; // TODO: better
		char *profilingExecBaseName=profilingExecBaseNameRaw;
		if (process->progmemFd!=KernelFsFdInvalid) {
			kstrStrcpy(profilingExecBaseNameRaw, kernelFsGetFilePath(process->progmemFd));
			profilingExecBaseName=basename(profilingExecBaseNameRaw);
		}
		sprintf(profilingFilePath, "profile.%"PRIu64".%s.%u", ktimeGetMonotonicMs(), profilingExecBaseName, pid);
		FILE *profilingFile=fopen(profilingFilePath, "w");
		if (profilingFile!=NULL) {
			// Determine highest address instruction that was executed
			// (this usually greatly reduces output file size)
			BytecodeWord profilingFinal=0;
			for(BytecodeWord i=0; i<BytecodeMemoryProgmemSize; ++i)
				if (procManData.processes[pid].profilingCounts[i]>0)
					profilingFinal=i;

			// Write data and close file
			fwrite(procManData.processes[pid].profilingCounts, sizeof(ProfileCounter), profilingFinal+1, profilingFile);
			fclose(profilingFile);
		}
	}
#endif

	// Attempt to get/load proc data, but note this is not critical (after all, we may be here precisely because we could not read the proc data file).
	ProcManProcessProcData *procData=NULL;
	ProcManProcessProcData procDataRaw;
	if (procDataGiven!=NULL)
		procData=procDataGiven;
	else if (procManProcessLoadProcData(process, &procDataRaw))
		procData=&procDataRaw;

	// Close files left open by process
	if (procData!=NULL) {
		for(ProcManLocalFd localFd=1; localFd<ProcManMaxFds; ++localFd)
			if (procData->fds[localFd-1]!=KernelFsFdInvalid)
				procManProcessCloseFile(process, procData, localFd);
	}

	// Close proc and ram files, deleting tmp ones
	procManProgmemFdClose(process->progmemFd);
	process->progmemFd=KernelFsFdInvalid;

	// Close and delete proc file
	// Note: procFd may be invalid if e.g. re-opening it failed after resizing, so we construct the path from the pid
	char procPath[KernelFsPathMax];
	procManMakeIdPath(procPath, kstrP("/tmp/proc"), pid);
	if (process->procFd!=KernelFsFdInvalid) {
		kernelFsFileClose(process->procFd);
		process->procFd=KernelFsFdInvalid;
	}
	kernelFsFileDelete(procPath);

	// Reset state
	process->state=ProcManProcessStateUnused;
	process->pendingSignals=0;
	process->instructionCounter=0;
#ifndef ARDUINO
	memset(process->profilingCounts, 0, sizeof(process->profilingCounts[0])*BytecodeMemoryProgmemSize);
#endif

	// Write to log
	if (procData!=NULL)
		kernelLog(LogTypeInfo, kstrP("killed process %u (post-IP=%u=0x%04X)\n"), pid, procData->regs[BytecodeRegisterIP], procData->regs[BytecodeRegisterIP]);
	else
		kernelLog(LogTypeInfo, kstrP("killed process %u\n"), pid);

	// Turn off terminal raw mode if this process turned it on (otherwise e.g. the shell would be left unusable after a crash)
	ttyProcessExited(pid);

	// Check if any processes are waiting due to waitpid syscall (if none, keep the exit status for a later waitpid)
	process->state=ProcManProcessStateExited;
	process->stateData.exited.status=exitStatus;
	for(ProcManPid waiterPid=0; waiterPid<ProcManPidMax; ++waiterPid) {
		ProcManProcess *waiterProcess=procManGetProcessByPid(waiterPid);
		if (waiterProcess!=NULL && waiterProcess->state==ProcManProcessStateWaitingWaitpid && waiterProcess->stateData.waitingWaitpid.pid==pid) {
			// Bring this process back to life, storing the exit status into r0
			BytecodeWord r0Value=exitStatus;
			if (!procManProcessSaveProcDataReg(waiterProcess, 0, r0Value)) {
				kernelLog(LogTypeWarning, kstrP("process %u died - could not wake process %u from waitpid syscall (could not save r0 proc data)\n"), pid, waiterPid);
			} else {
				kernelLog(LogTypeInfo, kstrP("process %u died - woke process %u from waitpid syscall\n"), pid, waiterPid);
				waiterProcess->state=ProcManProcessStateActive;
				process->state=ProcManProcessStateUnused;
			}
		}
	}
}

void procManProcessTick(ProcManPid pid) {
	assert(pid<ProcManPidMax);

	ProcManExitStatus exitStatus=ProcManExitStatusKilled;
	bool procDataLoaded=false;

	// Find process from PID
	ProcManProcess *process=procManGetProcessByPid(pid);
	if (process==NULL)
		return;

	// Any pending signals which have a handler interrupt a blocking syscall (the syscall fails and the handler is called).
	ProcManProcessProcData procData;
	bool interrupted=false;
	if (process->pendingSignals!=0 && process->state!=ProcManProcessStateActive && process->state!=ProcManProcessStateExiting) {
		if (!procManProcessLoadProcData(process, &procData)) {
			kernelLog(LogTypeWarning, kstrP("process %u tick (pending signal) - could not load proc data, killing\n"), pid);
			goto kill;
		}

		if (procManProcessHasDeliverableSignal(process, &procData)) {
			switch(process->state) {
				case ProcManProcessStateWaitingWaitpid:
					procData.regs[0]=ProcManExitStatusInterrupted; // indicate waitpid was interrupted
				break;
				case ProcManProcessStateWaitingRead:
				case ProcManProcessStateWaitingRead32:
					procData.regs[0]=0; // indicate read failed
				break;
				case ProcManProcessStateWaitingWrite:
				case ProcManProcessStateWaitingWrite32:
					procData.regs[0]=process->stateData.waitingWrite.written; // indicate how much was written before being interrupted
				break;
				case ProcManProcessStateWaitingReadLine:
					procData.regs[0]=process->stateData.waitingReadLine.done; // indicate how much was read before being interrupted (the buffer is kept null-terminated)
				break;
			}
			process->state=ProcManProcessStateActive;
			interrupted=true;
		} else
			process->pendingSignals=0; // no handlers so simply ignore these signals
	}

	// Inspect state of the process
	if (!interrupted)
	switch(process->state) {
		case ProcManProcessStateUnused:
		case ProcManProcessStateExited: {
			// Process is unused (probably shouldn't pass the check above in this case anyway)
			return;
		} break;
		case ProcManProcessStateActive: {
			// Process is active, load process data ready to run next instruction
			if (!procManProcessLoadProcData(process, &procData)) {
				kernelLog(LogTypeWarning, kstrP("process %u tick (active) - could not load proc data, killing\n"), pid);
				goto kill;
			}
		} break;
		case ProcManProcessStateWaitingWaitpid: {
			// Is this process waiting for a timeout, and that time has been reached?
			if (process->stateData.waitingWaitpid.timeoutTime>0 && ktimeGetMonotonicMs()>=process->stateData.waitingWaitpid.timeoutTime) {
				// It has - load process data so we can update the state and set r0 to indicate a timeout occured
				if (!procManProcessLoadProcData(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (waitpid timeout) - could not load proc data, killing\n"), pid);
					goto kill;
				}

				process->state=ProcManProcessStateActive;
				procData.regs[0]=ProcManExitStatusTimeout;
			} else {
				// Otherwise process stays waiting
				return;
			}
		} break;
		case ProcManProcessStateWaitingRead: {
			// Is data now available?
			if (kernelFsFileCanRead(process->stateData.waitingRead.globalFd)) {
				// It is - load process data so we can update the state and read the data
				if (!procManProcessLoadProcData(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (read available) - could not load proc data, killing\n"), pid);
					goto kill;
				}

				process->state=ProcManProcessStateActive;
				if (!procManProcessRead(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (read available) - failed during read, killing\n"), pid);
					goto kill;
				}
			} else {
				// Otherwise process stays waiting
				return;
			}
		} break;
		case ProcManProcessStateWaitingRead32: {
			// Is data now available?
			if (kernelFsFileCanRead(process->stateData.waitingRead32.globalFd)) {
				// It is - load process data so we can update the state and read the data
				if (!procManProcessLoadProcData(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (read32 available) - could not load proc data, killing\n"), pid);
					goto kill;
				}

				process->state=ProcManProcessStateActive;
				if (!procManProcessRead32(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (read32 available) - failed during read, killing\n"), pid);
					goto kill;
				}
			} else {
				// Otherwise process stays waiting
				return;
			}
		} break;
		case ProcManProcessStateWaitingWrite: {
			// Is data now available?
			if (kernelFsFileCanWrite(process->stateData.waitingWrite.globalFd)) {
				// It is - load process data so we can update the state and write the data
				if (!procManProcessLoadProcData(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (write available) - could not load proc data, killing\n"), pid);
					goto kill;
				}

				process->state=ProcManProcessStateActive;
				if (!procManProcessWrite(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (write available) - failed during write, killing\n"), pid);
					goto kill;
				}
			} else {
				// Otherwise process stays waiting
				return;
			}
		} break;
		case ProcManProcessStateWaitingWrite32: {
			// Is data now available?
			if (kernelFsFileCanWrite(process->stateData.waitingWrite.globalFd)) {
				// It is - load process data so we can update the state and write the data
				if (!procManProcessLoadProcData(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (write32 available) - could not load proc data, killing\n"), pid);
					goto kill;
				}

				process->state=ProcManProcessStateActive;
				if (!procManProcessWrite32(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (write32 available) - failed during write, killing\n"), pid);
					goto kill;
				}
			} else {
				// Otherwise process stays waiting
				return;
			}
		} break;
		case ProcManProcessStateWaitingReadLine: {
			// Is data now available?
			if (kernelFsFileCanRead(process->stateData.waitingReadLine.globalFd)) {
				// It is - load process data so we can update the state and carry on reading
				if (!procManProcessLoadProcData(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (readline available) - could not load proc data, killing\n"), pid);
					goto kill;
				}

				process->state=ProcManProcessStateActive;
				if (!procManProcessReadLine(process, &procData)) {
					kernelLog(LogTypeWarning, kstrP("process %u tick (readline available) - failed during read, killing\n"), pid);
					goto kill;
				}
			} else {
				// Otherwise process stays waiting
				return;
			}
		} break;
		case ProcManProcessStateExiting:
			// This shouldn't happen as exiting processes are removed as soon as the syscall runs.
			// But to be safe, kill
			kernelLog(LogTypeWarning, kstrP("process %u tick - internal error: state is exiting at tick init, killing\n"), pid);
			goto kill;
		break;
	}

	procDataLoaded=true;

	// Resuming a blocked syscall may have had to block again (e.g. a write to a pipe which filled up part way through), in which case the process must not run any further yet
	if (process->state!=ProcManProcessStateActive) {
		if (!procManProcessStoreProcData(process, &procData)) {
			kernelLog(LogTypeWarning, kstrP("process %u tick - could not store proc data after blocking again, killing\n"), pid);
			goto kill;
		}
		return;
	}

	// Deliver any pending signals (calling their handlers)
	if (process->pendingSignals!=0 && !procManProcessDeliverSignals(process, &procData))
		goto kill;

	// Run a few instructions
	if (!procManProcessRunInstructions(process, &procData, &exitStatus))
		goto kill;

	// Save tmp data
	if (!procManProcessStoreProcData(process, &procData)) {
		kernelLog(LogTypeWarning, kstrP("process %u tick - could not store proc data post tick, killing\n"), pid);
		goto kill;
	}

	return;

	kill:
	procManProcessKill(pid, exitStatus, (procDataLoaded ? &procData : NULL));
}

void procManProcessSendSignal(ProcManPid pid, BytecodeSignalId signalId) {
	// Check pid
	if (pid>=ProcManPidMax) {
		kernelLog(LogTypeWarning, kstrP("could not send signal %u to process %u, bad pid\n"), signalId, pid);
		return;
	}

	// Check signal id
	if (signalId>=BytecodeSignalIdNB) {
		kernelLog(LogTypeWarning, kstrP("could not send signal %u to process %u, bad signal id\n"), signalId, pid);
		return;
	}

	// Find process
	ProcManProcess *process=procManGetProcessByPid(pid);
	if (process==NULL) {
		kernelLog(LogTypeWarning, kstrP("could not send signal %u to process %u, no such process\n"), signalId, pid);
		return;
	}

	// Mark signal as pending - it is delivered at the start of the process' next tick (see procManProcessDeliverSignals).
	// We cannot modify the process' proc data here as the process may be the one currently running (e.g. a process signalling itself,
	// or calling shutdown), in which case the proc data file is stale and would be overwritten at the end of the tick.
	process->pendingSignals|=(1u<<signalId);

	kernelLog(LogTypeInfo, kstrP("sent signal %u to process %u (pending)\n"), signalId, pid);
}

bool procManProcessDeliverSignals(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	ProcManPid pid=procManGetPidFromProcess(process);

	uint8_t pending=process->pendingSignals;
	process->pendingSignals=0;
	for(BytecodeSignalId signalId=0; signalId<BytecodeSignalIdNB; ++signalId) {
		if (!(pending & (1u<<signalId)))
			continue;

		// Look for a registered handler.
		uint16_t handlerAddr=procData->signalHandlers[signalId];
		if (handlerAddr==ProcManSignalHandlerInvalid) {
			kernelLog(LogTypeInfo, kstrP("delivering signal %u to process %u, but no handler registered so ignoring\n"), signalId, pid);
			continue;
		}

		// 'Call' the registered handler (in the same way the assembler generates call instructions)
		// Do this by pushing the current IP as the return address, before jumping into handler.
		if (!procManProcessMemoryWriteWord(process, procData, procData->regs[BytecodeRegisterSP], procData->regs[BytecodeRegisterIP])) {
			kernelLog(LogTypeWarning, kstrP("could not deliver signal %u to process %u, could not push return address\n"), signalId, pid);
			return false;
		}
		procData->regs[BytecodeRegisterSP]+=2;
		procData->regs[BytecodeRegisterIP]=handlerAddr;

		kernelLog(LogTypeInfo, kstrP("delivered signal %u to process %u, calling registered handler at %u\n"), signalId, pid, handlerAddr);
	}

	return true;
}

bool procManProcessHasDeliverableSignal(const ProcManProcess *process, const ProcManProcessProcData *procData) {
	for(BytecodeSignalId signalId=0; signalId<BytecodeSignalIdNB; ++signalId)
		if ((process->pendingSignals & (1u<<signalId)) && procData->signalHandlers[signalId]!=ProcManSignalHandlerInvalid)
			return true;
	return false;
}


bool procManProcessExists(ProcManPid pid) {
	return (procManGetProcessByPid(pid)!=NULL);
}

bool procManProcessGetOpenGlobalFds(ProcManPid pid, KernelFsFd fds[ProcManMaxFds]) {
	// Grab process (if exists)
	ProcManProcess *process=procManGetProcessByPid(pid);
	if (process==NULL)
		return false;

	// Load proc data
	ProcManProcessProcData procData;
	if (!procManProcessLoadProcData(process, &procData))
		return false;

	// Copy fds table
	// Note that localFd=0 is the invalid fd, so need to shift up by one when copying
	fds[0]=KernelFsFdInvalid;
	memcpy(fds+1, procData.fds, sizeof(procData.fds));

	return true;
}

////////////////////////////////////////////////////////////////////////////////
// Private functions
////////////////////////////////////////////////////////////////////////////////

ProcManProcess *procManGetProcessByPid(ProcManPid pid) {
	if (pid>=ProcManPidMax)
		return NULL;
	if (procManData.processes[pid].progmemFd==KernelFsFdInvalid)
		return NULL;
	return procManData.processes+pid;
}

ProcManPid procManGetPidFromProcess(const ProcManProcess *process) {
	assert(process!=NULL);

	if (process<procManData.processes)
		return ProcManPidMax;

	uintptr_t pid=process-procManData.processes;
	if (pid>=ProcManPidMax)
		return ProcManPidMax;

	return pid;
}

const char *procManGetExecPathFromProcess(const ProcManProcess *process) {
	assert(process!=NULL);

	if (kstrIsNull(kernelFsGetFilePath(process->progmemFd)))
		return NULL;
	kstrStrcpy(procManScratchBufPath2, kernelFsGetFilePath(process->progmemFd));
	return procManScratchBufPath2;
}

ProcManPid procManFindUnusedPid(void) {
	// Given that fork uses return pid 0 to indicate child process, we have to make sure the first process created uses pid 0, and exists for as long as the system is running (so that fork can never return)
	// (preferring pids with no exit status waiting to be collected)
	for(ProcManPid i=0; i<ProcManPidMax; ++i)
		if (procManData.processes[i].state==ProcManProcessStateUnused)
			return i;
	for(ProcManPid i=0; i<ProcManPidMax; ++i)
		if (procManData.processes[i].state==ProcManProcessStateExited)
			return i;
	return ProcManPidMax;
}

bool procManProcessLoadProcData(const ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
	if (direct!=NULL && direct->len>=sizeof(ProcManProcessProcData)) {
		memcpy(procData, direct->ptr, sizeof(ProcManProcessProcData));
		return true;
	}

	return (kernelFsFileReadOffset(process->procFd, 0, (uint8_t *)procData, sizeof(ProcManProcessProcData))==sizeof(ProcManProcessProcData));
}

bool procManProcessStoreProcData(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
	if (direct!=NULL && direct->len>=sizeof(ProcManProcessProcData)) {
		memcpy(direct->ptr, procData, sizeof(ProcManProcessProcData));
		return true;
	}

	return (kernelFsFileWriteOffset(process->procFd, 0, (const uint8_t *)procData, sizeof(ProcManProcessProcData))==sizeof(ProcManProcessProcData));
}

const KernelFsDirectRegion *procManProcessGetDirect(const ProcManProcess *process) {
	if (process->procFd==KernelFsFdInvalid)
		return NULL;

	// Recompute if cache is for a different file or the filesystem layout has changed since
	if (procManDirectCache.fd!=process->procFd || procManDirectCache.generation!=kernelFsLayoutGeneration) {
		procManDirectCache.fd=process->procFd;
		procManDirectCache.generation=kernelFsLayoutGeneration;
		if (!kernelFsFileGetDirect(process->procFd, &procManDirectCache.region))
			procManDirectCache.region.ptr=NULL;
	}

	return (procManDirectCache.region.ptr!=NULL ? &procManDirectCache.region : NULL);
}

bool procManProcessLoadProcDataRamLen(const ProcManProcess *process, uint16_t *value) {
	assert(process!=NULL);
	assert(value!=NULL);

	return (process->procFd!=KernelFsFdInvalid && kernelFsFileReadOffset(process->procFd, offsetof(ProcManProcessProcData,ramLen), (uint8_t *)value, sizeof(uint16_t))==sizeof(uint16_t));
}

bool procManProcessLoadProcDataEnvVarDataLen(const ProcManProcess *process, uint8_t *value) {
	assert(process!=NULL);
	assert(value!=NULL);

	return (process->procFd!=KernelFsFdInvalid && kernelFsFileReadOffset(process->procFd, offsetof(ProcManProcessProcData,envVarDataLen), value, sizeof(uint8_t))==sizeof(uint8_t));
}

bool procManProcessSaveProcDataReg(const ProcManProcess *process, BytecodeRegister reg, BytecodeWord value) {
	assert(process!=NULL);

	return (process->procFd!=KernelFsFdInvalid && kernelFsFileWriteOffset(process->procFd, offsetof(ProcManProcessProcData,regs)+sizeof(BytecodeWord)*reg, (uint8_t *)&value, sizeof(BytecodeWord))==sizeof(BytecodeWord));
}

bool procManProcessMemoryReadByte(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, uint8_t *value) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(value!=NULL);

	return procManProcessMemoryReadBlock(process, procData, addr, value, 1, true);
}

bool procManProcessMemoryReadWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeWord *value) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(value!=NULL);

	uint8_t parts[2];
	if (!procManProcessMemoryReadBlock(process, procData, addr, parts, 2, true))
		return false;

	*value=(((BytecodeWord)parts[0])<<8)|((BytecodeWord)parts[1]);

	return true;
}

bool procManProcessMemoryReadDoubleWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeDoubleWord *value) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(value!=NULL);

	uint8_t parts[4];
	if (!procManProcessMemoryReadBlock(process, procData, addr, parts, 4, true))
		return false;

	*value=(((BytecodeDoubleWord)parts[0])<<24)|(((BytecodeDoubleWord)parts[1])<<16)|(((BytecodeDoubleWord)parts[2])<<8)|((BytecodeDoubleWord)parts[3]);

	return true;
}

bool procManProcessMemoryReadStr(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *str, uint16_t len) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(str!=NULL);

	while(len-->0) {
		uint8_t c;
		if (!procManProcessMemoryReadByte(process, procData, addr++, &c))
			return false;
		*str++=c;
		if (c=='\0')
			break;
	}

	return true;
}

bool procManProcessMemoryReadPath(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *path) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(path!=NULL);

	if (!procManProcessMemoryReadStr(process, procData, addr, path, KernelFsPathMax))
		return false;

	// Path (including null terminator) too long to fit in buffer?
	// We use the empty string in this case, which is never a valid path, so the caller fails gracefully.
	// Truncating instead would be dangerous as the result could refer to a different file.
	if (memchr(path, '\0', KernelFsPathMax)==NULL)
		path[0]='\0';

	return true;
}

bool procManProcessMemoryReadPathAbs(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *path) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(path!=NULL);

	// Peek at first character to decide if path is absolute (or empty, which is simply invalid)
	uint8_t firstChar;
	if (!procManProcessMemoryReadByte(process, procData, addr, &firstChar))
		return false;
	if (firstChar=='/' || firstChar=='\0')
		return procManProcessMemoryReadPath(process, procData, addr, path);

	// Relative path - start with process' working directory
	// (if this cannot be read we treat the path as invalid rather than killing the process, as the pwd pointer is not a syscall argument)
	if (!procManProcessMemoryReadPath(process, procData, procData->pwd, path) || path[0]!='/') {
		path[0]='\0';
		return true;
	}

	return procManProcessMemoryReadPathAppend(process, procData, addr, path);
}

bool procManProcessMemoryReadPathAppend(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, char *path) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(path!=NULL);

	// Add separating slash if needed (not needed for root directory)
	size_t pathLen=strlen(path);
	if (pathLen==0 || pathLen+2>KernelFsPathMax) {
		path[0]='\0';
		return true;
	}
	if (path[pathLen-1]!='/')
		path[pathLen++]='/';

	// Read relative part directly after
	uint16_t maxLen=KernelFsPathMax-pathLen;
	if (!procManProcessMemoryReadStr(process, procData, addr, path+pathLen, maxLen))
		return false;
	if (memchr(path+pathLen, '\0', maxLen)==NULL)
		path[0]='\0'; // too long

	return true;
}

bool procManProcessMemoryReadBlock(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, uint8_t *data, uint16_t len, bool verbose) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(data!=NULL);

	// Note: we use 32 bit arithmetic for end addresses as 16 bit sums can overflow (int is 16 bits on the Arduino)
	uint32_t endAddr=((uint32_t)addr)+len; // one past the last byte
	if (endAddr<=BytecodeMemoryRamAddr) {
		// Addresss is in progmem data - copy directly from flash if possible (the usual case), otherwise read the file
		const KernelFsFlashRegion *flash=procManProgmemFlashGet(process->progmemFd);
		if (flash!=NULL && endAddr<=flash->len) {
			kernelFsFlashRead(flash, addr, data, len);
			return true;
		}
		if (flash==NULL && kernelFsFileReadOffset(process->progmemFd, addr, data, len)==len)
			return true;
		else {
			if (verbose)
				kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to read invalid address (0x%04X, pointing to PROGMEM at offset %u, len %u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, addr, len);
			return false;
		}
	} else if (addr>=BytecodeMemoryRamAddr) {
		// Address is in RAM
		BytecodeWord ramIndex=(addr-BytecodeMemoryRamAddr);
		if (((uint32_t)ramIndex)+len<=procData->ramLen) {
			// Standard RAM
			KernelFsFileOffset fileOffset=ProcManProcFileEnvOffset+procData->envVarDataLen+ramIndex;
			const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
			if (direct!=NULL && ((uint32_t)fileOffset)+len<=direct->len) {
				memcpy(data, direct->ptr+fileOffset, len);
				return true;
			}
			if (kernelFsFileReadOffset(process->procFd, fileOffset, data, len)!=len) {
				if (verbose)
					kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to read valid address (0x%04X, len %u) but failed, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
				return false;
			}
			return true;
		} else if (addr>=ProcManEnvVarsVirtualOffset) {
			// Specially mapped top 1kb of RAM (which is actually located before general RAM in the proc file)
			BytecodeWord offset=(addr-ProcManEnvVarsVirtualOffset);
			if (((uint32_t)offset)+len<=procData->envVarDataLen) {
				const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
				if (direct!=NULL && ((uint32_t)ProcManProcFileEnvOffset)+offset+len<=direct->len) {
					memcpy(data, direct->ptr+ProcManProcFileEnvOffset+offset, len);
					return true;
				}
				if (kernelFsFileReadOffset(process->procFd, ProcManProcFileEnvOffset+offset, data, len)!=len) {
					if (verbose)
						kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to read valid address (0x%04X, len %u) but failed, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
					return false;
				}
				return true;
			} else {
				if (verbose)
					kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to read invalid address (0x%04X, len %u, but EnvVarData size is only %u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len, procData->envVarDataLen);
				return false;
			}
		} else {
			if (verbose)
				kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to read invalid address (0x%04X, len %u, but RAM size is only %u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len, procData->ramLen);
			return false;
		}
	} else
		// Block spans both regions of memory, invalid call.
		return false;
}

bool procManProcessMemoryWriteByte(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, uint8_t value) {
	assert(process!=NULL);
	assert(procData!=NULL);

	return procManProcessMemoryWriteBlock(process, procData, addr, &value, 1);
}

bool procManProcessMemoryWriteWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeWord value) {
	assert(process!=NULL);
	assert(procData!=NULL);

	uint8_t data[2]={value>>8, value&255};
	return procManProcessMemoryWriteBlock(process, procData, addr, data, 2);
}

bool procManProcessMemoryWriteDoubleWord(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, BytecodeDoubleWord value) {
	assert(process!=NULL);
	assert(procData!=NULL);

	uint8_t data[4]={(value>>24)&255, (value>>16)&255, (value>>8)&255, value&255};
	return procManProcessMemoryWriteBlock(process, procData, addr, data, 4);
}

bool procManProcessMemoryWriteStr(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, const char *str) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(str!=NULL);

	return procManProcessMemoryWriteBlock(process, procData, addr, (const uint8_t *)str, strlen(str)+1);
}

bool procManProcessMemoryWriteBlock(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord addr, const uint8_t *data, uint16_t len) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(data!=NULL);

	// Is this addr in (or does the block start in) the read-only progmem section?
	if (addr<BytecodeMemoryRamAddr) {
		kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to read-only address (0x%04X, len %u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
		return false;
	}

	// Block would wrap past end of address space?
	// Note: we use 32 bit arithmetic for end addresses as 16 bit sums can overflow (int is 16 bits on the Arduino)
	if (((uint32_t)addr)+len>BytecodeMemoryTotalSize) {
		kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write beyond end of memory (0x%04X, len %u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
		return false;
	}

	// addr is in RAM
	BytecodeWord ramIndex=(addr-BytecodeMemoryRamAddr);
	if (((uint32_t)ramIndex)+len<=procData->ramLen) {
		// Standard RAM
		KernelFsFileOffset fileOffset=ProcManProcFileEnvOffset+procData->envVarDataLen+ramIndex;
		const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
		if (direct!=NULL && ((uint32_t)fileOffset)+len<=direct->len) {
			memcpy(direct->ptr+fileOffset, data, len);
			return true;
		}
		if (kernelFsFileWriteOffset(process->procFd, fileOffset, data, len)!=len) {
			kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to valid RAM address (0x%04X, len %u), but failed, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
			return false;
		}
		return true;
	} else if (addr>=ProcManEnvVarsVirtualOffset) {
		// Special upper 1kb of RAM (env var data, stored before general RAM in the proc file)
		BytecodeWord offset=addr-ProcManEnvVarsVirtualOffset;
		if (((uint32_t)offset)+len>procData->envVarDataLen) {
			kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to invalid address (0x%04X, len %u, but EnvVarData size is only %u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len, procData->envVarDataLen);
			return false;
		}
		const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
		if (direct!=NULL && ((uint32_t)ProcManProcFileEnvOffset)+offset+len<=direct->len) {
			memcpy(direct->ptr+ProcManProcFileEnvOffset+offset, data, len);
			return true;
		}
		if (kernelFsFileWriteOffset(process->procFd, ProcManProcFileEnvOffset+offset, data, len)!=len) {
			kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to valid RAM address (0x%04X, len %u), but failed, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
			return false;
		}
		return true;
	} else if (((uint32_t)addr)+len>ProcManEnvVarsVirtualOffset) {
		// General RAM cannot grow into the env var area
		kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to RAM (0x%04X, len %u) overlapping env var area, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, len);
		return false;
	} else {
		// Grow general RAM, by resizing the proc file (trying for up to 15 bytes extra, but falling back on minimum if fails)
		KernelFsFileOffset oldRamLen=procData->ramLen;
		uint16_t newRamLenMin=ramIndex+len;
		uint16_t newRamLen=newRamLenMin;
		uint16_t extra;
		for(extra=16; extra>0; extra/=2) {
			newRamLen=newRamLenMin+extra-1;
			if (procManProcessResizeProcFile(process, ProcManProcFileEnvOffset+procData->envVarDataLen+newRamLen))
				break;
			if (process->procFd==KernelFsFdInvalid)
				break;
		}
		if (process->procFd==KernelFsFdInvalid) {
			kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to RAM (0x%04X, offset %u, len %u), beyond size, but could not reopen proc file after resizing, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, ramIndex, len);
			return false;
		}
		if (extra==0) {
			kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to RAM (0x%04X, offset %u, len %u), beyond size, but could not allocate new size (%"PRIu32" vs %"PRIu32"), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, ramIndex, len, (uint32_t)newRamLenMin, (uint32_t)oldRamLen);
			return false;
		}

		// Update stored ram len, zero the new RAM (otherwise it could contain data left in /tmp by another process), then write data
		procData->ramLen=newRamLen;
		uint8_t zeros[16];
		memset(zeros, 0, sizeof(zeros));
		for(KernelFsFileOffset zeroIndex=oldRamLen; zeroIndex<newRamLen; ) {
			KernelFsFileOffset zeroLen=newRamLen-zeroIndex;
			if (zeroLen>sizeof(zeros))
				zeroLen=sizeof(zeros);
			if (kernelFsFileWriteOffset(process->procFd, ProcManProcFileEnvOffset+procData->envVarDataLen+zeroIndex, zeros, zeroLen)!=zeroLen) {
				kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to RAM (0x%04X, offset %u, len %u) had to resize, but could not clear new RAM, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, ramIndex, len);
				return false;
			}
			zeroIndex+=zeroLen;
		}
		if (kernelFsFileWriteOffset(process->procFd, ProcManProcFileEnvOffset+procData->envVarDataLen+ramIndex, data, len)!=len) {
			kernelLog(LogTypeWarning, kstrP("process %u (%s) tried to write to RAM (0x%04X, offset %u, len %u) had to resize (%"PRIu32" vs %"PRIu32"), but could not write, killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), addr, ramIndex, len, (uint32_t)newRamLen, (uint32_t)oldRamLen);
			return false;
		}

		return true;
	}
}

bool procManProcessResizeProcFile(ProcManProcess *process, KernelFsFileOffset newSize) {
	assert(process!=NULL);

	// Files cannot be resized while open, so close the proc file, resize it and then re-open it.
	// Note: while a process is running its in-memory proc data is the truth, so the stale copy at the start of the file does not matter.
	char procPath[KernelFsPathMax];
	procManMakeIdPath(procPath, kstrP("/tmp/proc"), procManGetPidFromProcess(process));

	kernelFsFileClose(process->procFd);
	bool result=kernelFsFileResize(procPath, newSize);
	process->procFd=kernelFsFileOpen(procPath, KernelFsFdModeRW); // left as KernelFsFdInvalid on failure

	return (result && process->procFd!=KernelFsFdInvalid);
}

bool procManProcessGetArgvNAddr(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t n, BytecodeWord *addr) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(addr!=NULL);

	// Check n is sensible
	if (n>=ARGVMAX || n>=procData->argc) {
		*addr=0;
		return true;
	}

	// Loop over args until we find the start of the one asked for
	*addr=ProcManEnvVarsVirtualOffset;
	while(n>0) {
		// Read a character
		uint8_t c;
		if (!procManProcessMemoryReadByte(process, procData, (*addr)++, &c)) {
			kernelLog(LogTypeWarning, kstrP("corrupt argvdata or ram file more generally? Process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		}

		// If hit terminator then next character will be start of a new argument
		if (c=='\0')
			--n;
	}

	return true;
}

bool procManProcessGetArgvNStr(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t n, char *str) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(str!=NULL);

	// Check n is sensible
	if (n>=ARGVMAX || n>=procData->argc) {
		strcpy(str, "");
		return true;
	}

	// Loop over args until we find the start of the one asked for
	BytecodeWord addr=ProcManEnvVarsVirtualOffset;
	while(n>0) {
		// Read a character
		uint8_t c;
		if (!procManProcessMemoryReadByte(process, procData, addr++, &c)) {
			kernelLog(LogTypeWarning, kstrP("corrupt argvdata or ram file more generally? Process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		}

		// If hit terminator then next character will be start of a new argument
		if (c=='\0')
			--n;
	}

	// Copy found argv into given str pointer
	if (!procManProcessMemoryReadStr(process, procData, addr, str, UINT16_MAX)) {
		kernelLog(LogTypeWarning, kstrP("corrupt argvdata or ram file more generally? Process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		return false;
	}

	return true;
}

static inline __attribute__((always_inline)) void procManFlashRead3(KernelFsFlashAddr addr, uint8_t *byte0, uint8_t *byte1, uint8_t *byte2) {
#ifdef ARDUINO
	// Read 3 bytes with a single setup of RAMPZ:Z (which elpm Z+ increments together)
	uint16_t z=(uint16_t)addr;
	__asm__ __volatile__ (
		"out %[rampz], %[high]\n\t"
		"elpm %[b0], Z+\n\t"
		"elpm %[b1], Z+\n\t"
		"elpm %[b2], Z+\n\t"
		: [b0] "=&r" (*byte0), [b1] "=&r" (*byte1), [b2] "=&r" (*byte2), "+z" (z)
		: [rampz] "I" (_SFR_IO_ADDR(RAMPZ)), [high] "r" ((uint8_t)(addr>>16))
	);
#else
	const uint8_t *src=(const uint8_t *)addr;
	*byte0=src[0];
	*byte1=src[1];
	*byte2=src[2];
#endif
}

static inline __attribute__((always_inline)) uint8_t procManInstructionLength(uint8_t byte0) {
	// As bytecodeInstructionParseLength, but inlined
	return (byte0<0xC8 ? 1 : (byte0<0xD0 ? 3 : ((byte0>>3)!=0x1B ? 2 : 3)));
}

static inline bool procManProcessGetInstruction(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeInstruction3Byte *instruction) {
	uint16_t ip=procData->regs[BytecodeRegisterIP];

	// Fastest path: executable is in flash so read the instruction straight from there
	if (prefetchData->flashState==ProcManPrefetchFlashYes && ip<prefetchData->flashLen-2) { // (flashLen is at least 3 if in flash)
		procManFlashRead3(prefetchData->flashAddr+ip, &(*instruction)[0], &(*instruction)[1], &(*instruction)[2]);
		procData->regs[BytecodeRegisterIP]=ip+procManInstructionLength((*instruction)[0]);
		return true;
	}

	// Fast path: whole instruction (up to 3 bytes) already in the prefetch buffer
	uint16_t bufferOffset=ip-prefetchData->baseAddr; // (wraps to a large value if ip is before the buffer)
	if (bufferOffset<prefetchData->len && prefetchData->len-bufferOffset>=3) {
		const uint8_t *src=prefetchData->buffer+bufferOffset;
		(*instruction)[0]=src[0];
		(*instruction)[1]=src[1];
		(*instruction)[2]=src[2];
		procData->regs[BytecodeRegisterIP]=ip+procManInstructionLength((*instruction)[0]);
		return true;
	}

	return procManProcessGetInstructionSlow(process, procData, prefetchData, instruction);
}

bool procManProcessGetInstructionSlow(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeInstruction3Byte *instruction) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(prefetchData!=NULL);
	assert(instruction!=NULL);

	// Executable's location not looked up yet?
	if (prefetchData->flashState==ProcManPrefetchFlashUnknown) {
		const KernelFsFlashRegion *flash=procManProgmemFlashGet(process->progmemFd);
		if (flash!=NULL && flash->len>=3) {
			prefetchData->flashAddr=flash->addr;
			prefetchData->flashLen=(flash->len<BytecodeMemoryProgmemSize ? flash->len : BytecodeMemoryProgmemSize);
			prefetchData->flashState=ProcManPrefetchFlashYes;
			if (procData->regs[BytecodeRegisterIP]<prefetchData->flashLen-2)
				return procManProcessGetInstruction(process, procData, prefetchData, instruction);
		} else
			prefetchData->flashState=ProcManPrefetchFlashNo;
	}

	// Read byte by byte, refilling the prefetch buffer as needed
	if (!procManPrefetchDataReadByte(prefetchData, process, procData, procData->regs[BytecodeRegisterIP]++, ((uint8_t *)instruction)+0))
		return false;
	BytecodeInstructionLength length=bytecodeInstructionParseLength(*instruction);
	if (length==BytecodeInstructionLength2Byte || length==BytecodeInstructionLength3Byte)
		if (!procManPrefetchDataReadByte(prefetchData, process, procData, procData->regs[BytecodeRegisterIP]++, ((uint8_t *)instruction)+1))
			return false;
	if (length==BytecodeInstructionLength3Byte)
		if (!procManPrefetchDataReadByte(prefetchData, process, procData, procData->regs[BytecodeRegisterIP]++, ((uint8_t *)instruction)+2))
			return false;
	return true;
}

bool procManProcessFastRamLookup(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData) {
	const KernelFsDirectRegion *direct=procManProcessGetDirect(process);
	if (direct==NULL)
		return false;
	KernelFsFileOffset base=ProcManProcFileEnvOffset+procData->envVarDataLen;
	if (direct->len<base)
		return false;
	KernelFsFileOffset available=direct->len-base;
	prefetchData->ram=direct->ptr+base;
	prefetchData->ramLen=(available<procData->ramLen ? available : procData->ramLen);
	return true;
}

bool procManProcessRunInstructions(ProcManProcess *process, ProcManProcessProcData *procData, ProcManExitStatus *exitStatus) {
	// This loop is kept in its own function, with few local variables, so the compiler can keep them in registers
	ProcManPrefetchData *prefetchData=&procManPrefetchData;
	procManPrefetchDataClear(prefetchData);
	uint8_t counted=0; // instructions already added to process->instructionCounter
	uint8_t instructionNum;
	for(instructionNum=0; instructionNum<procManProcessInstructionsPerTick; ++instructionNum) {
#ifndef ARDUINO
		// Update profiling info (before we update IP register)
		if (procData->regs[BytecodeRegisterIP]<BytecodeMemoryProgmemSize)
			++process->profilingCounts[procData->regs[BytecodeRegisterIP]];
#endif

		// Fetch instruction (straight from flash if possible)
		uint8_t byte0, byte1, byte2;
		BytecodeWord ip=procData->regs[BytecodeRegisterIP];
		if (prefetchData->flashState==ProcManPrefetchFlashYes && ip<prefetchData->flashLen-2) { // (flashLen is at least 3 if in flash)
			procManFlashRead3(prefetchData->flashAddr+ip, &byte0, &byte1, &byte2);
			procData->regs[BytecodeRegisterIP]=ip+procManInstructionLength(byte0);
		} else {
			BytecodeInstruction3Byte instruction;
			if (!procManProcessGetInstruction(process, procData, prefetchData, &instruction)) {
				kernelLog(LogTypeWarning, kstrP("process %u tick - could not get instruction, killing\n"), procManGetPidFromProcess(process));
				return false;
			}
			byte0=instruction[0];
			byte1=instruction[1];
			byte2=instruction[2];
		}

		// Execute instruction - common simple cases first
		ProcManFastResult fastResult=procManProcessExecInstructionFast(process, procData, byte0, byte1, byte2, prefetchData);
		if (fastResult==ProcManFastResultDone)
			continue;
		if (fastResult==ProcManFastResultError) {
			kernelLog(LogTypeWarning, kstrP("process %u tick - could not exec instruction, killing\n"), procManGetPidFromProcess(process));
			return false;
		}

		// Otherwise use the general function
		process->instructionCounter+=(uint8_t)(instructionNum+1-counted);
		counted=instructionNum+1;
		BytecodeInstruction3Byte instruction={byte0, byte1, byte2};
		if (!procManProcessExecInstruction(process, procData, instruction, prefetchData, exitStatus)) {
			if (process->state!=ProcManProcessStateExiting)
				kernelLog(LogTypeWarning, kstrP("process %u tick - could not exec instruction or returned false, killing\n"), procManGetPidFromProcess(process));
			return false;
		}
		prefetchData->ram=NULL; // instruction may have resized or moved the process' RAM

		// Has this process gone inactive? (e.g. a syscall which has to wait)
		if (process->state!=ProcManProcessStateActive) {
			++instructionNum;
			break;
		}
	}

	process->instructionCounter+=(uint8_t)(instructionNum-counted);
	assert(process->instructionCounter<procManProcessInstructionCounterMax); // we reset often enough to prevent this

	return true;
}

static inline uint8_t *procManProcessFastRamPtr(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeWord addr, uint8_t len) {
	if (addr<BytecodeMemoryRamAddr)
		return NULL;
	if (prefetchData->ram==NULL && !procManProcessFastRamLookup(process, procData, prefetchData))
		return NULL;
	uint16_t index=addr-BytecodeMemoryRamAddr;
	if (((uint32_t)index)+len>prefetchData->ramLen)
		return NULL; // e.g. beyond the end of RAM, so it needs to grow (or in the env var area)
	return prefetchData->ram+index;
}

static inline bool procManProcessFastRead(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, BytecodeWord addr, uint8_t *data, uint8_t len) {
	if (addr>=BytecodeMemoryRamAddr) {
		const uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, addr, len);
		if (ptr==NULL)
			return false;
		data[0]=ptr[0];
		if (len==2)
			data[1]=ptr[1];
		return true;
	}

	// Read-only half - only handled here if the executable is in flash
	if (prefetchData->flashState!=ProcManPrefetchFlashYes || ((uint32_t)addr)+len>prefetchData->flashLen)
		return false;
#ifdef ARDUINO
	uint32_t flashAddr=prefetchData->flashAddr+addr;
	data[0]=pgm_read_byte_far(flashAddr);
	if (len==2)
		data[1]=pgm_read_byte_far(flashAddr+1);
#else
	const uint8_t *ptr=((const uint8_t *)prefetchData->flashAddr)+addr;
	data[0]=ptr[0];
	if (len==2)
		data[1]=ptr[1];
#endif
	return true;
}

static inline ProcManFastResult procManProcessExecInstructionFast(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t byte0, uint8_t byte1, uint8_t byte2, ProcManPrefetchData *prefetchData) {
	BytecodeWord *regs=procData->regs;

	// Memory instructions (see bytecodeInstructionParse for the encodings)
	if (byte0<0xC0) {
		switch(byte0>>6) {
			case BytecodeInstructionMemoryTypeSet4:
				regs[(byte0>>4)&3]=(byte0&0xF);
				return ProcManFastResultDone;
			case BytecodeInstructionMemoryTypeLoad8: {
				uint8_t value;
				if (!procManProcessFastRead(process, procData, prefetchData, regs[byte0&7], &value, 1))
					return ProcManFastResultNotHandled;
				regs[(byte0>>3)&7]=value;
				return ProcManFastResultDone;
			}
			case BytecodeInstructionMemoryTypeStore8: {
				uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, regs[(byte0>>3)&7], 1);
				if (ptr==NULL)
					return ProcManFastResultNotHandled;
				*ptr=regs[byte0&7];
				return ProcManFastResultDone;
			}
		}
		return ProcManFastResultNotHandled;
	}

	// Misc instructions
	uint8_t type, destReg, opAReg, opBReg;
	BytecodeWord opA, opB;
	if (byte0<0xE0) {
		if (byte0>=0xD8) {
			regs[byte0&7]=(((uint16_t)byte1)<<8)|byte2; // set16
			return ProcManFastResultDone;
		}
		if (byte0>=0xD0) {
			regs[byte0&7]=byte1; // set8
			return ProcManFastResultDone;
		}
		if (byte0>=0xCC) {
			// Absolute load/store
			BytecodeWord addr=BytecodeMemoryRamAddr+((((uint16_t)(byte1&0x1F))<<8)|byte2);
			uint8_t reg=(byte1>>5);
			switch(byte0&3) {
				case BytecodeInstructionMiscTypeLoad8Abs-BytecodeInstructionMiscTypeLoad8Abs: {
					uint8_t value;
					if (!procManProcessFastRead(process, procData, prefetchData, addr, &value, 1))
						return ProcManFastResultNotHandled;
					regs[reg]=value;
					return ProcManFastResultDone;
				}
				case BytecodeInstructionMiscTypeLoad16Abs-BytecodeInstructionMiscTypeLoad8Abs: {
					uint8_t parts[2];
					if (!procManProcessFastRead(process, procData, prefetchData, addr, parts, 2))
						return ProcManFastResultNotHandled;
					regs[reg]=(((BytecodeWord)parts[0])<<8)|parts[1];
					return ProcManFastResultDone;
				}
				case BytecodeInstructionMiscTypeStore8Abs-BytecodeInstructionMiscTypeLoad8Abs: {
					uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, addr, 1);
					if (ptr==NULL)
						return ProcManFastResultNotHandled;
					*ptr=regs[reg];
					return ProcManFastResultDone;
				}
				default: { // store16
					uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, addr, 2);
					if (ptr==NULL)
						return ProcManFastResultNotHandled;
					ptr[0]=(regs[reg]>>8);
					ptr[1]=(regs[reg]&0xFF);
					return ProcManFastResultDone;
				}
			}
		}
		if (byte0>=0xC8) {
			// ALU immediate - opB is a constant
			type=(((byte0&3)<<2)|(byte1>>6));
			if (type==0) {
				// Relative call (see bytecodeInstructionParse)
				uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, regs[BytecodeRegisterSP], 2);
				if (ptr==NULL)
					return ProcManFastResultNotHandled;
				BytecodeWord ip=regs[BytecodeRegisterIP];
				ptr[0]=(ip>>8);
				ptr[1]=(ip&0xFF);
				regs[BytecodeRegisterSP]+=2;
				uint16_t offset=((((uint16_t)(byte1&0x3F))<<8)|byte2);
				if (offset & 0x2000)
					offset|=0xC000;
				regs[BytecodeRegisterIP]=ip+offset;
				return ProcManFastResultDone;
			}
			if (type==1) {
				// Branch if bit clear (see bytecodeInstructionParse)
				if (!(regs[(byte1>>3)&7] & (1u<<(byte1&7))))
					regs[BytecodeRegisterIP]+=(int8_t)byte2;
				return ProcManFastResultDone;
			}
			if ((type&0xE)==12) // 12 (syscall with id) or 13 (illegal) - see bytecodeInstructionAluTypeHasImmediateForm (types 0 and 1 are handled above; not a shift of a mask, as AVR shifts a bit at a time)
				return ProcManFastResultNotHandled;
			destReg=((byte1>>3)&7);
			opAReg=(byte1&7);
			opBReg=0;
			opA=regs[opAReg];
			opB=byte2;
			goto alu;
		}
		if (byte0==0xC0) // nop
			return ProcManFastResultDone;
		return ProcManFastResultNotHandled;
	}

	// ALU instructions
	type=((byte0>>1)&0xF);
	destReg=(((byte0&1)<<2)|(byte1>>6));
	opAReg=((byte1>>3)&7);
	opBReg=(byte1&7);
	opA=regs[opAReg];
	opB=regs[opBReg];
	alu:
	switch(type) {
		case BytecodeInstructionAluTypeInc: regs[destReg]+=(byte1&63)+1; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeDec: regs[destReg]-=(byte1&63)+1; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeAdd: regs[destReg]=opA+opB; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeSub: regs[destReg]=opA-opB; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeMul: regs[destReg]=opA*opB; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeDiv:
			if (opB==0)
				return ProcManFastResultNotHandled; // so the general function can log it and kill the process
			regs[destReg]=opA/opB;
			return ProcManFastResultDone;
		case BytecodeInstructionAluTypeXor: regs[destReg]=opA^opB; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeOr: regs[destReg]=opA|opB; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeAnd: regs[destReg]=opA&opB; return ProcManFastResultDone;
		case BytecodeInstructionAluTypeShiftLeft: regs[destReg]=(opB<16 ? opA<<opB : 0); return ProcManFastResultDone;
		case BytecodeInstructionAluTypeShiftRight: regs[destReg]=(opB<16 ? opA>>opB : 0); return ProcManFastResultDone;
		case BytecodeInstructionAluTypeCmp:
		case BytecodeInstructionAluTypeCmpSigned: {
			// See procManProcessExecInstructionAlu
			BytecodeWord rawA=opA;
			if (type==BytecodeInstructionAluTypeCmpSigned) {
				opA^=0x8000u;
				opB^=0x8000u;
			}
			uint8_t result;
			if (opA==opB)
				result=(1u<<BytecodeInstructionAluCmpBitEqual)|(1u<<BytecodeInstructionAluCmpBitLessEqual)|(1u<<BytecodeInstructionAluCmpBitGreaterEqual);
			else if (opA<opB)
				result=(1u<<BytecodeInstructionAluCmpBitNotEqual)|(1u<<BytecodeInstructionAluCmpBitLessThan)|(1u<<BytecodeInstructionAluCmpBitLessEqual);
			else
				result=(1u<<BytecodeInstructionAluCmpBitNotEqual)|(1u<<BytecodeInstructionAluCmpBitGreaterThan)|(1u<<BytecodeInstructionAluCmpBitGreaterEqual);
			result|=(rawA==0 ? (1u<<BytecodeInstructionAluCmpBitEqualZero) : (1u<<BytecodeInstructionAluCmpBitNotEqualZero));
			regs[destReg]=result;
			return ProcManFastResultDone;
		}
		case BytecodeInstructionAluTypeSkipCmp:
			if (!bytecodeSkipCmpCondHolds(destReg, opA, opB))
				return ProcManFastResultDone;
			opBReg=0; // skip exactly one instruction
			goto skip;
		case BytecodeInstructionAluTypeSkip:
			if (regs[destReg] & (1u<<opAReg)) {
				skip:
				for(uint8_t i=0; i<=opBReg; ++i) {
					// Only the first byte is needed to find each instruction's length
					BytecodeWord ip=regs[BytecodeRegisterIP];
					if (prefetchData->flashState==ProcManPrefetchFlashYes && ip<prefetchData->flashLen) {
#ifdef ARDUINO
						uint8_t skippedByte0=pgm_read_byte_far(prefetchData->flashAddr+ip);
#else
						uint8_t skippedByte0=((const uint8_t *)prefetchData->flashAddr)[ip];
#endif
						regs[BytecodeRegisterIP]=ip+procManInstructionLength(skippedByte0);
					} else {
						BytecodeInstruction3Byte skippedInstruction;
						if (!procManProcessGetInstruction(process, procData, prefetchData, &skippedInstruction))
							return ProcManFastResultError;
					}
				}
			}
			return ProcManFastResultDone;
		case BytecodeInstructionAluTypeExtra:
			switch(opBReg) {
				case BytecodeInstructionAluExtraTypeNot:
					regs[destReg]=~opA;
					return ProcManFastResultDone;
				case BytecodeInstructionAluExtraTypeLoad16: {
					uint8_t parts[2];
					if (!procManProcessFastRead(process, procData, prefetchData, opA, parts, 2))
						return ProcManFastResultNotHandled;
					regs[destReg]=(((BytecodeWord)parts[0])<<8)|parts[1];
					return ProcManFastResultDone;
				}
				case BytecodeInstructionAluExtraTypeStore16:
				case BytecodeInstructionAluExtraTypePush16: {
					uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, regs[destReg], 2);
					if (ptr==NULL)
						return ProcManFastResultNotHandled;
					ptr[0]=(opA>>8);
					ptr[1]=(opA&0xFF);
					if (opBReg==BytecodeInstructionAluExtraTypePush16)
						regs[destReg]+=2;
					return ProcManFastResultDone;
				}
				case BytecodeInstructionAluExtraTypePop16: {
					const uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, opA-2, 2);
					if (ptr==NULL)
						return ProcManFastResultNotHandled;
					regs[opAReg]=opA-2;
					regs[destReg]=(((BytecodeWord)ptr[0])<<8)|ptr[1];
					return ProcManFastResultDone;
				}
				case BytecodeInstructionAluExtraTypeCall: {
					uint8_t *ptr=procManProcessFastRamPtr(process, procData, prefetchData, opA, 2);
					if (ptr==NULL)
						return ProcManFastResultNotHandled;
					BytecodeWord ip=regs[BytecodeRegisterIP];
					ptr[0]=(ip>>8);
					ptr[1]=(ip&0xFF);
					regs[opAReg]=opA+2;
					regs[BytecodeRegisterIP]=regs[destReg];
					return ProcManFastResultDone;
				}
			}
			return ProcManFastResultNotHandled;
	}

	return ProcManFastResultNotHandled;
}

static inline bool procManProcessExecSyscallInstruction(ProcManProcess *process, ProcManProcessProcData *procData, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus) {
	// exec is handled separately, as loading a program can need a deep stack (e.g. reading a FAT volume on an SD card on a partition), so procManProcessExecSyscall's large frame should not be underneath it
	if (procData->regs[0]==BytecodeSyscallIdExec || procData->regs[0]==BytecodeSyscallIdExec2) {
		procManPrefetchDataClear(prefetchData); // the prefetched instructions may be from the old executable
		return procManProcessExecSyscallExec(process, procData);
	}
	return procManProcessExecSyscall(process, procData, exitStatus);
}

bool procManProcessExecInstruction(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeInstruction3Byte instruction, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(prefetchData!=NULL);
	assert(exitStatus!=NULL);

	// Syscalls are by far the most common instruction to get here, so recognise them without a full parse
	if (instruction[0]==0xC1 || (instruction[0]==0xCB && instruction[1]<0x40)) { // syscall, or syscall with id (see bytecodeInstructionParse)
		if (instruction[0]==0xCB)
			procData->regs[0]=((((uint16_t)instruction[1])<<8)|instruction[2]);
		return procManProcessExecSyscallInstruction(process, procData, prefetchData, exitStatus);
	}

	// Parse instruction
	BytecodeInstructionInfo info;
	bytecodeInstructionParse(&info, instruction);

	// Execute instruction
	switch(info.type) {
		case BytecodeInstructionTypeMemory:
			return procManProcessExecInstructionMemory(process, procData, &info, exitStatus);
		break;
		case BytecodeInstructionTypeAlu:
			return procManProcessExecInstructionAlu(process, procData, &info, prefetchData, exitStatus);
		break;
		case BytecodeInstructionTypeMisc:
			return procManProcessExecInstructionMisc(process, procData, &info, prefetchData, exitStatus);
		break;
	}

	kernelLog(LogTypeWarning, kstrP("invalid instruction type %i, process %u (%s), killing\n"), info.type, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
	return false;
}

bool procManProcessExecInstructionMemory(ProcManProcess *process, ProcManProcessProcData *procData, const BytecodeInstructionInfo *info, ProcManExitStatus *exitStatus) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(info!=NULL);
	assert(exitStatus!=NULL);

	switch(info->d.memory.type) {
		case BytecodeInstructionMemoryTypeStore8:
			if (!procManProcessMemoryWriteByte(process, procData, procData->regs[info->d.memory.destReg], procData->regs[info->d.memory.srcReg])) {
				kernelLog(LogTypeWarning, kstrP("failed during store8 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		break;
		case BytecodeInstructionMemoryTypeLoad8: {
			uint8_t value;
			if (!procManProcessMemoryReadByte(process, procData, procData->regs[info->d.memory.srcReg], &value)) {
				kernelLog(LogTypeWarning, kstrP("failed during load8 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[info->d.memory.destReg]=value;
			return true;
		} break;
		case BytecodeInstructionMemoryTypeSet4: {
			procData->regs[info->d.memory.destReg]=info->d.memory.set4Value;
			return true;
		} break;
	}

	kernelLog(LogTypeWarning, kstrP("invalid memory instruction type %i, process %u (%s), killing\n"), info->d.memory.type, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
	return false;
}

bool procManProcessExecInstructionAlu(ProcManProcess *process, ProcManProcessProcData *procData, const BytecodeInstructionInfo *info, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(info!=NULL);
	assert(prefetchData!=NULL);
	assert(exitStatus!=NULL);

	BytecodeWord opA=procData->regs[info->d.alu.opAReg];
	BytecodeWord opB=(info->d.alu.immediate ? info->d.alu.immediateValue : procData->regs[info->d.alu.opBReg]);
	switch(info->d.alu.type) {
		case BytecodeInstructionAluTypeInc:
			procData->regs[info->d.alu.destReg]+=info->d.alu.incDecValue;
			return true;
		break;
		case BytecodeInstructionAluTypeDec:
			procData->regs[info->d.alu.destReg]-=info->d.alu.incDecValue;
			return true;
		break;
		case BytecodeInstructionAluTypeAdd:
			procData->regs[info->d.alu.destReg]=opA+opB;
			return true;
		break;
		case BytecodeInstructionAluTypeSub:
			procData->regs[info->d.alu.destReg]=opA-opB;
			return true;
		break;
		case BytecodeInstructionAluTypeMul:
			procData->regs[info->d.alu.destReg]=opA*opB;
			return true;
		break;
		case BytecodeInstructionAluTypeDiv:
			if (opB==0) {
				kernelLog(LogTypeWarning, kstrP("division by zero, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[info->d.alu.destReg]=opA/opB;
			return true;
		break;
		case BytecodeInstructionAluTypeXor:
			procData->regs[info->d.alu.destReg]=opA^opB;
			return true;
		break;
		case BytecodeInstructionAluTypeOr:
			procData->regs[info->d.alu.destReg]=opA|opB;
			return true;
		break;
		case BytecodeInstructionAluTypeAnd:
			procData->regs[info->d.alu.destReg]=opA&opB;
			return true;
		break;
		case BytecodeInstructionAluTypeCmp:
		case BytecodeInstructionAluTypeCmpSigned: {
			// For a signed comparison flip the sign bits, which maps -32768..32767 onto 0..65535 in order (the zero tests use the original value)
			BytecodeWord rawA=opA;
			if (info->d.alu.type==BytecodeInstructionAluTypeCmpSigned) {
				opA^=0x8000u;
				opB^=0x8000u;
			}
			BytecodeWord *d=&procData->regs[info->d.alu.destReg];
			*d=0;
			*d|=(opA==opB)<<BytecodeInstructionAluCmpBitEqual;
			*d|=(rawA==0)<<BytecodeInstructionAluCmpBitEqualZero;
			*d|=(opA!=opB)<<BytecodeInstructionAluCmpBitNotEqual;
			*d|=(rawA!=0)<<BytecodeInstructionAluCmpBitNotEqualZero;
			*d|=(opA<opB)<<BytecodeInstructionAluCmpBitLessThan;
			*d|=(opA<=opB)<<BytecodeInstructionAluCmpBitLessEqual;
			*d|=(opA>opB)<<BytecodeInstructionAluCmpBitGreaterThan;
			*d|=(opA>=opB)<<BytecodeInstructionAluCmpBitGreaterEqual;
			return true;
		} break;
		case BytecodeInstructionAluTypeShiftLeft:
			procData->regs[info->d.alu.destReg]=(opB<16 ? opA<<opB : 0);
			return true;
		break;
		case BytecodeInstructionAluTypeShiftRight:
			procData->regs[info->d.alu.destReg]=(opB<16 ? opA>>opB : 0);
			return true;
		break;
		case BytecodeInstructionAluTypeSkip:
		case BytecodeInstructionAluTypeSkipCmp: {
			bool doSkip=(info->d.alu.type==BytecodeInstructionAluTypeSkip ? (procData->regs[info->d.alu.destReg] & (1u<<info->d.alu.opAReg))!=0 : bytecodeSkipCmpCondHolds(info->d.alu.destReg, opA, opB));
			if (doSkip) {
				// Skip next n instructions (always one for skipcmp)
				uint8_t skipDist=(info->d.alu.type==BytecodeInstructionAluTypeSkip ? info->d.alu.opBReg+1 : 1);
				for(uint8_t i=0; i<skipDist; ++i) {
					BytecodeInstruction3Byte skippedInstruction;
					if (!procManProcessGetInstruction(process, procData, prefetchData, &skippedInstruction)) {
						kernelLog(LogTypeWarning, kstrP("could not skip instruction (initial skip dist %u), process %u (%s), killing\n"), skipDist, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
				}
			}
			return true;
		} break;
		case BytecodeInstructionAluTypeExtra: {
			switch((BytecodeInstructionAluExtraType)info->d.alu.opBReg) {
				case BytecodeInstructionAluExtraTypeNot:
					procData->regs[info->d.alu.destReg]=~opA;
					return true;
				break;
				case BytecodeInstructionAluExtraTypeStore16: {
					BytecodeWord destAddr=procData->regs[info->d.alu.destReg];
					if (!procManProcessMemoryWriteWord(process, procData, destAddr, opA)) {
						kernelLog(LogTypeWarning, kstrP("failed during store16 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					return true;
				} break;
				case BytecodeInstructionAluExtraTypeLoad16: {
					BytecodeWord srcAddr=procData->regs[info->d.alu.opAReg];
					if (!procManProcessMemoryReadWord(process, procData, srcAddr, &procData->regs[info->d.alu.destReg])) {
						kernelLog(LogTypeWarning, kstrP("failed during load16 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					return true;
				} break;
				case BytecodeInstructionAluExtraTypePush16: {
					BytecodeWord destAddr=procData->regs[info->d.alu.destReg];
					if (!procManProcessMemoryWriteWord(process, procData, destAddr, opA)) {
						kernelLog(LogTypeWarning, kstrP("failed during push16 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					procData->regs[info->d.alu.destReg]+=2;
					return true;
				} break;
				case BytecodeInstructionAluExtraTypePop16: {
					procData->regs[info->d.alu.opAReg]-=2;
					BytecodeWord srcAddr=procData->regs[info->d.alu.opAReg];
					if (!procManProcessMemoryReadWord(process, procData, srcAddr, &procData->regs[info->d.alu.destReg])) {
						kernelLog(LogTypeWarning, kstrP("failed during load16 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					return true;
				} break;
				case BytecodeInstructionAluExtraTypeCall: {
					// Push return address
					if (!procManProcessMemoryWriteWord(process, procData, opA, procData->regs[BytecodeRegisterIP])) {
						kernelLog(LogTypeWarning, kstrP("failed during call instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					procData->regs[info->d.alu.opAReg]+=2;

					// Jump to call address
					procData->regs[BytecodeRegisterIP]=procData->regs[info->d.alu.destReg];

					return true;
				} break;
				case BytecodeInstructionAluExtraTypeXchg8: {
					uint8_t memValue;
					if (!procManProcessMemoryReadByte(process, procData, procData->regs[info->d.alu.destReg], &memValue)) {
						kernelLog(LogTypeWarning, kstrP("failed during xchg8 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					uint8_t regValue=(procData->regs[info->d.alu.opAReg] & 0xFF);
					if (!procManProcessMemoryWriteByte(process, procData, procData->regs[info->d.alu.destReg], regValue)) {
						kernelLog(LogTypeWarning, kstrP("failed during xchg8 instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
						return false;
					}
					procData->regs[info->d.alu.opAReg]=memValue;
					return true;
				} break;
				case BytecodeInstructionAluExtraTypeClz: {
					BytecodeWord srcValue=procData->regs[info->d.alu.opAReg];
					procData->regs[info->d.alu.destReg]=clz16(srcValue);
					return true;
				} break;
			}

			kernelLog(LogTypeWarning, kstrP("unknown alu extra instruction, type %u, process %u (%s), killing\n"), info->d.alu.opBReg, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		} break;
	}

	kernelLog(LogTypeWarning, kstrP("unknown alu instruction type %i, process %u (%s), killing\n"), info->d.alu.type, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
	return false;
}

bool procManProcessExecInstructionMisc(ProcManProcess *process, ProcManProcessProcData *procData, const BytecodeInstructionInfo *info, ProcManPrefetchData *prefetchData, ProcManExitStatus *exitStatus) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(info!=NULL);
	assert(prefetchData!=NULL);
	assert(exitStatus!=NULL);

	switch(info->d.misc.type) {
		case BytecodeInstructionMiscTypeNop:
			return true;
		break;
		case BytecodeInstructionMiscTypeSyscallId:
			procData->regs[0]=info->d.misc.d.syscallId;
			// fall through
		case BytecodeInstructionMiscTypeSyscall:
			return procManProcessExecSyscallInstruction(process, procData, prefetchData, exitStatus); // (normally handled by procManProcessExecInstruction before getting here)
		break;
		case BytecodeInstructionMiscTypeIllegal:
			kernelLog(LogTypeWarning, kstrP("illegal instruction, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		break;
		case BytecodeInstructionMiscTypeClearInstructionCache:
			procManPrefetchDataClear(prefetchData);
			return true;
		break;
		case BytecodeInstructionMiscTypeDebug:
			procManProcessDebug(process, procData);
			return true;
		break;
		case BytecodeInstructionMiscTypeSet8:
			procData->regs[info->d.misc.d.set8.destReg]=info->d.misc.d.set8.value;
			return true;
		break;
		case BytecodeInstructionMiscTypeSet16:
			procData->regs[info->d.misc.d.set16.destReg]=info->d.misc.d.set16.value;
			return true;
		break;
		case BytecodeInstructionMiscTypeLoad8Abs: {
			uint8_t value;
			if (!procManProcessMemoryReadByte(process, procData, info->d.misc.d.abs.addr, &value)) {
				kernelLog(LogTypeWarning, kstrP("failed during load8 (absolute) instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[info->d.misc.d.abs.reg]=value;
			return true;
		} break;
		case BytecodeInstructionMiscTypeLoad16Abs:
			if (!procManProcessMemoryReadWord(process, procData, info->d.misc.d.abs.addr, &procData->regs[info->d.misc.d.abs.reg])) {
				kernelLog(LogTypeWarning, kstrP("failed during load16 (absolute) instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		break;
		case BytecodeInstructionMiscTypeStore8Abs:
			if (!procManProcessMemoryWriteByte(process, procData, info->d.misc.d.abs.addr, procData->regs[info->d.misc.d.abs.reg])) {
				kernelLog(LogTypeWarning, kstrP("failed during store8 (absolute) instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		break;
		case BytecodeInstructionMiscTypeStore16Abs:
			if (!procManProcessMemoryWriteWord(process, procData, info->d.misc.d.abs.addr, procData->regs[info->d.misc.d.abs.reg])) {
				kernelLog(LogTypeWarning, kstrP("failed during store16 (absolute) instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		break;
		case BytecodeInstructionMiscTypeBranchBitClear:
			if (!(procData->regs[info->d.misc.d.branch.reg] & (1u<<info->d.misc.d.branch.bit)))
				procData->regs[BytecodeRegisterIP]+=info->d.misc.d.branch.offset;
			return true;
		break;
		case BytecodeInstructionMiscTypeCallRel: {
			// Push return address then jump
			BytecodeWord ip=procData->regs[BytecodeRegisterIP];
			if (!procManProcessMemoryWriteWord(process, procData, procData->regs[BytecodeRegisterSP], ip)) {
				kernelLog(LogTypeWarning, kstrP("failed during call (relative) instruction execution, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[BytecodeRegisterSP]+=2;
			procData->regs[BytecodeRegisterIP]=ip+(uint16_t)info->d.misc.d.callRelOffset;
			return true;
		} break;
	}

	kernelLog(LogTypeWarning, kstrP("unknown misc instructon type %i, process %u (%s), killing\n"), info->d.misc.type, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
	return false;
}

STATICASSERT(kernelRemountCopyBufferSize<=256); // this is for the kernelRemountWithBuffer call in Remount syscall handling
bool procManProcessExecSyscallExec(ProcManProcess *process, ProcManProcessProcData *procData) {
	if (procData->regs[0]==BytecodeSyscallIdExec) {
		if (!procManProcessExec(process, procData)) {
			kernelLog(LogTypeWarning, kstrP("failed during exec syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		}
	} else {
		if (!procManProcessExec2(process, procData)) {
			kernelLog(LogTypeWarning, kstrP("failed during exec2 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		}
	}
	return true;
}

bool procManProcessExecSyscall(ProcManProcess *process, ProcManProcessProcData *procData, ProcManExitStatus *exitStatus) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(exitStatus!=NULL);

	uint16_t syscallId=procData->regs[0];
	switch(syscallId) {
		case BytecodeSyscallIdExit:
			*exitStatus=procData->regs[1];
			kernelLog(LogTypeInfo, kstrP("exit syscall from process %u (%s), status %u, updating state\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), *exitStatus);
			process->state=ProcManProcessStateExiting;
			return false;
		break;
		case BytecodeSyscallIdGetPid:
			procData->regs[0]=procManGetPidFromProcess(process);
			return true;
		break;
		case BytecodeSyscallIdGetArgC:
			procData->regs[0]=procData->argc;
			return true;
		break;
		case BytecodeSyscallIdGetArgVN: {
			uint8_t n=procData->regs[1];

			if (!procManProcessGetArgvNAddr(process, procData, n, &procData->regs[0])) {
				kernelLog(LogTypeWarning, kstrP("failed during exec getargvn, n=%u, process %u (%s), killing\n"), n, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdFork:
			procManProcessFork(process, procData);
			return true;
		break;
		case BytecodeSyscallIdWaitPid: {
			BytecodeWord waitPid=procData->regs[1];
			BytecodeWord timeout=procData->regs[2];

			// If given pid does not represent a process, return immediately - with its exit status if it has already exited (and not been waited for)
			if (waitPid>=ProcManPidMax || procManGetProcessByPid(waitPid)==NULL) {
				procData->regs[0]=ProcManExitStatusNoProcess;
				if (waitPid<ProcManPidMax && procManData.processes[waitPid].state==ProcManProcessStateExited) {
					procData->regs[0]=procManData.processes[waitPid].stateData.exited.status;
					procManData.processes[waitPid].state=ProcManProcessStateUnused;
				}
			} else {
				// Otherwise indicate process is waiting for this pid to die
				process->state=ProcManProcessStateWaitingWaitpid;
				process->stateData.waitingWaitpid.pid=waitPid;
				process->stateData.waitingWaitpid.timeoutTime=(timeout>0 ? ktimeGetMonotonicMs()+timeout*1000llu : 0);
			}

			return true;
		} break;
		case BytecodeSyscallIdGetPidPath: {
			ProcManPid pid=procData->regs[1];
			BytecodeWord bufAddr=procData->regs[2];

			ProcManProcess *qProcess=procManGetProcessByPid(pid);
			if (qProcess!=NULL) {
				const char *execPath=procManGetExecPathFromProcess(qProcess);
				if (!procManProcessMemoryWriteStr(process, procData, bufAddr, execPath)) {
					kernelLog(LogTypeWarning, kstrP("failed during getpidpath syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				procData->regs[0]=1;
			} else
				procData->regs[0]=0;

			return true;
		} break;
		case BytecodeSyscallIdGetPidState: {
			ProcManPid pid=procData->regs[1];
			BytecodeWord bufAddr=procData->regs[2];

			ProcManProcess *qProcess=procManGetProcessByPid(pid);
			if (qProcess!=NULL) {
				KStr kstr=kstrP("???");
				switch(qProcess->state) {
					case ProcManProcessStateUnused:
					case ProcManProcessStateExited:
						kstr=kstrP("unused");
					break;
					case ProcManProcessStateActive:
						kstr=kstrP("active");
					break;
					case ProcManProcessStateWaitingWaitpid:
					case ProcManProcessStateWaitingRead:
					case ProcManProcessStateWaitingRead32:
					case ProcManProcessStateWaitingWrite:
					case ProcManProcessStateWaitingWrite32:
					case ProcManProcessStateWaitingReadLine:
						kstr=kstrP("waiting");
					break;
					case ProcManProcessStateExiting:
						kstr=kstrP("exiting");
					break;
				}
				char str[8];
				kstrStrcpy(str, kstr);
				if (!procManProcessMemoryWriteStr(process, procData, bufAddr, str)) {
					kernelLog(LogTypeWarning, kstrP("failed during getpidstate syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				procData->regs[0]=1;
			} else
				procData->regs[0]=0;

			return true;
		} break;
		case BytecodeSyscallIdGetAllCpuCounts: {
			BytecodeWord bufAddr=procData->regs[1];
			for(ProcManPid i=0; i<ProcManPidMax; ++i) {
				ProcManProcess *qProcess=procManGetProcessByPid(i);
				uint16_t value;
				if (qProcess!=NULL)
					value=qProcess->instructionCounter;
				else
					value=0;
				if (!procManProcessMemoryWriteWord(process, procData, bufAddr, value)) {
					kernelLog(LogTypeWarning, kstrP("failed during getallcpucounts syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				bufAddr+=2;
			}

			return true;
		} break;
		case BytecodeSyscallIdKill: {
			// Check pid is in range before converting to ProcManPid (which is smaller than a register)
			if (procData->regs[1]>=ProcManPidMax) {
				kernelLog(LogTypeWarning, kstrP("process %u - kill syscall directed at bad pid %u\n"), procManGetPidFromProcess(process), procData->regs[1]);
				return true;
			}

			ProcManPid pid=procData->regs[1];
			kernelLog(LogTypeInfo, kstrP("process %u - kill syscall directed at %u\n"), procManGetPidFromProcess(process), pid);
			if (pid!=0) // do not allow killing init
				procManProcessKill(pid, ProcManExitStatusKilled, (pid==procManGetPidFromProcess(process) ? procData : NULL));

			return true;
		} break;
		case BytecodeSyscallIdSignal: {
			// Check pid and signal id are in range before converting to smaller types
			if (procData->regs[1]>=ProcManPidMax || procData->regs[2]>=BytecodeSignalIdNB) {
				kernelLog(LogTypeWarning, kstrP("process %u - signal syscall given bad pid %u or signal id %u\n"), procManGetPidFromProcess(process), procData->regs[1], procData->regs[2]);
				return true;
			}

			ProcManPid targetPid=procData->regs[1];
			BytecodeSignalId signalId=procData->regs[2];

			// Special case for suicide signal sent to init
			if (targetPid==0 && signalId==BytecodeSignalIdSuicide) {
				kernelLog(LogTypeWarning, kstrP("process %u - warning cannot send signal 'suicide' to init (target pid=%u)\n"), procManGetPidFromProcess(process), targetPid);
				return true;
			}

			// Otherwise standard target and signal
			procManProcessSendSignal(targetPid, signalId);

			return true;
		} break;
		case BytecodeSyscallIdGetPidFdN: {
			// Grab arguments
			ProcManPid pid=procData->regs[1];
			ProcManLocalFd localFd=procData->regs[2];

			// Bad pid or localFd?
			if (pid>=ProcManPidMax || localFd==ProcManLocalFdInvalid || localFd>=ProcManMaxFds) {
				procData->regs[0]=KernelFsFdInvalid;
				return true;
			}

			// If pid represents program making the syscall then all data is already loaded
			// Otherwise we have to load proc data for given pid
			if (pid==procManGetPidFromProcess(process))
				procData->regs[0]=procData->fds[localFd-1];
			else
				procData->regs[0]=procManProcessGetGlobalFdFromLocalWithPid(pid, localFd);

			return true;
		} break;
		case BytecodeSyscallIdGetPidRam: {
			BytecodeWord pid=procData->regs[1];
			ProcManProcess *qProcess=procManGetProcessByPid(pid);
			if (qProcess!=NULL) {
				uint8_t qEnvVarDataLen;
				uint16_t qRamLen;
				if (!procManProcessLoadProcDataEnvVarDataLen(qProcess, &qEnvVarDataLen) ||
				    !procManProcessLoadProcDataRamLen(qProcess, &qRamLen)) {
					kernelLog(LogTypeWarning, kstrP("process %u getpid %u - could not load q proc fields\n"), pid, procManGetPidFromProcess(qProcess));
					procData->regs[0]=0;
				} else
					procData->regs[0]=sizeof(ProcManProcessProcData)+qEnvVarDataLen+qRamLen;
			} else
				procData->regs[0]=0;

			return true;
		} break;
		case BytecodeSyscallIdRead: {
			ProcManLocalFd localFd=procData->regs[1];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during read syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Check if would block
			if (!kernelFsFileCanRead(globalFd)) {
				// Reading would block - so enter waiting state until data becomes available.
				process->state=ProcManProcessStateWaitingRead;
				process->stateData.waitingRead.globalFd=globalFd;
				return true;
			}

			// Otherwise read as normal (stopping before we would block)
			if (!procManProcessRead(process, procData)) {
				kernelLog(LogTypeWarning, kstrP("failed during read syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdWrite: {
			ProcManLocalFd localFd=procData->regs[1];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during write syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Check if would block
			if (!kernelFsFileCanWrite(globalFd)) {
				// Writing would block - so enter waiting state until space becomes available.
				process->state=ProcManProcessStateWaitingWrite;
				process->stateData.waitingWrite.globalFd=globalFd;
				process->stateData.waitingWrite.written=0;
				return true;
			}

			// Otherwise write as normal (waiting if we would block part way through)
			process->stateData.waitingWrite.written=0;
			if (!procManProcessWrite(process, procData)) {
				kernelLog(LogTypeWarning, kstrP("failed during write syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdOpen: {
			BytecodeWord pathAddr=procData->regs[1];
			BytecodeWord mode=procData->regs[2]; // we use BytecodeWord type here instead of KernelFsFdMode in case value does not fit in 8 bits

			// Check if mode is valid
			if (!procManOpenModeIsValid(mode)) {
				procData->regs[0]=ProcManLocalFdInvalid;
				return true;
			}

			// Read path from user space
			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during open syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			// Attempt to open file (adding to fd table etc)
			procData->regs[0]=procManProcessOpenFile(process, procData, path, mode);

			return true;
		} break;
		case BytecodeSyscallIdMkdir: {
			uint16_t pathAddr=procData->regs[1];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during mkdir syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			procData->regs[0]=kernelFsDirectoryCreate(path);

			return true;
		} break;
		case BytecodeSyscallIdRename: {
			// (paths go in scratch buffers, to keep this function's stack frame small)
			if (!procManProcessMemoryReadPathAbs(process, procData, procData->regs[1], procManScratchBufPath0) || !procManProcessMemoryReadPathAbs(process, procData, procData->regs[2], procManScratchBufPath1)) {
				kernelLog(LogTypeWarning, kstrP("failed during rename syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(procManScratchBufPath0);
			kernelFsPathNormalise(procManScratchBufPath1);

			procData->regs[0]=(kernelFsPathIsValid(procManScratchBufPath0) && kernelFsPathIsValid(procManScratchBufPath1) && kernelFsFileRename(procManScratchBufPath0, procManScratchBufPath1));

			return true;
		} break;
		case BytecodeSyscallIdGetVolumeN: {
			bool writable;
			if (!kernelFsGetVolumeN(procData->regs[1], procManScratchBufPath0, &writable)) {
				procData->regs[0]=0;
				return true;
			}
			if (!procManProcessMemoryWriteStr(process, procData, procData->regs[2], procManScratchBufPath0)) {
				kernelLog(LogTypeWarning, kstrP("failed during getvolumen syscall, could not write path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[0]=(writable ? 2 : 1);

			return true;
		} break;
		case BytecodeSyscallIdGetVolumeSpace: {
			if (!procManProcessMemoryReadPathAbs(process, procData, procData->regs[1], procManScratchBufPath0)) {
				kernelLog(LogTypeWarning, kstrP("failed during getvolumespace syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(procManScratchBufPath0);

			uint32_t total, free;
			if (!kernelFsPathIsValid(procManScratchBufPath0) || !kernelFsGetVolumeSpace(procManScratchBufPath0, &total, &free)) {
				procData->regs[0]=0;
				return true;
			}
			if (!procManProcessMemoryWriteDoubleWord(process, procData, procData->regs[2], total) || !procManProcessMemoryWriteDoubleWord(process, procData, procData->regs[2]+4, free)) {
				kernelLog(LogTypeWarning, kstrP("failed during getvolumespace syscall, could not write result, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[0]=1;

			return true;
		} break;
		case BytecodeSyscallIdOpenAt: {
			ProcManLocalFd dirLocalFd=procData->regs[1];
			uint16_t pathAddr=procData->regs[2];
			BytecodeWord mode=procData->regs[3]; // we use BytecodeWord type here instead of KernelFsFdMode in case value does not fit in 8 bits

			procData->regs[0]=ProcManLocalFdInvalid;

			// Check if mode is valid
			if (!procManOpenModeIsValid(mode))
				return true;

			// Read path, relative to the given directory unless absolute
			char path[KernelFsPathMax];
			uint8_t firstChar;
			if (!procManProcessMemoryReadByte(process, procData, pathAddr, &firstChar)) {
				kernelLog(LogTypeWarning, kstrP("failed during openat syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			if (firstChar=='/') {
				if (!procManProcessMemoryReadPath(process, procData, pathAddr, path)) {
					kernelLog(LogTypeWarning, kstrP("failed during openat syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
			} else {
				// Grab directory's path from the fd table
				KernelFsFd dirGlobalFd=procManProcessGetGlobalFdFromLocal(process, procData, dirLocalFd);
				if (dirGlobalFd==KernelFsFdInvalid) {
					kernelLog(LogTypeWarning, kstrP("openat syscall failed, local dir fd %u not open, process %u (%s)\n"), dirLocalFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return true;
				}
				kstrStrcpy(path, kernelFsGetFilePath(dirGlobalFd));
				if (!kernelFsFileIsDir(path)) {
					kernelLog(LogTypeWarning, kstrP("openat syscall failed, local fd %u ('%s') is not a directory, process %u (%s)\n"), dirLocalFd, path, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return true;
				}

				// Append relative path
				if (!procManProcessMemoryReadPathAppend(process, procData, pathAddr, path)) {
					kernelLog(LogTypeWarning, kstrP("failed during openat syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
			}
			kernelFsPathNormalise(path);

			// Attempt to open file (adding to fd table etc)
			procData->regs[0]=procManProcessOpenFile(process, procData, path, mode);

			return true;
		} break;
		case BytecodeSyscallIdClose: {
			ProcManLocalFd localFd=procData->regs[1];

			// Close file (and remove from fd table etc)
			procManProcessCloseFile(process, procData, localFd);

			return true;
		} break;
		case BytecodeSyscallIdDirGetChildN: {
			ProcManLocalFd localFd=procData->regs[1];
			BytecodeWord childNum=procData->regs[2];
			uint16_t bufAddr=procData->regs[3];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during dirgetchildn syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Get nth child
			char childPath[KernelFsPathMax];
			procData->regs[0]=kernelFsDirectoryGetChild(globalFd, childNum, childPath);
			if (procData->regs[0] && !procManProcessMemoryWriteStr(process, procData, bufAddr, childPath)) {
				kernelLog(LogTypeWarning, kstrP("failed during dirgetchildn syscall, local fd %u, global fd %u process %u (%s), killing\n"), localFd, globalFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdGetPath: {
			ProcManLocalFd localFd=procData->regs[1];
			uint16_t bufAddr=procData->regs[2];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during getpath syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Grab file path
			assert(!kstrIsNull(kernelFsGetFilePath(globalFd)));
			kstrStrcpy(procManScratchBufPath2, kernelFsGetFilePath(globalFd));

			// Write path into process memory
			if (!procManProcessMemoryWriteStr(process, procData, bufAddr, procManScratchBufPath2)) {
				kernelLog(LogTypeWarning, kstrP("failed during getpath syscall, localFd %u, globalFd %u, process %u (%s), killing\n"), localFd, globalFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[0]=1;

			return true;
		} break;
		case BytecodeSyscallIdResizeFile: {
			// Grab path and new size
			uint16_t pathAddr=procData->regs[1];
			KernelFsFileOffset newSize=procData->regs[2];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
					kernelLog(LogTypeWarning, kstrP("failed during resizefile syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			// Resize (or create if does not exist)
			if (!kernelFsPathIsValid(path))
				procData->regs[0]=0;
			else if (kernelFsFileExists(path))
				procData->regs[0]=kernelFsFileResize(path, newSize);
			else
				procData->regs[0]=kernelFsFileCreateWithSize(path, newSize);

			return true;
		} break;
		case BytecodeSyscallIdGetFileLen: {
			uint16_t pathAddr=procData->regs[1];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during getfilelen syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			if (kernelFsPathIsValid(path)) {
				KernelFsFileOffset fileLen=kernelFsFileGetLen(path);
				if (fileLen>65535)
					fileLen=65535;
				procData->regs[0]=fileLen;
			} else
				procData->regs[0]=0;

			return true;
		} break;
		case BytecodeSyscallIdTryReadByte: {
			ProcManLocalFd localFd=procData->regs[1];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during tryreadbyte syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=256;
				return true;
			}

			// Save terminal settings and change to avoid waiting for newline
			// We do this incase the given fd ends up depending on /dev/ttyS0, either directly or indirectly.
			bool prevBlocking=ttyGetBlocking();
			ttySetBlocking(false);

			// Attempt to read
			uint8_t value;
			KernelFsFileOffset readResult=kernelFsFileReadOffset(globalFd, 0, &value, 1);

			// Restore terminal settings
			ttySetBlocking(prevBlocking);

			// Set result in r0
			if (readResult==1)
				procData->regs[0]=value;
			else
				procData->regs[0]=256;

			return true;
		} break;
		case BytecodeSyscallIdIsDir: {
			uint16_t pathAddr=procData->regs[1];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during isdir syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);
			procData->regs[0]=kernelFsFileIsDir(path);

			return true;
		} break;
		case BytecodeSyscallIdFileExists: {
			uint16_t pathAddr=procData->regs[1];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during fileexists syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);
			procData->regs[0]=(kernelFsPathIsValid(path) ? kernelFsFileExists(path) : false);

			return true;
		} break;
		case BytecodeSyscallIdDelete: {
			uint16_t pathAddr=procData->regs[1];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during delete syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);
			procData->regs[0]=(kernelFsPathIsValid(path) ? kernelFsFileDelete(path) : false);

			return true;
		} break;
		case BytecodeSyscallIdReadLine: {
			ProcManLocalFd localFd=procData->regs[1];

			// Get global fd
			if (procManProcessGetGlobalFdFromLocal(process, procData, localFd)==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during readline syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Read (this may enter a waiting state if the fd is a character device with no data yet)
			process->stateData.waitingReadLine.done=0;
			if (!procManProcessReadLine(process, procData)) {
				kernelLog(LogTypeWarning, kstrP("failed during readline syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdRead32: {
			ProcManLocalFd localFd=procData->regs[1];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during read32 syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Check if would block
			if (!kernelFsFileCanRead(globalFd)) {
				// Reading would block - so enter waiting state until data becomes available.
				process->state=ProcManProcessStateWaitingRead32;
				process->stateData.waitingRead32.globalFd=globalFd;
				return true;
			}

			// Otherwise read as normal (stopping before we would block)
			if (!procManProcessRead32(process, procData)) {
				kernelLog(LogTypeWarning, kstrP("failed during read32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdWrite32: {
			ProcManLocalFd localFd=procData->regs[1];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during write32 syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Check if would block
			if (!kernelFsFileCanWrite(globalFd)) {
				// Writing would block - so enter waiting state until space becomes available.
				process->state=ProcManProcessStateWaitingWrite32;
				process->stateData.waitingWrite.globalFd=globalFd;
				process->stateData.waitingWrite.written=0;
				return true;
			}

			// Otherwise write as normal (waiting if we would block part way through)
			process->stateData.waitingWrite.written=0;
			if (!procManProcessWrite32(process, procData)) {
				kernelLog(LogTypeWarning, kstrP("failed during write32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdResizeFile32: {
			// Grab path and new size
			uint16_t pathAddr=procData->regs[1];
			uint16_t newSizePtr=procData->regs[2];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
					kernelLog(LogTypeWarning, kstrP("failed during resizefile32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			KernelFsFileOffset newSize;
			if (!procManProcessMemoryReadDoubleWord(process, procData, newSizePtr, &newSize)) {
					kernelLog(LogTypeWarning, kstrP("failed during resizefile32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Resize (or create if does not exist)
			if (!kernelFsPathIsValid(path))
				procData->regs[0]=0;
			else if (kernelFsFileExists(path))
				procData->regs[0]=kernelFsFileResize(path, newSize);
			else
				procData->regs[0]=kernelFsFileCreateWithSize(path, newSize);

			return true;
		} break;
		case BytecodeSyscallIdGetFileLen32: {
			uint16_t pathAddr=procData->regs[1];
			uint16_t destPtr=procData->regs[2];

			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during getfilelen32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			BytecodeDoubleWord size=(kernelFsPathIsValid(path) ? kernelFsFileGetLen(path) : 0);
			if (!procManProcessMemoryWriteDoubleWord(process, procData, destPtr, size)) {
				kernelLog(LogTypeWarning, kstrP("failed during getfilelen32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdAppend: {
			uint16_t pathAddr=procData->regs[1];
			uint16_t dataAddr=procData->regs[2];
			uint16_t dataLen=procData->regs[3];

			// Grab path
			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during append syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			if (!kernelFsPathIsValid(path)) {
				procData->regs[0]=0;
				return true;
			}

			// Grab file's current length
			KernelFsFileOffset oldFileLen=kernelFsFileGetLen(path);

			// If zero length attempt to create
			KernelFsFileOffset newFileLen=oldFileLen+dataLen;
			if (oldFileLen==0) {
				// Note we do not check return as may already exist but just with 0 length, so this will fail in that case yet we still want to continue.
				kernelFsFileCreateWithSize(path, newFileLen);
			}

			// Attempt to resize file (unless character device which has no size but can consume any number of bytes)
			if (!kernelFsFileIsCharacter(path) && !kernelFsFileResize(path, newFileLen)) {
				procData->regs[0]=0;
				return true;
			}

			// Attempt to open file
			KernelFsFd fd=kernelFsFileOpen(path, KernelFsFdModeWO);
			if (fd==KernelFsFdInvalid) {
				procData->regs[0]=0;
				return true;
			}

			// Write data to file
			uint16_t i=0;
			while(i<dataLen) {
				KernelFsFileOffset chunkSize=dataLen-i;
				if (chunkSize>256)
					chunkSize=256;

				if (!procManProcessMemoryReadBlock(process, procData, dataAddr+i, (uint8_t *)procManScratchBuf256, chunkSize, true)) {
					kernelFsFileClose(fd);
					kernelLog(LogTypeWarning, kstrP("failed during append syscall, could not read data chunk at %u size %"PRIu32", process %u (%s), killing\n"), dataAddr+i, chunkSize, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				if (kernelFsFileWriteOffset(fd, oldFileLen+i, (const uint8_t *)procManScratchBuf256, chunkSize)!=chunkSize) {
					kernelFsFileClose(fd);
					procData->regs[0]=0;
					return true;
				}

				i+=chunkSize;
			}

			// Close file
			kernelFsFileClose(fd);

			// Indicate success
			procData->regs[0]=1;

			// Write to log
			kernelLog(LogTypeInfo, kstrP("append syscall: path='%s', dataLen=%u, process %u (%s)\n"), path, dataLen, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));

			return true;
		} break;
		case BytecodeSyscallIdFlush: {
			uint16_t pathAddr=procData->regs[1];

			// Grab path
			char path[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, pathAddr, path)) {
				kernelLog(LogTypeWarning, kstrP("failed during flush syscall, could not read path, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(path);

			if (!kernelFsPathIsValid(path)) {
				procData->regs[0]=0;
				return true;
			}

			// Flush file/directory
			procData->regs[0]=kernelFsFileFlush(path);

			return true;
		} break;
		case BytecodeSyscallIdTryWriteByte: {
			ProcManLocalFd localFd=procData->regs[1];
			uint8_t value=procData->regs[2];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during trywritebyte syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				procData->regs[0]=0;
				return true;
			}

			// Attempt to write
			procData->regs[0]=kernelFsFileWriteOffset(globalFd, 0, &value, 1);

			return true;
		} break;
		case BytecodeSyscallIdGetPathGlobal: {
			KernelFsFd globalFd=procData->regs[1];
			uint16_t bufAddr=procData->regs[2];

			// Grab file path
			if (kstrIsNull(kernelFsGetFilePath(globalFd))) {
				procData->regs[0]=0;
				return true;
			}
			kstrStrcpy(procManScratchBufPath2, kernelFsGetFilePath(globalFd));

			// Write path into process memory
			if (!procManProcessMemoryWriteStr(process, procData, bufAddr, procManScratchBufPath2)) {
				kernelLog(LogTypeWarning, kstrP("failed during getpathglobal syscall, globalFd %u, process %u (%s), killing\n"), globalFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[0]=1;

			return true;
		} break;
		case BytecodeSyscallIdEnvGetPwd: {
			procData->regs[0]=procData->pwd;
			return true;
		} break;
		case BytecodeSyscallIdEnvSetPwd: {
			BytecodeWord addr=procData->regs[1];

			procData->pwd=addr;

			return true;
		} break;
		case BytecodeSyscallIdEnvGetPath: {
			procData->regs[0]=procData->path;
			return true;
		} break;
		case BytecodeSyscallIdEnvSetPath: {
			BytecodeWord addr=procData->regs[1];

			procData->path=addr;

			return true;
		} break;
		case BytecodeSyscallIdTimeMonotonic16s:
			procData->regs[0]=(ktimeGetMonotonicMs()/1000);
			return true;
		break;
		case BytecodeSyscallIdTimeMonotonic16ms: {
			procData->regs[0]=ktimeGetMonotonicMs();
			return true;
		} break;
		case BytecodeSyscallIdTimeMonotonic32s: {
			BytecodeWord destPtr=procData->regs[1];

			BytecodeDoubleWord result=(ktimeGetMonotonicMs()/1000);
			if (!procManProcessMemoryWriteDoubleWord(process, procData, destPtr, result)) {
				kernelLog(LogTypeWarning, kstrP("failed during timemonotonic32s syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		} break;
		case BytecodeSyscallIdTimeMonotonic32ms: {
			BytecodeWord destPtr=procData->regs[1];

			BytecodeDoubleWord result=ktimeGetMonotonicMs();
			if (!procManProcessMemoryWriteDoubleWord(process, procData, destPtr, result)) {
				kernelLog(LogTypeWarning, kstrP("failed during timemonotonic32ms syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		} break;
		case BytecodeSyscallIdTimeReal32s: {
			BytecodeWord destPtr=procData->regs[1];

			BytecodeDoubleWord result=ktimeGetRealMs()/1000;
			if (!procManProcessMemoryWriteDoubleWord(process, procData, destPtr, result)) {
				kernelLog(LogTypeWarning, kstrP("failed during timereal32s syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		} break;
		case BytecodeSyscallIdTimeToDate32s: {
			// Grab arguments
			BytecodeWord destDatePtr=procData->regs[1];
			BytecodeWord srcTimePtr=procData->regs[2];

			BytecodeDoubleWord srcTime;
			if (!procManProcessMemoryReadDoubleWord(process, procData, srcTimePtr, &srcTime)) {
				kernelLog(LogTypeWarning, kstrP("failed during timetodate32s syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Decompose into date
			KDate date;
			ktimeTimeMsToDate(srcTime*((KTime)1000), &date);

			// User space date struct has a slightly different structure.
			// So have to copy field by field.
			if (!procManProcessMemoryWriteWord(process, procData, destDatePtr+0, date.year) ||
			    !procManProcessMemoryWriteByte(process, procData, destDatePtr+2, date.month) ||
			    !procManProcessMemoryWriteByte(process, procData, destDatePtr+3, date.day) ||
			    !procManProcessMemoryWriteByte(process, procData, destDatePtr+4, date.hour) ||
			    !procManProcessMemoryWriteByte(process, procData, destDatePtr+5, date.minute) ||
			    !procManProcessMemoryWriteByte(process, procData, destDatePtr+6, date.second)) {
				kernelLog(LogTypeWarning, kstrP("failed during timetodate32s syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case BytecodeSyscallIdRegisterSignalHandler: {
			uint16_t signalId=procData->regs[1];
			uint16_t handlerAddr=procData->regs[2];

			if (signalId>=BytecodeSignalIdNB) {
				kernelLog(LogTypeWarning, kstrP("process %u (%s), tried to register handler for invalid signal %u\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), signalId);
			} else if (handlerAddr>=256) {
				kernelLog(LogTypeWarning, kstrP("process %u (%s), tried to register handler for signal %u, but handler addr %u is out of range (must be less than 256)\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), signalId, handlerAddr);
			} else
				procData->signalHandlers[signalId]=handlerAddr;

			return true;
		} break;
		case BytecodeSyscallIdShutdown:
			// Kill all processes, causing kernel to return/halt
			kernelLog(LogTypeInfo, kstrP("process %u (%s) initiated shutdown via syscall\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			kernelShutdownBegin();

			return true;
		break;
		case BytecodeSyscallIdMount: {
			// Grab arguments
			uint16_t format=procData->regs[1];
			uint16_t devicePathAddr=procData->regs[2];
			uint16_t dirPathAddr=procData->regs[3];

			char devicePath[KernelFsPathMax], dirPath[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, devicePathAddr, devicePath)) {
				kernelLog(LogTypeWarning, kstrP("failed during mount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			if (!procManProcessMemoryReadPathAbs(process, procData, dirPathAddr, dirPath)) {
				kernelLog(LogTypeWarning, kstrP("failed during mount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(devicePath);
			kernelFsPathNormalise(dirPath);

			// Attempt to mount
			procData->regs[0]=kernelMount(format, devicePath, dirPath);

			return true;
		} break;
		case BytecodeSyscallIdUnmount: {
			// Grab arguments
			uint16_t dirPathAddr=procData->regs[1];

			char dirPath[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, dirPathAddr, dirPath)) {
				kernelLog(LogTypeWarning, kstrP("failed during mount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(dirPath);

			// Unmount
			procData->regs[0]=kernelUnmount(dirPath);

			return true;
		} break;
		case BytecodeSyscallIdIoctl: {
			// Grab arguments
			ProcManLocalFd localFd=procData->regs[1];
			uint16_t command=procData->regs[2];
			uint16_t data=procData->regs[3];

			// Get global fd
			KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
			if (globalFd==KernelFsFdInvalid) {
				kernelLog(LogTypeWarning, kstrP("failed during ioctl syscall, local fd %u not open, process %u (%s)\n"), localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return true;
			}

			// Grab path
			KStr kstrPath=kernelFsGetFilePath(globalFd);
			assert(!kstrIsNull(kstrPath));
			kstrStrcpy(procManScratchBufPath0, kstrPath);

			// Check for stdin/stdout terminal
			if (kstrStrcmp(procManScratchBufPath0, kstrP("/dev/ttyS0"))==0) {
				switch(command) {
					case BytecodeSyscallIdIoctlCommandDevTtyS0SetEcho:
						ttySetEcho((data!=0));
					break;
					case BytecodeSyscallIdIoctlCommandDevTtyS0SetRaw:
						ttySetRaw((data!=0), procManGetPidFromProcess(process));
					break;
					default:
						kernelLog(LogTypeWarning, kstrP("invalid ioctl syscall command %u (local fd %u, global fd %u, device '%s'), process %u (%s)\n"), command, localFd, globalFd, procManScratchBufPath0, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					break;
				}
			} else if (kstrStrncmp(procManScratchBufPath0, kstrP("/dev/pin"), 8)==0) {
				// Check for pin device file path
				uint8_t pinNum=atoi(procManScratchBufPath0+8); // TODO: Verify valid number (e.g. currently '/dev/pin' will operate pin0 (although the file /dev/pin must exist so should be fine for now)
				switch(command) {
					case BytecodeSyscallIdIoctlCommandDevPinSetMode: {
						// Forbid mode changes to pins which are in use (for things such as HW devices or the SPI bus).
						if (pinInUse(pinNum)) {
							kernelLog(LogTypeWarning, kstrP("ioctl attempting to set mode of pin %u but it is in use (local fd %u, global fd %u, device '%s'), process %u (%s)\n"), pinNum, localFd, globalFd, procManScratchBufPath0, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
							break;
						}

						// Set pin mode
						pinSetMode(pinNum, (data==PinModeInput ? PinModeInput : PinModeOutput));
					} break;
					default:
						kernelLog(LogTypeWarning, kstrP("invalid ioctl syscall command %u (local fd %u, global fd %u, device '%s'), process %u (%s)\n"), command, localFd, globalFd, procManScratchBufPath0, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					break;
				}
			} else {
				kernelLog(LogTypeWarning, kstrP("invalid ioctl syscall device (local fd %u, global fd %u, device '%s'), process %u (%s)\n"), localFd, globalFd, procManScratchBufPath0, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			}
			return true;
		} break;
		case BytecodeSyscallIdGetLogLevel:
			procData->regs[0]=kernelLogGetLevel();
			return true;
		break;
		case BytecodeSyscallIdSetLogLevel:
			kernelLogSetLevel((procData->regs[1]<=LogLevelNone) ? procData->regs[1] : LogLevelNone);
			return true;
		break;
		case BytecodeSyscallIdPipeOpen: {
			// Grab arguments
			BytecodeWord readFdPtr=procData->regs[1];
			BytecodeWord writeFdPtr=procData->regs[2];

			// Determine paths to two files that will be used to create the pipe
			// We start pipeId at 1 so we can parse the path later using atoi with 0 as an error
			unsigned pipeId;
			for(pipeId=1; pipeId<ProcManMaxPipes; ++pipeId) {
				procManMakeIdPath(procManScratchBufPath0, kstrP("/tmp/pipe"), pipeId); // backing file path
				if (kernelFsFileExists(procManScratchBufPath0))
					continue;
				procManMakeIdPath(procManScratchBufPath1, kstrP("/dev/pipe"), pipeId); // circular buffer path
				if (kernelFsFileExists(procManScratchBufPath1))
					continue;
				break;
			}

			if (pipeId==ProcManMaxPipes) {
				procData->regs[0]=0;
				kernelLog(LogTypeWarning, kstrP("error during pipeopen syscall, process %u (%s) - global pipe limit %u reached\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), ProcManMaxPipes);
				return true;
			}

			// Create backing file
			if (!kernelFsFileCreateWithSize(procManScratchBufPath0, ProcManPipeSize)) {
				procData->regs[0]=0;
				kernelLog(LogTypeWarning, kstrP("error during pipeopen syscall, process %u (%s) - cannot create backing file (pipeId=%u)\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), pipeId);
				return true;
			}

			// Mount backing file as circular buffer to act as a pipe
			if (!kernelMount(KernelMountFormatCircBuf, procManScratchBufPath0, procManScratchBufPath1)) {
				kernelFsFileDelete(procManScratchBufPath0);
				procData->regs[0]=0;
				kernelLog(LogTypeWarning, kstrP("error during pipeopen syscall, process %u (%s) - could not mount circular buffer (pipeId=%u)\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), pipeId);
				return true;
			}

			// Open circular buffer file with two different fds - one for reading and one for writing
			// Note: we open like we would a file via the open syscall.
			// This is so that pipes can be reclaimed from a process once terminated.
			ProcManLocalFd readFd=procManProcessOpenFile(process, procData, procManScratchBufPath1, KernelFsFdModeRO);
			ProcManLocalFd writeFd=procManProcessOpenFile(process, procData, procManScratchBufPath1, KernelFsFdModeWO);
			if (readFd==ProcManLocalFdInvalid || writeFd==ProcManLocalFdInvalid) {
				procManProcessCloseFile(process, procData, readFd);
				procManProcessCloseFile(process, procData, writeFd);
				kernelUnmount(procManScratchBufPath1);
				kernelFsFileDelete(procManScratchBufPath0);

				procData->regs[0]=0;
				kernelLog(LogTypeWarning, kstrP("error during pipeopen syscall, process %u (%s) - could not open circular buffer (pipeId=%u)\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), pipeId);
				return true;
			}

			// Copy readFd and writeFd into userspace memory and the given pointers
			if (!procManProcessMemoryWriteByte(process, procData, readFdPtr, readFd) ||
			    !procManProcessMemoryWriteByte(process, procData, writeFdPtr, writeFd)) {
				procManProcessCloseFile(process, procData, readFd);
				procManProcessCloseFile(process, procData, writeFd);
				kernelUnmount(procManScratchBufPath1);
				kernelFsFileDelete(procManScratchBufPath0);

				procData->regs[0]=0;
				kernelLog(LogTypeWarning, kstrP("error during pipeopen syscall, process %u (%s) - could not copy readFd and writeFd to userspace (pipeId=%u), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), pipeId);
				return false;
			}

			// Write to log
			kernelLog(LogTypeInfo, kstrP("process %u (%s) opened pipe - local read fd %u, local write fd %u, pipeId %u\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process), readFd, writeFd, pipeId);

			procData->regs[0]=1;

			return true;
		} break;
		case BytecodeSyscallIdRemount: {
#define newDevicePath procManScratchBufPath0
#define dirPath procManScratchBufPath1
#define pathBuffer procManScratchBufPath2
#define copyBuffer ((uint8_t *)procManScratchBuf256)

			// Grab arguments
			uint16_t format=procData->regs[1];
			uint16_t newDevicePathAddr=procData->regs[2];
			uint16_t dirPathAddr=procData->regs[3];

			if (!procManProcessMemoryReadPathAbs(process, procData, newDevicePathAddr, newDevicePath)) {
				kernelLog(LogTypeWarning, kstrP("failed during remount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			if (!procManProcessMemoryReadPathAbs(process, procData, dirPathAddr, dirPath)) {
				kernelLog(LogTypeWarning, kstrP("failed during remount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(newDevicePath);
			kernelFsPathNormalise(dirPath);

			// Attempt to remount
			procData->regs[0]=kernelRemountWithBuffers(format, newDevicePath, dirPath, pathBuffer, copyBuffer);

			return true;

#undef newDevicePath
#undef dirPath
#undef pathBuffer
#undef copyBuffer
		} break;
		case BytecodeSyscallIdStrchr: {
			uint16_t strAddr=procData->regs[1];
			uint16_t c=procData->regs[2];

			procData->regs[0]=0;
			while(1) {
				uint8_t value;
				if (!procManProcessMemoryReadByte(process, procData, strAddr, &value)) {
					kernelLog(LogTypeWarning, kstrP("failed during strchr syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}

				if (value==c) {
					procData->regs[0]=strAddr;
					break;
				}
				if (value=='\0')
					break;

				strAddr++;
			}
			return true;
		} break;
		case BytecodeSyscallIdStrchrnul: {
			uint16_t strAddr=procData->regs[1];
			uint16_t c=procData->regs[2];

			procData->regs[0]=strAddr;
			while(1) {
				uint8_t value;
				if (!procManProcessMemoryReadByte(process, procData, procData->regs[0], &value)) {
					kernelLog(LogTypeWarning, kstrP("failed during strchrnul syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}

				if (value==c)
					break;
				if (value=='\0')
					break;

				++procData->regs[0];
			}
			return true;
		} break;
		case BytecodeSyscallIdMemmove: {
			// Grab arguments
			uint16_t destAddr=procData->regs[1];
			uint16_t srcAddr=procData->regs[2];
			uint16_t size=procData->regs[3];

			// Call common logic to do the move
			if (!procManProcessMemmove(process, procData, destAddr, srcAddr, size)) {
				kernelLog(LogTypeWarning, kstrP("failed during memmove syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdMemcmp: {
			uint16_t p1Addr=procData->regs[1];
			uint16_t p2Addr=procData->regs[2];
			uint16_t size=procData->regs[3];

			procData->regs[0]=0; // set here in case of size=0

			uint16_t i=0;
			while(i<size) {
				// Decide on chunk size
				// Note: we have to limit this due to using 256 byte buffer
				KernelFsFileOffset chunkSize=size-i;
				if (chunkSize>128)
					chunkSize=128;

				// Read from two pointers
				if (!procManProcessMemoryReadBlock(process, procData, p1Addr+i, ((uint8_t *)procManScratchBuf256)+0*chunkSize, chunkSize, true)) {
					kernelLog(LogTypeWarning, kstrP("failed during memcmp syscall reading, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				if (!procManProcessMemoryReadBlock(process, procData, p2Addr+i, ((uint8_t *)procManScratchBuf256)+1*chunkSize, chunkSize, true)) {
					kernelLog(LogTypeWarning, kstrP("failed during memcmp syscall reading, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}

				// Compare bytes
				procData->regs[0]=procManCmpResult(memcmp(((uint8_t *)procManScratchBuf256)+0*chunkSize, ((uint8_t *)procManScratchBuf256)+1*chunkSize, chunkSize));
				if (procData->regs[0]!=0)
					break;

				// Move onto next chunk
				i+=chunkSize;
			}

			return true;
		} break;
		case ByteCodeSyscallIdStrrchr: {
			uint16_t strAddr=procData->regs[1];
			uint16_t c=procData->regs[2];

			procData->regs[0]=0;
			while(1) {
				uint8_t value;
				if (!procManProcessMemoryReadByte(process, procData, strAddr, &value)) {
					kernelLog(LogTypeWarning, kstrP("failed during strrchr syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}

				if (value==c)
					procData->regs[0]=strAddr;
				if (value=='\0')
					break;

				strAddr++;
			}
			return true;
		} break;
		case ByteCodeSyscallIdStrcmp: {
			uint16_t p1Addr=procData->regs[1];
			uint16_t p2Addr=procData->regs[2];

			procData->regs[0]=0; // set here in case of empty strings

			uint16_t i=0;
			while(1) {
				// Decide on chunk size
				// Note: we have to limit this due to using 256 byte buffer
				KernelFsFileOffset chunkSize=128;

				// Read from two pointers
				if (!procManProcessMemoryReadStr(process, procData, p1Addr+i, ((char *)procManScratchBuf256)+0*chunkSize, chunkSize)) {
					kernelLog(LogTypeWarning, kstrP("failed during strcmp syscall reading, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				if (!procManProcessMemoryReadStr(process, procData, p2Addr+i, ((char *)procManScratchBuf256)+1*chunkSize, chunkSize)) {
					kernelLog(LogTypeWarning, kstrP("failed during strcmp syscall reading, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}

				// Compare bytes
				procData->regs[0]=procManCmpResult(strncmp(((char *)procManScratchBuf256)+0*chunkSize, ((char *)procManScratchBuf256)+1*chunkSize, chunkSize));
				if (procData->regs[0]!=0 || memchr(((char *)procManScratchBuf256)+0*chunkSize, '\0', chunkSize)!=NULL)
					break;

				// Move onto next chunk
				i+=chunkSize;
			}

			return true;
		} break;
		case ByteCodeSyscallIdMemchr: {
			uint16_t dataAddr=procData->regs[1];
			uint16_t c=procData->regs[2];
			uint16_t size=procData->regs[3];

			procData->regs[0]=0;
			for(uint16_t i=0; i<size; ++i) {
				uint8_t value;
				if (!procManProcessMemoryReadByte(process, procData, dataAddr+i, &value)) {
					kernelLog(LogTypeWarning, kstrP("failed during memchr syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}

				if (value==c) {
					procData->regs[0]=dataAddr+i;
					break;
				}
			}

			return true;
		} break;
		case ByteCodeSyscallIdStrreplace: {
			// TODO: this only works if length of replace is not greater than needle (either improve or define this syscall this way so it can be used without an expandable string)

			// Grab arguments
			uint16_t haystackAddr=procData->regs[1];
			uint16_t needleAddr=procData->regs[2];
			uint16_t replaceAddr=procData->regs[3];

			uint16_t replaceLen;
			if (!procManProcessMemoryStrlen(process, procData, replaceAddr, &replaceLen))
				goto strreplaceerror;

			// Set r0 to 0 for now to indicate no changes have been made (we may update this later)
			procData->regs[0]=0;

			// Loop over haystack looking for occurences of needle
			for(unsigned i=0; 1; ++i) {
				// Grab haystack char and check for end of string
				uint8_t haystackChar;
				if (!procManProcessMemoryReadByte(process, procData, haystackAddr+i, &haystackChar))
					goto strreplaceerror;

				if (haystackChar=='\0')
					break;

				// Loop over needle to see if it matches the haystack at this point
				for(unsigned j=0; 1; ++j) {
					// Grab needle char and check for end of string
					uint8_t loopNeedleChar;
					if (!procManProcessMemoryReadByte(process, procData, needleAddr+j, &loopNeedleChar))
						goto strreplaceerror;

					if (loopNeedleChar=='\0') {
						// End of needle str - this means we have found a match

						// Move 'replace' string over the top of the 'needle' string we have found
						if (!procManProcessMemmove(process, procData, haystackAddr+i, replaceAddr, replaceLen))
							goto strreplaceerror;

						// Shift string down if needed
						uint16_t remainingLen;
						if (!procManProcessMemoryStrlen(process, procData, haystackAddr+i+j, &remainingLen)) // TODO: can probably calculate this
							goto strreplaceerror;

						if (!procManProcessMemmove(process, procData, haystackAddr+i+replaceLen, haystackAddr+i+j, remainingLen+1))
							goto strreplaceerror;

						// Indicate to caller we have made a change
						procData->regs[0]=1;

						// Exit inner-loop (needle) back to outer-loop (haystack)
						break;
					}

					// Grab haystack char and check for match
					uint8_t loopHaystackChar;
					if (!procManProcessMemoryReadByte(process, procData, haystackAddr+i+j, &loopHaystackChar))
						goto strreplaceerror;

					if (loopHaystackChar!=loopNeedleChar)
						break; // No match - return to outer loop to try rest of string
				}
			}

			return true;

			strreplaceerror:
			kernelLog(LogTypeWarning, kstrP("failed during strreplace syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;
		} break;
		case ByteCodeSyscallIdPathNormalise: {
			#define scratchPath procManScratchBufPath0

			// Grab arguments
			uint16_t pathAddr=procData->regs[1];

			// Read string
			if (!procManProcessMemoryReadPath(process, procData, pathAddr, scratchPath))
				goto pathnormaliseerror;

			// Normalise the path
			kernelFsPathNormalise(scratchPath);

			// Write back updated string
			if (!procManProcessMemoryWriteStr(process, procData, pathAddr, scratchPath))
				goto pathnormaliseerror;

			return true;

			pathnormaliseerror:
			kernelLog(LogTypeWarning, kstrP("failed during pathnormalise syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
			return false;

			#undef scratchPath
		} break;
		case BytecodeSyscallIdHwDeviceRegister: {
			// Grab arguments
			HwDeviceId id=procData->regs[1];
			HwDeviceType type=procData->regs[2];
			BytecodeWord pinsAddr=procData->regs[3];

			// Copy pins array from user space (using a scratch buffer as an intermediate)
			unsigned pinCount=hwDeviceTypeGetPinCount(type);
			if (!procManProcessMemoryReadBlock(process, procData, pinsAddr, (uint8_t *)procManScratchBuf256, pinCount, true)) {
				kernelLog(LogTypeWarning, kstrP("failed during HW device register syscall, could not read pins array %u size %u (type %u), process %u (%s), killing\n"), pinsAddr, pinCount, type, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Register the device
			procData->regs[0]=hwDeviceRegister(id, type, (const uint8_t *)procManScratchBuf256);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceDeregister: {
			HwDeviceId id=procData->regs[1];

			hwDeviceDeregister(id);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceGetPins: {
			HwDeviceId id=procData->regs[1];
			BytecodeWord bufAddr=procData->regs[2];

			uint8_t pins[HwDevicePinsMax];
			procData->regs[0]=hwDeviceGetPins(id, pins);
			if (!procManProcessMemoryWriteBlock(process, procData, bufAddr, pins, HwDevicePinsMax)) {
				kernelLog(LogTypeWarning, kstrP("failed during hwdevicegetpins syscall, could not write to %u, process %u (%s), killing\n"), bufAddr, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceGetType: {
			HwDeviceId id=procData->regs[1];

			procData->regs[0]=hwDeviceGetType(id);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceSdCardReaderMount: {
			// Grab arguments
			HwDeviceId id=procData->regs[1];
			uint16_t mountPointAddr=procData->regs[2];

			char mountPoint[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, mountPointAddr, mountPoint)) {
				kernelLog(LogTypeWarning, kstrP("failed during hwdevicesdcardreadermount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(mountPoint);

			// Attempt to mount
			procData->regs[0]=hwDeviceSdCardReaderMount(id, mountPoint);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceSdCardReaderUnmount: {
			HwDeviceId id=procData->regs[1];

			hwDeviceSdCardReaderUnmount(id);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceDht22GetTemperature: {
			HwDeviceId id=procData->regs[1];

			procData->regs[0]=hwDeviceDht22GetTemperature(id);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceDht22GetHumidity: {
			HwDeviceId id=procData->regs[1];

			procData->regs[0]=hwDeviceDht22GetHumidity(id);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceKeypadMount: {
			// Grab arguments
			HwDeviceId id=procData->regs[1];
			uint16_t mountPointAddr=procData->regs[2];

			char mountPoint[KernelFsPathMax];
			if (!procManProcessMemoryReadPathAbs(process, procData, mountPointAddr, mountPoint)) {
				kernelLog(LogTypeWarning, kstrP("failed during hwdevicekeypadmount syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			kernelFsPathNormalise(mountPoint);

			// Attempt to mount
			procData->regs[0]=hwDeviceKeypadMount(id, mountPoint);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceKeypadUnmount: {
			HwDeviceId id=procData->regs[1];

			hwDeviceKeypadUnmount(id);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500Connect: {
			HwDeviceId id=procData->regs[1];
			BytecodeWord ssidAddr=procData->regs[2];
			BytecodeWord passwordAddr=procData->regs[3];

			// Read SSID and password (if any) - truncating them to one character too long, so that wincConnect rejects them
			char *ssid=procManScratchBufPath0;
			char *password=procManScratchBuf256;
			if (!procManProcessMemoryReadStr(process, procData, ssidAddr, ssid, WincSsidMax+1)) {
				kernelLog(LogTypeWarning, kstrP("failed during winc1500 connect syscall, could not read SSID at %u, process %u (%s), killing\n"), ssidAddr, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			ssid[WincSsidMax+1]='\0';
			password[0]='\0';
			if (passwordAddr!=0) {
				if (!procManProcessMemoryReadStr(process, procData, passwordAddr, password, WincPasswordMax+1)) {
					kernelLog(LogTypeWarning, kstrP("failed during winc1500 connect syscall, could not read password at %u, process %u (%s), killing\n"), passwordAddr, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
					return false;
				}
				password[WincPasswordMax+1]='\0';
			}

			procData->regs[0]=hwDeviceWinc1500Connect(id, ssid, password);

			// Clear password from memory
			memset(password, 0, WincPasswordMax+2);

			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500Disconnect: {
			HwDeviceId id=procData->regs[1];
			procData->regs[0]=hwDeviceWinc1500Disconnect(id);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500GetStatus: {
			HwDeviceId id=procData->regs[1];
			procData->regs[0]=hwDeviceWinc1500GetStatus(id);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500TcpOpen:
		case BytecodeSyscallIdHwDeviceWinc1500UdpOpen:
		case BytecodeSyscallIdHwDeviceWinc1500PingStart: {
			HwDeviceId id=procData->regs[1];
			BytecodeWord hostAddr=procData->regs[2];
			uint16_t port=procData->regs[3];

			// Read host - truncating it to one character too long so that it is rejected
			char *host=procManScratchBuf256;
			if (!procManProcessMemoryReadStr(process, procData, hostAddr, host, WincHostMax+1)) {
				kernelLog(LogTypeWarning, kstrP("failed during winc1500 socket open/ping syscall, could not read host at %u, process %u (%s), killing\n"), hostAddr, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			host[WincHostMax+1]='\0';

			if (syscallId==BytecodeSyscallIdHwDeviceWinc1500PingStart)
				procData->regs[0]=hwDeviceWinc1500PingStart(id, host);
			else if (syscallId==BytecodeSyscallIdHwDeviceWinc1500UdpOpen)
				procData->regs[0]=hwDeviceWinc1500UdpOpen(id, host, port);
			else
				procData->regs[0]=hwDeviceWinc1500TcpOpen(id, host, port);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500TcpListen: {
			HwDeviceId id=procData->regs[1];
			procData->regs[0]=hwDeviceWinc1500TcpListen(id, procData->regs[2]);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500GetRssi: {
			HwDeviceId id=procData->regs[1];
			procData->regs[0]=(BytecodeWord)(int16_t)hwDeviceWinc1500GetRssi(id);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500PingGetStatus: {
			HwDeviceId id=procData->regs[1];
			BytecodeWord bufAddr=procData->regs[2];

			// Result buffer: IP address then 16 bit round trip time (big endian, as load16 reads it)
			uint8_t result[6];
			uint16_t rttMs=0;
			memset(result, 0, sizeof(result));
			procData->regs[0]=hwDeviceWinc1500PingGetStatus(id, result, &rttMs);
			result[4]=(rttMs>>8);
			result[5]=(rttMs&0xFF);
			if (!procManProcessMemoryWriteBlock(process, procData, bufAddr, result, sizeof(result))) {
				kernelLog(LogTypeWarning, kstrP("failed during winc1500 ping status syscall, could not write to %u, process %u (%s), killing\n"), bufAddr, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500SocketClose: {
			HwDeviceId id=procData->regs[1];
			procData->regs[0]=hwDeviceWinc1500SocketClose(id, procData->regs[2]);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500SocketGetStatus: {
			HwDeviceId id=procData->regs[1];
			procData->regs[0]=hwDeviceWinc1500SocketGetStatus(id, procData->regs[2]);
			return true;
		} break;
		case BytecodeSyscallIdHwDeviceWinc1500GetIpAddr: {
			HwDeviceId id=procData->regs[1];
			BytecodeWord bufAddr=procData->regs[2];

			uint8_t ip[4];
			if (!hwDeviceWinc1500GetIpAddr(id, ip)) {
				procData->regs[0]=0;
				return true;
			}
			if (!procManProcessMemoryWriteBlock(process, procData, bufAddr, ip, 4)) {
				kernelLog(LogTypeWarning, kstrP("failed during winc1500 get IP syscall, could not write to %u, process %u (%s), killing\n"), bufAddr, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}
			procData->regs[0]=1;
			return true;
		} break;
		case ByteCodeSyscallIdInt32Add16: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bValue=procData->regs[2];

			// Read 32 bit value from process memory
			BytecodeDoubleWord aValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32add16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue+=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32add16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Add32: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bPtr=procData->regs[2];

			// Read 32 bit values from process memory
			BytecodeDoubleWord aValue, bValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue) ||
			    !procManProcessMemoryReadDoubleWord(process, procData, bPtr, &bValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32add32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue+=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32add32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Sub16: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bValue=procData->regs[2];

			// Read 32 bit value from process memory
			BytecodeDoubleWord aValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32sub16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue-=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32sub16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Sub32: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bPtr=procData->regs[2];

			// Read 32 bit values from process memory
			BytecodeDoubleWord aValue, bValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue) ||
			    !procManProcessMemoryReadDoubleWord(process, procData, bPtr, &bValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32sub32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue-=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32sub32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Mul16: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bValue=procData->regs[2];

			// Read 32 bit value from process memory
			BytecodeDoubleWord aValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32mul16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue*=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32mul16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Mul32: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bPtr=procData->regs[2];

			// Read 32 bit values from process memory
			BytecodeDoubleWord aValue, bValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue) ||
			    !procManProcessMemoryReadDoubleWord(process, procData, bPtr, &bValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32mul32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue*=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32mul32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Div16: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bValue=procData->regs[2];

			// Read 32 bit value from process memory
			BytecodeDoubleWord aValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32div16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			if (bValue==0) {
				kernelLog(LogTypeWarning, kstrP("failed during int32div16 syscall, divide by 0, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			BytecodeDoubleWord quotient=aValue/bValue;
			BytecodeWord remainder=aValue-quotient*bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, quotient)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32div16 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			procData->regs[0]=remainder;

			return true;
		} break;
		case ByteCodeSyscallIdInt32Div32: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bPtr=procData->regs[2];
			BytecodeWord rPtr=procData->regs[3];

			// Read 32 bit values from process memory
			BytecodeDoubleWord aValue, bValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue) ||
			    !procManProcessMemoryReadDoubleWord(process, procData, bPtr, &bValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32div32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			if (bValue==0) {
				kernelLog(LogTypeWarning, kstrP("failed during int32div32 syscall, divide by 0, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			BytecodeDoubleWord quotient=aValue/bValue;
			BytecodeDoubleWord remainder=aValue-quotient*bValue;

			// Write results back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, quotient) ||
			    !procManProcessMemoryWriteDoubleWord(process, procData, rPtr, remainder)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32div32 syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Shl: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bValue=procData->regs[2];

			// Read 32 bit value from process memory
			BytecodeDoubleWord aValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32shl syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue<<=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32shl syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
		case ByteCodeSyscallIdInt32Shr: {
			// Grab arguments
			BytecodeWord aPtr=procData->regs[1];
			BytecodeWord bValue=procData->regs[2];

			// Read 32 bit value from process memory
			BytecodeDoubleWord aValue;
			if (!procManProcessMemoryReadDoubleWord(process, procData, aPtr, &aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32shr syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			// Compute result
			aValue>>=bValue;

			// Write result back into process memory
			if (!procManProcessMemoryWriteDoubleWord(process, procData, aPtr, aValue)) {
				kernelLog(LogTypeWarning, kstrP("failed during int32shr syscall, process %u (%s), killing\n"), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
				return false;
			}

			return true;
		} break;
	}

	kernelLog(LogTypeWarning, kstrP("invalid syscall id=%i, process %u (%s), killing\n"), syscallId, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
	return false;
}

STATICASSERT(sizeof(ProcManProcessProcData)<KernelFsPathMax); // This is due to using one of the path scratch buffers to hold child's procData temporarily
void procManProcessFork(ProcManProcess *parent, ProcManProcessProcData *procData) {
	assert(parent!=NULL);
	assert(procData!=NULL);

#define scratchPath procManScratchBufPath0
#define childProcData ((ProcManProcessProcData *)procManScratchBufPath1)

	ProcManPid parentPid=procManGetPidFromProcess(parent);

	kernelLog(LogTypeInfo, kstrP("fork request from process %u\n"), parentPid);

	// Initialise child's proc file (do this now to make error handling simpler)
	*childProcData=*procData;

	childProcData->regs[0]=0; // indicate success in the child
	for(ProcManLocalFd localFd=1; localFd<ProcManMaxFds; ++localFd)
		childProcData->fds[localFd-1]=KernelFsFdInvalid;

	// Find a PID for the new process
	ProcManPid childPid=procManFindUnusedPid();
	if (childPid==ProcManPidMax) {
		kernelLog(LogTypeWarning, kstrP("could not fork from %u - no spare PIDs\n"), parentPid);
		goto error;
	}
	ProcManProcess *child=&(procManData.processes[childPid]);

	// Clear process struct as required
	child->state=ProcManProcessStateUnused;
	child->progmemFd=KernelFsFdInvalid;
	child->procFd=KernelFsFdInvalid;
	child->instructionCounter=0;
#ifndef ARDUINO
	memset(child->profilingCounts, 0, sizeof(child->profilingCounts[0])*BytecodeMemoryProgmemSize);
#endif

	// Create and open proc file
	procManMakeIdPath(scratchPath, kstrP("/tmp/proc"), childPid);
	uint16_t ramTotalSize=procData->envVarDataLen+procData->ramLen;
	if (!kernelFsFileCreateWithSize(scratchPath, ProcManProcFileEnvOffset+ramTotalSize)) {
		kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not create child process data file at '%s' of size %u\n"), parentPid, scratchPath, (unsigned)(ProcManProcFileEnvOffset+ramTotalSize));
		goto error;
	}

	child->procFd=kernelFsFileOpen(scratchPath, KernelFsFdModeRW);
	if (child->procFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not open child process data file at '%s'\n"), parentPid, scratchPath);
		goto error;
	}

	// Try to use same FD as parent for the program data
	// but if this fails then try to open again with new global fd.
	child->state=ProcManProcessStateActive;
	child->pendingSignals=0;

	child->progmemFd=kernelFsFileDupeOrOpen(procManData.processes[parentPid].progmemFd);
	if (child->progmemFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not reopen progmem fd %u\n"), parentPid, procManData.processes[parentPid].progmemFd);
		goto error;
	}

	// Duplicate any open file descriptors
	for(ProcManLocalFd localFd=1; localFd<ProcManMaxFds; ++localFd) {
		// No file open in this slot?
		if (procData->fds[localFd-1]==KernelFsFdInvalid)
			continue;

		// There is a file open here, so try to re-open it in the new process.
		KStr scratchPathK=kernelFsGetFilePath(procData->fds[localFd-1]);
		assert(!kstrIsNull(scratchPathK));
		kstrStrcpy(scratchPath, scratchPathK);

		childProcData->fds[localFd-1]=kernelFsFileDupeOrOpen(procData->fds[localFd-1]);
		if (childProcData->fds[localFd-1]==KernelFsFdInvalid) {
			kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not reopen '%s' (local fd %u, original global fd %u)\n"), parentPid, scratchPath, localFd, procData->fds[localFd-1]);
			goto error;
		}
	}

	// Save completed child proc data to disk
	if (!procManProcessStoreProcData(child, childProcData)) {
		procManMakeIdPath(scratchPath, kstrP("/tmp/proc"), childPid);
		kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not save child process data file to '%s'\n"), parentPid, scratchPath);
		goto error;
	}

	// Copy parent's env vars and ram into child's
	// Use a scratch buffer to copy up to 256 bytes at a time.
	KernelFsFileOffset i;
	for(i=0; i+255<ramTotalSize; i+=256) {
		if (kernelFsFileReadOffset(parent->procFd, ProcManProcFileEnvOffset+i, (uint8_t *)procManScratchBuf256, 256)!=256 ||
		    kernelFsFileWriteOffset(child->procFd, ProcManProcFileEnvOffset+i, (const uint8_t *)procManScratchBuf256, 256)!=256) {
			kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not copy parent's RAM into child's (managed %"PRIu32"/%u)\n"), parentPid, i, ramTotalSize);
			goto error;
		}
	}
	for(; i<ramTotalSize; i++) {
		uint8_t value;
		if (kernelFsFileReadOffset(parent->procFd, ProcManProcFileEnvOffset+i, &value, 1)!=1 ||
		    kernelFsFileWriteOffset(child->procFd, ProcManProcFileEnvOffset+i, &value, 1)!=1) {
			kernelLog(LogTypeWarning, kstrP("could not fork from %u - could not copy parent's RAM into child's (managed %"PRIu32"/%u)\n"), parentPid, i, ramTotalSize);
			goto error;
		}
	}

	// Update parent return value with child's PID
	procData->regs[0]=childPid;

	kernelLog(LogTypeInfo, kstrP("forked from %u, creating child %u\n"), parentPid, childPid);

	return;

	error:
	if (childPid!=ProcManPidMax) {
		for(ProcManLocalFd localFd=1; localFd<ProcManMaxFds; ++localFd)
			kernelFsFileClose(childProcData->fds[localFd-1]);

		procManProgmemFdClose(procManData.processes[childPid].progmemFd);
		procManData.processes[childPid].progmemFd=KernelFsFdInvalid;

		kernelFsFileClose(procManData.processes[childPid].procFd);
		procManData.processes[childPid].procFd=KernelFsFdInvalid;
		procManMakeIdPath(scratchPath, kstrP("/tmp/proc"), childPid);
		kernelFsFileDelete(scratchPath); // TODO: If we fail to even open the programPath then this may delete a file which has nothing to do with us

		procManData.processes[childPid].state=ProcManProcessStateUnused;
		procManData.processes[childPid].instructionCounter=0;
	}

	// Indicate error
	procData->regs[0]=ProcManPidMax;
#undef scratchPath
#undef childProcData
}

bool procManProcessExec(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

#define argv ((char *)procManScratchBuf256)

	// Grab arg and write to log
	uint8_t argc=procData->regs[1];
	kernelLog(LogTypeInfo, kstrP("exec in %u - argc=%u\n"), procManGetPidFromProcess(process), argc);

	if (argc<1) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - no arguments\n"), procManGetPidFromProcess(process));
		return false;
	}

	// Create argv string by reading argv from user space one arg at a time
	// Each argument (including terminator) must fit in KernelFsPathMax bytes, and all of them together must fit in the scratch buffer.
	// If not we fail the exec (returning to the caller) rather than killing the process.
	KernelFsFileOffset argvPtr=procData->regs[2];
	int argvTotalSize=0;
	for(int i=0; i<argc; ++i) {
		uint16_t maxLen=sizeof(procManScratchBuf256)-argvTotalSize;
		if (maxLen>KernelFsPathMax)
			maxLen=KernelFsPathMax;
		if (!procManProcessMemoryReadStr(process, procData, argvPtr+argvTotalSize, argv+argvTotalSize, maxLen)) {
			kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not read argv string\n"), procManGetPidFromProcess(process));
			return false;
		}
		if (memchr(argv+argvTotalSize, '\0', maxLen)==NULL) {
			kernelLog(LogTypeWarning, kstrP("exec in %u failed - argument %u too long (or arguments too long in total)\n"), procManGetPidFromProcess(process), i);
			return true;
		}
		argvTotalSize+=strlen(argv+argvTotalSize)+1;
	}
	assert(argvTotalSize==procManArgvStringGetTotalSize(argc, argv));

	// Call common function to do rest of the work
	return procManProcessExecCommon(process, procData, argc, argv);

#undef argv
}

bool procManProcessExec2(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

#define argv ((char *)procManScratchBuf256)

	uint8_t start=procData->regs[1];
	uint8_t argc=procData->regs[2];

	// Invalid values given?
	if (start>=procData->argc || argc<1) {
		kernelLog(LogTypeInfo, kstrP("exec in %u failed - bad start/count arguments (%u,%u)\n"), procManGetPidFromProcess(process), start, argc);
		return true;
	}

	// Clamp argc if needed
	if (start+argc>procData->argc)
		argc=procData->argc-start;
	assert(argc>0);

	// Write to log
	kernelLog(LogTypeInfo, kstrP("exec in %u - argc=%u\n"), procManGetPidFromProcess(process), argc);

	// Create argv string by reading existing kernel space argv string
	KernelFsFileOffset argvOffset=0;
	for(unsigned i=0; i<argc; ++i) {
		if (!procManProcessGetArgvNStr(process, procData, start+i, argv+argvOffset)) {
			kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not read argv[%u]\n"), procManGetPidFromProcess(process), start+i);
			return false;
		}

		argvOffset+=strlen(argv+argvOffset)+1;
	}

	// Call common function to do rest of the work
	return procManProcessExecCommon(process, procData, argc, argv);

#undef argv
}

bool procManProcessExecCommon(ProcManProcess *process, ProcManProcessProcData *procData, uint8_t argc, char *argv) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(argv!=NULL);

#define tempPwd procManScratchBufPath0
#define tempPath procManScratchBufPath1

	// Write to log
	kernelLog(LogTypeInfo, kstrP("exec in %u - argv:"), procManGetPidFromProcess(process));
	for(int i=0; i<argc; ++i) {
		const char *arg=procManArgvStringGetArgN(argc, argv, i);
		kernelLogAppend(LogTypeInfo, kstrP(" [%u]='%s'"), i, arg);
	}
	kernelLogAppend(LogTypeInfo, kstrP("\n"));

	// Grab pwd and path env vars as these may now point into general ram, which is about to be cleared when we resize
	if (!procManProcessMemoryReadPath(process, procData, procData->pwd, tempPwd)) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not read env var pwd at addr %u\n"), procManGetPidFromProcess(process), procData->pwd);
		return false;
	}
	kernelFsPathNormalise(tempPwd);

	if (!procManProcessMemoryReadPath(process, procData, procData->path, tempPath)) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not read env var path at addr %u\n"), procManGetPidFromProcess(process), procData->path);
		return false;
	}
	if (tempPath[0]=='\0') {
		// Empty PATH is allowed, but if it was not really empty then it was too long (must fit in KernelFsPathMax bytes) - fail and return to caller rather than silently dropping it
		uint8_t firstByte;
		if (!procManProcessMemoryReadByte(process, procData, procData->path, &firstByte))
			return false;
		if (firstByte!='\0') {
			kernelLog(LogTypeWarning, kstrP("exec in %u failed - env var PATH too long (max %u)\n"), procManGetPidFromProcess(process), KernelFsPathMax-1);
			return true;
		}
	}
	kernelFsPathNormalise(tempPath);

	// Load program (handling magic bytes)
	bool pathSearchFlag=procData->regs[3];
	KernelFsFd newProgmemFd=procManProcessLoadProgmemFile(process, &argc, argv, sizeof(procManScratchBuf256), (pathSearchFlag ? tempPath : NULL), (pathSearchFlag ? tempPwd : NULL));
	if (newProgmemFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not open progmem file ('%s')\n"), procManGetPidFromProcess(process), argv);
		return true;
	}

	int argvTotalSize=procManArgvStringGetTotalSize(argc, argv);

	// Ensure argv, pwd and path will fit in the env var area (whose length is stored in 8 bits)
	uint16_t newEnvVarDataLen=argvTotalSize+strlen(tempPwd)+1+strlen(tempPath)+1;
	if (newEnvVarDataLen>ProcManEnvVarDataLenMax) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - arguments and env vars too long (%u bytes, max %u)\n"), procManGetPidFromProcess(process), newEnvVarDataLen, ProcManEnvVarDataLenMax);
		kernelFsFileClose(newProgmemFd);
		return true;
	}

	// Close old fd
	ProcManPid pid=procManGetPidFromProcess(process);
	procManProgmemFdClose(procManData.processes[pid].progmemFd);
	procManData.processes[pid].progmemFd=newProgmemFd;

	// Reset instruction pointer
	procData->regs[BytecodeRegisterIP]=0;

	// Update env var array and calculate new len
	procData->envVarDataLen=0;

	procData->argc=argc;
	assert(procData->envVarDataLen==0); // argv is always at offset=0 so we do not have to store its address
	procData->envVarDataLen+=argvTotalSize;

	procData->pwd=ProcManEnvVarsVirtualOffset+procData->envVarDataLen;
	procData->envVarDataLen+=strlen(tempPwd)+1;
	procData->path=ProcManEnvVarsVirtualOffset+procData->envVarDataLen;
	procData->envVarDataLen+=strlen(tempPath)+1;

	// Resize proc file (clear ram and add new arguments)
	procData->ramLen=0; // no ram needed initially
	KernelFsFileOffset newProcFileSize=ProcManProcFileEnvOffset+procData->envVarDataLen+procData->ramLen;
	if (!procManProcessResizeProcFile(process, newProcFileSize)) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not resize proc file to %u\n"), procManGetPidFromProcess(process), (unsigned)newProcFileSize);
		return false;
	}

	// Write env vars into proc file
	if (kernelFsFileWriteOffset(process->procFd, ProcManProcFileEnvOffset, (const uint8_t *)(argv), argvTotalSize)!=argvTotalSize) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not write argv into new processes memory\n"), procManGetPidFromProcess(process));
		return false;
	}

	if (kernelFsFileWriteOffset(process->procFd, ProcManProcFileEnvOffset+procData->pwd-ProcManEnvVarsVirtualOffset, (const uint8_t *)(tempPwd), strlen(tempPwd)+1)!=strlen(tempPwd)+1) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not write env var pwd into new processes memory\n"), procManGetPidFromProcess(process));
		return false;
	}

	if (kernelFsFileWriteOffset(process->procFd, ProcManProcFileEnvOffset+procData->path-ProcManEnvVarsVirtualOffset, (const uint8_t *)(tempPath), strlen(tempPath)+1)!=strlen(tempPath)+1) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not write env var path into new processes memory\n"), procManGetPidFromProcess(process));
		return false;
	}

	// Clear any registered signal handlers.
	for(uint16_t i=0; i<BytecodeSignalIdNB; ++i)
		procData->signalHandlers[i]=ProcManSignalHandlerInvalid;

	// Save proc data
	if (!procManProcessStoreProcData(process, procData)) {
		kernelLog(LogTypeWarning, kstrP("exec in %u failed - could not store procdata\n"), procManGetPidFromProcess(process));
		return false;
	}

	kernelLog(LogTypeInfo, kstrP("exec in %u succeeded\n"), procManGetPidFromProcess(process));

	return true;

#undef tempPwd
#undef tempPath
}

KernelFsFd procManProcessLoadProgmemFile(ProcManProcess *process, uint8_t *argc, char *argvStart, uint16_t argvSize, const char *envPath, const char *envPwd) {
	assert(process!=NULL);
	assert(argc!=NULL);
	assert(argvStart!=NULL);

	// Grab a copy of the exec path so we can modify it
	// (in a scratch buffer rather than on the stack, as reading the file can need a deep stack)
#define originalExecPath procManScratchBufPath2
	strcpy(originalExecPath, argvStart);

	// Normalise path
	kernelFsPathNormalise(originalExecPath);

	// If no slashes and asked, Search through PATH for matching executables.
	if (envPath!=NULL && strchr(originalExecPath, '/')==NULL) {
		const char *envPathPtr=envPath;
		while(1) {
			// End of PATH string?
			if (*envPathPtr=='\0')
				break;

			// Grab next directory part from PATH string
			const char *colonPtr=strchr(envPathPtr, ':');
			if (colonPtr!=NULL) {
				memcpy(originalExecPath, envPathPtr, colonPtr-envPathPtr);
				originalExecPath[colonPtr-envPathPtr]='\0';
				envPathPtr+=colonPtr-envPathPtr+1;
			} else {
				strcpy(originalExecPath, envPathPtr);
				envPathPtr+=strlen(originalExecPath);
			}
			if (strlen(originalExecPath)==0)
				continue;

			// Add slash and given name, then normalise and check for existence (skipping this directory if the result would be too long)
			if (procManPathAppend(originalExecPath, argvStart)) {
				kernelFsPathNormalise(originalExecPath);
				if (kernelFsFileExists(originalExecPath))
					break;
			}

			// Restore originalExecPath
			strcpy(originalExecPath, argvStart);
			kernelFsPathNormalise(originalExecPath);
		}
	}

	// If no slash at start and asked, make path absolute.
	if (envPwd!=NULL && originalExecPath[0]!='/') {
		strcpy(originalExecPath, envPwd);
		if (!procManPathAppend(originalExecPath, argvStart)) { // argvStart has not been modified yet so we can use it
			kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - path '%s/%s' too long\n"), procManGetPidFromProcess(process), envPwd, argvStart);
			return KernelFsFdInvalid;
		}
		kernelFsPathNormalise(originalExecPath);
	}

	// Check path is valid
	if (!kernelFsPathIsValid(originalExecPath)) {
		kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - path '%s' not valid\n"), procManGetPidFromProcess(process), originalExecPath);
		return KernelFsFdInvalid;
	}

	if (kernelFsFileIsDir(originalExecPath)) {
		kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - path '%s' is a directory\n"), procManGetPidFromProcess(process), originalExecPath);
		return KernelFsFdInvalid;
	}

	// Attempt to read magic bytes and handle any special logic such as the '#!' shebang syntax
	KernelFsFd newProgmemFd=KernelFsFdInvalid;
	uint8_t magicByteRecursionCount, magicByteRecursionCountMax=8;
	for(magicByteRecursionCount=0; magicByteRecursionCount<magicByteRecursionCountMax; ++magicByteRecursionCount) {
		const char *loopExecFile=(magicByteRecursionCount>0 ? argvStart : originalExecPath);

		// Attempt to open program file
		newProgmemFd=kernelFsFileOpen(loopExecFile, KernelFsFdModeRO);
		if (newProgmemFd==KernelFsFdInvalid) {
			kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - could not open program at '%s'\n"), procManGetPidFromProcess(process), loopExecFile);
			return KernelFsFdInvalid;
		}

		// Read first two bytes to decide how to execute
		uint8_t magicBytes[2];
		if (kernelFsFileRead(newProgmemFd, magicBytes, 2)!=2) {
			kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - could not read 2 magic bytes at start of '%s', fd %u\n"), procManGetPidFromProcess(process), loopExecFile, newProgmemFd);
			kernelFsFileClose(newProgmemFd);
			return KernelFsFdInvalid;
		}

		if (magicBytes[0]==BytecodeMagicByte1 && magicBytes[1]==BytecodeMagicByte2) {
			// A standard native executable - no special handling required (the magic bytes run as harmless instructions)

			// Write to log
			kernelLog(LogTypeInfo, kstrP("loading executable in %u - magic bytes '//' detected, assuming native executable (prev exec path '%s', fd %u)\n"), procManGetPidFromProcess(process), loopExecFile, newProgmemFd);
			break;
		} else if (magicBytes[0]=='#' && magicBytes[1]=='!') {
			// An interpreter (with path following after '#!') should be used instead to run this file.
			if (!procManProcessLoadInterpreter(process, newProgmemFd, argc, argvStart, argvSize, loopExecFile))
				return KernelFsFdInvalid;

			// Loop again in an attempt to load interpreter
		} else {
			kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - unknown magic byte sequence 0x%02X%02X at start of '%s', fd %u\n"), procManGetPidFromProcess(process), magicBytes[0], magicBytes[1], loopExecFile, newProgmemFd);
			kernelFsFileClose(newProgmemFd);
			return KernelFsFdInvalid;
		}
	}

	if (newProgmemFd==KernelFsFdInvalid || magicByteRecursionCount==magicByteRecursionCountMax) {
		kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - could not open progmem file (shebang infinite recursion perhaps?) ('%s', fd %u)\n"), procManGetPidFromProcess(process), argvStart, newProgmemFd);
		return KernelFsFdInvalid;
	}

	return newProgmemFd;

#undef originalExecPath
}

bool procManProcessLoadInterpreter(ProcManProcess *process, KernelFsFd newProgmemFd, uint8_t *argc, char *argvStart, uint16_t argvSize, const char *loopExecFile) {
	// Read interpreter path string
	char interpreterPath[KernelFsPathMax];
	KernelFsFileOffset readCount=kernelFsFileReadOffset(newProgmemFd, 2, (uint8_t *)interpreterPath, KernelFsPathMax-1);
	interpreterPath[readCount]='\0'; // note: readCount may be 0 (e.g. file only contains '#!'), in which case the newline check below fails

	// Look for newline and if found terminate string here
	char *newlinePtr=strchr(interpreterPath, '\n');
	if (newlinePtr==NULL) {
		kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - '#!' not followed by interpreter path (prev exec path '%s', fd %u)\n"), procManGetPidFromProcess(process), loopExecFile, newProgmemFd);
		kernelFsFileClose(newProgmemFd);
		return false;
	}
	*newlinePtr='\0';

	// Write to log
	kernelFsPathNormalise(interpreterPath);
	kernelLog(LogTypeInfo, kstrP("loading executable in %u - magic bytes '#!' detected, using interpreter '%s' (prev exec path '%s', fd %u)\n"), procManGetPidFromProcess(process), interpreterPath, loopExecFile, newProgmemFd);

	// Close the original progmem file
	kernelFsFileClose(newProgmemFd);

	// Update args - set interpreter path as 1st arg, and the (absolute) script path as 2nd, followed by any other original arguments
	if (!procManArgvUpdateForInterpreter(argc, argvStart, argvSize, interpreterPath, loopExecFile)) {
		kernelLog(LogTypeWarning, kstrP("loading executable in %u failed - arguments too long after adding interpreter '%s'\n"), procManGetPidFromProcess(process), interpreterPath);
		return false;
	}

	return true;
}

bool procManProcessMemoryStrlen(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord strAddr, BytecodeWord *len) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(len!=NULL);

	for(*len=0; 1; ++*len) {
		uint8_t c;
		if (!procManProcessMemoryReadByte(process, procData, strAddr, &c))
			return false;
		if (c=='\0')
			break;
		strAddr++;
	}

	return true;
}

bool procManProcessMemmove(ProcManProcess *process, ProcManProcessProcData *procData, BytecodeWord destAddr, BytecodeWord srcAddr, BytecodeWord size) {
	assert(process!=NULL);
	assert(procData!=NULL);

	if (destAddr<srcAddr) {
		uint16_t i=0;
		while(i<size) {
			KernelFsFileOffset chunkSize=size-i;
			if (chunkSize>256)
				chunkSize=256;

			if (!procManProcessMemoryReadBlock(process, procData, srcAddr+i, (uint8_t *)procManScratchBuf256, chunkSize, true))
				return false;
			if (!procManProcessMemoryWriteBlock(process, procData, destAddr+i, (const uint8_t *)procManScratchBuf256, chunkSize))
				return false;

			i+=chunkSize;
		}
	} else {
		// dest>=src reverse case
		// note: brackets around (size-chunkSize) are essential due to using unsigned integers
		uint16_t i=0;
		while(i<size) {
			KernelFsFileOffset chunkSize=size-i;
			if (chunkSize>256)
				chunkSize=256;

			if (!procManProcessMemoryReadBlock(process, procData, srcAddr+(size-chunkSize)-i, (uint8_t *)procManScratchBuf256, chunkSize, true))
				return false;
			if (!procManProcessMemoryWriteBlock(process, procData, destAddr+(size-chunkSize)-i, (const uint8_t *)procManScratchBuf256, chunkSize))
				return false;

			i+=chunkSize;
		}
	}

	return true;
}

bool procManProcessRead(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	BytecodeWord offset=procData->regs[2];
	return procManProcessReadCommon(process, procData, offset);
}

bool procManProcessRead32(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	uint16_t offsetPtr=procData->regs[2];
	BytecodeDoubleWord offset;
	if (!procManProcessMemoryReadDoubleWord(process, procData, offsetPtr, &offset))
		return false;

	return procManProcessReadCommon(process, procData, offset);
}

bool procManProcessReadCommon(ProcManProcess *process, ProcManProcessProcData *procData, KernelFsFileOffset offset) {
	assert(process!=NULL);
	assert(procData!=NULL);

	// Grab read parameters
	ProcManLocalFd localFd=procData->regs[1];
	uint16_t bufAddr=procData->regs[3];
	BytecodeWord len=procData->regs[4];

	// Grab global fd from local one
	KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
	if (globalFd==KernelFsFdInvalid)
		return false;

	// Read a block at a time
	BytecodeWord i=0;
	while(i<len) {
		BytecodeWord chunkSize=len-i;
		if (chunkSize>256)
			chunkSize=256;

		BytecodeWord read=kernelFsFileReadOffset(globalFd, offset+i, (uint8_t *)procManScratchBuf256, chunkSize);
		if (read==0)
			break;

		if (!procManProcessMemoryWriteBlock(process, procData, bufAddr+i, (const uint8_t *)procManScratchBuf256, read))
			return false;

		i+=read;
		if (read<chunkSize)
			break;
	}

	// Update r0 to indicate how many bytes were read
	procData->regs[0]=i;

	return true;
}

bool procManProcessReadLine(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	// Grab parameters (fd, pointer to 32 bit offset, buffer and its size)
	ProcManLocalFd localFd=procData->regs[1];
	uint16_t offsetPtr=procData->regs[2];
	uint16_t bufAddr=procData->regs[3];
	uint16_t bufLen=procData->regs[4];

	KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
	if (globalFd==KernelFsFdInvalid)
		return false;

	uint16_t done=process->stateData.waitingReadLine.done;
	if (bufLen==0) {
		procData->regs[0]=0;
		return true;
	}
	uint16_t max=bufLen-1; // leave room for null terminator

	if (kernelFsFileIsCharacterFd(globalFd)) {
		// Character devices (e.g. the terminal or a pipe) cannot be read ahead without losing data, so read a byte at a time
		// (collecting them in the scratch buffer, to be copied into the process's memory in one go)
		uint16_t chunkLen=0;
		bool wait=false;
		while(done+chunkLen<max) {
			// No data yet? Wait for more, keeping what we have so far (so that the caller gets a whole line, as if blocking on each byte)
			if (!kernelFsFileCanRead(globalFd)) {
				wait=true;
				break;
			}

			int16_t c=kernelFsFileReadCharacter(globalFd);
			if (c<0)
				break; // end of file
			procManScratchBuf256[chunkLen++]=c;
			if (c=='\n')
				break;
			if (chunkLen==sizeof(procManScratchBuf256)) {
				if (!procManProcessMemoryWriteBlock(process, procData, bufAddr+done, (const uint8_t *)procManScratchBuf256, chunkLen))
					return false;
				done+=chunkLen;
				chunkLen=0;
			}
		}
		if (chunkLen>0 && !procManProcessMemoryWriteBlock(process, procData, bufAddr+done, (const uint8_t *)procManScratchBuf256, chunkLen))
			return false;
		done+=chunkLen;
		if (wait) {
			if (!procManProcessMemoryWriteByte(process, procData, bufAddr+done, '\0'))
				return false;
			process->state=ProcManProcessStateWaitingReadLine;
			process->stateData.waitingReadLine.globalFd=globalFd;
			process->stateData.waitingReadLine.done=done;
			return true;
		}
	} else {
		// Other files can be read a block at a time from the given offset, stopping after the first newline
		KernelFsFileOffset offset;
		if (!procManProcessMemoryReadDoubleWord(process, procData, offsetPtr, &offset))
			return false;
		while(done<max) {
			uint16_t chunkSize=max-done;
			if (chunkSize>64)
				chunkSize=64; // lines are usually short, so avoid reading much past the newline
			uint16_t read=kernelFsFileReadOffset(globalFd, offset+done, (uint8_t *)procManScratchBuf256, chunkSize);
			uint16_t keep=0;
			while(keep<read && procManScratchBuf256[keep++]!='\n')
				;
			if (keep>0 && !procManProcessMemoryWriteBlock(process, procData, bufAddr+done, (const uint8_t *)procManScratchBuf256, keep))
				return false;
			done+=keep;
			if (keep<chunkSize || procManScratchBuf256[keep-1]=='\n')
				break; // newline or end of file
		}
	}

	// Null-terminate and return length
	if (!procManProcessMemoryWriteByte(process, procData, bufAddr+done, '\0'))
		return false;
	procData->regs[0]=done;
	return true;
}

bool procManProcessWrite(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	uint16_t offset=procData->regs[2];
	return procManProcessWriteCommon(process, procData, offset, ProcManProcessStateWaitingWrite);
}

bool procManProcessWrite32(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	uint16_t offsetPtr=procData->regs[2];
	KernelFsFileOffset offset;
	if (!procManProcessMemoryReadDoubleWord(process, procData, offsetPtr, &offset))
		return false;

	return procManProcessWriteCommon(process, procData, offset, ProcManProcessStateWaitingWrite32);
}

bool procManProcessWriteCommon(ProcManProcess *process, ProcManProcessProcData *procData, KernelFsFileOffset offset, ProcManProcessState waitState) {
	assert(process!=NULL);
	assert(procData!=NULL);

	// Grab write parameters
	ProcManLocalFd localFd=procData->regs[1];
	uint16_t bufAddr=procData->regs[3];
	KernelFsFileOffset len=procData->regs[4];

	// Grab global fd from local one
	KernelFsFd globalFd=procManProcessGetGlobalFdFromLocal(process, procData, localFd);
	if (globalFd==KernelFsFdInvalid)
		return false;

	// Write up to a block at a time (carrying on from where we got to if we had to wait for space)
	KernelFsFileOffset i=process->stateData.waitingWrite.written;
	while(i<len) {
		KernelFsFileOffset chunkSize=len-i;
		if (chunkSize>256)
			chunkSize=256;

		if (!procManProcessMemoryReadBlock(process, procData, bufAddr+i, (uint8_t *)procManScratchBuf256, chunkSize, true))
			return false;
		KernelFsFileOffset written;
		if (procData->appendFds & (1u<<(localFd-1)))
			written=kernelFsFileAppend(globalFd, (const uint8_t *)procManScratchBuf256, chunkSize);
		else
			written=kernelFsFileWriteOffset(globalFd, offset+i, (const uint8_t *)procManScratchBuf256, chunkSize);
		i+=written;
		if (written<chunkSize)
			break;
	}

	// Stopped early because a character device (e.g. a pipe) is full? If so wait for space then carry on, so that the whole write completes (otherwise e.g. lines written into a pipe could be cut short).
	if (i<len && !kernelFsFileCanWrite(globalFd)) {
		process->state=waitState;
		process->stateData.waitingWrite.globalFd=globalFd;
		process->stateData.waitingWrite.written=i;
		return true;
	}

	// Update r0 to indicate number of bytes written
	procData->regs[0]=i;

	return true;
}

bool procManOpenModeIsValid(BytecodeWord mode) {
	KernelFsFdMode baseMode=(mode & ~ProcManOpenModeAppendFlag);
	if (baseMode==KernelFsFdModeNone || baseMode>=KernelFsFdModeMax)
		return false;
	if ((mode & ProcManOpenModeAppendFlag) && !(baseMode & KernelFsFdModeWO))
		return false; // append only makes sense when writing
	return true;
}

ProcManLocalFd procManProcessOpenFile(ProcManProcess *process, ProcManProcessProcData *procData, const char *path, uint8_t modeAndFlags) {
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(path!=NULL);

	KernelFsFdMode mode=(modeAndFlags & ~ProcManOpenModeAppendFlag);

	// Ensure mode is sensible
	if (!procManOpenModeIsValid(modeAndFlags)) {
		kernelLog(LogTypeWarning, kstrP("failed to open file: path '%s', bad mode %u, process %u (%s)\n"), path, mode, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		return ProcManLocalFdInvalid;
	}

	// Ensure process has a spare slot in the fds table
	ProcManLocalFd localFd;
	for(localFd=1; localFd<ProcManMaxFds; ++localFd)
		if (procData->fds[localFd-1]==KernelFsFdInvalid)
			break;

	if (localFd==ProcManMaxFds) {
		kernelLog(LogTypeWarning, kstrP("failed to open file: path '%s', mode %c%c, fds table full, process %u (%s)\n"), path, ((mode & KernelFsFdModeRO) ? 'R' : '-'), ((mode & KernelFsFdModeWO) ? 'W' : '-'), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		return ProcManLocalFdInvalid;
	}

	// Attempt to open file (and if successful add to fds table)
	procData->fds[localFd-1]=kernelFsFileOpen(path, mode);
	if (procData->fds[localFd-1]==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("failed to open file: path '%s', mode %c%c, open failed, process %u (%s)\n"), path, ((mode & KernelFsFdModeRO) ? 'R' : '-'), ((mode & KernelFsFdModeWO) ? 'W' : '-'), procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		return ProcManLocalFdInvalid;
	}

	// Note whether writes should append
	uint8_t appendBit=(1u<<(localFd-1));
	if (modeAndFlags & ProcManOpenModeAppendFlag)
		procData->appendFds|=appendBit;
	else
		procData->appendFds&=~appendBit;

	// Write to log.
	kernelLog(LogTypeInfo, kstrP("opened userspace file: path '%s', mode %c%c, local fd %u, global fd %u, process %u (%s)\n"), path, ((mode & KernelFsFdModeRO) ? 'R' : '-'), ((mode & KernelFsFdModeWO) ? 'W' : '-'), localFd, procData->fds[localFd-1], procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));

	return localFd;
}

void procManProcessCloseFile(ProcManProcess *process, ProcManProcessProcData *procData, ProcManLocalFd localFd) {
	assert(process!=NULL);
	assert(procData!=NULL);

	// Special case for invalid fd (must be null-op)
	if (localFd==ProcManLocalFdInvalid)
		return;

	// Fd out of range?
	if (localFd>=ProcManMaxFds) {
		kernelLog(LogTypeWarning, kstrP("close syscall, local fd %u outside of valid range, process %u (%s)\n"), localFd ,procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		return;
	}

	// Is there actually an open file in the fd table for the given fd?
	if (procData->fds[localFd-1]==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not close file, local fd %u is unused, process %u (%s)\n"), localFd ,procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		return;
	}

	// Grab path first for logging, before we close the file and lose it.
	KStr pathKStr=kernelFsGetFilePath(procData->fds[localFd-1]);
	if (kstrIsNull(pathKStr)) {
		kernelLog(LogTypeWarning, kstrP("could not close file, global fd %u not open (local fd %u), process %u (%s)\n"), procData->fds[localFd-1], localFd, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
		procData->fds[localFd-1]=KernelFsFdInvalid; // might as well remove for safety
		procData->appendFds&=~(1u<<(localFd-1));
		return;
	}

	char path[KernelFsPathMax];
	kstrStrcpy(path, pathKStr);

	// Close file
	unsigned newRefCount=kernelFsFileClose(procData->fds[localFd-1]);

	// Special case - is this a pipe file which now has no more references?
	unsigned pipeId=(kstrStrncmp(path, kstrP("/dev/pipe"), 9)==0 ? atoi(path+9) : 0);
	if (pipeId>0 && !kernelFsFileIsOpen(path)) {
		// Unmount circular buffer
		kernelUnmount(path);

		// Delete backing file
		char backingPath[KernelFsPathMax];
		procManMakeIdPath(backingPath, kstrP("/tmp/pipe"), pipeId);
		kernelFsFileDelete(backingPath);
	}

	// Write to log
	if (pipeId>0)
		kernelLog(LogTypeInfo, kstrP("closed userspace reference to pipe file '%s', local fd %u, global fd %u, new ref count %u, process %u (%s)\n"), path, localFd, procData->fds[localFd-1], newRefCount, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));
	else
		kernelLog(LogTypeInfo, kstrP("closed userspace reference to file '%s', local fd %u, global fd %u, new ref count %u, process %u (%s)\n"), path, localFd, procData->fds[localFd-1], newRefCount, procManGetPidFromProcess(process), procManGetExecPathFromProcess(process));

	// Remove from fd table
	procData->fds[localFd-1]=KernelFsFdInvalid;
	procData->appendFds&=~(1u<<(localFd-1));
}

KernelFsFd procManProcessGetGlobalFdFromLocal(ProcManProcess *process, ProcManProcessProcData *procData, ProcManLocalFd localFd) {
	assert(process!=NULL);
	assert(procData!=NULL);

	// Bad localFd?
	if (localFd==ProcManLocalFdInvalid || localFd>=ProcManMaxFds)
		return KernelFsFdInvalid;

	// Lookup global fd in table
	KernelFsFd globalFd=procData->fds[localFd-1];

	// Check for bad fd globally
	// TODO: should we terminate the process if this check fails? it suggests that the fds array is corrupt
	if (!kernelFsFileIsOpenByFd(globalFd))
		return KernelFsFdInvalid;

	assert(globalFd!=KernelFsFdInvalid && globalFd<KernelFsFdMax);
	return globalFd;
}

KernelFsFd procManProcessGetGlobalFdFromLocalWithPid(ProcManPid pid, ProcManLocalFd localFd) {
	assert(pid<ProcManPidMax);
	assert(localFd<ProcManMaxFds);

	// Invalid local fd?
	if (localFd==ProcManLocalFdInvalid)
		return KernelFsFdInvalid;

	// Grab process (if exists)
	ProcManProcess *process=procManGetProcessByPid(pid);
	if (process==NULL)
		return KernelFsFdInvalid;

	// Load proc data
	ProcManProcessProcData procData;
	if (!procManProcessLoadProcData(process, &procData))
		return KernelFsFdInvalid;

	// Lookup in fds table
	return procData.fds[localFd-1];
}

void procManResetInstructionCounters(void) {
	for(ProcManPid i=0; i<ProcManPidMax; ++i)
		procManData.processes[i].instructionCounter=0;
}

void procManProcessDebug(ProcManProcess *process, ProcManProcessProcData *procData) {
	assert(process!=NULL);
	assert(procData!=NULL);

	// Simply print PID and register values
	kernelLog(LogTypeInfo, kstrP("Process %u debug: r0=%u, r1=%u, r2=%u, r3=%u, r4=%u, r5=%u, r6=%u, r7=%u\n"), procManGetPidFromProcess(process), procData->regs[0], procData->regs[1], procData->regs[2], procData->regs[3], procData->regs[4], procData->regs[5], procData->regs[6], procData->regs[7]);
}

char *procManArgvStringGetArgN(uint8_t argc, char *argvStart, uint8_t n) {
	assert(argvStart!=NULL);

	// Check n is in range
	if (n>=argc)
		return NULL;

	// Look for argument by looping over all that come before it.
	while(n>0)
		n-=(*argvStart++=='\0');

	return argvStart;
}

const char *procManArgvStringGetArgNConst(uint8_t argc, const char *argvStart, uint8_t n) {
	assert(argvStart!=NULL);

	// Check n is in range
	if (n>=argc)
		return NULL;

	// Look for argument by looping over all that come before it.
	while(n>0)
		n-=(*argvStart++=='\0');

	return argvStart;
}

int procManArgvStringGetTotalSize(uint8_t argc, const char *argvStart) {
	assert(argvStart!=NULL);

	int len=0;
	while(argc>0)
		argc-=(argvStart[len++]=='\0');
	return len;
}

void procManArgvStringPathNormaliseArg0(uint8_t argc, char *argvStart) {
	assert(argvStart!=NULL);

	// Ensure argc is sensible
	if (argc<1)
		return;

	// Grab total size before we lose this info after normalise call.
	int preTotalSize=procManArgvStringGetTotalSize(argc, argvStart);

	// Normalise path, making a note of the size reduction
	// We note sizes because normalise may shorten the first argument,
	// which causes issues as 2nd arg should start straight after.
	int preSize=strlen(argvStart)+1;
	kernelFsPathNormalise(argvStart);
	int postSize=strlen(argvStart)+1;
	assert(postSize<=preSize);

	// Move down all other arguments (skip if no other args or no change)
	if (argc<2 || postSize==preSize)
		return;

	memmove(argvStart+postSize, argvStart+preSize, preTotalSize-preSize);
}

bool procManPathAppend(char *path, const char *name) {
	assert(path!=NULL);
	assert(name!=NULL);

	size_t pathLen=strlen(path);
	size_t nameLen=strlen(name);
	if (pathLen+1+nameLen+1>KernelFsPathMax)
		return false;

	path[pathLen]='/';
	memcpy(path+pathLen+1, name, nameLen+1);

	return true;
}

bool procManArgvUpdateForInterpreter(uint8_t *argc, char *argvStart, uint16_t argvSize, const char *interpreterPath, const char *scriptPath) {
	assert(argc!=NULL);
	assert(*argc>0);
	assert(argvStart!=NULL);
	assert(interpreterPath!=NULL);
	assert(scriptPath!=NULL);

	uint16_t interpreterPathSize=strlen(interpreterPath)+1;
	uint16_t scriptPathSize=strlen(scriptPath)+1;
	uint16_t arg0Size=strlen(argvStart)+1;
	uint16_t totalSize=procManArgvStringGetTotalSize(*argc, argvStart);

	// Check new arguments will fit
	if (*argc==UINT8_MAX || ((uint32_t)totalSize)-arg0Size+interpreterPathSize+scriptPathSize>argvSize)
		return false;

	// Note: scriptPath may point into argvStart (as argv[0]), so copy it to the right place before overwriting anything
	// Move remaining arguments (after argv[0]) to their new location
	memmove(argvStart+interpreterPathSize+scriptPathSize, argvStart+arg0Size, totalSize-arg0Size);

	// Place script path in 2nd argument (memmove as it may overlap if it was argv[0])
	memmove(argvStart+interpreterPathSize, scriptPath, scriptPathSize);

	// Place interpreter path in 1st argument
	memcpy(argvStart, interpreterPath, interpreterPathSize);

	++*argc;

	return true;
}

void procManPrefetchDataClear(ProcManPrefetchData *pd) {
	assert(pd!=NULL);

	pd->len=0;
	pd->flashState=ProcManPrefetchFlashUnknown;
	pd->ram=NULL;
}

bool procManPrefetchDataReadByte(ProcManPrefetchData *pd, ProcManProcess *process, ProcManProcessProcData *procData, uint16_t addr, uint8_t *value) {
	assert(pd!=NULL);
	assert(process!=NULL);
	assert(procData!=NULL);
	assert(value!=NULL);

	// Not already in cache?
	if (addr<pd->baseAddr || addr>=pd->baseAddr+pd->len) {
		// Attempt to read largest block we can, but try smaller sizes if this fails.
		for(pd->len=ProcManPrefetchDataBufferSize; pd->len>0; pd->len/=2)
			if (procManProcessMemoryReadBlock(process, procData, addr, pd->buffer, pd->len, false))
				break;

		// Could we not even read the requested byte?
		if (pd->len==0)
			return false;

		// At least one byte read - update base address
		pd->baseAddr=addr;
	}

	// Grab from cache
	*value=pd->buffer[addr-pd->baseAddr];
	return true;
}

void procManArgvDebug(uint8_t argc, const char *argvStart) {
	assert(argvStart!=NULL);

	kernelLog(LogTypeInfo, kstrP("Argv Debug: argc=%u, arg0='%s'\n"), argc, argvStart);
	for(int i=1; i<argc; ++i) {
		const char *arg=procManArgvStringGetArgNConst(argc, argvStart, i);
		kernelLog(LogTypeInfo, kstrP("Argv Debug:         arg%u='%s'\n"), i, arg);
	}
}

void procManMakeIdPath(char *buf, KStr prefix, uint8_t id) {
	kstrStrcpy(buf, prefix);
	char *end=buf+strlen(buf);
	#ifdef ARDUINO
	utoa(id, end, 10);
	#else
	sprintf(end, "%u", id);
	#endif
}

const KernelFsFlashRegion *procManProgmemFlashGet(KernelFsFd fd) {
	if (fd==KernelFsFdInvalid)
		return NULL;

	// Check cache
	for(uint8_t i=0; i<ProcManProgmemFlashCacheSize; ++i) {
		ProcManProgmemFlashCacheEntry *entry=&procManProgmemFlashCache[i];
		if (entry->fd==fd)
			return (entry->isFlash ? &entry->region : NULL);
	}

	// Miss - look up and replace oldest entry
	ProcManProgmemFlashCacheEntry *entry=&procManProgmemFlashCache[procManProgmemFlashCacheNext];
	procManProgmemFlashCacheNext=(procManProgmemFlashCacheNext+1)%ProcManProgmemFlashCacheSize;
	entry->fd=fd;
	entry->isFlash=kernelFsFileGetFlash(fd, &entry->region);
	return (entry->isFlash ? &entry->region : NULL);
}

void procManProgmemFdClose(KernelFsFd fd) {
	// Clear any cache entry (the fd may be reused for another file once closed)
	for(uint8_t i=0; i<ProcManProgmemFlashCacheSize; ++i)
		if (procManProgmemFlashCache[i].fd==fd)
			procManProgmemFlashCache[i].fd=KernelFsFdInvalid;

	kernelFsFileClose(fd);
}
