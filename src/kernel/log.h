#ifndef LOG_H
#define LOG_H

#include <stdarg.h>

#include "kstr.h"

typedef enum {
	LogTypeInfo,
	LogTypeWarning,
	LogTypeError,
} LogType;

typedef enum {
	LogLevelInfo, // error+warning+info
	LogLevelWarning, // error+warning
	LogLevelError, // error
	LogLevelNone,
} LogLevel;

// Log format strings are given with logP("..."), which on the Arduino puts the string in flash in a section the linker places in the lowest
// 64 KB (.progmem.gcc*, see the avr6 linker scripts), so that a 16 bit pointer is enough - passing that rather than a KStr saved ~8 bytes
// of code at each of the ~450 calls. The pointer must only be given to the functions below. On PC it is simply the string literal, so the
// compiler checks the arguments against the format (tests/checklogformats also checks them for the Arduino, where int is 16 bits).
#ifdef ARDUINO
#define logP(s) ({static const char _logPStr[] __attribute__((section(".progmem.gcc_log"))) = (s); &_logPStr[0]; })
#define KernelLogFormatAttr(f, a)
#else
#define logP(s) ("" s)
#define KernelLogFormatAttr(f, a) __attribute__((format(printf, f, a)))
#endif

void kernelLog(LogType type, const char *format, ...) KernelLogFormatAttr(2, 3);
void kernelLogV(LogType type, KStr format, va_list ap);
void kernelLogAppend(LogType type, const char *format, ...) KernelLogFormatAttr(2, 3); // append functions are like standard version but do not print extra info such as current time
void kernelLogAppendV(LogType type, KStr format, va_list ap);

KStr kernelLogFormatKStr(const char *format); // from a logP pointer

LogLevel kernelLogGetLevel(void);
void kernelLogSetLevel(LogLevel level);

#endif
