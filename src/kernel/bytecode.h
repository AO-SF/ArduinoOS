#ifndef BYTECODE_H
#define BYTECODE_H

#include <stdbool.h>
#include <stdint.h>

#define BytecodeMagicByte1 '/'
#define BytecodeMagicByte2 '/'
#define BytecodeMagicByte1AsmInstructionStr "load8 r5 r7"
#define BytecodeMagicByte2AsmInstructionStr "load8 r5 r7"

typedef uint16_t BytecodeWord;
typedef uint32_t BytecodeDoubleWord;

#define BytecodeMemoryTotalSize ((BytecodeDoubleWord)0x10000u) // 64kb
#define BytecodeMemoryProgmemAddr ((BytecodeWord)0x0000u) // progmem in lower 32kb
#define BytecodeMemoryProgmemSize ((BytecodeWord)0x8000u)
#define BytecodeMemoryRamAddr ((BytecodeWord)(BytecodeMemoryProgmemAddr+BytecodeMemoryProgmemSize)) // ram in upper 32kb
#define BytecodeMemoryRamSize ((BytecodeWord)(BytecodeMemoryTotalSize-BytecodeMemoryProgmemSize))
#define BytecodeAbsAddrMax ((BytecodeWord)(BytecodeMemoryRamAddr+0x1FFFu)) // the absolute load/store instructions can access RAM addresses BytecodeMemoryRamAddr to this (13 bits)

#define ByteCodeIllegalInstructionByte 0xC3 // invalid single byte instruction, can be used as a marker by assemblers and such

typedef enum {
	BytecodeSignalIdInterrupt,
	BytecodeSignalIdUser1,
	BytecodeSignalIdUser2,
	BytecodeSignalIdSuicide,
	BytecodeSignalIdNB,
} BytecodeSignalId;

typedef enum {
	BytecodeRegister0,
	BytecodeRegister1,
	BytecodeRegister2,
	BytecodeRegister3,
	BytecodeRegister4,
	BytecodeRegister5,
	BytecodeRegister6,
	BytecodeRegister7,
	BytecodeRegisterNB,
} BytecodeRegister;

#define BytecodeRegisterS BytecodeRegister5
#define BytecodeRegisterSP BytecodeRegister6
#define BytecodeRegisterIP BytecodeRegister7

