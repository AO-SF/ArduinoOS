#include <ctype.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytecode.h"
#include "profile.h"

// Global hacks for ease
FILE *inputFile=NULL;
uint64_t *profileCounts=NULL; // per address, if a profile file was given

bool disassemblerLoadProfile(const char *path); // accepts either the kernel's --profile output (an array of ProfileCounter values, indexed by address) or aosf-emu's (text lines 'ADDR COUNT', address in hex)

void disassemblerPrint(uint16_t addr, BytecodeInstruction3Byte instruction, const char *fmt, ...);
void disassemblerPrintV(uint16_t addr, BytecodeInstruction3Byte instruction, const char *fmt, va_list ap);

int main(int argc, char **argv) {
	// Parse arguments
	if (argc!=2 && argc!=3) {
		printf("Usage: %s inputfile [profilefile]\n", argv[0]);
		goto done;
	}

	const char *inputPath=argv[1];
	const char *profilePath=(argc==3 ? argv[2] : NULL);

	// Read input file
	inputFile=fopen(inputPath, "r");
	if (inputFile==NULL) {
		printf("Could not open input file '%s' for reading\n", inputPath);
		goto done;
	}

	// Read profile file if given
	if (profilePath!=NULL) {
		if (!disassemblerLoadProfile(profilePath))
			printf("Warning: Could not read profile file '%s'\n", profilePath);
	}

	// Parse instructions
	printf("       Addr Instruction Description\n");
	unsigned addr=0;
	int c;
	while((c=fgetc(inputFile))!=EOF) {
		// First see if we need to load another byte for a long instruction
		BytecodeInstruction3Byte instruction;
		instruction[0]=c;
		BytecodeInstructionLength length=bytecodeInstructionParseLength(instruction);
		if (length==BytecodeInstructionLength2Byte || length==BytecodeInstructionLength3Byte) {
			c=fgetc(inputFile);
			if (c==EOF) {
				disassemblerPrint(addr, instruction, "Missing 2nd byte of instruction");
				break;
			}
			instruction[1]=c;
		}
		if (length==BytecodeInstructionLength3Byte) {
			c=fgetc(inputFile);
			if (c==EOF) {
				disassemblerPrint(addr, instruction, "Missing 3rd byte of instruction");
				break;
			}
			instruction[2]=c;
		}

		// Parse instruction
		BytecodeInstructionInfo info;
		bytecodeInstructionParse(&info, instruction);
		switch(info.type) {
			case BytecodeInstructionTypeMemory:
				switch(info.d.memory.type) {
					case BytecodeInstructionMemoryTypeStore8:
						disassemblerPrint(addr, instruction, "*r%u=r%u", info.d.memory.destReg, info.d.memory.srcReg);
					break;
					case BytecodeInstructionMemoryTypeLoad8:
						disassemblerPrint(addr, instruction, "r%u=*r%u", info.d.memory.destReg, info.d.memory.srcReg);
					break;
					case BytecodeInstructionMemoryTypeSet4:
						disassemblerPrint(addr, instruction, "r%u=%u", info.d.memory.destReg, info.d.memory.set4Value);
					break;
				}
			break;
			case BytecodeInstructionTypeAlu: {
				// Operand B is either a register or, for the 3 byte immediate form, a constant
				char opBStr[8];
				if (info.d.alu.immediate)
					sprintf(opBStr, "%u", info.d.alu.immediateValue);
				else
					sprintf(opBStr, "r%u", info.d.alu.opBReg);
				switch(info.d.alu.type) {
					case BytecodeInstructionAluTypeInc:
						if (info.d.alu.incDecValue==1)
							disassemblerPrint(addr, instruction, "r%u++", info.d.alu.destReg);
						else
							disassemblerPrint(addr, instruction, "r%u+=%u", info.d.alu.destReg, info.d.alu.incDecValue);
					break;
					case BytecodeInstructionAluTypeDec:
						if (info.d.alu.incDecValue==1)
							disassemblerPrint(addr, instruction, "r%u--", info.d.alu.destReg);
						else
							disassemblerPrint(addr, instruction, "r%u-=%u", info.d.alu.destReg, info.d.alu.incDecValue);
					break;
					case BytecodeInstructionAluTypeAdd:
						disassemblerPrint(addr, instruction, "r%u=r%u+%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeSub:
						disassemblerPrint(addr, instruction, "r%u=r%u-%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeMul:
						disassemblerPrint(addr, instruction, "r%u=r%u*%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeDiv:
						disassemblerPrint(addr, instruction, "r%u=r%u/%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeXor:
						disassemblerPrint(addr, instruction, "r%u=r%u^%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeOr:
						disassemblerPrint(addr, instruction, "r%u=r%u|%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeAnd:
						disassemblerPrint(addr, instruction, "r%u=r%u&%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeCmp:
						disassemblerPrint(addr, instruction, "r%u=cmp(r%u, %s)", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeCmpSigned:
						disassemblerPrint(addr, instruction, "r%u=cmps(r%u, %s)", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeShiftLeft:
						disassemblerPrint(addr, instruction, "r%u=r%u<<%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeShiftRight:
						disassemblerPrint(addr, instruction, "r%u=r%u>>%s", info.d.alu.destReg, info.d.alu.opAReg, opBStr);
					break;
					case BytecodeInstructionAluTypeSkip:
						disassemblerPrint(addr, instruction, "skip%u r%u (%s), dist %u", info.d.alu.opAReg, info.d.alu.destReg, byteCodeInstructionAluCmpBitStrings[info.d.alu.opAReg], info.d.alu.opBReg+1);
					break;
					case BytecodeInstructionAluTypeSkipCmp:
						disassemblerPrint(addr, instruction, "skip%s r%u %s (skip next if r%u %s %s)", bytecodeInstructionSkipCmpCondStrings[info.d.alu.destReg], info.d.alu.opAReg, opBStr, info.d.alu.opAReg, bytecodeInstructionSkipCmpCondStrings[info.d.alu.destReg], opBStr);
					break;
					case BytecodeInstructionAluTypeExtra: {
						switch(info.d.alu.opBReg) {
							case BytecodeInstructionAluExtraTypeNot:
								disassemblerPrint(addr, instruction, "r%u=~r%u", info.d.alu.destReg, info.d.alu.opAReg);
							break;
							case BytecodeInstructionAluExtraTypeStore16:
								disassemblerPrint(addr, instruction, "[r%u]=r%u (16 bit)", info.d.alu.destReg, info.d.alu.opAReg);
							break;
							case BytecodeInstructionAluExtraTypeLoad16:
								disassemblerPrint(addr, instruction, "r%u=[r%u] (16 bit)", info.d.alu.destReg, info.d.alu.opAReg);
							break;
							case BytecodeInstructionAluExtraTypePush16:
								disassemblerPrint(addr, instruction, "[r%u]=r%u, r%u+=2 (16 bit push)", info.d.alu.destReg, info.d.alu.opAReg, info.d.alu.destReg);
							break;
							case BytecodeInstructionAluExtraTypePop16:
								disassemblerPrint(addr, instruction, "r%u-=2, r%u=[r%u] (16 bit pop)", info.d.alu.opAReg, info.d.alu.destReg, info.d.alu.opAReg);
							break;
							case BytecodeInstructionAluExtraTypeCall:
								disassemblerPrint(addr, instruction, "call r%u r%u (call)", info.d.alu.destReg, info.d.alu.opAReg);
							break;
							case BytecodeInstructionAluExtraTypeXchg8:
								disassemblerPrint(addr, instruction, "xchg8 *r%u r%u", info.d.alu.destReg, info.d.alu.opAReg);
							break;
							case BytecodeInstructionAluExtraTypeClz:
								disassemblerPrint(addr, instruction, "clz r%u r%u", info.d.alu.destReg, info.d.alu.opAReg);
							break;
							default:
								disassemblerPrint(addr, instruction, "unknown ALU extra operation (type %u)", info.d.alu.opBReg);
							break;
						}
					} break;
					default:
						disassemblerPrint(addr, instruction, "unknown ALU operation");
					break;
				}
			} break;
			case BytecodeInstructionTypeMisc:
				switch(info.d.misc.type) {
					case BytecodeInstructionMiscTypeNop:
						disassemblerPrint(addr, instruction, "nop");
					break;
					case BytecodeInstructionMiscTypeSyscall:
						disassemblerPrint(addr, instruction, "syscall");
					break;
					case BytecodeInstructionMiscTypeClearInstructionCache:
						disassemblerPrint(addr, instruction, "clear icache");
					break;
					case BytecodeInstructionMiscTypeIllegal:
						disassemblerPrint(addr, instruction, "illegal");
					break;
					case BytecodeInstructionMiscTypeDebug:
						disassemblerPrint(addr, instruction, "debug");
					break;
					case BytecodeInstructionMiscTypeSet8:
						disassemblerPrint(addr, instruction, "r%u=%u", info.d.misc.d.set8.destReg, info.d.misc.d.set8.value);
					break;
					case BytecodeInstructionMiscTypeSet16:
						disassemblerPrint(addr, instruction, "r%u=%u", info.d.misc.d.set16.destReg, info.d.misc.d.set16.value);
					break;
					case BytecodeInstructionMiscTypeLoad8Abs:
						disassemblerPrint(addr, instruction, "r%u=*%u", info.d.misc.d.abs.reg, info.d.misc.d.abs.addr);
					break;
					case BytecodeInstructionMiscTypeLoad16Abs:
						disassemblerPrint(addr, instruction, "r%u=[%u] (16 bit)", info.d.misc.d.abs.reg, info.d.misc.d.abs.addr);
					break;
					case BytecodeInstructionMiscTypeStore8Abs:
						disassemblerPrint(addr, instruction, "*%u=r%u", info.d.misc.d.abs.addr, info.d.misc.d.abs.reg);
					break;
					case BytecodeInstructionMiscTypeStore16Abs:
						disassemblerPrint(addr, instruction, "[%u]=r%u (16 bit)", info.d.misc.d.abs.addr, info.d.misc.d.abs.reg);
					break;
					case BytecodeInstructionMiscTypeBranchBitClear:
						disassemblerPrint(addr, instruction, "if r%u bit %u (%s) clear, r7=%u (relative %+i)", info.d.misc.d.branch.reg, info.d.misc.d.branch.bit, byteCodeInstructionAluCmpBitStrings[info.d.misc.d.branch.bit], (uint16_t)(addr+3+info.d.misc.d.branch.offset), info.d.misc.d.branch.offset);
					break;
					case BytecodeInstructionMiscTypeSyscallId:
						disassemblerPrint(addr, instruction, "r0=%u, syscall", info.d.misc.d.syscallId);
					break;
					case BytecodeInstructionMiscTypeLoad8Offset:
						if (info.d.misc.d.load8Offset.step)
							disassemblerPrint(addr, instruction, "r%u+=%i, r%u=*r%u", info.d.misc.d.load8Offset.addrReg, info.d.misc.d.load8Offset.offset, info.d.misc.d.load8Offset.destReg, info.d.misc.d.load8Offset.addrReg);
						else
							disassemblerPrint(addr, instruction, "r%u=*(r%u%+i)", info.d.misc.d.load8Offset.destReg, info.d.misc.d.load8Offset.addrReg, info.d.misc.d.load8Offset.offset);
					break;
					case BytecodeInstructionMiscTypeCallRel:
						disassemblerPrint(addr, instruction, "call %u (relative %+i)", (uint16_t)(addr+3+info.d.misc.d.callRelOffset), info.d.misc.d.callRelOffset);
					break;
				}
			break;
		}

		// Update addr for next call
		addr+=1+(length==BytecodeInstructionLength2Byte || length==BytecodeInstructionLength3Byte)+(length==BytecodeInstructionLength3Byte);
	}

	// Done
	done:
	if (inputFile!=NULL)
		fclose(inputFile);
	free(profileCounts);

	return 0;
}

void disassemblerPrint(uint16_t addr, BytecodeInstruction3Byte instruction, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	disassemblerPrintV(addr, instruction, fmt, ap);
	va_end(ap);
}

void disassemblerPrintV(uint16_t addr, BytecodeInstruction3Byte instruction, const char *fmt, va_list ap) {
	// Print instruction
	BytecodeInstructionLength length=bytecodeInstructionParseLength(instruction);
	char c0=(isgraph(instruction[0]) ? (instruction[0]) : '.');
	char c1=(isgraph(instruction[1]) ? (instruction[1]) : '.');
	char c2=(isgraph(instruction[2]) ? (instruction[2]) : '.');
	switch(length) {
		case BytecodeInstructionLength1Byte:
			printf("%06u=%04X      %02X=%c   ", addr, addr, (instruction[0]), c0);
		break;
		case BytecodeInstructionLength2Byte:
			printf("%06u=%04X    %02X%02X=%c%c  ", addr, addr, instruction[0], instruction[1], c0, c1);
		break;
		case BytecodeInstructionLength3Byte:
			printf("%06u=%04X  %02X%02X%02X=%c%c%c ", addr, addr, instruction[0], instruction[1], instruction[2], c0, c1, c2);
		break;
	}

	// Read profiling byte if file open
	if (profileCounts!=NULL)
		printf("%8"PRIu64"x ", (addr<BytecodeMemoryProgmemSize ? profileCounts[addr] : 0));

	// Print user string
	vprintf(fmt, ap);

	// Terminate with new line
	printf("\n");
}

bool disassemblerLoadProfile(const char *path) {
	FILE *file=fopen(path, "rb");
	if (file==NULL)
		return false;

	// Read whole file
	size_t size=0, capacity=4096;
	uint8_t *data=malloc(capacity);
	size_t got;
	while(data!=NULL && (got=fread(data+size, 1, capacity-size, file))>0) {
		size+=got;
		if (size==capacity)
			data=realloc(data, capacity*=2);
	}
	fclose(file);
	profileCounts=calloc(BytecodeMemoryProgmemSize, sizeof(uint64_t));
	if (data==NULL || profileCounts==NULL) {
		free(data);
		return false;
	}

	// Text (from aosf-emu) if it only contains hex digits, spaces and newlines
	bool isText=(size>0);
	for(size_t i=0; i<size && isText; ++i)
		isText=(isxdigit(data[i]) || data[i]==' ' || data[i]=='\n');

	if (isText) {
		data=realloc(data, size+1);
		data[size]='\0';
		const char *ptr=(const char *)data;
		unsigned addr;
		uint64_t count;
		int len;
		while(sscanf(ptr, "%x %"SCNu64"%n", &addr, &count, &len)==2) {
			if (addr<BytecodeMemoryProgmemSize)
				profileCounts[addr]=count;
			ptr+=len;
		}
	} else {
		// Binary (from the kernel's --profile)
		for(size_t addr=0; addr<BytecodeMemoryProgmemSize && (addr+1)*sizeof(ProfileCounter)<=size; ++addr) {
			ProfileCounter count;
			memcpy(&count, data+addr*sizeof(ProfileCounter), sizeof(count));
			profileCounts[addr]=count;
		}
	}

	free(data);
	return true;
}
