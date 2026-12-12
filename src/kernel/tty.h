#ifndef TTY_H
#define TTY_H

#include <stdint.h>
#include <stdbool.h>

#define TtyPinTX0 PinD0
#define TtyPinRX0 PinD1

bool ttyInit(void);
void ttyQuit(void);

void ttyTick(void);

int16_t ttyReadFunctor(void);
bool ttyCanReadFunctor(void);
KernelFsFileOffset ttyWriteFunctor(const uint8_t *data, KernelFsFileOffset len);
bool ttyCanWriteFunctor(void);

bool ttyGetBlocking(void); // If true (which is the default) then waits for a newline before bytes are available in read functor, otherwise they are available immediately
bool ttyGetEcho(void); // If true (which is the default) then echos (writes) any characters read.

void ttySetBlocking(bool blocking);
void ttySetEcho(bool echo);

bool ttyGetRaw(void);
void ttySetRaw(bool raw, uint8_t ownerPid); // raw mode: every byte (other than ctrl+c) is read unchanged and without echo as soon as it arrives - see BytecodeSyscallIdIoctlCommandDevTtyS0SetRaw
void ttyProcessExited(uint8_t pid); // turns raw mode off if this process turned it on


#endif