typedef enum {
#define M(a,b) (((a)*256)|(b))
	BytecodeSyscallIdExit=M(0,0),
	BytecodeSyscallIdGetPid=M(0,1),
	BytecodeSyscallIdGetArgC=M(0,2),
	BytecodeSyscallIdGetArgVN=M(0,3),
	BytecodeSyscallIdFork=M(0,4),
	BytecodeSyscallIdExec=M(0,5),
	BytecodeSyscallIdWaitPid=M(0,6),
	BytecodeSyscallIdGetPidPath=M(0,7),
	BytecodeSyscallIdGetPidState=M(0,8),
	BytecodeSyscallIdGetAllCpuCounts=M(0,9),
	BytecodeSyscallIdKill=M(0,10),
	BytecodeSyscallIdGetPidRam=M(0,11),
	BytecodeSyscallIdSignal=M(0,12),
	BytecodeSyscallIdGetPidFdN=M(0,13),
	BytecodeSyscallIdExec2=M(0,14),
	BytecodeSyscallIdRead=M(1,0),
	BytecodeSyscallIdWrite=M(1,1),
	BytecodeSyscallIdOpen=M(1,2),
	BytecodeSyscallIdClose=M(1,3),
	BytecodeSyscallIdDirGetChildN=M(1,4),
	BytecodeSyscallIdGetPath=M(1,5),
	BytecodeSyscallIdResizeFile=M(1,6),
	BytecodeSyscallIdGetFileLen=M(1,7),
	BytecodeSyscallIdTryReadByte=M(1,8),
	BytecodeSyscallIdIsDir=M(1,9),
	BytecodeSyscallIdFileExists=M(1,10),
	BytecodeSyscallIdDelete=M(1,11),
	BytecodeSyscallIdRead32=M(1,12),
	BytecodeSyscallIdWrite32=M(1,13),
	BytecodeSyscallIdResizeFile32=M(1,14),
	BytecodeSyscallIdGetFileLen32=M(1,15),
	BytecodeSyscallIdAppend=M(1,16),
	BytecodeSyscallIdFlush=M(1,17),
	BytecodeSyscallIdTryWriteByte=M(1,18),
	BytecodeSyscallIdGetPathGlobal=M(1,19),
	BytecodeSyscallIdOpenAt=M(1,20),
	BytecodeSyscallIdMkdir=M(1,21),
	BytecodeSyscallIdReadLine=M(1,22),
	BytecodeSyscallIdRename=M(1,23),
	BytecodeSyscallIdGetVolumeN=M(1,24),
	BytecodeSyscallIdGetVolumeSpace=M(1,25),
	BytecodeSyscallIdEnvGetPwd=M(2,2),
	BytecodeSyscallIdEnvSetPwd=M(2,3),
	BytecodeSyscallIdEnvGetPath=M(2,4),
	BytecodeSyscallIdEnvSetPath=M(2,5),
	BytecodeSyscallIdTimeMonotonic16s=M(3,0),
	BytecodeSyscallIdTimeMonotonic16ms=M(3,1),
	BytecodeSyscallIdTimeMonotonic32s=M(3,2),
	BytecodeSyscallIdTimeMonotonic32ms=M(3,3),
	BytecodeSyscallIdTimeReal32s=M(3,4),
	BytecodeSyscallIdTimeToDate32s=M(3,5),
	BytecodeSyscallIdRegisterSignalHandler=M(4,0),
	BytecodeSyscallIdShutdown=M(5,0),
	BytecodeSyscallIdMount=M(5,1),
	BytecodeSyscallIdUnmount=M(5,2),
	BytecodeSyscallIdIoctl=M(5,3),
	BytecodeSyscallIdGetLogLevel=M(5,4),
	BytecodeSyscallIdSetLogLevel=M(5,5),
	BytecodeSyscallIdPipeOpen=M(5,6),
	BytecodeSyscallIdRemount=M(5,7),
	BytecodeSyscallIdStrchr=M(6,0),
	BytecodeSyscallIdStrchrnul=M(6,1),
	BytecodeSyscallIdMemmove=M(6,2),
	ByteCodeSyscallIdMemcmp=M(6,3),
	ByteCodeSyscallIdStrrchr=M(6,4),
	ByteCodeSyscallIdStrcmp=M(6,5),
	ByteCodeSyscallIdMemchr=M(6,6),
	ByteCodeSyscallIdStrreplace=M(6,7),
	ByteCodeSyscallIdPathNormalise=M(6,8),
	BytecodeSyscallIdHwDeviceRegister=M(7,0),
	BytecodeSyscallIdHwDeviceDeregister=M(7,1),
	BytecodeSyscallIdHwDeviceGetType=M(7,2),
	BytecodeSyscallIdHwDeviceSdCardReaderMount=M(7,3),
	BytecodeSyscallIdHwDeviceSdCardReaderUnmount=M(7,4),
	BytecodeSyscallIdHwDeviceDht22GetTemperature=M(7,5),
	BytecodeSyscallIdHwDeviceDht22GetHumidity=M(7,6),
	BytecodeSyscallIdHwDeviceKeypadMount=M(7,7),
	BytecodeSyscallIdHwDeviceKeypadUnmount=M(7,8),
	BytecodeSyscallIdHwDeviceWinc1500Connect=M(7,9),
	BytecodeSyscallIdHwDeviceWinc1500Disconnect=M(7,10),
	BytecodeSyscallIdHwDeviceWinc1500GetStatus=M(7,11),
	BytecodeSyscallIdHwDeviceWinc1500GetIpAddr=M(7,12),
	BytecodeSyscallIdHwDeviceWinc1500TcpOpen=M(7,13),
	BytecodeSyscallIdHwDeviceWinc1500SocketClose=M(7,14),
	BytecodeSyscallIdHwDeviceWinc1500SocketGetStatus=M(7,15),
	BytecodeSyscallIdHwDeviceWinc1500UdpOpen=M(7,16),
	BytecodeSyscallIdHwDeviceWinc1500PingStart=M(7,17),
	BytecodeSyscallIdHwDeviceWinc1500PingGetStatus=M(7,18),
	BytecodeSyscallIdHwDeviceWinc1500GetRssi=M(7,19),
	BytecodeSyscallIdHwDeviceWinc1500TcpListen=M(7,20),
	BytecodeSyscallIdHwDeviceGetPins=M(7,21),
	ByteCodeSyscallIdInt32Add16=M(8,0),
	ByteCodeSyscallIdInt32Add32=M(8,1),
	ByteCodeSyscallIdInt32Sub16=M(8,2),
	ByteCodeSyscallIdInt32Sub32=M(8,3),
	ByteCodeSyscallIdInt32Mul16=M(8,4),
	ByteCodeSyscallIdInt32Mul32=M(8,5),
	ByteCodeSyscallIdInt32Div16=M(8,6),
	ByteCodeSyscallIdInt32Div32=M(8,7),
	ByteCodeSyscallIdInt32Shl=M(8,8),
	ByteCodeSyscallIdInt32Shr=M(8,9),
#undef M
} BytecodeSyscallId;

