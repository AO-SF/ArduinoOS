#include <assert.h>
#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "bytecode.h"
#include "util.h"

#define AssemblerLinesMax 65536

typedef struct {
	BytecodeInstructionAluType type;
	const char *str;
	unsigned ops;
	unsigned skipBit;
	unsigned incDecValue;
	BytecodeInstructionAluExtraType extraType;
} AssemblerInstructionAluData;

#define AssemblerSkipBitCmpOnly 0xFF // skipBit for names which only have the compare-and-skip form (e.g. skiplts)

// Compare-and-skip ('skipXX rA rB' or 'skipXX rA constant' - skip the next instruction if rA XX rB). Signed greater than and less equal have no
// encoding of their own, so are made by swapping the registers, or for a constant by using the other condition with the constant plus one.
typedef struct {
	const char *str;
	BytecodeInstructionSkipCmpCond regCond, immCond;
	bool regSwap; // swap operands for the register form
	uint8_t immAdd; // add to the constant for the immediate form
} AssemblerSkipCmpData;

const AssemblerSkipCmpData assemblerSkipCmpData[]={
	{.str="skipeq", .regCond=BytecodeInstructionSkipCmpCondEqual, .immCond=BytecodeInstructionSkipCmpCondEqual},
	{.str="skipneq", .regCond=BytecodeInstructionSkipCmpCondNotEqual, .immCond=BytecodeInstructionSkipCmpCondNotEqual},
	{.str="skiplt", .regCond=BytecodeInstructionSkipCmpCondLessThan, .immCond=BytecodeInstructionSkipCmpCondLessThan},
	{.str="skiple", .regCond=BytecodeInstructionSkipCmpCondLessEqual, .immCond=BytecodeInstructionSkipCmpCondLessEqual},
	{.str="skipgt", .regCond=BytecodeInstructionSkipCmpCondGreaterThan, .immCond=BytecodeInstructionSkipCmpCondGreaterThan},
	{.str="skipge", .regCond=BytecodeInstructionSkipCmpCondGreaterEqual, .immCond=BytecodeInstructionSkipCmpCondGreaterEqual},
	{.str="skiplts", .regCond=BytecodeInstructionSkipCmpCondLessThanSigned, .immCond=BytecodeInstructionSkipCmpCondLessThanSigned},
	{.str="skipges", .regCond=BytecodeInstructionSkipCmpCondGreaterEqualSigned, .immCond=BytecodeInstructionSkipCmpCondGreaterEqualSigned},
	{.str="skipgts", .regCond=BytecodeInstructionSkipCmpCondLessThanSigned, .regSwap=true, .immCond=BytecodeInstructionSkipCmpCondGreaterEqualSigned, .immAdd=1},
	{.str="skiples", .regCond=BytecodeInstructionSkipCmpCondGreaterEqualSigned, .regSwap=true, .immCond=BytecodeInstructionSkipCmpCondLessThanSigned, .immAdd=1},
};

const AssemblerInstructionAluData assemblerInstructionAluData[]={
	{.type=BytecodeInstructionAluTypeInc, .str="inc", .ops=0, .incDecValue=1},
	{.type=BytecodeInstructionAluTypeInc, .str="inc1", .ops=0, .incDecValue=1},
	{.type=BytecodeInstructionAluTypeInc, .str="inc2", .ops=0, .incDecValue=2},
	{.type=BytecodeInstructionAluTypeInc, .str="inc3", .ops=0, .incDecValue=3},
	{.type=BytecodeInstructionAluTypeInc, .str="inc4", .ops=0, .incDecValue=4},
	{.type=BytecodeInstructionAluTypeInc, .str="inc5", .ops=0, .incDecValue=5},
	{.type=BytecodeInstructionAluTypeInc, .str="inc6", .ops=0, .incDecValue=6},
	{.type=BytecodeInstructionAluTypeInc, .str="inc7", .ops=0, .incDecValue=7},
	{.type=BytecodeInstructionAluTypeInc, .str="inc8", .ops=0, .incDecValue=8},
	{.type=BytecodeInstructionAluTypeInc, .str="inc9", .ops=0, .incDecValue=9},
	{.type=BytecodeInstructionAluTypeInc, .str="inc10", .ops=0, .incDecValue=10},
	{.type=BytecodeInstructionAluTypeInc, .str="inc11", .ops=0, .incDecValue=11},
	{.type=BytecodeInstructionAluTypeInc, .str="inc12", .ops=0, .incDecValue=12},
	{.type=BytecodeInstructionAluTypeInc, .str="inc13", .ops=0, .incDecValue=13},
	{.type=BytecodeInstructionAluTypeInc, .str="inc14", .ops=0, .incDecValue=14},
	{.type=BytecodeInstructionAluTypeInc, .str="inc15", .ops=0, .incDecValue=15},
	{.type=BytecodeInstructionAluTypeInc, .str="inc16", .ops=0, .incDecValue=16},
	{.type=BytecodeInstructionAluTypeInc, .str="inc17", .ops=0, .incDecValue=17},
	{.type=BytecodeInstructionAluTypeInc, .str="inc18", .ops=0, .incDecValue=18},
	{.type=BytecodeInstructionAluTypeInc, .str="inc19", .ops=0, .incDecValue=19},
	{.type=BytecodeInstructionAluTypeInc, .str="inc20", .ops=0, .incDecValue=20},
	{.type=BytecodeInstructionAluTypeInc, .str="inc21", .ops=0, .incDecValue=21},
	{.type=BytecodeInstructionAluTypeInc, .str="inc22", .ops=0, .incDecValue=22},
	{.type=BytecodeInstructionAluTypeInc, .str="inc23", .ops=0, .incDecValue=23},
	{.type=BytecodeInstructionAluTypeInc, .str="inc24", .ops=0, .incDecValue=24},
	{.type=BytecodeInstructionAluTypeInc, .str="inc25", .ops=0, .incDecValue=25},
	{.type=BytecodeInstructionAluTypeInc, .str="inc26", .ops=0, .incDecValue=26},
	{.type=BytecodeInstructionAluTypeInc, .str="inc27", .ops=0, .incDecValue=27},
	{.type=BytecodeInstructionAluTypeInc, .str="inc28", .ops=0, .incDecValue=28},
	{.type=BytecodeInstructionAluTypeInc, .str="inc29", .ops=0, .incDecValue=29},
	{.type=BytecodeInstructionAluTypeInc, .str="inc30", .ops=0, .incDecValue=30},
	{.type=BytecodeInstructionAluTypeInc, .str="inc31", .ops=0, .incDecValue=31},
	{.type=BytecodeInstructionAluTypeInc, .str="inc32", .ops=0, .incDecValue=32},
	{.type=BytecodeInstructionAluTypeInc, .str="inc33", .ops=0, .incDecValue=33},
	{.type=BytecodeInstructionAluTypeInc, .str="inc34", .ops=0, .incDecValue=34},
	{.type=BytecodeInstructionAluTypeInc, .str="inc35", .ops=0, .incDecValue=35},
	{.type=BytecodeInstructionAluTypeInc, .str="inc36", .ops=0, .incDecValue=36},
	{.type=BytecodeInstructionAluTypeInc, .str="inc37", .ops=0, .incDecValue=37},
	{.type=BytecodeInstructionAluTypeInc, .str="inc38", .ops=0, .incDecValue=38},
	{.type=BytecodeInstructionAluTypeInc, .str="inc39", .ops=0, .incDecValue=39},
	{.type=BytecodeInstructionAluTypeInc, .str="inc40", .ops=0, .incDecValue=40},
	{.type=BytecodeInstructionAluTypeInc, .str="inc41", .ops=0, .incDecValue=41},
	{.type=BytecodeInstructionAluTypeInc, .str="inc42", .ops=0, .incDecValue=42},
	{.type=BytecodeInstructionAluTypeInc, .str="inc43", .ops=0, .incDecValue=43},
	{.type=BytecodeInstructionAluTypeInc, .str="inc44", .ops=0, .incDecValue=44},
	{.type=BytecodeInstructionAluTypeInc, .str="inc45", .ops=0, .incDecValue=45},
	{.type=BytecodeInstructionAluTypeInc, .str="inc46", .ops=0, .incDecValue=46},
	{.type=BytecodeInstructionAluTypeInc, .str="inc47", .ops=0, .incDecValue=47},
	{.type=BytecodeInstructionAluTypeInc, .str="inc48", .ops=0, .incDecValue=48},
	{.type=BytecodeInstructionAluTypeInc, .str="inc49", .ops=0, .incDecValue=49},
	{.type=BytecodeInstructionAluTypeInc, .str="inc50", .ops=0, .incDecValue=50},
	{.type=BytecodeInstructionAluTypeInc, .str="inc51", .ops=0, .incDecValue=51},
	{.type=BytecodeInstructionAluTypeInc, .str="inc52", .ops=0, .incDecValue=52},
	{.type=BytecodeInstructionAluTypeInc, .str="inc53", .ops=0, .incDecValue=53},
	{.type=BytecodeInstructionAluTypeInc, .str="inc54", .ops=0, .incDecValue=54},
	{.type=BytecodeInstructionAluTypeInc, .str="inc55", .ops=0, .incDecValue=55},
	{.type=BytecodeInstructionAluTypeInc, .str="inc56", .ops=0, .incDecValue=56},
	{.type=BytecodeInstructionAluTypeInc, .str="inc57", .ops=0, .incDecValue=57},
	{.type=BytecodeInstructionAluTypeInc, .str="inc58", .ops=0, .incDecValue=58},
	{.type=BytecodeInstructionAluTypeInc, .str="inc59", .ops=0, .incDecValue=59},
	{.type=BytecodeInstructionAluTypeInc, .str="inc60", .ops=0, .incDecValue=60},
	{.type=BytecodeInstructionAluTypeInc, .str="inc61", .ops=0, .incDecValue=61},
	{.type=BytecodeInstructionAluTypeInc, .str="inc62", .ops=0, .incDecValue=62},
	{.type=BytecodeInstructionAluTypeInc, .str="inc63", .ops=0, .incDecValue=63},
	{.type=BytecodeInstructionAluTypeInc, .str="inc64", .ops=0, .incDecValue=64},
	{.type=BytecodeInstructionAluTypeDec, .str="dec", .ops=0, .incDecValue=1},
	{.type=BytecodeInstructionAluTypeDec, .str="dec1", .ops=0, .incDecValue=1},
	{.type=BytecodeInstructionAluTypeDec, .str="dec2", .ops=0, .incDecValue=2},
	{.type=BytecodeInstructionAluTypeDec, .str="dec3", .ops=0, .incDecValue=3},
	{.type=BytecodeInstructionAluTypeDec, .str="dec4", .ops=0, .incDecValue=4},
	{.type=BytecodeInstructionAluTypeDec, .str="dec5", .ops=0, .incDecValue=5},
	{.type=BytecodeInstructionAluTypeDec, .str="dec6", .ops=0, .incDecValue=6},
	{.type=BytecodeInstructionAluTypeDec, .str="dec7", .ops=0, .incDecValue=7},
	{.type=BytecodeInstructionAluTypeDec, .str="dec8", .ops=0, .incDecValue=8},
	{.type=BytecodeInstructionAluTypeDec, .str="dec9", .ops=0, .incDecValue=9},
	{.type=BytecodeInstructionAluTypeDec, .str="dec10", .ops=0, .incDecValue=10},
	{.type=BytecodeInstructionAluTypeDec, .str="dec11", .ops=0, .incDecValue=11},
	{.type=BytecodeInstructionAluTypeDec, .str="dec12", .ops=0, .incDecValue=12},
	{.type=BytecodeInstructionAluTypeDec, .str="dec13", .ops=0, .incDecValue=13},
	{.type=BytecodeInstructionAluTypeDec, .str="dec14", .ops=0, .incDecValue=14},
	{.type=BytecodeInstructionAluTypeDec, .str="dec15", .ops=0, .incDecValue=15},
	{.type=BytecodeInstructionAluTypeDec, .str="dec16", .ops=0, .incDecValue=16},
	{.type=BytecodeInstructionAluTypeDec, .str="dec17", .ops=0, .incDecValue=17},
	{.type=BytecodeInstructionAluTypeDec, .str="dec18", .ops=0, .incDecValue=18},
	{.type=BytecodeInstructionAluTypeDec, .str="dec19", .ops=0, .incDecValue=19},
	{.type=BytecodeInstructionAluTypeDec, .str="dec20", .ops=0, .incDecValue=20},
	{.type=BytecodeInstructionAluTypeDec, .str="dec21", .ops=0, .incDecValue=21},
	{.type=BytecodeInstructionAluTypeDec, .str="dec22", .ops=0, .incDecValue=22},
	{.type=BytecodeInstructionAluTypeDec, .str="dec23", .ops=0, .incDecValue=23},
	{.type=BytecodeInstructionAluTypeDec, .str="dec24", .ops=0, .incDecValue=24},
	{.type=BytecodeInstructionAluTypeDec, .str="dec25", .ops=0, .incDecValue=25},
	{.type=BytecodeInstructionAluTypeDec, .str="dec26", .ops=0, .incDecValue=26},
	{.type=BytecodeInstructionAluTypeDec, .str="dec27", .ops=0, .incDecValue=27},
	{.type=BytecodeInstructionAluTypeDec, .str="dec28", .ops=0, .incDecValue=28},
	{.type=BytecodeInstructionAluTypeDec, .str="dec29", .ops=0, .incDecValue=29},
	{.type=BytecodeInstructionAluTypeDec, .str="dec30", .ops=0, .incDecValue=30},
	{.type=BytecodeInstructionAluTypeDec, .str="dec31", .ops=0, .incDecValue=31},
	{.type=BytecodeInstructionAluTypeDec, .str="dec32", .ops=0, .incDecValue=32},
	{.type=BytecodeInstructionAluTypeDec, .str="dec33", .ops=0, .incDecValue=33},
	{.type=BytecodeInstructionAluTypeDec, .str="dec34", .ops=0, .incDecValue=34},
	{.type=BytecodeInstructionAluTypeDec, .str="dec35", .ops=0, .incDecValue=35},
	{.type=BytecodeInstructionAluTypeDec, .str="dec36", .ops=0, .incDecValue=36},
	{.type=BytecodeInstructionAluTypeDec, .str="dec37", .ops=0, .incDecValue=37},
	{.type=BytecodeInstructionAluTypeDec, .str="dec38", .ops=0, .incDecValue=38},
	{.type=BytecodeInstructionAluTypeDec, .str="dec39", .ops=0, .incDecValue=39},
	{.type=BytecodeInstructionAluTypeDec, .str="dec40", .ops=0, .incDecValue=40},
	{.type=BytecodeInstructionAluTypeDec, .str="dec41", .ops=0, .incDecValue=41},
	{.type=BytecodeInstructionAluTypeDec, .str="dec42", .ops=0, .incDecValue=42},
	{.type=BytecodeInstructionAluTypeDec, .str="dec43", .ops=0, .incDecValue=43},
	{.type=BytecodeInstructionAluTypeDec, .str="dec44", .ops=0, .incDecValue=44},
	{.type=BytecodeInstructionAluTypeDec, .str="dec45", .ops=0, .incDecValue=45},
	{.type=BytecodeInstructionAluTypeDec, .str="dec46", .ops=0, .incDecValue=46},
	{.type=BytecodeInstructionAluTypeDec, .str="dec47", .ops=0, .incDecValue=47},
	{.type=BytecodeInstructionAluTypeDec, .str="dec48", .ops=0, .incDecValue=48},
	{.type=BytecodeInstructionAluTypeDec, .str="dec49", .ops=0, .incDecValue=49},
	{.type=BytecodeInstructionAluTypeDec, .str="dec50", .ops=0, .incDecValue=50},
	{.type=BytecodeInstructionAluTypeDec, .str="dec51", .ops=0, .incDecValue=51},
	{.type=BytecodeInstructionAluTypeDec, .str="dec52", .ops=0, .incDecValue=52},
	{.type=BytecodeInstructionAluTypeDec, .str="dec53", .ops=0, .incDecValue=53},
	{.type=BytecodeInstructionAluTypeDec, .str="dec54", .ops=0, .incDecValue=54},
	{.type=BytecodeInstructionAluTypeDec, .str="dec55", .ops=0, .incDecValue=55},
	{.type=BytecodeInstructionAluTypeDec, .str="dec56", .ops=0, .incDecValue=56},
	{.type=BytecodeInstructionAluTypeDec, .str="dec57", .ops=0, .incDecValue=57},
	{.type=BytecodeInstructionAluTypeDec, .str="dec58", .ops=0, .incDecValue=58},
	{.type=BytecodeInstructionAluTypeDec, .str="dec59", .ops=0, .incDecValue=59},
	{.type=BytecodeInstructionAluTypeDec, .str="dec60", .ops=0, .incDecValue=60},
	{.type=BytecodeInstructionAluTypeDec, .str="dec61", .ops=0, .incDecValue=61},
	{.type=BytecodeInstructionAluTypeDec, .str="dec62", .ops=0, .incDecValue=62},
	{.type=BytecodeInstructionAluTypeDec, .str="dec63", .ops=0, .incDecValue=63},
	{.type=BytecodeInstructionAluTypeDec, .str="dec64", .ops=0, .incDecValue=64},
	{.type=BytecodeInstructionAluTypeAdd, .str="add", .ops=2},
	{.type=BytecodeInstructionAluTypeSub, .str="sub", .ops=2},
	{.type=BytecodeInstructionAluTypeMul, .str="mul", .ops=2},
	{.type=BytecodeInstructionAluTypeDiv, .str="div", .ops=2},
	{.type=BytecodeInstructionAluTypeXor, .str="xor", .ops=2},
	{.type=BytecodeInstructionAluTypeOr, .str="or", .ops=2},
	{.type=BytecodeInstructionAluTypeAnd, .str="and", .ops=2},
	{.type=BytecodeInstructionAluTypeCmp, .str="cmp", .ops=2},
	{.type=BytecodeInstructionAluTypeCmpSigned, .str="cmps", .ops=2},
	{.type=BytecodeInstructionAluTypeShiftLeft, .str="shl", .ops=2},
	{.type=BytecodeInstructionAluTypeShiftRight, .str="shr", .ops=2},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipeq", .ops=0, .skipBit=BytecodeInstructionAluCmpBitEqual},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipeqz", .ops=0, .skipBit=BytecodeInstructionAluCmpBitEqualZero},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipneq", .ops=0, .skipBit=BytecodeInstructionAluCmpBitNotEqual},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipneqz", .ops=0, .skipBit=BytecodeInstructionAluCmpBitNotEqualZero},
	{.type=BytecodeInstructionAluTypeSkip, .str="skiplt", .ops=0, .skipBit=BytecodeInstructionAluCmpBitLessThan},
	{.type=BytecodeInstructionAluTypeSkip, .str="skiple", .ops=0, .skipBit=BytecodeInstructionAluCmpBitLessEqual},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipgt", .ops=0, .skipBit=BytecodeInstructionAluCmpBitGreaterThan},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipge", .ops=0, .skipBit=BytecodeInstructionAluCmpBitGreaterEqual},
	{.type=BytecodeInstructionAluTypeSkip, .str="skiplts", .ops=0, .skipBit=AssemblerSkipBitCmpOnly},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipges", .ops=0, .skipBit=AssemblerSkipBitCmpOnly},
	{.type=BytecodeInstructionAluTypeSkip, .str="skipgts", .ops=0, .skipBit=AssemblerSkipBitCmpOnly},
	{.type=BytecodeInstructionAluTypeSkip, .str="skiples", .ops=0, .skipBit=AssemblerSkipBitCmpOnly},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip0", .ops=0, .skipBit=0},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip1", .ops=0, .skipBit=1},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip2", .ops=0, .skipBit=2},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip3", .ops=0, .skipBit=3},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip4", .ops=0, .skipBit=4},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip5", .ops=0, .skipBit=5},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip6", .ops=0, .skipBit=6},
	{.type=BytecodeInstructionAluTypeSkip, .str="skip7", .ops=0, .skipBit=7},
	{.type=BytecodeInstructionAluTypeExtra, .str="not", .ops=1, .extraType=BytecodeInstructionAluExtraTypeNot},
	{.type=BytecodeInstructionAluTypeExtra, .str="store16", .ops=1, .extraType=BytecodeInstructionAluExtraTypeStore16},
	{.type=BytecodeInstructionAluTypeExtra, .str="load16", .ops=1, .extraType=BytecodeInstructionAluExtraTypeLoad16},
	{.type=BytecodeInstructionAluTypeExtra, .str="push16", .ops=0, .extraType=BytecodeInstructionAluExtraTypePush16},
	{.type=BytecodeInstructionAluTypeExtra, .str="pop16", .ops=0, .extraType=BytecodeInstructionAluExtraTypePop16},
};

