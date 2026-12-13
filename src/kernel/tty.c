#include <assert.h>
#include <string.h>

#ifdef ARDUINO
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/sleep.h>
#include <util/atomic.h>
#else
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "circbuf.h"
#include "kernelfs.h"
#include "kstr.h"
#include "log.h"
#include "pins.h"
#include "procman.h"
#include "tty.h"

#ifdef ARDUINO
#include "uart.h"
#endif

#define TtyFlagEcho 1
#define TtyFlagBlocking 2
#define TtyFlagBreak 4
#define TtyFlagRaw 8
#define TtyFlagEscape 16 // received ESC (in line mode) - waiting for '[' or 'O'
#define TtyFlagEscapeSeq 32 // received ESC '[' or ESC 'O' - ignoring bytes until the sequence's final byte
volatile uint8_t ttyFlags;

volatile CircBuf ttyCircBuf;
#define ttyCircBufSize 129 // allows typing lines of up to 127 characters plus a newline (CircBuf always keeps one slot free, and ttyHandleByte keeps another for the newline). Costs this much RAM.
volatile uint8_t ttyCircBufBuffer[ttyCircBufSize];
volatile uint8_t ttyCircBufActivityCount;
uint8_t ttyRawOwnerPid; // process which turned raw mode on

#ifndef ARDUINO
static int ttyPendingByte=-1; // PC only: byte read from stdin which did not fit in the buffer, to retry next tick
#endif

#ifndef ARDUINO
static struct termios ttyOldConfig;
#endif

#ifndef ARDUINO
void ttySigIntHandler(int sig);
#endif

bool ttyHandleByte(uint8_t value); // returns false only if the buffer is full and the byte could not be accepted (bytes beyond the end of an overly long line are accepted but discarded)
void ttyRecallPreviousLine(void); // for the up arrow key: replaces the line being typed by the previous one, if it is still in the buffer
void ttyEraseChar(void); // erases the last character on the screen (if echoing)

#ifdef ARDUINO
ISR(USART0_RX_vect) {
	ATOMIC_BLOCK(ATOMIC_FORCEON) {
		ttyHandleByte(UDR0);
	}
}
#endif

bool ttyInit(void) {
	// Reserve the TX0/RX0 serial pins so they are not otherwise used
	if (!pinGrab(TtyPinTX0) || !pinGrab(TtyPinRX0))
		return false;

	// Initialise common fields
	ttyFlags=TtyFlagEcho|TtyFlagBlocking;
	ttyCircBufActivityCount=0;
	circBufInit(&ttyCircBuf, ttyCircBufBuffer, ttyCircBufSize);

	// Arduino only: init uart for serial (for kernel logging, and ready to map to /dev/ttyS0).
#ifdef ARDUINO
	uart_init();

	stdout=&uart_output;
	stderr=&uart_output;
	stdin=&uart_input;

	cli();
	UCSR0B=(1<<RXEN0)|(1<<TXEN0)|(1<<RXCIE0);
	set_sleep_mode(SLEEP_MODE_IDLE);
	sei();

	kernelLog(LogTypeInfo, kstrP("initialised uart (serial)\n"));
#endif

	// PC only - register sigint handler so we can pass this signal onto e.g. the shell
#ifndef ARDUINO
    signal(SIGINT, ttySigIntHandler);
#endif

	// PC only: put terminal 'raw' mode so we can handle things such as ctrl+d ourselves
#ifndef ARDUINO
	static struct termios newConfig;
	tcgetattr(STDIN_FILENO, &ttyOldConfig);

	newConfig=ttyOldConfig;
	newConfig.c_lflag&=~(ICANON|ECHO);

	tcsetattr(STDIN_FILENO, TCSANOW, &newConfig);
#endif

	return true;
}

void ttyQuit(void) {
	// Non-arduino-only: reset terminal settings
#ifndef ARDUINO
	tcsetattr(STDIN_FILENO, TCSANOW, &ttyOldConfig);
#endif
}