typedef enum {
	BytecodeInstructionTypeMemory,
	BytecodeInstructionTypeAlu,
	BytecodeInstructionTypeMisc,
} BytecodeInstructionType;

typedef enum {
	BytecodeInstructionLength1Byte=1,
	BytecodeInstructionLength2Byte=2,
	BytecodeInstructionLength3Byte=3,
} BytecodeInstructionLength;

typedef uint8_t BytecodeInstruction1Byte;
typedef BytecodeWord BytecodeInstruction2Byte;
typedef uint8_t BytecodeInstruction3Byte[3];

typedef enum {
	BytecodeInstructionMemoryTypeLoad8,
	BytecodeInstructionMemoryTypeStore8,
	BytecodeInstructionMemoryTypeSet4,
} BytecodeInstructionMemoryType;

typedef struct {
	BytecodeInstructionMemoryType type;
	BytecodeRegister destReg, srcReg;
	BytecodeRegister set4Value;
} BytecodeInstructionMemoryInfo;

typedef enum {
	BytecodeInstructionAluCmpBitEqual,
	BytecodeInstructionAluCmpBitEqualZero, // only uses opA
	BytecodeInstructionAluCmpBitNotEqual,
	BytecodeInstructionAluCmpBitNotEqualZero, // only uses opA
	BytecodeInstructionAluCmpBitLessThan,
	BytecodeInstructionAluCmpBitLessEqual,
	BytecodeInstructionAluCmpBitGreaterThan,
	BytecodeInstructionAluCmpBitGreaterEqual,
	BytecodeInstructionAluCmpBitNB,
} BytecodeInstructionAluCmpBit;

#ifndef ARDUINO
extern const char *byteCodeInstructionAluCmpBitStrings[BytecodeInstructionAluCmpBitNB];
#endif

typedef enum {
	BytecodeInstructionAluCmpMaskEqual=(1u<<BytecodeInstructionAluCmpBitEqual),
	BytecodeInstructionAluCmpMaskEqualZero=(1u<<BytecodeInstructionAluCmpBitEqualZero),
	BytecodeInstructionAluCmpMaskNotEqual=(1u<<BytecodeInstructionAluCmpBitNotEqual),
	BytecodeInstructionAluCmpMaskNotEqualZero=(1u<<BytecodeInstructionAluCmpBitNotEqualZero),
	BytecodeInstructionAluCmpMaskLessThan=(1u<<BytecodeInstructionAluCmpBitLessThan),
	BytecodeInstructionAluCmpMaskLessEqual=(1u<<BytecodeInstructionAluCmpBitLessEqual),
	BytecodeInstructionAluCmpMaskGreaterThan=(1u<<BytecodeInstructionAluCmpBitGreaterThan),
	BytecodeInstructionAluCmpMaskGreaterEqual=(1u<<BytecodeInstructionAluCmpBitGreaterEqual),
	BytecodeInstructionAluCmpMaskNB=(1u<<BytecodeInstructionAluCmpBitNB),
} BytecodeInstructionAluCmpMask;