typedef enum {
	AssemblerInstructionTypeAllocation,
	AssemblerInstructionTypeDefine,
	AssemblerInstructionTypeMov,
	AssemblerInstructionTypeLabel,
	AssemblerInstructionTypeSyscall,
	AssemblerInstructionTypeClearInstructionCache,
	AssemblerInstructionTypeDebug,
	AssemblerInstructionTypeAlu,
	AssemblerInstructionTypeJmp,
	AssemblerInstructionTypePush8,
	AssemblerInstructionTypePop8,
	AssemblerInstructionTypeCall,
	AssemblerInstructionTypeRet,
	AssemblerInstructionTypeStore8,
	AssemblerInstructionTypeLoad8,
	AssemblerInstructionTypeXchg8,
	AssemblerInstructionTypeClz,
	AssemblerInstructionTypeConst,
	AssemblerInstructionTypeNop,
	AssemblerInstructionTypeBranch, // a skip followed by a jmp, fused by assemblerProgramFuseInstructions
} AssemblerInstructionType;

typedef struct {
	uint16_t membSize; // 1=byte, 2=word
	const char *symbol;
	const char *lenStr;
	uint16_t len, totalSize; // these are not computed initially

	uint16_t ramOffset;
} AssemblerInstructionAllocation;

typedef struct {
	uint16_t membSize, len, totalSize; // for membSize: 1=byte, 2=word
	const char *symbol;
	uint8_t data[1024]; // TODO: this is pretty wasteful...

	uint16_t pointerLineIndex; // pointer to instruction actually containing data. set to self initially and if not pointing into another define's data
	uint16_t pointerOffset; // how far into pointed-to-data is our data?

	// Elements given as symbols (labels, other defines, allocations or constants), e.g. 'dw table labelA,labelB', which are resolved
	// once addresses are known (in assemblerProgramGenerateMachineCode).
	unsigned symbolRefCount;
	uint16_t *symbolRefIndices; // element index (not byte offset)
	char **symbolRefNames;
} AssemblerInstructionDefine;

typedef struct {
	const char *dest;
	char *src;
} AssemblerInstructionMov;

typedef struct {
	const char *symbol;
} AssemblerInstructionLabel;

typedef struct {
	BytecodeInstructionAluType type;
	const char *dest;
	const char *opA;
	const char *opB;
	uint8_t skipBit;
	uint8_t incDecValue;
	uint8_t extraType;
} AssemblerInstructionAlu;

typedef struct {
	const char *addr;
} AssemblerInstructionJmp;

typedef struct {
	const char *id; // NULL for a plain syscall, otherwise the id (from a 'mov r0 id' fused by assemblerProgramFuseInstructions)
} AssemblerInstructionSyscall;

typedef struct {
	const char *reg; // jump to label if bit skipBit of reg is clear
	uint8_t skipBit;
	const char *label;
} AssemblerInstructionBranch;

typedef struct {
	const char *src;
} AssemblerInstructionPush8;

typedef struct {
	const char *dest;
} AssemblerInstructionPop8;

typedef struct {
	const char *label;
} AssemblerInstructionCall;

typedef struct {
	const char *dest, *src;
} AssemblerInstructionStore8;

typedef struct {
	const char *dest, *src;
	const char *offset; // NULL unless 'load8 dest src offset' or 'load8step dest src offset' (src then a register)
	bool step; // load8step: src+=offset, then dest=*src
} AssemblerInstructionLoad8;

typedef struct {
	const char *addrReg, *srcDestReg;
} AssemblerInstructionXchg8;

typedef struct {
	const char *destReg, *srcReg;
} AssemblerInstructionClz;

typedef struct {
	const char *symbol;
	BytecodeWord value;
} AssemblerInstructionConst;

#define AssemblerInstructionMachineCodeMax 1024
typedef struct {
	uint16_t lineIndex;
	char *modifiedLineCopy; // so we can have fields pointing into this
	char *extraLineCopy; // as modifiedLineCopy, for a second line fused into this instruction (NULL if none)
	AssemblerInstructionType type;
	union {
		AssemblerInstructionAllocation allocation;
		AssemblerInstructionDefine define;
		AssemblerInstructionMov mov;
		AssemblerInstructionLabel label;
		AssemblerInstructionAlu alu;
		AssemblerInstructionJmp jmp;
		AssemblerInstructionSyscall syscall;
		AssemblerInstructionBranch branch;
		AssemblerInstructionPush8 push8;
		AssemblerInstructionPop8 pop8;
		AssemblerInstructionCall call;
		AssemblerInstructionStore8 store8;
		AssemblerInstructionLoad8 load8;
		AssemblerInstructionXchg8 xchg8;
		AssemblerInstructionClz clz;
		AssemblerInstructionConst constSymbol;
	} d;

	uint8_t machineCode[AssemblerInstructionMachineCodeMax]; // TODO: this is pretty wasteful...
	uint16_t machineCodeLen;
	uint16_t machineCodeOffset;
	uint8_t machineCodeInstructions;
} AssemblerInstruction;

typedef struct {
	char *file;
	unsigned lineNum;
	char *original;
	char *modified;
} AssemblerLine;

// TODO: avoid hardcoded limits
#define AssemblerIncludeDirMax 32
#define AssemblerIncludeDirLenMax 1024

typedef struct {
	AssemblerLine *lines[AssemblerLinesMax];
	size_t linesNext;

	AssemblerInstruction instructions[AssemblerLinesMax];
	size_t instructionsNext;

	uint16_t stackRamOffset;

	char includedPaths[256][1024]; // TODO: Avoid hardcoded limits (or at least check them...)
	size_t includePathsNext;

	bool noStack, noScratch;

	char assemblerIncludeDirs[AssemblerIncludeDirMax][AssemblerIncludeDirLenMax];
	size_t assemblerIncludeDirsNext;
} AssemblerProgram;

AssemblerProgram *assemblerProgramNew(void);
void assemblerProgramFree(AssemblerProgram *program);

void assemblerInsertLine(AssemblerProgram *program, AssemblerLine *line, int offset);
bool assemblerInsertLinesFromFile(AssemblerProgram *program, const char *path, int offset);
void assemblerRemoveLine(AssemblerProgram *program, int offset);

bool assemblerProgramPreprocess(AssemblerProgram *program); // strips comments, whitespace etc. returns true if any changes made
bool assemblerProgramLocateInclude(const AssemblerProgram *program, char *destPath, const char *callerPath, const char *srcPath);
bool assemblerProgramHandleNextInclude(AssemblerProgram *program, bool *change); // returns false on failure
bool assemblerProgramHandleNextOption(AssemblerProgram *program, bool *change); // returns false on failure

bool assemblerProgramParseLines(AssemblerProgram *program); // converts lines to initial instructions, returns false on error

bool assemblerProgramShiftDefines(AssemblerProgram *program); // moves defines to the end to avoid getting in the way of code, returns true if any changes made
void assemblerProgramRemoveUnused(AssemblerProgram *program); // removes code which cannot be reached and db/dw data which is never referenced (e.g. unused library functions)

void assemblerProgramFuseInstructions(AssemblerProgram *program); // fuses 'mov r0 id' + 'syscall' into a syscall with id, and 'skipXX rN' + 'jmp label' into a branch
bool assemblerProgramCalculateInitialMachineCodeLengths(AssemblerProgram *program); // returns false on failure
void assemblerProgramCalculateMachineCodeOffsets(AssemblerProgram *program);
bool assemblerProgramGenerateMachineCode(AssemblerProgram *program, bool *changeFlag); // returns false on failure. if a size reduction is found, the relevant machineCodeLen field is updated and we return immedaitely (without computing the machine code for any remaining instructions)

void assemblerProgramDebugInstructions(const AssemblerProgram *program);
bool assemblerProgramCheckSkipCmps(const AssemblerProgram *program); // checks every compare-and-skip instruction is followed by exactly one machine instruction, returns false (after printing an error) if not

bool assemblerProgramWriteMachineCode(const AssemblerProgram *program, const char *path); // returns false on failure

int assemblerGetAllocationSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found
int assemblerGetAllocationSymbolAddr(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found, otherwise result points into RAM memory

int assemblerGetDefineSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found
int assemblerGetDefineSymbolAddr(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found, otherwise result points into read-only program memory

int assemblerGetLabelSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found
int assemblerGetLabelSymbolAddr(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found, otherwise result points into read-only program memory

int assemblerGetConstSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found
int assemblerGetConstSymbolValue(const AssemblerProgram *program, const char *symbol); // Returns -1 if symbol not found, otherwise contains 16 bit value

BytecodeRegister assemblerRegisterFromStr(const char *str); // Returns BytecodeRegisterNB on failure
bool assemblerResolveValue(const AssemblerProgram *program, const char *str, int *value); // number (decimal or 0x hex), character constant, constant, or address of a label, define or allocation. Returns false if not found (only valid once addresses are known)
bool assemblerAluIsImmediate(const AssemblerInstruction *instruction); // ALU instruction whose operand B is a constant rather than a register (3 byte ALU immediate form)
bool assemblerAluIsAbs(const AssemblerInstruction *instruction); // load16/store16 instruction with an address rather than a register
bool assemblerGenerateAbs(const AssemblerProgram *program, AssemblerInstruction *instruction, const AssemblerLine *line, BytecodeInstructionMiscType type, const char *regStr, const char *addrStr); // absolute load/store, returns false on error (after printing it)

bool assemblerProgramAddIncludeDir(AssemblerProgram *program, const char *dir);

int main(int argc, char **argv) {
	bool change;
	int exitStatus=1; // set to 0 once the machine code has been written successfully

	// Create program struct
	AssemblerProgram *program=assemblerProgramNew();
	if (program==NULL)
		goto done;

	// Parse arguments
	if (argc<3) {
		printf("Usage: %s [--verbose] [-Iincludepath] inputfile outputfile\n", argv[0]);
		goto done;
	}

	bool verbose=false;
	for(int i=1; i<argc-2; ++i) {
		if (strcmp(argv[i], "--verbose")==0)
			verbose=true;
		else if (strncmp(argv[i], "-I", 2)==0) {
			char *spacePtr=strchr(argv[i]+2, ' '); // TODO: Support quotes/escape character or similar to allow spaces in names
			char newDir[AssemblerIncludeDirLenMax];
			if (spacePtr==NULL)
				strcpy(newDir, argv[i]+2);
			else {
				size_t dirLen=spacePtr-(argv[i]+2);
				strncpy(newDir, argv[i]+2, dirLen);
				newDir[dirLen]='\0';
			}
			assemblerProgramAddIncludeDir(program, newDir); // TODO: Check return
		} else
			printf("warning: unknown option '%s'\n", argv[i]);
	}
	const char *inputPath=argv[argc-2];
	const char *outputPath=argv[argc-1];

	// Read input file line-by-line
	char tempPath[1024]={0}; // TODO: better
	if (inputPath[0]!='/') {
		getcwd(tempPath, 1024);
		strcat(tempPath, "/");
	}
	strcat(tempPath, inputPath);
	pathNormalise(tempPath);
	if (!assemblerInsertLinesFromFile(program, tempPath, 0))
		goto done;

	// Preprocess (handle whitespace, includes etc)
	do {
		change=false;

		// Preprocess (strip whitespace, comments, etc)
		while(assemblerProgramPreprocess(program))
			change=true;

		// Handle an include if any
		bool includeChange=false;
		if (!assemblerProgramHandleNextInclude(program, &includeChange))
			goto done;
		change|=includeChange;

		// Handle an option if any (such as nostack or noscratch)
		bool optionChange=false;
		if (!assemblerProgramHandleNextOption(program, &optionChange))
			goto done;
		change|=optionChange;
	} while(change);

	// Prepend initial 'header' bytes/instructions.
	const char *autoFile="<auto>";
	char autoLine[64];
	uint16_t autoLineNext=0;
	AssemblerLine *assemblerLine;

	// Add a couple of lines to put magic bytes at the front of the file
	sprintf(autoLine, "%s ; magic header byte 1", BytecodeMagicByte1AsmInstructionStr);
	assemblerLine=malloc(sizeof(AssemblerLine));
	assemblerLine->lineNum=autoLineNext+1;
	assemblerLine->file=malloc(strlen(autoFile)+1);
	strcpy(assemblerLine->file, autoFile);
	assemblerLine->original=malloc(strlen(autoLine)+1);
	strcpy(assemblerLine->original, autoLine);
	assemblerLine->modified=malloc(strlen(autoLine)+1);
	strcpy(assemblerLine->modified, autoLine);
	assemblerInsertLine(program, assemblerLine, autoLineNext++);

	sprintf(autoLine, "%s ; magic header byte 2", BytecodeMagicByte2AsmInstructionStr);
	assemblerLine=malloc(sizeof(AssemblerLine));
	assemblerLine->lineNum=autoLineNext+1;
	assemblerLine->file=malloc(strlen(autoFile)+1);
	strcpy(assemblerLine->file, autoFile);
	assemblerLine->original=malloc(strlen(autoLine)+1);
	strcpy(assemblerLine->original, autoLine);
	assemblerLine->modified=malloc(strlen(autoLine)+1);
	strcpy(assemblerLine->modified, autoLine);
	assemblerInsertLine(program, assemblerLine, autoLineNext++);

	// Unless nostack set, add line to set the stack pointer (this is just reserving it for now)
	uint16_t stackSetLineIndex=0;
	if (!program->noStack) {
		sprintf(autoLine, "mov r%u 65535 ; setup stack", BytecodeRegisterSP);

		assemblerLine=malloc(sizeof(AssemblerLine));
		assemblerLine->lineNum=autoLineNext+1;
		assemblerLine->file=malloc(strlen(autoFile)+1);
		strcpy(assemblerLine->file, autoFile);
		assemblerLine->original=malloc(strlen(autoLine)+1);
		strcpy(assemblerLine->original, autoLine);
		assemblerLine->modified=malloc(strlen(autoLine)+1);
		strcpy(assemblerLine->modified, autoLine);
		*strchr(assemblerLine->modified, ';')='\0'; // comment is only for the original line (for errors and debugging)
		assemblerLine->modified[strlen(assemblerLine->modified)-1]='\0'; // (space before the comment)
		assemblerInsertLine(program, assemblerLine, autoLineNext);
		stackSetLineIndex=autoLineNext++;
	}

	// Verbose output
	if (verbose) {
		printf("Non-blank input lines:\n");
		for(unsigned i=0; i<program->linesNext; ++i) {
			AssemblerLine *assemblerLine=program->lines[i];
			if (strlen(assemblerLine->modified)>0)
				printf("	%s:%4u '%s' -> '%s'\n", assemblerLine->file, assemblerLine->lineNum, assemblerLine->original, assemblerLine->modified);
		}
	}

	// Parse lines into initial instructions
	if (!assemblerProgramParseLines(program))
		goto done;

	// Remove unused code and data (mostly library functions pulled in by require/requireend which the program never calls)
	assemblerProgramRemoveUnused(program);

	// Move defines to be after everything else
	while(assemblerProgramShiftDefines(program))
		;


	// Generate initial guess at machine code offsets for each instruction
	assemblerProgramFuseInstructions(program);
	if (!assemblerProgramCalculateInitialMachineCodeLengths(program))
		goto done;

	// Machine code generation loop
	do {
		// (re)-compute offsets for each instruction based on sum of lengths of all previous ones
		assemblerProgramCalculateMachineCodeOffsets(program);

		// compute machine code, potentially noticing size savings causing us to have to loop
		if (!assemblerProgramGenerateMachineCode(program, &change))
			goto done;

		// If any changes, loop again as we may now be able to make further changes.
	} while(change);

	// Update instruction we created earlier (if we did) to set the stack pointer register (now that we have computed offsets),
	// and then recompute machine code one last time.
	if (!program->noStack) {
		// TODO: Check for not finding
		for(unsigned i=0; i<program->instructionsNext; ++i) {
			AssemblerInstruction *instruction=&program->instructions[i];
			if (instruction->lineIndex==stackSetLineIndex) {
				// Update line to put correct ram offset in. No need to update dest or src pointers as the start of the string has not changed, and we know this is safe because the new offset cannot be longer than the one we used when allocating the line in the first place.
				sprintf(instruction->d.mov.src, "%u", program->stackRamOffset);
				break;
			}
		}
	}

	if (!assemblerProgramGenerateMachineCode(program, &change))
		goto done;
	assert(!change); // SP is always >=32kb so needs 3 byte set16 instruction regardless

	// Check each compare-and-skip is followed by a single instruction (only known now that calls have their final form)
	if (!assemblerProgramCheckSkipCmps(program))
		goto done;

	// Verbose output
	if (verbose)
		assemblerProgramDebugInstructions(program);

	// Output machine code
	if (!assemblerProgramWriteMachineCode(program, outputPath)) {
		printf("Could not write machine code to '%s'\n", outputPath);
		goto done;
	}

	// Success
	exitStatus=0;

	// Tidy up
	done:
	assemblerProgramFree(program);

	return exitStatus;
}

AssemblerProgram *assemblerProgramNew(void) {
	AssemblerProgram *program=calloc(1, sizeof(AssemblerProgram)); // (zeroed so e.g. extraLineCopy starts NULL)
	if (program==NULL) {
		printf("Could not allocate memory for program data\n");
		return NULL;
	}

	program->linesNext=0;
	program->instructionsNext=0;
	program->includePathsNext=0;
	program->noStack=false;
	program->noScratch=false;
	program->assemblerIncludeDirsNext=0;

	return program;
}

void assemblerProgramFree(AssemblerProgram *program) {
	// NULL check
	if (program==NULL)
		return;

	// Free lines
	for(unsigned i=0; i<program->linesNext; ++i) {
		AssemblerLine *assemblerLine=program->lines[i];
		free(assemblerLine->file);
		free(assemblerLine->original);
		free(assemblerLine->modified);
		free(assemblerLine);
	}

	// Free instructions
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		AssemblerInstruction *instruction=&program->instructions[i];
		free(instruction->modifiedLineCopy);
		free(instruction->extraLineCopy);
	}

	// Free struct memory
	free(program);
}

void assemblerInsertLine(AssemblerProgram *program, AssemblerLine *line, int offset) {
	assert(program!=NULL);
	assert(line!=NULL);
	assert(offset<=program->linesNext);

	memmove(program->lines+offset+1, program->lines+offset, sizeof(AssemblerLine *)*(program->linesNext-offset));
	program->lines[offset]=line;
	program->linesNext++;
}

bool assemblerInsertLinesFromFile(AssemblerProgram *program, const char *path, int offset) {
	assert(program!=NULL);
	assert(path!=NULL);

	// Open input file
	FILE *file=fopen(path, "r");
	if (file==NULL) {
		printf("Could not open input file '%s' for reading\n", path);
		return false;
	}

	// Read file line-by-line
	char *line=NULL;
	size_t lineSize=0;
	unsigned lineNum=1;
	while(getline(&line, &lineSize, file)>0) {
		// Trim trailing newline
		if (line[strlen(line)-1]=='\n')
			line[strlen(line)-1]='\0';

		// Begin creating structure to represent this line
		AssemblerLine *assemblerLine=malloc(sizeof(AssemblerLine));

		assemblerLine->lineNum=lineNum;
		assemblerLine->file=malloc(strlen(path)+1);
		strcpy(assemblerLine->file, path);
		assemblerLine->original=malloc(strlen(line)+1);
		strcpy(assemblerLine->original, line);
		assemblerLine->modified=malloc(strlen(line)+1);
		strcpy(assemblerLine->modified, line);

		assemblerInsertLine(program, assemblerLine, offset++);

		// Advance to next line
		++lineNum;
	}
	free(line);

	fclose(file);

	// Add to include paths array
	strcpy(program->includedPaths[program->includePathsNext++], path);

	return true;
}

void assemblerRemoveLine(AssemblerProgram *program, int offset) {
	assert(program!=NULL);
	assert(offset<program->linesNext);

	AssemblerLine *line=program->lines[offset];
	free(line->file);
	free(line->original);
	free(line->modified);
	free(line);

	memmove(program->lines+offset, program->lines+offset+1, sizeof(AssemblerLine *)*((--program->linesNext)-offset));
}

bool assemblerProgramPreprocess(AssemblerProgram *program) {
	assert(program!=NULL);

	bool change=false;

	// Strip comments and excess white space
	for(unsigned i=0; i<program->linesNext; ++i) {
		bool inString;
		char *c;
		AssemblerLine *assemblerLine=program->lines[i];

		// Convert all white-space to actual spaces, and strip of comment if any.
		inString=false;
		for(c=assemblerLine->modified; *c!='\0'; ++c) {
			if (inString) {
				if (*c=='\'')
					inString=false;
				else if (*c=='\\')
					++c; // Skip escaped character
			} else {
				if (*c=='\'') {
					inString=true;
				} else if (*c==';') {
					change=true;
					*c='\0';
					break;
				} else if (isspace(*c))
					*c=' ';
			}
		}

		// Replace two or more spaces with a single space (outside of strings)
		bool localChange;
		do {
			localChange=false;
			inString=false;
			for(c=assemblerLine->modified; *c!='\0'; ++c) {
				if (inString) {
					if (*c=='\'')
						inString=false;
					else if (*c=='\\')
						++c; // Skip escaped character
				} else {
					if (*c=='\'') {
						inString=true;
					} else if (*c==' ') {
						if (c[1]=='\0')
							break;
						else if (c[1]==' ') {
							memmove(c, c+1, strlen(c+1)+1);
							localChange=true;
							change=true;
						}
					}
				}
			}
		} while(localChange);

		// Trim preceeding or trailing white space.
		if (assemblerLine->modified[0]==' ') {
			memmove(assemblerLine->modified, assemblerLine->modified+1, strlen(assemblerLine->modified+1)+1);
			change=true;
		}
		if (strlen(assemblerLine->modified)>0 && assemblerLine->modified[strlen(assemblerLine->modified)-1]==' ') {
			assemblerLine->modified[strlen(assemblerLine->modified)-1]='\0';
			change=true;
		}
	}

	return change;
}

bool assemblerProgramLocateInclude(const AssemblerProgram *program, char *destPath, const char *callerPath, const char *srcPath) {
	assert(program!=NULL);
	assert(callerPath!=NULL);

	char tempPath[1024]={0}; // TODO: better

	// Try relative to directory include/require statement was in
	strcpy(destPath, callerPath);
	char *lastSlash=strrchr(destPath, '/');
	if (lastSlash!=NULL)
		lastSlash[1]='\0';
	else
		destPath[0]='\0';
	strcat(destPath, srcPath);
	pathNormalise(destPath);
	if (pathExists(destPath))
		goto done;

	// Try include dirs
	for(size_t i=0; i<program->assemblerIncludeDirsNext; ++i) {
		// Try relative to this dir
		const char *includeDirPath=program->assemblerIncludeDirs[i];
		strcpy(destPath, includeDirPath);
		strcat(destPath, "/");
		strcat(destPath, srcPath);
		pathNormalise(destPath);
		if (pathExists(destPath))
			goto done;
	}

	return false;

	done:
	// Normalise path
	if (destPath[0]!='/') {
		getcwd(tempPath, 1024);
		strcat(tempPath, "/");
	}
	strcat(tempPath, destPath);
	pathNormalise(tempPath);
	strcpy(destPath, tempPath);

	return true;
}

bool assemblerProgramHandleNextInclude(AssemblerProgram *program, bool *change) {
	assert(program!=NULL);

	if (change!=NULL)
		*change=false;

	// Loop over lines looking for those which start with 'include ' or 'require .
	for(unsigned line=0; line<program->linesNext; ++line) {
		AssemblerLine *assemblerLine=program->lines[line];

		// Check for include or require statement
		bool isInclude=(strncmp(assemblerLine->modified, "include ", strlen("include "))==0);
		bool isRequire=(strncmp(assemblerLine->modified, "require ", strlen("require "))==0);
		bool isRequireEnd=(strncmp(assemblerLine->modified, "requireend ", strlen("requireend "))==0);
		if (!isInclude && !isRequire && !isRequireEnd)
			continue;

		// Extract path
		char newPath[1024]; // TODO: Avoid hardcoded size
		bool located=assemblerProgramLocateInclude(program, newPath, assemblerLine->file, strchr(assemblerLine->modified, ' ')+1);
		if (!located)
			printf("warning - could not find file to include (%s:%u '%s')\n", assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);

		// Remove this line
		assemblerRemoveLine(program, line);

		// Indicate a change has occured
		if (change!=NULL)
			*change=true;

		if (!located)
			continue;

		// If using require rather than include, and this file has already been included/required, then skip
		if (isRequire || isRequireEnd) {
			bool alreadyIncluded=false;
			for(size_t i=0; i<program->includePathsNext; ++i)
				if (strcmp(program->includedPaths[i], newPath)==0) {
					alreadyIncluded=true;
					break;
				}
			if (alreadyIncluded) {
				--line;
				continue;
			}
		}

		// Read line-by-line
		int offset=(isRequireEnd ? program->linesNext : line);
		if (!assemblerInsertLinesFromFile(program, newPath, offset))
			return false;

		// We have handled something - return
		break;
	}

	return true;
}

bool assemblerProgramHandleNextOption(AssemblerProgram *program, bool *change) {
	assert(program!=NULL);

	if (change!=NULL)
		*change=false;

	// Loop over lines looking for those which start with 'nostack ' or 'noscratch .
	for(unsigned line=0; line<program->linesNext; ++line) {
		AssemblerLine *assemblerLine=program->lines[line];

		// Check for nostack or noscratch statement
		bool isNoStack=(strncmp(assemblerLine->modified, "nostack", strlen("nostack"))==0);
		bool isNoScratch=(strncmp(assemblerLine->modified, "noscratch", strlen("noscratch"))==0);
		if (!isNoStack && !isNoScratch)
			continue;

		// Remove this line
		assemblerRemoveLine(program, line);

		// Indicate a change has occured
		if (change!=NULL)
			*change=true;

		// Set relavent flag
		program->noStack|=isNoStack;
		program->noScratch|=isNoScratch;

		// We have handled something - return
		break;
	}

	return true;
}

bool assemblerProgramParseLines(AssemblerProgram *program) {
	assert(program!=NULL);

	// Parse lines
	for(unsigned i=0; i<program->linesNext; ++i) {
		AssemblerLine *assemblerLine=program->lines[i];

		// Skip empty lines
		if (strlen(assemblerLine->modified)==0)
			continue;

		// Parse operation
		char *lineCopy=malloc(strlen(assemblerLine->modified)+1);
		strcpy(lineCopy, assemblerLine->modified);

		char *savePtr;
		char *first=strtok_r(lineCopy, " ", &savePtr);
		if (first==NULL) {
			free(lineCopy);
			continue;
		}

		if (strcmp(first, "ab")==0 || strcmp(first, "aw")==0) {
			unsigned membSize=0;
			switch(first[1]) {
				case 'b': membSize=1; break;
				case 'w': membSize=2; break;
			}
			assert(membSize!=0);

			char *symbol=strtok_r(NULL, " ", &savePtr);
			if (symbol==NULL) {
				printf("error - expected symbol name after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			char *lenStr=strtok_r(NULL, " ", &savePtr);
			if (lenStr==NULL) {
				printf("error - expected length constant after '%s' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerRegisterFromStr(symbol)!=BytecodeRegisterNB) {
				printf("error - cannot use reserved symbol '%s' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetAllocationSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as an 'allocation' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetDefineSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a 'define' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetLabelSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a label (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetConstSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a constant (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeAllocation;
			instruction->d.allocation.membSize=membSize;
			instruction->d.allocation.lenStr=lenStr;
			instruction->d.allocation.symbol=symbol;
			instruction->d.allocation.len=0;
			instruction->d.allocation.totalSize=0;
		} else if (strcmp(first, "db")==0 || strcmp(first, "dw")==0) {
			unsigned membSize=0;
			switch(first[1]) {
				case 'b': membSize=1; break;
				case 'w': membSize=2; break;
			}
			assert(membSize!=0);

			char *symbol=strtok_r(NULL, " ", &savePtr);
			if (symbol==NULL) {
				printf("error - expected symbol name after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerRegisterFromStr(symbol)!=BytecodeRegisterNB) {
				printf("error - cannot use reserved symbol '%s' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetAllocationSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as an 'allocation' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetDefineSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a 'define' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetLabelSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a label (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetConstSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a constant (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeDefine;
			instruction->d.define.membSize=membSize;
			instruction->d.define.len=0;

			instruction->d.define.symbolRefCount=0;
			instruction->d.define.symbolRefIndices=NULL;
			instruction->d.define.symbolRefNames=NULL;

			// Data is a list of strings ('...', with escapes), numbers (decimal, or hex with 0x) and symbols, separated by commas (and/or spaces)
			char token[128];
			unsigned tokenLen=0;
			char *dataChar=symbol+strlen(symbol)+1; // TODO: This is not safe if no other data given
			bool inDataString=false;
			while(1) {
				if (inDataString) {
					if (*dataChar=='\0') {
						printf("error - unterminated string (%s:%u '%s')\n", assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
						return false;
					}
					if (instruction->d.define.len>=sizeof(instruction->d.define.data)) {
						printf("error - too much data (%s:%u '%s')\n", assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
						return false;
					}
					if (*dataChar=='\'') {
						inDataString=false;
					} else if (*dataChar=='\\') {
						// Append special character constant by reading and skipping next byte
						if (*(dataChar+1)=='\0')
							break;
						++dataChar;
						switch(*dataChar) {
							case 'n':
								instruction->d.define.data[instruction->d.define.len++]='\n';
							break;
							case 't':
								instruction->d.define.data[instruction->d.define.len++]='\t';
							break;
							case 'r':
								instruction->d.define.data[instruction->d.define.len++]='\r';
							break;
							case '0':
								instruction->d.define.data[instruction->d.define.len++]='\0';
							break;
							case '\\':
								instruction->d.define.data[instruction->d.define.len++]='\\';
							break;
							default:
								printf("warning: unknown escape sequence '\\%c' in string (line %u), ignoring\n", *dataChar, instruction->lineIndex+1);
							break;
						}
					} else {
						// Append character
						instruction->d.define.data[instruction->d.define.len++]=*dataChar;
					}
				} else if (*dataChar=='\'' || *dataChar==',' || *dataChar==' ' || *dataChar=='\t' || *dataChar=='\0') {
					// End of any number/symbol token
					if (tokenLen>0) {
						token[tokenLen]='\0';
						tokenLen=0;
						if ((instruction->d.define.len+1)*instruction->d.define.membSize>sizeof(instruction->d.define.data)) {
							printf("error - too much data (%s:%u '%s')\n", assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
							return false;
						}
						long value=0;
						if (isdigit(token[0]) || (token[0]=='-' && isdigit(token[1]))) {
							// Number
							char *endPtr;
							bool hex=(token[0]=='0' && (token[1]=='x' || token[1]=='X'));
							value=strtol(token, &endPtr, hex ? 16 : 10);
							if (*endPtr!='\0') {
								printf("error - bad number '%s' (%s:%u '%s')\n", token, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
								return false;
							}
						} else if (isalpha(token[0]) || token[0]=='_') {
							// Symbol - resolved later, once addresses are known
							for(const char *c=token; *c!='\0'; ++c)
								if (!isalnum(*c) && *c!='_') {
									printf("error - bad symbol name '%s' (%s:%u '%s')\n", token, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
									return false;
								}
							unsigned n=instruction->d.define.symbolRefCount;
							instruction->d.define.symbolRefIndices=realloc(instruction->d.define.symbolRefIndices, (n+1)*sizeof(uint16_t));
							instruction->d.define.symbolRefNames=realloc(instruction->d.define.symbolRefNames, (n+1)*sizeof(char *));
							assert(instruction->d.define.symbolRefIndices!=NULL && instruction->d.define.symbolRefNames!=NULL);
							instruction->d.define.symbolRefIndices[n]=instruction->d.define.len;
							instruction->d.define.symbolRefNames[n]=strdup(token);
							instruction->d.define.symbolRefCount=n+1;
						} else {
							printf("error - expected number, string or symbol, got '%s' (%s:%u '%s')\n", token, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
							return false;
						}

						// Append value (0 as a placeholder for symbols)
						switch(instruction->d.define.membSize) {
							case 1:
								instruction->d.define.data[instruction->d.define.len++]=(uint8_t)value;
							break;
							case 2:
								instruction->d.define.data[instruction->d.define.len*instruction->d.define.membSize]=((value>>8)&0xFF);
								instruction->d.define.data[instruction->d.define.len*instruction->d.define.membSize+1]=(value&0xFF);
								instruction->d.define.len++;
							break;
							default:
								assert(false); // TODO: Handle better
							break;
						}
					}
					if (*dataChar=='\0')
						break;
					if (*dataChar=='\'')
						inDataString=true;
				} else {
					// Part of a number or symbol
					if (tokenLen+1>=sizeof(token)) {
						printf("error - number or symbol too long (%s:%u '%s')\n", assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
						return false;
					}
					token[tokenLen++]=*dataChar;
				}

				++dataChar;
			}

			instruction->d.define.totalSize=instruction->d.define.membSize*instruction->d.define.len;
			instruction->d.define.pointerLineIndex=instruction->lineIndex;
			instruction->d.define.pointerOffset=0;
			instruction->d.define.symbol=symbol;
		} else if (strcmp(first, "mov")==0) {
			char *dest=strtok_r(NULL, " ", &savePtr);
			if (dest==NULL) {
				printf("error - expected dest after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			// Note: we cannot use strtok here as it might insert extra earlier NULL in case of e.g. character constant ' '
			char *src=dest+strlen(dest)+1;
			if (*src=='\0') {
				printf("error - expected src after '%s' (%s:%u '%s')\n", dest, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeMov;
			instruction->d.mov.dest=dest;
			instruction->d.mov.src=src;
		} else if (strcmp(first, "label")==0) {
			char *symbol=strtok_r(NULL, " ", &savePtr);
			if (symbol==NULL) {
				printf("error - expected symbol after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerRegisterFromStr(symbol)!=BytecodeRegisterNB) {
				printf("error - cannot use reserved symbol '%s' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetAllocationSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as an 'allocation' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetDefineSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a 'define' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetLabelSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a label (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetConstSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a constant (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeLabel;
			instruction->d.label.symbol=symbol;
		} else if (strcmp(first, "syscall")==0) {
			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeSyscall;
			instruction->d.syscall.id=NULL;
		} else if (strcmp(first, "clricache")==0) {
			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeClearInstructionCache;
		} else if (strcmp(first, "debug")==0) {
			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeDebug;
		} else if (strcmp(first, "jmp")==0) {
			char *addr=strtok_r(NULL, " ", &savePtr);
			if (addr==NULL) {
				printf("error - expected address label after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeJmp;
			instruction->d.jmp.addr=addr;
		} else if (strcmp(first, "push8")==0) {
			char *src=strtok_r(NULL, " ", &savePtr);
			if (src==NULL) {
				printf("error - expected src register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypePush8;
			instruction->d.push8.src=src;
		} else if (strcmp(first, "pop8")==0) {
			char *dest=strtok_r(NULL, " ", &savePtr);
			if (dest==NULL) {
				printf("error - expected dest register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypePop8;
			instruction->d.pop8.dest=dest;
		} else if (strcmp(first, "call")==0) {
			char *label=strtok_r(NULL, " ", &savePtr);
			if (label==NULL) {
				printf("error - expected label register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeCall;
			instruction->d.call.label=label;
		} else if (strcmp(first, "ret")==0) {
			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeRet;
		} else if (strcmp(first, "store8")==0) {
			char *dest=strtok_r(NULL, " ", &savePtr);
			if (dest==NULL) {
				printf("error - expected dest addr register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			char *src=strtok_r(NULL, " ", &savePtr);
			if (src==NULL) {
				printf("error - expected src register after '%s' (%s:%u '%s')\n", dest, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeStore8;
			instruction->d.store8.dest=dest;
			instruction->d.store8.src=src;
		} else if (strcmp(first, "load8")==0 || strcmp(first, "load8step")==0) {
			char *dest=strtok_r(NULL, " ", &savePtr);
			if (dest==NULL) {
				printf("error - expected dest register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			char *src=strtok_r(NULL, " ", &savePtr);
			if (src==NULL) {
				printf("error - expected src addr register after '%s' (%s:%u '%s')\n", dest, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeLoad8;
			instruction->d.load8.dest=dest;
			instruction->d.load8.src=src;
			instruction->d.load8.offset=strtok_r(NULL, " ", &savePtr);
			if (instruction->d.load8.offset!=NULL && instruction->d.load8.offset[0]==';')
				instruction->d.load8.offset=NULL; // a comment
			instruction->d.load8.step=(strcmp(first, "load8step")==0);
			if (instruction->d.load8.step && instruction->d.load8.offset==NULL) {
				printf("error - expected offset after '%s' (%s:%u '%s')\n", src, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}
		} else if (strcmp(first, "xchg8")==0) {
			char *addrReg=strtok_r(NULL, " ", &savePtr);
			if (addrReg==NULL) {
				printf("error - expected addr register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			char *srcDestReg=strtok_r(NULL, " ", &savePtr);
			if (srcDestReg==NULL) {
				printf("error - expected src/dest register after '%s' (%s:%u '%s')\n", addrReg, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeXchg8;
			instruction->d.xchg8.addrReg=addrReg;
			instruction->d.xchg8.srcDestReg=srcDestReg;
		} else if (strcmp(first, "clz")==0) {
			char *destReg=strtok_r(NULL, " ", &savePtr);
			if (destReg==NULL) {
				printf("error - expected dest register after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			char *srcReg=strtok_r(NULL, " ", &savePtr);
			if (srcReg==NULL) {
				printf("error - expected src register after '%s' (%s:%u '%s')\n", destReg, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeClz;
			instruction->d.clz.destReg=destReg;
			instruction->d.clz.srcReg=srcReg;
		} else if (strcmp(first, "const")==0) {
			char *symbol=strtok_r(NULL, " ", &savePtr);
			if (symbol==NULL) {
				printf("error - expected symbol name after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerRegisterFromStr(symbol)!=BytecodeRegisterNB) {
				printf("error - cannot use reserved symbol '%s' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetAllocationSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as an 'allocation' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetDefineSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a 'define' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetLabelSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a label (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			if (assemblerGetConstSymbolInstructionIndex(program, symbol)!=-1) {
				printf("error - symbol '%s' already defined as a constant (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			char *valueStr=strtok_r(NULL, " ", &savePtr);
			if (valueStr==NULL) {
				printf("error - expected value name after '%s' (%s:%u '%s')\n", symbol, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				return false;
			}

			// TODO: Support single character constants
			// TODO: Better error checking for bad constant (currently just defaults to 0)

			int constValue;
			if ((constValue=assemblerGetConstSymbolValue(program, valueStr))==-1) {
				char *end;
				long parsed=strtol(valueStr, &end, 0); // decimal or 0x hex
				if (!isdigit(valueStr[0]) || *end!='\0' || parsed>65535) {
					printf("error - bad value '%s' for constant (%s:%u '%s')\n", valueStr, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
					return false;
				}
				constValue=parsed;
			}

			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeConst;
			instruction->d.constSymbol.symbol=symbol;
			instruction->d.constSymbol.value=constValue;
		} else if (strcmp(first, "nop")==0) {
			AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
			instruction->lineIndex=i;
			instruction->modifiedLineCopy=lineCopy;
			instruction->type=AssemblerInstructionTypeNop;
		} else {
			// Check for an ALU operation
			unsigned j;
			for(j=0; j<sizeof(assemblerInstructionAluData)/sizeof(assemblerInstructionAluData[0]); ++j)
				if (strcmp(first, assemblerInstructionAluData[j].str)==0)
					break;

			if (j!=sizeof(assemblerInstructionAluData)/sizeof(assemblerInstructionAluData[0])) {
				// ALU op
				char *dest=strtok_r(NULL, " ", &savePtr);
				if (dest==NULL) {
					printf("error - expected dest after '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
					return false;
				}

				char *opA=NULL, *opB=NULL;

				if (assemblerInstructionAluData[j].ops>=1) {
					opA=strtok_r(NULL, " ", &savePtr);
					if (opA==NULL) {
						printf("error - expected operand A after '%s' (%s:%u '%s')\n", dest, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
						return false;
					}
				}

				if (assemblerInstructionAluData[j].ops>=2) {
					opB=strtok_r(NULL, " ", &savePtr);
					if (opB==NULL) {
						printf("error - expected operand B after '%s' (%s:%u '%s')\n", opA, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
						return false;
					}
				}

				// Compare-and-skip form of a skip instruction ('skipXX rA rB/constant')?
				if (assemblerInstructionAluData[j].type==BytecodeInstructionAluTypeSkip) {
					char *cmpOp=strtok_r(NULL, " ", &savePtr);
					if (cmpOp!=NULL) {
						unsigned k;
						for(k=0; k<sizeof(assemblerSkipCmpData)/sizeof(assemblerSkipCmpData[0]); ++k)
							if (strcmp(first, assemblerSkipCmpData[k].str)==0)
								break;
						if (k==sizeof(assemblerSkipCmpData)/sizeof(assemblerSkipCmpData[0])) {
							printf("error - '%s' has no compare-and-skip form (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
							return false;
						}
						AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
						instruction->lineIndex=i;
						instruction->modifiedLineCopy=lineCopy;
						instruction->type=AssemblerInstructionTypeAlu;
						instruction->d.alu.type=BytecodeInstructionAluTypeSkipCmp;
						instruction->d.alu.skipBit=k; // index into assemblerSkipCmpData
						instruction->d.alu.dest=dest; // the register compared
						instruction->d.alu.opA=NULL;
						instruction->d.alu.opB=cmpOp;
						continue;
					}
					if (assemblerInstructionAluData[j].skipBit==AssemblerSkipBitCmpOnly) {
						printf("error - '%s' needs two operands (skip next instruction if A %s B) (%s:%u '%s')\n", first, first+4, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
						return false;
					}
				}

				AssemblerInstruction *instruction=&program->instructions[program->instructionsNext++];
				instruction->lineIndex=i;
				instruction->modifiedLineCopy=lineCopy;
				instruction->type=AssemblerInstructionTypeAlu;
				instruction->d.alu.type=assemblerInstructionAluData[j].type;
				if (instruction->d.alu.type==BytecodeInstructionAluTypeSkip)
					instruction->d.alu.skipBit=assemblerInstructionAluData[j].skipBit;
				if (instruction->d.alu.type==BytecodeInstructionAluTypeInc || instruction->d.alu.type==BytecodeInstructionAluTypeDec)
					instruction->d.alu.incDecValue=assemblerInstructionAluData[j].incDecValue;
				if (instruction->d.alu.type==BytecodeInstructionAluTypeExtra)
					instruction->d.alu.extraType=assemblerInstructionAluData[j].extraType;
				instruction->d.alu.dest=dest;
				instruction->d.alu.opA=opA;
				instruction->d.alu.opB=opB;
			} else {
				printf("error - unknown/unimplemented instruction '%s' (%s:%u '%s')\n", first, assemblerLine->file, assemblerLine->lineNum, assemblerLine->original);
				free(lineCopy);
				return false;
			}
		}
	}

	return true;
}

bool assemblerProgramShiftDefines(AssemblerProgram *program) {
	assert(program!=NULL);

	// Move defines to be after everything else
	bool anyChange=false;
	bool change;
	do {
		change=false;
		for(unsigned i=0; i<program->instructionsNext-1; ++i) {
				AssemblerInstruction *instruction=&program->instructions[i];
				AssemblerInstruction *nextInstruction=&program->instructions[i+1];

				if (instruction->type==AssemblerInstructionTypeDefine && nextInstruction->type!=AssemblerInstructionTypeDefine) {
					// Swap
					AssemblerInstruction tempInstruction=*instruction;
					*instruction=*nextInstruction;
					*nextInstruction=tempInstruction;
					change=true;
				}
		}
		anyChange|=change;
	} while(change);
	return anyChange;
}

bool assemblerProgramCalculateInitialMachineCodeLengths(AssemblerProgram *program) {
	assert(program!=NULL);

	for(unsigned i=0; i<program->instructionsNext; ++i) {
		AssemblerInstruction *instruction=&program->instructions[i];
		AssemblerLine *line=program->lines[instruction->lineIndex];

		switch(instruction->type) {
			case AssemblerInstructionTypeAllocation:
				// These are reserved in RAM not program memory
				instruction->machineCodeLen=0;
				instruction->machineCodeInstructions=0;
			break;
			case AssemblerInstructionTypeDefine:
				// If we are not pointing into some other define's space, we will end up simply copying data into program memory directly
				instruction->machineCodeLen=0;
				if (instruction->d.define.pointerLineIndex==instruction->lineIndex)
					instruction->machineCodeLen+=instruction->d.define.totalSize;
				instruction->machineCodeInstructions=0;
			break;
			case AssemblerInstructionTypeMov: {
				// Check src and determine type
				BytecodeRegister srcReg;
				int defineAddr, allocationAddr, constValue, labelAddr;
				if (isdigit(instruction->d.mov.src[0])) {
					// Integer - use set4, set8 or set16 instruction as needed
					BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.mov.dest);
					int value;
					if (!assemblerResolveValue(program, instruction->d.mov.src, &value)) {
						printf("error - bad number '%s' (%s:%u '%s')\n", instruction->d.mov.src, line->file, line->lineNum, line->original);
						return false;
					}
					if (value<16 && destReg<4)
						instruction->machineCodeLen=1; // will use set4 instruction
					else if (value<256)
						instruction->machineCodeLen=2; // will use set8 instruction
					else
						instruction->machineCodeLen=3; // will use set16 instruction
				} else if ((srcReg=assemblerRegisterFromStr(instruction->d.mov.src))!=BytecodeRegisterNB) {
					instruction->machineCodeLen=2; // will use alu OR instruction
				} else if (instruction->d.mov.src[0]=='\'') {
					char c=instruction->d.mov.src[1];
					if (!(isprint(c) || c=='\t') || c=='\'' || instruction->d.mov.src[strlen(instruction->d.mov.src)-1]!='\'') {
						printf("error - bad character constant '%s' (%s:%u '%s')\n", instruction->d.mov.src, line->file, line->lineNum, line->original);
						return false;
					}

					if (c=='\\') {
						c=instruction->d.mov.src[2];
						switch(c) {
							case 'n': c='\n'; break;
							case 'r': c='\r'; break;
							case 't': c='\t'; break;
							default:
								printf("error - bad escaped character constant '%s' (expecting n, r or t) (%s:%u '%s')\n", instruction->d.mov.src, line->file, line->lineNum, line->original);
								return false;
							break;
						}
					}

					instruction->machineCodeLen=2; // will use set8 instruction
				} else if ((defineAddr=assemblerGetDefineSymbolAddr(program, instruction->d.mov.src))!=-1) {
					// Define symbol may need set16
					instruction->machineCodeLen=3;
				} else if ((allocationAddr=assemblerGetAllocationSymbolAddr(program, instruction->d.mov.src))!=-1) {
					// Allocation symbol may need set16
					instruction->machineCodeLen=3;
				} else if ((labelAddr=assemblerGetLabelSymbolAddr(program, instruction->d.mov.src))!=-1) {
					// Label symbol may need set16
					instruction->machineCodeLen=3;
				} else if ((constValue=assemblerGetConstSymbolValue(program, instruction->d.mov.src))!=-1) {
					BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.mov.dest);
					if (constValue<16 && destReg<4)
						instruction->machineCodeLen=1; // use set4
					else if (constValue<256)
						instruction->machineCodeLen=2; // use set8
					else
						instruction->machineCodeLen=3; // use set16
				} else {
					printf("error - bad src '%s' (%s:%u '%s')\n", instruction->d.mov.src, line->file, line->lineNum, line->original);
					return false;
				}

				instruction->machineCodeInstructions=1;
			} break;
			case AssemblerInstructionTypeLabel:
				instruction->machineCodeLen=0;
				instruction->machineCodeInstructions=0;
			break;
			case AssemblerInstructionTypeSyscall:
				instruction->machineCodeLen=(instruction->d.syscall.id!=NULL ? 3 : 1);
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeBranch:
				instruction->machineCodeLen=5; // skip + set16 at most, shrinking to the 3 byte branch if in range
				instruction->machineCodeInstructions=2;
			break;
			case AssemblerInstructionTypeClearInstructionCache:
				instruction->machineCodeLen=1;
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeDebug:
				instruction->machineCodeLen=1;
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeAlu:
				instruction->machineCodeLen=((assemblerAluIsImmediate(instruction) || assemblerAluIsAbs(instruction)) ? 3 : 2); // ALU instructions take 2 bytes, except with a constant or absolute address
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeJmp:
				instruction->machineCodeLen=3; // Reserve three bytes for set16 instruction
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypePush8:
				instruction->machineCodeLen=3; // Reserve three bytes (store8 + inc1)
				instruction->machineCodeInstructions=2;
			break;
			case AssemblerInstructionTypePop8:
				instruction->machineCodeLen=3; // Reserve three bytes (dec1 + load8)
				instruction->machineCodeInstructions=2;
			break;
			case AssemblerInstructionTypeCall:
				if (assemblerRegisterFromStr(instruction->d.call.label)!=BytecodeRegisterNB) {
					// Indirect call through a register: just the call instruction
					instruction->machineCodeLen=2;
					instruction->machineCodeInstructions=1;
				} else {
					instruction->machineCodeLen=5;
					instruction->machineCodeInstructions=2;
				}
			break;
			case AssemblerInstructionTypeRet:
				instruction->machineCodeLen=2;
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeStore8:
				instruction->machineCodeLen=(assemblerRegisterFromStr(instruction->d.store8.dest)==BytecodeRegisterNB ? 3 : 1); // 3 bytes if storing to an absolute address
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeLoad8:
				instruction->machineCodeLen=(assemblerRegisterFromStr(instruction->d.load8.src)==BytecodeRegisterNB || instruction->d.load8.offset!=NULL ? 3 : 1); // 3 bytes if loading from an absolute address, or with an offset
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeXchg8:
				instruction->machineCodeLen=2;
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeClz:
				instruction->machineCodeLen=2;
				instruction->machineCodeInstructions=1;
			break;
			case AssemblerInstructionTypeConst:
				instruction->machineCodeLen=0;
				instruction->machineCodeInstructions=0;
			break;
			case AssemblerInstructionTypeNop:
				instruction->machineCodeLen=1;
				instruction->machineCodeInstructions=1;
			break;
		}
	}

	return true;
}

void assemblerProgramCalculateMachineCodeOffsets(AssemblerProgram *program) {
	assert(program!=NULL);

	// Loop over instructions calculations offsets based on lengths
	unsigned nextMachineCodeOffset=BytecodeMemoryProgmemAddr;
	unsigned nextRamOffset=BytecodeMemoryRamAddr;
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		AssemblerInstruction *instruction=&program->instructions[i];

		instruction->machineCodeOffset=nextMachineCodeOffset;
		nextMachineCodeOffset+=instruction->machineCodeLen;

		// Special case for allocation instructions
		if (instruction->type==AssemblerInstructionTypeAllocation) {
			// Grab line info for better debugging
			AssemblerLine *line=program->lines[instruction->lineIndex];

			// Set ram address for this allocation
			instruction->d.allocation.ramOffset=nextRamOffset;

			// Compute len and total size of allocation
			int allocationLen=assemblerGetConstSymbolValue(program, instruction->d.allocation.lenStr);
			if (allocationLen==-1)
				allocationLen=atoi(instruction->d.allocation.lenStr);
			instruction->d.allocation.len=allocationLen;
			if (instruction->d.allocation.len==0)
				printf("warning - 0 length allocation (%s:%u '%s')\n", line->file, line->lineNum, line->original); // TODO: prevent this appearing multiple times
			instruction->d.allocation.totalSize=instruction->d.allocation.len*instruction->d.allocation.membSize;

			// Update ram address for next allocation/stack
			nextRamOffset+=instruction->d.allocation.totalSize;
		}
	}

	// We now know total ram usage by variables so can decide where to place the stack.
	program->stackRamOffset=nextRamOffset;
}

bool assemblerProgramGenerateMachineCode(AssemblerProgram *program, bool *changeFlag) {
	assert(program!=NULL);

	if (changeFlag!=NULL)
		*changeFlag=false;

	for(unsigned i=0; i<program->instructionsNext; ++i) {
		AssemblerInstruction *instruction=&program->instructions[i];
		AssemblerLine *line=program->lines[instruction->lineIndex];

		// Clear machine code array to invalid bytes
		memset(instruction->machineCode, ByteCodeIllegalInstructionByte, AssemblerInstructionMachineCodeMax);

		// Type-specific generation
		switch(instruction->type) {
			case AssemblerInstructionTypeAllocation:
			break;
			case AssemblerInstructionTypeDefine:
				// If we are not pointing into some other define's space, simply copy data into program memory directly
				if (instruction->d.define.pointerLineIndex==instruction->lineIndex)
					memcpy(instruction->machineCode, instruction->d.define.data, instruction->d.define.totalSize);

				// Fill in any elements given as symbols
				for(unsigned j=0; j<instruction->d.define.symbolRefCount; ++j) {
					const char *name=instruction->d.define.symbolRefNames[j];
					int value=assemblerGetLabelSymbolAddr(program, name);
					if (value==-1)
						value=assemblerGetDefineSymbolAddr(program, name);
					if (value==-1)
						value=assemblerGetAllocationSymbolAddr(program, name);
					bool found=(value!=-1);
					if (!found && assemblerGetConstSymbolInstructionIndex(program, name)!=-1) {
						value=assemblerGetConstSymbolValue(program, name)&0xFFFF; // (65535 comes back as -1)
						found=true;
					}
					if (!found) {
						printf("error - unknown symbol '%s' (%s:%u '%s')\n", name, line->file, line->lineNum, line->original);
						return false;
					}
					unsigned offset=instruction->d.define.symbolRefIndices[j]*instruction->d.define.membSize;
					if (instruction->d.define.membSize==1) {
						if (value>255) {
							printf("error - value of symbol '%s' (%i) does not fit in a byte (%s:%u '%s')\n", name, value, line->file, line->lineNum, line->original);
							return false;
						}
						instruction->machineCode[offset]=value;
					} else {
						instruction->machineCode[offset]=((value>>8)&0xFF);
						instruction->machineCode[offset+1]=(value&0xFF);
					}
				}
			break;
			case AssemblerInstructionTypeMov: {
				// Verify dest is a valid register
				BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.mov.dest);
				if (destReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as destination, instead got '%s' (%s:%u '%s')\n", instruction->d.mov.dest, line->file, line->lineNum, line->original);
					return false;
				}

				// Determine type of src (we have already verified it in previous pass)
				BytecodeRegister srcReg;
				int defineAddr, allocationAddr, constValue, labelAddr;
				if (isdigit(instruction->d.mov.src[0])) {
					// Integer - use set4, set8 or set16 instruction as needed (checked in the previous pass)
					int value=0;
					assemblerResolveValue(program, instruction->d.mov.src, &value);
					bytecodeInstructionCreateSet(instruction->machineCode, destReg, value);
				} else if ((srcReg=assemblerRegisterFromStr(instruction->d.mov.src))!=BytecodeRegisterNB) {
					// Register - use dest=src|src as a copy
					BytecodeInstruction2Byte copyOp=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeOr, destReg, srcReg, srcReg);
					instruction->machineCode[0]=(copyOp>>8);
					instruction->machineCode[1]=(copyOp&0xFF);
				} else if (instruction->d.mov.src[0]=='\'') {
					char c=instruction->d.mov.src[1];
					if (c=='\\') {
						c=instruction->d.mov.src[2];
						switch(c) {
							case 'n': c='\n'; break;
							case 'r': c='\r'; break;
							case 't': c='\t'; break;
						}
					}
					bytecodeInstructionCreateSet(instruction->machineCode, destReg, c);
				} else if ((defineAddr=assemblerGetDefineSymbolAddr(program, instruction->d.mov.src))!=-1)
					bytecodeInstructionCreateSet(instruction->machineCode, destReg, defineAddr);
				else if ((allocationAddr=assemblerGetAllocationSymbolAddr(program, instruction->d.mov.src))!=-1)
					bytecodeInstructionCreateSet(instruction->machineCode, destReg, allocationAddr);
				else if ((labelAddr=assemblerGetLabelSymbolAddr(program, instruction->d.mov.src))!=-1)
					bytecodeInstructionCreateSet(instruction->machineCode, destReg, labelAddr);
				else if ((constValue=assemblerGetConstSymbolValue(program, instruction->d.mov.src))!=-1)
					bytecodeInstructionCreateSet(instruction->machineCode, destReg, constValue);
				else {
					printf("error - bad src '%s' (%s:%u '%s')\n", instruction->d.mov.src, line->file, line->lineNum, line->original);
					return false;
				}
			} break;
			case AssemblerInstructionTypeLabel:
			break;
			case AssemblerInstructionTypeSyscall:
				if (instruction->d.syscall.id!=NULL) {
					int id;
					if (!assemblerResolveValue(program, instruction->d.syscall.id, &id) || id<0 || id>BytecodeSyscallIdMax14) {
						printf("error - bad syscall id '%s' (%s:%u '%s')\n", instruction->d.syscall.id, line->file, line->lineNum, line->original);
						return false;
					}
					bytecodeInstructionCreateMiscSyscallId(instruction->machineCode, id);
				} else
					instruction->machineCode[0]=bytecodeInstructionCreateMiscSyscall();
			break;
			case AssemblerInstructionTypeBranch: {
				BytecodeRegister reg=assemblerRegisterFromStr(instruction->d.branch.reg);
				if (reg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) after skip, instead got '%s' (%s:%u '%s')\n", instruction->d.branch.reg, line->file, line->lineNum, line->original);
					return false;
				}
				int addr=assemblerGetLabelSymbolAddr(program, instruction->d.branch.label);
				if (addr==-1) {
					printf("error - bad jump label '%s' (%s:%u '%s')\n", instruction->d.branch.label, line->file, line->lineNum, line->original);
					return false;
				}

				// 3 byte branch if in range (as for relative calls: a label after us moves closer once we shrink, and lengths only shrink)
				int fusedAddr=(instruction->machineCodeLen>3 && addr>(int)instruction->machineCodeOffset ? addr-(int)(instruction->machineCodeLen-3) : addr);
				int offset=fusedAddr-(int)(instruction->machineCodeOffset+3);
				if (offset>=BytecodeBranchOffsetMin && offset<=BytecodeBranchOffsetMax) {
					bytecodeInstructionCreateMiscBranchBitClear(instruction->machineCode, reg, instruction->d.branch.skipBit, offset);
					instruction->machineCodeInstructions=1;
					break;
				}
				assert(instruction->machineCodeLen>3);

				// Otherwise the skip and jmp unfused (the jmp as a set8/16 of r7 - an inc/dec of r7 would be in range of the branch)
				BytecodeInstruction2Byte skipOp=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeSkip, reg, (BytecodeRegister)instruction->d.branch.skipBit, 0);
				instruction->machineCode[0]=(skipOp>>8);
				instruction->machineCode[1]=(skipOp&0xFF);
				bytecodeInstructionCreateSet(instruction->machineCode+2, BytecodeRegisterIP, addr);
				instruction->machineCodeInstructions=2;
			} break;
			case AssemblerInstructionTypeClearInstructionCache:
				instruction->machineCode[0]=bytecodeInstructionCreateMiscClearInstructionCache();
			break;
			case AssemblerInstructionTypeDebug:
				instruction->machineCode[0]=bytecodeInstructionCreateMiscDebug();
			break;
			case AssemblerInstructionTypeAlu: {
				// Special case for push16 and pop16 as these require the stack register - fail if we cannot use it
				if (program->noStack && instruction->d.alu.type==BytecodeInstructionAluTypeExtra) {
					if (instruction->d.alu.extraType==BytecodeInstructionAluExtraTypePush16) {
						printf("error - push16 requires stack register but nostack set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
						return false;
					}
					if (instruction->d.alu.extraType==BytecodeInstructionAluExtraTypePop16) {
						printf("error - pop16 requires stack register but nostack set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
						return false;
					}
				}

				// Absolute address form of load16 ('load16 rD addr') and store16 ('store16 addr rS')?
				if (assemblerAluIsAbs(instruction)) {
					bool isLoad=(instruction->d.alu.extraType==BytecodeInstructionAluExtraTypeLoad16);
					const char *regStr=(isLoad ? instruction->d.alu.dest : instruction->d.alu.opA);
					const char *addrStr=(isLoad ? instruction->d.alu.opA : instruction->d.alu.dest);
					if (!assemblerGenerateAbs(program, instruction, line, (isLoad ? BytecodeInstructionMiscTypeLoad16Abs : BytecodeInstructionMiscTypeStore16Abs), regStr, addrStr))
						return false;
					break;
				}

				// Compare-and-skip?
				if (instruction->d.alu.type==BytecodeInstructionAluTypeSkipCmp) {
					const AssemblerSkipCmpData *skipCmp=&assemblerSkipCmpData[instruction->d.alu.skipBit];
					BytecodeRegister aReg=assemblerRegisterFromStr(instruction->d.alu.dest);
					if (aReg==BytecodeRegisterNB) {
						printf("error - expected register (r0-r7) as first operand, instead got '%s' (%s:%u '%s')\n", instruction->d.alu.dest, line->file, line->lineNum, line->original);
						return false;
					}
					BytecodeRegister bReg=assemblerRegisterFromStr(instruction->d.alu.opB);
					if (bReg!=BytecodeRegisterNB) {
						BytecodeInstruction2Byte op=(skipCmp->regSwap ? bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeSkipCmp, (BytecodeRegister)skipCmp->regCond, bReg, aReg) : bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeSkipCmp, (BytecodeRegister)skipCmp->regCond, aReg, bReg));
						instruction->machineCode[0]=(op>>8);
						instruction->machineCode[1]=(op&0xFF);
					} else {
						int value;
						if (!assemblerResolveValue(program, instruction->d.alu.opB, &value)) {
							printf("error - expected register (r0-r7) or constant as second operand, instead got '%s' (%s:%u '%s')\n", instruction->d.alu.opB, line->file, line->lineNum, line->original);
							return false;
						}
						value+=skipCmp->immAdd;
						if (value<0 || value>255) {
							printf("error - constant must be 0-%i (use a register for others), instead got %i (%s:%u '%s')\n", 255-skipCmp->immAdd, value-skipCmp->immAdd, line->file, line->lineNum, line->original);
							return false;
						}
						bytecodeInstructionCreateAluImmediate(instruction->machineCode, BytecodeInstructionAluTypeSkipCmp, (BytecodeRegister)skipCmp->immCond, aReg, value);
					}
					break;
				}

				// Verify dest is a valid register
				BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.alu.dest);
				if (destReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as destination, instead got '%s' (%s:%u '%s')\n", instruction->d.alu.dest, line->file, line->lineNum, line->original);
					return false;
				}

				// Read operand registers (operands which are not registers used to silently become r0)
				BytecodeRegister opAReg=assemblerRegisterFromStr(instruction->d.alu.opA);
				BytecodeRegister opBReg=assemblerRegisterFromStr(instruction->d.alu.opB);
				if (instruction->d.alu.opA!=NULL && opAReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as operand A, instead got '%s' (%s:%u '%s')\n", instruction->d.alu.opA, line->file, line->lineNum, line->original);
					return false;
				}
				if (opAReg==BytecodeRegisterNB)
					opAReg=0;

				// Constant operand B? (3 byte ALU immediate form)
				if (assemblerAluIsImmediate(instruction)) {
					int value;
					if (!assemblerResolveValue(program, instruction->d.alu.opB, &value)) {
						printf("error - expected register (r0-r7) or constant as operand B, instead got '%s' (%s:%u '%s')\n", instruction->d.alu.opB, line->file, line->lineNum, line->original);
						return false;
					}
					if (value<0 || value>255) {
						printf("error - constant operand B must be 0-255 (use a register for others), instead got %i (%s:%u '%s')\n", value, line->file, line->lineNum, line->original);
						return false;
					}
					bytecodeInstructionCreateAluImmediate(instruction->machineCode, instruction->d.alu.type, destReg, opAReg, value);
					break;
				}
				if (instruction->d.alu.opB!=NULL && opBReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as operand B, instead got '%s' (%s:%u '%s')\n", instruction->d.alu.opB, line->file, line->lineNum, line->original);
					return false;
				}
				if (opBReg==BytecodeRegisterNB)
					opBReg=0;

				// Create instruction
				if (instruction->d.alu.type==BytecodeInstructionAluTypeSkip) {
					// Special case to encode literal bit index and skip distance
					// We skip the next pseudo instruction (which may be several raw instructions), ignoring any labels in-between
					unsigned nextIndex=i+1;
					while(nextIndex<program->instructionsNext && program->instructions[nextIndex].type==AssemblerInstructionTypeLabel)
						++nextIndex;
					if (nextIndex>=program->instructionsNext || program->instructions[nextIndex].machineCodeInstructions<1 || program->instructions[nextIndex].machineCodeInstructions>8) {
						printf("error - skip instruction must be followed by an instruction of 1-8 machine instructions (%s:%u '%s')\n", line->file, line->lineNum, line->original);
						return false;
					}
					opAReg=instruction->d.alu.skipBit;
					opBReg=program->instructions[nextIndex].machineCodeInstructions-1;
				} else if (instruction->d.alu.type==BytecodeInstructionAluTypeInc || instruction->d.alu.type==BytecodeInstructionAluTypeDec) {
					// Special case to encode literal add/sub delta
					opAReg=(instruction->d.alu.incDecValue-1)>>3;
					opBReg=(instruction->d.alu.incDecValue-1)&7;
				} else if (instruction->d.alu.type==BytecodeInstructionAluTypeExtra) {
					// Special case to store type
					opBReg=instruction->d.alu.extraType;

					// Special case for push16 and pop16 to indicate stack register
					if (opBReg==BytecodeInstructionAluExtraTypePush16) {
						opAReg=destReg;
						destReg=BytecodeRegisterSP;
					} else if (opBReg==BytecodeInstructionAluExtraTypePop16)
						opAReg=BytecodeRegisterSP;
				}

				BytecodeInstruction2Byte aluOp=bytecodeInstructionCreateAlu(instruction->d.alu.type, destReg, opAReg, opBReg);

				instruction->machineCode[0]=(aluOp>>8);
				instruction->machineCode[1]=(aluOp&0xFF);
			} break;
			case AssemblerInstructionTypeJmp: {
				// Search through instructions looking for the label being defined
				int addr=assemblerGetLabelSymbolAddr(program, instruction->d.jmp.addr);
				if (addr==-1) {
					printf("error - bad jump label '%s' (%s:%u '%s')\n", instruction->d.jmp.addr, line->file, line->lineNum, line->original);
					return false;
				}

				// Create instruction which sets or adjusts the IP register

				// Check for trivial case of jumping to a label defined immediately after jump instruction.
				if (addr==instruction->machineCodeOffset+instruction->machineCodeLen) {
					// While techinically we do not need any instruction here,
					// there may be skipN instructions preceeding and so a nop is added to preserve their function.
					instruction->machineCode[0]=bytecodeInstructionCreateMiscNop();
					break;
				}

				// Inspect previous iteration length and try to improve
				if (instruction->machineCodeLen==3) {
					BytecodeWord len2Addr=(addr>instruction->machineCodeOffset ? addr-1 : addr); // value that addr will have next iteration if we do manage to reduce down to 2 bytes

					// set8 at 2 bytes?
					if (len2Addr<256) {
						// No need to generate proper instruction here - will be handled next iteration in machineCodeLen==2 case.
						instruction->machineCode[0]=bytecodeInstructionCreateMiscNop();
						instruction->machineCode[1]=bytecodeInstructionCreateMiscNop();
						break;
					}

					// inc/dec?
					BytecodeWord ip=instruction->machineCodeOffset+2; // value IP register will have at the time this instruction will be executed (assuming we manage 2 byte instruction)
					if (len2Addr>ip) {
						// inc case
						BytecodeWord jumpDistance=len2Addr-ip;
						if (jumpDistance<=64) {
							// No need to generate proper instruction here - will be handled next iteration in machineCodeLen==2 case.
							instruction->machineCode[0]=bytecodeInstructionCreateMiscNop();
							instruction->machineCode[1]=bytecodeInstructionCreateMiscNop();
							break;
						}
					} else if (len2Addr<ip) {
						// dec case
						BytecodeWord jumpDistance=ip-len2Addr;
						if (jumpDistance<=64) {
							// No need to generate proper instruction here - will be handled next iteration in machineCodeLen==2 case.
							instruction->machineCode[0]=bytecodeInstructionCreateMiscNop();
							instruction->machineCode[1]=bytecodeInstructionCreateMiscNop();
							break;
						}
					} else
						assert(false); // we have len2Addr=ip => addr>machineCodeOffset with len2Addr=addr-1 so addr=machineCodeOffset+machineCodeLen, which should have been handled by trivial case

					// set16 at 3 bytes as last resort
					bytecodeInstructionCreateMiscSet16(instruction->machineCode, BytecodeRegisterIP, addr);
					break;
				} else if (instruction->machineCodeLen==2) {
					// set8 at 2 bytes?
					if (addr<256) {
						BytecodeInstruction2Byte set8Op=bytecodeInstructionCreateMiscSet8(BytecodeRegisterIP, addr);
						instruction->machineCode[0]=(set8Op>>8);
						instruction->machineCode[1]=(set8Op&0xFF);
						break;
					}

					// Otherwise we must be able to do inc/dec (given we managed last time in 2 bytes)
					// Note: we know addr is correct for this instruction being 2 bytes long due to machineCodeLen check above.
					BytecodeWord ip=instruction->machineCodeOffset+instruction->machineCodeLen; // value IP register will have at the time this instruction will be executed
					if (addr>ip) {
						// inc case
						BytecodeWord jumpDistance=addr-ip;
						if (jumpDistance<=64) {
							BytecodeInstruction2Byte incOp=bytecodeInstructionCreateAluIncDecValue(BytecodeInstructionAluTypeInc, BytecodeRegisterIP, jumpDistance);
							instruction->machineCode[0]=(incOp>>8);
							instruction->machineCode[1]=(incOp&0xFF);
							break;
						}
					} else if (addr<ip) {
						// dec case
						BytecodeWord jumpDistance=ip-addr;
						if (jumpDistance<=64) {
							BytecodeInstruction2Byte decOp=bytecodeInstructionCreateAluIncDecValue(BytecodeInstructionAluTypeDec, BytecodeRegisterIP, jumpDistance);
							instruction->machineCode[0]=(decOp>>8);
							instruction->machineCode[1]=(decOp&0xFF);
							break;
						}
					} else
						assert(false); // we have addr=ip => addr=machineCodeOffset+machineCodeLen, but this should have been caught in initial trivial case

					// Internal error - last iteration we were promised a 2 byte instruction but cannot find it this time around
					assert(false);
				} else {
					// machineCodeLen==0 is valid also but is handled in trivial case above
					// otherwise only valid lengths are 3 for set16 and 2 for set8/inc/dec
					assert(false);
				}

				// We should have called 'break' in every case above
				assert(false);
			} break;
			case AssemblerInstructionTypePush8: {
				// This requires the stack register - fail if we cannot use it
				if (program->noStack) {
					printf("error - push8 requires stack register but nostack set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
					return false;
				}

				// Verify src is a valid register
				BytecodeRegister srcReg=assemblerRegisterFromStr(instruction->d.push8.src);
				if (srcReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as src, instead got '%s' (%s:%u '%s')\n", instruction->d.push8.src, line->file, line->lineNum, line->original);
					return false;
				}

				// Create as two instructions: store8 SP srcReg; inc1 SP
				instruction->machineCode[0]=bytecodeInstructionCreateMemory(BytecodeInstructionMemoryTypeStore8, BytecodeRegisterSP, srcReg);

				BytecodeInstruction2Byte inc1Op=bytecodeInstructionCreateAluIncDecValue(BytecodeInstructionAluTypeInc, BytecodeRegisterSP, 1);
				instruction->machineCode[1]=(inc1Op>>8);
				instruction->machineCode[2]=(inc1Op&0xFF);
			} break;
			case AssemblerInstructionTypePop8: {
				// This requires the stack register - fail if we cannot use it
				if (program->noStack) {
					printf("error - pop8 requires stack register but nostack set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
					return false;
				}

				// Verify dest is a valid register
				BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.pop8.dest);
				if (destReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as dest, instead got '%s' (%s:%u '%s')\n", instruction->d.pop8.dest, line->file, line->lineNum, line->original);
					return false;
				}

				// Create as two instructions: dec1 SP; load16 destReg SP
				BytecodeInstruction2Byte dec1Op=bytecodeInstructionCreateAluIncDecValue(BytecodeInstructionAluTypeDec, BytecodeRegisterSP, 1);
				instruction->machineCode[0]=(dec1Op>>8);
				instruction->machineCode[1]=(dec1Op&0xFF);

				instruction->machineCode[2]=bytecodeInstructionCreateMemory(BytecodeInstructionMemoryTypeLoad8, destReg, BytecodeRegisterSP);
			} break;
			case AssemblerInstructionTypeCall: {
				// This requires the stack register - fail if we cannot use it
				if (program->noStack) {
					printf("error - call requires stack register but nostack set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
					return false;
				}

				// Indirect call through a register (e.g. from a table of labels made with dw)?
				BytecodeRegister callReg=assemblerRegisterFromStr(instruction->d.call.label);
				if (callReg!=BytecodeRegisterNB) {
					if (callReg==BytecodeRegisterSP || callReg==BytecodeRegisterIP) {
						printf("error - cannot call through r6 or r7 (%s:%u '%s')\n", line->file, line->lineNum, line->original);
						return false;
					}
					BytecodeInstruction2Byte callOp=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeExtra, callReg, BytecodeRegisterSP, (BytecodeRegister)BytecodeInstructionAluExtraTypeCall);
					instruction->machineCode[0]=(callOp>>8);
					instruction->machineCode[1]=(callOp&0xFF);
					break;
				}

				// Search through instructions looking for the label being defined
				int addr=assemblerGetLabelSymbolAddr(program, instruction->d.call.label);
				if (addr==-1) {
					printf("error - bad call label '%s' (%s:%u '%s')\n", instruction->d.call.label, line->file, line->lineNum, line->original);
					return false;
				}

				// Relative call (3 bytes) if the label is within range. The offset is from the next instruction - if we are still using
				// the 5 byte form, a label after us will move 2 bytes closer once we shrink. Lengths only ever shrink, so once in range a call stays in range.
				int callRelAddr=(instruction->machineCodeLen>3 && addr>(int)instruction->machineCodeOffset ? addr-(int)(instruction->machineCodeLen-3) : addr);
				int callRelOffset=callRelAddr-(int)(instruction->machineCodeOffset+3);
				if (callRelOffset>=BytecodeCallRelOffsetMin && callRelOffset<=BytecodeCallRelOffsetMax) {
					bytecodeInstructionCreateMiscCallRel(instruction->machineCode, callRelOffset);
					instruction->machineCodeInstructions=1;
					break;
				}
				assert(instruction->machineCodeLen>3);

				// This requires the scratch register - fail if we cannot use it
				if (program->noScratch) {
					printf("error - call to a label more than 8 KB away requires scratch register but noscratch set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
					return false;
				}

				// Create instructions (push adjusted IP onto stack and jump into function)
				// set8/16 rS addr
				unsigned setLength=bytecodeInstructionCreateSet(instruction->machineCode, BytecodeRegisterS, addr);

				// call rS rSP
				BytecodeInstruction2Byte callOp=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeExtra, BytecodeRegisterS, BytecodeRegisterSP, (BytecodeRegister)BytecodeInstructionAluExtraTypeCall);
				instruction->machineCode[setLength+0]=(callOp>>8);
				instruction->machineCode[setLength+1]=(callOp&0xFF);
			} break;
			case AssemblerInstructionTypeRet: {
				// This requires the stack register - fail if we cannot use it
				if (program->noStack) {
					printf("error - ret requires stack register but nostack set (%s:%u '%s')\n", line->file, line->lineNum, line->original);
					return false;
				}

				// Create instructions (pop16 to pop ret addr off stack and jump back)
				BytecodeInstruction2Byte pop16Op=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeExtra, BytecodeRegisterIP, BytecodeRegisterSP, (BytecodeRegister)BytecodeInstructionAluExtraTypePop16);
				instruction->machineCode[0]=(pop16Op>>8);
				instruction->machineCode[1]=(pop16Op&0xFF);
			} break;
			case AssemblerInstructionTypeStore8: {
				// Absolute address form?
				if (assemblerRegisterFromStr(instruction->d.store8.dest)==BytecodeRegisterNB) {
					if (!assemblerGenerateAbs(program, instruction, line, BytecodeInstructionMiscTypeStore8Abs, instruction->d.store8.src, instruction->d.store8.dest))
						return false;
					break;
				}

				// Verify dest and src are valid registers
				BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.store8.dest);
				if (destReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as destination address, instead got '%s' (%s:%u '%s')\n", instruction->d.store8.dest, line->file, line->lineNum, line->original);
					return false;
				}

				BytecodeRegister srcReg=assemblerRegisterFromStr(instruction->d.store8.src);
				if (srcReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as src, instead got '%s' (%s:%u '%s')\n", instruction->d.store8.src, line->file, line->lineNum, line->original);
					return false;
				}

				// Create instruction
				instruction->machineCode[0]=bytecodeInstructionCreateMemory(BytecodeInstructionMemoryTypeStore8, destReg, srcReg);
			} break;
			case AssemblerInstructionTypeLoad8: {
				// Absolute address form?
				if (assemblerRegisterFromStr(instruction->d.load8.src)==BytecodeRegisterNB && instruction->d.load8.offset==NULL) {
					if (!assemblerGenerateAbs(program, instruction, line, BytecodeInstructionMiscTypeLoad8Abs, instruction->d.load8.dest, instruction->d.load8.src))
						return false;
					break;
				}

				// Verify dest and src are valid registers
				BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.load8.dest);
				if (destReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as destination, instead got '%s' (%s:%u '%s')\n", instruction->d.load8.dest, line->file, line->lineNum, line->original);
					return false;
				}

				BytecodeRegister srcReg=assemblerRegisterFromStr(instruction->d.load8.src);
				if (srcReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as src address, instead got '%s' (%s:%u '%s')\n", instruction->d.load8.src, line->file, line->lineNum, line->original);
					return false;
				}

				// Offset form?
				if (instruction->d.load8.offset!=NULL) {
					const char *offsetStr=instruction->d.load8.offset;
					bool negative=(offsetStr[0]=='-');
					int offset;
					if (!assemblerResolveValue(program, offsetStr+(negative || offsetStr[0]=='+'), &offset)) {
						printf("error - bad offset '%s' (%s:%u '%s')\n", offsetStr, line->file, line->lineNum, line->original);
						return false;
					}
					if (negative)
						offset=-offset;
					if (offset<BytecodeLoad8OffsetMin || offset>BytecodeLoad8OffsetMax) {
						printf("error - offset must be %i to %i, instead got %i (%s:%u '%s')\n", BytecodeLoad8OffsetMin, BytecodeLoad8OffsetMax, offset, line->file, line->lineNum, line->original);
						return false;
					}
					bytecodeInstructionCreateMiscLoad8Offset(instruction->machineCode, destReg, srcReg, offset, instruction->d.load8.step);
					break;
				}

				// Create instruction
				instruction->machineCode[0]=bytecodeInstructionCreateMemory(BytecodeInstructionMemoryTypeLoad8, destReg, srcReg);
			} break;
			case AssemblerInstructionTypeXchg8: {
				// Verify dest and src are valid registers
				BytecodeRegister addrReg=assemblerRegisterFromStr(instruction->d.xchg8.addrReg);
				if (addrReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as addr reg, instead got '%s' (%s:%u '%s')\n", instruction->d.xchg8.addrReg, line->file, line->lineNum, line->original);
					return false;
				}

				BytecodeRegister srcDestReg=assemblerRegisterFromStr(instruction->d.xchg8.srcDestReg);
				if (srcDestReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as src/dest reg, instead got '%s' (%s:%u '%s')\n", instruction->d.xchg8.srcDestReg, line->file, line->lineNum, line->original);
					return false;
				}

				// Create instruction
				BytecodeInstruction2Byte xchg8Op=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeExtra, addrReg, srcDestReg, (BytecodeRegister)BytecodeInstructionAluExtraTypeXchg8);
				instruction->machineCode[0]=(xchg8Op>>8);
				instruction->machineCode[1]=(xchg8Op&0xFF);
			} break;
			case AssemblerInstructionTypeClz: {
				// Verify dest and src are valid registers
				BytecodeRegister destReg=assemblerRegisterFromStr(instruction->d.clz.destReg);
				if (destReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as dest reg, instead got '%s' (%s:%u '%s')\n", instruction->d.clz.destReg, line->file, line->lineNum, line->original);
					return false;
				}

				BytecodeRegister srcReg=assemblerRegisterFromStr(instruction->d.clz.srcReg);
				if (srcReg==BytecodeRegisterNB) {
					printf("error - expected register (r0-r7) as src reg, instead got '%s' (%s:%u '%s')\n", instruction->d.clz.srcReg, line->file, line->lineNum, line->original);
					return false;
				}

				// Create instruction
				BytecodeInstruction2Byte clzOp=bytecodeInstructionCreateAlu(BytecodeInstructionAluTypeExtra, destReg, srcReg, (BytecodeRegister)BytecodeInstructionAluExtraTypeClz);
				instruction->machineCode[0]=(clzOp>>8);
				instruction->machineCode[1]=(clzOp&0xFF);
			} break;
			case AssemblerInstructionTypeConst:
			break;
			case AssemblerInstructionTypeNop:
				instruction->machineCode[0]=bytecodeInstructionCreateMiscNop();
			break;
		}

		// Check if we have ended up using less bytes than we thought for this instruction.
		if (instruction->machineCodeLen>0 && instruction->type!=AssemblerInstructionTypeDefine) {
			// Calculate actual number of btyes we ended up using for this instruction.
			unsigned actualLen=0;
			while(actualLen<AssemblerInstructionMachineCodeMax) {
				// Hit reserved value indicating end of instructions
				if (instruction->machineCode[actualLen]==ByteCodeIllegalInstructionByte)
					break;

				// Otherwise parse instruction's length and add to running total.
				actualLen+=bytecodeInstructionParseLength(instruction->machineCode+actualLen);
			}

			// Have we saved space since last iteration?
			if (actualLen!=instruction->machineCodeLen) {
				// We have - offsets will need adjusting and code regenerating.
				assert(actualLen<instruction->machineCodeLen);
				instruction->machineCodeLen=actualLen;
				if (changeFlag!=NULL) {
					*changeFlag=true;
					break;
				}
			}
		}
	}

	return true;
}

void assemblerProgramDebugInstructions(const AssemblerProgram *program) {
	assert(program!=NULL);

	printf("Instructions:\n");
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *instruction=&program->instructions[i];
		const AssemblerLine *line=program->lines[instruction->lineIndex];

		printf("	%6u 0x%04X ", i, instruction->machineCodeOffset);
		for(unsigned j=0; j<instruction->machineCodeLen; ++j)
			printf("%02X", instruction->machineCode[j]);
		printf(": ");

		switch(instruction->type) {
			case AssemblerInstructionTypeAllocation:
				printf("allocation membSize=%u, len=%u (%s), totalSize=%u, symbol=%s, ramOffset=%04X (%s:%u '%s')\n", instruction->d.allocation.membSize, instruction->d.allocation.len, instruction->d.allocation.lenStr, instruction->d.allocation.totalSize, instruction->d.allocation.symbol, instruction->d.allocation.ramOffset, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeDefine:
				printf("define membSize=%u, len=%u, totalSize=%u, symbol=%s data=[", instruction->d.define.membSize, instruction->d.define.len, instruction->d.define.totalSize, instruction->d.define.symbol);
				for(unsigned j=0; j<instruction->d.define.len; j++) {
					unsigned value;
					switch(instruction->d.define.membSize) {
						case 1:
							value=instruction->d.define.data[j];
						break;
						case 2:
							value=(((uint16_t)instruction->d.define.data[j*instruction->d.define.membSize])<<8)|(instruction->d.define.data[j*instruction->d.define.membSize+1]);
						break;
						default: assert(false); break; // TODO: handle better
					}
					if (j>0)
						printf(", ");
					printf("%u", value);
					if (instruction->d.define.membSize==1 && isgraph(value))
						printf("=%c", value);
				}
				printf("] (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeMov:
				printf("mov %s=%s (%s:%u '%s')\n", instruction->d.mov.dest, instruction->d.mov.src, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeLabel:
				printf("label %s (%s:%u '%s')\n", instruction->d.label.symbol, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeSyscall:
				if (instruction->d.syscall.id!=NULL)
					printf("syscall %s (%s:%u '%s')\n", instruction->d.syscall.id, line->file, line->lineNum, line->original);
				else
					printf("syscall (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeBranch:
				printf("jmp %s if %s has bit %u clear (%s:%u '%s')\n", instruction->d.branch.label, instruction->d.branch.reg, instruction->d.branch.skipBit, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeClearInstructionCache:
				printf("clricache (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeDebug:
				printf("debug (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeAlu:
				switch(instruction->d.alu.type) {
					case BytecodeInstructionAluTypeInc:
						if (instruction->d.alu.incDecValue==1)
							printf("%s++ (%s:%u '%s')\n", instruction->d.alu.dest, line->file, line->lineNum, line->original);
						else
							printf("%s+=%u (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.incDecValue, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeDec:
						if (instruction->d.alu.incDecValue==1)
							printf("%s-- (%s:%u '%s')\n", instruction->d.alu.dest, line->file, line->lineNum, line->original);
						else
							printf("%s-=%u (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.incDecValue, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeAdd:
						printf("%s=%s+%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeSub:
						printf("%s=%s-%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeMul:
						printf("%s=%s*%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeDiv:
						printf("%s=%s/%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeXor:
						printf("%s=%s^%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeOr:
						printf("%s=%s|%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeAnd:
						printf("%s=%s&%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeCmp:
						printf("%s=cmp(%s,%s) (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeCmpSigned:
						printf("%s=cmps(%s,%s) (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeShiftLeft:
						printf("%s=%s<<%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeShiftRight:
						printf("%s=%s>>%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeSkipCmp:
						printf("skip next if %s %s %s (%s:%u '%s')\n", instruction->d.alu.dest, assemblerSkipCmpData[instruction->d.alu.skipBit].str+4, instruction->d.alu.opB, line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeSkip:
						printf("skip if %s has bit %u set (%s) (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.skipBit, byteCodeInstructionAluCmpBitStrings[instruction->d.alu.skipBit], line->file, line->lineNum, line->original);
					break;
					case BytecodeInstructionAluTypeExtra:
						switch(instruction->d.alu.extraType) {
							case BytecodeInstructionAluExtraTypeNot:
								printf("%s=~%s (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, line->file, line->lineNum, line->original);
							break;
							case BytecodeInstructionAluExtraTypeStore16:
								printf("[%s]=%s (16 bit) (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, line->file, line->lineNum, line->original);
							break;
							case BytecodeInstructionAluExtraTypeLoad16:
								printf("%s=[%s] (16 bit) (%s:%u '%s')\n", instruction->d.alu.dest, instruction->d.alu.opA, line->file, line->lineNum, line->original);
							break;
							case BytecodeInstructionAluExtraTypePush16:
								printf("[r%u]=%s,r%u+=2 (16 bit push) (%s:%u '%s')\n", BytecodeRegisterSP, instruction->d.alu.dest, BytecodeRegisterSP, line->file, line->lineNum, line->original);
							break;
							case BytecodeInstructionAluExtraTypePop16:
								printf("r%u-=2,%s=[r%u] (16 bit pop) (%s:%u '%s')\n", BytecodeRegisterSP, instruction->d.alu.dest, BytecodeRegisterSP, line->file, line->lineNum, line->original);
							break;
							case BytecodeInstructionAluExtraTypeCall:
								// This should never be reached.
								// 'call label' is actually done as pseudo instruction,
								// and alu call is not supported.
								assert(false); // TODO: handle better
							break;
						}
					break;
				}
			break;
			case AssemblerInstructionTypeJmp:
				printf("jmp %s (%s:%u '%s')\n", instruction->d.jmp.addr, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypePush8:
				printf("push8 %s (%s:%u '%s')\n", instruction->d.push8.src, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypePop8:
				printf("pop8 %s (%s:%u '%s')\n", instruction->d.pop8.dest, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeCall:
				printf("call %s (%s:%u '%s')\n", instruction->d.call.label, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeRet:
				printf("ret (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeStore8:
				printf("[%s]=%s (8 bit) (%s:%u '%s')\n", instruction->d.store8.dest, instruction->d.store8.src, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeLoad8:
				printf("%s=[%s] (8 bit) (%s:%u '%s')\n", instruction->d.load8.dest, instruction->d.load8.src, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeXchg8:
				printf("xchg8 *%s %s (%s:%u '%s')\n", instruction->d.xchg8.addrReg, instruction->d.xchg8.srcDestReg, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeClz:
				printf("clz %s %s (%s:%u '%s')\n", instruction->d.clz.destReg, instruction->d.clz.srcReg, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeConst:
				printf("const %s=%u (%s:%u '%s')\n", instruction->d.constSymbol.symbol, instruction->d.constSymbol.value, line->file, line->lineNum, line->original);
			break;
			case AssemblerInstructionTypeNop:
				printf("nop (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			break;
		}
	}
}

bool assemblerProgramWriteMachineCode(const AssemblerProgram *program, const char *path) {
	assert(program!=NULL);
	assert(path!=NULL);

	// Open file
	FILE *file=fopen(path, "w");
	if (file==NULL) {
		printf("Could not open output file '%s' for writing\n", path);
		goto error;
	}

	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *instruction=&program->instructions[i];
		if (fwrite(instruction->machineCode, 1, instruction->machineCodeLen, file)!=instruction->machineCodeLen)
			goto error;
	}

	fclose(file);
	return true;

	error:
	if (file!=NULL)
		fclose(file);
	return false;
}

int assemblerGetAllocationSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	// Search through instructions looking for this symbol being allocated
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *loopInstruction=&program->instructions[i];
		if (loopInstruction->type==AssemblerInstructionTypeAllocation && strcmp(loopInstruction->d.allocation.symbol, symbol)==0)
			return i;
	}

	return -1;
}

int assemblerGetAllocationSymbolAddr(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	int index=assemblerGetAllocationSymbolInstructionIndex(program, symbol);
	if (index==-1)
		return -1;

	return program->instructions[index].d.allocation.ramOffset;
}

int assemblerGetDefineSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	// Search through instructions looking for this symbol being defined
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *loopInstruction=&program->instructions[i];
		if (loopInstruction->type==AssemblerInstructionTypeDefine && strcmp(loopInstruction->d.define.symbol, symbol)==0)
			return i;
	}

	return -1;
}

int assemblerGetDefineSymbolAddr(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	int index=assemblerGetDefineSymbolInstructionIndex(program, symbol);
	if (index==-1)
		return -1;

	// If we are not pointing into another define's data, then return our own address
	if (program->instructions[index].d.define.pointerLineIndex==program->instructions[index].lineIndex)
		return program->instructions[index].machineCodeOffset;

	// However if we are pointing into another define, return its address instead (with an offset)
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *loopInstruction=&program->instructions[i];
		if (loopInstruction->lineIndex==program->instructions[index].d.define.pointerLineIndex) {
			return loopInstruction->machineCodeOffset+program->instructions[index].d.define.pointerOffset;
		}
	}
	return -1; // bad pointer
}

int assemblerGetLabelSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	// Search through instructions looking for this symbol being defined
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *loopInstruction=&program->instructions[i];
		if (loopInstruction->type==AssemblerInstructionTypeLabel && strcmp(loopInstruction->d.label.symbol, symbol)==0)
			return i;
	}

	return -1;
}

int assemblerGetLabelSymbolAddr(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	int index=assemblerGetLabelSymbolInstructionIndex(program, symbol);
	if (index==-1)
		return -1;

	return program->instructions[index].machineCodeOffset;
}

int assemblerGetConstSymbolInstructionIndex(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	// Search through instructions looking for this symbol being defined
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *loopInstruction=&program->instructions[i];
		if (loopInstruction->type==AssemblerInstructionTypeConst && strcmp(loopInstruction->d.constSymbol.symbol, symbol)==0)
			return i;
	}

	return -1;
}

int assemblerGetConstSymbolValue(const AssemblerProgram *program, const char *symbol) {
	assert(program!=NULL);
	assert(symbol!=NULL);

	int index=assemblerGetConstSymbolInstructionIndex(program, symbol);
	if (index==-1)
		return -1;

	return program->instructions[index].d.constSymbol.value;
}

BytecodeRegister assemblerRegisterFromStr(const char *str) {
	if (str==NULL || str[0]!='r' || (str[1]<'0' || str[1]>'7') || str[2]!='\0')
		return BytecodeRegisterNB;
	else
		return str[1]-'0';
}

bool assemblerProgramAddIncludeDir(AssemblerProgram *program, const char *dir) {
	if (program->assemblerIncludeDirsNext>=AssemblerIncludeDirMax)
		return false;
	strcpy(program->assemblerIncludeDirs[program->assemblerIncludeDirsNext++], dir);
	return true;
}

bool assemblerResolveValue(const AssemblerProgram *program, const char *str, int *value) {
	if (str==NULL || str[0]=='\0')
		return false;

	// Number
	if (isdigit(str[0])) {
		char *end;
		long result=strtol(str, &end, 0);
		if (*end!='\0' || result>65535)
			return false;
		*value=result;
		return true;
	}

	// Character constant (as for mov)
	if (str[0]=='\'') {
		size_t len=strlen(str);
		if (len==3 && str[2]=='\'' && str[1]!='\\') {
			*value=(unsigned char)str[1];
			return true;
		}
		if (len==4 && str[1]=='\\' && str[3]=='\'') {
			switch(str[2]) {
				case 'n': *value='\n'; return true;
				case 'r': *value='\r'; return true;
				case 't': *value='\t'; return true;
			}
		}
		return false;
	}

	// Symbols
	int result;
	if ((result=assemblerGetConstSymbolValue(program, str))!=-1 ||
	    (result=assemblerGetAllocationSymbolAddr(program, str))!=-1 ||
	    (result=assemblerGetDefineSymbolAddr(program, str))!=-1 ||
	    (result=assemblerGetLabelSymbolAddr(program, str))!=-1) {
		*value=result;
		return true;
	}

	return false;
}

bool assemblerAluIsImmediate(const AssemblerInstruction *instruction) {
	return (instruction->type==AssemblerInstructionTypeAlu && bytecodeInstructionAluTypeHasImmediateForm(instruction->d.alu.type) &&
	        instruction->d.alu.opB!=NULL && assemblerRegisterFromStr(instruction->d.alu.opB)==BytecodeRegisterNB);
}

bool assemblerAluIsAbs(const AssemblerInstruction *instruction) {
	if (instruction->type!=AssemblerInstructionTypeAlu || instruction->d.alu.type!=BytecodeInstructionAluTypeExtra)
		return false;
	if (instruction->d.alu.extraType==BytecodeInstructionAluExtraTypeLoad16)
		return (assemblerRegisterFromStr(instruction->d.alu.opA)==BytecodeRegisterNB);
	if (instruction->d.alu.extraType==BytecodeInstructionAluExtraTypeStore16)
		return (assemblerRegisterFromStr(instruction->d.alu.dest)==BytecodeRegisterNB);
	return false;
}

bool assemblerGenerateAbs(const AssemblerProgram *program, AssemblerInstruction *instruction, const AssemblerLine *line, BytecodeInstructionMiscType type, const char *regStr, const char *addrStr) {
	BytecodeRegister reg=assemblerRegisterFromStr(regStr);
	if (reg==BytecodeRegisterNB) {
		printf("error - expected register (r0-r7), instead got '%s' (%s:%u '%s')\n", regStr, line->file, line->lineNum, line->original);
		return false;
	}

	int addr;
	if (!assemblerResolveValue(program, addrStr, &addr)) {
		printf("error - expected register (r0-r7) or address, instead got '%s' (%s:%u '%s')\n", addrStr, line->file, line->lineNum, line->original);
		return false;
	}
	if (addr<BytecodeMemoryRamAddr || addr>BytecodeAbsAddrMax) {
		printf("error - absolute address must be in RAM, 0x%04X-0x%04X (e.g. a variable from ab/aw), instead got 0x%04X (%s:%u '%s')\n", BytecodeMemoryRamAddr, BytecodeAbsAddrMax, addr, line->file, line->lineNum, line->original);
		return false;
	}

	bytecodeInstructionCreateMiscAbs(instruction->machineCode, type, reg, addr);
	return true;
}

bool assemblerProgramCheckSkipCmps(const AssemblerProgram *program) {
	for(unsigned i=0; i<program->instructionsNext; ++i) {
		const AssemblerInstruction *instruction=&program->instructions[i];
		if (instruction->type!=AssemblerInstructionTypeAlu || instruction->d.alu.type!=BytecodeInstructionAluTypeSkipCmp)
			continue;

		// Find next instruction, ignoring labels (as for skip)
		unsigned nextIndex=i+1;
		while(nextIndex<program->instructionsNext && program->instructions[nextIndex].type==AssemblerInstructionTypeLabel)
			++nextIndex;
		if (nextIndex>=program->instructionsNext || program->instructions[nextIndex].machineCodeInstructions!=1) {
			const AssemblerLine *line=program->lines[instruction->lineIndex];
			printf("error - compare-and-skip instruction must be followed by an instruction which is a single machine instruction (e.g. not push8, pop8, or a call to a label more than 8 KB away) (%s:%u '%s')\n", line->file, line->lineNum, line->original);
			return false;
		}
	}

	return true;
}

static bool assemblerInstructionIsSkip(const AssemblerInstruction *instruction) {
	return (instruction->type==AssemblerInstructionTypeAlu && (instruction->d.alu.type==BytecodeInstructionAluTypeSkip || instruction->d.alu.type==BytecodeInstructionAluTypeSkipCmp));
}

void assemblerProgramFuseInstructions(AssemblerProgram *program) {
	for(unsigned i=0; i+1<program->instructionsNext; ++i) {
		AssemblerInstruction *instruction=&program->instructions[i];
		AssemblerInstruction *next=&program->instructions[i+1]; // (a label in between would be an instruction of its own, so nothing can jump between the two)

		// Not after a skip, which would skip only the first of the two
		bool afterSkip=false;
		for(int j=(int)i-1; j>=0; --j) {
			if (program->instructions[j].type==AssemblerInstructionTypeLabel)
				continue;
			afterSkip=assemblerInstructionIsSkip(&program->instructions[j]);
			break;
		}
		if (afterSkip)
			continue;

		if (instruction->type==AssemblerInstructionTypeMov && strcmp(instruction->d.mov.dest, "r0")==0 && next->type==AssemblerInstructionTypeSyscall && next->d.syscall.id==NULL) {
			// 'mov r0 id' + 'syscall' with a constant id -> syscall with id
			const char *src=instruction->d.mov.src;
			int value=-1;
			if (isdigit(src[0]))
				assemblerResolveValue(program, src, &value);
			else
				value=assemblerGetConstSymbolValue(program, src);
			if (value<0 || value>BytecodeSyscallIdMax14)
				continue;
			instruction->type=AssemblerInstructionTypeSyscall;
			instruction->d.syscall.id=src; // (points into instruction's modifiedLineCopy)
		} else if (instruction->type==AssemblerInstructionTypeAlu && instruction->d.alu.type==BytecodeInstructionAluTypeSkip && next->type==AssemblerInstructionTypeJmp) {
			// 'skipXX rN' + 'jmp label' -> branch
			const char *reg=instruction->d.alu.dest;
			uint8_t skipBit=instruction->d.alu.skipBit;
			instruction->type=AssemblerInstructionTypeBranch;
			instruction->d.branch.reg=reg;
			instruction->d.branch.skipBit=skipBit;
			instruction->d.branch.label=next->d.jmp.addr; // (points into next's modifiedLineCopy, which we take)
			instruction->extraLineCopy=next->modifiedLineCopy;
			next->modifiedLineCopy=NULL;
		} else
			continue;

		// Remove second instruction
		free(next->modifiedLineCopy);
		free(next->extraLineCopy);
		memmove(next, next+1, (program->instructionsNext-(i+2))*sizeof(AssemblerInstruction));
		--program->instructionsNext;
	}
}

static int assemblerRemoveUnusedSymbolCmp(const void *a, const void *b) {
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

void assemblerProgramRemoveUnused(AssemblerProgram *program) {
	// Code is kept if it can be reached by following the program from its first instruction: falling through to the next instruction
	// (except after ret, or a jmp which no skip just before could skip over), and to any label or define named in a kept instruction
	// (whether as a jump/call target or with its address taken, e.g. 'mov r0 label' for a function pointer). Rather than parsing each
	// instruction's operands, every identifier on the line counts as a reference - which can only keep more than needed. A kept define
	// also keeps the defines on the lines after it (up to the next other instruction), as a table can be split over several lines.
	// Defines in amongst the code do not stop execution falling through them, as they are moved to the end later.
	size_t count=program->instructionsNext;
	if (count==0)
		return;

	// Sorted table of label and define names
	typedef struct { const char *name; unsigned index; } Symbol;
	Symbol *symbols=malloc(count*sizeof(Symbol));
	size_t symbolCount=0;
	for(unsigned i=0; i<count; ++i) {
		const AssemblerInstruction *instruction=&program->instructions[i];
		if (instruction->type==AssemblerInstructionTypeLabel)
			symbols[symbolCount++]=(Symbol){.name=instruction->d.label.symbol, .index=i};
		else if (instruction->type==AssemblerInstructionTypeDefine)
			symbols[symbolCount++]=(Symbol){.name=instruction->d.define.symbol, .index=i};
	}
	qsort(symbols, symbolCount, sizeof(Symbol), assemblerRemoveUnusedSymbolCmp);

	// Mark reachable instructions
	bool *keep=calloc(count, sizeof(bool));
	unsigned *stack=malloc(2*count*sizeof(unsigned)); // each instruction pushes at most 2 others plus its references, but is only expanded once
	size_t stackSize=0, stackMax=2*count;
	stack[stackSize++]=0;
	while(stackSize>0) {
		unsigned i=stack[--stackSize];
		if (keep[i])
			continue;
		keep[i]=true;
		const AssemblerInstruction *instruction=&program->instructions[i];

		// References to labels/defines anywhere in the line
		const char *line=program->lines[instruction->lineIndex]->modified;
		for(const char *c=line; *c!='\0'; ) {
			if (!isalpha((unsigned char)*c) && *c!='_') {
				++c;
				continue;
			}
			const char *start=c;
			while(isalnum((unsigned char)*c) || *c=='_')
				++c;
			char name[256];
			size_t len=c-start;
			if (len>=sizeof(name))
				continue;
			memcpy(name, start, len);
			name[len]='\0';
			const char *key=name;
			const Symbol *symbol=bsearch(&key, symbols, symbolCount, sizeof(Symbol), assemblerRemoveUnusedSymbolCmp);
			if (symbol!=NULL && !keep[symbol->index]) {
				if (stackSize>=stackMax) {
					stackMax*=2;
					stack=realloc(stack, stackMax*sizeof(unsigned));
				}
				stack[stackSize++]=symbol->index;
			}
		}

		// Following instruction
		bool fallThrough;
		if (instruction->type==AssemblerInstructionTypeDefine)
			fallThrough=(i+1<count && program->instructions[i+1].type==AssemblerInstructionTypeDefine); // (data, so only the rest of a table)
		else if (instruction->type==AssemblerInstructionTypeRet || instruction->type==AssemblerInstructionTypeJmp) {
			// A skip can skip up to 8 machine instructions, so only stop if none of the previous 8 instructions is a skip
			fallThrough=false;
			unsigned seen=0;
			for(int j=(int)i-1; j>=0 && seen<8; --j) {
				if (program->instructions[j].type==AssemblerInstructionTypeLabel || program->instructions[j].type==AssemblerInstructionTypeDefine)
					continue;
				if (assemblerInstructionIsSkip(&program->instructions[j])) {
					fallThrough=true;
					break;
				}
				++seen;
			}
		} else
			fallThrough=true;
		unsigned next=i+1;
		if (instruction->type!=AssemblerInstructionTypeDefine) // defines in amongst the code are moved out of the way later (assemblerProgramShiftDefines), so execution passes over them
			while(next<count && program->instructions[next].type==AssemblerInstructionTypeDefine)
				++next;
		if (fallThrough && next<count) {
			if (stackSize>=stackMax) {
				stackMax*=2;
				stack=realloc(stack, stackMax*sizeof(unsigned));
			}
			stack[stackSize++]=next;
		}
	}

	// Remove the rest (except allocations and constants, which take no space in the executable)
	size_t newCount=0;
	for(unsigned i=0; i<count; ++i) {
		AssemblerInstruction *instruction=&program->instructions[i];
		if (keep[i] || instruction->type==AssemblerInstructionTypeAllocation || instruction->type==AssemblerInstructionTypeConst) {
			if (newCount!=i)
				program->instructions[newCount]=*instruction;
			++newCount;
		} else {
			free(instruction->modifiedLineCopy);
			free(instruction->extraLineCopy);
		}
	}
	program->instructionsNext=newCount;

	free(stack);
	free(keep);
	free(symbols);
}
