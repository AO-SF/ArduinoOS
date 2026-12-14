#ifndef MINIFS_H
#define MINIFS_H

#include <stdbool.h>
#include <stdint.h>

#include "kstr.h"

#define MINIFSFACTOR 128u // 1<=factor<=256, increasing allows for a greater total volume size, but wastes more space padding small files (so their length is a multiple of the factor)
#define MINIFSMINSIZE 128u // lcm(factor, 2headersize)=lcm(128,2*64)=128
#define MINIFSMAXSIZE (MINIFSFACTOR*256) // we use an 8 bit value with a factor to represent the total size (with factor=128 this allows up to 32kb)

#define MINIFSMAXFILES (MINIFSFACTOR-2)

#define MiniFsPathMax (MINIFSFACTOR-1)

typedef uint16_t (MiniFsReadFunctor)(uint16_t addr, uint8_t *data, uint16_t len, void *userData);
typedef uint16_t (MiniFsWriteFunctor)(uint16_t addr, const uint8_t *data, uint16_t len, void *userData);

typedef struct {
	// Members are to be considered private
	MiniFsReadFunctor *readFunctor;
	MiniFsWriteFunctor *writeFunctor; // NULL if read-only
	void *functorUserData;
	uint8_t *direct; // if non-NULL the volume's first directLen bytes are stored here, in RAM, and are accessed directly rather than via the functors (see miniFsSetDirect)
	uint16_t directLen;
} MiniFs;

////////////////////////////////////////////////////////////////////////////////
// Volume functions
////////////////////////////////////////////////////////////////////////////////

bool miniFsFormat(MiniFsWriteFunctor *writeFunctor, void *functorUserData, uint16_t totalSize); // Total size may be rounded down

// In the following two functions the readFunctor is required, but the writeFunctor may be null to mount as read-only.
bool miniFsMountFast(MiniFs *fs, MiniFsReadFunctor *readFunctor, MiniFsWriteFunctor *writeFunctor, void *functorUserData); // No integrity checking performed (at all)
bool miniFsMountSafe(MiniFs *fs, MiniFsReadFunctor *readFunctor, MiniFsWriteFunctor *writeFunctor, void *functorUserData); // Verify the header is sensible before mounting
void miniFsSetDirect(MiniFs *fs, uint8_t *direct, uint16_t directLen); // optional, after mounting: tells MiniFs the volume's contents are stored in RAM at direct (any accesses beyond directLen still use the functors)
void miniFsUnmount(MiniFs *fs);

bool miniFsGetReadOnly(const MiniFs *fs);
uint16_t miniFsGetTotalSize(const MiniFs *fs); // Total size available for whole file system (including metadata)
uint16_t miniFsGetFreeSpace(const MiniFs *fs); // Space not used by the header or any file (in total - it may be split between several gaps)

bool miniFsGetChildN(const MiniFs *fs, unsigned childNum, char childPath[MiniFsPathMax]); // n<MINIFSMAXFILES, gaps
uint8_t miniFsGetChildCount(const MiniFs *fs);
bool miniFsIsEmpty(const MiniFs *fs); // equivalent to: miniFsGetChildCount()==0, but usually much faster

void miniFsDebug(const MiniFs *fs);

////////////////////////////////////////////////////////////////////////////////
// File functions
////////////////////////////////////////////////////////////////////////////////

bool miniFsFileExists(const MiniFs *fs, const char *filename);
bool miniFsFileExistsKStr(const MiniFs *fs, KStr filename);
uint16_t miniFsFileGetLen(const MiniFs *fs, const char *filename);
uint16_t miniFsFileGetSize(const MiniFs *fs, const char *filename);

bool miniFsFileCreate(MiniFs *fs, const char *filename, uint16_t size);
bool miniFsFileDelete(MiniFs *fs, const char *filename);
bool miniFsFileRename(MiniFs *fs, const char *oldFilename, const char *newFilename); // fails if newFilename exists already

bool miniFsFileResize(MiniFs *fs, const char *filename, uint16_t newSize);

uint16_t miniFsFileRead(const MiniFs *fs, const char *filename, uint16_t offset, uint8_t *data, uint16_t len); // Returns number of bytes read
uint16_t miniFsFileReadKStr(const MiniFs *fs, KStr filename, uint16_t offset, uint8_t *data, uint16_t len); // Returns number of bytes read
uint16_t miniFsFileWrite(MiniFs *fs, const char *filename, uint16_t offset, const uint8_t *data, uint16_t len);

bool miniFsFileGetContentRegionKStr(const MiniFs *fs, KStr filename, uint16_t *offset, uint16_t *len); // gives the offset within the volume and length of the file's content (which is stored contiguously), returns false if no such file

#endif
