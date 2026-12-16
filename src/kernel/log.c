#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARDUINO
#include <avr/pgmspace.h>
#else
#include <sys/types.h>
#endif

#include "avrlib.h"
#include "log.h"
#include "ktime.h"
#include "util.h"

LogLevel kernelLogLevel=LogLevelInfo;

#ifdef ARDUINO
// Formatting a message (kstrfprintf, kstrVfprintf, avr-libc's fprintf and vfprintf, fputc, uart_putchar) needs around 110 bytes of
// stack below kernelLogV (measured with -fstack-usage, see CLAUDE.md), plus ~30 for an interrupt (the serial receive one). Logging
// can happen deep in a call chain (e.g. reading a file on an SD card's FAT partition, with kloglevel info), where formatting a message
// with less free RAM than this wrote the stack over the top of the heap - corrupting the paths of the most recently opened files.
// So below this the message is printed without formatting its arguments (and without the time), which needs ~40 bytes.
#define KernelLogMinFreeRam 160
#endif

typedef struct {
	uint32_t d;
	uint16_t h, m, s, ms;
} KernelLogTime;

static void kernelLogGetTime(KernelLogTime *time);
static void kernelLogPrintHeader(FILE *file, LogType type);
#ifdef ARDUINO
static void kernelLogPrintRaw(FILE *file, LogType type, bool append, KStr format);
static void kernelLogPrintRawKStr(FILE *file, KStr str);
#endif

void kernelLog(LogType type, const char *format, ...) {
	// No need to print this type at the current logging level? (checked here too, so that kernelLogV's large stack frame is only needed when printing - logging can happen deep in a call chain)
	if ((LogLevel)type<kernelLogGetLevel())
		return;

	va_list ap;
	va_start(ap, format);
	kernelLogV(type, kernelLogFormatKStr(format), ap);
	va_end(ap);
}

void kernelLogV(LogType type, KStr format, va_list ap) {
	// No need to print this type at the current logging level?
	if ((LogLevel)type<kernelLogGetLevel()) {
		kstrFree(&format);
		return;
	}

	// Open file if needed
	#ifdef ARDUINO
	FILE *file=stdout;
	#else
	FILE *file=fopen("kernel.log", "a");
	#endif

	if (file!=NULL) {
		// Not enough stack to format the message safely? (see KernelLogMinFreeRam)
		#ifdef ARDUINO
		if (freeRam()<KernelLogMinFreeRam)
			kernelLogPrintRaw(file, type, false, format);
		else
		#endif
		{
			// Print time, free memory and log type, then user string
			kernelLogPrintHeader(file, type);
			kstrVfprintf(file, format, ap);
		}

		// Close file if needed
		#ifndef ARDUINO
		fclose(file);
		#endif
	}

	kstrFree(&format);
}

void kernelLogAppend(LogType type, const char *format, ...) {
	va_list ap;
	va_start(ap, format);
	kernelLogAppendV(type, kernelLogFormatKStr(format), ap);
	va_end(ap);
}

void kernelLogAppendV(LogType type, KStr format, va_list ap) {
	// No need to print this type at the current logging level?
	if ((LogLevel)type<kernelLogGetLevel()) {
		kstrFree(&format);
		return;
	}

	// Open file if needed
	#ifdef ARDUINO
	FILE *file=stdout;
	#else
	FILE *file=fopen("kernel.log", "a");
	#endif

	if (file!=NULL) {
		// Print user string (unformatted if there is not enough stack to format it safely - see KernelLogMinFreeRam)
		#ifdef ARDUINO
		if (freeRam()<KernelLogMinFreeRam)
			kernelLogPrintRaw(file, type, true, format);
		else
		#endif
			kstrVfprintf(file, format, ap);

		// Close file if needed
		#ifndef ARDUINO
		fclose(file);
		#endif
	}

	kstrFree(&format);
}

KStr kernelLogFormatKStr(const char *format) {
	#ifdef ARDUINO
	return kstrAllocProgmemRaw((uint16_t)format); // see logP
	#else
	return kstrAllocStatic((char *)format);
	#endif
}

LogLevel kernelLogGetLevel(void) {
	return kernelLogLevel;
}

void kernelLogSetLevel(LogLevel level) {
	kernelLogLevel=level;
}

// Not inlined, so that its 64 bit arithmetic's large stack frame has gone before anything is printed
static __attribute__((noinline)) void kernelLogGetTime(KernelLogTime *time) {
	KTime t=ktimeGetMonotonicMs();
	KTime d=t/(24llu*60llu*60llu*1000llu);
	t-=d*(24llu*60llu*60llu*1000llu);
	time->d=d;
	time->h=t/(60llu*60llu*1000llu);
	t-=time->h*(60llu*60llu*1000llu);
	time->m=t/(60llu*1000llu);
	t-=time->m*(60llu*1000llu);
	time->s=t/1000llu;
	time->ms=t-time->s*1000llu;
}

static void kernelLogPrintHeader(FILE *file, LogType type) {
	// Print time
	KernelLogTime time;
	kernelLogGetTime(&time);
	kstrfprintf(file, kstrP("%4"PRIu32":%02u:%02u:%02u:%03u "), time.d, time.h, time.m, time.s, time.ms);

	// Print free memory (arduino only, 65xxx means the stack has run into the heap)
	#ifdef ARDUINO
	kstrfprintf(file, kstrP("fr%04u "), freeRam());
	#endif

	// Print log type
	switch(type) {
		case LogTypeInfo: kstrfprintf(file, kstrP("   INFO ")); break;
		case LogTypeWarning: kstrfprintf(file, kstrP("WARNING ")); break;
		case LogTypeError: kstrfprintf(file, kstrP("  ERROR ")); break;
	}
}

#ifdef ARDUINO
// Prints the format string as it is, without its arguments (uses very little stack)
static __attribute__((noinline)) void kernelLogPrintRaw(FILE *file, LogType type, bool append, KStr format) {
	if (!append) {
		switch(type) {
			case LogTypeInfo: kernelLogPrintRawKStr(file, kstrP("   INFO ")); break;
			case LogTypeWarning: kernelLogPrintRawKStr(file, kstrP("WARNING ")); break;
			case LogTypeError: kernelLogPrintRawKStr(file, kstrP("  ERROR ")); break;
		}
		kernelLogPrintRawKStr(file, kstrP("(low RAM, unformatted) "));
	}
	kernelLogPrintRawKStr(file, format);
}

static void kernelLogPrintRawKStr(FILE *file, KStr str) {
	char c;
	for(size_t i=0; (c=kstrGetChar(str, i))!='\0'; ++i)
		fputc(c, file);
}
#endif
