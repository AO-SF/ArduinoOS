#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "bytecode.h"
#include "ktime.h"
#include "procman.h"

#define PathMax 64 // TODO: use KernelFsPathMax
#define InitPid 0
#define FdStdin 1
#define FdStdout 2

typedef struct {
	int argc;

	BytecodeWord pwd;
	BytecodeWord path;
} ProcessEnvVars;

typedef struct {
	BytecodeWord regs[8];

	uint8_t memory[BytecodeMemoryTotalSize]; // combined progmem+ram

	unsigned skipCounter; // skip next n instructions?

	uint64_t instructionCount; // executed (not counting skipped instructions)
	uint64_t skippedCount;
	uint64_t *profileCounts; // per instruction address (of executed instructions), if --profile given
	BytecodeWord pid;

	ProcessEnvVars envVars;
} Process;

Process *process=NULL;
bool infoSyscalls=false;
bool infoInstructions=false;
bool infoState=false;
bool slow=false;
bool passOnExitStatus=false;
bool printCount=false;
const char *profilePath=NULL;
int exitStatus=EXIT_SUCCESS;

uint64_t bootTimeMs;

bool processRunNextInstruction(Process *process);
void processDebug(const Process *process);

int emulatorClz8(uint8_t x);
int emulatorClz16(uint16_t x);

uint64_t getMonotonicTimeMs(void); // real time since start, or with --board-clock/--us-per-instruction the time the board would have taken
uint64_t getRealTimeMs(void);

// Simulated board clock (--board-clock or --us-per-instruction)
bool boardClock=false;
uint64_t boardClockFlatNs=0; // if non-zero (--us-per-instruction), every instruction takes this long
uint64_t boardClockNs=0;
#define EmuSkippedNs 1200 // board time for each instruction a taken skip passes over (see emuInstructionCostNs)
uint64_t emuInstructionCostNs(const Process *process, const BytecodeInstructionInfo *info);

// Open files (local fds 3-8 map onto host files - stdin and stdout are fds 1 and 2). Paths are host paths (relative ones are relative to the
// emulator's working directory, or for openat to the directory's path).
#define EmuFdMax 8
typedef struct {
	int hostFd; // -1 if unused
	bool append;
	uint8_t mode; // 1 read only, 2 write only, 3 read and write
	char path[PATH_MAX];
} EmuFile;
EmuFile emuFiles[EmuFdMax+1];

void emuFilesInit(void) {
	for(unsigned i=0; i<=EmuFdMax; ++i)
		emuFiles[i].hostFd=-1;
}

EmuFile *emuFileGet(BytecodeWord fd) {
	return (fd>FdStdout && fd<=EmuFdMax && emuFiles[fd].hostFd>=0 ? &emuFiles[fd] : NULL);
}

// Reads a null-terminated string from process memory, returning false if it is too long
bool emuReadString(const Process *process, BytecodeWord addr, char *out, size_t outSize) {
	for(size_t i=0; i<outSize; ++i) {
		out[i]=process->memory[(BytecodeWord)(addr+i)];
		if (out[i]=='\0')
			return true;
	}
	return false;
}

// 32 bit values in process memory are big endian (as load16/store16)
uint32_t emuRead32(const Process *process, BytecodeWord addr) {
	uint32_t value=0;
	for(unsigned i=0; i<4; ++i)
		value=(value<<8)|process->memory[(BytecodeWord)(addr+i)];
	return value;
}

void emuWrite32(Process *process, BytecodeWord addr, uint32_t value) {
	for(int i=3; i>=0; --i) {
		process->memory[(BytecodeWord)(addr+i)]=(value&0xFF);
		value>>=8;
	}
}

// Limits a buffer in process memory to the end of the address space
uint16_t emuClampLen(BytecodeWord addr, uint16_t len) {
	return (((uint32_t)addr)+len>BytecodeMemoryTotalSize ? BytecodeMemoryTotalSize-addr : len);
}

uint16_t emuFdRead(Process *process, BytecodeWord fd, uint32_t offset, BytecodeWord bufAddr, uint16_t len) {
	len=emuClampLen(bufAddr, len);
	if (fd==FdStdin) {
		ssize_t result=read(STDIN_FILENO, &process->memory[bufAddr], len);
		return (result>0 ? result : 0);
	}
	EmuFile *file=emuFileGet(fd);
	if (file==NULL || !(file->mode&1))
		return 0;
	ssize_t result=pread(file->hostFd, &process->memory[bufAddr], len, offset);
	return (result>0 ? result : 0);
}

uint16_t emuFdWrite(Process *process, BytecodeWord fd, uint32_t offset, BytecodeWord bufAddr, uint16_t len) {
	len=emuClampLen(bufAddr, len);
	if (fd==FdStdout) {
		fwrite(&process->memory[bufAddr], 1, len, stdout);
		fflush(stdout);
		return len;
	}
	EmuFile *file=emuFileGet(fd);
	if (file==NULL || !(file->mode&2))
		return 0;
	ssize_t result;
	if (file->append) {
		if (lseek(file->hostFd, 0, SEEK_END)<0)
			return 0;
		result=write(file->hostFd, &process->memory[bufAddr], len);
	} else
		result=pwrite(file->hostFd, &process->memory[bufAddr], len, offset);
	return (result>0 ? result : 0);
}

BytecodeWord emuOpen(const char *path, BytecodeWord mode) {
	bool append=(mode&4);
	mode&=~4;
	if (mode<1 || mode>3 || (append && !(mode&2)))
		return 0;

	struct stat st;
	if (stat(path, &st)!=0)
		return 0; // as in the kernel, open does not create files (resizefile does)
	bool isDir=S_ISDIR(st.st_mode);
	if (isDir && mode!=1)
		return 0;

	for(BytecodeWord fd=FdStdout+1; fd<=EmuFdMax; ++fd) {
		if (emuFiles[fd].hostFd>=0)
			continue;
		int flags=(isDir ? O_RDONLY|O_DIRECTORY : (mode==1 ? O_RDONLY : (mode==2 ? O_WRONLY : O_RDWR)));
		int hostFd=open(path, flags);
		if (hostFd<0)
			return 0;
		emuFiles[fd].hostFd=hostFd;
		emuFiles[fd].mode=mode;
		emuFiles[fd].append=append;
		if (realpath(path, emuFiles[fd].path)==NULL)
			snprintf(emuFiles[fd].path, sizeof(emuFiles[fd].path), "%s", path);
		return fd;
	}
	return 0;
}

bool emuResize(const char *path, uint32_t size) {
	int hostFd=open(path, O_WRONLY|O_CREAT, 0644);
	if (hostFd<0)
		return false;
	bool result=(ftruncate(hostFd, size)==0);
	close(hostFd);
	return result;
}

uint32_t emuFileLen(const char *path) {
	struct stat st;
	return (stat(path, &st)==0 && S_ISREG(st.st_mode) ? st.st_size : 0);
}


