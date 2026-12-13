#include <assert.h>
#include <inttypes.h>
#include <stdint.h>
#include <string.h>

#include "kernelmount.h"
#include "log.h"
#include "minifs.h"
#include "ptable.h"

typedef struct {
	uint8_t format;
	KernelFsFd fd;
} KernelMountDevice;

#define kernelMountedDevicesMax 32
uint8_t kernelMountedDevicesNext=0;
KernelMountDevice kernelMountedDevices[kernelMountedDevicesMax];

// The byte offset of the partition last looked up (by kernelMountGetPartitionOffset), so that every read or write does not have to read the partition table again
// (cleared when a partition is unmounted, as its fd may be reused)
KernelFsFd kernelMountPartitionCacheFd=KernelFsFdInvalid;
uint8_t kernelMountPartitionCacheIndex;
KernelFsFileOffset kernelMountPartitionCacheOffset;

uint32_t kernelMountFsFunctor(KernelFsDeviceFunctorType type, void *userData, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr);
uint8_t kernelMountGetSlotFromDirPath(const char *dirPath); // returns kernelMountedDevicesNext if dirPath is not a mount point created by kernelMount
bool kernelMountCommonFlushFunctor(void *userData) __attribute__((noinline)); // (not inlined, so that its path buffer is not on the stack for reads and writes through kernelMountFsFunctor, which can be deeply nested)
KernelFsFileOffset kernelMountBlockReadFunctor(KernelFsFileOffset addr, uint8_t *data, KernelFsFileOffset len, void *userData);
bool kernelMountGetPartitionOffset(KernelFsFd deviceFd, uint8_t partitionIndex, KernelFsFileOffset *offset); // byte offset of the given partition within the device
KernelFsFileOffset kernelMountBlockWriteFunctor(KernelFsFileOffset addr, const uint8_t *data, KernelFsFileOffset len, void *userData);
int16_t kernelMountCharacterReadFunctor(void *userData);
bool kernelMountCharacterCanReadFunctor(void *userData);
KernelFsFileOffset kernelMountCharacterWriteFunctor(void *userData, const uint8_t *data, KernelFsFileOffset len);
bool kernelMountCharacterCanWriteFunctor(void *userData);

const KernelMountDevice *kernelMountGetDeviceFromFd(KernelFsFd fd);

unsigned kernelMountCircBufGetOffsetSize(KernelFsFd deviceFd); // returns size in bytes used by the head/tail offsets individually, either 1, 2 or 4
KernelFsFileOffset kernelMountCircBufGetHeadOffset(KernelFsFd deviceFd); // offsets are in range [0,kernelMountCircBufGetBufferSize-2], note extra -1 is to be able to distinguish between empty and full
KernelFsFileOffset kernelMountCircBufGetTailOffset(KernelFsFd deviceFd); // these return KernelFsFileOffsetMax on failure to read from backing file
bool kernelMountCircBufSetHeadOffset(KernelFsFd deviceFd, KernelFsFileOffset headOffset);
bool kernelMountCircBufSetTailOffset(KernelFsFd deviceFd, KernelFsFileOffset tailOffset);
KernelFsFileOffset kernelMountCircBufGetBufferSize(KernelFsFd deviceFd); // total size minus space used by head and tail offsets
KernelFsFileOffset kernelMountCircBufGetBackingSize(KernelFsFd deviceFd); // total size available to circ buf implementation
KernelFsFileOffset kernelMountCircBufIncOffset(KernelFsFd deviceFd, KernelFsFileOffset offset);

// Fast path for circular buffers whose backing file is stored directly in RAM (e.g. pipes, in /tmp): rather than going through
// the backing file a few bytes at a time, access its contents directly. The layout is the same - head then tail offset (each
// offsetSize bytes, big endian) followed by the buffer itself.
typedef struct {
	uint8_t *ptr; // NULL if direct access is unavailable (or the offsets are invalid), in which case the other fields are undefined
	KernelFsFileOffset bufferSize, head, tail;
	uint8_t offsetSize;
} KernelMountCircBufDirect;
void kernelMountCircBufDirectLoad(KernelFsFd deviceFd, KernelMountCircBufDirect *circBuf);
void kernelMountCircBufDirectStoreOffset(const KernelMountCircBufDirect *circBuf, uint8_t index, KernelFsFileOffset value); // index 0 for head, 1 for tail

