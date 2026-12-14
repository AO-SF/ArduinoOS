#ifndef KERNELFS_H
#define KERNELFS_H

#include <stdbool.h>
#include <stdint.h>

#include "kstr.h"

// Define file offset/length type.
// User space can only use 16 bit addresses and lengths, but kernel can use 32 bit.
// For example, a volume mounted with the mount syscall could access all 4gb of an
// sd card at /dev/sd if mounted at /media/sd.
// From user space reading /dev/sd would be limited to first 64kb, but using mount
// all files in /media/sd could be read up to 64kb.
typedef uint32_t KernelFsFileOffset;
#define KernelFsFileOffsetMax INT32_MAX

typedef uint8_t KernelFsFd; // file-descriptor
#define KernelFsFdInvalid 0
#define KernelFsFdMax 64

#define KernelFsPathMax 64

typedef uint8_t KernelFsFdMode;
#define KernelFsFdModeNone 0
#define KernelFsFdModeRO 1
#define KernelFsFdModeWO 2
#define KernelFsFdModeRW 3
#define KernelFsFdModeBits 2
#define KernelFsFdModeMax ((1u)<<KernelFsFdModeBits)

typedef uint8_t KernelFsBlockDeviceFormat;
#define KernelFsBlockDeviceFormatCustomMiniFs 0
#define KernelFsBlockDeviceFormatFlatFile 1
#define KernelFsBlockDeviceFormatFat 2
#define KernelFsBlockDeviceFormatNB 3
#define KernelFsBlockDeviceFormatBits 2

/*
..... still needed?
!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

typedef KernelFsFileOffset (KernelFsBlockDeviceReadFunctor)(KernelFsFileOffset addr, uint8_t *data, KernelFsFileOffset len, void *userData);
typedef KernelFsFileOffset (KernelFsBlockDeviceWriteFunctor)(KernelFsFileOffset addr, const uint8_t *data, KernelFsFileOffset len, void *userData);

*/

// The enum and single 'generic' functor below are used as a way to provide and store multiple functors while only needing enough RAM for a single function pointer.
// Note that not all arguments are used in each case, and the return value is not always a uint32_t - see individual prototypes in enum commments for nore details.
typedef enum {
	// Common functors
	KernelFsDeviceFunctorTypeCommonFlush, // typedef bool (KernelFsDeviceFlushFunctor)(KernelFsDeviceFunctorTypeCommonFlush, void *userData);
	// Character device functors
	KernelFsDeviceFunctorTypeCharacterRead, // typedef int16_t (KernelFsCharacterDeviceReadFunctor)(KernelFsDeviceFunctorTypeCharacterRead, void *userData); - read and return a single character, or -1 on failure
	KernelFsDeviceFunctorTypeCharacterCanRead, // typedef bool (KernelFsCharacterDeviceCanReadFunctor)(KernelFsDeviceFunctorTypeCharacterCanRead, void *userData); - returns true if there is at least 1 byte available to read immediately
	KernelFsDeviceFunctorTypeCharacterWrite, // typedef KernelFsFileOffset (KernelFsCharacterDeviceWriteFunctor)(KernelFsDeviceFunctorTypeCharacterWrite, void *userData, const uint8_t *data, KernelFsFileOffset len); - returns number of bytes written
	KernelFsDeviceFunctorTypeCharacterCanWrite, // typedef bool (KernelFsCharacterDeviceCanWriteFunctor)(KernelFsDeviceFunctorTypeCharacterCanWrite, void *userData); - returns true if there is at least space to write 1 byte immediately (or at least it is not know to be full)
	// Block device functors
	KernelFsDeviceFunctorTypeBlockRead, // typedef KernelFsFileOffset (KernelFsBlockDeviceReadFunctor)(KernelFsDeviceFunctorTypeBlockRead, void *userData, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr); - returns -1 on failure. kernelfs guarantees addr+len<=device size for both block read and write
	KernelFsDeviceFunctorTypeBlockWrite, // typedef KernelFsFileOffset (KernelFsBlockDeviceWriteFunctor)(KernelFsDeviceFunctorTypeBlockWrite, void *userData, const uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr);
	KernelFsDeviceFunctorTypeBlockGetFlash, // typedef bool (KernelFsBlockDeviceGetFlashFunctor)(KernelFsDeviceFunctorTypeBlockGetFlash, void *userData, KernelFsFlashRegion *region); - if the device's contents are stored contiguously in flash (program memory), fills in region and returns true, otherwise returns false (the default for most devices)
	KernelFsDeviceFunctorTypeBlockGetDirect, // typedef bool (KernelFsBlockDeviceGetDirectFunctor)(KernelFsDeviceFunctorTypeBlockGetDirect, void *userData, KernelFsDirectRegion *region); - if the device's contents are stored contiguously in directly addressable RAM, fills in region and returns true, otherwise returns false (the default for most devices)
} KernelFsDeviceFunctorType;

