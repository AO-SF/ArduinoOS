// The fast path of the bytecode VM for the Arduino (see procman.c, which runs any instruction this does not).
//
// uint8_t procManVmRun(BytecodeWord *regs, uint8_t count);
//
// Runs up to count (1-254) instructions of a program that is in flash, with where its flash and RAM are in procManVmState. Returns how many
// are left: 0 if all were run, otherwise regs[7] (IP) is at an instruction which it has not started, and which the caller must run.
// That is so for anything rare (syscalls, dividing by 0, using IP as an operand), and for anything that could fail, such as an address out of range.
//
// While it runs, VM registers 0-6 are in AVR registers r0-r13. The AVR can also read those as memory, at addresses 0-13, so VM register n is
// reached with Y or X = 2*n. IP is kept only as the flash address in RAMPZ:Z.

#include <avr/io.h>

// Register use
#define baseL r14 // lowest 16 bits of the program's address in flash
#define baseH r15
#define count r16
#define limitH r17 // an instruction can be fetched without a further check if ZH is below this
#define ramL r18 // add to a VM address to get the address in RAM (that is, where the process' RAM is, less 0x8000)
#define ramH r19
#define lastL r20 // the last VM address in the process' RAM
#define lastH r21
#define byte0 r22 // instruction's first byte
#define temp r22
#define byte1 r23
#define valL r24
#define valH r25
#define zero YH // Y only ever points to VM registers, so its high byte stays 0

// procManVmState (the order is checked in procman.c)
#define stateRam procManVmState+0
#define stateRamLast procManVmState+2
#define stateBase procManVmState+4
#define stateLast procManVmState+7 // the flash address 2 bytes before the program's end: instructions below this can be fetched whole
#define stateLen procManVmState+10

// Instruction types (these are checked in procman.c)
#define BytecodeAluSub 3
#define BytecodeAluMul 4
#define BytecodeAluDiv 5
#define BytecodeAluXor 6
#define BytecodeAluAnd 8
#define BytecodeAluCmp 9
#define BytecodeAluCmpSigned 14
#define BytecodeExtraNot 0
#define BytecodeExtraStore16 1
#define BytecodeExtraLoad16 2
#define BytecodeExtraPush16 3
#define BytecodeExtraPop16 4
#define BytecodeExtraCall 5
#define BytecodeCondLessThan 2
#define BytecodeCondLessThanSigned 6
#define BytecodeCmpBitEqual 0
#define BytecodeCmpBitEqualZero 1
#define BytecodeCmpBitNotEqual 2
#define BytecodeCmpBitNotEqualZero 3
#define BytecodeCmpBitLessThan 4
#define BytecodeCmpBitLessEqual 5
#define BytecodeCmpBitGreaterThan 6
#define BytecodeCmpBitGreaterEqual 7

#define rampz _SFR_IO_ADDR(RAMPZ)
#define sreg _SFR_IO_ADDR(SREG)

// ptr=2*(VM register in bits 0-2 of from)
.macro regLow ptr, from
	mov \ptr, \from
	lsl \ptr
	andi \ptr, 14
.endm
// ptr=2*(VM register in bits 3-5 of from)
.macro regMid ptr, from
	mov \ptr, \from
	lsr \ptr
	lsr \ptr
	andi \ptr, 14
.endm
// YL=2*(destination of an ALU instruction: bits 6-7 of byte1, then bit 0 of byte0, which is in T)
.macro regDest
	mov YL, byte1
	swap YL
	lsr YL
	andi YL, 6
	bld YL, 3
.endm
// Goes to label if ptr is for IP
.macro ifIp ptr, label
	cpi \ptr, 14
	breq \label
.endm
// Loads and stores of a VM register
.macro getY lo, hi
	ld \lo, Y+
	ld \hi, Y
.endm
.macro putY lo, hi
	st Y+, \lo
	st Y, \hi
.endm
// Turns the VM address in X into one in RAM, or goes to label if that byte (or either of 2 bytes) is not in RAM. X is not changed then.
// The absolute instructions' addresses are never below RAM, so they do not check that.
.macro ramAddr1 label, absolute=0
	cp lastL, XL
	cpc lastH, XH
	brlo \label
	ramAddr \label, \absolute
