// Checks that the assembly in src/kernel/vmrun.S does exactly what the C in procManProcessExecInstructionFast does: runs both on random
// programs, the assembly in simavr, and compares the registers, RAM and number of instructions run. Built and run by tests/checkvmrun.
// Usage: vmrun ELF [programs] [seed]
#include "../../src/kernel/procman.c"
#include <simavr/sim_avr.h>
#include <simavr/sim_elf.h>

#define FlashSize 0x40000u
#define CodeStart 0x8000u // programs are put at and above this, clear of the assembly
#define RamStart 0x1000u
#define RamRegs 0x0800u
#define RamStack 0x21F0u

static uint64_t rngState;
static uint32_t rnd(uint32_t n) {
	rngState^=rngState<<13; rngState^=rngState>>7; rngState^=rngState<<17;
	return (uint32_t)((rngState*0x2545F4914F6CDD1DULL)>>32)%n;
}

static uint32_t symbol(const elf_firmware_t *fw, const char *name) {
	for(int i=0; i<fw->symbolcount; ++i)
		if (strcmp(fw->symbol[i]->symbol, name)==0)
			return fw->symbol[i]->addr;
	fprintf(stderr, "vmrun: no symbol %s\n", name);
	exit(2);
}

// A random instruction, with every type about as likely. Registers other than IP are chosen more often for operands.
static uint8_t randomByte0(void) {
	switch(rnd(8)) {
		case 0: return rnd(0x40);
		case 1: return 0x40+rnd(0x40);
		case 2: return 0x80+rnd(0x40);
		case 3: return 0xC0+rnd(rnd(4) ? 32 : 8);
		case 4: return 0xC8+rnd(8);
		default: return 0xE0+rnd(32);
	}
}

static uint16_t randomWord(uint16_t ramLen, uint16_t flashLen) {
	switch(rnd(9)) {
		case 0: return rnd(0x10000);
		case 8: return BytecodeMemoryRamAddr+0xFC+rnd(6); // (carries into the high byte)
		case 1: return rnd(20)-4;
		case 2: return rnd(256);
		case 3: return BytecodeMemoryRamAddr+ramLen-3+rnd(6);
		case 4: return flashLen-3+rnd(6);
		case 5: return rnd(flashLen);
		default: return BytecodeMemoryRamAddr+rnd(ramLen);
	}
}

// Instructions which the assembly may leave to the caller, although the C could run them
static bool mayLeave(const uint8_t *in) {
	if (in[0]<0x40) return ((in[0]&7)==7 || (in[0]>>3)==7); // IP as an operand
	if (in[0]<0x80) return ((in[0]&7)==7 || ((in[0]>>3)&7)==7);
	if (in[0]<0xC0) return false;
	if (in[0]==0xC0 || in[0]==0xD7) return true; // nop, set8 of IP
	if (in[0]>=0xCC && in[0]<0xD0) return (in[1]>>5)==7;
	if (in[0]>=0xD0 && in[0]<0xE0) return false;
	if (in[0]>=0xC8 && in[0]<0xCC) {
		uint8_t type=((in[0]&1)<<2)|((in[0]&2)<<2)|(in[1]>>6);
		if (type==5 || type==14) return true; // division, signed compare
		if (type==0) return false;
		if (type==1) return ((in[1]>>3)&7)==7;
		return (in[1]&7)==7 || (((in[1]>>3)&7)==7 && type!=15);
	}
	uint8_t type=(in[0]>>1)&15, dest=(in[1]>>6)|((in[0]&1)<<2), a=(in[1]>>3)&7, b=in[1]&7;
	if (type<2) return false;
	if (type==5) return true;
	if (type==12) return dest==7 || b!=0;
	if (type==13) return a==7 || (dest==7 && b!=4);
	if (type==15) return a==7 || b==7;
	return dest==7 || a==7 || b==7;
}