typedef struct {
	uint8_t *ptr;
	KernelFsFileOffset len;
} KernelFsDirectRegion;

#ifdef ARDUINO
typedef uint32_t KernelFsFlashAddr; // far address in flash, as used by pgm_read_byte_far
#else
typedef uintptr_t KernelFsFlashAddr; // on the PC flash is simply ordinary (read-only) memory
#endif
typedef struct {
	KernelFsFlashAddr addr;
	KernelFsFileOffset len;
} KernelFsFlashRegion;

typedef uint32_t (KernelFsDeviceFunctor)(KernelFsDeviceFunctorType type, void *userData, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr);

////////////////////////////////////////////////////////////////////////////////
// Initialisation etc
////////////////////////////////////////////////////////////////////////////////

void kernelFsInit(void);
void kernelFsQuit(void);

////////////////////////////////////////////////////////////////////////////////
// Virtual device functions
////////////////////////////////////////////////////////////////////////////////

bool kernelFsAddCharacterDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, bool canOpenMany, bool writable);
bool kernelFsAddDirectoryDeviceFile(KStr mountPoint);
bool kernelFsAddBlockDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, KernelFsBlockDeviceFormat format, KernelFsFileOffset size, bool writable);

void kernelFsRemoveDeviceFile(const char *mountPoint); // note: unlike kernelFsFileDelete this does not require virtual directory to be empty

// The below function acts as calling kernelFsAddBlockDeviceFile and kernelFsAddBlockDeviceFile with the same mountPoint
bool kernelFsUpdateBlockDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, KernelFsBlockDeviceFormat format, KernelFsFileOffset size, bool writable); // mountPoint is only used to find the device (unlike the Add functions, ownership is not taken)

void *kernelFsDeviceFileGetUserData(const char *mountPoint);
KernelFsDeviceFunctor *kernelFsDeviceFileGetFunctor(const char *mountPoint); // returns NULL if there is no device at the given mount point
bool kernelFsDeviceFileIsInUse(const char *mountPoint); // true if the device itself or any file on it is open, or if another device is mounted somewhere below it

////////////////////////////////////////////////////////////////////////////////
// File functions -including directories (all paths are expected to be valid and normalised)
////////////////////////////////////////////////////////////////////////////////

bool kernelFsGetVolumeN(unsigned n, char mountPoint[KernelFsPathMax], bool *writable); // gives the mount point of the nth MiniFs or FAT volume, returning false if there are fewer volumes
bool kernelFsGetVolumeSpace(const char *path, uint32_t *total, uint32_t *free); // gives the size and free space (in bytes) of the volume containing path

