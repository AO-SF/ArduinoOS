#include <assert.h>

#include "bytecode.h"

#ifndef ARDUINO
const char *byteCodeInstructionAluCmpBitStrings[BytecodeInstructionAluCmpBitNB]={
	[BytecodeInstructionAluCmpBitEqual]="Equal",
	[BytecodeInstructionAluCmpBitEqualZero]="EqualZero",
	[BytecodeInstructionAluCmpBitNotEqual]="NotEqual",
	[BytecodeInstructionAluCmpBitNotEqualZero]="NotEqualZero",
	[BytecodeInstructionAluCmpBitLessThan]="LessThan",
	[BytecodeInstructionAluCmpBitLessEqual]="LessEqual",
	[BytecodeInstructionAluCmpBitGreaterThan]="GreaterThan",
	[BytecodeInstructionAluCmpBitGreaterEqual]="GreaterEqual",
};

const char *bytecodeInstructionSkipCmpCondStrings[BytecodeInstructionSkipCmpCondNB]={
	[BytecodeInstructionSkipCmpCondEqual]="eq",
	[BytecodeInstructionSkipCmpCondNotEqual]="neq",
	[BytecodeInstructionSkipCmpCondLessThan]="lt",
	[BytecodeInstructionSkipCmpCondLessEqual]="le",
	[BytecodeInstructionSkipCmpCondGreaterThan]="gt",
	[BytecodeInstructionSkipCmpCondGreaterEqual]="ge",
	[BytecodeInstructionSkipCmpCondLessThanSigned]="lts",
	[BytecodeInstructionSkipCmpCondGreaterEqualSigned]="ges",
};
#endif

BytecodeInstructionLength bytecodeInstructionParseLength(BytecodeInstruction3Byte instruction) {
	// Note: procman.c has an inlined copy of this (procManInstructionLength)
	if (instruction[0]<0xC8)
		return BytecodeInstructionLength1Byte;
	else if (instruction[0]<0xD0)
		return BytecodeInstructionLength3Byte; // ALU immediate and absolute load/store
	else if ((instruction[0]>>3)!=0x1B)
		return BytecodeInstructionLength2Byte;
	else
		return BytecodeInstructionLength3Byte;
}