int main(int argc, char **argv) {
	elf_firmware_t fw={{0}};
	if (argc<2 || elf_read_firmware(argv[1], &fw)!=0) {
		fprintf(stderr, "usage: vmrun ELF [programs] [seed]\n");
		return 2;
	}
	long programs=(argc>2 ? atol(argv[2]) : 200000);
	rngState=(argc>3 ? strtoull(argv[3], NULL, 0) : 1)*0x9E3779B97F4A7C15ULL+1;
	uint32_t run=symbol(&fw, "procManVmRun"), state=symbol(&fw, "procManVmState")&0xFFFF;
	avr_t *avr=avr_make_mcu_by_name("atmega2560");
	avr_init(avr);
	fw.frequency=16000000;
	avr_load_firmware(avr, &fw);
	if (run>=CodeStart || symbol(&fw, "_etext")>=CodeStart) {
		fprintf(stderr, "vmrun: the code is too high\n");
		return 2;
	}

	static ProcManProcess process;
	static ProcManProcessProcData procData;
	static ProcManPrefetchData pd;
	static uint8_t ram[512], ramStart[sizeof(ram)], ramBefore[sizeof(ram)];
	uint64_t instructions=0, left0=0, cycles=0;
	static uint64_t byType[256];
	for(long p=0; p<programs; ++p) {
		// Program: often across a 64 KB boundary, or ending just after or before one
		uint16_t flashLen=(rnd(4) ? 3+rnd(600) : 3+rnd(BytecodeMemoryProgmemSize-2));
		uint32_t bank=0x10000u*(1+rnd(3)), base;
		switch(rnd(4)) {
			case 0: base=bank-rnd(flashLen+1); break;
			case 1: base=bank-flashLen-3+rnd(6); break;
			case 2: base=bank-3+rnd(6); break;
			default: base=CodeStart+rnd(FlashSize-CodeStart-flashLen); break;
		}
		if (rnd(8)==0) // the low 16 bits are like an address in RAM, so using them by mistake shows
			base=0x10000u*rnd(4)+BytecodeMemoryRamAddr+rnd(400);
		if (base<CodeStart)
			base=CodeStart;
		if (base+flashLen>FlashSize)
			base=FlashSize-flashLen;
		uint16_t ip=(rnd(4) ? rnd(flashLen) : (rnd(2) ? flashLen-1-rnd(flashLen<40 ? flashLen : 40) : randomWord(10, flashLen)));
		uint8_t *code=avr->flash+base;
		for(uint32_t i=0; i<flashLen; ++i)
			code[i]=(rnd(3) ? randomByte0() : rnd(256));
		// Most jumps would otherwise leave the program
		for(int i=0; i<4; ++i) {
			uint16_t at=rnd(flashLen), to=rnd(flashLen);
			if (at+3<=flashLen) {
				code[at]=0xDF;
				code[at+1]=to>>8;
				code[at+2]=to;
			}
		}

		// State
		uint16_t ramLen=(rnd(8)==0 ? rnd(3) : 1+rnd(400));
		uint8_t ramOffset=rnd(32);
		for(unsigned i=0; i<sizeof(ram); ++i)
			ram[i]=ramStart[i]=rnd(256);
		for(int i=0; i<7; ++i)
			procData.regs[i]=randomWord(ramLen ? ramLen : 1, flashLen);
		procData.regs[7]=ip;
		pd.flashState=ProcManPrefetchFlashYes;
		pd.flashAddr=(KernelFsFlashAddr)code;
		pd.flashLen=flashLen;
		pd.ram=ram+ramOffset;
		pd.ramLen=ramLen;
		uint8_t count=1+rnd(rnd(4) ? 12 : 254);

		// Such programs end early, so usually replace each instruction which cannot run, or which the assembly may leave, as it is reached
		if (rnd(8)) {
			BytecodeWord regsStart[8];
			memcpy(regsStart, procData.regs, sizeof(regsStart));
			for(int done=0, tries=0; done<count && tries<400; ++tries) {
				uint16_t at=procData.regs[7];
				if (at>=flashLen-2)
					break;
				BytecodeWord regsBefore[8];
				memcpy(regsBefore, procData.regs, sizeof(regsBefore));
				memcpy(ramBefore, ram, sizeof(ram));
				uint8_t codeBefore[3];
				memcpy(codeBefore, code+at, 3);
				if ((!mayLeave(codeBefore) || rnd(20)==0) && procManProcessExecInstructionFast(&process, &procData, codeBefore[0], codeBefore[1], codeBefore[2], &pd, at)==ProcManFastResultDone && procData.regs[7]<flashLen-2) {
					++done;
					continue;
				}
				memcpy(procData.regs, regsBefore, sizeof(regsBefore));
				memcpy(ram, ramBefore, sizeof(ram));
				if (rnd(20)==0)
					break; // so that some programs reach one
				code[at]=randomByte0();
				code[at+1]=rnd(256);
				code[at+2]=(rnd(2) ? rnd(256) : rnd(16));
			}
			memcpy(procData.regs, regsStart, sizeof(regsStart));
			memcpy(ram, ramStart, sizeof(ram));
		}

		// Assembly
		memcpy(avr->data+RamStart, ram, sizeof(ram));
		for(int i=0; i<8; ++i) {
			avr->data[RamRegs+2*i]=procData.regs[i];
			avr->data[RamRegs+2*i+1]=procData.regs[i]>>8;
		}
		uint8_t *s=avr->data+state;
		uint16_t ramAddr=RamStart+ramOffset-BytecodeMemoryRamAddr, ramLast=BytecodeMemoryRamAddr-1+ramLen;
		uint32_t last=base+flashLen-2;
		uint8_t stateBytes[12]={ramAddr, ramAddr>>8, ramLast, ramLast>>8, base, base>>8, base>>16, last, last>>8, last>>16, flashLen, flashLen>>8};
		memcpy(s, stateBytes, 12);
		uint8_t saved[32];
		for(int i=0; i<32; ++i)
			saved[i]=avr->data[i]=rnd(256);
		avr->data[1]=0;
		avr->data[24]=RamRegs&0xFF;
		avr->data[25]=RamRegs>>8;
		avr->data[22]=count;
		avr->data[0x5B]=rnd(4); // RAMPZ
		uint16_t sp=RamStack;
		uint32_t back=0x3FFFC/2; // returning here ends it
		avr->data[sp]=back; avr->data[sp-1]=back>>8; avr->data[sp-2]=back>>16;
		sp-=3;
		avr->data[0x5D]=sp; avr->data[0x5E]=sp>>8;
		avr->pc=run;
		avr->state=cpu_Running;
		uint64_t from=avr->cycle;
		while(avr->pc!=back*2 && avr->cycle-from<2000000 && avr->state==cpu_Running)
			avr_run(avr);
		uint8_t left=avr->data[24];
		cycles+=avr->cycle-from;

		// C, as many as the assembly ran
		const char *problem=NULL;
		if (avr->pc!=back*2) problem="did not return";
		else if (left>count) problem="count";
		int done=0;
		uint8_t in[3]={0};
		for(; problem==NULL; ++done) {
			uint16_t at=procData.regs[7];
			bool canRun=(at<flashLen-2);
			BytecodeWord regsBefore[8];
			memcpy(regsBefore, procData.regs, sizeof(regsBefore));
			memcpy(ramBefore, ram, sizeof(ram));
			if (done==count) break;
			if (canRun) {
				memcpy(in, code+at, 3);
				procManPrefetchDataClear(&procManPrefetchData);
				ProcManFastResult result=procManProcessExecInstructionFast(&process, &procData, in[0], in[1], in[2], &pd, at);
				canRun=(result==ProcManFastResultDone);
			}
			if (done==count-left) {
				// The assembly left this one
				if (canRun && !mayLeave(in) && !(procData.regs[7]>=flashLen-4))
					problem="left an instruction it should run";
				memcpy(procData.regs, regsBefore, sizeof(regsBefore));
				memcpy(ram, ramBefore, sizeof(ram));
				++left0;
				break;
			}
			if (!canRun) {
				problem="ran an instruction which the C did not";
				break;
			}
			++byType[in[0]];
		}
		instructions+=done;
		if (problem==NULL) {
			for(int i=0; i<8; ++i)
				if (procData.regs[i]!=(avr->data[RamRegs+2*i]|(avr->data[RamRegs+2*i+1]<<8)))
					problem="registers differ";
			if (memcmp(ram, avr->data+RamStart, sizeof(ram))!=0)
				problem="RAM differs";
			for(int i=2; i<30; ++i)
				if ((i<18 || i>27) && avr->data[i]!=saved[i])
					problem="a register was not kept";
			if (avr->data[1]!=0 || (avr->data[0x5D]|(avr->data[0x5E]<<8))!=RamStack || memcmp(s, stateBytes, 12)!=0)
				problem="r1, the stack pointer or the state was changed";
		}
		if (problem!=NULL) {
			printf("vmrun: program %ld: %s. count %u left %u, C ran %i, last %02X %02X %02X, base 0x%X length %u, ramLen %u\n", p, problem, count, left, done, in[0], in[1], in[2], base, flashLen, ramLen);
			for(int i=0; i<8; ++i)
				printf("  r%i C %04X assembly %02X%02X\n", i, procData.regs[i], avr->data[RamRegs+2*i+1], avr->data[RamRegs+2*i]);
			return 1;
		}
	}
	int missing=0;
	for(int i=0; i<256; ++i)
		if (byType[i]==0 && !(i>=0xC0 && i<0xC8) && (i>>3)!=7 && (i&7)!=7 && i!=0xEA && i!=0xEB)
			++missing;
	if (missing>0)
		for(int i=0; i<256; ++i)
			if (byType[i]==0 && !(i>=0xC0 && i<0xC8) && (i>>3)!=7 && (i&7)!=7 && i!=0xEA && i!=0xEB)
				fprintf(stderr, "%02X ", i);
	printf("vmrun: %ld random programs, %"PRIu64" instructions the same (%"PRIu64" programs ended early; %i first bytes never run)\n", programs, instructions, left0, missing);
	return 0;
}