typedef enum {
	BytecodeInstructionAluExtraTypeNot,
	BytecodeInstructionAluExtraTypeStore16,
	BytecodeInstructionAluExtraTypeLoad16,
	BytecodeInstructionAluExtraTypePush16,
	BytecodeInstructionAluExtraTypePop16,
	BytecodeInstructionAluExtraTypeCall,
	BytecodeInstructionAluExtraTypeXchg8,
	BytecodeInstructionAluExtraTypeClz,
} BytecodeInstructionAluExtraType;

typedef enum {
	BytecodeInstructionAluTypeInc,
	BytecodeInstructionAluTypeDec,
	BytecodeInstructionAluTypeAdd,
	BytecodeInstructionAluTypeSub,
	BytecodeInstructionAluTypeMul,
	BytecodeInstructionAluTypeDiv,
	BytecodeInstructionAluTypeXor,
	BytecodeInstructionAluTypeOr,
	BytecodeInstructionAluTypeAnd,
	BytecodeInstructionAluTypeCmp,
	BytecodeInstructionAluTypeShiftLeft,
	BytecodeInstructionAluTypeShiftRight,
	BytecodeInstructionAluTypeSkip,
	BytecodeInstructionAluTypeExtra,
	BytecodeInstructionAluTypeCmpSigned, // as cmp, but the less/greater bits compare the operands as signed (two's complement) values
	BytecodeInstructionAluTypeSkipCmp, // compare-and-skip: skips the next instruction if opA COND opB holds, where COND (a BytecodeInstructionSkipCmpCond) is in the dest field. With a constant opB (the ALU immediate form) the constant is 0-255. Unlike skip, always skips exactly one instruction
} BytecodeInstructionAluType;

typedef enum {
	BytecodeInstructionSkipCmpCondEqual,
	BytecodeInstructionSkipCmpCondNotEqual,
	BytecodeInstructionSkipCmpCondLessThan, // unsigned comparisons
	BytecodeInstructionSkipCmpCondLessEqual,
	BytecodeInstructionSkipCmpCondGreaterThan,
	BytecodeInstructionSkipCmpCondGreaterEqual,
	BytecodeInstructionSkipCmpCondLessThanSigned, // signed comparisons (others are made by swapping operands, or adding one to a constant)
	BytecodeInstructionSkipCmpCondGreaterEqualSigned,
	BytecodeInstructionSkipCmpCondNB,
} BytecodeInstructionSkipCmpCond;

#ifndef ARDUINO
extern const char *bytecodeInstructionSkipCmpCondStrings[BytecodeInstructionSkipCmpCondNB];
#endif

static inline __attribute__((always_inline)) bool bytecodeSkipCmpCondHolds(uint8_t cond, uint16_t opA, uint16_t opB) {
	switch(cond) {
		case BytecodeInstructionSkipCmpCondEqual: return (opA==opB);
		case BytecodeInstructionSkipCmpCondNotEqual: return (opA!=opB);
		case BytecodeInstructionSkipCmpCondLessThan: return (opA<opB);
		case BytecodeInstructionSkipCmpCondLessEqual: return (opA<=opB);
		case BytecodeInstructionSkipCmpCondGreaterThan: return (opA>opB);
		case BytecodeInstructionSkipCmpCondGreaterEqual: return (opA>=opB);
		case BytecodeInstructionSkipCmpCondLessThanSigned: return ((int16_t)opA<(int16_t)opB);
		default: return ((int16_t)opA>=(int16_t)opB);
	}
}

typedef struct {
	BytecodeInstructionAluType type;
	BytecodeRegister destReg, opAReg, opBReg;
	uint8_t incDecValue; // post adjustment (i.e. true value)
	bool immediate; // if true then opB is the constant immediateValue rather than register opBReg (3 byte 'ALU immediate' form, only for add, sub, mul, div, xor, or, and, cmp, cmps, shl and shr)
	uint8_t immediateValue;
} BytecodeInstructionAluInfo;