bool kernelFsFileExists(const char *path);
bool kernelFsFileExistsKStr(KStr path);
bool kernelFsFileIsOpen(const char *path);
bool kernelFsFileIsOpenByFd(KernelFsFd fd);
bool kernelFsDeviceIsOpenWithMode(KernelFsDeviceFunctor *functor, void *userData, KernelFsFdMode modeMask); // true if the device file with the given functor and user data is itself open by any fd whose mode has any of the bits in modeMask (e.g. used by pipes to detect when all writers/readers have gone)
bool kernelFsFileIsDir(const char *path);
bool kernelFsFileIsDirEmpty(const char *path);
bool kernelFsFileIsCharacter(const char *path);
bool kernelFsFileIsCharacterFd(KernelFsFd fd); // true if the file open as fd is a character device (e.g. /dev/ttyS0 or a pipe)
int16_t kernelFsFileReadCharacter(KernelFsFd fd); // reads a single byte from a character device opened for reading, returning -1 if none is available (or on error, or at end of file) - use kernelFsFileCanRead to tell these apart
KernelFsFileOffset kernelFsFileGetLen(const char *path);
KernelFsFileOffset kernelFsFileGetLenFd(KernelFsFd fd); // equivalent to kernelFsFileGetLen on the fd's path, but faster for files stored directly in RAM

bool kernelFsFileCreate(const char *path);
bool kernelFsFileCreateWithSize(const char *path, KernelFsFileOffset size);
bool kernelFsDirectoryCreate(const char *path); // only supported within FAT volumes (MiniFs has no sub-directories)
bool kernelFsFileDelete(const char *path); // fails if file is open, or path is a non-empty directory (can remove devices files also, unmounting as required)
bool kernelFsFileRename(const char *oldPath, const char *newPath); // moves a file (or a directory, on FAT) within its volume - fails if newPath exists, either path is in a different volume, or anything at or below oldPath is open

bool kernelFsFileFlush(const char *path);

bool kernelFsFileResize(const char *path, KernelFsFileOffset newSize); // path must not be open

// Open allocates a new fd with ref count set to 1
// Dupe increments ref count of given fd, unless it has hit the limit
// DupeOrOpen tries to act as Dupe, and if successful returns the given fd. Otherwise then tries to act as Open, passing on its return value. This is a thin wrapper around the other two calls.
KernelFsFd kernelFsFileOpen(const char *path, KernelFsFdMode mode); // File/directory must exist. Returns KernelFsFdInvalid on failure to open.
bool kernelFsFileDupe(KernelFsFd fd); // Increases the ref count for the given fd (on failure leaves ref count unchanged and returns false)
KernelFsFd kernelFsFileDupeOrOpen(KernelFsFd fd); // See above
unsigned kernelFsFileClose(KernelFsFd fd); // Reduces ref count for the given fd, and if it goes to 0 then closes the fd. Accepts KernelFsFdInvalid (doing nothing). Returns new ref count

KStr kernelFsGetFilePath(KernelFsFd fd); // returns a null kstr if fd not open
unsigned kernelFsGetFileRefCount(KernelFsFd fd); // returns 0 if fd not open
KernelFsFdMode kernelFsGetFileMode(KernelFsFd fd); // returns KernelFsFdModeNone if fd not open

// The following functions are for non-directory files only.
KernelFsFileOffset kernelFsFileRead(KernelFsFd fd, uint8_t *data, KernelFsFileOffset dataLen); // Returns number of bytes read
KernelFsFileOffset kernelFsFileReadOffset(KernelFsFd fd, KernelFsFileOffset offset, uint8_t *data, KernelFsFileOffset dataLen); // offset is ignored for character device files. Returns number of bytes read.
bool kernelFsFileCanRead(KernelFsFd fd); // character device files may return false if a read would block, all other files return true (as they never block)

bool kernelFsFileReadByte(KernelFsFd fd, KernelFsFileOffset offset, uint8_t *value);
bool kernelFsFileReadWord(KernelFsFd fd, KernelFsFileOffset offset, uint16_t *value);
bool kernelFsFileReadDoubleWord(KernelFsFd fd, KernelFsFileOffset offset, uint32_t *value);