void bytecodeInstructionParse(BytecodeInstructionInfo *info, BytecodeInstruction3Byte instruction) {
	// Parse instruction
	uint8_t upperTwoBits=(instruction[0]>>6);
	if (upperTwoBits!=0x3) {
		// If first two bits are not both 1 then we are dealing with a memory-type instruction.
		info->type=BytecodeInstructionTypeMemory;
		info->d.memory.type=upperTwoBits;
		if (info->d.memory.type==BytecodeInstructionMemoryTypeSet4) {
			info->d.memory.destReg=((instruction[0]>>4)&0x3);
			info->d.memory.set4Value=(instruction[0]&0xF);
		} else {
			info->d.memory.destReg=((instruction[0]>>3)&0x7);
			info->d.memory.srcReg=(instruction[0]&0x7);
		}
	} else if (instruction[0] & 0x20) {
		// Otherwise if the 3rd bit is also 1 then this is an ALU instruction
		uint16_t upper16=(((uint16_t)instruction[0])<<8)|instruction[1];
		info->type=BytecodeInstructionTypeAlu;
		info->d.alu.type=((upper16>>9)&0xF);
		info->d.alu.destReg=((upper16>>6)&0x7);
		info->d.alu.opAReg=((upper16>>3)&0x7);
		info->d.alu.opBReg=(upper16&0x7);
		info->d.alu.incDecValue=(upper16&63)+1;
		info->d.alu.immediate=false;
		info->d.alu.immediateValue=0;
	} else if ((instruction[0]>>3)==0x19) {
		// 3 byte ALU immediate (110010tt.ttdddaaa.vvvvvvvv) or absolute load/store (110011oo.rrraaaaa.aaaaaaaa) instruction
		if (!(instruction[0] & 0x4)) {
			BytecodeInstructionAluType type=(((instruction[0]&3)<<2)|(instruction[1]>>6));
			if (type==0) {
				// Relative call (110010 00.00oooooo.oooooooo, signed 14 bit offset) - uses the slot of inc, which has no immediate form
				info->type=BytecodeInstructionTypeMisc;
				info->d.misc.type=BytecodeInstructionMiscTypeCallRel;
				uint16_t raw=((((uint16_t)(instruction[1]&0x3F))<<8)|instruction[2]);
				info->d.misc.d.callRelOffset=(raw & 0x2000 ? (int16_t)(raw|0xC000) : (int16_t)raw);
			} else if (type==1) {
				// Branch if bit clear (110010 00.01rrrbbb.oooooooo) - uses the slot of dec, which has no immediate form
				info->type=BytecodeInstructionTypeMisc;
				info->d.misc.type=BytecodeInstructionMiscTypeBranchBitClear;
				info->d.misc.d.branch.reg=((instruction[1]>>3)&7);
				info->d.misc.d.branch.bit=(instruction[1]&7);
				info->d.misc.d.branch.offset=(int8_t)instruction[2];
			} else if (type==12) {
				// Syscall with id (110010 11.00iiiiii.iiiiiiii) - uses the slot of skip, which has no immediate form
				info->type=BytecodeInstructionTypeMisc;
				info->d.misc.type=BytecodeInstructionMiscTypeSyscallId;
				info->d.misc.d.syscallId=((((uint16_t)(instruction[1]&0x3F))<<8)|instruction[2]);
			} else if (type==13) {
				// Load8 with an offset (110010 11.01dddaaa.sooooooo, s=step, signed 7 bit offset) - uses the slot of extra, which has no immediate form
				info->type=BytecodeInstructionTypeMisc;
				info->d.misc.type=BytecodeInstructionMiscTypeLoad8Offset;
				info->d.misc.d.load8Offset.destReg=((instruction[1]>>3)&7);
				info->d.misc.d.load8Offset.addrReg=(instruction[1]&7);
				info->d.misc.d.load8Offset.offset=((int8_t)(instruction[2]<<1))>>1;
				info->d.misc.d.load8Offset.step=((instruction[2]&0x80)!=0);
			} else if (bytecodeInstructionAluTypeHasImmediateForm(type)) {
				info->type=BytecodeInstructionTypeAlu;
				info->d.alu.type=type;
				info->d.alu.destReg=((instruction[1]>>3)&0x7);
				info->d.alu.opAReg=(instruction[1]&0x7);
				info->d.alu.opBReg=0;
				info->d.alu.incDecValue=0;
				info->d.alu.immediate=true;
				info->d.alu.immediateValue=instruction[2];
			} else {
				info->type=BytecodeInstructionTypeMisc;
				info->d.misc.type=BytecodeInstructionMiscTypeIllegal;
			}
		} else {
			info->type=BytecodeInstructionTypeMisc;
			info->d.misc.type=BytecodeInstructionMiscTypeLoad8Abs+(instruction[0]&0x3);
			info->d.misc.d.abs.reg=(instruction[1]>>5);
			info->d.misc.d.abs.addr=BytecodeMemoryRamAddr+((((uint16_t)(instruction[1]&0x1F))<<8)|instruction[2]);
		}
	} else {
		// Otherwise this is a misc instruction.
		info->type=BytecodeInstructionTypeMisc;
		if (instruction[0] & 0x10) {
			// If the 4th bit is a 1 we have a set8/16 instruction
			if (instruction[0] & 0x8) {
				info->d.misc.type=BytecodeInstructionMiscTypeSet16;
				info->d.misc.d.set16.destReg=(instruction[0]&0x7);
				info->d.misc.d.set16.value=((uint16_t)(instruction[1])<<8)|instruction[2];
			} else {
				info->d.misc.type=BytecodeInstructionMiscTypeSet8;
				info->d.misc.d.set8.destReg=(instruction[0]&0x7);
				info->d.misc.d.set8.value=instruction[1];
			}
		} else {
			// Otherwise we have a short misc instruction (0xC5-0xC7 are unused)
			uint8_t n=(instruction[0] & 0xF);
			info->d.misc.type=(n<=BytecodeInstructionMiscTypeDebug ? BytecodeInstructionMiscTypeNop+n : BytecodeInstructionMiscTypeIllegal);
		}
	}
}