.endm
.macro ramAddr2 label, absolute=0
	cp XL, lastL
	cpc XH, lastH
	brsh \label
	ramAddr \label, \absolute
.endm
.macro ramAddr label, absolute
	.if \absolute==0
	sbrs XH, 7
	rjmp \label
	.endif
	add XL, ramL
	adc XH, ramH
.endm

.section .progmem.gcc_vmrun, "ax", @progbits // in the lowest 128 KB of flash, as ijmp needs
.global procManVmRun
.type procManVmRun, @function

// The type of instructions 0xC0-0xFF, by their first byte (bit 0 of an ALU instruction is part of its destination)
.p2align 7
table:
	.rept 8 // 0xC0: nop, syscall and other rare ones
	rjmp rare
	.endr
	rjmp immediate0 // 0xC8
	rjmp immediate4
	rjmp immediate8
	rjmp immediate12
	rjmp load8Abs // 0xCC
	rjmp load16Abs
	rjmp store8Abs
	rjmp store16Abs
	.rept 8 // 0xD0
	rjmp set8
	.endr
	.rept 7 // 0xD8
	rjmp set16
	.endr
	rjmp jump
	.irp type, inc, dec, add, sub, mul, div, xor, or, and, cmp, shl, shr, skip, extra, cmpSigned, skipCmp // 0xE0
	rjmp \type
	rjmp \type
	.endr

rare:
	movw ZL, valL
	rjmp leave2

// Leaves an instruction to the caller, of which this many bytes were fetched
leave3:
	sbiw ZL, 1
leave2:
	sbiw ZL, 1
leave1:
	sbiw ZL, 1
leave0:
	// Store the VM registers
	sub ZL, baseL
	sbc ZH, baseH
	movw r14, ZL
	mov valL, count
	pop ZH
	pop ZL
	.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
	st Z+, r\n
	.endr
	.irp n, 29,28,17,16,15,14,13,12,11,10,9,8,7,6,5,4,3,2
	pop r\n
	.endr
	clr r1
	ret

procManVmRun:
	.irp n, 2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,28,29
	push r\n
	.endr
	push valL
	push valH
	mov count, byte0
	inc count
	movw XL, valL
	.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13
	ld r\n, X+
	.endr
	ld ZL, X+
	ld ZH, X
	clr zero
	lds ramL, stateRam
	lds ramH, stateRam+1
	lds lastL, stateRamLast
	lds lastH, stateRamLast+1
	lds baseL, stateBase
	lds baseH, stateBase+1
	movw XL, ZL
	ldi limitH, 0
	// falls through

// IP=X. The new address is checked in full (as limitH is 0) if it is in another 64 KB of flash.
jumpX:
	add XL, baseL
	adc XH, baseH
	movw ZL, XL
	lds temp, stateBase+2
	adc temp, zero
	in valL, rampz
	cp temp, valL
	breq next
	out rampz, temp
newBank:
	ldi limitH, 0

next:
	dec count
	breq done0
	cp ZH, limitH
	brsh edge
fetch:
	elpm byte0, Z+
	cpi byte0, 0xC0
	brlo memory
	elpm byte1, Z+
	movw valL, ZL
	ldi ZH, pm_hi8(table)
	mov ZL, byte0
	subi ZL, pm_lo8(-(table-0x180))
	ijmp

done0:
	rjmp leave0

// Near the end of the program, or of 64 KB of flash, or just after a jump to another 64 KB: check in full, and set limitH again
edge:
	rcall checkEdge
	brlo fetch
	rjmp leave0
// Returns with carry set if an instruction can be fetched from RAMPZ:Z
checkEdge:
	lds valL, stateLast
	lds valH, stateLast+1
	lds XL, stateLast+2
	in XH, rampz
	ldi limitH, 0
	cp ZL, valL
	cpc ZH, valH
	cpc XH, XL
	brsh 2f
	cp XH, XL
	breq 1f
	ldi valH, 0xFF // the program's end is in the next 64 KB