bool kernelMount(KernelMountFormat format, const char *devicePath, const char *dirPath) {
	// Check paths are valid
	if (!kernelFsPathIsValid(devicePath) || !kernelFsPathIsValid(dirPath)) {
		kernelLog(LogTypeWarning, kstrP("could not mount - bad path(s) (format=%u, devicePath='%s', dirPath='%s')\n"), format, devicePath, dirPath);
		return false;
	}

	// Check we have space to mount another device
	if (kernelMountedDevicesNext>=kernelMountedDevicesMax) {
		kernelLog(LogTypeWarning, kstrP("could not mount - already have maximum number of devices mounted (%u) (format=%u, devicePath='%s', dirPath='%s')\n"), kernelMountedDevicesMax, format, devicePath, dirPath);
		return false;
	}

	// Open device file
	KernelFsFd deviceFd=kernelFsFileOpen(devicePath, KernelFsFdModeRW);
	if (deviceFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not mount - could not open device file (format=%u, devicePath='%s', dirPath='%s')\n"), format, devicePath, dirPath);
		return false;
	}

	// Add to array of mounted devices (so we can unmount later)
	kernelMountedDevices[kernelMountedDevicesNext].format=format;
	kernelMountedDevices[kernelMountedDevicesNext].fd=deviceFd;
	++kernelMountedDevicesNext;

	// Format-type-specific logic
	switch(format) {
		case KernelMountFormatMiniFs: {
			// Add virtual block device to virtual file system
			KernelFsFileOffset size=kernelFsFileGetLen(devicePath);
			if (!kernelFsAddBlockDeviceFile(kstrC(dirPath), &kernelMountFsFunctor, (void *)(uintptr_t)(deviceFd), KernelFsBlockDeviceFormatCustomMiniFs, size, true)) {
				kernelLog(LogTypeWarning, kstrP("could not mount - could not add virtual block device file (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}
		} break;
		case KernelMountFormatFlatFile: {
			// Add virtual block device to virtual file system
			KernelFsFileOffset size=kernelFsFileGetLen(devicePath);
			if (!kernelFsAddBlockDeviceFile(kstrC(dirPath), &kernelMountFsFunctor, (void *)(uintptr_t)(deviceFd), KernelFsBlockDeviceFormatFlatFile, size, true)) {
				kernelLog(LogTypeWarning, kstrP("could not mount - could not add virtual block device file (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}
		} break;
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// Read partition table
			unsigned partitionIndex=format-KernelMountFormatPartition1;

			PTableEntry entry;
			if (!pTableParseEntryFd(deviceFd, partitionIndex, &entry)) {
				kernelLog(LogTypeWarning, kstrP("could not mount - could not parse partition table entry %u (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), partitionIndex+1, format, devicePath, dirPath, deviceFd);
				goto error;
			}

			KernelFsFileOffset size=(entry.numSectors<8388607lu ? entry.numSectors : 8388607lu)*512;

			// Add virtual block device to virtual file system
			if (!kernelFsAddBlockDeviceFile(kstrC(dirPath), &kernelMountFsFunctor, (void *)(uintptr_t)(deviceFd), KernelFsBlockDeviceFormatFlatFile, size, true)) {
				kernelLog(LogTypeWarning, kstrP("could not mount - could not add virtual block device file (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}
		} break;
		case KernelMountFormatCircBuf: {
			// Check if the backing file is too small to use
			if (kernelFsFileGetLen(devicePath)<4) {
				kernelLog(LogTypeWarning, kstrP("could not mount - backing file too small (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}

			// Add virtual character device to virtual file system
			if (!kernelFsAddCharacterDeviceFile(kstrC(dirPath), &kernelMountFsFunctor, (void *)(uintptr_t)(deviceFd), true, true)) {
				kernelLog(LogTypeWarning, kstrP("could not mount - could not add virtual character device file (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}

			// Write head and tail offsets to indicate en empty state
			if (!kernelMountCircBufSetHeadOffset(deviceFd, 0) || !kernelMountCircBufSetTailOffset(deviceFd, 0)) {
				// TODO: remove character device file added above (as we do in kernelUnmount)
				kernelLog(LogTypeWarning, kstrP("could not mount - could not write head/tail offsets (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}
		} break;
		case KernelMountFormatFat: {
			// Add virtual block device to virtual file system
			KernelFsFileOffset size=kernelFsFileGetLen(devicePath);
			if (!kernelFsAddBlockDeviceFile(kstrC(dirPath), &kernelMountFsFunctor, (void *)(uintptr_t)(deviceFd), KernelFsBlockDeviceFormatFat, size, true)) {
				kernelLog(LogTypeWarning, kstrP("could not mount - could not add virtual block device file (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
				goto error;
			}
		} break;
	}

	// Success
	kernelLog(LogTypeInfo, kstrP("mount successful (format=%u, devicePath='%s', dirPath='%s', device fd=%u)\n"), format, devicePath, dirPath, deviceFd);
	return true;

	// Error
	error:
	--kernelMountedDevicesNext;
	kernelFsFileClose(deviceFd);
	return false;
}

uint8_t kernelMountGetSlotFromDirPath(const char *dirPath) {
	// Only devices created by kernelMount have their user data set to the fd of the backing file, so check the functor first
	// (otherwise e.g. a pin device's user data could be mistaken for an fd)
	if (kernelFsDeviceFileGetFunctor(dirPath)!=&kernelMountFsFunctor)
		return kernelMountedDevicesNext;

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)kernelFsDeviceFileGetUserData(dirPath);
	uint8_t i;
	for(i=0; i<kernelMountedDevicesNext; ++i)
		if (deviceFd==kernelMountedDevices[i].fd)
			break;
	return i;
}

bool kernelUnmount(const char *dirPath) {
	// Check path is valid
	if (!kernelFsPathIsValid(dirPath)) {
		kernelLog(LogTypeWarning, kstrP("could not unmount - bad path (dirPath='%s')\n"), dirPath);
		return false;
	}

	// Find entry in our table for this mount
	uint8_t i=kernelMountGetSlotFromDirPath(dirPath);
	if (i>=kernelMountedDevicesNext) {
		kernelLog(LogTypeWarning, kstrP("could not unmount - no such device mounted (dirPath='%s')\n"), dirPath);
		return false;
	}
	KernelFsFd deviceFd=kernelMountedDevices[i].fd;

	// Ensure nothing is using this mount (this also prevents unmounting /tmp, which is always in use by processes)
	if (kernelFsDeviceFileIsInUse(dirPath)) {
		kernelLog(LogTypeWarning, kstrP("could not unmount - device is in use (dirPath='%s')\n"), dirPath);
		return false;
	}

	// Remove dirPath mount
	kernelFsRemoveDeviceFile(dirPath);

	// Forget any cached partition offset for the device file (its fd may be reused)
	if (deviceFd==kernelMountPartitionCacheFd)
		kernelMountPartitionCacheFd=KernelFsFdInvalid;

	// Close device file
	kernelFsFileClose(deviceFd);

	// Remove entry from our array
	kernelMountedDevices[i]=kernelMountedDevices[--kernelMountedDevicesNext];

	// Success
	kernelLog(LogTypeInfo, kstrP("unmounted (dirPath='%s', slot=%u)\n"), dirPath, i);
	return true;
}

bool kernelRemount(KernelMountFormat newFormat, const char *newDevicePath, const char *dirPath) {
	char pathBuffer[KernelFsPathMax];
	uint8_t copyBuffer[kernelRemountCopyBufferSize];
	return kernelRemountWithBuffers(newFormat, newDevicePath, dirPath, pathBuffer, copyBuffer);
}

bool kernelRemountWithBuffers(KernelMountFormat newFormat, const char *newDevicePath, const char *dirPath, char *pathBuffer, uint8_t *copyBuffer) {
	// Check dir path is valid
	if (!kernelFsPathIsValid(dirPath)) {
		kernelLog(LogTypeWarning, kstrP("could not remount - bad dir path (newDevicePath='%s', dirPath='%s')\n"), newDevicePath, dirPath);
		return false;
	}

	// Find entry in our table for this mount
	uint8_t i=kernelMountGetSlotFromDirPath(dirPath);
	if (i>=kernelMountedDevicesNext) {
		kernelLog(LogTypeWarning, kstrP("could not remount - no such device mounted (newDevicePath='%s', dirPath='%s')\n"), newDevicePath, dirPath);
		return false;
	}
	KernelFsFd oldDeviceFd=kernelMountedDevices[i].fd;

	// Verify new format is compatible
	bool isDir=KernelMountFormatIsDir(newFormat);
	KernelMountFormat oldFormat=kernelMountedDevices[i].format;
	if (isDir!=KernelMountFormatIsDir(oldFormat)) {
		kernelLog(LogTypeWarning, kstrP("could not remount - mismatched formats %u and %u (newDevicePath='%s', dirPath='%s', oldDeviceFd=%u)\n"), newFormat, oldFormat, newDevicePath, dirPath, oldDeviceFd);
		return false;
	}

	// Open new device file
	KernelFsFd newDeviceFd=kernelFsFileOpen(newDevicePath, KernelFsFdModeRW);
	if (newDeviceFd==KernelFsFdInvalid) {
		kernelLog(LogTypeWarning, kstrP("could not remount - could not open new device file (newFormat=%u, newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), newFormat, newDevicePath, oldDeviceFd, dirPath);
		return false;
	}

	KernelFsFileOffset newDeviceLen=kernelFsFileGetLen(newDevicePath);

	// Format new 'volume' and copy over files/contents from old one
	switch(newFormat) {
		case KernelMountFormatMiniFs:
			// Format the new backing file to be a MiniFs volume
			if (!miniFsFormat(&kernelFsFdMiniFsWriteWrapper, (void *)(uintptr_t)newDeviceFd, newDeviceLen)) {
				kernelLog(LogTypeWarning, kstrP("could not remount - could not format MiniFs volume (len=%"PRIu32", newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), newDeviceLen, newDevicePath, oldDeviceFd, dirPath);
				kernelFsFileClose(newDeviceFd);
				return false;
			}

			// Copy files
			MiniFs oldMiniFs, newMiniFs;
			if (!miniFsMountFast(&oldMiniFs, &kernelFsFdMiniFsReadWrapper, &kernelFsFdMiniFsWriteWrapper, (void *)(uintptr_t)oldDeviceFd)) {
				kernelLog(LogTypeWarning, kstrP("could not remount - could not mount old MiniFs volume (newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), newDevicePath, oldDeviceFd, dirPath);
				kernelFsFileClose(newDeviceFd);
				return false;
			}
			if (!miniFsMountFast(&newMiniFs, &kernelFsFdMiniFsReadWrapper, &kernelFsFdMiniFsWriteWrapper, (void *)(uintptr_t)newDeviceFd)) {
				kernelLog(LogTypeWarning, kstrP("could not remount - could not mount new MiniFs volume (newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), newDevicePath, oldDeviceFd, dirPath);
				kernelFsFileClose(newDeviceFd);
				return false;
			}

			uint8_t childCount=miniFsGetChildCount(&oldMiniFs);
			for(uint8_t child=0; child<childCount; ++child) {
				if (miniFsGetChildN(&oldMiniFs, child, pathBuffer)) {
					// Create file in new volume
					uint16_t childLen=miniFsFileGetLen(&oldMiniFs, pathBuffer);
					if (!miniFsFileCreate(&newMiniFs, pathBuffer, childLen)) {
						kernelLog(LogTypeWarning, kstrP("could not remount - could not create file '%s' in new MiniFs volume (newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), pathBuffer, newDevicePath, oldDeviceFd, dirPath);
						kernelFsFileClose(newDeviceFd);
						return false;
					}

					// Copy current file to new volume
					uint16_t offset;
					for(offset=0; offset<childLen; offset+=kernelRemountCopyBufferSize) {
						uint16_t chunkSize=childLen-offset;
						if (chunkSize>kernelRemountCopyBufferSize)
							chunkSize=kernelRemountCopyBufferSize;

						if (miniFsFileRead(&oldMiniFs, pathBuffer, offset, copyBuffer, chunkSize)!=chunkSize) {
							kernelLog(LogTypeWarning, kstrP("could not remount - could not read file '%s' from old MiniFs volume (newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), pathBuffer, newDevicePath, oldDeviceFd, dirPath);
							kernelFsFileClose(newDeviceFd);
							return false;
						}
						if (miniFsFileWrite(&newMiniFs, pathBuffer, offset, copyBuffer, chunkSize)!=chunkSize) {
							kernelLog(LogTypeWarning, kstrP("could not remount - could not write file '%s' to new MiniFs volume (newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), pathBuffer, newDevicePath, oldDeviceFd, dirPath);
							kernelFsFileClose(newDeviceFd);
							return false;
						}

					}
				}
			}

			miniFsUnmount(&oldMiniFs);
			miniFsUnmount(&newMiniFs);
		break;
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4:
		case KernelMountFormatCircBuf:
			// TODO: these cases
			kernelFsFileClose(newDeviceFd);
			kernelLog(LogTypeWarning, kstrP("could not remount - unhandled new format %u (newDevicePath='%s', oldDeviceFd=%u, dirPath='%s')\n"), newFormat, newDevicePath, oldDeviceFd, dirPath);
			return false;
		break;
		case KernelMountFormatFat: {
			// .....
			return false;
		} break;
	}

	// Update our array to indicate the changes
	// Note: we have to do this now so that we can use kernelMountFsFunctor when adding the new device file
	kernelMountedDevices[i].format=newFormat;
	kernelMountedDevices[i].fd=newDeviceFd;

	// Update device file at dirPath
	switch(newFormat) {
		case KernelMountFormatMiniFs:
			// Add virtual block device to virtual file system
			if (!kernelFsUpdateBlockDeviceFile(kstrS((char *)dirPath), &kernelMountFsFunctor, (void *)(uintptr_t)(newDeviceFd), KernelFsBlockDeviceFormatCustomMiniFs, newDeviceLen, true)) {
				kernelLog(LogTypeWarning, kstrP("could not remount - could not add new virtual block device file (newFormat=%u, newDevicePath='%s', dirPath='%s', newDeviceFd=%u)\n"), newFormat, newDevicePath, dirPath, newDeviceFd);
				goto postcloseerror;
			}
		break;
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4:
		case KernelMountFormatCircBuf:
			// TODO: these cases
			assert(false); // should have triggered early return in above switch statement
			goto postcloseerror;
		break;
		case KernelMountFormatFat: {
			// .....
			goto postcloseerror;
		} break;
	}

	// Close old device file
	kernelFsFileClose(oldDeviceFd);

	// Success
	kernelLog(LogTypeInfo, kstrP("remounted (newFormat=%u, newDevicePath='%s', dirPath='%s', slot=%u)\n"), newFormat, newDevicePath, dirPath, i);

	return true;

	postcloseerror:

	// Close newly opened device
	kernelFsFileClose(newDeviceFd);

	// Reset kernelMountedDevices array
	kernelMountedDevices[i].format=oldFormat;
	kernelMountedDevices[i].fd=oldDeviceFd;

	return false;
}

bool KernelMountFormatIsFile(KernelMountFormat format) {
	switch(format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFat:
			return false;
		break;
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4:
		case KernelMountFormatCircBuf:
			return true;
		break;
	}

	return false;
}

bool KernelMountFormatIsDir(KernelMountFormat format) {
	switch(format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFat:
			return true;
		break;
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4:
		case KernelMountFormatCircBuf:
			return false;
		break;
	}

	return false;
}

uint32_t kernelMountFsFunctor(KernelFsDeviceFunctorType type, void *userData, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr) {
	switch(type) {
		case KernelFsDeviceFunctorTypeCommonFlush:
			return kernelMountCommonFlushFunctor(userData);
		break;
		case KernelFsDeviceFunctorTypeCharacterRead:
			return kernelMountCharacterReadFunctor(userData);
		break;
		case KernelFsDeviceFunctorTypeCharacterCanRead:
			return kernelMountCharacterCanReadFunctor(userData);
		break;
		case KernelFsDeviceFunctorTypeCharacterWrite:
			return kernelMountCharacterWriteFunctor(userData, data, len);
		break;
		case KernelFsDeviceFunctorTypeCharacterCanWrite:
			return kernelMountCharacterCanWriteFunctor(userData);
		break;
		case KernelFsDeviceFunctorTypeBlockRead:
			return kernelMountBlockReadFunctor(addr, data, len, userData);
		break;
		case KernelFsDeviceFunctorTypeBlockWrite:
			return kernelMountBlockWriteFunctor(addr, data, len, userData);
		break;
		case KernelFsDeviceFunctorTypeBlockGetFlash:
			return false;
		break;
		case KernelFsDeviceFunctorTypeBlockGetDirect: {
			// Mounted devices which map directly onto their backing file (e.g. /tmp on /dev/ram) allow direct access if the backing file does
			assert(((uintptr_t)userData)<KernelFsFdMax);
			KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
			const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
			if (device==NULL || (device->format!=KernelMountFormatMiniFs && device->format!=KernelMountFormatFlatFile))
				return false;
			return kernelFsFileGetDirect(deviceFd, (KernelFsDirectRegion *)data);
		} break;
	}

	assert(false);
	return 0;
}

bool kernelMountCommonFlushFunctor(void *userData) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;

	KStr pathK=kernelFsGetFilePath(deviceFd);
	if (kstrIsNull(pathK))
		return false; // shouldn't really happen but for safety

	char path[KernelFsPathMax];
	kstrStrcpy(path, pathK);
	return kernelFsFileFlush(path);
}

bool kernelMountGetPartitionOffset(KernelFsFd deviceFd, uint8_t partitionIndex, KernelFsFileOffset *offset) {
	if (deviceFd!=kernelMountPartitionCacheFd || partitionIndex!=kernelMountPartitionCacheIndex) {
		PTableEntry entry;
		if (!pTableParseEntryFd(deviceFd, partitionIndex, &entry))
			return false;
		kernelMountPartitionCacheFd=deviceFd;
		kernelMountPartitionCacheIndex=partitionIndex;
		kernelMountPartitionCacheOffset=(entry.startSector<8388607lu ? entry.startSector : 8388607lu)*((uint32_t)512);
	}
	*offset=kernelMountPartitionCacheOffset;
	return true;
}

KernelFsFileOffset kernelMountBlockReadFunctor(KernelFsFileOffset addr, uint8_t *data, KernelFsFileOffset len, void *userData) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
	const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
	assert(device!=NULL);

	switch(device->format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFlatFile:
		case KernelMountFormatFat:
			// Simply read from device file directly
			return kernelFsFileReadOffset(deviceFd, addr, data, len);
		break;
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// Find partition
			KernelFsFileOffset offset;
			if (!kernelMountGetPartitionOffset(deviceFd, device->format-KernelMountFormatPartition1, &offset))
				return 0;

			// Read from device file
			return kernelFsFileReadOffset(deviceFd, addr+offset, data, len);
		} break;
		case KernelMountFormatCircBuf: {
			// These should be character devices, not block
			assert(false);
			return 0;
		} break;
	}

	assert(false);
	return 0;
}

KernelFsFileOffset kernelMountBlockWriteFunctor(KernelFsFileOffset addr, const uint8_t *data, KernelFsFileOffset len, void *userData) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
	const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
	assert(device!=NULL);

	switch(device->format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFlatFile:
		case KernelMountFormatFat:
			// Simply write to device file directly
			return kernelFsFileWriteOffset(deviceFd, addr, data, len);
		break;
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// Find partition
			KernelFsFileOffset offset;
			if (!kernelMountGetPartitionOffset(deviceFd, device->format-KernelMountFormatPartition1, &offset))
				return 0;

			// Write to device file
			return kernelFsFileWriteOffset(deviceFd, addr+offset, data, len);
		} break;
		case KernelMountFormatCircBuf: {
			// These should be character devices, not block
			assert(false);
			return 0;
		} break;
	}

	assert(false);
	return 0;
}

int16_t kernelMountCharacterReadFunctor(void *userData) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
	const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
	assert(device!=NULL);

	switch(device->format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// These are not character devices
			assert(false);
			return -1;
		} break;
		case KernelMountFormatCircBuf: {
			// Fast path
			KernelMountCircBufDirect direct;
			kernelMountCircBufDirectLoad(deviceFd, &direct);
			if (direct.ptr!=NULL) {
				if (direct.head==direct.tail)
					return -1;
				uint8_t result=direct.ptr[2*direct.offsetSize+direct.head];
				kernelMountCircBufDirectStoreOffset(&direct, 0, (direct.head+1<direct.bufferSize ? direct.head+1 : 0));
				return result;
			}

			// Get offset info
			KernelFsFileOffset offsetSize=kernelMountCircBufGetOffsetSize(deviceFd);
			KernelFsFileOffset headOffset=kernelMountCircBufGetHeadOffset(deviceFd);
			KernelFsFileOffset tailOffset=kernelMountCircBufGetTailOffset(deviceFd);

			// Empty?
			if (headOffset==tailOffset)
				return -1;

			// Read byte at current head
			uint8_t result;
			if (!kernelFsFileReadByte(deviceFd, 2*offsetSize+headOffset, &result))
				return -1;

			// Advance head to consume byte and write it back
			if (!kernelMountCircBufSetHeadOffset(deviceFd, kernelMountCircBufIncOffset(deviceFd, headOffset)))
				return -1;

			return result;
		} break;
		case KernelMountFormatFat: {
			// .....
			return -1;
		} break;
	}

	assert(false);
	return -1;
}

bool kernelMountCharacterCanReadFunctor(void *userData) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
	const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
	assert(device!=NULL);

	switch(device->format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// These are not character devices
			assert(false);
			return false;
		} break;
		case KernelMountFormatCircBuf: {
			// Fast path
			KernelMountCircBufDirect direct;
			kernelMountCircBufDirectLoad(deviceFd, &direct);
			if (direct.ptr!=NULL) {
				if (direct.head!=direct.tail)
					return true;
				return !kernelFsDeviceIsOpenWithMode(&kernelMountFsFunctor, userData, KernelFsFdModeWO);
			}

			// Grab head and tail offsets
			KernelFsFileOffset headOffset=kernelMountCircBufGetHeadOffset(deviceFd);
			KernelFsFileOffset tailOffset=kernelMountCircBufGetTailOffset(deviceFd);
			if (headOffset==KernelFsFileOffsetMax || tailOffset==KernelFsFileOffsetMax)
				return false;

			// If offsets are not equal then the buffer is not empty and so there is something to read
			if (headOffset!=tailOffset)
				return true;

			// Otherwise a read would block, unless nothing has the circular buffer (e.g. pipe) open for writing anymore,
			// in which case we return true so that reads fail immediately (indicating end of file) rather than waiting forever.
			return !kernelFsDeviceIsOpenWithMode(&kernelMountFsFunctor, userData, KernelFsFdModeWO);
		} break;
		case KernelMountFormatFat: {
			// .....
			return false;
		} break;
	}

	assert(false);
	return false;
}

KernelFsFileOffset kernelMountCharacterWriteFunctor(void *userData, const uint8_t *data, KernelFsFileOffset len) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
	const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
	assert(device!=NULL);

	switch(device->format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// These are not character devices
			assert(false);
			return 0;
		} break;
		case KernelMountFormatCircBuf: {
			// Fast path
			KernelMountCircBufDirect direct;
			kernelMountCircBufDirectLoad(deviceFd, &direct);
			if (direct.ptr!=NULL) {
				uint8_t *buffer=direct.ptr+2*direct.offsetSize;
				KernelFsFileOffset tail=direct.tail, written;
				for(written=0; written<len; ++written) {
					KernelFsFileOffset newTail=(tail+1<direct.bufferSize ? tail+1 : 0);
					if (newTail==direct.head)
						break; // full
					buffer[tail]=data[written];
					tail=newTail;
				}
				kernelMountCircBufDirectStoreOffset(&direct, 1, tail);
				return written;
			}

			// Get offset info
			KernelFsFileOffset offsetSize=kernelMountCircBufGetOffsetSize(deviceFd);
			KernelFsFileOffset headOffset=kernelMountCircBufGetHeadOffset(deviceFd);
			KernelFsFileOffset tailOffset=kernelMountCircBufGetTailOffset(deviceFd);

			// Writing loop
			KernelFsFileOffset written;
			for(written=0; written<len; ++written) {
				// Full?
				KernelFsFileOffset newTailOffset=kernelMountCircBufIncOffset(deviceFd, tailOffset);
				if (newTailOffset==headOffset)
					break;

				// Write one byte at current tail
				if (!kernelFsFileWriteByte(deviceFd, 2*offsetSize+tailOffset, data[written]))
					return 0;

				// Update tail offset to virtually push the byte
				tailOffset=newTailOffset;
			}

			// Write back tail offset as potentially changed
			if (!kernelMountCircBufSetTailOffset(deviceFd, tailOffset))
				return 0;

			return written;
		} break;
		case KernelMountFormatFat: {
			// .....
			return 0;
		} break;
	}

	assert(false);
	return 0;
}

bool kernelMountCharacterCanWriteFunctor(void *userData) {
	assert(((uintptr_t)userData)<KernelFsFdMax);

	KernelFsFd deviceFd=(KernelFsFd)(uintptr_t)userData;
	const KernelMountDevice *device=kernelMountGetDeviceFromFd(deviceFd);
	assert(device!=NULL);

	switch(device->format) {
		case KernelMountFormatMiniFs:
		case KernelMountFormatFlatFile:
		case KernelMountFormatPartition1:
		case KernelMountFormatPartition2:
		case KernelMountFormatPartition3:
		case KernelMountFormatPartition4: {
			// These are not character devices
			assert(false);
			return false;
		} break;
		case KernelMountFormatCircBuf: {
			// Fast path
			KernelMountCircBufDirect direct;
			kernelMountCircBufDirectLoad(deviceFd, &direct);
			if (direct.ptr!=NULL) {
				if ((direct.tail+1<direct.bufferSize ? direct.tail+1 : 0)!=direct.head)
					return true;
				return !kernelFsDeviceIsOpenWithMode(&kernelMountFsFunctor, userData, KernelFsFdModeRO);
			}

			// Grab head and tail offsets
			KernelFsFileOffset headOffset=kernelMountCircBufGetHeadOffset(deviceFd);
			KernelFsFileOffset tailOffset=kernelMountCircBufGetTailOffset(deviceFd);
			if (headOffset==KernelFsFileOffsetMax || tailOffset==KernelFsFileOffsetMax)
				return false;

			// If tail offset is about to meet head offset, then buffer is full. Otherwise there is space and a write would proceed.
			KernelFsFileOffset newTailOffset=kernelMountCircBufIncOffset(deviceFd, tailOffset);
			if (newTailOffset!=headOffset)
				return true;

			// Full - a write would block, unless nothing has the circular buffer (e.g. pipe) open for reading anymore,
			// in which case we return true so that writes fail immediately rather than waiting forever.
			return !kernelFsDeviceIsOpenWithMode(&kernelMountFsFunctor, userData, KernelFsFdModeRO);
		} break;
		case KernelMountFormatFat: {
			// .....
			return false;
		} break;
	}

	assert(false);
	return false;
}

const KernelMountDevice *kernelMountGetDeviceFromFd(KernelFsFd fd) {
	for(uint8_t i=0; i<kernelMountedDevicesNext; ++i)
		if (fd==kernelMountedDevices[i].fd)
			return &kernelMountedDevices[i];
	return NULL;
}

unsigned kernelMountCircBufGetOffsetSize(KernelFsFd deviceFd) {
	KernelFsFileOffset backingFileSize=kernelMountCircBufGetBackingSize(deviceFd);
	if (backingFileSize<(((KernelFsFileOffset)1)<<8))
		return 1; // 256 bytes max
	else if (backingFileSize<(((KernelFsFileOffset)1)<<16))
		return 2; // 64kb max
	else
		return 4; // 4gb max
}

KernelFsFileOffset kernelMountCircBufGetHeadOffset(KernelFsFd deviceFd) {
	unsigned offsetSize=kernelMountCircBufGetOffsetSize(deviceFd);
	switch(offsetSize) {
		case 1: {
			uint8_t headOffset;
			if (kernelFsFileReadByte(deviceFd, 0, &headOffset))
				return headOffset;
		} break;
		case 2: {
			uint16_t headOffset;
			if (kernelFsFileReadWord(deviceFd, 0, &headOffset))
				return headOffset;
		} break;
		case 4: {
			uint32_t headOffset;
			if (kernelFsFileReadDoubleWord(deviceFd, 0, &headOffset))
				return headOffset;
		} break;
	}
	return KernelFsFileOffsetMax;
}

KernelFsFileOffset kernelMountCircBufGetTailOffset(KernelFsFd deviceFd) {
	unsigned offsetSize=kernelMountCircBufGetOffsetSize(deviceFd);
	switch(offsetSize) {
		case 1: {
			uint8_t headOffset;
			if (kernelFsFileReadByte(deviceFd, offsetSize, &headOffset))
				return headOffset;
		} break;
		case 2: {
			uint16_t headOffset;
			if (kernelFsFileReadWord(deviceFd, offsetSize, &headOffset))
				return headOffset;
		} break;
		case 4: {
			uint32_t headOffset;
			if (kernelFsFileReadDoubleWord(deviceFd, offsetSize, &headOffset))
				return headOffset;
		} break;
	}
	return KernelFsFileOffsetMax;
}

bool kernelMountCircBufSetHeadOffset(KernelFsFd deviceFd, KernelFsFileOffset headOffset) {
	unsigned offsetSize=kernelMountCircBufGetOffsetSize(deviceFd);
	switch(offsetSize) {
		case 1:
			return kernelFsFileWriteByte(deviceFd, 0, headOffset);
		break;
		case 2:
			return kernelFsFileWriteWord(deviceFd, 0, headOffset);
		break;
		case 4:
			return kernelFsFileWriteDoubleWord(deviceFd, 0, headOffset);
		break;
	}
	return false;
}

bool kernelMountCircBufSetTailOffset(KernelFsFd deviceFd, KernelFsFileOffset tailOffset) {
	unsigned offsetSize=kernelMountCircBufGetOffsetSize(deviceFd);
	switch(offsetSize) {
		case 1:
			return kernelFsFileWriteByte(deviceFd, offsetSize, tailOffset);
		break;
		case 2:
			return kernelFsFileWriteWord(deviceFd, offsetSize, tailOffset);
		break;
		case 4:
			return kernelFsFileWriteDoubleWord(deviceFd, offsetSize, tailOffset);
		break;
	}
	return false;
}

KernelFsFileOffset kernelMountCircBufGetBufferSize(KernelFsFd deviceFd) {
	KernelFsFileOffset backingFileSize=kernelMountCircBufGetBackingSize(deviceFd);
	if (backingFileSize<(((KernelFsFileOffset)1)<<8))
		return backingFileSize-2*1; // 2 bytes used for offsets
	else if (backingFileSize<(((KernelFsFileOffset)1)<<16))
		return backingFileSize-2*2; // 4 bytes used for offsets
	else
		return backingFileSize-2*4; // 8 bytes used for offsets
}

KernelFsFileOffset kernelMountCircBufGetBackingSize(KernelFsFd deviceFd) {
	return kernelFsFileGetLenFd(deviceFd);
}

KernelFsFileOffset kernelMountCircBufIncOffset(KernelFsFd deviceFd, KernelFsFileOffset offset) {
	KernelFsFileOffset bufferSize=kernelMountCircBufGetBufferSize(deviceFd);
	if (offset<bufferSize-1)
		return offset+1;
	else
		return 0;
}

void kernelMountCircBufDirectLoad(KernelFsFd deviceFd, KernelMountCircBufDirect *circBuf) {
	const KernelFsDirectRegion *region=kernelFsFileGetDirectCached(deviceFd);
	if (region==NULL || region->len<4) {
		circBuf->ptr=NULL;
		return;
	}

	// Common case of small buffers (e.g. pipes) with 1 byte offsets
	if (region->len<256) {
		uint8_t len=region->len, head=region->ptr[0], tail=region->ptr[1];
		circBuf->offsetSize=1;
		circBuf->bufferSize=len-2;
		circBuf->head=head;
		circBuf->tail=tail;
		circBuf->ptr=(head<len-2 && tail<len-2 ? region->ptr : NULL);
		return;
	}

	// Same layout as kernelMountCircBufGetOffsetSize and kernelMountCircBufGetBufferSize
	circBuf->offsetSize=(region->len<(((KernelFsFileOffset)1)<<8) ? 1 : (region->len<(((KernelFsFileOffset)1)<<16) ? 2 : 4));
	circBuf->bufferSize=region->len-2*circBuf->offsetSize;

	KernelFsFileOffset offsets[2]={0, 0};
	const uint8_t *ptr=region->ptr;
	for(uint8_t i=0; i<2; ++i)
		for(uint8_t j=0; j<circBuf->offsetSize; ++j)
			offsets[i]=(offsets[i]<<8)|*ptr++;
	circBuf->head=offsets[0];
	circBuf->tail=offsets[1];

	// The backing file can be written by anyone, so check the offsets are within the buffer (using the slow path if not, which fails safely)
	circBuf->ptr=(circBuf->head<circBuf->bufferSize && circBuf->tail<circBuf->bufferSize ? region->ptr : NULL);
}

void kernelMountCircBufDirectStoreOffset(const KernelMountCircBufDirect *circBuf, uint8_t index, KernelFsFileOffset value) {
	uint8_t *ptr=circBuf->ptr+(index+1)*circBuf->offsetSize;
	for(uint8_t j=0; j<circBuf->offsetSize; ++j) {
		*--ptr=(value&255);
		value>>=8;
	}
}
