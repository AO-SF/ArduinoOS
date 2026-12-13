#ifdef ARDUINO
#include <avr/interrupt.h>
#include <avr/io.h>

#include <util/setbaud.h>

#include "uart.h"

FILE uart_output = FDEV_SETUP_STREAM(uart_putchar, NULL, _FDEV_SETUP_WRITE);
FILE uart_input = FDEV_SETUP_STREAM(NULL, uart_getchar, _FDEV_SETUP_READ);

void uart_init(void) {
	UBRR0H = UBRRH_VALUE;
	UBRR0L = UBRRL_VALUE;

	#if USE_2X
		UCSR0A |= _BV(U2X0);
	#else
		UCSR0A &= ~(_BV(U2X0));
	#endif

	UCSR0C = _BV(UCSZ01) | _BV(UCSZ00); // 8-bit data
	UCSR0B = _BV(RXEN0) | _BV(TXEN0); // Enable RX and TX
}

// Output is buffered and sent by the data register empty interrupt, so the kernel can carry on running processes while a line is
// sent (at 115200 baud each byte takes ~87us, ~1400 cycles). 32 bytes (~2.8ms) is about one scheduler tick's worth, keeping RAM use small.
#define UartTxBufSize 32 // power of 2
static uint8_t uartTxBuf[UartTxBufSize];
static volatile uint8_t uartTxHead=0, uartTxTail=0; // head is only written by uart_putchar, tail by the interrupt (or uart_putchar with interrupts disabled)

ISR(USART0_UDRE_vect) {
	uint8_t tail=uartTxTail;
	if (tail==uartTxHead) {
		UCSR0B&=~_BV(UDRIE0); // buffer empty - stop interrupts until more is added
		return;
	}
	UDR0=uartTxBuf[tail];
	uartTxTail=((tail+1)&(UartTxBufSize-1));
}

static void uartPutByte(uint8_t c) {
	uint8_t head=uartTxHead;

	// Nothing waiting and the data register is free? Send straight away
	if (head==uartTxTail && bit_is_set(UCSR0A, UDRE0)) {
		UDR0=c;
		return;
	}

	// Otherwise add to buffer, waiting for space if full
	uint8_t next=((head+1)&(UartTxBufSize-1));
	while(next==uartTxTail) {
		// With interrupts disabled (e.g. logging from within an interrupt) the buffer would never empty, so send a byte ourselves
		if (!(SREG&_BV(SREG_I))) {
			loop_until_bit_is_set(UCSR0A, UDRE0);
			uint8_t tail=uartTxTail;
			UDR0=uartTxBuf[tail];
			uartTxTail=((tail+1)&(UartTxBufSize-1));
		}
	}
	uartTxBuf[head]=c;
	uartTxHead=next;
	UCSR0B|=_BV(UDRIE0); // (if the interrupt clears this between our read and write, it has just seen the buffer empty before our byte was added, so setting it again is right)
}

int uart_putchar(char c, FILE *stream) {
	if (c=='\n')
		uartPutByte('\r');
	uartPutByte(c);
	return 0;
}

int uart_getchar(FILE *stream) {
	loop_until_bit_is_set(UCSR0A, RXC0);
	return UDR0;
}

#endif