1:	cpi ZH, 0xFF // the next instruction could be in the next 64 KB, so check that one too
	breq 2f
	mov limitH, valH
	lds valH, stateLast+1
2:	cp ZL, valL
	cpc ZH, valH
	cpc XH, XL
	ret

////////////////////////////////////////////////////////////////////////////////
// 1 byte: load8, store8 and set4
////////////////////////////////////////////////////////////////////////////////

memory:
	sbrc byte0, 7
	rjmp set4
	sbrc byte0, 6
	rjmp store8

	// load8
	regLow YL, byte0
	ifIp YL, leave1b
	getY XL, XH
	regMid YL, byte0
	ifIp YL, leave1b
	ramAddr1 load8Flash
	ld valL, X
	putY valL, zero
	rjmp next
load8Flash:
	rcall readFlash
	brsh leave1b
	putY valL, zero
	rjmp next

store8:
	regMid YL, byte0
	ifIp YL, leave1b
	getY XL, XH
	regLow YL, byte0
	ifIp YL, leave1b
	ramAddr1 leave1b
	ld valL, Y
	st X, valL
	rjmp next

leave1b:
	rjmp leave1

set4:
	mov YL, byte0
	swap YL
	andi YL, 3
	lsl YL
	andi byte0, 15
	putY byte0, zero
	rjmp next

// valL:valH=the 2 bytes at VM address X, or carry is clear if it is not in the program. Changes temp.
readFlash:
	lds valL, stateLen
	lds valH, stateLen+1
	cp XL, valL
	cpc XH, valH
	brsh 1f
	push ZL
	push ZH
	in temp, rampz
	movw ZL, XL
	add ZL, baseL
	adc ZH, baseH
	lds valL, stateBase+2
	adc valL, zero
	out rampz, valL
	elpm valL, Z+
	elpm valH, Z
	out rampz, temp
	pop ZH
	pop ZL
	sec
1:	ret
// As readFlash, but clear if either byte is not in the program
readFlash2:
	adiw XL, 1 // (if this gives 0, readFlash will fail)
	rcall 2f
	brsh 1b
	sbiw XL, 1
	rjmp readFlash
2:	lds valL, stateLen
	lds valH, stateLen+1
	cp XL, valL
	cpc XH, valH
	ret

////////////////////////////////////////////////////////////////////////////////
// 2 or 3 bytes: set8, set16 and jump, absolute loads and stores
////////////////////////////////////////////////////////////////////////////////

leave2b:
	rjmp leave2

set8:
	movw ZL, valL
	regLow YL, byte0
	ifIp YL, leave2b
	putY byte1, zero
	rjmp next

set16:
	movw ZL, valL
	regLow YL, byte0
	elpm temp, Z+
	putY temp, byte1
	rjmp next

jump:
	movw ZL, valL
	elpm XL, Z
	mov XH, byte1
	rjmp jumpX

// X=address, YL=2*register
.macro absolute
	movw ZL, valL
	elpm XL, Z+
	mov XH, byte1
	andi XH, 0x1F
	ori XH, 0x80
	mov YL, byte1
	swap YL
	andi YL, 14
	ifIp YL, leave3b
.endm

load8Abs:
	absolute
	ramAddr1 leave3b, 1
	ld valL, X
	putY valL, zero
	rjmp next

load16Abs:
	absolute
	ramAddr2 leave3b, 1
	ld valH, X+
	ld valL, X
	putY valL, valH
	rjmp next

leave3b:
	rjmp leave3

store8Abs:
	absolute
	ramAddr1 leave3b, 1
	ld valL, Y
	st X, valL
	rjmp next

store16Abs:
	absolute
	ramAddr2 leave3b, 1
	getY valL, valH
	st X+, valH
	st X, valL
	rjmp next

////////////////////////////////////////////////////////////////////////////////
// ALU with a constant (3 bytes): bits 6-7 of byte1 are the rest of the type
////////////////////////////////////////////////////////////////////////////////

