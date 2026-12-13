#ifdef ARDUINO

#include <avr/pgmspace.h>
#include <avr/io.h>
#include <stdbool.h>
#include <stddef.h>

#include "avrlib.h"

int16_t fprintf_PF(FILE *stream, uint_farptr_t format, ...) {
	va_list ap;
	va_start(ap, format);
	int16_t res=vfprintf_PF(stream, format, ap);
	va_end(ap);
	return res;
}

// 64 bit unsigned - converted by hand. Not inlined so that its buffer is not on the stack for every log message (logging can happen deep in a call chain)
static __attribute__((noinline)) int16_t vfprintfPFU64(FILE *stream, uint64_t val, uint8_t padLen, char padChar) {
	char digits[21];
	uint8_t digitCount=0;
	do {
		digits[digitCount++]='0'+(val%10);
		val/=10;
	} while(val>0);
	int16_t written=0;
	for(; padLen>digitCount; --padLen)
		written+=(fputc(padChar, stream)!=EOF);
	while(digitCount>0)
		written+=(fputc(digits[--digitCount], stream)!=EOF);
	return written;
}

int16_t vfprintf_PF(FILE *stream, uint_farptr_t format, va_list ap) {
	// Supports conversions of the form %[0][width][l|ll]type where width is a single digit, and type is one of: u i d x X c s p %
	// (ll is only supported with u, as avr-libc's printf does not support 64 bit values at all).
	// Each conversion is handed to avr-libc's fprintf using a format string built at runtime (this avoids storing many format strings in RAM).
	int16_t written=0;
	uint8_t byte;
	for(; (byte=pgm_read_byte_far(format))!='\0'; ++format) {
		if (byte!='%') {
			written+=(fputc(byte, stream)!=EOF);
			continue;
		}

		// Parse conversion
		char subFormat[6]; // e.g. "%08lX" plus null terminator
		uint8_t subFormatLen=0;
		subFormat[subFormatLen++]='%';

		byte=pgm_read_byte_far(++format);
		if (byte=='0') {
			subFormat[subFormatLen++]='0';
			byte=pgm_read_byte_far(++format);
		}
		uint8_t padLen=0;
		if (byte>='1' && byte<='9') {
			padLen=byte-'0';
			subFormat[subFormatLen++]=byte;
			byte=pgm_read_byte_far(++format);
		}
		uint8_t longCount=0;
		while(byte=='l') {
			++longCount;
			byte=pgm_read_byte_far(++format);
		}
		if (byte=='\0')
			break;
		if (longCount==1)
			subFormat[subFormatLen++]='l';
		subFormat[subFormatLen++]=byte;
		subFormat[subFormatLen]='\0';

		// Print value
		int16_t subRes;
		if (byte=='%')
			subRes=(fputc('%', stream)!=EOF);
		else if (longCount==2 && byte=='u')
			subRes=vfprintfPFU64(stream, va_arg(ap, uint64_t), padLen, (subFormat[1]=='0' ? '0' : ' '));
		else if (longCount==2)
			break; // unsupported
		else if (byte=='s' || byte=='p')
			subRes=fprintf(stream, subFormat, va_arg(ap, const void *));
		else if (longCount==1)
			subRes=fprintf(stream, subFormat, va_arg(ap, uint32_t));
		else
			subRes=fprintf(stream, subFormat, va_arg(ap, unsigned)); // u, i, d, x, X and c are all passed as (at least) int sized

		if (subRes<0)
			break;
		written+=subRes;
	}
	return written;
}

int freeRam(void) {
	// Space between the top of the heap and the stack pointer
	extern char __heap_start, *__brkval;
	return SP-(uint16_t)(__brkval==NULL ? &__heap_start : __brkval);
}

#endif
