#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARDUINO
#else
#include <unistd.h>
#endif

#include "fat.h"
#include "kernelfs.h"
#include "log.h"
#include "minifs.h"
#include "ktime.h"
#include "util.h"

#define KernelFsDevicesMax 128
typedef uint8_t KernelFsDeviceIndex;

typedef uint8_t KernelFsDeviceType;
#define KernelFsDeviceTypeBlock 0
#define KernelFsDeviceTypeCharacter 1
#define KernelFsDeviceTypeDirectory 2
#define KernelFsDeviceTypeNB 3
#define KernelFsDeviceTypeBits 2

STATICASSERT(KernelFsDeviceTypeBits+1+1+4==8);
typedef struct {
	KStr mountPoint;

	KernelFsDeviceFunctor *functor;
	void *userData;

	uint8_t type:KernelFsDeviceTypeBits; // type is KernelFsDeviceType
	uint8_t characterCanOpenManyFlag:1;
	uint8_t writable:1;
	uint8_t reserved:4;

	// Type-specific data follows
} KernelFsDeviceCommon;

typedef struct {
	KernelFsDeviceCommon common;
} KernelFsDeviceCharacter;

typedef struct {
	KernelFsDeviceCommon common;

	KernelFsFileOffset size;
	KernelFsBlockDeviceFormat format;
} KernelFsDeviceBlock;

typedef union {
	KernelFsDeviceCommon common; // can always be accessed
	KernelFsDeviceBlock block;
	KernelFsDeviceCharacter character;
} KernelFsDevice;

typedef struct {
	KStr path; // also stores ref counter in spare bits - see kstrGetSpare and kstrSetSpare
	KernelFsDeviceIndex deviceIndex; // index of the device the file is on, with KernelFsFdtDeviceIndexIsDeviceFlag set if the file is the device itself (rather than a file within it) - only valid if path is non-null
} KernelFsFdtEntry;

// Caching whether an fd is the device itself saves a string comparison on every read/write.
// Device indices are less than KernelFsDevicesMax so the top bit is free to use as this flag.
#define KernelFsFdtDeviceIndexIsDeviceFlag ((KernelFsDeviceIndex)0x80)
#define KernelFsFdtDeviceIndexMask ((KernelFsDeviceIndex)0x7F)
STATICASSERT(KernelFsDevicesMax<=KernelFsFdtDeviceIndexIsDeviceFlag);

typedef struct {
	KernelFsFdtEntry fdt[KernelFsFdMax];

	KernelFsDevice devices[KernelFsDevicesMax];
} KernelFsData;

KernelFsData kernelFsData;

uint16_t kernelFsLayoutGeneration=0; // see kernelFsFileGetDirect

// Called whenever kernelFsLayoutGeneration should change (also clearing the FAT path lookup cache, as files may have been added or removed)
static inline void kernelFsLayoutChanged(void) {
	++kernelFsLayoutGeneration;
	fatLookupCacheInvalidate();
}

// FAT volumes are mounted (their boot sector read) for every operation, so the result of the last mount is kept, until the layout changes (e.g. a device is added or removed)
// (otherwise e.g. each small read of a file on an SD card would read the boot sector again, evicting the block the read wants from the card's one block cache)
Fat kernelFsFatMountCache;
const KernelFsDevice *kernelFsFatMountCacheDevice=NULL;
uint16_t kernelFsFatMountCacheGeneration;

// Small cache of direct regions for recently accessed files (see kernelFsFileGetDirect), used to speed up reads/writes of files such as pipe backing files in /tmp.
// Entries are keyed on fd and kernelFsLayoutGeneration (which also changes whenever a new fd is opened, as fds are reused).
typedef struct {
	KernelFsDirectRegion region; // region.ptr is NULL if direct access is unavailable for this fd
	uint16_t generation;
	KernelFsFd fd;
} KernelFsDirectCacheEntry;
#define KernelFsDirectCacheSize 2
KernelFsDirectCacheEntry kernelFsDirectCache[KernelFsDirectCacheSize];
uint8_t kernelFsDirectCacheNext=0;

// The MiniFs volume (block device) last mounted by kernelFsDeviceMiniFsMount, with its direct access region if it is stored in RAM (e.g. /tmp on /dev/ram),
// given to MiniFs so that its many small reads and writes of its header are simple memory accesses (keyed on kernelFsLayoutGeneration as above)
KernelFsDeviceIndex kernelFsDevicesUsedEnd=0; // devices at this index and above are all unused (so loops over the devices can stop here)

const KernelFsDevice *kernelFsMiniFsDirectDevice=NULL;
uint16_t kernelFsMiniFsDirectGeneration;
KernelFsDirectRegion kernelFsMiniFsDirectRegion; // ptr is NULL if direct access is unavailable

char kernelFsPathSplitStaticBuf[KernelFsPathMax];

////////////////////////////////////////////////////////////////////////////////
// Private prototypes
////////////////////////////////////////////////////////////////////////////////

bool kernelFsPathIsDevice(const char *path);
bool kernelFsFileResizeRaw(const char *path, KernelFsFileOffset newSize); // as kernelFsFileResize but without checking whether the file is open
bool kernelFsPathIsDeviceKStr(KStr path);
bool kernelFsFileCanOpenMany(const char *path);
KernelFsDevice *kernelFsGetDeviceFromPath(const char *path);
KernelFsDevice *kernelFsGetDeviceFromPathKStr(KStr path);
KernelFsDevice *kernelFsGetDeviceFromPathRecursive(const char *path, char **subPath); // if a device is found and subPath is non-NULL, then *subPath is set to point into path after the device's mount point
KernelFsDevice *kernelFsGetDeviceFromPathRecursiveKStr(const KStr *path, KStr *subPath); // if a device is found and subPath is non-NULL, then *subPath is set to point into path after the device's mount point (so *path must outlive *subPath)
KernelFsDeviceIndex kernelFsGetDeviceIndexFromDevice(const KernelFsDevice *device);
bool kernelFsFileGetDirectRaw(KernelFsFd fd, KernelFsDirectRegion *region); // like kernelFsFileGetDirect but without checking the fd's mode
KernelFsDevice *kernelFsGetFatDeviceFromPath(const char *path, char **subPath); // if path is within (but not the mount point of) a FAT volume, returns the device and sets *subPath to the path within the volume, otherwise returns NULL
bool kernelFsFatGetChildN(KernelFsDevice *device, KStr subPath, unsigned childNum, char childPath[KernelFsPathMax]); // childPath should initially hold the directory path, the child's name is appended (children whose full path would be too long are skipped)

KernelFsDevice *kernelFsAddDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, KernelFsDeviceType type, bool writable);

// Each device's mount point has a small hash stored in its spare bits, so that the lookups by path (which are done for almost every file
// operation, and loop over every device - most of them /dev/pinN - with mount points mostly stored in flash) can skip almost every device
// without comparing strings. kernelFsPathPrefixHashMask gives a bit for the hash of the path itself and each of its parent directories.
#define KernelFsMountPointHashMax KStrSpareMax
STATICASSERT(KernelFsMountPointHashMax%8==0);
uint8_t kernelFsPathHashStep(uint8_t hash, char c);
uint8_t kernelFsPathHashFinal(uint8_t hash);
uint8_t kernelFsPathHash(const char *path);
uint8_t kernelFsPathHashKStr(KStr path);
typedef struct {
	uint8_t bytes[KernelFsMountPointHashMax/8]; // bit per hash (stored as bytes, as AVR has no barrel shifter and so shifting a 32 bit value by a variable amount is slow)
} KernelFsPathHashMask;
void kernelFsPathPrefixHashMask(const char *path, KernelFsPathHashMask *mask);
void kernelFsPathPrefixHashMaskKStr(KStr path, KernelFsPathHashMask *mask);
void kernelFsPathHashMaskAdd(KernelFsPathHashMask *mask, uint8_t hash);
bool kernelFsPathHashMaskHas(const KernelFsPathHashMask *mask, uint8_t hash);
void kernelFsRemoveDeviceFileRaw(KernelFsDevice *device);

bool kernelFsDeviceIsChildOfPath(KernelFsDevice *device, const char *parentDir);

// In following functions subPath is relative to the device in question.
// E.g. if device is mounted to '/media/sd' and subPath is 'folder123' then function will query full path '/media/sd/folder123'.
// If subPath is NULL or an empty string then queries device's mount point.
bool kernelFsDeviceIsDir(const KernelFsDevice *device, const char *subPath);
bool kernelFsDeviceIsDirEmpty(const KernelFsDevice *device, const char *subPath);

bool kernelFsDeviceInvokeFunctorCommonFlush(KernelFsDevice *device);

int16_t kernelFsDeviceInvokeFunctorCharacterRead(KernelFsDevice *device);
bool kernelFsDeviceInvokeFunctorCharacterCanRead(KernelFsDevice *device);
KernelFsFileOffset kernelFsDeviceInvokeFunctorCharacterWrite(KernelFsDevice *device, const uint8_t *data, KernelFsFileOffset len);
bool kernelFsDeviceInvokeFunctorCharacterCanWrite(KernelFsDevice *device);

KernelFsFileOffset kernelFsDeviceInvokeFunctorBlockRead(KernelFsDevice *device, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr);
KernelFsFileOffset kernelFsDeviceInvokeFunctorBlockWrite(KernelFsDevice *device, const uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr);

// The following functions deal with logic handling the mode and ref count stored in the spare bits of fdt path fields.
STATICASSERT(KernelFsFdModeNone==0); // so that make function can return 0 for error unambiguously
STATICASSERT(KStrSpareBits>=KernelFsFdModeBits+2); // make sure we have at least 2 bits for ref counts

#define KernelFsFdRefCountBits (KStrSpareBits-KernelFsFdModeBits)
#define KernelFsFdRefCountMax ((1u)<<KernelFsFdRefCountBits)

uint8_t kernelFsFdPathSpareMake(KernelFsFdMode mode, unsigned refCount); // returns 0 on error (bad mode or ref count)
KernelFsFdMode kernelFsFdPathSpareGetMode(uint8_t spare);
unsigned kernelFsFdPathSpareGetRefCount(uint8_t spare);

uint8_t kernelFsGetFileSpare(KernelFsFd fd);
void kernelFsSetFileSpare(KernelFsFd fd, uint8_t spare);

// These two functions can be passed to the miniFsMount functions to allow reading/writing a MiniFs volume in an open file,
// with the KernelFsDevice pointer passed as the userData field
uint16_t kernelFsDeviceMiniFsReadWrapper(uint16_t addr, uint8_t *data, uint16_t len, void *userData);
uint16_t kernelFsDeviceMiniFsWriteWrapper(uint16_t addr, const uint8_t *data, uint16_t len, void *userData);
bool kernelFsDeviceMiniFsMount(MiniFs *miniFs, const KernelFsDevice *device, bool writable, bool safe); // mounts the MiniFs volume on a device (giving MiniFs direct access if it is stored in RAM), with consistency checks if safe is true

// These two functions can be passed to the fatMount functions to allow reading/writing a FAT volume in an open file,
// with the KernelFsDevice pointer passed as the userData field
bool kernelFsFatMountFast(Fat *fat, const KernelFsDevice *device, bool writable); // fatMountFast, but reusing the last result where possible (see kernelFsFatMountCache)
uint32_t kernelFsFatReadWrapper(uint32_t addr, uint8_t *data, uint32_t len, void *userData);
uint32_t kernelFsFatWriteWrapper(uint32_t addr, const uint8_t *data, uint32_t len, void *userData);

////////////////////////////////////////////////////////////////////////////////
// Public functions
////////////////////////////////////////////////////////////////////////////////

