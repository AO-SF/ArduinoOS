#ifndef FAT_H
#define FAT_H

#include <stdbool.h>
#include <stdint.h>

#include "kstr.h"

#define FATPATHMAX 64 // for compatability with rest of OS even though should be ~255
#define FATMAXFILES 128

typedef uint32_t (FatReadFunctor)(uint32_t addr, uint8_t *data, uint32_t len, void *userData);
typedef uint32_t (FatWriteFunctor)(uint32_t addr, const uint8_t *data, uint32_t len, void *userData);

typedef struct {
	// Members are to be considered private

	FatReadFunctor *readFunctor;
	FatWriteFunctor *writeFunctor;
	void *userData;

	uint16_t bytesPerSector;

	// sectors in general need up to 28 bits in FAT32 but these special sectors should always be in first sectorsize*64kb
	uint16_t fatSector;
	uint16_t rootDirSector;
	uint16_t firstDataSector;

	uint16_t rootEntCnt; // number of entries in the (fixed size) root directory
	uint16_t fatSizeSectors; // size of each copy of the FAT
	uint16_t maxCluster; // highest valid data cluster number
	uint8_t numFats; // number of copies of the FAT (all are updated when writing)

	uint8_t type;
	uint8_t sectorsPerCluster;
} Fat;

////////////////////////////////////////////////////////////////////////////////
// Volume functions
////////////////////////////////////////////////////////////////////////////////

// In the following two functions the readFunctor is required, but the writeFunctor may be null to mount as read-only.
void fatLookupCacheInvalidate(void); // must be called whenever files or directories may have been added, removed or moved (path lookups are cached)

bool fatMountFast(Fat *fs, FatReadFunctor *readFunctor, FatWriteFunctor *writeFunctor, void *functorUserData); // No integrity checking performed (at all)
bool fatMountSafe(Fat *fs, FatReadFunctor *readFunctor, FatWriteFunctor *writeFunctor, void *functorUserData); // Verify the volume appears sensible before mounting
void fatUnmount(Fat *fs);

void fatDebug(const Fat *fs);

bool fatGetSpace(const Fat *fs, uint32_t *total, uint32_t *free) __attribute__((noinline)); // total and free space in the data region, in bytes (counting free clusters reads the whole FAT)

////////////////////////////////////////////////////////////////////////////////
// File functions
////////////////////////////////////////////////////////////////////////////////

bool fatIsDir(const Fat *fs, const char *path);
bool fatDirIsEmpty(const Fat *fs, KStr path);
bool fatDirGetChildN(const Fat *fs, KStr path, unsigned childNum, char childPath[FATPATHMAX], uint8_t maxNameLen); // n<FATMAXFILES, no gaps. Children whose names are longer than maxNameLen are skipped (not counted). Asking for children in increasing order is fast (each continues from the previous one)

bool fatFileExists(const Fat *fs, KStr path);

uint32_t fatFileGetLen(const Fat *fs, const char *path);

////////////////////////////////////////////////////////////////////////////////
// IO functions
////////////////////////////////////////////////////////////////////////////////

// Note: names are case-insensitive. Long (VFAT) names can be read, but new files must have 8.3 names (an all lowercase name is fine, mixed case is stored as uppercase).
uint16_t fatFileRead(const Fat *fs, KStr path, uint32_t readOffset, uint8_t *data, uint16_t len);
uint16_t fatFileWrite(const Fat *fs, KStr path, uint32_t writeOffset, const uint8_t *data, uint16_t len); // does not extend the file - see fatFileResize
bool fatFileResize(const Fat *fs, KStr path, uint32_t newSize); // new space is zeroed
bool fatFileCreate(const Fat *fs, KStr path, uint32_t size); // fails if path exists, or the name is not a valid 8.3 name
bool fatDirCreate(const Fat *fs, KStr path); // as fatFileCreate but creates an empty directory
bool fatFileDelete(const Fat *fs, KStr path); // directories must be empty
bool fatFileRename(const Fat *fs, KStr oldPath, KStr newPath); // moves a file or directory (keeping its data), within the volume - fails if newPath exists, or its name is not a valid 8.3 name. The caller must check newPath is not within oldPath

#endif