BytecodeInstruction1Byte bytecodeInstructionCreateMemory(BytecodeInstructionMemoryType type, BytecodeRegister destReg, BytecodeRegister srcReg) {
	return ((((uint8_t)type)<<6) | (destReg<<3) | srcReg);
}

BytecodeInstruction1Byte bytecodeInstructionCreateMemorySet4(BytecodeRegister destReg, uint8_t value) {
	assert(destReg<4);
	assert(value<16);

	return ((((uint8_t)BytecodeInstructionMemoryTypeSet4)<<6) | (destReg<<4) | value);
}

BytecodeInstruction2Byte bytecodeInstructionCreateAlu(BytecodeInstructionAluType type, BytecodeRegister destReg, BytecodeRegister opAReg, BytecodeRegister opBReg) {
	assert(destReg<BytecodeRegisterNB);
	assert(opAReg<BytecodeRegisterNB);
	assert(opBReg<BytecodeRegisterNB);

	uint8_t upper=(((uint8_t)0xE0)|(((uint8_t)type)<<1)|(((uint8_t)destReg)>>2));
	uint8_t lower=(((((uint8_t)destReg)&3)<<6)|(((uint8_t)opAReg)<<3)|opBReg);

	return (((uint16_t)upper)<<8)|lower;
}

BytecodeInstruction2Byte bytecodeInstructionCreateAluIncDecValue(BytecodeInstructionAluType type, BytecodeRegister destReg, uint8_t incDecValue) {
	assert(type==BytecodeInstructionAluTypeInc || type==BytecodeInstructionAluTypeDec);
	assert(incDecValue>0 && incDecValue<=64);

	BytecodeRegister opAReg=(incDecValue-1)>>3;
	BytecodeRegister opBReg=(incDecValue-1)&7;

	return bytecodeInstructionCreateAlu(type, destReg, opAReg, opBReg);
}

BytecodeInstruction1Byte bytecodeInstructionCreateMiscNop(void) {
	return 0xC0;
}

BytecodeInstruction1Byte bytecodeInstructionCreateMiscSyscall(void) {
	return 0xC1;
}

BytecodeInstruction1Byte bytecodeInstructionCreateMiscClearInstructionCache(void) {
	return 0xC2;
}

BytecodeInstruction1Byte bytecodeInstructionCreateMiscIllegal(void) {
	return 0xC3;
}

BytecodeInstruction1Byte bytecodeInstructionCreateMiscDebug(void) {
	return 0xC4;
}

BytecodeInstruction2Byte bytecodeInstructionCreateMiscSet8(BytecodeRegister destReg, uint8_t value) {
	return (((uint16_t)(0xD0|destReg))<<8)|value;
}

void bytecodeInstructionCreateMiscBranchBitClear(BytecodeInstruction3Byte instruction, BytecodeRegister reg, uint8_t bit, int8_t offset) {
	assert(reg<BytecodeRegisterNB);
	assert(bit<8);

	instruction[0]=0xC8;
	instruction[1]=(0x40|(reg<<3)|bit);
	instruction[2]=(uint8_t)offset;
}

void bytecodeInstructionCreateMiscLoad8Offset(BytecodeInstruction3Byte instruction, BytecodeRegister destReg, BytecodeRegister addrReg, int8_t offset, bool step) {
	assert(destReg<BytecodeRegisterNB && addrReg<BytecodeRegisterNB);
	assert(offset>=BytecodeLoad8OffsetMin && offset<=BytecodeLoad8OffsetMax);

	instruction[0]=0xCB;
	instruction[1]=(0x40|(destReg<<3)|addrReg);
	instruction[2]=((((uint8_t)offset)&0x7F)|(step ? 0x80 : 0));
}