void kernelFsInit(void) {
	// Clear direct access cache
	for(uint8_t i=0; i<KernelFsDirectCacheSize; ++i)
		kernelFsDirectCache[i].fd=KernelFsFdInvalid;
	kernelFsMiniFsDirectDevice=NULL;

	// Clear file descriptor table
	for(KernelFsFd i=0; i<KernelFsFdMax; ++i) {
		kernelFsData.fdt[i].path=kstrNull();
		kernelFsData.fdt[i].deviceIndex=KernelFsDevicesMax;
	}

	// Clear virtual device array
	for(KernelFsDeviceIndex i=0; i<KernelFsDevicesMax; ++i)
		kernelFsData.devices[i].common.type=KernelFsDeviceTypeNB;
	kernelFsDevicesUsedEnd=0;
}

static const uint8_t kernelFsPathHashMaskBits[8]={1, 2, 4, 8, 16, 32, 64, 128};

void kernelFsPathHashMaskAdd(KernelFsPathHashMask *mask, uint8_t hash) {
	mask->bytes[hash/8]|=kernelFsPathHashMaskBits[hash%8];
}

bool kernelFsPathHashMaskHas(const KernelFsPathHashMask *mask, uint8_t hash) {
	return (mask->bytes[hash/8] & kernelFsPathHashMaskBits[hash%8]);
}

void kernelFsQuit(void) {
	// Free memory used in file descriptor table.
	for(KernelFsFd i=0; i<KernelFsFdMax; ++i) {
		kstrFree(&kernelFsData.fdt[i].path);
		kernelFsData.fdt[i].deviceIndex=KernelFsDevicesMax;
	}

	// Free virtual device array
	for(KernelFsDeviceIndex i=0; i<KernelFsDevicesMax; ++i) {
		KernelFsDevice *device=&kernelFsData.devices[i];
		if (device->common.type==KernelFsDeviceTypeNB)
			continue;
		kstrFree(&device->common.mountPoint);
		device->common.type=KernelFsDeviceTypeNB;
	}
}

bool kernelFsAddCharacterDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, bool canOpenMany, bool writable) {
	assert(!kstrIsNull(mountPoint));
	assert(functor!=NULL);

	// Check mountPoint and attempt to add to device table.
	KernelFsDevice *device=kernelFsAddDeviceFile(mountPoint, functor, userData, KernelFsDeviceTypeCharacter, writable);
	if (device==NULL)
		return false;

	// Set specific fields.
	device->common.characterCanOpenManyFlag=(canOpenMany || !writable);

	return true;
}

bool kernelFsAddDirectoryDeviceFile(KStr mountPoint) {
	assert(!kstrIsNull(mountPoint));

	// Check mountPoint and attempt to add to device table.
	KernelFsDevice *device=kernelFsAddDeviceFile(mountPoint, NULL, NULL, KernelFsDeviceTypeDirectory, true);
	if (device==NULL)
		return false;

	return true;
}

bool kernelFsAddBlockDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, KernelFsBlockDeviceFormat format, KernelFsFileOffset size, bool writable) {
	assert(!kstrIsNull(mountPoint));
	assert(functor!=NULL);

	// Check mountPoint and attempt to add to device table.
	KernelFsDevice *device=kernelFsAddDeviceFile(mountPoint, functor, userData, KernelFsDeviceTypeBlock, writable);
	if (device==NULL)
		return false;
	device->block.format=format;
	device->block.size=size;

	// Attempt to mount
	switch(format) {
		case KernelFsBlockDeviceFormatCustomMiniFs: {
			MiniFs miniFs;
			if (!kernelFsDeviceMiniFsMount(&miniFs, device, writable, true))
				goto error;
			miniFsUnmount(&miniFs);
		} break;
		case KernelFsBlockDeviceFormatFlatFile:
		break;
		case KernelFsBlockDeviceFormatFat: {
			Fat fat;
			if (!fatMountSafe(&fat, &kernelFsFatReadWrapper, (writable ? &kernelFsFatWriteWrapper : NULL), device))
				goto error;
			fatUnmount(&fat);
		} break;
		case KernelFsBlockDeviceFormatNB:
			goto error;
		break;
	}

	return true;

	error:
	kernelFsRemoveDeviceFileRaw(device);
	return false;
}

void kernelFsRemoveDeviceFile(const char *mountPoint) {
	assert(mountPoint!=NULL);

	KernelFsDevice *device=kernelFsGetDeviceFromPath(mountPoint);
	if (device!=NULL)
		kernelFsRemoveDeviceFileRaw(device);
}

bool kernelFsUpdateBlockDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, KernelFsBlockDeviceFormat format, KernelFsFileOffset size, bool writable) {
	assert(!kstrIsNull(mountPoint));
	assert(functor!=NULL);

	kernelFsLayoutChanged();

	// Find device
	KernelFsDevice *device=kernelFsGetDeviceFromPathKStr(mountPoint);
	if (device==NULL)
		return false;

	// Update device fields
	KernelFsDevice oldDevice=*device;

	device->common.functor=functor;
	device->common.userData=userData;
	device->common.type=KernelFsDeviceTypeBlock;
	device->common.writable=writable;

	device->block.format=format;
	device->block.size=size;

	// Attempt to mount
	switch(format) {
		case KernelFsBlockDeviceFormatCustomMiniFs: {
			MiniFs miniFs;
			if (!kernelFsDeviceMiniFsMount(&miniFs, device, writable, true))
				goto error;
			miniFsUnmount(&miniFs);
		} break;
		case KernelFsBlockDeviceFormatFat: {
			Fat fat;
			if (!fatMountSafe(&fat, &kernelFsFatReadWrapper, (writable ? &kernelFsFatWriteWrapper : NULL), device))
				goto error;
			fatUnmount(&fat);
		} break;
		case KernelFsBlockDeviceFormatFlatFile:
		break;
		case KernelFsBlockDeviceFormatNB:
			goto error;
		break;
	}

	return true;

	error:

	// Restore device fields
	*device=oldDevice;

	return false;
}

void *kernelFsDeviceFileGetUserData(const char *mountPoint) {
	assert(mountPoint!=NULL);

	KernelFsDevice *device=kernelFsGetDeviceFromPath(mountPoint);
	if (device!=NULL)
		return device->common.userData;

	return NULL;
}

KernelFsDeviceFunctor *kernelFsDeviceFileGetFunctor(const char *mountPoint) {
	assert(mountPoint!=NULL);

	KernelFsDevice *device=kernelFsGetDeviceFromPath(mountPoint);
	return (device!=NULL ? device->common.functor : NULL);
}

bool kernelFsDeviceFileIsInUse(const char *mountPoint) {
	assert(mountPoint!=NULL);

	KernelFsDevice *device=kernelFsGetDeviceFromPath(mountPoint);
	if (device==NULL)
		return false;
	KernelFsDeviceIndex deviceIndex=kernelFsGetDeviceIndexFromDevice(device);

	// Any open files on this device (or the device itself)?
	for(KernelFsFd fd=0; fd<KernelFsFdMax; ++fd)
		if (!kstrIsNull(kernelFsData.fdt[fd].path) && (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask)==deviceIndex)
			return true;

	// Any other devices mounted below this one?
	unsigned mountPointLen=strlen(mountPoint);
	for(KernelFsDeviceIndex i=0; i<kernelFsDevicesUsedEnd; ++i) {
		KernelFsDevice *other=&kernelFsData.devices[i];
		if (other==device || other->common.type==KernelFsDeviceTypeNB)
			continue;
		if (kstrMatchLen(mountPoint, other->common.mountPoint)==mountPointLen && kstrStrlen(other->common.mountPoint)>mountPointLen && kstrGetChar(other->common.mountPoint, mountPointLen)=='/')
			return true;
	}

	return false;
}

bool kernelFsFileExists(const char *path) {
	assert(path!=NULL);

	return kernelFsFileExistsKStr(kstrS((char *)path));
}

bool kernelFsFileExistsKStr(KStr path) {
	assert(!kstrIsNull(path));

	// All paths are absolute (this also rejects the empty string)
	if (kstrGetChar(path, 0)!='/')
		return false;

	// Check for virtual device path
	if (kernelFsPathIsDeviceKStr(path))
		return true;

	// FAT volumes can have sub-directories, so look for the nearest device and ask it about the rest of the path
	// (e.g. for '/media/sd/dir/file' with a FAT volume at '/media/sd' we check 'dir/file' within the volume)
	KStr subPath;
	KernelFsDevice *parentDevice=kernelFsGetDeviceFromPathRecursiveKStr(&path, &subPath);
	if (parentDevice!=NULL && parentDevice->common.type==KernelFsDeviceTypeBlock && parentDevice->block.format==KernelFsBlockDeviceFormatFat) {
		Fat fat;
		if (!kernelFsFatMountFast(&fat, parentDevice, parentDevice->common.writable))
			return false;
		bool res=fatFileExists(&fat, subPath);
		fatUnmount(&fat);
		return res;
	}

	// Find dirname and basename
	char *dirname, *basename;
	kernelFsPathSplitStaticKStr(path, &dirname, &basename);

	// Check for node at dirname
	KernelFsDevice *device=kernelFsGetDeviceFromPath(dirname);
	if (device!=NULL) {
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, device, device->common.writable, false);
						bool res=miniFsFileExists(&miniFs, basename);
						miniFsUnmount(&miniFs);
						return res;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						// Handled above
						return false;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// Not used as directories
			break;
			case KernelFsDeviceTypeDirectory:
				// We have already checked for an explicit device above, so no more children
				return false;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	// No suitable node found
	return false;
}

bool kernelFsFileIsOpen(const char *path) {
	assert(path!=NULL);

	for(KernelFsFd i=0; i<KernelFsFdMax; ++i) {
		if (i==KernelFsFdInvalid)
			continue;

		if (!kstrIsNull(kernelFsData.fdt[i].path) && kstrStrcmp(path, kernelFsData.fdt[i].path)==0)
			return true;
	}
	return false;
}

bool kernelFsFileIsOpenByFd(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	return !kstrIsNull(kernelFsData.fdt[fd].path);
}

bool kernelFsDeviceIsOpenWithMode(KernelFsDeviceFunctor *functor, void *userData, KernelFsFdMode modeMask) {
	for(KernelFsFd fd=0; fd<KernelFsFdMax; ++fd) {
		// Skip unused fds and fds which are not a device itself
		if (kstrIsNull(kernelFsData.fdt[fd].path) || !(kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag))
			continue;

		// Is this the device we are looking for, and open with a matching mode?
		const KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
		if (device->common.functor==functor && device->common.userData==userData && (kernelFsGetFileMode(fd) & modeMask))
			return true;
	}

	return false;
}

bool kernelFsFileIsDir(const char *path) {
	assert(path!=NULL);

	if (!kernelFsPathIsValid(path))
		return false;

	// Grab owning device
	char *subPath;
	KernelFsDevice *device=kernelFsGetDeviceFromPathRecursive(path, &subPath);
	if (device==NULL)
		return false;

	// Check if this subPath of this device is a directory.
	return kernelFsDeviceIsDir(device, subPath);
}

bool kernelFsFileIsDirEmpty(const char *path) {
	assert(path!=NULL);

	// Grab owning device
	char *subPath;
	KernelFsDevice *device=kernelFsGetDeviceFromPathRecursive(path, &subPath);
	if (device==NULL)
		return false;

	// Check if this subPath of this device is an empty directory.
	return kernelFsDeviceIsDirEmpty(device, subPath);
}

bool kernelFsFileIsCharacter(const char *path) {
	assert(path!=NULL);

	// Path must at least be a device file
	KernelFsDevice *device=kernelFsGetDeviceFromPath(path);
	if (device==NULL)
		return false;

	// So check if this device is of the character type.
	return (device->common.type==KernelFsDeviceTypeCharacter);
}