// temp=third byte
.macro immediate
	movw ZL, valL
	elpm temp, Z+
.endm
// val=operand A, YL=2*destination
.macro immOperands label
	regLow YL, byte1
	ifIp YL, \label
	getY valL, valH
	regMid YL, byte1
	ifIp YL, \label
.endm

immediate0:
	immediate
	sbrc byte1, 7
	rjmp 1f
	sbrs byte1, 6
	rjmp callRel
	rjmp branchBitClear
1:	immOperands leave3b
	sbrc byte1, 6
	rjmp 1f
	add valL, temp
	adc valH, zero
	putY valL, valH
	rjmp next
1:	sub valL, temp
	sbc valH, zero
	putY valL, valH
	rjmp next

leave3d:
	rjmp leave3

immediate4:
	immediate
	immOperands leave3d
	sbrs byte1, 7
	rjmp 2f
	sbrc byte1, 6
	rjmp 1f
	eor valL, temp
	putY valL, valH
	rjmp next
1:	or valL, temp
	putY valL, valH
	rjmp next
2:	sbrc byte1, 6
	rjmp 1f
	mov XL, temp
	ldi XH, 0
	rjmp multiply
1:	mov XL, temp
	ldi XH, 0
	tst temp
	breq leave3d // dividing by 0
	rjmp divide

immediate8:
	immediate
	immOperands leave3d
	sbrc byte1, 7
	rjmp 2f
	sbrc byte1, 6
	rjmp 1f
	and valL, temp
	putY valL, zero
	rjmp next
1:	mov XL, temp
	ldi XH, 0
	rjmp compare
2:	sbrc byte1, 6
	rjmp shiftRight
1:	rjmp shiftLeft

// Bits 6-7 are 1 or 3 for the common ones here
immediate12:
	immediate
	sbrs byte1, 6
	rjmp leave3 // syscall or signed compare
	sbrc byte1, 7
	rjmp skipCmpImm

	// load8 with an offset. Bits 0-6 of temp are a signed offset, and bit 7 is set if the address is to be kept.
	regLow YL, byte1
	ifIp YL, leave3c
	getY XL, XH
	mov valL, temp
	andi valL, 0x7F
	sbrc valL, 6
	rjmp 2f
	add XL, valL
	adc XH, zero
1:	regMid YL, byte1
	ifIp YL, leave3c
	sbrc temp, 7
	rjmp load8Step
	ramAddr1 load8OffsetFlash
	ld valL, X
	putY valL, zero
	rjmp next
2:	ori valL, 0x80
	add XL, valL
	adc XH, zero
	subi XH, 1
	rjmp 1b
load8OffsetFlash:
	rcall readFlash
	brsh leave3c
	putY valL, zero
	rjmp next
load8Step:
	ramAddr1 load8StepFlash
	ld valL, X
	sub XL, ramL
	sbc XH, ramH
1:	regLow temp, byte1
	eor YL, temp // swap
	eor temp, YL
	eor YL, temp
	putY XL, XH
	mov YL, temp
	putY valL, zero
	rjmp next
load8StepFlash:
	rcall readFlash
	brlo 1b
leave3c:
	rjmp leave3

// Pushes the address of the next instruction, then adds the signed 14 bit offset in byte1:temp to IP
callRel:
	movw XL, r12
	ramAddr2 leave3c
	movw valL, ZL
	sub valL, baseL
	sbc valH, baseH
	st X+, valH
	st X, valL
	ldi YL, 2
	add r12, YL
	adc r13, zero
	movw XL, valL
	sbrc byte1, 5
	ori byte1, 0xC0
	add XL, temp
	adc XH, byte1
	rjmp jumpX

// Adds the signed offset in temp to IP if a bit is clear
branchBitClear:
	regMid YL, byte1
	ifIp YL, leave3c
	ld valL, Y
	sbrc byte1, 2
	swap valL
	sbrc byte1, 1
	lsr valL
	sbrc byte1, 1
	lsr valL
	sbrc byte1, 0
	lsr valL
	sbrc valL, 0
	rjmp next
	sbrc temp, 7
	rjmp 1f
	add ZL, temp
	adc ZH, zero
	brcs nextBank
	rjmp next