void ttyTick(void) {
	// PC only: check if any data has arrived
#ifndef ARDUINO
	// First retry any byte which did not fit into the buffer last time
	// (we do not drop these as input may be piped in much faster than a user could type it)
	if (ttyPendingByte!=-1 && ttyHandleByte(ttyPendingByte))
		ttyPendingByte=-1;

	// Poll for input events on stdin
	struct pollfd pollFds[1];
	memset(pollFds, 0, sizeof(pollFds));
	pollFds[0].fd=STDIN_FILENO;
	pollFds[0].events=POLLIN;
	if (ttyPendingByte==-1 && poll(pollFds, 1, 0)>0 && (pollFds[0].revents & POLLIN)) {
		// Call ioctl to find number of bytes available
		int available;
		ioctl(STDIN_FILENO, FIONREAD, &available);

		// Read as many bytes as we can
		// Note: we use read rather than getchar to avoid stdio buffering input (which poll and ioctl cannot see)
		while(available>0) {
			uint8_t value;
			if (read(STDIN_FILENO, &value, 1)!=1)
				break;
			--available;

			if (!ttyHandleByte(value)) {
				ttyPendingByte=value;
				break;
			}
		}
	}
#endif

	// Check for break (ctrl+c)
	if ((ttyFlags & TtyFlagBreak) && (ttyFlags & TtyFlagRaw)) {
		// In raw mode only the process which turned it on is interrupted, so that a full-screen program can handle ctrl+c itself
		// (otherwise e.g. the shell waiting for it would also be interrupted, and kill it). Without a handler it is still killed.
		procManProcessSendSignal(ttyRawOwnerPid, BytecodeSignalIdInterrupt);
		ttyFlags&=~TtyFlagBreak;
	} else if (ttyFlags & TtyFlagBreak) {
		// Write to lo
		kernelLog(LogTypeInfo, kstrP("ctrl+c flagged, sending interrupt to processes with '/dev/ttyS0' open\n"));

		// Loop over all processes looking for those with /dev/ttyS0 open
		for(ProcManPid pid=0; pid<ProcManPidMax; ++pid) {
			// Get table of open fds (simply fails if process doesn't exist, no need to check first)
			KernelFsFd fds[ProcManMaxFds];
			if (!procManProcessGetOpenGlobalFds(pid, fds))
				continue;

			// Look through table for an fd representing '/dev/ttyS0'
			for(unsigned i=0; i<ProcManMaxFds; ++i)
				if (fds[i]!=KernelFsFdInvalid && kstrDoubleStrcmp(kstrP("/dev/ttyS0"), kernelFsGetFilePath(fds[i]))==0) {
					// Send interrupt to this process
					procManProcessSendSignal(pid, BytecodeSignalIdInterrupt);

					// Only send once per program, so break
					break;
				}
		}

		// Clear flag to be ready for next time
		ttyFlags&=~TtyFlagBreak;
	}
}