bool kernelFsFileIsCharacterFd(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	if (kstrIsNull(kernelFsData.fdt[fd].path) || !(kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag))
		return false;
	return (kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask].common.type==KernelFsDeviceTypeCharacter);
}

int16_t kernelFsFileReadCharacter(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);
	if (!kernelFsFileIsCharacterFd(fd) || !(kernelFsGetFileMode(fd) & KernelFsFdModeRO))
		return -1;
	int16_t c=kernelFsDeviceInvokeFunctorCharacterRead(&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask]);
	return (c>=0 && c<256 ? c : -1);
}

KernelFsFileOffset kernelFsFileGetLenFd(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return 0;

	// Fast path for files stored directly in RAM
	const KernelFsDirectRegion *direct=kernelFsFileGetDirectCached(fd);
	if (direct!=NULL)
		return direct->len;

	// Otherwise use path
	char path[KernelFsPathMax];
	kstrStrcpy(path, kernelFsData.fdt[fd].path);
	return kernelFsFileGetLen(path);
}

KernelFsFileOffset kernelFsFileGetLen(const char *path) {
	assert(path!=NULL);

	// Invalid path?
	if (!kernelFsPathIsValid(path))
		return 0;

	// Within a FAT volume? (these can have sub-directories so are handled separately)
	char *fatSubPath;
	KernelFsDevice *fatDevice=kernelFsGetFatDeviceFromPath(path, &fatSubPath);
	if (fatDevice!=NULL) {
		Fat fat;
		if (!kernelFsFatMountFast(&fat, fatDevice, fatDevice->common.writable))
			return 0;
		KernelFsFileOffset res=fatFileGetLen(&fat, fatSubPath);
		fatUnmount(&fat);
		return res;
	}

	// Is this a virtual device file?
	KernelFsDevice *device=kernelFsGetDeviceFromPath(path);
	if (device!=NULL) {
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs:
						// These act as directories at the top level (we check below for child)
						return 0;
					break;
					case KernelFsBlockDeviceFormatFlatFile:
						return device->block.size;
					break;
					case KernelFsBlockDeviceFormatFat:
						// These act as directories at the top level (we check below for child)
						return 0;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return 0;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				return 0;
			break;
			case KernelFsDeviceTypeDirectory:
				// This operation cannot be performed on a directory
				return 0;
			break;
			case KernelFsDeviceTypeNB:
			break;
		}
	}

	// Check for being a child of a virtual block device
	char *dirname, *basename;
	kernelFsPathSplitStatic(path, &dirname, &basename);

	KernelFsDevice *parentDevice=kernelFsGetDeviceFromPath(dirname);
	if (parentDevice!=NULL) {
		switch(parentDevice->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(parentDevice->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, parentDevice, parentDevice->common.writable, false);
						KernelFsFileOffset res=miniFsFileGetLen(&miniFs, basename);
						miniFsUnmount(&miniFs);
						return res;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return 0;
					break;
					case KernelFsBlockDeviceFormatFat:
						// Handled above
						return 0;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return 0;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// These are files and thus cannot contain other files
				return 0;
			break;
			case KernelFsDeviceTypeDirectory:
				// Device directories can only contain other virtual devices (which are handled above)
				return 0;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return 0;
}

bool kernelFsFileCreate(const char *path) {
	assert(path!=NULL);

	return kernelFsFileCreateWithSize(path, 0);
}

bool kernelFsDirectoryCreate(const char *path) {
	assert(path!=NULL);

	kernelFsLayoutChanged();

	// Invalid path?
	if (!kernelFsPathIsValid(path))
		return false;

	// Only FAT volumes support sub-directories
	char *fatSubPath;
	KernelFsDevice *fatDevice=kernelFsGetFatDeviceFromPath(path, &fatSubPath);
	if (fatDevice==NULL || !fatDevice->common.writable)
		return false;

	Fat fat;
	if (!kernelFsFatMountFast(&fat, fatDevice, true))
		return false;
	bool res=fatDirCreate(&fat, kstrS(fatSubPath));
	fatUnmount(&fat);
	return res;
}

bool kernelFsFileCreateWithSize(const char *path, KernelFsFileOffset size) {
	assert(path!=NULL);

	kernelFsLayoutChanged();

	// Invalid path?
	if (!kernelFsPathIsValid(path))
		return false;

	// Within a FAT volume? (these can have sub-directories so are handled separately)
	char *fatSubPath;
	KernelFsDevice *fatDevice=kernelFsGetFatDeviceFromPath(path, &fatSubPath);
	if (fatDevice!=NULL) {
		Fat fat;
		if (!kernelFsFatMountFast(&fat, fatDevice, fatDevice->common.writable))
			return false;
		bool res=(fatDevice->common.writable && fatFileCreate(&fat, kstrS(fatSubPath), size));
		fatUnmount(&fat);
		return res;
	}

	// Find dirname and basename
	char *dirname, *basename;
	kernelFsPathSplitStatic(path, &dirname, &basename);

	// Check for node at dirname
	KernelFsDevice *device=kernelFsGetDeviceFromPath(dirname);
	if (device!=NULL) {
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						// In theory we can create files on a MiniFs if it is not mounted read only
						bool res=false;
						if (device->common.writable) {
							MiniFs miniFs;
							kernelFsDeviceMiniFsMount(&miniFs, device, true, false);
							res=miniFsFileCreate(&miniFs, basename, size);
							miniFsUnmount(&miniFs);
						}
						return res;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						// Handled above
						return false;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// Not used as directories
			break;
			case KernelFsDeviceTypeDirectory:
				// Device directories are currently read-only
				return false;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	// No suitable node found
	return false;
}

bool kernelFsFileDelete(const char *path) {
	assert(path!=NULL);

	kernelFsLayoutChanged();

	// Ensure this file is not open
	if (kernelFsFileIsOpen(path))
		return false;

	// Within a FAT volume? (these can have sub-directories so are handled separately)
	char *fatSubPath;
	KernelFsDevice *fatDevice=kernelFsGetFatDeviceFromPath(path, &fatSubPath);
	if (fatDevice!=NULL) {
		Fat fat;
		if (!kernelFsFatMountFast(&fat, fatDevice, fatDevice->common.writable))
			return false;
		bool res=(fatDevice->common.writable && fatFileDelete(&fat, kstrS(fatSubPath)));
		fatUnmount(&fat);
		return res;
	}

	// If this is a directory, check if empty
	KernelFsDevice *device=kernelFsGetDeviceFromPath(path);
	if (device!=NULL && kernelFsDeviceIsDir(device, "") && !kernelFsDeviceIsDirEmpty(device, ""))
		return false;

	// Is this a virtual device file?
	if (device!=NULL) {
		// Type-specific logic
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs:
						// Nothing to do - we don't keep the volume mounted as mounting is free
					break;
					case KernelFsBlockDeviceFormatFlatFile:
						// Nothing special to do
					break;
					case KernelFsBlockDeviceFormatFat:
						// Nothing special to do
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
			case KernelFsDeviceTypeDirectory:
				// Nothing to do
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
				return false;
			break;
		}

		// Remove device
		kernelFsRemoveDeviceFileRaw(device);

		return true;
	}

	// Check for being a child of a virtual block device
	char *dirname, *basename;
	kernelFsPathSplitStatic(path, &dirname, &basename);

	KernelFsDevice *parentDevice=kernelFsGetDeviceFromPath(dirname);
	if (parentDevice!=NULL) {
		switch(parentDevice->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(parentDevice->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, parentDevice, parentDevice->common.writable, false);
						bool res=miniFsFileDelete(&miniFs, basename);
						miniFsUnmount(&miniFs);
						return res;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						// Handled above
						return false;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return false;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// These cannot act as directories
				return false;
			break;
			case KernelFsDeviceTypeDirectory:
				// Currently these can only contain other virtual devices, and so we would have found it above
				return false;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return false;
}

bool kernelFsFileRename(const char *oldPath, const char *newPath) {
	assert(oldPath!=NULL);
	assert(newPath!=NULL);

	// The new path must not exist, or be within the old one (e.g. moving a directory into itself)
	unsigned oldPathLen=strlen(oldPath);
	if (kernelFsFileExists(newPath) || (strncmp(oldPath, newPath, oldPathLen)==0 && (newPath[oldPathLen]=='/' || newPath[oldPathLen]=='\0')))
		return false;

	// Nothing at or below the old path can be open (fds refer to files by path), and device files (e.g. mount points) cannot be moved
	for(KernelFsFd i=0; i<KernelFsFdMax; ++i) {
		if (i==KernelFsFdInvalid || kstrIsNull(kernelFsData.fdt[i].path))
			continue;
		unsigned matchLen=kstrMatchLen(oldPath, kernelFsData.fdt[i].path);
		if (matchLen==oldPathLen) {
			char c=kstrGetChar(kernelFsData.fdt[i].path, oldPathLen);
			if (c=='\0' || c=='/')
				return false;
		}
	}
	if (kernelFsPathIsDevice(oldPath))
		return false;

	kernelFsLayoutChanged();

	// Within a FAT volume? Both paths must be in the same one
	char *oldSubPath, *newSubPath;
	KernelFsDevice *oldDevice=kernelFsGetFatDeviceFromPath(oldPath, &oldSubPath);
	if (oldDevice!=NULL) {
		if (kernelFsGetFatDeviceFromPath(newPath, &newSubPath)!=oldDevice || !oldDevice->common.writable)
			return false;
		Fat fat;
		if (!kernelFsFatMountFast(&fat, oldDevice, true))
			return false;
		bool res=fatFileRename(&fat, kstrS(oldSubPath), kstrS(newSubPath));
		fatUnmount(&fat);
		return res;
	}

	// Otherwise both must be in the same MiniFs volume (which has no sub-directories, so both paths' parents must be its mount point)
	const char *oldBasename=strrchr(oldPath, '/');
	const char *newBasename=strrchr(newPath, '/');
	if (oldBasename==NULL || newBasename==NULL || oldBasename-oldPath!=newBasename-newPath || strncmp(oldPath, newPath, oldBasename-oldPath)!=0)
		return false;
	++oldBasename;
	++newBasename;

	char *subPath;
	KernelFsDevice *device=kernelFsGetDeviceFromPathRecursive(oldPath, &subPath);
	if (device==NULL || device->common.type!=KernelFsDeviceTypeBlock || device->block.format!=KernelFsBlockDeviceFormatCustomMiniFs || !device->common.writable || strcmp(subPath, oldBasename)!=0)
		return false;

	MiniFs miniFs;
	if (!kernelFsDeviceMiniFsMount(&miniFs, device, true, false))
		return false;
	bool res=miniFsFileRename(&miniFs, oldBasename, newBasename);
	miniFsUnmount(&miniFs);
	return res;
}

bool kernelFsGetVolumeN(unsigned n, char mountPoint[KernelFsPathMax], bool *writable) {
	for(KernelFsDeviceIndex i=0; i<kernelFsDevicesUsedEnd; ++i) {
		const KernelFsDevice *device=&kernelFsData.devices[i];
		if (device->common.type!=KernelFsDeviceTypeBlock || (device->block.format!=KernelFsBlockDeviceFormatCustomMiniFs && device->block.format!=KernelFsBlockDeviceFormatFat))
			continue;
		if (n>0) {
			--n;
			continue;
		}
		if (kstrStrlen(device->common.mountPoint)>=KernelFsPathMax)
			return false;
		kstrStrcpy(mountPoint, device->common.mountPoint);
		*writable=device->common.writable;
		return true;
	}
	return false;
}

bool kernelFsGetVolumeSpace(const char *path, uint32_t *total, uint32_t *free) {
	assert(path!=NULL);

	KernelFsDevice *device=kernelFsGetDeviceFromPathRecursive(path, NULL);
	if (device==NULL || device->common.type!=KernelFsDeviceTypeBlock)
		return false;

	switch(device->block.format) {
		case KernelFsBlockDeviceFormatCustomMiniFs: {
			MiniFs miniFs;
			if (!kernelFsDeviceMiniFsMount(&miniFs, device, false, false))
				return false;
			*total=miniFsGetTotalSize(&miniFs);
			*free=miniFsGetFreeSpace(&miniFs);
			miniFsUnmount(&miniFs);
			return true;
		} break;
		case KernelFsBlockDeviceFormatFat: {
			Fat fat;
			if (!kernelFsFatMountFast(&fat, device, device->common.writable))
				return false;
			bool res=fatGetSpace(&fat, total, free);
			fatUnmount(&fat);
			return res;
		} break;
		case KernelFsBlockDeviceFormatFlatFile:
			*total=device->block.size;
			*free=0;
			return true;
		break;
		case KernelFsBlockDeviceFormatNB:
		break;
	}

	return false;
}

bool kernelFsFileFlush(const char *path) {
	assert(path!=NULL);

	// Invalid path?
	if (!kernelFsPathIsValid(path))
		return false;

	// Is this a virtual device file?
	KernelFsDevice *device=kernelFsGetDeviceFromPath(path);
	if (device!=NULL)
		return kernelFsDeviceInvokeFunctorCommonFlush(device);

	// Check for being a child of a virtual block device
	char *dirname, *basename;
	kernelFsPathSplitStatic(path, &dirname, &basename);

	KernelFsDevice *parentDevice=kernelFsGetDeviceFromPath(dirname);
	if (parentDevice!=NULL)
		return kernelFsDeviceInvokeFunctorCommonFlush(parentDevice);

	return false;
}

bool kernelFsFileResize(const char *path, KernelFsFileOffset newSize) {
	assert(path!=NULL);

	// Ensure this file is not open
	if (kernelFsFileIsOpen(path))
		return false;

	return kernelFsFileResizeRaw(path, newSize);
}

bool kernelFsFileResizeRaw(const char *path, KernelFsFileOffset newSize) {
	assert(path!=NULL);

	kernelFsLayoutChanged();

	// Invalid path?
	if (!kernelFsPathIsValid(path))
		return false;

	// Within a FAT volume? (these can have sub-directories so are handled separately)
	char *fatSubPath;
	KernelFsDevice *fatDevice=kernelFsGetFatDeviceFromPath(path, &fatSubPath);
	if (fatDevice!=NULL) {
		Fat fat;
		if (!kernelFsFatMountFast(&fat, fatDevice, fatDevice->common.writable))
			return false;
		bool res=(fatDevice->common.writable && fatFileResize(&fat, kstrS(fatSubPath), newSize));
		fatUnmount(&fat);
		return res;
	}

	// Is this a virtual device file?
	if (kernelFsGetDeviceFromPath(path)!=NULL) {
		// Cannot resize virtual devices
		return false;
	}

	// Check for being a child of a virtual block device
	char *dirname, *basename;
	kernelFsPathSplitStatic(path, &dirname, &basename);

	KernelFsDevice *parentDevice=kernelFsGetDeviceFromPath(dirname);
	if (parentDevice!=NULL) {
		switch(parentDevice->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(parentDevice->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						if (newSize>=UINT16_MAX)
							return false; // minifs limits files to 64kb
						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, parentDevice, parentDevice->common.writable, false);
						bool res=miniFsFileResize(&miniFs, basename, newSize);
						miniFsUnmount(&miniFs);
						return res;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						// Handled above
						return false;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return false;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
			case KernelFsDeviceTypeDirectory:
				return false;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return false;
}

KernelFsFd kernelFsFileOpen(const char *path, KernelFsFdMode mode) {
	assert(path!=NULL);

	// Invalid path?
	if (!kernelFsPathIsValid(path))
		return KernelFsFdInvalid;

	// Invalid mode?
	if (mode==KernelFsFdModeNone || mode>=KernelFsFdModeMax)
		return KernelFsFdInvalid;

	// Check file exists.
	if (!kernelFsFileExists(path))
		return KernelFsFdInvalid;

	// Check if this file is already open and also look for an empty slot to use if not (we use the lowest free fd).
	KernelFsFd newFd=KernelFsFdInvalid;
	bool alreadyOpen=false;
	for(KernelFsFd i=0; i<KernelFsFdMax; ++i) {
		if (i==KernelFsFdInvalid)
			continue;

		if (kstrIsNull(kernelFsData.fdt[i].path)) {
			if (newFd==KernelFsFdInvalid)
				newFd=i; // If we suceed we can use this slot
		} else if (kstrStrcmp(path, kernelFsData.fdt[i].path)==0)
			alreadyOpen=true;
	}

	// No free slots?
	if (newFd==KernelFsFdInvalid)
		return KernelFsFdInvalid;

	// If file is already open, decide if it can be opened more than once
	if (alreadyOpen && !kernelFsFileCanOpenMany(path))
		return KernelFsFdInvalid;

	// Update file descriptor table.
	kernelFsData.fdt[newFd].path=kstrC(path);
	if (kstrIsNull(kernelFsData.fdt[newFd].path))
		return KernelFsFdInvalid; // Out of memory

	kernelFsSetFileSpare(newFd, kernelFsFdPathSpareMake(mode, 1)); // store mode and refcount=1 in spare bits of path string

	// Grab device index to save doing this repeatedly in the future
	KernelFsDevice *device=kernelFsGetDeviceFromPathRecursive(path, NULL);
	if (device==NULL) {
		// File shouldn't have passed earlier kernelFsFileExists test but this code is here for safety.
		kstrFree(&kernelFsData.fdt[newFd].path);
		return KernelFsFdInvalid;
	}

	++kernelFsLayoutGeneration; // fds are reused, so invalidate any direct access caches keyed on them (but the FAT lookup cache is still valid, as no files have changed)
	kernelFsData.fdt[newFd].deviceIndex=kernelFsGetDeviceIndexFromDevice(device);
	if (kstrStrcmp(path, device->common.mountPoint)==0)
		kernelFsData.fdt[newFd].deviceIndex|=KernelFsFdtDeviceIndexIsDeviceFlag;

	return newFd;
}

bool kernelFsFileDupe(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Is the given fd even in use?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return false;

	// Increase ref count
	uint8_t spare=kernelFsGetFileSpare(fd);
	unsigned refCount=kernelFsFdPathSpareGetRefCount(spare);
	++refCount;
	if (refCount>=KernelFsFdRefCountMax)
		return false;
	kernelFsSetFileSpare(fd, kernelFsFdPathSpareMake(kernelFsFdPathSpareGetMode(spare), refCount));

	return true;
}

KernelFsFd kernelFsFileDupeOrOpen(KernelFsFd fd) {
	// First attempt to simply increase the ref count on the existing fd as this is very cheap
	if (kernelFsFileDupe(fd))
		return fd;

	// Otherwise try to open again with a new fd and a fresh ref count of 1
	KStr pathK=kernelFsGetFilePath(fd);
	if (kstrIsNull(pathK))
		return KernelFsFdInvalid;

	char path[KernelFsPathMax];
	kstrStrcpy(path, pathK);

	return kernelFsFileOpen(path, kernelFsGetFileMode(fd));
}

unsigned kernelFsFileClose(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Is the given fd even in use?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return 0;

	// Reduce ref count
	uint8_t spare=kernelFsGetFileSpare(fd);
	unsigned refCount=kernelFsFdPathSpareGetRefCount(spare);
	--refCount;
	kernelFsSetFileSpare(fd, kernelFsFdPathSpareMake(kernelFsFdPathSpareGetMode(spare), refCount));

	// If ref count is now 0, clear from file descriptor table.
	if (refCount==0) {
		kstrFree(&kernelFsData.fdt[fd].path);
		kernelFsData.fdt[fd].deviceIndex=KernelFsDevicesMax;
	}

	return refCount;
}

KStr kernelFsGetFilePath(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	return kernelFsData.fdt[fd].path;
}

unsigned kernelFsGetFileRefCount(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Fd not open?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return 0;

	// Extract ref count
	uint8_t spare=kernelFsGetFileSpare(fd);
	return kernelFsFdPathSpareGetRefCount(spare);
}

KernelFsFdMode kernelFsGetFileMode(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Fd not open?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return KernelFsFdModeNone;

	// Extract mode
	uint8_t spare=kernelFsGetFileSpare(fd);
	return kernelFsFdPathSpareGetMode(spare);
}

KernelFsFileOffset kernelFsFileRead(KernelFsFd fd, uint8_t *data, KernelFsFileOffset dataLen) {
	assert(fd<KernelFsFdMax);
	assert(data!=NULL);

	return kernelFsFileReadOffset(fd, 0, data, dataLen);
}

bool kernelFsFileGetDirect(KernelFsFd fd, KernelFsDirectRegion *region) {
	assert(fd<KernelFsFdMax);
	assert(region!=NULL);

	// Not open read-write?
	if (kernelFsGetFileMode(fd)!=KernelFsFdModeRW)
		return false;

	return kernelFsFileGetDirectRaw(fd, region);
}

const KernelFsDirectRegion *kernelFsFileGetDirectCached(KernelFsFd fd) {
	// Check cache
	for(uint8_t i=0; i<KernelFsDirectCacheSize; ++i) {
		KernelFsDirectCacheEntry *entry=&kernelFsDirectCache[i];
		if (entry->fd==fd && entry->generation==kernelFsLayoutGeneration)
			return (entry->region.ptr!=NULL ? &entry->region : NULL);
	}

	// Miss - compute and replace oldest entry
	KernelFsDirectCacheEntry *entry=&kernelFsDirectCache[kernelFsDirectCacheNext];
	kernelFsDirectCacheNext=(kernelFsDirectCacheNext+1)%KernelFsDirectCacheSize;
	entry->fd=fd;
	entry->generation=kernelFsLayoutGeneration;
	if (!kernelFsFileGetDirectRaw(fd, &entry->region))
		entry->region.ptr=NULL;
	return (entry->region.ptr!=NULL ? &entry->region : NULL);
}

bool kernelFsFileGetDirectRaw(KernelFsFd fd, KernelFsDirectRegion *region) {
	assert(fd<KernelFsFdMax);
	assert(region!=NULL);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return false;

	// Only writable block devices can offer direct access
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (device->common.type!=KernelFsDeviceTypeBlock || !device->common.writable)
		return false;

	// Ask device for its region (and limit it to the device size for safety)
	KernelFsDirectRegion deviceRegion;
	if (!device->common.functor(KernelFsDeviceFunctorTypeBlockGetDirect, device->common.userData, (uint8_t *)&deviceRegion, 0, 0))
		return false;
	if (deviceRegion.len>device->block.size)
		deviceRegion.len=device->block.size;

	// Is this fd the device itself?
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		if (device->block.format!=KernelFsBlockDeviceFormatFlatFile)
			return false;
		*region=deviceRegion;
		return true;
	}

	// Otherwise fd is a child of the device - only MiniFs stores files contiguously
	if (device->block.format!=KernelFsBlockDeviceFormatCustomMiniFs)
		return false;

	KStr subPath=kstrO(&kernelFsData.fdt[fd].path, kstrStrlen(device->common.mountPoint)+1); // +1 to skip '/' also
	MiniFs miniFs;
	kernelFsDeviceMiniFsMount(&miniFs, device, true, false);
	uint16_t contentOffset, contentLen;
	bool found=miniFsFileGetContentRegionKStr(&miniFs, subPath, &contentOffset, &contentLen);
	miniFsUnmount(&miniFs);
	if (!found || ((uint32_t)contentOffset)+contentLen>deviceRegion.len)
		return false;

	region->ptr=deviceRegion.ptr+contentOffset;
	region->len=contentLen;
	return true;
}

bool kernelFsFileGetFlash(KernelFsFd fd, KernelFsFlashRegion *region) {
	assert(fd<KernelFsFdMax);
	assert(region!=NULL);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return false;

	// Only read-only block devices can be in flash
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (device->common.type!=KernelFsDeviceTypeBlock || device->common.writable)
		return false;

	// Ask device for its region (and limit it to the device size for safety)
	KernelFsFlashRegion deviceRegion;
	if (!device->common.functor(KernelFsDeviceFunctorTypeBlockGetFlash, device->common.userData, (uint8_t *)&deviceRegion, 0, 0))
		return false;
	if (deviceRegion.len>device->block.size)
		deviceRegion.len=device->block.size;

	// Is this fd the device itself?
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		if (device->block.format!=KernelFsBlockDeviceFormatFlatFile)
			return false;
		*region=deviceRegion;
		return true;
	}

	// Otherwise fd is a child of the device - only MiniFs stores files contiguously
	if (device->block.format!=KernelFsBlockDeviceFormatCustomMiniFs)
		return false;

	KStr subPath=kstrO(&kernelFsData.fdt[fd].path, kstrStrlen(device->common.mountPoint)+1); // +1 to skip '/' also
	MiniFs miniFs;
	kernelFsDeviceMiniFsMount(&miniFs, device, true, false);
	uint16_t contentOffset, contentLen;
	bool found=miniFsFileGetContentRegionKStr(&miniFs, subPath, &contentOffset, &contentLen);
	miniFsUnmount(&miniFs);
	if (!found || ((uint32_t)contentOffset)+contentLen>deviceRegion.len)
		return false;

	region->addr=deviceRegion.addr+contentOffset;
	region->len=contentLen;
	return true;
}

void kernelFsFlashRead(const KernelFsFlashRegion *region, uint16_t offset, uint8_t *data, uint16_t len) {
	assert(region!=NULL);
	assert(data!=NULL);
	assert(((uint32_t)offset)+len<=region->len);

#ifdef ARDUINO
	memcpy_PF(data, region->addr+offset, len);
#else
	memcpy(data, ((const uint8_t *)region->addr)+offset, len);
#endif
}

KernelFsFileOffset kernelFsFileReadOffset(KernelFsFd fd, KernelFsFileOffset offset, uint8_t *data, KernelFsFileOffset dataLen) {
	assert(fd<KernelFsFdMax);
	assert(data!=NULL);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return 0;

	// Bad mode?
	if (!(kernelFsGetFileMode(fd) & KernelFsFdModeRO))
		return 0;

	// Is this a virtual device file, or is it the child of one?
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		assert(device==kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		// This fd IS the device cached in the fdt (rather than a child of it)
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs:
						// These act as directories at the top level (we check below for child)
						return 0;
					break;
					case KernelFsBlockDeviceFormatFlatFile:
						return kernelFsDeviceInvokeFunctorBlockRead(device, data, dataLen, offset);
					break;
					case KernelFsBlockDeviceFormatFat:
						// These act as directories at the top level (we check below for child)
						return 0;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return 0;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter: {
				// offset is ignored as these are not seekable
				KernelFsFileOffset read;
				for(read=0; read<dataLen; ++read) {
					if (!kernelFsDeviceInvokeFunctorCharacterCanRead(device))
						break;
					int16_t c=kernelFsDeviceInvokeFunctorCharacterRead(device);
					if (c<0 || c>=256)
						break;
					data[read]=c;
				}
				return read;
			} break;
			case KernelFsDeviceTypeDirectory:
				// This operation cannot be performed on a directory
				return 0;
			break;
			case KernelFsDeviceTypeNB:
			break;
		}
	} else {
		assert(device!=kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		// This fd is a child of the device cached in the fdt
		KStr subPath=kstrO(&kernelFsData.fdt[fd].path, kstrStrlen(device->common.mountPoint)+1); // +1 to skip '/' also

		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						if (offset>=UINT16_MAX)
							return 0;
						if (dataLen>=UINT16_MAX)
							dataLen=UINT16_MAX;

						// Fast path for files stored directly in RAM
						const KernelFsDirectRegion *direct=kernelFsFileGetDirectCached(fd);
						if (direct!=NULL) {
							if (offset>=direct->len)
								return 0;
							if (dataLen>direct->len-offset)
								dataLen=direct->len-offset;
							memcpy(data, direct->ptr+offset, dataLen);
							return dataLen;
						}

						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, device, device->common.writable, false);
						uint16_t read=miniFsFileReadKStr(&miniFs, subPath, offset, data, dataLen);
						miniFsUnmount(&miniFs);
						return read;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return 0;
					break;
					case KernelFsBlockDeviceFormatFat: {
						Fat fat;
						if (!kernelFsFatMountFast(&fat, device, device->common.writable))
							return 0;
						uint16_t read=fatFileRead(&fat, subPath, offset, data, dataLen);
						fatUnmount(&fat);

						return read;
					} break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return 0;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// These are files and thus cannot contain other files
				return 0;
			break;
			case KernelFsDeviceTypeDirectory:
				// Device directories can only contain other virtual devices (which are handled above)
				return 0;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return 0;
}

bool kernelFsFileCanRead(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return false;

	// Bad mode?
	if (!(kernelFsGetFileMode(fd) & KernelFsFdModeRO))
		return false;

	// Is this a virtual character device file?
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		assert(device==kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		if (device->common.type==KernelFsDeviceTypeCharacter)
			return kernelFsDeviceInvokeFunctorCharacterCanRead(device);
	} else {
		assert(device!=kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));
	}

	// Otherwise all other file types never block
	return true;
}

bool kernelFsFileReadByte(KernelFsFd fd, KernelFsFileOffset offset, uint8_t *value) {
	assert(fd<KernelFsFdMax);
	assert(value!=NULL);

	return (kernelFsFileReadOffset(fd, offset, value, 1)==1);
}

bool kernelFsFileReadWord(KernelFsFd fd, KernelFsFileOffset offset, uint16_t *value) {
	assert(fd<KernelFsFdMax);
	assert(value!=NULL);

	uint8_t data[2];
	if (kernelFsFileReadOffset(fd, offset, data, 2)!=2)
		return false;
	*value=(((uint16_t)data[0])<<8)|data[1];
	return true;
}

bool kernelFsFileReadDoubleWord(KernelFsFd fd, KernelFsFileOffset offset, uint32_t *value) {
	assert(fd<KernelFsFdMax);
	assert(value!=NULL);

	uint8_t data[4];
	if (kernelFsFileReadOffset(fd, offset, data, 4)!=4)
		return false;
	*value=(((uint32_t)data[0])<<24)|(((uint32_t)data[1])<<16)|(((uint32_t)data[2])<<8)|data[3];
	return true;
}

KernelFsFileOffset kernelFsFileWrite(KernelFsFd fd, const uint8_t *data, KernelFsFileOffset dataLen) {
	assert(fd<KernelFsFdMax);
	assert(data!=NULL);

	return kernelFsFileWriteOffset(fd, 0, data, dataLen);
}

KernelFsFileOffset kernelFsFileWriteOffset(KernelFsFd fd, KernelFsFileOffset offset, const uint8_t *data, KernelFsFileOffset dataLen) {
	assert(fd<KernelFsFdMax);
	assert(data!=NULL);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return 0;

	// Bad mode?
	if (!(kernelFsGetFileMode(fd) & KernelFsFdModeWO))
		return 0;

	// Is this a virtual device file, or is it the child of one?
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		// This fd IS the device cached in the fdt (rather than a child of it)
		assert(device==kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		if (!device->common.writable)
			return 0;

		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs:
						// These act as directories at the top level (we check below for child)
					break;
					case KernelFsBlockDeviceFormatFlatFile:
						return kernelFsDeviceInvokeFunctorBlockWrite(device, data, dataLen, offset);
					break;
					case KernelFsBlockDeviceFormatFat:
						// These act as directories at the top level
						return 0;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return 0;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter: {
				// offset is ignored as these are not seekable
				if (!kernelFsDeviceInvokeFunctorCharacterCanWrite(device))
					return 0;
				return kernelFsDeviceInvokeFunctorCharacterWrite(device, data, dataLen);
			} break;
			case KernelFsDeviceTypeDirectory:
				// This operation cannot be performed on a directory
				return 0;
			break;
			case KernelFsDeviceTypeNB:
			break;
		}
	} else {
		assert(device!=kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		// This fd is a child of the devices cached in the fdt
		if (!device->common.writable)
			return 0;

		// FAT volumes can have sub-directories so use the path relative to the volume
		if (device->common.type==KernelFsDeviceTypeBlock && device->block.format==KernelFsBlockDeviceFormatFat) {
			if (dataLen>UINT16_MAX)
				dataLen=UINT16_MAX;
			KStr subPath=kstrO(&kernelFsData.fdt[fd].path, kstrStrlen(device->common.mountPoint)+1); // +1 to skip '/' also
			Fat fat;
			if (!kernelFsFatMountFast(&fat, device, true))
				return 0;
			KernelFsFileOffset res=fatFileWrite(&fat, subPath, offset, data, dataLen);
			fatUnmount(&fat);
			return res;
		}

		// Fast path for files stored directly in RAM (e.g. in /tmp), avoiding the path manipulation below
		if (device->common.type==KernelFsDeviceTypeBlock && device->block.format==KernelFsBlockDeviceFormatCustomMiniFs) {
			const KernelFsDirectRegion *direct=kernelFsFileGetDirectCached(fd);
			if (direct!=NULL) {
				if (offset>=direct->len)
					return 0;
				if (dataLen>direct->len-offset)
					dataLen=direct->len-offset;
				memcpy(direct->ptr+offset, data, dataLen);
				return dataLen;
			}
		}

		char *dirname, *basename;
		kernelFsPathSplitStaticKStr(kernelFsGetFilePath(fd), &dirname, &basename);

		assert(device==kernelFsGetDeviceFromPath(dirname));

		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						if (offset>=UINT16_MAX)
							return false;
						if (dataLen>=UINT16_MAX)
							dataLen=UINT16_MAX;


						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, device, true, false);
						KernelFsFileOffset res=miniFsFileWrite(&miniFs, basename, offset, data, dataLen);
						miniFsUnmount(&miniFs);
						return res;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return 0;
					break;
					case KernelFsBlockDeviceFormatFat:
						// Handled above
						return 0;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return 0;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// These are files and thus cannot contain other files
				return 0;
			break;
			case KernelFsDeviceTypeDirectory:
				// Device directories can only contain other virtual devices (which are handled above)
				return 0;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return 0;
}

bool kernelFsFileCanWrite(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// TODO: if we find a device, should we check the writable flag first?

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return false;

	// Bad mode?
	if (!(kernelFsGetFileMode(fd) & KernelFsFdModeWO))
		return false;

	// Is this a virtual character device file?
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		assert(device==kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		if (device->common.type==KernelFsDeviceTypeCharacter)
			return kernelFsDeviceInvokeFunctorCharacterCanWrite(device);
	} else {
		assert(device!=kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));
	}

	// Otherwise all other file types never block
	return true;
}

KernelFsFileOffset kernelFsFileAppend(KernelFsFd fd, const uint8_t *data, KernelFsFileOffset dataLen) {
	assert(fd<KernelFsFdMax);
	assert(data!=NULL);

	// Invalid fd or bad mode?
	if (kstrIsNull(kernelFsData.fdt[fd].path) || !(kernelFsGetFileMode(fd) & KernelFsFdModeWO))
		return 0;

	// Character devices have no end to append at, so simply write
	if (kernelFsFileIsCharacterFd(fd))
		return kernelFsFileWriteOffset(fd, 0, data, dataLen);

	// Files cannot be resized while another fd has them open (e.g. a reader could see the file change under it)
	char path[KernelFsPathMax];
	kstrStrcpy(path, kernelFsData.fdt[fd].path);
	for(KernelFsFd i=0; i<KernelFsFdMax; ++i)
		if (i!=fd && i!=KernelFsFdInvalid && !kstrIsNull(kernelFsData.fdt[i].path) && kstrStrcmp(path, kernelFsData.fdt[i].path)==0)
			return 0;

	// Grow file then write into the new space
	KernelFsFileOffset oldLen=kernelFsFileGetLenFd(fd);
	if (oldLen+dataLen<oldLen)
		return 0;
	if (!kernelFsFileResizeRaw(path, oldLen+dataLen))
		return 0;
	KernelFsFileOffset written=kernelFsFileWriteOffset(fd, oldLen, data, dataLen);

	// Remove any space we could not fill
	if (written<dataLen)
		kernelFsFileResizeRaw(path, oldLen+written);

	return written;
}

bool kernelFsFileWriteByte(KernelFsFd fd, KernelFsFileOffset offset, uint8_t value) {
	assert(fd<KernelFsFdMax);

	return (kernelFsFileWriteOffset(fd, offset, &value, 1)==1);
}

bool kernelFsFileWriteWord(KernelFsFd fd, KernelFsFileOffset offset, uint16_t value) {
	assert(fd<KernelFsFdMax);

	uint8_t data[2]={value>>8, value&255};
	return (kernelFsFileWriteOffset(fd, offset, data, 2)==2);
}

bool kernelFsFileWriteDoubleWord(KernelFsFd fd, KernelFsFileOffset offset, uint32_t value) {
	assert(fd<KernelFsFdMax);

	uint8_t data[4]={value>>24, (value>>16)&255, (value>>8)&255, value&255};
	return (kernelFsFileWriteOffset(fd, offset, data, 4)==4);
}

bool kernelFsDirectoryGetChild(KernelFsFd fd, unsigned childNum, char childPath[KernelFsPathMax]) {
	assert(fd<KernelFsFdMax);

	// Invalid fd?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return false;

	// Bad mode?
	if (!(kernelFsGetFileMode(fd) & KernelFsFdModeRO))
		return false;

	// Is this a virtual device file or a child of one?
	KernelFsDevice *device=&kernelFsData.devices[kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexMask];
	if (kernelFsData.fdt[fd].deviceIndex & KernelFsFdtDeviceIndexIsDeviceFlag) {
		assert(device==kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		// This fd IS the device cached in the fdt (rather than a child of it)
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs: {
						MiniFs miniFs;
						kernelFsDeviceMiniFsMount(&miniFs, device, device->common.writable, false);

						KernelFsFd j=0;
						for(KernelFsFd i=0; i<MINIFSMAXFILES; ++i) {
							kstrStrcpy(childPath, kernelFsData.fdt[fd].path);
							strcat(childPath, "/");
							bool res=miniFsGetChildN(&miniFs, i, childPath+strlen(childPath));
							if (!res)
								continue;
							if (j==childNum) {
								miniFsUnmount(&miniFs);
								return true;
							}
							++j;
						}

						miniFsUnmount(&miniFs);
						return false;
					} break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						kstrStrcpy(childPath, kernelFsData.fdt[fd].path);
						return kernelFsFatGetChildN(device, kstrS((char *)""), childNum, childPath);
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
					break;
				}
				return false;
			break;
			case KernelFsDeviceTypeCharacter: {
				// Character files cannot be directories
				return false;
			} break;
			case KernelFsDeviceTypeDirectory: {
				// Check for virtual devices as children
				uint8_t foundCount=0;
				for(uint8_t i=0; i<kernelFsDevicesUsedEnd; ++i) {
					KernelFsDevice *childDevice=&kernelFsData.devices[i];
					if (childDevice->common.type==KernelFsDeviceTypeNB)
						continue;

					kstrStrcpy(childPath, kernelFsData.fdt[fd].path); // Borrow childPath as a generic buffer temporarily
					if (kernelFsDeviceIsChildOfPath(childDevice, childPath)) {
						if (foundCount==childNum) {
							kstrStrcpy(childPath, childDevice->common.mountPoint);
							return true;
						}
						++foundCount;
					}
				}
			} break;
			case KernelFsDeviceTypeNB:
			break;
		}
	} else {
		assert(device!=kernelFsGetDeviceFromPathKStr(kernelFsData.fdt[fd].path));

		// This fd is a child of the device cached in the fdt
		KStr subPath=kstrO(&kernelFsData.fdt[fd].path, kstrStrlen(device->common.mountPoint)+1); // +1 to skip '/' also

		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(device->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs:
						// MiniFs volumes do not support sub-directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						kstrStrcpy(childPath, kernelFsData.fdt[fd].path);
						return kernelFsFatGetChildN(device, subPath, childNum, childPath);
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
						return false;
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// These are files and thus cannot contain other files
				return false;
			break;
			case KernelFsDeviceTypeDirectory:
				// Device directories can only contain other virtual devices (which are handled above)
				return false;
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return false;
}

bool kernelFsPathIsValid(const char *path) {
	assert(path!=NULL);

	// All paths are absolute
	if (path[0]!='/')
		return false;

	// Only '/' root directory can end in a slash
	if (strcmp(path, "/")!=0 && path[strlen(path)-1]=='/')
		return false;

	return true;
}

static bool kernelFsPathIsDotDotComponent(const char *c) {
	// True if c points to '/..' followed by the end of the string or another slash
	return (c[0]=='/' && c[1]=='.' && c[2]=='.' && (c[3]=='\0' || c[3]=='/'));
}

void kernelFsPathNormalise(char *path) {
	assert(path!=NULL);

	// Empty string is invalid but leave it unchanged rather than trying to normalise (it is used to represent a path which was too long)
	if (path[0]=='\0')
		return;

	bool change;
	do {
		char *c;
		change=false;

		// Note: we compare characters directly rather than using string literals (which would use RAM on the Arduino)

		// Replace '/./' with '/', and remove a trailing '/.'
		for(c=path; *c!='\0'; ++c)
			if (c[0]=='/' && c[1]=='.' && (c[2]=='/' || c[2]=='\0')) {
				change=true;
				if (c[2]=='\0')
					c[c==path ? 1 : 0]='\0'; // keep the slash if this is the root ('/.' -> '/')
				else
					memmove(c, c+2, strlen(c+2)+1);
				break;
			}

		// Replace '//' with '/'
		for(c=path; *c!='\0'; ++c)
			if (c[0]=='/' && c[1]=='/') {
				change=true;
				memmove(c, c+1, strlen(c+1)+1);
				break;
			}

		// Replace '/x/../' with '/', unless x is also .. (only once the above are done, so that x is a real component - e.g. '/a/./..' must become '/' not '/a')
		if (!change) {
			for(c=path; *c!='\0'; ++c) {
				// Look for '..' component - either '/..' at end of string, or full '/../' part
				if (!kernelFsPathIsDotDotComponent(c))
					continue;

				// At the root? The parent of the root is itself, so simply remove this component (e.g. '/../bin' -> '/bin')
				if (c==path) {
					change=true;
					memmove(c, c+3, strlen(c+3)+1);
					if (path[0]=='\0') {
						path[0]='/';
						path[1]='\0';
					}
					break;
				}

				// Look for last slash before this
				char *d;
				for(d=c-1; d>=path; --d) {
					if (*d=='/')
						break;
				}

				// Remove previous component along with this one
				// (this is not possible for relative paths where there is no previous slash, e.g. 'a/..', or where the previous component is also '..', e.g. '../..')
				if (d<path || kernelFsPathIsDotDotComponent(d))
					continue;
				change=true;
				d+=(c[3]=='\0'); // keep initial slash in the case where the final '..' is at the end of the string (without a final '/') - otherwise e.g. '/bin/..' would normalise to an empty string rather than '/'
				memmove(d, c+3, strlen(c+3)+1);
				break;
			}
		}
	} while(change);

	// Trim trailing slash (except for root)
	size_t pathLen=strlen(path);
	if (pathLen>1 && path[pathLen-1]=='/')
		path[pathLen-1]='\0';
}

void kernelFsPathSplit(char *path, char **dirnamePtr, char **basenamePtr) {
	assert(path!=NULL);
	assert(kernelFsPathIsValid(path));
	assert(dirnamePtr!=NULL);
	assert(basenamePtr!=NULL);

	// Work backwards looking for final slash
	char *lastSlash=strrchr(path, '/');
	assert(lastSlash!=NULL);
	*lastSlash='\0';
	*basenamePtr=lastSlash+1;
	*dirnamePtr=path;
}

void kernelFsPathSplitStatic(const char *path, char **dirnamePtr, char **basenamePtr) {
	assert(path!=NULL);
	assert(dirnamePtr!=NULL);
	assert(basenamePtr!=NULL);

	strcpy(kernelFsPathSplitStaticBuf, path);
	kernelFsPathSplit(kernelFsPathSplitStaticBuf, dirnamePtr, basenamePtr);
}

void kernelFsPathSplitStaticKStr(KStr kstr, char **dirnamePtr, char **basenamePtr) {
	assert(!kstrIsNull(kstr));
	assert(dirnamePtr!=NULL);
	assert(basenamePtr!=NULL);

	kstrStrcpy(kernelFsPathSplitStaticBuf, kstr);
	kernelFsPathSplit(kernelFsPathSplitStaticBuf, dirnamePtr, basenamePtr);
}


uint16_t kernelFsFdMiniFsReadWrapper(uint16_t addr, uint8_t *data, uint16_t len, void *userData) {
	assert(data!=NULL);
	assert(userData!=NULL);

	KernelFsFd fd=(KernelFsFd)(uintptr_t)userData;
	return kernelFsFileReadOffset(fd, addr, data, len);
}

uint16_t kernelFsFdMiniFsWriteWrapper(uint16_t addr, const uint8_t *data, uint16_t len, void *userData) {
	assert(data!=NULL);
	assert(userData!=NULL);

	KernelFsFd fd=(KernelFsFd)(uintptr_t)userData;
	return kernelFsFileWriteOffset(fd, addr, data, len);
}

////////////////////////////////////////////////////////////////////////////////
// Private functions
////////////////////////////////////////////////////////////////////////////////

bool kernelFsPathIsDevice(const char *path) {
	assert(path!=NULL);

	return (kernelFsGetDeviceFromPath(path)!=NULL);
}

bool kernelFsPathIsDeviceKStr(KStr path) {
	return (kernelFsGetDeviceFromPathKStr(path)!=NULL);
}

bool kernelFsFileCanOpenMany(const char *path) {
	assert(path!=NULL);

	// Is this a virtual device file?
	KernelFsDevice *device=kernelFsGetDeviceFromPath(path);
	if (device!=NULL) {
		switch(device->common.type) {
			case KernelFsDeviceTypeBlock:
				return !device->common.writable;
			break;
			case KernelFsDeviceTypeCharacter:
				return device->common.characterCanOpenManyFlag;
			break;
			case KernelFsDeviceTypeDirectory:
				return true;
			break;
			case KernelFsDeviceTypeNB:
			break;
		}
	}

	// Check for being a child of a virtual block device
	char *dirname, *basename;
	kernelFsPathSplitStatic(path, &dirname, &basename);

	KernelFsDevice *parentDevice=kernelFsGetDeviceFromPath(dirname);
	if (parentDevice!=NULL) {
		switch(parentDevice->common.type) {
			case KernelFsDeviceTypeBlock:
				switch(parentDevice->block.format) {
					case KernelFsBlockDeviceFormatCustomMiniFs:
						return !parentDevice->common.writable;
					break;
					case KernelFsBlockDeviceFormatFlatFile:
						// These are not directories
						return false;
					break;
					case KernelFsBlockDeviceFormatFat:
						return !parentDevice->common.writable;
					break;
					case KernelFsBlockDeviceFormatNB:
						assert(false);
					break;
				}
			break;
			case KernelFsDeviceTypeCharacter:
				// These are files and thus cannot contain other files
			break;
			case KernelFsDeviceTypeDirectory:
				// Device directories can only contain other virtual devices (which are handled above)
			break;
			case KernelFsDeviceTypeNB:
				assert(false);
			break;
		}
	}

	return false;
}

KernelFsDevice *kernelFsGetDeviceFromPath(const char *path) {
	assert(path!=NULL);

	// Note: we use kstrStrcmp rather than kernelFsGetDeviceFromPathKStr as it is much faster for mount points stored in flash
	uint8_t hash=kernelFsPathHash(path);
	for(KernelFsDeviceIndex i=0; i<kernelFsDevicesUsedEnd; ++i) {
		KernelFsDevice *device=&kernelFsData.devices[i];
		if (device->common.type!=KernelFsDeviceTypeNB && kstrGetSpare(device->common.mountPoint)==hash && kstrStrcmp(path, device->common.mountPoint)==0)
			return device;
	}
	return NULL;
}

KernelFsDevice *kernelFsGetDeviceFromPathKStr(KStr path) {
	uint8_t hash=kernelFsPathHashKStr(path);
	for(KernelFsDeviceIndex i=0; i<kernelFsDevicesUsedEnd; ++i) {
		KernelFsDevice *device=&kernelFsData.devices[i];
		if (device->common.type!=KernelFsDeviceTypeNB && kstrGetSpare(device->common.mountPoint)==hash && kstrDoubleStrcmp(path, device->common.mountPoint)==0)
			return device;
	}
	return NULL;
}

uint8_t kernelFsPathHashStep(uint8_t hash, char c) {
	return hash*33+(uint8_t)c;
}

uint8_t kernelFsPathHashFinal(uint8_t hash) {
	return (hash^(hash>>5))%KernelFsMountPointHashMax;
}

uint8_t kernelFsPathHash(const char *path) {
	uint8_t hash=0;
	while(*path!='\0')
		hash=kernelFsPathHashStep(hash, *path++);
	return kernelFsPathHashFinal(hash);
}

uint8_t kernelFsPathHashKStr(KStr path) {
	uint8_t hash=0;
	for(size_t i=0; ; ++i) {
		char c=kstrGetChar(path, i);
		if (c=='\0')
			break;
		hash=kernelFsPathHashStep(hash, c);
	}
	return kernelFsPathHashFinal(hash);
}

void kernelFsPathPrefixHashMask(const char *path, KernelFsPathHashMask *mask) {
	// Add the hash of each prefix ending at a component boundary (plus the root directory '/', which is a prefix of every path)
	memset(mask, 0, sizeof(*mask));
	uint8_t hash=0;
	for(size_t i=0; ; ++i) {
		char c=path[i];
		if (i>0 && (c=='/' || c=='\0'))
			kernelFsPathHashMaskAdd(mask, kernelFsPathHashFinal(hash));
		if (c=='\0')
			break;
		hash=kernelFsPathHashStep(hash, c);
		if (i==0)
			kernelFsPathHashMaskAdd(mask, kernelFsPathHashFinal(hash));
	}
}

void kernelFsPathPrefixHashMaskKStr(KStr path, KernelFsPathHashMask *mask) {
	// As kernelFsPathPrefixHashMask
	memset(mask, 0, sizeof(*mask));
	uint8_t hash=0;
	for(size_t i=0; ; ++i) {
		char c=kstrGetChar(path, i);
		if (i>0 && (c=='/' || c=='\0'))
			kernelFsPathHashMaskAdd(mask, kernelFsPathHashFinal(hash));
		if (c=='\0')
			break;
		hash=kernelFsPathHashStep(hash, c);
		if (i==0)
			kernelFsPathHashMaskAdd(mask, kernelFsPathHashFinal(hash));
	}
}

KernelFsDevice *kernelFsGetDeviceFromPathRecursive(const char *path, char **subPath) {
	assert(path!=NULL);

	// Loop over devices looking for nearest parent/exact match for given path.
	// A device matches if its mount point is the path itself, or one of the path's parent directories.
	// Mount points must match whole path components, e.g. '/usr/man' must not match '/usr/bin' or '/usr/manx'.
	unsigned pathLen=strlen(path);
	KernelFsPathHashMask prefixHashMask;
	kernelFsPathPrefixHashMask(path, &prefixHashMask);

	unsigned bestMatchLen=0;
	KernelFsDevice *bestDevice=NULL;

	for(KernelFsDeviceIndex i=0; i<kernelFsDevicesUsedEnd; ++i) {
		KernelFsDevice *device=&kernelFsData.devices[i];

		// Skip unused device entries, and those whose mount point cannot be the path or one of its parent directories
		if (device->common.type==KernelFsDeviceTypeNB || !kernelFsPathHashMaskHas(&prefixHashMask, kstrGetSpare(device->common.mountPoint)))
			continue;

		// Mount point must be a prefix of the path (i.e. the whole mount point must match), and longer than the current best
		// (we avoid computing the mount point's length as this is slow for those stored in flash)
		unsigned deviceMountPointLen=kstrMatchLen(path, device->common.mountPoint);
		if (deviceMountPointLen<=bestMatchLen || kstrGetChar(device->common.mountPoint, deviceMountPointLen)!='\0')
			continue;

		// Mount point must end at a component boundary (the root directory '/' is a prefix of everything)
		if (deviceMountPointLen>1 && path[deviceMountPointLen]!='\0' && path[deviceMountPointLen]!='/')
			continue;

		// Update best
		bestMatchLen=deviceMountPointLen;
		bestDevice=device;

		// Exact match?
		if (pathLen==deviceMountPointLen)
			break;
	}

	if (subPath!=NULL && bestDevice!=NULL) {
		*subPath=((char *)path)+bestMatchLen;
		if ((*subPath)[0]=='/')
			++*subPath;
	}

	return bestDevice;
}

KernelFsDevice *kernelFsGetFatDeviceFromPath(const char *path, char **subPath) {
	KernelFsDevice *device=kernelFsGetDeviceFromPathRecursive(path, subPath);
	if (device==NULL || device->common.type!=KernelFsDeviceTypeBlock || device->block.format!=KernelFsBlockDeviceFormatFat || (*subPath)[0]=='\0')
		return NULL;
	return device;
}

bool kernelFsFatGetChildN(KernelFsDevice *device, KStr subPath, unsigned childNum, char childPath[KernelFsPathMax]) {
	Fat fat;
	if (!kernelFsFatMountFast(&fat, device, device->common.writable))
		return false;

	strcat(childPath, "/");
	size_t dirLen=strlen(childPath);

	// Find child, skipping any whose full path would be too long
	bool res=false;
	char name[FATPATHMAX];
	if (dirLen<KernelFsPathMax-1 && fatDirGetChildN(&fat, subPath, childNum, name, KernelFsPathMax-1-dirLen)) {
		strcpy(childPath+dirLen, name);
		res=true;
	}

	fatUnmount(&fat);
	return res;
}

KernelFsDevice *kernelFsGetDeviceFromPathRecursiveKStr(const KStr *path, KStr *subPath) {
	assert(path!=NULL);
	assert(!kstrIsNull(*path));

	// Loop over devices looking for nearest parent/exact match for given path.
	// See kernelFsGetDeviceFromPathRecursive for details.
	unsigned pathLen=kstrStrlen(*path);
	KernelFsPathHashMask prefixHashMask;
	kernelFsPathPrefixHashMaskKStr(*path, &prefixHashMask);

	unsigned bestMatchLen=0;
	KernelFsDevice *bestDevice=NULL;

	for(KernelFsDeviceIndex i=0; i<kernelFsDevicesUsedEnd; ++i) {
		KernelFsDevice *device=&kernelFsData.devices[i];

		// Skip unused device entries, and those whose mount point cannot be the path or one of its parent directories (see kernelFsGetDeviceFromPathRecursive)
		if (device->common.type==KernelFsDeviceTypeNB || !kernelFsPathHashMaskHas(&prefixHashMask, kstrGetSpare(device->common.mountPoint)))
			continue;

		// Mount point must be a prefix of the path (i.e. the whole mount point must match), and longer than the current best
		unsigned deviceMountPointLen=kstrDoubleMatchLen(*path, device->common.mountPoint);
		if (deviceMountPointLen<=bestMatchLen || kstrGetChar(device->common.mountPoint, deviceMountPointLen)!='\0')
			continue;

		// Mount point must end at a component boundary (the root directory '/' is a prefix of everything)
		char nextChar=kstrGetChar(*path, deviceMountPointLen);
		if (deviceMountPointLen>1 && nextChar!='\0' && nextChar!='/')
			continue;

		// Update best
		bestMatchLen=deviceMountPointLen;
		bestDevice=device;

		// Exact match?
		if (pathLen==deviceMountPointLen)
			break;
	}

	if (subPath!=NULL && bestDevice!=NULL) {
		unsigned offset=bestMatchLen;
		if (kstrGetChar(*path, offset)=='/')
			++offset;
		*subPath=kstrO(path, offset);
	}

	return bestDevice;
}

KernelFsDeviceIndex kernelFsGetDeviceIndexFromDevice(const KernelFsDevice *device) {
	if (device==NULL)
		return KernelFsDevicesMax;
	return (((const uint8_t *)device)-((const uint8_t *)kernelFsData.devices))/sizeof(KernelFsDevice);
}

KernelFsDevice *kernelFsAddDeviceFile(KStr mountPoint, KernelFsDeviceFunctor *functor, void *userData, KernelFsDeviceType type, bool writable) {
	assert(!kstrIsNull(mountPoint));
	assert(type<KernelFsDeviceTypeNB);

	kernelFsLayoutChanged();

	// Ensure this file does not already exist
	if (kernelFsFileExistsKStr(mountPoint))
		return NULL;

	// Ensure the parent directory exists (skipped for root)
	if (kstrStrcmp("/", mountPoint)!=0) {
		char *dirname, *basename;
		kernelFsPathSplitStaticKStr(mountPoint, &dirname, &basename);

		if (strlen(dirname)==0) {
			// Special case for files in root directory
			if (!kernelFsFileExists("/") || !kernelFsFileIsDir("/"))
				return NULL;
		} else if (!kernelFsFileExists(dirname) || !kernelFsFileIsDir(dirname))
			return NULL;
	}

	// Look for an empty slot in the device table
	for(KernelFsDeviceIndex i=0; i<KernelFsDevicesMax; ++i) {
		KernelFsDevice *device=&kernelFsData.devices[i];
		if (device->common.type!=KernelFsDeviceTypeNB)
			continue;

		if (i>=kernelFsDevicesUsedEnd)
			kernelFsDevicesUsedEnd=i+1;
		device->common.mountPoint=mountPoint;
		kstrSetSpare(&device->common.mountPoint, kernelFsPathHashKStr(mountPoint));
		device->common.functor=functor;
		device->common.userData=userData;
		device->common.type=type;
		device->common.writable=writable;

		return device;
	}

	return NULL;
}

void kernelFsRemoveDeviceFileRaw(KernelFsDevice *device) {
	assert(device!=NULL);

	kernelFsLayoutChanged();

	// Does this device file even exist?
	if (device->common.type==KernelFsDeviceTypeNB)
		return;

	// Clear type and free memory
	device->common.type=KernelFsDeviceTypeNB;
	kstrFree(&device->common.mountPoint);
	device->common.mountPoint=kstrNull();
}

bool kernelFsDeviceIsChildOfPath(KernelFsDevice *device, const char *parentDir) {
	assert(device!=NULL);
	assert(parentDir!=NULL);

	// Invalid path?
	if (!kernelFsPathIsValid(parentDir))
		return false;

	// Special case for root 'child' device (root has no parent dir)
	if (kstrStrcmp("/", device->common.mountPoint)==0)
		return false;

	// Compute dirname for this device's mount point
	char *dirname, *basename;
	kernelFsPathSplitStaticKStr(device->common.mountPoint, &dirname, &basename);

	// Special case for root as parentDir
	if (strcmp(parentDir, "/")==0)
		return (strcmp(dirname, "")==0);

	return (strcmp(dirname, parentDir)==0);
}

bool kernelFsDeviceIsDir(const KernelFsDevice *device, const char *subPath) {
	assert(device!=NULL);

	bool isRoot=(subPath==NULL || subPath[0]=='\0');

	// Only block and directory type devices operate as directories
	switch(device->common.type) {
		case KernelFsDeviceTypeBlock:
			switch(device->block.format) {
				case KernelFsBlockDeviceFormatCustomMiniFs:
					// Device itself is a directory but such volumes cannot contain sub-directories
					return isRoot;
				break;
				case KernelFsBlockDeviceFormatFat: {
					// Device itself is always a directory
					if (isRoot)
						return true;

					// If a child of this device then need to do a more thorough check
					Fat fat;
					if (!kernelFsFatMountFast(&fat, device, device->common.writable))
						return false;
					bool res=fatIsDir(&fat, subPath);
					fatUnmount(&fat);
					return res;
				} break;
				case KernelFsBlockDeviceFormatFlatFile:
					return false;
				break;
				case KernelFsBlockDeviceFormatNB:
					assert(false);
					return false;
				break;
			}
		break;
		case KernelFsDeviceTypeCharacter:
			return false;
		break;
		case KernelFsDeviceTypeDirectory:
			// Device itself is a directory but child cannot be (given we didn't find a beter matching device)
			return isRoot;
		break;
		case KernelFsDeviceTypeNB:
			assert(false);
			return false;
		break;
	}

	return false;
}

bool kernelFsDeviceIsDirEmpty(const KernelFsDevice *device, const char *subPath) {
	assert(device!=NULL);

	bool isRoot=(subPath==NULL || subPath[0]=='\0');

	// Only block and directory type devices operate as directories
	switch(device->common.type) {
		case KernelFsDeviceTypeBlock:
			switch(device->block.format) {
				case KernelFsBlockDeviceFormatCustomMiniFs: {
					if (!isRoot)
						return false;

					MiniFs miniFs;
					kernelFsDeviceMiniFsMount(&miniFs, device, device->common.writable, false);
					bool res=miniFsIsEmpty(&miniFs);
					miniFsUnmount(&miniFs);
					return res;
				} break;
				case KernelFsBlockDeviceFormatFlatFile:
					// These are not directories
					return false;
				break;
				case KernelFsBlockDeviceFormatFat: {
					Fat fat;
					if (!kernelFsFatMountFast(&fat, device, device->common.writable))
						return false;
					bool res=fatDirIsEmpty(&fat, kstrS((char *)subPath));
					fatUnmount(&fat);

					return res;
				} break;
				case KernelFsBlockDeviceFormatNB:
					assert(false);
					return false;
				break;
			}
		break;
		case KernelFsDeviceTypeCharacter:
			return false;
		break;
		case KernelFsDeviceTypeDirectory: {
			if (!isRoot)
				return false;

			// Check explicit virtual devices as children
			for(uint8_t i=0; i<kernelFsDevicesUsedEnd; ++i) {
				KernelFsDevice *childDevice=&kernelFsData.devices[i];
				if (childDevice->common.type==KernelFsDeviceTypeNB)
					continue;

				char path[KernelFsPathMax];
				kstrStrcpy(path, device->common.mountPoint);
				if (kernelFsDeviceIsChildOfPath(childDevice, path))
					// Not empty
					return false;
			}

			// Empty
			return true;
		} break;
		case KernelFsDeviceTypeNB:
			assert(false);
			return false;
		break;
	}

	return false;
}

bool kernelFsDeviceInvokeFunctorCommonFlush(KernelFsDevice *device) {
	return (bool)device->common.functor(KernelFsDeviceFunctorTypeCommonFlush, device->common.userData, NULL, 0, 0);
}

int16_t kernelFsDeviceInvokeFunctorCharacterRead(KernelFsDevice *device) {
	return (int16_t)device->common.functor(KernelFsDeviceFunctorTypeCharacterRead, device->common.userData, NULL, 0, 0);
}

bool kernelFsDeviceInvokeFunctorCharacterCanRead(KernelFsDevice *device) {
	return (bool)device->common.functor(KernelFsDeviceFunctorTypeCharacterCanRead, device->common.userData, NULL, 0, 0);
}

KernelFsFileOffset kernelFsDeviceInvokeFunctorCharacterWrite(KernelFsDevice *device, const uint8_t *data, KernelFsFileOffset len) {
	return (KernelFsFileOffset)device->common.functor(KernelFsDeviceFunctorTypeCharacterWrite, device->common.userData, (uint8_t *)data, len, 0);
}

bool kernelFsDeviceInvokeFunctorCharacterCanWrite(KernelFsDevice *device) {
	return (bool)device->common.functor(KernelFsDeviceFunctorTypeCharacterCanWrite, device->common.userData, NULL, 0, 0);
}

// Block device accesses are clamped to the device's size here, so individual functors (e.g. EEPROM, /dev/ram) never see an out-of-range address.
// Reads or writes starting at or beyond the end of the device transfer nothing and return 0.
KernelFsFileOffset kernelFsDeviceInvokeFunctorBlockRead(KernelFsDevice *device, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr) {
	if (addr>=device->block.size)
		return 0;
	if (len>device->block.size-addr)
		len=device->block.size-addr;
	return (KernelFsFileOffset)device->common.functor(KernelFsDeviceFunctorTypeBlockRead, device->common.userData, data, len, addr);
}

KernelFsFileOffset kernelFsDeviceInvokeFunctorBlockWrite(KernelFsDevice *device, const uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr) {
	if (addr>=device->block.size)
		return 0;
	if (len>device->block.size-addr)
		len=device->block.size-addr;
	return (KernelFsFileOffset)device->common.functor(KernelFsDeviceFunctorTypeBlockWrite, device->common.userData, (uint8_t *)data, len, addr);
}

uint8_t kernelFsFdPathSpareMake(KernelFsFdMode mode, unsigned refCount) {
	if (mode==KernelFsFdModeNone || mode>=KernelFsFdModeMax)
		return 0;
	if (refCount>=KernelFsFdRefCountMax)
		return 0;
	return (((uint8_t)refCount)<<KernelFsFdModeBits)|mode;
}

KernelFsFdMode kernelFsFdPathSpareGetMode(uint8_t spare) {
	return (spare & (KernelFsFdModeMax-1));
}

unsigned kernelFsFdPathSpareGetRefCount(uint8_t spare) {
	return (spare>>KernelFsFdModeBits);
}

uint8_t kernelFsGetFileSpare(KernelFsFd fd) {
	assert(fd<KernelFsFdMax);

	// Fd not open?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return 0;

	// Extract spare bits from path str
	return kstrGetSpare(kernelFsData.fdt[fd].path);
}

void kernelFsSetFileSpare(KernelFsFd fd, uint8_t spare) {
	assert(fd<KernelFsFdMax);
	assert(spare<((1u)<<KStrSpareBits));

	// Fd not open?
	if (kstrIsNull(kernelFsData.fdt[fd].path))
		return;

	// Set spare bits in path str
	kstrSetSpare(&kernelFsData.fdt[fd].path, spare);
}

uint16_t kernelFsDeviceMiniFsReadWrapper(uint16_t addr, uint8_t *data, uint16_t len, void *userData) {
	assert(data!=NULL);
	assert(userData!=NULL);

	KernelFsDevice *device=(KernelFsDevice *)userData;
	assert(device->common.type==KernelFsDeviceTypeBlock);
	assert(device->block.format==KernelFsBlockDeviceFormatCustomMiniFs);

	return kernelFsDeviceInvokeFunctorBlockRead(device, data, len, addr);
}

uint16_t kernelFsDeviceMiniFsWriteWrapper(uint16_t addr, const uint8_t *data, uint16_t len, void *userData) {
	assert(data!=NULL);
	assert(userData!=NULL);

	KernelFsDevice *device=(KernelFsDevice *)userData;
	assert(device->common.type==KernelFsDeviceTypeBlock);
	assert(device->block.format==KernelFsBlockDeviceFormatCustomMiniFs);
	assert(device->common.writable);

	return kernelFsDeviceInvokeFunctorBlockWrite(device, data, len, addr);
}

bool kernelFsDeviceMiniFsMount(MiniFs *miniFs, const KernelFsDevice *device, bool writable, bool safe) {
	MiniFsWriteFunctor *writeFunctor=(writable ? &kernelFsDeviceMiniFsWriteWrapper : NULL);
	if (safe) {
		if (!miniFsMountSafe(miniFs, &kernelFsDeviceMiniFsReadWrapper, writeFunctor, (void *)device))
			return false;
	} else
		miniFsMountFast(miniFs, &kernelFsDeviceMiniFsReadWrapper, writeFunctor, (void *)device);

	// Stored directly in RAM? (only writable devices can be)
	if (device->common.writable) {
		// Update cache if needed
		if (device!=kernelFsMiniFsDirectDevice || kernelFsMiniFsDirectGeneration!=kernelFsLayoutGeneration) {
			kernelFsMiniFsDirectDevice=device;
			kernelFsMiniFsDirectGeneration=kernelFsLayoutGeneration;
			if (!device->common.functor(KernelFsDeviceFunctorTypeBlockGetDirect, device->common.userData, (uint8_t *)&kernelFsMiniFsDirectRegion, 0, 0))
				kernelFsMiniFsDirectRegion.ptr=NULL;
			else if (kernelFsMiniFsDirectRegion.len>device->block.size)
				kernelFsMiniFsDirectRegion.len=device->block.size;
		}
		if (kernelFsMiniFsDirectRegion.ptr!=NULL)
			miniFsSetDirect(miniFs, kernelFsMiniFsDirectRegion.ptr, (kernelFsMiniFsDirectRegion.len<UINT16_MAX ? kernelFsMiniFsDirectRegion.len : UINT16_MAX));
	}

	return true;
}

bool kernelFsFatMountFast(Fat *fat, const KernelFsDevice *device, bool writable) {
	if (device==kernelFsFatMountCacheDevice && kernelFsLayoutGeneration==kernelFsFatMountCacheGeneration && writable==(kernelFsFatMountCache.writeFunctor!=NULL)) {
		*fat=kernelFsFatMountCache;
		return true;
	}

	if (!fatMountFast(fat, &kernelFsFatReadWrapper, (writable ? &kernelFsFatWriteWrapper : NULL), (void *)device))
		return false;

	kernelFsFatMountCache=*fat;
	kernelFsFatMountCacheDevice=device;
	kernelFsFatMountCacheGeneration=kernelFsLayoutGeneration;
	return true;
}

uint32_t kernelFsFatReadWrapper(uint32_t addr, uint8_t *data, uint32_t len, void *userData) {
	assert(userData!=NULL);

	KernelFsDevice *device=(KernelFsDevice *)userData;
	assert(device->common.type==KernelFsDeviceTypeBlock);
	assert(device->block.format==KernelFsBlockDeviceFormatFat);

	return kernelFsDeviceInvokeFunctorBlockRead(device, data, len, addr);
}

uint32_t kernelFsFatWriteWrapper(uint32_t addr, const uint8_t *data, uint32_t len, void *userData) {
	assert(userData!=NULL);

	KernelFsDevice *device=(KernelFsDevice *)userData;
	assert(device->common.type==KernelFsDeviceTypeBlock);
	assert(device->block.format==KernelFsBlockDeviceFormatFat);
	assert(device->common.writable);

	return kernelFsDeviceInvokeFunctorBlockWrite(device, data, len, addr);
}