KernelFsFileOffset kernelFsFileWrite(KernelFsFd fd, const uint8_t *data, KernelFsFileOffset dataLen); // Returns number of bytes written
KernelFsFileOffset kernelFsFileWriteOffset(KernelFsFd fd, KernelFsFileOffset offset, const uint8_t *data, KernelFsFileOffset dataLen); // offset is ignored for character device files. Returns number of bytes written
bool kernelFsFileCanWrite(KernelFsFd fd); // character device files may return false if a write would block, all other files return true (as they never block)

bool kernelFsFileWriteByte(KernelFsFd fd, KernelFsFileOffset offset, uint8_t value);

KernelFsFileOffset kernelFsFileAppend(KernelFsFd fd, const uint8_t *data, KernelFsFileOffset dataLen); // Grows the file open as fd and writes data at its old end (for character devices this is a plain write). Fails if any other fd has the file open (as it cannot be resized then). Returns number of bytes written

// Direct access: if the file open as fd (which must be open read-write, on a writable device) is stored contiguously in directly addressable RAM
// (e.g. a file in /tmp while it is backed by /dev/ram), fills in region with its contents (not including any spare space at the end) and returns true.
// Otherwise returns false and the regular read/write functions must be used.
// The region is only valid until kernelFsLayoutGeneration changes (which happens whenever a file is created, deleted or resized, a device is added, updated or removed, or a new fd is opened).
bool kernelFsFileGetDirect(KernelFsFd fd, KernelFsDirectRegion *region);
const KernelFsDirectRegion *kernelFsFileGetDirectCached(KernelFsFd fd); // as kernelFsFileGetDirect but without checking the fd's mode, and cached (until kernelFsLayoutGeneration changes) - returns NULL if direct access is unavailable
// If the given file is stored contiguously in flash (e.g. a file in one of the built-in read-only volumes), fills in region and returns true,
// so that it can be read with kernelFsFlashRead without going through the filesystem. Flash volumes never change, so the region stays valid while the fd is open.
bool kernelFsFileGetFlash(KernelFsFd fd, KernelFsFlashRegion *region);
void kernelFsFlashRead(const KernelFsFlashRegion *region, uint16_t offset, uint8_t *data, uint16_t len); // caller must check offset+len<=region->len
extern uint16_t kernelFsLayoutGeneration;
bool kernelFsFileWriteWord(KernelFsFd fd, KernelFsFileOffset offset, uint16_t value);
bool kernelFsFileWriteDoubleWord(KernelFsFd fd, KernelFsFileOffset offset, uint32_t value);

// The following functions are for directory files only.
bool kernelFsDirectoryGetChild(KernelFsFd fd, unsigned childNum, char childPath[KernelFsPathMax]);

////////////////////////////////////////////////////////////////////////////////
// Path functions
////////////////////////////////////////////////////////////////////////////////

bool kernelFsPathIsValid(const char *path); // All paths are absolute so must start with '/'.

void kernelFsPathNormalise(char *path); // Simplifies a path in-place by substitutions such as '//'->'/', '/x/../'->'/', '/./'->'/' and '/..'->'/' (relative paths are also accepted, though leading '..' components are kept).

void kernelFsPathSplit(char *path, char **dirnamePtr, char **basenamePtr); // Modifies given path, which must be kept around as long as dirname and basename are needed
void kernelFsPathSplitStatic(const char *path, char **dirnamePtr, char **basenamePtr); // like kernelFsPathSplit but makes a copy of the given path (to a global buffer, and thus not re-entrant)
void kernelFsPathSplitStaticKStr(KStr kstr, char **dirnamePtr, char **basenamePtr);

////////////////////////////////////////////////////////////////////////////////
// Misc functions
////////////////////////////////////////////////////////////////////////////////


// These two functions can be passed to the miniFsMount functions to allow reading/writing a MiniFs volume in an open file,
// with the fd passed as the userData field (cast via uintptr_t)
uint16_t kernelFsFdMiniFsReadWrapper(uint16_t addr, uint8_t *data, uint16_t len, void *userData);
uint16_t kernelFsFdMiniFsWriteWrapper(uint16_t addr, const uint8_t *data, uint16_t len, void *userData);

#endif
