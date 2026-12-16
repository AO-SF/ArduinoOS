#ifdef ARDUINO

#include <avr/pgmspace.h>
#include <avr/io.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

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

// Writes str (in RAM), right-justified in padLen characters - with zeros after any minus sign if padChar is '0'
static __attribute__((noinline)) int16_t vfprintfPFStr(FILE *stream, const char *str, uint8_t padLen, char padChar) {
	int16_t written=0;
	size_t len=strlen(str);
	if (padChar=='0' && *str=='-') {
		written+=(fputc(*str++, stream)!=EOF);
		if (padLen>0)
			--padLen;
		--len;
	}
	for(; padLen>len; --padLen)
		written+=(fputc(padChar, stream)!=EOF);
	while(*str!='\0')
		written+=(fputc(*str++, stream)!=EOF);
	return written;
}

int16_t vfprintf_PF(FILE *stream, uint_farptr_t format, va_list ap) {
	// Supports conversions of the form %[0][width][l|ll]type where width is a single digit, and type is one of: u i d x X c s p %
	// (ll is only supported with u). Numbers are converted with avr-libc's ultoa/ltoa rather than its printf, which would cost ~1 KB more flash.
	int16_t written=0;
	uint8_t byte;
	for(; (byte=pgm_read_byte_far(format))!='\0'; ++format) {
		if (byte!='%') {
			written+=(fputc(byte, stream)!=EOF);
			continue;
		}

		// Parse conversion
		char padChar=' ';
		byte=pgm_read_byte_far(++format);
		if (byte=='0') {
			padChar='0';
			byte=pgm_read_byte_far(++format);
		}
		uint8_t padLen=0;
		if (byte>='1' && byte<='9') {
			padLen=byte-'0';
			byte=pgm_read_byte_far(++format);
		}
		uint8_t longCount=0;
		while(byte=='l') {
			++longCount;
			byte=pgm_read_byte_far(++format);
		}
		if (byte=='\0')
			break;

		// Print value
		char buf[12]; // enough for a 32 bit value in decimal with a sign, or "0x" and 4 hex digits
		const char *str=buf;
		if (byte=='%') {
			buf[0]='%';
			buf[1]='\0';
		} else if (longCount==2) {
			if (byte!='u')
				break; // unsupported
			written+=vfprintfPFU64(stream, va_arg(ap, uint64_t), padLen, padChar);
			continue;
		} else if (byte=='s')
			str=va_arg(ap, const char *);
		else if (byte=='c') {
			buf[0]=va_arg(ap, int);
			buf[1]='\0';
		} else if (byte=='p') { // like avr-libc's printf, as %#x
			buf[0]='0';
			buf[1]='x';
			utoa((uintptr_t)va_arg(ap, void *), buf+2, 16);
		} else {
			// u i d x X (all passed as at least int sized)
			uint32_t value=(longCount==1 ? va_arg(ap, uint32_t) : va_arg(ap, unsigned));
			if (byte=='i' || byte=='d')
				ltoa((longCount==1 ? (int32_t)value : (int32_t)(int16_t)value), buf, 10);
			else if (byte=='u')
				ultoa(value, buf, 10);
			else if (byte=='x' || byte=='X') {
				ultoa(value, buf, 16);
				if (byte=='X')
					strupr(buf);
			} else
				break; // unsupported
		}
		written+=vfprintfPFStr(stream, str, padLen, padChar);
	}
	return written;
}

int freeRam(void) {
	// Space between the top of the heap and the stack pointer
	extern char __heap_start, *__brkval;
	return SP-(uint16_t)(__brkval==NULL ? &__heap_start : __brkval);
}

#endif