int main(int argc, char **argv) {
	emuFilesInit();
	FILE *inputFile=NULL;

	// Parse arguments
	if (argc<2) {
		printf("Usage: %s [--infosyscalls] [--infoinstructions] [--infostate] [--slow] [--passonexitstatus] [--count] [--profile FILE] [--board-clock] [--us-per-instruction N] inputfile [inputargs ...]\n", argv[0]);
		printf("	--count: print the number of instructions executed (and skipped) to stderr at exit\n");
		printf("	--profile FILE: at exit write each executed instruction address and its count (as text, 'ADDR COUNT' in hex and decimal) to FILE\n");
		printf("	--board-clock: the monotonic time syscalls give the time the program would have taken on the Arduino (estimated from each instruction's measured cost) rather than real time\n");
		printf("	--us-per-instruction N: as --board-clock, but every instruction takes N microseconds\n");
		goto done;
	}

	int i;
	for(i=1; i<argc; ++i) {
		if (strncmp(argv[i], "--", 2)!=0)
			break;
		if (strcmp(argv[i], "--infosyscalls")==0)
			infoSyscalls=true;
		else if (strcmp(argv[i], "--infoinstructions")==0)
			infoInstructions=true;
		else if (strcmp(argv[i], "--infostate")==0)
			infoState=true;
		else if (strcmp(argv[i], "--passonexitstatus")==0)
			passOnExitStatus=true;
		else if (strcmp(argv[i], "--slow")==0)
			slow=true;
		else if (strcmp(argv[i], "--count")==0)
			printCount=true;
		else if (strcmp(argv[i], "--profile")==0 && i+1<argc)
			profilePath=argv[++i];
		else if (strcmp(argv[i], "--board-clock")==0)
			boardClock=true;
		else if (strcmp(argv[i], "--us-per-instruction")==0 && i+1<argc) {
			boardClock=true;
			boardClockFlatNs=(uint64_t)(atof(argv[++i])*1000.0);
			if (boardClockFlatNs==0)
				boardClockFlatNs=1;
		}
		else
			printf("Warning: unknown option '%s'\n", argv[i]);
	}

	const int inputArgBaseIndex=i;

	// Allocate process data struct
	process=malloc(sizeof(Process));
	if (process==NULL) {
		printf("Error: Could not allocate process data struct\n");
		goto done;
	}

	process->regs[BytecodeRegisterSP]=0;
	process->regs[BytecodeRegisterIP]=0;
	process->skipCounter=0;
	process->instructionCount=0;
	process->skippedCount=0;
	process->profileCounts=NULL;
	if (profilePath!=NULL) {
		process->profileCounts=calloc(BytecodeMemoryProgmemSize, sizeof(uint64_t));
		if (process->profileCounts==NULL) {
			printf("Error: Could not allocate profiling counts\n");
			goto done;
		}
	}
	srand(time(NULL));
	process->pid=(rand()%(ProcManPidMax-1))+1; // +1 to avoid InitPid at 0

	process->envVars.argc=argc-inputArgBaseIndex;
	BytecodeWord upperRegionOffset=63*1024;
	for(unsigned i=0; i<process->envVars.argc; ++i) {
		const char *arg=argv[i+inputArgBaseIndex];
		strcpy(((char *)(process->memory+upperRegionOffset)), arg);
		upperRegionOffset+=strlen(arg)+1;
	}

	process->envVars.pwd=upperRegionOffset;
	strcpy(((char *)(process->memory+process->envVars.pwd)), "/bin");
	upperRegionOffset+=strlen("/bin")+1;

	process->envVars.path=upperRegionOffset;
	strcpy(((char *)(process->memory+process->envVars.path)), "/usr/games:/usr/bin:/bin:");
	upperRegionOffset+=strlen("/usr/games:/usr/bin:/bin:")+1;

	// Read-in input file
	const char *inputPath=argv[inputArgBaseIndex];
	if (strcmp(inputPath, "-")!=0) {
		// Read standard file
		inputFile=fopen(inputPath, "r");
		if (inputFile==NULL) {
			printf("Error: Could not open input file '%s' for reading\n", inputPath);
			goto done;
		}
	} else {
		// Read from stdin instead
		inputFile=stdin;
	}

	int c;
	uint8_t *next=process->memory;
	c=fgetc(inputFile);
	if (c!=BytecodeMagicByte1) {
		printf("Error: first magic byte is not 0x%02X as expected\n", BytecodeMagicByte1);
		goto done;
	}
	*next++=c;
	c=fgetc(inputFile);
	if (c!=BytecodeMagicByte2) {
		printf("Error: second magic byte is not 0x%02X as expected\n", BytecodeMagicByte2);
		goto done;
	}
	*next++=c;
	while((c=fgetc(inputFile))!=EOF)
		*next++=c;

	// Run process
	bootTimeMs=getRealTimeMs();

	do {
		if (slow)
			sleep(1);

		if (infoState)
			processDebug(process);
	} while(processRunNextInstruction(process));

	// Report instruction counts if requested
	if (printCount)
		fprintf(stderr, "instructions: %"PRIu64" executed, %"PRIu64" skipped\n", process->instructionCount, process->skippedCount);
	if (process->profileCounts!=NULL) {
		FILE *profileFile=fopen(profilePath, "w");
		if (profileFile==NULL)
			fprintf(stderr, "Warning: could not open profile file '%s'\n", profilePath);
		else {
			for(unsigned addr=0; addr<BytecodeMemoryProgmemSize; ++addr)
				if (process->profileCounts[addr]>0)
					fprintf(profileFile, "%04X %"PRIu64"\n", addr, process->profileCounts[addr]);
			fclose(profileFile);
		}
	}

	// Done
	done:
	if (inputFile!=NULL && strcmp(inputPath, "-")!=0)
		fclose(inputFile);
	if (process!=NULL)
		free(process->profileCounts);
	free(process);

	return exitStatus;
}

