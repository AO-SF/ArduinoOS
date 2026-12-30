// Only for tests/checkvmrun: the kernel's variable which vmrun.S uses, and a program to put it in
#include <stdint.h>
uint8_t procManVmState[12];
extern uint8_t procManVmRun(uint16_t *regs, uint8_t count);
int main(void) {
	return procManVmRun((uint16_t *)0x800, 1);
}