typedef enum {
	BytecodeSyscallIdIoctlCommandDevTtyS0SetEcho,
	BytecodeSyscallIdIoctlCommandDevPinSetMode,
	BytecodeSyscallIdIoctlCommandDevTtyS0SetRaw, // data=1 for raw mode: every byte is read unchanged as soon as it arrives (no line buffering, backspace or CR handling, EOF or echo), except ctrl+c which sends the interrupt signal, only to the process which turned raw mode on. Turned off when the process which set it exits
} BytecodeSyscallIdIoctlCommand;

typedef enum {
	BytecodeInstructionMiscTypeNop,
	BytecodeInstructionMiscTypeSyscall,
	BytecodeInstructionMiscTypeClearInstructionCache,
	BytecodeInstructionMiscTypeIllegal,
	BytecodeInstructionMiscTypeDebug,
	BytecodeInstructionMiscTypeSet8,
	BytecodeInstructionMiscTypeSet16,
	BytecodeInstructionMiscTypeLoad8Abs, // reg=*addr, 8 bit load from an absolute address (BytecodeMemoryRamAddr to BytecodeAbsAddrMax)
	BytecodeInstructionMiscTypeLoad16Abs, // reg=*addr, 16 bit load
	BytecodeInstructionMiscTypeStore8Abs, // *addr=reg, 8 bit store
	BytecodeInstructionMiscTypeStore16Abs, // *addr=reg, 16 bit store
	BytecodeInstructionMiscTypeBranchBitClear, // branch: if bit 'bit' of register 'reg' is clear, adds a signed 8 bit offset to the instruction pointer (r7), so jumps -128 to +127 bytes from the next instruction. The fused form of a skip followed by a jmp, e.g. 'skipeq r0' + 'jmp label'
	BytecodeInstructionMiscTypeSyscallId, // r0=id then syscall, for ids up to BytecodeSyscallIdMax14 (the fused form of 'mov r0 id' + 'syscall')
	BytecodeInstructionMiscTypeLoad8Offset, // destReg=*(addrReg+offset), 8 bit load with a signed 7 bit offset (-64 to 63) - or, if 'step' is set, addrReg+=offset first then destReg=*addrReg
	BytecodeInstructionMiscTypeCallRel, // relative call: pushes the return address (the next instruction's) onto the stack (r6), then adds a signed 14 bit offset to the instruction pointer (r7), so it reaches -8192 to +8191 bytes from the next instruction. Unlike call through a register it does not change r5
} BytecodeInstructionMiscType;

#define BytecodeBranchOffsetMin (-128)
#define BytecodeBranchOffsetMax 127
#define BytecodeSyscallIdMax14 0x3FFF // largest id the 3 byte syscall-with-id instruction can hold

#define BytecodeLoad8OffsetMin (-64)
#define BytecodeLoad8OffsetMax 63

#define BytecodeCallRelOffsetMin (-8192)
#define BytecodeCallRelOffsetMax 8191

typedef struct {
	BytecodeRegister destReg;
	uint8_t value;
} BytecodeInstructionMiscSet8Info;

typedef struct {
	BytecodeRegister destReg;
	uint16_t value;
} BytecodeInstructionMiscSet16Info;

typedef struct {
	BytecodeRegister reg;
	BytecodeWord addr;
} BytecodeInstructionMiscAbsInfo;

typedef struct {
	BytecodeInstructionMiscType type;
	union {
		BytecodeInstructionMiscSet8Info set8;
		BytecodeInstructionMiscSet16Info set16;
		BytecodeInstructionMiscAbsInfo abs; // for the Load8Abs, Load16Abs, Store8Abs and Store16Abs types
		int16_t callRelOffset; // for CallRel, relative to the address of the next instruction
		struct {
			BytecodeRegister reg;
			uint8_t bit;
			int8_t offset; // relative to the address of the next instruction
		} branch; // for BranchBitClear
		uint16_t syscallId; // for SyscallId
		struct {
			BytecodeRegister destReg, addrReg;
			int8_t offset;
			bool step;
		} load8Offset; // for Load8Offset
	} d;
} BytecodeInstructionMiscInfo;