1:	movw XL, ZL // backwards, so it must be checked that this is not to before the program's start
	sub XL, baseL
	sbc XH, baseH
	add XL, temp
	adc XH, zero
	subi XH, 1
	rjmp jumpX

nextBank:
	in valL, rampz
	inc valL
	out rampz, valL
	rjmp newBank

skipCmpImm:
	regLow YL, byte1
	ifIp YL, leave3c
	getY valL, valH
	cp valL, temp
	cpc valH, zero
	in valL, sreg
	mov YL, byte1
	lsr YL
	lsr YL
	lsr YL
	andi YL, 7
	ldi temp, 3
	// falls through

// Skips the next instruction if the condition in YL holds (a BytecodeInstructionSkipCmpCond), given valL=SREG after comparing A with B.
// temp=length of the instruction that is running.
skipIf:
	cpi YL, BytecodeCondLessThan
	brsh 1f
	sbrc valL, SREG_Z // equal: 0 becomes 1, which holds, and 1 becomes 2, which does not
	inc YL
	sbrc YL, 0
	rjmp skipOne
	rjmp next
1:	cpi YL, BytecodeCondLessThanSigned
	brlo 2f
	sbrc valL, SREG_S // less when signed: likewise
	inc YL
	sbrc YL, 0
	rjmp skipOne
	rjmp next
2:	sbrc valL, SREG_Z // equal: less or equal (3) and greater or equal (5) hold
	rjmp 3f
	sbrc valL, SREG_C // less: 2 and 3 hold, and become 6 and 7. Otherwise 4 and 5 hold. So bit 2 is set if it holds.
	subi YL, -4
	sbrc YL, 2
	rjmp skipOne
	rjmp next
3:	sbrs YL, 0
	rjmp next
	// falls through

// Skips an instruction. temp=length of the instruction that is running.
skipOne:
	cp ZH, limitH
	brsh skipEdge
skipFetch:
	elpm valL, Z+
	cpi valL, 0xC8
	brlo 1f
	elpm valH, Z+
	cpi valL, 0xE0
	brsh 1f
	sbrc valL, 3 // 0xC8-0xCF and 0xD8-0xDF have 3 bytes, 0xD0-0xD7 have 2
	elpm valH, Z+
1:	rjmp next
skipEdge:
	rcall checkEdge
	brlo skipFetch
	sub ZL, temp
	sbc ZH, zero
	rjmp leave0

////////////////////////////////////////////////////////////////////////////////
// ALU (2 bytes): bits 6-7 of byte1 are the destination, with bit 0 of byte0. Bits 3-5 are A and 0-2 B.
////////////////////////////////////////////////////////////////////////////////

inc:
	movw ZL, valL
	bst byte0, 0
	regDest
	andi byte1, 63
	ifIp YL, incIp
	getY valL, valH
	adc valL, byte1 // adds 1 more, as ifIp set the carry
	adc valH, zero
	st Y, valH
	st -Y, valL
	rjmp next
incIp:
	sec
	adc ZL, byte1
	adc ZH, zero
	brcs 1f
	rjmp next
1:	rjmp nextBank

dec:
	movw ZL, valL
	bst byte0, 0
	regDest
	andi byte1, 63
	ifIp YL, decIp
	getY valL, valH
	sbc valL, byte1 // likewise
	sbc valH, zero
	st Y, valH
	st -Y, valL
	rjmp next
decIp:
	movw XL, ZL
	sub XL, baseL
	sbc XH, baseH
	sec
	sbc XL, byte1
	sbc XH, zero
	rjmp jumpX

// val=A, X=B, YL=2*destination
.macro operands label
	movw ZL, valL
	bst byte0, 0
	regMid YL, byte1
	ifIp YL, \label
	getY valL, valH
	regLow YL, byte1
	ifIp YL, \label
	getY XL, XH
	regDest
	ifIp YL, \label
.endm

add:
	operands leave2f
	add valL, XL
	adc valH, XH
	putY valL, valH
	rjmp next