bool processRunNextInstruction(Process *process) {
	BytecodeWord originalIP=process->regs[BytecodeRegisterIP];

	BytecodeInstruction3Byte instruction;
	instruction[0]=process->memory[process->regs[BytecodeRegisterIP]++];
	BytecodeInstructionLength length=bytecodeInstructionParseLength(instruction);
	if (length==BytecodeInstructionLength2Byte || length==BytecodeInstructionLength3Byte)
		instruction[1]=process->memory[process->regs[BytecodeRegisterIP]++];
	if (length==BytecodeInstructionLength3Byte)
		instruction[2]=process->memory[process->regs[BytecodeRegisterIP]++];

	BytecodeInstructionInfo info;
	bytecodeInstructionParse(&info, instruction);

	if (boardClock)
		boardClockNs+=(process->skipCounter>0 ? (boardClockFlatNs>0 ? 0 : EmuSkippedNs) : emuInstructionCostNs(process, &info)); // (a taken skip costs ~4-5us on the board, including the instruction skipped)

	if (process->skipCounter>0) {
		if (infoInstructions)
			printf("Info: Skipping instruction\n");
		--process->skipCounter;
		++process->skippedCount;
		return true;
	}

	++process->instructionCount;
	if (process->profileCounts!=NULL && originalIP<BytecodeMemoryProgmemSize)
		++process->profileCounts[originalIP];

	switch(info.type) {
		case BytecodeInstructionTypeMemory:
			switch(info.d.memory.type) {
				case BytecodeInstructionMemoryTypeStore8:
					if (process->regs[info.d.memory.destReg]<BytecodeMemoryProgmemSize) {
						printf("Error: store8 with address pointing into read-only region.\n");
						return false;
					}
					process->memory[process->regs[info.d.memory.destReg]]=process->regs[info.d.memory.srcReg];
					if (infoInstructions)
						printf("Info: *r%i=r%i (*%u=%u)\n", info.d.memory.destReg, info.d.memory.srcReg, process->regs[info.d.memory.destReg], process->regs[info.d.memory.srcReg]);
				break;
				case BytecodeInstructionMemoryTypeLoad8: {
					BytecodeWord srcAddr=process->regs[info.d.memory.srcReg];
					process->regs[info.d.memory.destReg]=process->memory[srcAddr];
					if (infoInstructions)
						printf("Info: r%i=*r%i (=*%i=%i)\n", info.d.memory.destReg, info.d.memory.srcReg, srcAddr, process->regs[info.d.memory.destReg]);
				} break;
				case BytecodeInstructionMemoryTypeSet4: {
					process->regs[info.d.memory.destReg]=info.d.memory.set4Value;
					if (infoInstructions)
						printf("Info: r%i=%u\n", info.d.memory.destReg, info.d.memory.set4Value);
				} break;
			}
		break;
		case BytecodeInstructionTypeAlu: {
			int opA=process->regs[info.d.alu.opAReg];
			int opB=(info.d.alu.immediate ? info.d.alu.immediateValue : process->regs[info.d.alu.opBReg]);
			if (infoInstructions && info.d.alu.immediate)
				printf("Info: (ALU immediate, operand B below is the constant %u, not a register)\n", info.d.alu.immediateValue);
			switch(info.d.alu.type) {
				case BytecodeInstructionAluTypeInc: {
					int pre=process->regs[info.d.alu.destReg];
					process->regs[info.d.alu.destReg]+=info.d.alu.incDecValue;
					if (infoInstructions) {
						if (info.d.alu.incDecValue==1)
							printf("Info: r%i++ (r%i=%i+1=%i)\n", info.d.alu.destReg, info.d.alu.destReg, pre, process->regs[info.d.alu.destReg]);
						else
							printf("Info: r%i+=%i (r%i=%i+%i=%i)\n", info.d.alu.destReg, info.d.alu.incDecValue, info.d.alu.destReg, pre, info.d.alu.incDecValue, process->regs[info.d.alu.destReg]);
					}
				} break;
				case BytecodeInstructionAluTypeDec: {
					int pre=process->regs[info.d.alu.destReg];
					process->regs[info.d.alu.destReg]-=info.d.alu.incDecValue;
					if (infoInstructions) {
						if (info.d.alu.incDecValue==1)
							printf("Info: r%i-- (r%i=%i-1=%i)\n", info.d.alu.destReg, info.d.alu.destReg, pre, process->regs[info.d.alu.destReg]);
						else
							printf("Info: r%i-=%i (r%i=%i-%i=%i)\n", info.d.alu.destReg, info.d.alu.incDecValue, info.d.alu.destReg, pre, info.d.alu.incDecValue, process->regs[info.d.alu.destReg]);
					}
				} break;
				case BytecodeInstructionAluTypeAdd:
					process->regs[info.d.alu.destReg]=opA+opB;
					if (infoInstructions)
						printf("Info: r%i=r%i+r%i (=%i+%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeSub:
					process->regs[info.d.alu.destReg]=opA-opB;
					if (infoInstructions)
						printf("Info: r%i=r%i-r%i (=%i-%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeMul:
					process->regs[info.d.alu.destReg]=opA*opB;
					if (infoInstructions)
						printf("Info: r%i=r%i*r%i (=%i*%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeDiv:
					if (opB==0) {
						printf("Error: division by 0\n");
						return false;
					}
					process->regs[info.d.alu.destReg]=opA/opB;
					if (infoInstructions)
						printf("Info: r%i=r%i/r%i (=%i/%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeXor:
					process->regs[info.d.alu.destReg]=opA^opB;
					if (infoInstructions)
						printf("Info: r%i=r%i^r%i (=%i^%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeOr:
					process->regs[info.d.alu.destReg]=opA|opB;
					if (infoInstructions)
						printf("Info: r%i=r%i|r%i (=%i|%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeAnd:
					process->regs[info.d.alu.destReg]=opA&opB;
					if (infoInstructions)
						printf("Info: r%i=r%i&r%i (=%i&%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeCmp:
				case BytecodeInstructionAluTypeCmpSigned: {
					// For a signed comparison flip the sign bits, which maps -32768..32767 onto 0..65535 in order (the zero tests use the original value)
					BytecodeWord rawA=opA;
					if (info.d.alu.type==BytecodeInstructionAluTypeCmpSigned) {
						opA^=0x8000u;
						opB^=0x8000u;
					}
					BytecodeWord *d=&process->regs[info.d.alu.destReg];
					*d=0;
					*d|=(opA==opB)<<BytecodeInstructionAluCmpBitEqual;
					*d|=(rawA==0)<<BytecodeInstructionAluCmpBitEqualZero;
					*d|=(opA!=opB)<<BytecodeInstructionAluCmpBitNotEqual;
					*d|=(rawA!=0)<<BytecodeInstructionAluCmpBitNotEqualZero;
					*d|=(opA<opB)<<BytecodeInstructionAluCmpBitLessThan;
					*d|=(opA<=opB)<<BytecodeInstructionAluCmpBitLessEqual;
					*d|=(opA>opB)<<BytecodeInstructionAluCmpBitGreaterThan;
					*d|=(opA>=opB)<<BytecodeInstructionAluCmpBitGreaterEqual;

					if (infoInstructions)
						printf("Info: r%i=cmp(r%i,r%i) (=cmp(%i,%i)=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				} break;
				case BytecodeInstructionAluTypeShiftLeft:
					process->regs[info.d.alu.destReg]=(opB<16 ? opA<<opB : 0);
					if (infoInstructions)
						printf("Info: r%i=r%i<<r%i (=%i<<%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeShiftRight:
					process->regs[info.d.alu.destReg]=(opB<16 ? opA>>opB : 0);
					if (infoInstructions)
						printf("Info: r%i=r%i>>r%i (=%i>>%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opBReg, opA, opB, process->regs[info.d.alu.destReg]);
				break;
				case BytecodeInstructionAluTypeSkip: {
					unsigned skipDist=(info.d.alu.opBReg+1);
					process->skipCounter=((process->regs[info.d.alu.destReg] & (1u<<info.d.alu.opAReg)) ? skipDist : 0);

					if (infoInstructions)
						printf("Info: skip%u r%i (=%i, %s, skip=%i)\n", info.d.alu.opAReg, info.d.alu.destReg, process->regs[info.d.alu.destReg], byteCodeInstructionAluCmpBitStrings[info.d.alu.opAReg], process->skipCounter);
				} break;
				case BytecodeInstructionAluTypeSkipCmp: {
					bool holds=bytecodeSkipCmpCondHolds(info.d.alu.destReg, opA, opB);
					process->skipCounter=(holds ? 1 : 0);
					if (infoInstructions)
						printf("Info: skip%s r%i %u (=%u %s %u, skip=%i)\n", bytecodeInstructionSkipCmpCondStrings[info.d.alu.destReg], info.d.alu.opAReg, opB, opA, bytecodeInstructionSkipCmpCondStrings[info.d.alu.destReg], opB, process->skipCounter);
				} break;
				case BytecodeInstructionAluTypeExtra: {
					switch(info.d.alu.opBReg) {
						case BytecodeInstructionAluExtraTypeNot:
							process->regs[info.d.alu.destReg]=~opA;
							if (infoInstructions)
								printf("Info: r%i=~r%i (=~%i=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, opA, process->regs[info.d.alu.destReg]);
						break;
						case BytecodeInstructionAluExtraTypeStore16:
							process->memory[process->regs[info.d.alu.destReg]]=(process->regs[info.d.alu.opAReg]>>8);
							process->memory[process->regs[info.d.alu.destReg]+1]=(process->regs[info.d.alu.opAReg]&0xFF);
							if (infoInstructions)
								printf("Info: [r%i]=r%i (16 bit) ([%i]=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, process->regs[info.d.alu.destReg], opA);
							if (process->regs[info.d.alu.destReg]<BytecodeMemoryProgmemSize) {
								printf("Error: store16 with address pointing into read-only region.\n");
								return false;
							}
						break;
						case BytecodeInstructionAluExtraTypeLoad16:
							process->regs[info.d.alu.destReg]=(((BytecodeWord)process->memory[process->regs[info.d.alu.opAReg]])<<8) |
							                                   process->memory[process->regs[info.d.alu.opAReg]+1];
							if (infoInstructions)
								printf("Info: r%i=[r%i] (16 bit) (=[%i]=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, opA, process->regs[info.d.alu.destReg]);
						break;
						case BytecodeInstructionAluExtraTypePush16:
							process->memory[process->regs[info.d.alu.destReg]]=(opA>>8);
							++process->regs[info.d.alu.destReg];
							process->memory[process->regs[info.d.alu.destReg]]=(opA&0xFF);
							++process->regs[info.d.alu.destReg];
							if (infoInstructions)
								printf("Info: [r%i]=r%i, r%i+=2 (16 bit push) ([%i]=%i)\n", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.destReg, process->regs[info.d.alu.destReg]-2, opA);
						break;
						case BytecodeInstructionAluExtraTypePop16:
							--process->regs[info.d.alu.opAReg];
							process->regs[info.d.alu.destReg]=process->memory[process->regs[info.d.alu.opAReg]];
							--process->regs[info.d.alu.opAReg];
							process->regs[info.d.alu.destReg]|=(((BytecodeWord)process->memory[process->regs[info.d.alu.opAReg]])<<8);
							if (infoInstructions)
								printf("Info: r%i-=2, r%i=[r%i] (16 bit pop) ([%i]=%i)\n", info.d.alu.opAReg, info.d.alu.destReg, info.d.alu.opAReg, process->regs[info.d.alu.opAReg], process->regs[info.d.alu.destReg]);
						break;
						case BytecodeInstructionAluExtraTypeCall: {
							BytecodeWord preIPReg=process->regs[BytecodeRegisterIP];

							// Push return address
							process->memory[process->regs[info.d.alu.opAReg]]=(preIPReg>>8);
							++process->regs[info.d.alu.opAReg];
							process->memory[process->regs[info.d.alu.opAReg]]=(preIPReg&0xFF);
							++process->regs[info.d.alu.opAReg];

							// Jump to call address
							process->regs[BytecodeRegisterIP]=process->regs[info.d.alu.destReg];

							// Logging
							if (infoInstructions)
								printf("Info (%u): call r%i r%i ([r%u=%u]=r%u=%u, r%u+=2, r%u=r%u=%u)\n", originalIP, info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.opAReg, process->regs[info.d.alu.opAReg]-2, BytecodeRegisterIP, preIPReg, info.d.alu.opAReg, BytecodeRegisterIP, info.d.alu.destReg, process->regs[BytecodeRegisterIP]);
						} break;
						case BytecodeInstructionAluExtraTypeXchg8: {
							BytecodeWord addr=process->regs[info.d.alu.destReg];
							BytecodeRegister srcDestReg=info.d.alu.opAReg;
							uint8_t memValue=process->memory[addr];
							process->memory[addr]=(process->regs[srcDestReg] & 0xFF);
							process->regs[srcDestReg]=memValue;
							if (infoInstructions)
								printf("Info: xchg *r%i r%i\n", info.d.alu.destReg, srcDestReg);
						} break;
						case BytecodeInstructionAluExtraTypeClz: {
							BytecodeRegister destReg=info.d.alu.destReg;
							BytecodeWord srcValue=process->regs[info.d.alu.opAReg];
							process->regs[destReg]=emulatorClz16(srcValue);

							if (infoInstructions)
								printf("Info: clz r%i r%i (=clz(%u)=%u)\n", destReg, info.d.alu.opAReg, srcValue, process->regs[destReg]);
						} break;
						default:
							printf("Error: Unknown alu extra instruction with type %i\n", info.d.alu.opBReg);
							return false;
						break;
					}
				}
			}
		} break;
		case BytecodeInstructionTypeMisc:
			switch(info.d.misc.type) {
				case BytecodeInstructionMiscTypeNop:
					if (infoInstructions)
						printf("Info: nop\n");
				break;
				case BytecodeInstructionMiscTypeSyscallId:
					process->regs[0]=info.d.misc.d.syscallId;
					// fall through
				case BytecodeInstructionMiscTypeSyscall: {
					uint16_t syscallId=process->regs[0];
					if (infoInstructions)
						printf("Info: syscall id=%i\n", syscallId);
					switch(syscallId) {
						case BytecodeSyscallIdExit:
							if (passOnExitStatus)
								exitStatus=process->regs[1];
							if (infoSyscalls)
								printf("Info: syscall(id=%i [exit], status=%u)\n", syscallId, process->regs[1]);
							return false;
						break;
						case BytecodeSyscallIdGetPid: {
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getpid], return=%u)\n", syscallId, process->pid);

							process->regs[0]=process->pid;
						} break;
						case BytecodeSyscallIdGetArgC: {
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getargc], return=%u)\n", syscallId, process->envVars.argc);

							process->regs[0]=process->envVars.argc;
						} break;
						case BytecodeSyscallIdGetArgVN: {
							int n=process->regs[1];

							if (n>=process->envVars.argc) {
								process->regs[0]=0;

								if (infoSyscalls)
									printf("Info: syscall(id=%i [getargvn], n=%i, return=0 as n>=argc)\n", syscallId, n);
							} else {
								BytecodeWord argAddr=63*1024;

								while(n>0)
									if (process->memory[argAddr++]=='\0')
										--n;

								process->regs[0]=argAddr;
							}
						} break;
						case BytecodeSyscallIdFork:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [fork] (unimplemented)\n", syscallId);

							// The emulator is single-process so simply return error
							process->regs[0]=ProcManPidMax;
						break;
						case BytecodeSyscallIdExec:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [exec] (unimplemented)\n", syscallId);

							// This is not implemented - simply return false
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdWaitPid: {
							ProcManPid waitPid=process->regs[1];
							BytecodeWord timeout=process->regs[2];

							if (infoSyscalls)
								printf("Info: syscall(id=%i [waitpid], pid=%u, timeout=%u)\n", syscallId, waitPid, timeout);
							if (waitPid==InitPid || waitPid==process->pid) {
								if (timeout==0) {
									printf("Warning: Entered infinite waitpid syscall (waiting for own or init's PID with infinite timeout), exiting\n");
									return false;
								}
								sleep(timeout);
								process->regs[0]=ProcManExitStatusTimeout;
							} else {
								process->regs[0]=ProcManExitStatusNoProcess;
							}
						} break;
						case BytecodeSyscallIdGetPidPath:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getpidpath] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdGetPidState:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getpidstate] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdGetAllCpuCounts:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getallcpucounts] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdKill: {
							ProcManPid pid=process->regs[1];
							if (infoSyscalls)
								printf("Info: syscall(id=%i [kill], pid=%u)\n", syscallId, pid);
							if (pid==process->pid) {
								printf("Killed by own kill syscall\n");
								return false;
							}
						} break;
						case BytecodeSyscallIdGetPidRam:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getpidram] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdSignal:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [signal] (unimplemented)\n", syscallId);
						break;
						case BytecodeSyscallIdGetPidFdN:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getpidfdn] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdExec2:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [exec2] (unimplemented)\n", syscallId);

							// This is not implemented - simply return false
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdRead:
							process->regs[0]=emuFdRead(process, process->regs[1], process->regs[2], process->regs[3], process->regs[4]);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [read], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						break;
						case BytecodeSyscallIdWrite:
							process->regs[0]=emuFdWrite(process, process->regs[1], process->regs[2], process->regs[3], process->regs[4]);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [write], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						break;
						case BytecodeSyscallIdOpen: {
							char path[PATH_MAX];
							process->regs[0]=(emuReadString(process, process->regs[1], path, sizeof(path)) ? emuOpen(path, process->regs[2]) : 0);
							if (infoSyscalls)
								printf("Info: syscall(id=%i [open], path='%s', mode=%u) -> fd %u\n", syscallId, path, process->regs[2], process->regs[0]);
						} break;
						case BytecodeSyscallIdOpenAt: {
							char path[PATH_MAX], full[2*PATH_MAX];
							process->regs[0]=0;
							if (emuReadString(process, process->regs[2], path, sizeof(path))) {
								EmuFile *dir=emuFileGet(process->regs[1]);
								if (path[0]!='/' && dir!=NULL)
									snprintf(full, sizeof(full), "%s/%s", dir->path, path);
								else
									snprintf(full, sizeof(full), "%s", path);
								process->regs[0]=emuOpen(full, process->regs[3]);
							}
							if (infoSyscalls)
								printf("Info: syscall(id=%i [openat], dirfd=%u, path='%s', mode=%u) -> fd %u\n", syscallId, process->regs[1], path, process->regs[3], process->regs[0]);
						} break;
						case BytecodeSyscallIdReadLine: {
							// Read up to and including a newline (stdin a byte at a time, files from the 32 bit offset that r2 points to)
							BytecodeWord fd=process->regs[1];
							uint16_t bufAddr=process->regs[3];
							uint16_t bufLen=emuClampLen(bufAddr, process->regs[4]);
							uint16_t done=0;
							if (fd==FdStdin) {
								while(done+1<bufLen) {
									uint8_t c;
									if (read(STDIN_FILENO, &c, 1)!=1)
										break;
									process->memory[(uint16_t)(bufAddr+done++)]=c;
									if (c=='\n')
										break;
								}
							} else if (bufLen>1) {
								uint32_t offset=emuRead32(process, process->regs[2]);
								uint16_t read=emuFdRead(process, fd, offset, bufAddr, bufLen-1);
								while(done<read && process->memory[(uint16_t)(bufAddr+done++)]!='\n')
									;
							}
							if (bufLen>0)
								process->memory[(uint16_t)(bufAddr+done)]='\0';
							process->regs[0]=done;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [readline], fd=%u, read=%u)\n", syscallId, fd, done);
						} break;
						case BytecodeSyscallIdMkdir:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [mkdir] (unimplemented)\n", syscallId);

							// This is not implemented - simply return failure
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdRename:
						case BytecodeSyscallIdGetVolumeN:
						case BytecodeSyscallIdGetVolumeSpace:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [rename/getvolumen/getvolumespace] (unimplemented)\n", syscallId);

							// These are not implemented - simply return failure
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdClose: {
							EmuFile *file=emuFileGet(process->regs[1]);
							if (file!=NULL) {
								close(file->hostFd);
								file->hostFd=-1;
							}
							if (infoSyscalls)
								printf("Info: syscall(id=%i [close], fd=%u)\n", syscallId, process->regs[1]);
						} break;
						case BytecodeSyscallIdDirGetChildN:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [dirgetchildn] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdGetPath: {
							EmuFile *file=emuFileGet(process->regs[1]);
							process->regs[0]=0;
							if (file!=NULL && strlen(file->path)<KernelFsPathMax && ((uint32_t)process->regs[2])+strlen(file->path)<BytecodeMemoryTotalSize) {
								strcpy((char *)&process->memory[process->regs[2]], file->path);
								process->regs[0]=1;
							}
							if (infoSyscalls)
							printf("Info: syscall(id=%i [getpath], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdResizeFile: {
							char path[PATH_MAX];
							process->regs[0]=(emuReadString(process, process->regs[1], path, sizeof(path)) && emuResize(path, process->regs[2]));
							if (infoSyscalls)
							printf("Info: syscall(id=%i [resizefile], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdGetFileLen: {
							char path[PATH_MAX];
							uint32_t len=(emuReadString(process, process->regs[1], path, sizeof(path)) ? emuFileLen(path) : 0);
							process->regs[0]=(len<65535 ? len : 65535);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [getfilelen], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdTryReadByte: {
							// Like the kernel: a byte if one is available without waiting, otherwise 256 (stdin is polled, so programs polling for keys can be tested with input piped in)
							uint8_t byte;
							bool got;
							if (process->regs[1]==FdStdin) {
								struct pollfd pollFd={.fd=STDIN_FILENO, .events=POLLIN};
								got=(poll(&pollFd, 1, 0)>0 && (pollFd.revents&POLLIN) && read(STDIN_FILENO, &byte, 1)==1);
							} else {
								EmuFile *file=emuFileGet(process->regs[1]);
								got=(file!=NULL && (file->mode&1) && pread(file->hostFd, &byte, 1, 0)==1);
							}
							process->regs[0]=(got ? byte : 256);
							if (infoSyscalls)
								printf("Info: syscall(id=%i [tryreadbyte], r1=%u) -> %u\n", syscallId, process->regs[1], process->regs[0]);
						} break;
						case BytecodeSyscallIdIsDir: {
							char path[PATH_MAX];
							struct stat st;
							process->regs[0]=(emuReadString(process, process->regs[1], path, sizeof(path)) && stat(path, &st)==0 && S_ISDIR(st.st_mode));
							if (infoSyscalls)
							printf("Info: syscall(id=%i [isdir], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdFileExists: {
							char path[PATH_MAX];
							struct stat st;
							process->regs[0]=(emuReadString(process, process->regs[1], path, sizeof(path)) && stat(path, &st)==0);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [fileexists], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdDelete: {
							char path[PATH_MAX];
							struct stat st;
							process->regs[0]=0;
							if (emuReadString(process, process->regs[1], path, sizeof(path)) && stat(path, &st)==0)
								process->regs[0]=((S_ISDIR(st.st_mode) ? rmdir(path) : unlink(path))==0);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [delete], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdRead32:
							process->regs[0]=emuFdRead(process, process->regs[1], emuRead32(process, process->regs[2]), process->regs[3], process->regs[4]);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [read32], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						break;
						case BytecodeSyscallIdWrite32:
							process->regs[0]=emuFdWrite(process, process->regs[1], emuRead32(process, process->regs[2]), process->regs[3], process->regs[4]);
							if (infoSyscalls)
							printf("Info: syscall(id=%i [write32], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						break;
						case BytecodeSyscallIdResizeFile32: {
							char path[PATH_MAX];
							process->regs[0]=(emuReadString(process, process->regs[1], path, sizeof(path)) && emuResize(path, emuRead32(process, process->regs[2])));
							if (infoSyscalls)
							printf("Info: syscall(id=%i [resizefile32], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdGetFileLen32: {
							char path[PATH_MAX];
							emuWrite32(process, process->regs[2], (emuReadString(process, process->regs[1], path, sizeof(path)) ? emuFileLen(path) : 0));
							if (infoSyscalls)
							printf("Info: syscall(id=%i [getfilelen32], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdAppend: {
							// Grow the file by dataLen bytes, writing data into the new space
							char path[PATH_MAX];
							process->regs[0]=0;
							uint16_t len=emuClampLen(process->regs[2], process->regs[3]);
							if (emuReadString(process, process->regs[1], path, sizeof(path))) {
								int hostFd=open(path, O_WRONLY|O_APPEND);
								if (hostFd>=0) {
									process->regs[0]=(write(hostFd, &process->memory[process->regs[2]], len)==len);
									close(hostFd);
								}
							}
							if (infoSyscalls)
							printf("Info: syscall(id=%i [append], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						} break;
						case BytecodeSyscallIdFlush:
							process->regs[0]=1; // host files are written immediately
							if (infoSyscalls)
							printf("Info: syscall(id=%i [flush], r1=%u, r2=%u, r3=%u, r4=%u) -> %u\n", syscallId, process->regs[1], process->regs[2], process->regs[3], process->regs[4], process->regs[0]);
						break;
						case BytecodeSyscallIdTryWriteByte:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [trywritebyte] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdGetPathGlobal: {
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getpathglobal] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						} break;
						case BytecodeSyscallIdEnvGetPwd:
							process->regs[0]=process->envVars.pwd;
							if (infoSyscalls)
								printf("Info: syscall(id=%i [envgetpwd], pwd=%u='%s')\n", syscallId, process->envVars.pwd, (char *)(process->memory+process->envVars.pwd));
						break;
						case BytecodeSyscallIdEnvSetPwd:
							process->envVars.pwd=process->regs[1];
							if (infoSyscalls)
								printf("Info: syscall(id=%i [envsetpwd], pwd=%u='%s')\n", syscallId, process->envVars.pwd, (char *)(process->memory+process->envVars.pwd));
						break;
						case BytecodeSyscallIdEnvGetPath:
							process->regs[0]=process->envVars.path;
							if (infoSyscalls)
								printf("Info: syscall(id=%i [envgetpath], path=%u='%s')\n", syscallId, process->envVars.path, (char *)(process->memory+process->envVars.path));
						break;
						case BytecodeSyscallIdEnvSetPath:
							process->envVars.path=process->regs[1];
							if (infoSyscalls)
								printf("Info: syscall(id=%i [envsetpath], path=%u='%s')\n", syscallId, process->envVars.path, (char *)(process->memory+process->envVars.path));
						break;
						case BytecodeSyscallIdTimeMonotonic16s:
							process->regs[0]=(getMonotonicTimeMs()/1000) & 0xFFFF;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [timemonotonic16s]\n", syscallId);
						break;
						case BytecodeSyscallIdTimeMonotonic16ms:
							process->regs[0]=getMonotonicTimeMs() & 0xFFFF;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [timemonotonic16ms]\n", syscallId);
						break;
						case BytecodeSyscallIdTimeMonotonic32s: {
							uint16_t destPtr=process->regs[1];

							if (destPtr<BytecodeMemoryRamAddr) {
								printf("Error: timemonotonic32s syscall with destPtr in read-only region (destPtr=%u), exiting\n", destPtr);
								return false;
							}
							if (destPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: timemonotonic32s syscall with destPtr partially beyond end of writable region (destPtr=%u), exiting\n", destPtr);
								return false;
							}

							uint64_t monoTimeS=getMonotonicTimeMs()/1000;
							process->memory[destPtr+0]=(monoTimeS>>24)&0xFF;
							process->memory[destPtr+1]=(monoTimeS>>16)&0xFF;
							process->memory[destPtr+2]=(monoTimeS>> 8)&0xFF;
							process->memory[destPtr+3]=(monoTimeS>> 0)&0xFF;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [timemonotonic32s] (destPtr=%u)\n", syscallId, destPtr);
						} break;
						case BytecodeSyscallIdTimeMonotonic32ms: {
							uint16_t destPtr=process->regs[1];

							if (destPtr<BytecodeMemoryRamAddr) {
								printf("Error: timemonotonic32ms syscall with destPtr in read-only region (destPtr=%u), exiting\n", destPtr);
								return false;
							}
							if (destPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: timemonotonic32ms syscall with destPtr partially beyond end of writable region (destPtr=%u), exiting\n", destPtr);
								return false;
							}

							uint64_t realTimeMs=getMonotonicTimeMs();
							process->memory[destPtr+0]=(realTimeMs>>24)&0xFF;
							process->memory[destPtr+1]=(realTimeMs>>16)&0xFF;
							process->memory[destPtr+2]=(realTimeMs>> 8)&0xFF;
							process->memory[destPtr+3]=(realTimeMs>> 0)&0xFF;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [timemonotonic32ms] (destPtr=%u)\n", syscallId, destPtr);
						} break;
						case BytecodeSyscallIdTimeReal32s: {
							uint16_t destPtr=process->regs[1];

							if (destPtr<BytecodeMemoryRamAddr) {
								printf("Error: timereal32s syscall with destPtr in read-only region (destPtr=%u), exiting\n", destPtr);
								return false;
							}
							if (destPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: timereal32s syscall with destPtr partially beyond end of writable region (destPtr=%u), exiting\n", destPtr);
								return false;
							}

							uint64_t realTimeS=getRealTimeMs()/1000;
							process->memory[destPtr+0]=(realTimeS>>24)&0xFF;
							process->memory[destPtr+1]=(realTimeS>>16)&0xFF;
							process->memory[destPtr+2]=(realTimeS>> 8)&0xFF;
							process->memory[destPtr+3]=(realTimeS>> 0)&0xFF;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [timereal32s] (destPtr=%u)\n", syscallId, destPtr);
						} break;
						case BytecodeSyscallIdTimeToDate32s: {
							// Grab arguments
							uint16_t destDatePtr=process->regs[1];
							uint16_t srcTimePtr=process->regs[2];

							// Grab source time
							// TODO: check srcTimePtr range is ok
							BytecodeDoubleWord srcTime=(process->memory[srcTimePtr+0]<<24)|(process->memory[srcTimePtr+1]<<16)|(process->memory[srcTimePtr+2]<<8)|process->memory[srcTimePtr+3];

							// Decompose into date
							KDate date;
							ktimeTimeMsToDate(srcTime*((KTime)1000), &date);

							// User space date struct has a slightly different structure.
							// So have to copy field by field.
							// TODO: check destDatePtr range is ok
							process->memory[destDatePtr+0]=(date.year>>8);
							process->memory[destDatePtr+1]=(date.year&0xFF);
							process->memory[destDatePtr+2]=date.month;
							process->memory[destDatePtr+3]=date.day;
							process->memory[destDatePtr+4]=date.hour;
							process->memory[destDatePtr+5]=date.minute;
							process->memory[destDatePtr+6]=date.second;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [timetodate32s] (srcTimeS=%u)\n", syscallId, srcTime);
						} break;
						case BytecodeSyscallIdRegisterSignalHandler:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [registersignalhandler] (unimplemented)\n", syscallId);
						break;
						case BytecodeSyscallIdShutdown:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [shutdown] (unimplemented)\n", syscallId);
						break;
						case BytecodeSyscallIdMount:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [mount] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdUnmount:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [unmount] (unimplemented)\n", syscallId);
						break;
						case BytecodeSyscallIdIoctl:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [ioctl] (unimplemented)\n", syscallId);
						break;
						case BytecodeSyscallIdGetLogLevel:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [getloglevel] (unimplemented)\n", syscallId);
							process->regs[0]=3; // i.e. none
						break;
						case BytecodeSyscallIdSetLogLevel:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [setloglevel] (unimplemented)\n", syscallId);
						break;
						case BytecodeSyscallIdPipeOpen:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [pipeopen] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdRemount:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [remount] (unimplemented)\n", syscallId);
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdStrchr: {
							// TODO: Check arguments better
							uint16_t strAddr=process->regs[1];
							uint16_t c=process->regs[2];

							process->regs[0]=0;
							uint16_t i;
							for(i=strAddr; process->memory[i]!=0; ++i) {
								if (process->memory[i]==c) {
									process->regs[0]=i;
									break;
								}
							}

							if (infoSyscalls)
								printf("Info: syscall(id=%i [strchr], str addr=%u, c=%u, result=%u\n", syscallId, strAddr, c, process->regs[0]);
						} break;
						case BytecodeSyscallIdStrchrnul: {
							// TODO: Check arguments better
							uint16_t strAddr=process->regs[1];
							uint16_t c=process->regs[2];

							uint16_t i;
							for(i=strAddr; process->memory[i]!=0; ++i) {
								if (process->memory[i]==c)
									break;
							}
							process->regs[0]=i;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [strchrnul], str addr=%u, c=%u, result=%u\n", syscallId, strAddr, c, process->regs[0]);
						} break;
						case BytecodeSyscallIdMemmove: {
							// TODO: Check arguments better
							uint16_t destAddr=process->regs[1];
							uint16_t srcAddr=process->regs[2];
							uint16_t size=process->regs[3];

							memmove(process->memory+destAddr, process->memory+srcAddr, size);

							if (infoSyscalls)
								printf("Info: syscall(id=%i [memmove], dest addr=%u, src addr=%u, size=%u\n", syscallId, destAddr, srcAddr, size);
						} break;
						case ByteCodeSyscallIdMemcmp: {
							// TODO: Check arguments better
							uint16_t p1Addr=process->regs[1];
							uint16_t p2Addr=process->regs[2];
							uint16_t size=process->regs[3];

							int result=memcmp(process->memory+p1Addr, process->memory+p2Addr, size);
							process->regs[0]=(result<0 ? (BytecodeWord)-1 : (result>0 ? 1 : 0)); // C result may not fit in 16 bits

							if (infoSyscalls)
								printf("Info: syscall(id=%i [memcmp], p1 addr=%u, p2 addr=%u, size=%u, ret %i\n", syscallId, p1Addr, p2Addr, size, process->regs[0]);
						} break;
						case ByteCodeSyscallIdStrrchr: {
							// TODO: Check arguments better
							uint16_t strAddr=process->regs[1];
							uint16_t c=process->regs[2];

							process->regs[0]=0;
							uint16_t i;
							for(i=strAddr; process->memory[i]!=0; ++i)
								if (process->memory[i]==c)
									process->regs[0]=i;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [strrchr], str addr=%u, c=%u, result=%u\n", syscallId, strAddr, c, process->regs[0]);
						} break;
						case ByteCodeSyscallIdStrcmp: {
							// TODO: Check arguments better
							uint16_t p1Addr=process->regs[1];
							uint16_t p2Addr=process->regs[2];

							int result=strcmp((const char *)(process->memory+p1Addr), (const char *)(process->memory+p2Addr));
							process->regs[0]=(result<0 ? (BytecodeWord)-1 : (result>0 ? 1 : 0)); // C result may not fit in 16 bits

							if (infoSyscalls)
								printf("Info: syscall(id=%i [strcmp], p1 addr=%u, p2 addr=%u, ret %i\n", syscallId, p1Addr, p2Addr, process->regs[0]);
						} break;
						case ByteCodeSyscallIdMemchr: {
							// TODO: Check arguments better
							uint16_t dataAddr=process->regs[1];
							uint16_t c=process->regs[2];
							uint16_t size=process->regs[3];

							process->regs[0]=0;
							uint16_t i;
							for(i=0; i<size; ++i) {
								if (process->memory[dataAddr+i]==c) {
									process->regs[0]=dataAddr+i;
									break;
								}
							}

							if (infoSyscalls)
								printf("Info: syscall(id=%i [memchr], data addr=%u, c=%u, size=%u, result=%u\n", syscallId, dataAddr, c, size, process->regs[0]);
						} break;
						case ByteCodeSyscallIdStrreplace: {
							// TODO: Check arguments better
							uint16_t haystackAddr=process->regs[1];
							uint16_t needleAddr=process->regs[2];
							uint16_t replaceAddr=process->regs[3];

							char *haystack=(char *)(process->memory+haystackAddr);
							char *needle=(char *)(process->memory+needleAddr);
							char *replace=(char *)(process->memory+replaceAddr);

							if (infoSyscalls)
								printf("Info: syscall(id=%i [strreplace (pre)], haystack addr=%u (%s), needle addr=%u (%s), replace addr=%u (%s)\n", syscallId, haystackAddr, haystack, needleAddr, needle, replaceAddr, replace);

							// Set r0 to 0 for now to indicate no changes have been made (we may update this later)
							process->regs[0]=0;

							// Loop looking for instances of needle to replace
							// TODO: is the logic here slightly different to version in the kernel? this version will 'repeatedly replace' while the other might advance after replacing?
							char *foundPos;
							while((foundPos=strstr(haystack, needle))!=NULL) {
								// Replace needle
								strcpy(foundPos, replace);

								// Shift rest string down if needed
								char *moveSrc=foundPos+strlen(needle);
								memmove(foundPos+strlen(replace), moveSrc, strlen(moveSrc)+1);

								// Indicate to program we have made a change
								process->regs[0]=1;
							}

							// Logging
							if (infoSyscalls)
								printf("Info: syscall(id=%i [strreplace (post)], haystack addr=%u (%s), r0=%u\n", syscallId, haystackAddr, haystack, process->regs[0]);
						} break;
						case ByteCodeSyscallIdPathNormalise: {
							// TODO: this

							if (infoSyscalls)
								printf("Info: syscall(id=%i [pathnormalise] (unimplemented)\n", syscallId);
						} break;
						case BytecodeSyscallIdHwDeviceRegister: {
							// Always fail
							uint16_t id=process->regs[1];
							uint16_t type=process->regs[2];
							uint16_t pinsAddr=process->regs[3];

							process->regs[0]=0;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdeviceregister], id=%u, type=%u, pinsAddr=%u\n", syscallId, id, type, pinsAddr);
						} break;
						case BytecodeSyscallIdHwDeviceDeregister: {
							// Nothing to do - cannot register such devices in the first place
							uint16_t id=process->regs[1];

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicederegister], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceGetType: {
							// Must be unused - cannot register such devices in the first place
							uint16_t id=process->regs[1];
							process->regs[0]=0; // TODO: fix magic number 0 with typeunused constant from somewhere

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicegettype], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceSdCardReaderMount: {
							// HW devices are unsupported
							uint16_t id=process->regs[1];
							process->regs[0]=0;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicesdcardreadermount], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceSdCardReaderUnmount: {
							// HW devices are unsupported
							uint16_t id=process->regs[1];

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicesdcardreaderunmount], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceDht22GetTemperature: {
							// HW devices are unsupported
							uint16_t id=process->regs[1];

							process->regs[0]=0;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicedht22gettemperature], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceDht22GetHumidity: {
							// HW devices are unsupported
							uint16_t id=process->regs[1];

							process->regs[0]=0;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicedht22gethumidity], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceKeypadMount: {
							// HW devices are unsupported
							uint16_t id=process->regs[1];
							process->regs[0]=0;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicekeypadmount], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceKeypadUnmount: {
							// HW devices are unsupported
							uint16_t id=process->regs[1];

							if (infoSyscalls)
								printf("Info: syscall(id=%i [hwdevicekeypadunmount], id=%u\n", syscallId, id);
						} break;
						case BytecodeSyscallIdHwDeviceWinc1500Connect:
						case BytecodeSyscallIdHwDeviceWinc1500Disconnect:
						case BytecodeSyscallIdHwDeviceWinc1500GetStatus:
						case BytecodeSyscallIdHwDeviceWinc1500GetIpAddr:
						case BytecodeSyscallIdHwDeviceWinc1500SocketClose:
						case BytecodeSyscallIdHwDeviceWinc1500SocketGetStatus:
						case BytecodeSyscallIdHwDeviceWinc1500PingStart:
						case BytecodeSyscallIdHwDeviceWinc1500PingGetStatus:
						case BytecodeSyscallIdHwDeviceWinc1500GetRssi:
						case BytecodeSyscallIdHwDeviceGetPins:
							// HW devices are unsupported
							process->regs[0]=0;
						break;
						case BytecodeSyscallIdHwDeviceWinc1500TcpOpen:
						case BytecodeSyscallIdHwDeviceWinc1500UdpOpen:
						case BytecodeSyscallIdHwDeviceWinc1500TcpListen:
							process->regs[0]=0xFFFF;
						break;
						case ByteCodeSyscallIdInt32Add16: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bValue=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32add16 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32add16 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);

							BytecodeDoubleWord sum=aValue+bValue;

							process->memory[aPtr+0]=(sum>>24)&255;
							process->memory[aPtr+1]=(sum>>16)&255;
							process->memory[aPtr+2]=(sum>>8)&255;
							process->memory[aPtr+3]=(sum>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32add16], aPtr=%u, a=%u, b=%u, sum=%u\n", syscallId, aPtr, aValue, bValue, sum);
						} break;
						case ByteCodeSyscallIdInt32Add32: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bPtr=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32add32 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32add32 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (bPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32add32 syscall with b-ptr partially beyond end of memory (bPtr=%u), exiting\n", bPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);
							BytecodeDoubleWord bValue=(((BytecodeDoubleWord)process->memory[bPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+3])<<0);

							BytecodeDoubleWord sum=aValue+bValue;

							process->memory[aPtr+0]=(sum>>24)&255;
							process->memory[aPtr+1]=(sum>>16)&255;
							process->memory[aPtr+2]=(sum>>8)&255;
							process->memory[aPtr+3]=(sum>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32add32], aPtr=%u, bPtr=%u, a=%u, b=%u, sum=%u\n", syscallId, aPtr, bPtr, aValue, bValue, sum);
						} break;
						case ByteCodeSyscallIdInt32Sub16: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bValue=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32sub16 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32sub16 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);

							BytecodeDoubleWord diff=aValue-bValue;

							process->memory[aPtr+0]=(diff>>24)&255;
							process->memory[aPtr+1]=(diff>>16)&255;
							process->memory[aPtr+2]=(diff>>8)&255;
							process->memory[aPtr+3]=(diff>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32sub16], aPtr=%u, a=%u, b=%u, diff=%u\n", syscallId, aPtr, aValue, bValue, diff);
						} break;
						case ByteCodeSyscallIdInt32Sub32: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bPtr=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32sub32 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32sub32 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (bPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32sub32 syscall with b-ptr partially beyond end of memory (bPtr=%u), exiting\n", bPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);
							BytecodeDoubleWord bValue=(((BytecodeDoubleWord)process->memory[bPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+3])<<0);

							BytecodeDoubleWord diff=aValue-bValue;

							process->memory[aPtr+0]=(diff>>24)&255;
							process->memory[aPtr+1]=(diff>>16)&255;
							process->memory[aPtr+2]=(diff>>8)&255;
							process->memory[aPtr+3]=(diff>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32sub32], aPtr=%u, bPtr=%u, a=%u, b=%u, diff=%u\n", syscallId, aPtr, bPtr, aValue, bValue, diff);
						} break;
						case ByteCodeSyscallIdInt32Mul16: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bValue=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32mul16 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32mul16 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);

							BytecodeDoubleWord product=aValue*bValue;

							process->memory[aPtr+0]=(product>>24)&255;
							process->memory[aPtr+1]=(product>>16)&255;
							process->memory[aPtr+2]=(product>>8)&255;
							process->memory[aPtr+3]=(product>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32mul16], aPtr=%u, a=%u, b=%u, product=%u\n", syscallId, aPtr, aValue, bValue, product);
						} break;
						case ByteCodeSyscallIdInt32Mul32: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bPtr=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32mul32 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32mul32 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (bPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32mul32 syscall with b-ptr partially beyond end of memory (bPtr=%u), exiting\n", bPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);
							BytecodeDoubleWord bValue=(((BytecodeDoubleWord)process->memory[bPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+3])<<0);

							BytecodeDoubleWord product=aValue*bValue;

							process->memory[aPtr+0]=(product>>24)&255;
							process->memory[aPtr+1]=(product>>16)&255;
							process->memory[aPtr+2]=(product>>8)&255;
							process->memory[aPtr+3]=(product>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32mul32], aPtr=%u, bPtr=%u, a=%u, b=%u, product=%u\n", syscallId, aPtr, bPtr, aValue, bValue, product);
						} break;
						case ByteCodeSyscallIdInt32Div16: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bValue=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32div16 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32div16 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (bValue==0) {
								printf("Error: int32div16 syscall divide by 0, exiting\n");
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);


							BytecodeDoubleWord quotient=aValue/bValue;
							BytecodeWord remainder=aValue-quotient*bValue;

							process->memory[aPtr+0]=(quotient>>24)&255;
							process->memory[aPtr+1]=(quotient>>16)&255;
							process->memory[aPtr+2]=(quotient>>8)&255;
							process->memory[aPtr+3]=(quotient>>0)&255;

							process->regs[0]=remainder;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32div16], aPtr=%u, a=%u, b=%u, q=%u, r=%u\n", syscallId, aPtr, aValue, bValue, quotient, remainder);
						} break;
						case ByteCodeSyscallIdInt32Div32: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bPtr=process->regs[2];
							BytecodeWord rPtr=process->regs[3];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32div32 syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32div32 syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (bPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32div32 syscall with b-ptr partially beyond end of memory (bPtr=%u), exiting\n", bPtr);
								return false;
							}
							if (rPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32div32 syscall with r-ptr in read-only region (rPtr=%u), exiting\n", rPtr);
								return false;
							}
							if (rPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32div32 syscall with r-ptr partially beyond end of writable region (rPtr=%u), exiting\n", rPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);
							BytecodeDoubleWord bValue=(((BytecodeDoubleWord)process->memory[bPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[bPtr+3])<<0);

							if (bValue==0) {
								printf("Error: int32div32 syscall divide by 0, exiting\n");
								return false;
							}

							BytecodeDoubleWord quotient=aValue/bValue;
							BytecodeDoubleWord remainder=aValue-quotient*bValue;

							process->memory[aPtr+0]=(quotient>>24)&255;
							process->memory[aPtr+1]=(quotient>>16)&255;
							process->memory[aPtr+2]=(quotient>>8)&255;
							process->memory[aPtr+3]=(quotient>>0)&255;
							process->memory[rPtr+0]=(remainder>>24)&255;
							process->memory[rPtr+1]=(remainder>>16)&255;
							process->memory[rPtr+2]=(remainder>>8)&255;
							process->memory[rPtr+3]=(remainder>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32div32], aPtr=%u, bPtr=%u, rPtr=%u, a=%u, b=%u, q=%u, r=%u\n", syscallId, aPtr, bPtr, rPtr, aValue, bValue, quotient, remainder);
						} break;
						case ByteCodeSyscallIdInt32Shl: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bValue=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32shl syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32shl syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);

							BytecodeDoubleWord result=aValue<<bValue;

							process->memory[aPtr+0]=(result>>24)&255;
							process->memory[aPtr+1]=(result>>16)&255;
							process->memory[aPtr+2]=(result>>8)&255;
							process->memory[aPtr+3]=(result>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32shl], aPtr=%u, a=%u, b=%u, result=%u\n", syscallId, aPtr, aValue, bValue, result);
						} break;
						case ByteCodeSyscallIdInt32Shr: {
							BytecodeWord aPtr=process->regs[1];
							BytecodeWord bValue=process->regs[2];

							if (aPtr<BytecodeMemoryRamAddr) {
								printf("Error: int32shr syscall with a-ptr in read-only region (aPtr=%u), exiting\n", aPtr);
								return false;
							}
							if (aPtr>=BytecodeMemoryTotalSize-3) {
								printf("Error: int32shr syscall with a-ptr partially beyond end of writable region (aPtr=%u), exiting\n", aPtr);
								return false;
							}

							BytecodeDoubleWord aValue=(((BytecodeDoubleWord)process->memory[aPtr+0])<<24)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+1])<<16)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+2])<<8)|
							                          (((BytecodeDoubleWord)process->memory[aPtr+3])<<0);

							BytecodeDoubleWord result=aValue>>bValue;

							process->memory[aPtr+0]=(result>>24)&255;
							process->memory[aPtr+1]=(result>>16)&255;
							process->memory[aPtr+2]=(result>>8)&255;
							process->memory[aPtr+3]=(result>>0)&255;

							if (infoSyscalls)
								printf("Info: syscall(id=%i [int32shr], aPtr=%u, a=%u, b=%u, result=%u\n", syscallId, aPtr, aValue, bValue, result);
						} break;
						default:
							if (infoSyscalls)
								printf("Info: syscall(id=%i [unknown])\n", syscallId);
							printf("Error: Unknown syscall with id %i\n", syscallId);
							return false;
						break;
					}
				} break;
				case BytecodeInstructionMiscTypeClearInstructionCache:
					// We do not use an instruction cache so nothing to do
				break;
				case BytecodeInstructionMiscTypeIllegal:
					if (infoInstructions)
						printf("Info: illegal\n");
					printf("Error: illegal instruction encountered\n");
					return false;
				break;
				case BytecodeInstructionMiscTypeDebug:
					if (infoInstructions)
						printf("Info: debug\n");
					processDebug(process);
				break;
				case BytecodeInstructionMiscTypeSet8:
					process->regs[info.d.misc.d.set8.destReg]=info.d.misc.d.set8.value;
					if (infoInstructions)
						printf("Info: r%i=%u\n", info.d.misc.d.set8.destReg, info.d.misc.d.set8.value);
				break;
				case BytecodeInstructionMiscTypeSet16:
					process->regs[info.d.misc.d.set16.destReg]=info.d.misc.d.set16.value;
					if (infoInstructions)
						printf("Info: r%i=%u\n", info.d.misc.d.set16.destReg, info.d.misc.d.set16.value);
				break;
				case BytecodeInstructionMiscTypeLoad8Abs: {
					BytecodeWord addr=info.d.misc.d.abs.addr;
					process->regs[info.d.misc.d.abs.reg]=process->memory[addr];
					if (infoInstructions)
						printf("Info: r%i=*%u (=%u)\n", info.d.misc.d.abs.reg, addr, process->regs[info.d.misc.d.abs.reg]);
				} break;
				case BytecodeInstructionMiscTypeLoad16Abs: {
					BytecodeWord addr=info.d.misc.d.abs.addr;
					process->regs[info.d.misc.d.abs.reg]=(((BytecodeWord)process->memory[addr])<<8)|process->memory[(BytecodeWord)(addr+1)];
					if (infoInstructions)
						printf("Info: r%i=[%u] (16 bit) (=%u)\n", info.d.misc.d.abs.reg, addr, process->regs[info.d.misc.d.abs.reg]);
				} break;
				case BytecodeInstructionMiscTypeStore8Abs: {
					BytecodeWord addr=info.d.misc.d.abs.addr;
					process->memory[addr]=(process->regs[info.d.misc.d.abs.reg]&0xFF);
					if (infoInstructions)
						printf("Info: *%u=r%i (=%u)\n", addr, info.d.misc.d.abs.reg, process->regs[info.d.misc.d.abs.reg]);
				} break;
				case BytecodeInstructionMiscTypeStore16Abs: {
					BytecodeWord addr=info.d.misc.d.abs.addr;
					process->memory[addr]=(process->regs[info.d.misc.d.abs.reg]>>8);
					process->memory[(BytecodeWord)(addr+1)]=(process->regs[info.d.misc.d.abs.reg]&0xFF);
					if (infoInstructions)
						printf("Info: [%u]=r%i (16 bit) (=%u)\n", addr, info.d.misc.d.abs.reg, process->regs[info.d.misc.d.abs.reg]);
				} break;
				case BytecodeInstructionMiscTypeBranchBitClear: {
					bool taken=!(process->regs[info.d.misc.d.branch.reg] & (1u<<info.d.misc.d.branch.bit));
					if (taken)
						process->regs[BytecodeRegisterIP]+=info.d.misc.d.branch.offset;
					if (infoInstructions)
						printf("Info: branch if r%u bit %u clear (%s), offset %i\n", info.d.misc.d.branch.reg, info.d.misc.d.branch.bit, (taken ? "taken" : "not taken"), info.d.misc.d.branch.offset);
				} break;
				case BytecodeInstructionMiscTypeLoad8Offset: {
					BytecodeWord addr=process->regs[info.d.misc.d.load8Offset.addrReg]+info.d.misc.d.load8Offset.offset;
					if (info.d.misc.d.load8Offset.step)
						process->regs[info.d.misc.d.load8Offset.addrReg]=addr;
					process->regs[info.d.misc.d.load8Offset.destReg]=process->memory[addr];
					if (infoInstructions)
						printf("Info: r%i=*%u (offset %i%s) (=%u)\n", info.d.misc.d.load8Offset.destReg, addr, info.d.misc.d.load8Offset.offset, (info.d.misc.d.load8Offset.step ? ", step" : ""), process->regs[info.d.misc.d.load8Offset.destReg]);
				} break;
				case BytecodeInstructionMiscTypeCallRel: {
					BytecodeWord ip=process->regs[BytecodeRegisterIP];
					BytecodeWord sp=process->regs[BytecodeRegisterSP];
					process->memory[sp]=(ip>>8);
					process->memory[(BytecodeWord)(sp+1)]=(ip&0xFF);
					process->regs[BytecodeRegisterSP]+=2;
					process->regs[BytecodeRegisterIP]=ip+(uint16_t)info.d.misc.d.callRelOffset;
					if (infoInstructions)
						printf("Info: call %u (relative %i)\n", process->regs[BytecodeRegisterIP], info.d.misc.d.callRelOffset);
				} break;
			}
		break;
	}

	return true;
}