int16_t ttyReadFunctor(void) {
	int16_t ret=-1;

	if (ttyCanReadFunctor()) {
		uint8_t value;
#ifdef ARDUINO
		ATOMIC_BLOCK(ATOMIC_FORCEON) {
#else
		if (1) {
#endif
			if (circBufPop(&ttyCircBuf, &value)) {
				ret=value;
				if (ttyFlags & TtyFlagRaw)
					; // raw mode: bytes are returned unchanged (and are not counted in ttyCircBufActivityCount)
				else if (value=='\n')
					--ttyCircBufActivityCount;
				else if (value==4) {
					--ttyCircBufActivityCount;
					ret=-1;
				}
			}
		}
	}

	return ret;
}

bool ttyCanReadFunctor(void) {
	if (ttyFlags & TtyFlagRaw)
		return !circBufIsEmpty(&ttyCircBuf);
	if (ttyCircBufActivityCount>0)
		return true;
	if (ttyGetBlocking())
		return false;
	return !circBufIsEmpty(&ttyCircBuf);
}

KernelFsFileOffset ttyWriteFunctor(const uint8_t *data, KernelFsFileOffset len) {
	if (len>UINT16_MAX)
		len=UINT16_MAX;

	KernelFsFileOffset written=fwrite(data, 1, len, stdout);
	fflush(stdout);

	// FIXME: KernelFsFileOffset is unsigned so check below is a hack.
	if (written>=UINT32_MAX-256) // should be written<0
		written=0;

	return written;
}

bool ttyCanWriteFunctor(void) {
	return true;
}

bool ttyGetBlocking(void) {
	return (ttyFlags & TtyFlagBlocking)!=0;
}

bool ttyGetEcho(void) {
	return (ttyFlags & TtyFlagEcho)!=0;
}

void ttySetBlocking(bool blocking) {
	if (blocking)
		ttyFlags|=TtyFlagBlocking;
	else
		ttyFlags&=~TtyFlagBlocking;
}

void ttySetEcho(bool echo) {
	if (echo)
		ttyFlags|=TtyFlagEcho;
	else
		ttyFlags&=~TtyFlagEcho;
}

bool ttyGetRaw(void) {
	return (ttyFlags & TtyFlagRaw)!=0;
}

void ttySetRaw(bool raw, uint8_t ownerPid) {
	if (raw==ttyGetRaw())
		return;

	// Unread input is kept (e.g. commands typed ahead for the shell while a raw mode program was finishing),
	// but ttyCircBufActivityCount (only used in line mode) must count the complete lines (newlines and EOFs) in it.
#ifdef ARDUINO
	ATOMIC_BLOCK(ATOMIC_FORCEON) {
#else
	if (1) {
#endif
		uint8_t count=0;
		for(uint8_t i=ttyCircBuf.head; i!=ttyCircBuf.tail; i=(i+1)%ttyCircBuf.size)
			if (ttyCircBuf.buffer[i]=='\n' || ttyCircBuf.buffer[i]==4)
				++count;
		ttyCircBufActivityCount=count;
		if (raw)
			ttyFlags|=TtyFlagRaw;
		else
			ttyFlags&=~TtyFlagRaw;
	}
	ttyRawOwnerPid=ownerPid;
}

void ttyProcessExited(uint8_t pid) {
	if (ttyGetRaw() && pid==ttyRawOwnerPid)
		ttySetRaw(false, 0);
}

#ifndef ARDUINO
void ttySigIntHandler(int sig) {
	ttyFlags|=TtyFlagBreak;
}
#endif

bool ttyHandleByte(uint8_t value) {
	// Raw mode: queue every byte unchanged and without echo (apart from ctrl+c, which still interrupts)
	if (ttyFlags & TtyFlagRaw) {
		if (value==3) {
			ttyFlags|=TtyFlagBreak;
			return true;
		}
		if (circBufGetFreeSpace(&ttyCircBuf)==0)
			return false;
		circBufPush(&ttyCircBuf, value);
		return true;
	}

	// Escape sequences (e.g. ESC '[' 'A' for the up arrow key) are not added to the line - the up arrow key recalls the previous line, others are ignored
	if (ttyFlags & TtyFlagEscapeSeq) {
		if (value>=0x40 && value<=0x7E) { // final byte (parameter bytes such as digits and ';' come before it)
			ttyFlags&=~TtyFlagEscapeSeq;
			if (value=='A')
				ttyRecallPreviousLine();
		}
		return true;
	}
	if (ttyFlags & TtyFlagEscape) {
		ttyFlags&=~TtyFlagEscape;
		if (value=='[' || value=='O') {
			ttyFlags|=TtyFlagEscapeSeq;
			return true;
		}
		// Otherwise it was a lone escape, which is ignored - handle this byte as normal
	}
	if (value==27) {
		ttyFlags|=TtyFlagEscape;
		return true;
	}

	switch(value) {
		case 3:
			// Ctrl+c
			ttyFlags|=TtyFlagBreak;
		break;
		case 127: {
			// Backspace - try to remove last char from buffer, unless it is a newline
			uint8_t tailValue;
			if (circBufTailPeek(&ttyCircBuf, &tailValue)) {
				if (tailValue!='\n' && circBufUnpush(&ttyCircBuf))
					ttyEraseChar(); // also update display
			}
		} break;
		default: {
			// Standard character

			// Special case: convert carriage returns to newlines
			if (value=='\r')
				value='\n';

			// Add byte to buffer
			// We always keep the last free slot for a flushing byte (newline or EOF), otherwise a single line which fills the buffer could never be completed and read.
			// If the buffer already contains a complete line then the reader will make space so we simply report the buffer as full,
			// otherwise excess bytes on such a long line are discarded.
			bool flushing=(value=='\n' || value==4);
			uint8_t freeSpace=circBufGetFreeSpace(&ttyCircBuf);
			if (freeSpace==0)
				return false;
			if (!flushing && freeSpace==1)
				return (ttyCircBufActivityCount==0);
			circBufPush(&ttyCircBuf, value);

			// Flushing byte?
			if (flushing)
				++ttyCircBufActivityCount;

			// If required, also update display.
			if (ttyGetEcho() && value!=4)
				ttyWriteFunctor(&value, 1);
		} break;
	}

	return true;
}

void ttyEraseChar(void) {
	if (ttyGetEcho()) {
		const uint8_t tempChars[3]={8,' ',8};
		ttyWriteFunctor(tempChars, 3);
	}
}

void ttyRecallPreviousLine(void) {
	volatile CircBuf *cb=&ttyCircBuf;

	// Erase any partly typed line (from the buffer and the screen)
	uint8_t tailValue;
	while(circBufTailPeek(cb, &tailValue) && tailValue!='\n' && tailValue!=4) {
		circBufUnpush(cb);
		ttyEraseChar();
	}

	// Lines read from the buffer are left in it until overwritten, so the previous line normally ends with the newline just before the tail - find its start
	uint8_t size=cb->size;
	uint8_t end=(cb->tail+size-1)%size; // index of the previous line's newline
	if (cb->buffer[end]!='\n')
		return;
	uint8_t len=0;
	uint8_t i=end;
	while(len<size-2) {
		i=(i+size-1)%size;
		uint8_t c=cb->buffer[i];
		if (c=='\n' || c=='\0' || c==4)
			break;
		++len;
	}
	if (len==0 || circBufGetFreeSpace(cb)<len+1) // (keeping a slot for the newline)
		return;

	// Copy it to the tail (safe even if the two overlap, as each byte is read before being overwritten - the copy is len+1 bytes ahead)
	uint8_t src=(end+size-len)%size;
	for(uint8_t k=0; k<len; ++k) {
		uint8_t c=cb->buffer[(src+k)%size];
		circBufPush(cb, c);
		if (ttyGetEcho())
			ttyWriteFunctor(&c, 1);
	}
}