leave2f:
	rjmp leave2

or:
	operands leave2f
	or valL, XL
	or valH, XH
	putY valL, valH
	rjmp next

// The rarer types share this
sub:
and:
xor:
mul:
div:
shl:
shr:
cmp:
cmpSigned:
	operands leave2h
	andi byte0, 0x1E // twice the type
	cpi byte0, 2*BytecodeAluSub
	breq doSub
	cpi byte0, 2*BytecodeAluAnd
	breq doAnd
	cpi byte0, 2*BytecodeAluXor
	breq doXor
	cpi byte0, 2*BytecodeAluMul
	breq multiply
	cpi byte0, 2*BytecodeAluDiv
	breq doDiv
	cpi byte0, 2*BytecodeAluCmp
	brne 1f
	rjmp compare
1:	cpi byte0, 2*BytecodeAluCmpSigned
	brne 1f
	rjmp compareSigned
1:	bst byte0, 1 // set for shr
	mov temp, XL
	cpse XH, zero
	ldi temp, 16
	brtc 1f
	rjmp shiftRight
1:	rjmp shiftLeft
leave2h:
	rjmp leave2
doSub:
	sub valL, XL
	sbc valH, XH
	putY valL, valH
	rjmp next
doAnd:
	and valL, XL
	and valH, XH
	putY valL, valH
	rjmp next
doXor:
	eor valL, XL
	eor valH, XH
	putY valL, valH
	rjmp next

doDiv:
	mov temp, XL
	or temp, XH
	breq leave2h // dividing by 0
	// falls through

// val=val/X, for X which is not 0. The remainder is in temp:byte1, and val gives up a bit of A as it takes in each bit of the result (inverted).
divide:
	push limitH // used to count the bits
	ldi limitH, 17
	sub temp, temp // (also clears the carry)
	mov byte1, temp
	rjmp 2f
1:	rol temp
	rol byte1
	cp temp, XL
	cpc byte1, XH
	brcs 2f
	sub temp, XL
	sbc byte1, XH // (leaves the carry clear)
2:	rol valL
	rol valH
	dec limitH
	brne 1b
	com valL
	com valH
	pop limitH
	putY valL, valH
	rjmp next

multiply:
	movw temp, r0 // (and byte1) mul changes r0:r1
	mul valH, XL
	mov valH, r0
	mul valL, XH
	add valH, r0
	mul valL, XL
	mov valL, r0
	add valH, r1
	movw r0, temp
	putY valL, valH
	rjmp next

compareSigned:
	set
	rjmp 1f
compare:
	clt
1:	ldi byte1, 1<<BytecodeCmpBitEqualZero
	mov temp, valL
	or temp, valH
	breq 1f
	ldi byte1, 1<<BytecodeCmpBitNotEqualZero
1:	brtc 1f
	subi valH, 0x80 // flips the sign bits, so that an unsigned comparison is right
	subi XH, 0x80
1:	cp valL, XL
	cpc valH, XH
	breq 2f
	brlo 1f
	ori byte1, (1<<BytecodeCmpBitNotEqual)|(1<<BytecodeCmpBitGreaterThan)|(1<<BytecodeCmpBitGreaterEqual)
	rjmp 3f
1:	ori byte1, (1<<BytecodeCmpBitNotEqual)|(1<<BytecodeCmpBitLessThan)|(1<<BytecodeCmpBitLessEqual)
	rjmp 3f
2:	ori byte1, (1<<BytecodeCmpBitEqual)|(1<<BytecodeCmpBitLessEqual)|(1<<BytecodeCmpBitGreaterEqual)
3:	putY byte1, zero
	rjmp next

// Shifts val by temp
shiftLeft:
	cpi temp, 8
	brlo 1f
	mov valH, valL
	ldi valL, 0
	subi temp, 8
	cpi temp, 8
	brlo 1f
	ldi valH, 0
	rjmp 3f
1:	tst temp
	breq 3f
2:	lsl valL
	rol valH
	dec temp
	brne 2b
3:	putY valL, valH
	rjmp next