void processDebug(const Process *process) {
	printf("Info:\n");
	printf("	PID: %u\n", process->pid);
	printf("	IP: %u\n", process->regs[BytecodeRegisterIP]);
	printf("	SP: %u\n", process->regs[BytecodeRegisterSP]);
	printf("	Instruction count: %"PRIu64"\n", process->instructionCount);
	printf("	Regs:");
	for(int i=0; i<8; ++i)
		printf(" r%i=%u", i, process->regs[i]);
	printf("\n");
}

int emulatorClz8(uint8_t x) {
	const int array[256]={8,7,6,6,5,5,5,5,4,4,4,4,4,4,4,4,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
	return array[x];
}

int emulatorClz16(uint16_t x) {
	uint8_t upper=x>>8;
	if (upper!=0)
		return emulatorClz8(upper);

	uint8_t lower=x&255;
	return emulatorClz8(lower)+8;
}

uint64_t getMonotonicTimeMs(void) {
	if (boardClock)
		return boardClockNs/1000000u;
	return getRealTimeMs()-bootTimeMs;
}

uint64_t emuInstructionCostNs(const Process *process, const BytecodeInstructionInfo *info) {
	// Approximate time each instruction takes on an Arduino Mega running the kernel with its assembly fast path (vmrun.S), measured on
	// 2026-12-30 with scheduling overheads included: each benchmark's time less the empty loop's, divided by the instructions in its body.
	// The commonest were timed on the board (chessbench, bench.s in the Chess repo), the others in simavr, which agreed with the board
	// within 1% wherever both were run. The empty loop (13 us for dec, cmp and a fused branch) gives the branch's cost. Not modelled: a skip
	// of several instructions, IP as an operand, and memory accesses which grow the process' RAM or are to its environment variables, all of
	// which the assembly leaves to the general C code (~40 us or more), as it does the slow ones below.
	// Checked against the chess engine on the board from the start position: depth 3 took 1.08 s here and 1.12 there, depth 4 4.38 and 4.53,
	// perft 3 19.0 and 19.8 (so 3-5% low).
	if (boardClockFlatNs>0)
		return boardClockFlatNs;

	switch(info->type) {
		case BytecodeInstructionTypeMemory:
			switch(info->d.memory.type) {
				case BytecodeInstructionMemoryTypeSet4: return 1800;
				case BytecodeInstructionMemoryTypeLoad8: return (process->regs[info->d.memory.srcReg]<BytecodeMemoryRamAddr ? 5450 : 3050);
				case BytecodeInstructionMemoryTypeStore8: return 3000;
			}
		break;
		case BytecodeInstructionTypeAlu: {
			bool immediate=info->d.alu.immediate;
			switch(info->d.alu.type) {
				case BytecodeInstructionAluTypeInc:
				case BytecodeInstructionAluTypeDec:
					return 2900;
				case BytecodeInstructionAluTypeAdd: return (immediate ? 3550 : 3800);
				case BytecodeInstructionAluTypeSub: return (immediate ? 3550 : 4050);
				case BytecodeInstructionAluTypeOr: return (immediate ? 3550 : 3850);
				case BytecodeInstructionAluTypeAnd: return (immediate ? 3450 : 4200);
				case BytecodeInstructionAluTypeXor: return (immediate ? 3550 : 4350);
				case BytecodeInstructionAluTypeMul: return (immediate ? 4450 : 5100);
				case BytecodeInstructionAluTypeDiv: return 60700; // (general code)
				case BytecodeInstructionAluTypeCmp: return (immediate ? 4650 : 5450);
				case BytecodeInstructionAluTypeCmpSigned: return (immediate ? 43000 : 5900); // (with a constant: general code, estimated from nop)
				case BytecodeInstructionAluTypeShiftLeft:
				case BytecodeInstructionAluTypeShiftRight:
					return (immediate ? 5200 : 5700); // (by 1 or 4: it depends a little on the distance)
				case BytecodeInstructionAluTypeSkip: return 2900; // (a taken skip also costs EmuSkippedNs for each instruction skipped)
				case BytecodeInstructionAluTypeSkipCmp: return (immediate ? 3800 : 4450); // (likewise)
				case BytecodeInstructionAluTypeExtra:
					switch(info->d.alu.opBReg) {
						case BytecodeInstructionAluExtraTypeNot: return 4400;
						case BytecodeInstructionAluExtraTypeLoad16: return (process->regs[info->d.alu.opAReg]<BytecodeMemoryRamAddr ? 8050 : 4400);
						case BytecodeInstructionAluExtraTypeStore16: return 4750;
						case BytecodeInstructionAluExtraTypePush16: return 4750;
						case BytecodeInstructionAluExtraTypePop16: return (info->d.alu.destReg==BytecodeRegisterIP ? 4900 : 4750); // ret is pop16 into r7
						case BytecodeInstructionAluExtraTypeCall: return 4900;
						case BytecodeInstructionAluExtraTypeXchg8: return 97000; // (general code)
						default: break;
					}
				break;
			}
		} break;
		case BytecodeInstructionTypeMisc:
			switch(info->d.misc.type) {
				case BytecodeInstructionMiscTypeNop: return 42800; // (general code)
				case BytecodeInstructionMiscTypeSyscall: return 60000; // simple ones (e.g. reading the time) - I/O takes longer
				case BytecodeInstructionMiscTypeSet8: return 2350;
				case BytecodeInstructionMiscTypeSet16: return 2350;
				case BytecodeInstructionMiscTypeLoad8Abs: return 3150;
				case BytecodeInstructionMiscTypeLoad16Abs: return 3250;
				case BytecodeInstructionMiscTypeStore8Abs: return 3000;
				case BytecodeInstructionMiscTypeStore16Abs: return 3250;
				case BytecodeInstructionMiscTypeCallRel: return 4900;
				case BytecodeInstructionMiscTypeLoad8Offset: return 5000; // (4.5 us from RAM, 6.9 from flash, ~0.9 more to keep the address)
				case BytecodeInstructionMiscTypeBranchBitClear: return 4300; // (4.6 us for a taken one backwards)
				case BytecodeInstructionMiscTypeSyscallId: return 60000;
				default: break;
			}
		break;
	}
	return 3850;
}

uint64_t getRealTimeMs(void) {
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return tv.tv_sec*1000llu+tv.tv_usec/1000llu;
}