void bytecodeInstructionCreateMiscSyscallId(BytecodeInstruction3Byte instruction, uint16_t id) {
	assert(id<=BytecodeSyscallIdMax14);

	instruction[0]=0xCB;
	instruction[1]=(id>>8);
	instruction[2]=(id&0xFF);
}

void bytecodeInstructionCreateMiscCallRel(BytecodeInstruction3Byte instruction, int16_t offset) {
	assert(offset>=BytecodeCallRelOffsetMin && offset<=BytecodeCallRelOffsetMax);

	uint16_t raw=(((uint16_t)offset)&0x3FFF);
	instruction[0]=0xC8;
	instruction[1]=(raw>>8);
	instruction[2]=(raw&0xFF);
}

void bytecodeInstructionCreateMiscSet16(BytecodeInstruction3Byte instruction, BytecodeRegister destReg, uint16_t value) {
	instruction[0]=(0xD8|destReg);
	instruction[1]=(value>>8);
	instruction[2]=(value&0xFF);
}

bool bytecodeInstructionAluTypeHasImmediateForm(BytecodeInstructionAluType type) {
	switch(type) {
		case BytecodeInstructionAluTypeAdd:
		case BytecodeInstructionAluTypeSub:
		case BytecodeInstructionAluTypeMul:
		case BytecodeInstructionAluTypeDiv:
		case BytecodeInstructionAluTypeXor:
		case BytecodeInstructionAluTypeOr:
		case BytecodeInstructionAluTypeAnd:
		case BytecodeInstructionAluTypeCmp:
		case BytecodeInstructionAluTypeCmpSigned:
		case BytecodeInstructionAluTypeShiftLeft:
		case BytecodeInstructionAluTypeShiftRight:
		case BytecodeInstructionAluTypeSkipCmp:
			return true;
		default:
			return false;
	}
}

void bytecodeInstructionCreateAluImmediate(BytecodeInstruction3Byte instruction, BytecodeInstructionAluType type, BytecodeRegister destReg, BytecodeRegister opAReg, uint8_t value) {
	assert(bytecodeInstructionAluTypeHasImmediateForm(type));
	assert(destReg<BytecodeRegisterNB);
	assert(opAReg<BytecodeRegisterNB);

	instruction[0]=(0xC8|(((uint8_t)type)>>2));
	instruction[1]=(((((uint8_t)type)&3)<<6)|(destReg<<3)|opAReg);
	instruction[2]=value;
}

void bytecodeInstructionCreateMiscAbs(BytecodeInstruction3Byte instruction, BytecodeInstructionMiscType type, BytecodeRegister reg, BytecodeWord addr) {
	assert(type>=BytecodeInstructionMiscTypeLoad8Abs && type<=BytecodeInstructionMiscTypeStore16Abs);
	assert(reg<BytecodeRegisterNB);
	assert(addr>=BytecodeMemoryRamAddr && addr<=BytecodeAbsAddrMax);

	uint16_t offset=addr-BytecodeMemoryRamAddr;
	instruction[0]=(0xCC|(type-BytecodeInstructionMiscTypeLoad8Abs));
	instruction[1]=((reg<<5)|(offset>>8));
	instruction[2]=(offset&0xFF);
}

BytecodeInstructionLength bytecodeInstructionCreateSet(BytecodeInstruction3Byte instruction, BytecodeRegister destReg, uint16_t value) {
	if (value<16 && destReg<4) {
		instruction[0]=bytecodeInstructionCreateMemorySet4(destReg, value);
		return BytecodeInstructionLength1Byte;
	} else if (value<256) {
		BytecodeInstruction2Byte op=bytecodeInstructionCreateMiscSet8(destReg, value);
		instruction[0]=(op>>8);
		instruction[1]=(op&0xFF);
		return BytecodeInstructionLength2Byte;
	} else {
		bytecodeInstructionCreateMiscSet16(instruction, destReg, value);
		return BytecodeInstructionLength3Byte;
	}
}