shiftRight:
	cpi temp, 8
	brlo 1f
	mov valL, valH
	ldi valH, 0
	subi temp, 8
	cpi temp, 8
	brlo 1f
	ldi valL, 0
	rjmp 3f
1:	tst temp
	breq 3f
2:	lsr valH
	ror valL
	dec temp
	brne 2b
3:	putY valL, valH
	rjmp next

leave2d:
	rjmp leave2

// Skips 1-8 instructions if a bit is set. More than one is left to the caller.
skip:
	movw ZL, valL
	bst byte0, 0
	regDest
	ifIp YL, leave2d
	ld valL, Y
	sbrc byte1, 5
	swap valL
	sbrc byte1, 4
	lsr valL
	sbrc byte1, 4
	lsr valL
	sbrc byte1, 3
	lsr valL
	sbrs valL, 0
	rjmp next
	andi byte1, 7
	brne leave2d
	ldi temp, 2
	rjmp skipOne

skipCmp:
	movw ZL, valL
	bst byte0, 0
	regMid YL, byte1
	ifIp YL, leave2i
	getY valL, valH
	regLow YL, byte1
	ifIp YL, leave2i
	getY XL, XH
	cp valL, XL
	cpc valH, XH
	in valL, sreg
	regDest
	lsr YL
	ldi temp, 2
	rjmp skipIf

////////////////////////////////////////////////////////////////////////////////
// 'Extra' ALU instructions: B is the type
////////////////////////////////////////////////////////////////////////////////

leave2i:
	rjmp leave2

extra:
	movw ZL, valL
	bst byte0, 0
	regMid YL, byte1
	ifIp YL, leave2i
	getY valL, valH // A
	mov byte0, byte1
	andi byte0, 7
	cpi byte0, BytecodeExtraPush16
	breq push16
	cpi byte0, BytecodeExtraLoad16
	brne 1f
	rjmp load16
1:	cpi byte0, BytecodeExtraPop16
	brne 1f
	rjmp pop16
1:	cpi byte0, BytecodeExtraStore16
	brne 1f
	rjmp store16
1:	cpi byte0, BytecodeExtraCall
	brne 1f
	rjmp call
1:	cpi byte0, BytecodeExtraNot
	brne leave2g
	regDest
	ifIp YL, leave2g
	com valL
	com valH
	putY valL, valH
	rjmp next

leave2g:
	rjmp leave2

push16:
	regDest
	ifIp YL, leave2e
	getY XL, XH
	ramAddr2 leave2e
	st X+, valH
	st X+, valL
	sub XL, ramL
	sbc XH, ramH
	st Y, XH
	st -Y, XL
	rjmp next

store16:
	regDest
	ifIp YL, leave2e
	getY XL, XH
	ramAddr2 leave2e
	st X+, valH
	st X, valL
	rjmp next

load16:
	regDest
	ifIp YL, leave2e
	movw XL, valL
	ramAddr2 1f
	ld valH, X+
	ld valL, X
	putY valL, valH
	rjmp next
1:	rcall readFlash2
	brsh leave2e
	putY valH, valL // (most significant byte first)
	rjmp next

leave2e:
	rjmp leave2

// YL is still at the high byte of A in these two
pop16:
	movw XL, valL
	sbiw XL, 2
	movw valL, XL
	ramAddr2 leave2e
	st Y, valH
	st -Y, valL
	ld valH, X+
	ld valL, X
	regDest
	ifIp YL, 1f
	putY valL, valH
	rjmp next
1:	movw XL, valL // return
	rjmp jumpX

call:
	movw XL, valL
	ramAddr2 leave2e
	mov byte0, YL
	regDest
	ifIp YL, leave2e
	eor YL, byte0 // swap
	eor byte0, YL
	eor YL, byte0
	adiw valL, 2
	st Y, valH
	st -Y, valL
	sub ZL, baseL
	sbc ZH, baseH
	st X+, ZH
	st X, ZL
	mov YL, byte0
	getY XL, XH
	rjmp jumpX

.size procManVmRun, .-table