typedef struct {
	BytecodeInstructionType type;
	union {
		BytecodeInstructionMemoryInfo memory;
		BytecodeInstructionAluInfo alu;
		BytecodeInstructionMiscInfo misc;
	} d;
} BytecodeInstructionInfo;

BytecodeInstructionLength bytecodeInstructionParseLength(BytecodeInstruction3Byte instruction); // Returns instruction's length by looking at the upper bits (without fully verifying the instruction is valid)
void bytecodeInstructionParse(BytecodeInstructionInfo *info, BytecodeInstruction3Byte instruction);

BytecodeInstruction1Byte bytecodeInstructionCreateMemory(BytecodeInstructionMemoryType type, BytecodeRegister destReg, BytecodeRegister srcReg); // for Xchg8 the addr is put in destReg, then the src/dest reg is put into srcReg
BytecodeInstruction1Byte bytecodeInstructionCreateMemorySet4(BytecodeRegister destReg, uint8_t value); // destReg<4, value<16
BytecodeInstruction2Byte bytecodeInstructionCreateAlu(BytecodeInstructionAluType type, BytecodeRegister destReg, BytecodeRegister opAReg, BytecodeRegister opBReg);
BytecodeInstruction2Byte bytecodeInstructionCreateAluIncDecValue(BytecodeInstructionAluType type, BytecodeRegister destReg, uint8_t incDecValue);
BytecodeInstruction1Byte bytecodeInstructionCreateMiscNop(void);
BytecodeInstruction1Byte bytecodeInstructionCreateMiscSyscall(void);
BytecodeInstruction1Byte bytecodeInstructionCreateMiscClearInstructionCache(void);
BytecodeInstruction1Byte bytecodeInstructionCreateMiscIllegal(void);
BytecodeInstruction1Byte bytecodeInstructionCreateMiscDebug(void);
BytecodeInstruction2Byte bytecodeInstructionCreateMiscSet8(BytecodeRegister destReg, uint8_t value);
void bytecodeInstructionCreateMiscSet16(BytecodeInstruction3Byte instruction, BytecodeRegister destReg, uint16_t value);
bool bytecodeInstructionAluTypeHasImmediateForm(BytecodeInstructionAluType type); // add, sub, mul, div, xor, or, and, cmp, cmps, shl, shr and skipcmp
void bytecodeInstructionCreateAluImmediate(BytecodeInstruction3Byte instruction, BytecodeInstructionAluType type, BytecodeRegister destReg, BytecodeRegister opAReg, uint8_t value); // dest=opA OP value, type must have an immediate form
void bytecodeInstructionCreateMiscLoad8Offset(BytecodeInstruction3Byte instruction, BytecodeRegister destReg, BytecodeRegister addrReg, int8_t offset, bool step); // offset BytecodeLoad8OffsetMin to BytecodeLoad8OffsetMax
void bytecodeInstructionCreateMiscBranchBitClear(BytecodeInstruction3Byte instruction, BytecodeRegister reg, uint8_t bit, int8_t offset); // bit<8
void bytecodeInstructionCreateMiscSyscallId(BytecodeInstruction3Byte instruction, uint16_t id); // id<=BytecodeSyscallIdMax14
void bytecodeInstructionCreateMiscCallRel(BytecodeInstruction3Byte instruction, int16_t offset); // offset (from the next instruction) must be in BytecodeCallRelOffsetMin to BytecodeCallRelOffsetMax
void bytecodeInstructionCreateMiscAbs(BytecodeInstruction3Byte instruction, BytecodeInstructionMiscType type, BytecodeRegister reg, BytecodeWord addr); // type is one of the Abs types, addr must be in BytecodeMemoryRamAddr to BytecodeAbsAddrMax

// Generic set instruction, converting to either set4, set8 or set16 as required.
BytecodeInstructionLength bytecodeInstructionCreateSet(BytecodeInstruction3Byte instruction, BytecodeRegister destReg, uint16_t value); // returns length of instruction chosen

#endif
