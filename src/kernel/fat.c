#include <assert.h>
#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fat.h"
#include "log.h"

typedef enum {
	FatTypeFAT12,
	FatTypeFAT16,
	FatTypeFAT32,
	FatTypeExFAT,
} FatType;

typedef enum {
	FatDirEntryNameFirstByteUnusedFinal=0x00, // entry is free has never bene used
	FatDirEntryNameFirstByteEscape0xE5=0x05, // file actually starts with 0xE5
	FatDirEntryNameFirstByteDotEntry=0x2E, // . or ..
	FatDirEntryNameFirstByteUnusedDeleted=0xE5, // previously used entry which has since been deleted and is now free
} FatDirEntryNameFirstByte;

typedef enum {
	FatReadDirEntryNameResultError, // e.g. read error
	FatReadDirEntryNameResultSuccess, // name read successfully
	FatReadDirEntryNameResultUnused, // unused entry
	FatReadDirEntryNameResultEnd, // end of list
} FatReadDirEntryNameResult;

typedef enum {
	FatDirEntryAttributesNone=0x00,
	FatDirEntryAttributesReadOnly=0x01,
	FatDirEntryAttributesHidden=0x02,
	FatDirEntryAttributesSystem=0x04,
	FatDirEntryAttributesVolumeLabel=0x08,
	FatDirEntryAttributesSubDir=0x10,
	FatDirEntryAttributesArchive=0x20,
	FatDirEntryAttributesDevice=0x40,
	FatDirEntryAttributesReserved=0x80,
} FatDirEntryAttributes;

// Case flags stored in byte 12 of a directory entry by Windows NT and later (and Linux), allowing an all lowercase name or extension to be stored without a long name
#define FatDirEntryCaseLowerBase 0x08
#define FatDirEntryCaseLowerExt 0x10

#define FatDirEntryAttributesLongName 0x0F // ReadOnly|Hidden|System|VolumeLabel, marks a VFAT long name entry

#define FatDirEntryDefaultDate 0x0021 // 1980-01-01, used for new files as we do not necessarily know the real time

#define FatClusterValueFree 0x0000u
#define FatClusterValueEndOfChain 0xFFFFu // (masked to 0xFFF for FAT12)

typedef enum {
	FatClusterTypeError, // e.g. error reading from disk when determing type
	FatClusterTypeFree, // unused
	FatClusterTypeData, // currently used for data
	FatClusterTypeReserved, // reserved or bad cluster
	FatClusterTypeEndOfChain, // last cluster in file
} FatClusterType;

////////////////////////////////////////////////////////////////////////////////
// Private prototypes
////////////////////////////////////////////////////////////////////////////////

uint32_t fatRead(const Fat *fs, uint32_t addr, uint8_t *data, uint32_t len);
uint32_t fatWrite(const Fat *fs, uint32_t addr, const uint8_t *data, uint32_t len);
bool fatWrite8(const Fat *fs, uint32_t addr, uint8_t value);
bool fatWrite16(const Fat *fs, uint32_t addr, uint16_t value);
bool fatWrite32(const Fat *fs, uint32_t addr, uint32_t value);
bool fatWriteZeros(const Fat *fs, uint32_t addr, uint32_t len);

bool fatRead8(const Fat *fs, uint32_t addr, uint8_t *value);
bool fatRead16(const Fat *fs, uint32_t addr, uint16_t *value);
bool fatRead32(const Fat *fs, uint32_t addr, uint32_t *value);

bool fatReadBpbBytsPerSec(const Fat *fs, uint16_t *value);
bool fatReadBpbRootEntCnt(const Fat *fs, uint16_t *value);
bool fatReadBpbFatSz16(const Fat *fs, uint16_t *value);
bool fatReadBpbFatSz32(const Fat *fs, uint32_t *value);
bool fatReadBpbFatSz(const Fat *fs, uint32_t *value); // picks whichever of 16 and 32 bit versions is non-zero
bool fatReadBpbTotSec16(const Fat *fs, uint16_t *value);
bool fatReadBpbTotSec32(const Fat *fs, uint32_t *value);
bool fatReadBpbTotSec(const Fat *fs, uint32_t *value); // picks whichever of 16 and 32 bit versions is non-zero
bool fatReadBpbResvdSecCnt(const Fat *fs, uint16_t *value);
bool fatReadBpbNumFats(const Fat *fs, uint8_t *value);
bool fatReadBpbSecPerClus(const Fat *fs, uint8_t *value);

uint16_t fatGetBytesPerSector(const Fat *fs);
FatType fatGetFatType(const Fat *fs);
uint16_t fatGetFatSector(const Fat *fs);
uint32_t fatGetFatOffset(const Fat *fs);
uint16_t fatGetRootDirSector(const Fat *fs);
uint32_t fatGetRootDirOffset(const Fat *fs);
uint8_t fatGetSectorsPerCluster(const Fat *fs);
uint32_t fatGetFirstSectorForCluster(const Fat *fs, uint16_t cluster);
uint32_t fatGetOffsetForCluster(const Fat *fs, uint16_t cluster);
uint16_t fatGetClusterSize(const Fat *fs); // size of clusters in bytes

FatClusterType fatReadClusterEntry(const Fat *fs, uint16_t cluster, uint32_t *value); // value is only filled if returned type is FatClusterTypeData

bool fatReadDirEntryAttributes(const Fat *fs, uint32_t dirEntryOffset, uint8_t *attributes);
bool fatReadDirEntrySize(const Fat *fs, uint32_t dirEntryOffset, uint32_t *size);
bool fatReadDirEntryFirstCluster(const Fat *fs, uint32_t dirEntryOffset, uint32_t *cluster);
FatReadDirEntryNameResult fatReadDirEntryName(const Fat *fs, uint32_t dirEntryOffset,  char name[FATPATHMAX]);

bool fatWriteClusterEntry(const Fat *fs, uint16_t cluster, uint16_t value); // updates all copies of the FAT
uint16_t fatAllocCluster(const Fat *fs); // finds a free cluster and marks it as the end of a chain, returning 0 if the volume is full
bool fatWriteDirEntryFirstCluster(const Fat *fs, uint32_t dirEntryOffset, uint16_t cluster);
uint32_t fatGetChainLength(const Fat *fs, uint16_t firstCluster); // number of clusters in chain (0 if firstCluster is 0)
uint16_t fatGetChainLastCluster(const Fat *fs, uint16_t firstCluster); // returns 0 if firstCluster is 0, or on error
bool fatTruncateChain(const Fat *fs, uint32_t dirEntryOffset, uint32_t keepCount); // keeps the first keepCount clusters of the entry's chain, freeing the rest

uint32_t fatDirGetFirstEntryOffset(const Fat *fs, uint16_t dirCluster); // dirCluster of 0 means the root directory
uint32_t fatDirGetNextEntryOffset(const Fat *fs, uint16_t dirCluster, uint32_t offset); // follows the cluster chain for sub-directories, returns 0 at the end of the directory
bool fatDirEntryIsFirstInRegion(const Fat *fs, uint32_t offset); // true if offset is the first entry of the root directory or of a cluster
bool fatGetDirCluster(const Fat *fs, KStr path, unsigned pathLen, uint16_t *dirCluster); // finds the first cluster of the directory given by the first pathLen characters of path (0 for root)

unsigned fatNameMatchesPath(const char *name, KStr path, unsigned pathOffset); // if name matches path (case-insensitively, from pathOffset up to the next '/' or end), returns length of name, otherwise 0
bool fatIsShortNameChar(char c); // valid characters in 8.3 names (other than letters, which are converted to uppercase)
bool fatMakeShortName(const char *name, uint8_t shortName[11], uint8_t *caseFlags); // converts name to the 8.3 form used in directory entries, returns false if not representable

uint32_t fatGetFileDirEntryOffsetFromPath(const Fat *fs, const char *path); // returns 0 on failure
uint32_t fatGetFileDirEntryOffsetFromPathKStr(const Fat *fs, KStr path); // returns 0 on failure
uint32_t fatGetFileDirEntryOffsetFromPathKStrUncached(const Fat *fs, KStr path) __attribute__((noinline)); // (not inlined, so its name buffer is only on the stack when the cache misses)

uint16_t fatFileAccessFromDirEntryOffset(const Fat *fs, uint32_t dirEntryOffset, uint32_t offset, uint8_t *data, uint16_t len, bool write); // Returns number of bytes read/written (writes do not extend the file)
bool fatFileResizeFromDirEntryOffset(const Fat *fs, uint32_t dirEntryOffset, uint32_t newSize);
bool fatCreateEntry(const Fat *fs, KStr path, uint8_t attributes, uint32_t *entryOffset, uint16_t *parentCluster); // adds a directory entry (with no clusters allocated) for a new file/directory at path, fails if path exists or the name is not a valid 8.3 name
bool fatDeleteEntry(const Fat *fs, uint32_t dirEntryOffset); // marks the entry (and any long name entries before it) as deleted, without freeing its clusters

////////////////////////////////////////////////////////////////////////////////
// Public functions
////////////////////////////////////////////////////////////////////////////////

// Last child found by fatDirGetChildN (also cleared by fatLookupCacheInvalidate)
FatReadFunctor *fatChildCacheReadFunctor;
void *fatChildCacheUserData;
uint16_t fatChildCacheDirCluster;
uint16_t fatChildCacheChildI;
uint8_t fatChildCacheMaxNameLen;
uint32_t fatChildCacheOffset=0; // offset of child fatChildCacheChildI's entry, 0 if cache is empty

bool fatMountFast(Fat *fs, FatReadFunctor *readFunctor, FatWriteFunctor *writeFunctor, void *functorUserData) {
	// Set Fat struct fields
	fs->readFunctor=readFunctor;
	fs->writeFunctor=writeFunctor;
	fs->userData=functorUserData;

	// Read file system info
	fs->bytesPerSector=0;
	fs->sectorsPerCluster=0;
	uint16_t bpbRootEntCnt=0, bpbResvdSecCnt=0;
	uint32_t bpbFatSz=0, bpbTotSec=0;
	uint8_t bpbNumFats=0;

	bool error=false;
	error|=!fatReadBpbBytsPerSec(fs, &fs->bytesPerSector);
	error|=!fatReadBpbRootEntCnt(fs, &bpbRootEntCnt);
	error|=!fatReadBpbFatSz(fs, &bpbFatSz);
	error|=!fatReadBpbTotSec(fs, &bpbTotSec);
	error|=!fatReadBpbResvdSecCnt(fs, &bpbResvdSecCnt);
	error|=!fatReadBpbNumFats(fs, &bpbNumFats);
	error|=!fatReadBpbSecPerClus(fs, &fs->sectorsPerCluster);

	if (error) {
		kernelLog(LogTypeWarning, kstrP("fatMount: could not read BPB\n"));
		return false;
	}

	// exFAT has bytesPerSector=0 (and is not supported, see fatMountSafe) - return early to avoid dividing by zero below
	if (fs->bytesPerSector==0) {
		fs->type=FatTypeExFAT;
		return true;
	}

	if (fs->sectorsPerCluster==0) {
		kernelLog(LogTypeWarning, kstrP("fatMount: bad BPB (sectors per cluster is 0)\n"));
		return false;
	}

	// Calculate further info
	uint16_t rootDirSizeSectors=((((uint32_t)bpbRootEntCnt)*32)+(fs->bytesPerSector-1))/fs->bytesPerSector; // size of root directory in sectors (actually 0 if FAT32)
	uint32_t dataSectors=bpbTotSec-(bpbResvdSecCnt+(bpbNumFats*bpbFatSz)+rootDirSizeSectors);
	uint32_t totalClusters=dataSectors/fs->sectorsPerCluster;

	fs->rootEntCnt=bpbRootEntCnt;
	fs->numFats=bpbNumFats;
	fs->fatSizeSectors=(bpbFatSz>UINT16_MAX ? UINT16_MAX : bpbFatSz); // only FAT12/16 are supported, where this is 16 bits
	fs->maxCluster=(totalClusters+1>UINT16_MAX ? UINT16_MAX : totalClusters+1);

	fs->fatSector=bpbResvdSecCnt;
	fs->rootDirSector=bpbResvdSecCnt+bpbNumFats*bpbFatSz; // TODO: this is wrong if FAT32 - need to read from extended bpb thing, want to make a fat32 volume to test with first

	fs->type=FatTypeFAT32;
	if(totalClusters<4085)
		fs->type=FatTypeFAT12;
	else if(totalClusters<65525)
		fs->type=FatTypeFAT16;

	fs->firstDataSector=fs->rootDirSector+rootDirSizeSectors; // TODO: this could be different for FAT32 (or perhaps works anyway because rootDirSizeSectors is 0?)

	return true;
}

bool fatMountSafe(Fat *fs, FatReadFunctor *readFunctor, FatWriteFunctor *writeFunctor, void *functorUserData) {
	// Use mount fast first to do basic checks and fill in Fat structure.
	if (!fatMountFast(fs, readFunctor, writeFunctor, functorUserData))
		return false;

	// Verify two magic bytes at end of first block
	uint8_t byte;
	if (fatRead(fs, 510, &byte, 1)!=1) {
		kernelLog(LogTypeWarning, kstrP("fatMount: could not read first magic byte at addr 510\n"));
		goto error;
	}
	if (byte!=0x55) {
		kernelLog(LogTypeWarning, kstrP("fatMount: bad first magic byte value 0x%02X at addr 510 (expecting 0x%02X)\n"), byte, 0x55);
		goto error;
	}
	if (fatRead(fs, 511, &byte, 1)!=1) {
		kernelLog(LogTypeWarning, kstrP("fatMount: could not read second magic byte at addr 511\n"));
		goto error;
	}
	if (byte!=0xAA) {
		kernelLog(LogTypeWarning, kstrP("fatMount: bad second magic byte value 0x%02X at addr 511 (expecting 0x%02X)\n"), byte, 0xAA);
		goto error;
	}

	// Check file system type
	switch(fatGetFatType(fs)) {
		case FatTypeFAT12:
		case FatTypeFAT16:
		break;
		case FatTypeFAT32: // not yet supported (e.g. root directory location and 32 bit cluster numbers), use FAT16 instead (volumes up to 2gb)
			kernelLog(LogTypeWarning, kstrP("fatMount: unsupported type: FAT32\n"));
			goto error;
		break;
		case FatTypeExFAT:
			kernelLog(LogTypeWarning, kstrP("fatMount: unsupported type: exFAT\n"));
			goto error;
		break;
	}

	return true;

	error:
	fatUnmount(fs);
	return false;
}

void fatUnmount(Fat *fs) {
}

void fatDebug(const Fat *fs) {
	// Begin
	kernelLog(LogTypeInfo, kstrP("fatDebug:\n"));

	// Read file system info
	uint16_t bpbBytsPerSec=0, bpbRootEntCnt=0, bpbResvdSecCnt=0;
	uint32_t bpbFatSz=0, bpbTotSec=0;
	uint8_t bpbNumFats=0, bpbSecPerClus=0;

	bool error=false;
	error|=!fatReadBpbBytsPerSec(fs, &bpbBytsPerSec);
	error|=!fatReadBpbRootEntCnt(fs, &bpbRootEntCnt);
	error|=!fatReadBpbFatSz(fs, &bpbFatSz);
	error|=!fatReadBpbTotSec(fs, &bpbTotSec);
	error|=!fatReadBpbResvdSecCnt(fs, &bpbResvdSecCnt);
	error|=!fatReadBpbNumFats(fs, &bpbNumFats);
	error|=!fatReadBpbSecPerClus(fs, &bpbSecPerClus);

	if (error)
		kernelLog(LogTypeInfo, kstrP("	(warning: error during reading, following data may be inaccurate)\n"));

	// Calculate further info
	if (bpbBytsPerSec==0 || bpbSecPerClus==0) {
		kernelLog(LogTypeInfo, kstrP("	bpbBytsPerSec=%u, bpbSecPerClus=%u (exFAT or bad BPB)\n"), bpbBytsPerSec, bpbSecPerClus);
		return;
	}
	uint16_t rootDirSizeSectors=((((uint32_t)bpbRootEntCnt)*32)+(bpbBytsPerSec-1))/bpbBytsPerSec; // size of root directory in sectors (actually 0 if FAT32)
	uint32_t dataSectors=bpbTotSec-(bpbResvdSecCnt+(bpbNumFats*bpbFatSz)+rootDirSizeSectors);
	uint32_t totalClusters=dataSectors/bpbSecPerClus;

	uint32_t fatOffset=((uint32_t)bpbResvdSecCnt)*bpbBytsPerSec;
	uint32_t rootDirOffset=(bpbResvdSecCnt+bpbNumFats*bpbFatSz)*bpbBytsPerSec; // not correct if FAT32

	FatType fatType;
	if(totalClusters<4085)
		fatType=FatTypeFAT12;
	else if(totalClusters<65525)
		fatType=FatTypeFAT16;
	else
		fatType=FatTypeFAT32;

	// Print/log file system info
	kernelLog(LogTypeInfo, kstrP("	bpbBytsPerSec=%u, bpbRootEntCnt=%u, bpbFatSz=%"PRIu32"\n"), bpbBytsPerSec, bpbRootEntCnt, bpbFatSz);
	kernelLog(LogTypeInfo, kstrP("	bpbTotSec=%"PRIu32", bpbResvdSecCnt=%u, bpbNumFats=%u, bpbSecPerClus=%u\n"), bpbTotSec, bpbResvdSecCnt, bpbNumFats, bpbSecPerClus);
	kernelLog(LogTypeInfo, kstrP("	type=%u (0=FAT12, 1=FAT16, 2=FAT32, 3=exFAT), rootDirSizeSectors=%u, dataSectors=%"PRIu32", totalClusters=%"PRIu32"\n"), fatType, rootDirSizeSectors, dataSectors, totalClusters);
	kernelLog(LogTypeInfo, kstrP("	fatOffset=%"PRIu32" (0x%08"PRIX32"), rootDirOffset=%"PRIu32" (0x%08"PRIX32")\n"), fatOffset, fatOffset, rootDirOffset, rootDirOffset);

	// Inspect root directory
	kernelLog(LogTypeInfo, kstrP("	reading root dir:\n"));
	for(unsigned i=0; i<16; ++i) {
		uint32_t entryOffset=rootDirOffset+i*32;

		// Read fields for this entry
		char fileName[16]={0};
		fatRead(fs, entryOffset+0, (uint8_t *)fileName, 8);

		if (fileName[0]==0x00) {
			kernelLog(LogTypeInfo, kstrP("		%03u: unused (final)\n"), i);
			break;
		} else if (((uint8_t)fileName[0])==0xE5) {
			kernelLog(LogTypeInfo, kstrP("		%03u: unused (deleted)\n"), i);
			continue;
		} else if (fileName[0]==0x2E) {
			kernelLog(LogTypeInfo, kstrP("		%03u: 'dot entry')\n"), i);
			continue;
		}

		char fileExtension[8]={0};
		fatRead(fs, entryOffset+8, (uint8_t *)fileExtension, 3);

		uint8_t fileAttributes;
		fatReadDirEntryAttributes(fs, entryOffset, &fileAttributes);

		uint32_t fileSize;
		fatReadDirEntrySize(fs, entryOffset, &fileSize);

		uint32_t firstCluster;
		fatReadDirEntryFirstCluster(fs, entryOffset, &firstCluster);

		// Print info
		kernelLog(LogTypeInfo, kstrP("		%03u: %s.%s (%"PRIu32" bytes, attrs = 0x%02X - RO=%u, HIDE=%u, SYS=%u, DIR=%u, firstCluster=%"PRIu32"=0x%08"PRIX32")\n"), i, fileName, fileExtension, fileSize, fileAttributes, (fileAttributes & FatDirEntryAttributesReadOnly)!=0, (fileAttributes & FatDirEntryAttributesHidden)!=0, (fileAttributes & FatDirEntryAttributesSystem)!=0, (fileAttributes & FatDirEntryAttributesSubDir)!=0, firstCluster, firstCluster);
	}
}

bool fatIsDir(const Fat *fs, const char *path) {
	assert(fs!=NULL);
	assert(path!=NULL);

	// Empty path indicates root which is a dir
	if (path[0]=='\0')
		return true;

	// Find directory entry offset
	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPath(fs, path);
	if (dirEntryOffset==0)
		return false; // could not find file

	// Read attributes and check if is a directory
	uint8_t attributes;
	if (!fatReadDirEntryAttributes(fs, dirEntryOffset, &attributes))
		return false;

	return (attributes & FatDirEntryAttributesSubDir);
}

bool fatDirIsEmpty(const Fat *fs, KStr path) {
	char childPath[FATPATHMAX]; // TODO: try to avoid allocating this buffer
	return !fatDirGetChildN(fs, path, 0, childPath, FATPATHMAX-1);
}

bool fatDirGetChildN(const Fat *fs, KStr path, unsigned childNum, char childPath[FATPATHMAX], uint8_t maxNameLen) {
	assert(childNum<FATMAXFILES);

	// Find first cluster of this directory
	uint16_t dirCluster;
	if (!fatGetDirCluster(fs, path, kstrStrlen(path), &dirCluster))
		return false;

	// Loop over directory entries - continuing from the last child found if it was in this directory and before this one
	// (so listing a directory, child by child, reads each entry once rather than every earlier entry again for each child)
	unsigned childI=0;
	uint32_t offset=fatDirGetFirstEntryOffset(fs, dirCluster);
	if (fatChildCacheOffset!=0 && fatChildCacheReadFunctor==fs->readFunctor && fatChildCacheUserData==fs->userData && fatChildCacheDirCluster==dirCluster &&
	    fatChildCacheMaxNameLen==maxNameLen && fatChildCacheChildI<=childNum) {
		childI=fatChildCacheChildI;
		offset=fatChildCacheOffset;
	}
	for(; offset!=0; offset=fatDirGetNextEntryOffset(fs, dirCluster, offset)) {
		// Read filename
		switch(fatReadDirEntryName(fs, offset, childPath)) {
			case FatReadDirEntryNameResultError:
				// Give up (rather than trying the next entry, which would likely also fail)
				return false;
			break;
			case FatReadDirEntryNameResultSuccess:
				// Continue to rest of logic for this entry
			break;
			case FatReadDirEntryNameResultUnused:
				// Try next entry
				continue;
			break;
			case FatReadDirEntryNameResultEnd:
				// Done
				return false;
			break;
		}

		// Read and check attributes
		uint8_t attributes;
		if (!fatReadDirEntryAttributes(fs, offset, &attributes))
			return false;

		if ((attributes & FatDirEntryAttributesVolumeLabel))
			continue;
		if (strlen(childPath)>maxNameLen)
			continue;

		// Nth child?
		if (childI==childNum) {
			fatChildCacheReadFunctor=fs->readFunctor;
			fatChildCacheUserData=fs->userData;
			fatChildCacheDirCluster=dirCluster;
			fatChildCacheMaxNameLen=maxNameLen;
			fatChildCacheChildI=childI;
			fatChildCacheOffset=offset;
			return true;
		}
		++childI;
	}

	return false;
}

bool fatFileExists(const Fat *fs, KStr path) {
	assert(!kstrIsNull(path));

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPathKStr(fs, path);
	return (dirEntryOffset!=0);
}

uint32_t fatFileGetLen(const Fat *fs, const char *path) {
	assert(path!=NULL);

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPath(fs, path);
	if (dirEntryOffset==0)
		return 0;

	uint32_t len;
	if (!fatReadDirEntrySize(fs, dirEntryOffset, &len))
		return 0;

	return len;
}

uint16_t fatFileRead(const Fat *fs, KStr path, uint32_t readOffset, uint8_t *data, uint16_t len) {
	assert(!kstrIsNull(path));

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPathKStr(fs, path);
	if (dirEntryOffset==0)
		return 0;
	return fatFileAccessFromDirEntryOffset(fs, dirEntryOffset, readOffset, data, len, false);
}

uint16_t fatFileWrite(const Fat *fs, KStr path, uint32_t writeOffset, const uint8_t *data, uint16_t len) {
	assert(!kstrIsNull(path));

	if (fs->writeFunctor==NULL)
		return 0;

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPathKStr(fs, path);
	if (dirEntryOffset==0)
		return 0;

	uint8_t attributes;
	if (!fatReadDirEntryAttributes(fs, dirEntryOffset, &attributes) || (attributes & (FatDirEntryAttributesSubDir|FatDirEntryAttributesVolumeLabel|FatDirEntryAttributesReadOnly)))
		return 0;

	return fatFileAccessFromDirEntryOffset(fs, dirEntryOffset, writeOffset, (uint8_t *)data, len, true); // note: data is not modified when writing
}

bool fatFileResize(const Fat *fs, KStr path, uint32_t newSize) {
	assert(!kstrIsNull(path));

	if (fs->writeFunctor==NULL)
		return false;

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPathKStr(fs, path);
	if (dirEntryOffset==0)
		return false;

	uint8_t attributes;
	if (!fatReadDirEntryAttributes(fs, dirEntryOffset, &attributes) || (attributes & (FatDirEntryAttributesSubDir|FatDirEntryAttributesVolumeLabel|FatDirEntryAttributesReadOnly)))
		return false;

	return fatFileResizeFromDirEntryOffset(fs, dirEntryOffset, newSize);
}

bool fatFileCreate(const Fat *fs, KStr path, uint32_t size) {
	assert(!kstrIsNull(path));

	// Add directory entry
	uint32_t entryOffset;
	uint16_t parentCluster;
	if (!fatCreateEntry(fs, path, FatDirEntryAttributesArchive, &entryOffset, &parentCluster))
		return false;

	// Allocate space if needed
	if (size>0 && !fatFileResizeFromDirEntryOffset(fs, entryOffset, size)) {
		fatWrite8(fs, entryOffset, FatDirEntryNameFirstByteUnusedDeleted);
		return false;
	}

	return true;
}

bool fatDirCreate(const Fat *fs, KStr path) {
	assert(!kstrIsNull(path));

	// Add directory entry
	uint32_t entryOffset;
	uint16_t parentCluster;
	if (!fatCreateEntry(fs, path, FatDirEntryAttributesSubDir, &entryOffset, &parentCluster))
		return false;

	// Allocate and clear a cluster to hold the directory's entries
	uint16_t cluster=fatAllocCluster(fs);
	if (cluster==0) {
		fatWrite8(fs, entryOffset, FatDirEntryNameFirstByteUnusedDeleted);
		return false;
	}
	uint32_t clusterOffset=fatGetOffsetForCluster(fs, cluster);
	if (!fatWriteZeros(fs, clusterOffset, fatGetClusterSize(fs)) || !fatWriteDirEntryFirstCluster(fs, entryOffset, cluster))
		goto error;

	// Add '.' and '..' entries (pointing at this directory and its parent, with 0 meaning the root directory), copying the dates etc from the new entry
	uint8_t entry[32];
	if (fatRead(fs, entryOffset, entry, sizeof(entry))!=sizeof(entry))
		goto error;
	memset(entry, ' ', 11);
	entry[0]='.';
	entry[12]=0; // case flags
	entry[26]=(cluster&0xFF);
	entry[27]=(cluster>>8);
	if (fatWrite(fs, clusterOffset, entry, sizeof(entry))!=sizeof(entry))
		goto error;
	entry[1]='.';
	entry[26]=(parentCluster&0xFF);
	entry[27]=(parentCluster>>8);
	if (fatWrite(fs, clusterOffset+32, entry, sizeof(entry))!=sizeof(entry))
		goto error;

	return true;

	error:
	fatWriteClusterEntry(fs, cluster, FatClusterValueFree);
	fatWrite8(fs, entryOffset, FatDirEntryNameFirstByteUnusedDeleted);
	return false;
}

bool fatFileDelete(const Fat *fs, KStr path) {
	fatLookupCacheInvalidate(); // (directory entries are about to change)

	assert(!kstrIsNull(path));

	if (fs->writeFunctor==NULL)
		return false;

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPathKStr(fs, path);
	if (dirEntryOffset==0)
		return false;

	// Check attributes - directories must be empty
	uint8_t attributes;
	if (!fatReadDirEntryAttributes(fs, dirEntryOffset, &attributes) || (attributes & (FatDirEntryAttributesVolumeLabel|FatDirEntryAttributesReadOnly)))
		return false;
	if ((attributes & FatDirEntryAttributesSubDir) && !fatDirIsEmpty(fs, path))
		return false;

	// Free clusters
	if (!fatTruncateChain(fs, dirEntryOffset, 0))
		return false;

	return fatDeleteEntry(fs, dirEntryOffset);
}

bool fatFileRename(const Fat *fs, KStr oldPath, KStr newPath) {
	assert(!kstrIsNull(oldPath));
	assert(!kstrIsNull(newPath));

	if (fs->writeFunctor==NULL)
		return false;

	// Read old entry
	uint32_t oldEntryOffset=fatGetFileDirEntryOffsetFromPathKStr(fs, oldPath);
	if (oldEntryOffset==0)
		return false;
	uint8_t oldEntry[32];
	if (fatRead(fs, oldEntryOffset, oldEntry, sizeof(oldEntry))!=sizeof(oldEntry) || (oldEntry[11] & (FatDirEntryAttributesVolumeLabel|FatDirEntryAttributesReadOnly)))
		return false;

	// Create new entry, then copy everything but the name and case flags from the old one (attributes, dates, first cluster and size)
	uint32_t newEntryOffset;
	uint16_t parentCluster;
	if (!fatCreateEntry(fs, newPath, oldEntry[11], &newEntryOffset, &parentCluster))
		return false;
	if (fatWrite(fs, newEntryOffset+13, oldEntry+13, sizeof(oldEntry)-13)!=sizeof(oldEntry)-13) {
		fatWrite8(fs, newEntryOffset, FatDirEntryNameFirstByteUnusedDeleted);
		return false;
	}

	// Directories have a '..' entry (the second in their first cluster) pointing at their parent, which may have changed
	if (oldEntry[11] & FatDirEntryAttributesSubDir) {
		uint16_t firstCluster=(((uint16_t)oldEntry[27])<<8)|oldEntry[26];
		if (firstCluster>=2 && firstCluster<=fs->maxCluster)
			fatWrite16(fs, fatGetOffsetForCluster(fs, firstCluster)+32+26, parentCluster);
	}

	// Remove old entry
	return fatDeleteEntry(fs, oldEntryOffset);
}

bool fatGetSpace(const Fat *fs, uint32_t *total, uint32_t *free) {
	uint16_t clusterSize=fatGetClusterSize(fs);
	*total=((uint32_t)(fs->maxCluster-1))*clusterSize;

	// Count free clusters (FAT16 entries are read in small blocks, as each read goes through every layer down to the device)
	uint16_t freeCount=0;
	if (fatGetFatType(fs)==FatTypeFAT16) {
		uint8_t buf[32];
		uint32_t fatOffset=fatGetFatOffset(fs);
		for(uint32_t cluster=2; cluster<=fs->maxCluster; ) {
			uint16_t count=fs->maxCluster+1-cluster;
			if (count>sizeof(buf)/2)
				count=sizeof(buf)/2;
			if (fatRead(fs, fatOffset+cluster*2, buf, count*2)!=count*2u)
				return false;
			for(uint8_t i=0; i<count; ++i)
				freeCount+=(buf[2*i]==0 && buf[2*i+1]==0);
			cluster+=count;
		}
	} else {
		for(uint32_t cluster=2; cluster<=fs->maxCluster; ++cluster) {
			uint32_t next;
			FatClusterType type=fatReadClusterEntry(fs, cluster, &next);
			if (type==FatClusterTypeError)
				return false;
			freeCount+=(type==FatClusterTypeFree);
		}
	}
	*free=((uint32_t)freeCount)*clusterSize;

	return true;
}

bool fatDeleteEntry(const Fat *fs, uint32_t dirEntryOffset) {
	fatLookupCacheInvalidate(); // (directory entries are about to change)

	// Mark any long name entries (which directly precede the entry) as deleted
	uint32_t offset=dirEntryOffset;

	while(!fatDirEntryIsFirstInRegion(fs, offset)) {
		offset-=32;
		uint8_t firstByte, lfnAttributes;
		if (!fatRead8(fs, offset, &firstByte) || !fatReadDirEntryAttributes(fs, offset, &lfnAttributes))
			break;
		if (lfnAttributes!=FatDirEntryAttributesLongName || firstByte==FatDirEntryNameFirstByteUnusedDeleted)
			break;
		if (!fatWrite8(fs, offset, FatDirEntryNameFirstByteUnusedDeleted))
			return false;
	}

	// Mark entry itself as deleted
	return fatWrite8(fs, dirEntryOffset, FatDirEntryNameFirstByteUnusedDeleted);
}

////////////////////////////////////////////////////////////////////////////////
// Private functions
////////////////////////////////////////////////////////////////////////////////

bool fatCreateEntry(const Fat *fs, KStr path, uint8_t attributes, uint32_t *entryOffsetOut, uint16_t *parentCluster) {
	fatLookupCacheInvalidate(); // (directory entries are about to change)

	assert(!kstrIsNull(path));

	if (fs->writeFunctor==NULL)
		return false;

	// Already exists?
	if (fatGetFileDirEntryOffsetFromPathKStr(fs, path)!=0)
		return false;

	// Split path into parent directory and name
	unsigned pathLen=kstrStrlen(path);
	unsigned nameStart=0;
	for(unsigned i=0; i<pathLen; ++i)
		if (kstrGetChar(path, i)=='/')
			nameStart=i+1;
	if (pathLen-nameStart>=FATPATHMAX)
		return false;

	char name[FATPATHMAX];
	for(unsigned i=nameStart; i<=pathLen; ++i)
		name[i-nameStart]=kstrGetChar(path, i);

	uint8_t entry[32];
	memset(entry, 0, sizeof(entry));
	if (!fatMakeShortName(name, entry, &entry[12])) {
		kernelLog(LogTypeWarning, kstrP("fat create: name '%s' is not a valid 8.3 name (long names are not supported for new files)\n"), name);
		return false;
	}

	// Find parent directory (excluding the slash before the name)
	uint16_t dirCluster;
	if (!fatGetDirCluster(fs, path, (nameStart>0 ? nameStart-1 : 0), &dirCluster))
		return false;
	*parentCluster=dirCluster;

	// Look for a free entry in the parent directory
	uint32_t entryOffset=0, lastOffset=0;
	for(uint32_t offset=fatDirGetFirstEntryOffset(fs, dirCluster); offset!=0; offset=fatDirGetNextEntryOffset(fs, dirCluster, offset)) {
		uint8_t firstByte;
		if (!fatRead8(fs, offset, &firstByte))
			return false;
		if (firstByte==FatDirEntryNameFirstByteUnusedFinal || firstByte==FatDirEntryNameFirstByteUnusedDeleted) {
			entryOffset=offset;
			break;
		}
		lastOffset=offset;
	}

	// No free entries? Sub-directories can be extended with another cluster (the root directory is a fixed size)
	if (entryOffset==0) {
		if (dirCluster==0 || lastOffset==0) {
			kernelLog(LogTypeWarning, kstrP("fat create: directory full\n"));
			return false;
		}

		uint16_t newCluster=fatAllocCluster(fs);
		if (newCluster==0)
			return false;
		uint16_t lastCluster=fatGetChainLastCluster(fs, dirCluster);
		if (lastCluster==0 || !fatWriteZeros(fs, fatGetOffsetForCluster(fs, newCluster), fatGetClusterSize(fs)) || !fatWriteClusterEntry(fs, lastCluster, newCluster)) {
			fatWriteClusterEntry(fs, newCluster, FatClusterValueFree);
			return false;
		}
		entryOffset=fatGetOffsetForCluster(fs, newCluster);
	}

	// Write new entry (with no clusters allocated)
	entry[11]=attributes;
	entry[16]=entry[24]=(FatDirEntryDefaultDate&0xFF); // creation and last write dates
	entry[17]=entry[25]=(FatDirEntryDefaultDate>>8);
	entry[18]=(FatDirEntryDefaultDate&0xFF); // last access date
	entry[19]=(FatDirEntryDefaultDate>>8);
	if (fatWrite(fs, entryOffset, entry, sizeof(entry))!=sizeof(entry))
		return false;

	*entryOffsetOut=entryOffset;
	return true;
}

uint32_t fatRead(const Fat *fs, uint32_t addr, uint8_t *data, uint32_t len) {
	return fs->readFunctor(addr, data, len, fs->userData);
}

uint32_t fatWrite(const Fat *fs, uint32_t addr, const uint8_t *data, uint32_t len) {
	if (fs->writeFunctor==NULL)
		return 0;
	return fs->writeFunctor(addr, data, len, fs->userData);
}

bool fatWrite8(const Fat *fs, uint32_t addr, uint8_t value) {
	return (fatWrite(fs, addr, &value, 1)==1);
}

bool fatWrite16(const Fat *fs, uint32_t addr, uint16_t value) {
	// Note: little-endian
	uint8_t data[2]={value&0xFF, value>>8};
	return (fatWrite(fs, addr, data, 2)==2);
}

bool fatWrite32(const Fat *fs, uint32_t addr, uint32_t value) {
	// Note: little-endian
	uint8_t data[4]={value&0xFF, (value>>8)&0xFF, (value>>16)&0xFF, value>>24};
	return (fatWrite(fs, addr, data, 4)==4);
}

bool fatWriteZeros(const Fat *fs, uint32_t addr, uint32_t len) {
	uint8_t zeros[32];
	memset(zeros, 0, sizeof(zeros));
	while(len>0) {
		uint32_t chunk=(len<sizeof(zeros) ? len : sizeof(zeros));
		if (fatWrite(fs, addr, zeros, chunk)!=chunk)
			return false;
		addr+=chunk;
		len-=chunk;
	}
	return true;
}

bool fatRead8(const Fat *fs, uint32_t addr, uint8_t *value) {
	return (fatRead(fs, addr, value, 1)==1);
}

bool fatRead16(const Fat *fs, uint32_t addr, uint16_t *value) {
	// Note: little-endian
	uint8_t lower, upper;
	if (!fatRead8(fs, addr, &lower) || !fatRead8(fs, addr+1, &upper))
		return false;
	*value=(((uint16_t)upper)<<8)|lower;
	return true;
}

bool fatRead32(const Fat *fs, uint32_t addr, uint32_t *value) {
	// Note: little-endian
	uint16_t lower, upper;
	if (!fatRead16(fs, addr, &lower) || !fatRead16(fs, addr+2, &upper))
		return false;
	*value=(((uint32_t)upper)<<16)|lower;
	return true;
}

bool fatReadBpbBytsPerSec(const Fat *fs, uint16_t *value) {
	return fatRead16(fs, 11, value);
}

bool fatReadBpbRootEntCnt(const Fat *fs, uint16_t *value) {
	return fatRead16(fs, 17, value);
}

bool fatReadBpbFatSz16(const Fat *fs, uint16_t *value) {
	return fatRead16(fs, 22, value);
}

bool fatReadBpbFatSz32(const Fat *fs, uint32_t *value) {
	return fatRead32(fs, 36, value);
}

bool fatReadBpbFatSz(const Fat *fs, uint32_t *value) {
	uint16_t value16;
	if (!fatReadBpbFatSz16(fs, &value16))
		return false;
	if (value16>0) {
		*value=value16;
		return true;
	}
	if (!fatReadBpbFatSz32(fs, value))
		return false;
	return (*value>0);
}

bool fatReadBpbTotSec16(const Fat *fs, uint16_t *value) {
	return fatRead16(fs, 19, value);
}

bool fatReadBpbTotSec32(const Fat *fs, uint32_t *value) {
	return fatRead32(fs, 32, value);
}

bool fatReadBpbTotSec(const Fat *fs, uint32_t *value) {
	uint16_t value16;
	if (!fatReadBpbTotSec16(fs, &value16))
		return false;
	if (value16>0) {
		*value=value16;
		return true;
	}
	if (!fatReadBpbTotSec32(fs, value))
		return false;
	return (*value>0);
}

bool fatReadBpbResvdSecCnt(const Fat *fs, uint16_t *value) {
	return fatRead16(fs, 14, value);
}

bool fatReadBpbNumFats(const Fat *fs, uint8_t *value) {
	return fatRead8(fs, 16, value);
}

bool fatReadBpbSecPerClus(const Fat *fs, uint8_t *value) {
	return fatRead8(fs, 13, value);
}

uint16_t fatGetBytesPerSector(const Fat *fs) {
	return fs->bytesPerSector;
}

FatType fatGetFatType(const Fat *fs) {
	return fs->type;
}

uint16_t fatGetFatSector(const Fat *fs) {
	return fs->fatSector;
}

uint32_t fatGetFatOffset(const Fat *fs) {
	return ((uint32_t)fatGetFatSector(fs))*fatGetBytesPerSector(fs);
}

uint16_t fatGetRootDirSector(const Fat *fs) {
	return fs->rootDirSector;
}

uint32_t fatGetRootDirOffset(const Fat *fs) {
	return ((uint32_t)fatGetRootDirSector(fs))*fatGetBytesPerSector(fs);
}

uint16_t fatGetFirstDataSector(const Fat *fs) {
	return fs->firstDataSector;
}

uint8_t fatGetSectorsPerCluster(const Fat *fs) {
	return fs->sectorsPerCluster;
}

uint32_t fatGetFirstSectorForCluster(const Fat *fs, uint16_t cluster) {
	return (((uint32_t)(cluster-2))*fatGetSectorsPerCluster(fs))+fatGetFirstDataSector(fs);
}

uint32_t fatGetOffsetForCluster(const Fat *fs, uint16_t cluster) {
	return fatGetFirstSectorForCluster(fs, cluster)*fatGetBytesPerSector(fs);
}

uint16_t fatGetClusterSize(const Fat *fs) {
	return fatGetSectorsPerCluster(fs)*fatGetBytesPerSector(fs);
}

FatClusterType fatReadClusterEntry(const Fat *fs, uint16_t cluster, uint32_t *value) {
	uint32_t fatOffset=fatGetFatOffset(fs);

	switch(fatGetFatType(fs)) {
		case FatTypeFAT12: {
			// Read value from disk - entries are 12 bits, packed so that each pair of entries shares 3 bytes
			uint16_t entry;
			if (!fatRead16(fs, fatOffset+cluster+cluster/2, &entry))
				return FatClusterTypeError;
			if (cluster & 1)
				entry>>=4;
			else
				entry&=0x0FFFu;

			// Determine cluster type
			if (entry==0x000u)
				return FatClusterTypeFree;
			else if (entry>=0x002u && entry<=0xFF6u) {
				*value=entry;
				return FatClusterTypeData;
			} else if (entry>=0xFF8u)
				return FatClusterTypeEndOfChain;
			else
				return FatClusterTypeReserved;
		} break;
		case FatTypeFAT16: {
			// Read value from disk
			uint16_t entry;
			if (!fatRead16(fs, fatOffset+((uint32_t)cluster)*2, &entry))
				return FatClusterTypeError;

			// Determine cluster type
			if (entry==0x0000u)
				return FatClusterTypeFree;
			else if (entry>=0x0002u && entry<=0xFFF6u) {
				*value=entry;
				return FatClusterTypeData;
			} else if (entry>=0xFFF8u)
				return FatClusterTypeEndOfChain;
			else
				return FatClusterTypeReserved;
		} break;
		case FatTypeFAT32: {
			// Read value from disk
			uint32_t entry;
			if (!fatRead32(fs, fatOffset+((uint32_t)cluster)*4, &entry))
				return FatClusterTypeError;

			// Mask off top 4 reserved bits
			entry&=0x0FFFFFFFlu;

			// Determine cluster type
			if (entry==0x00000000lu)
				return FatClusterTypeFree;
			else if (entry>=0x00000002lu && entry<=0x0FFFFFF6lu) {
				*value=entry;
				return FatClusterTypeData;
			} else if (entry>=0x0FFFFFF8lu)
				return FatClusterTypeEndOfChain;
			else
				return FatClusterTypeReserved;
		} break;
		case FatTypeExFAT:
			// Unsupported
			return FatClusterTypeError;
		break;
	}

	return FatClusterTypeError;
}

bool fatWriteClusterEntry(const Fat *fs, uint16_t cluster, uint16_t value) {
	if (cluster<2 || cluster>fs->maxCluster)
		return false;

	// Update every copy of the FAT
	for(uint8_t i=0; i<fs->numFats; ++i) {
		uint32_t fatOffset=fatGetFatOffset(fs)+((uint32_t)i)*fs->fatSizeSectors*fatGetBytesPerSector(fs);
		switch(fatGetFatType(fs)) {
			case FatTypeFAT12: {
				// Entries are 12 bits, packed so that each pair of entries shares 3 bytes
				uint32_t addr=fatOffset+cluster+cluster/2;
				uint16_t entry;
				if (!fatRead16(fs, addr, &entry))
					return false;
				if (cluster & 1)
					entry=(entry&0x000Fu)|((value&0x0FFFu)<<4);
				else
					entry=(entry&0xF000u)|(value&0x0FFFu);
				if (!fatWrite16(fs, addr, entry))
					return false;
			} break;
			case FatTypeFAT16:
				if (!fatWrite16(fs, fatOffset+((uint32_t)cluster)*2, value))
					return false;
			break;
			case FatTypeFAT32:
			case FatTypeExFAT:
				// Unsupported
				return false;
			break;
		}
	}

	return true;
}

uint16_t fatAllocCluster(const Fat *fs) {
	for(uint32_t cluster=2; cluster<=fs->maxCluster; ++cluster) {
		uint32_t next;
		FatClusterType type=fatReadClusterEntry(fs, cluster, &next);
		if (type==FatClusterTypeError)
			return 0;
		if (type==FatClusterTypeFree)
			return (fatWriteClusterEntry(fs, cluster, FatClusterValueEndOfChain) ? cluster : 0);
	}

	kernelLog(LogTypeWarning, kstrP("fatAllocCluster: volume full\n"));
	return 0;
}

bool fatWriteDirEntryFirstCluster(const Fat *fs, uint32_t dirEntryOffset, uint16_t cluster) {
	// Note: upper 16 bits (offset 20) are only used by FAT32 and should be 0 otherwise
	return fatWrite16(fs, dirEntryOffset+26, cluster) && fatWrite16(fs, dirEntryOffset+20, 0);
}

uint32_t fatGetChainLength(const Fat *fs, uint16_t firstCluster) {
	uint32_t count=0;
	uint32_t cluster=firstCluster;
	while(cluster>=2 && cluster<=fs->maxCluster && count<=fs->maxCluster) { // count check protects against loops in corrupt chains
		++count;
		uint32_t next;
		if (fatReadClusterEntry(fs, cluster, &next)!=FatClusterTypeData)
			break;
		cluster=next;
	}
	return count;
}

uint16_t fatGetChainLastCluster(const Fat *fs, uint16_t firstCluster) {
	uint32_t cluster=firstCluster;
	for(uint32_t count=0; cluster>=2 && cluster<=fs->maxCluster && count<=fs->maxCluster; ++count) {
		uint32_t next;
		FatClusterType type=fatReadClusterEntry(fs, cluster, &next);
		if (type==FatClusterTypeEndOfChain)
			return cluster;
		if (type!=FatClusterTypeData)
			return 0;
		cluster=next;
	}
	return 0;
}

bool fatTruncateChain(const Fat *fs, uint32_t dirEntryOffset, uint32_t keepCount) {
	uint32_t cluster;
	if (!fatReadDirEntryFirstCluster(fs, dirEntryOffset, &cluster))
		return false;

	if (keepCount==0) {
		// Remove whole chain from entry
		if (!fatWriteDirEntryFirstCluster(fs, dirEntryOffset, 0))
			return false;
	} else {
		// Walk to last cluster to keep
		for(uint32_t i=1; i<keepCount; ++i) {
			uint32_t next;
			if (fatReadClusterEntry(fs, cluster, &next)!=FatClusterTypeData)
				return true; // chain is already short enough
			cluster=next;
		}

		// Mark it as the new end of the chain
		uint32_t next;
		FatClusterType type=fatReadClusterEntry(fs, cluster, &next);
		if (type!=FatClusterTypeData)
			return (type==FatClusterTypeEndOfChain);
		if (!fatWriteClusterEntry(fs, cluster, FatClusterValueEndOfChain))
			return false;
		cluster=next;
	}

	// Free the rest of the chain
	for(uint32_t count=0; cluster>=2 && cluster<=fs->maxCluster && count<=fs->maxCluster; ++count) {
		uint32_t next;
		FatClusterType type=fatReadClusterEntry(fs, cluster, &next);
		if (type!=FatClusterTypeData && type!=FatClusterTypeEndOfChain)
			break;
		if (!fatWriteClusterEntry(fs, cluster, FatClusterValueFree))
			return false;
		if (type!=FatClusterTypeData)
			break;
		cluster=next;
	}

	return true;
}

uint32_t fatDirGetFirstEntryOffset(const Fat *fs, uint16_t dirCluster) {
	return (dirCluster==0 ? fatGetRootDirOffset(fs) : fatGetOffsetForCluster(fs, dirCluster));
}

uint32_t fatDirGetNextEntryOffset(const Fat *fs, uint16_t dirCluster, uint32_t offset) {
	offset+=32;

	// Root directory (FAT12/16) is a fixed size region
	if (dirCluster==0)
		return (offset<fatGetRootDirOffset(fs)+((uint32_t)fs->rootEntCnt)*32 ? offset : 0);

	// Sub-directory - is the next entry still within the same cluster?
	uint16_t clusterSize=fatGetClusterSize(fs);
	uint32_t dataOffset=((uint32_t)fatGetFirstDataSector(fs))*fatGetBytesPerSector(fs);
	if (clusterSize==0 || offset<dataOffset+32)
		return 0;
	if ((offset-dataOffset)%clusterSize!=0)
		return offset;

	// Otherwise follow the chain to the next cluster
	uint16_t cluster=(offset-32-dataOffset)/clusterSize+2;
	uint32_t next;
	if (fatReadClusterEntry(fs, cluster, &next)!=FatClusterTypeData || next==cluster)
		return 0;
	return fatGetOffsetForCluster(fs, next);
}

bool fatDirEntryIsFirstInRegion(const Fat *fs, uint32_t offset) {
	if (offset<=fatGetRootDirOffset(fs))
		return true;
	uint32_t dataOffset=((uint32_t)fatGetFirstDataSector(fs))*fatGetBytesPerSector(fs);
	if (offset<dataOffset)
		return false; // within root directory
	uint16_t clusterSize=fatGetClusterSize(fs);
	return (clusterSize==0 || (offset-dataOffset)%clusterSize==0);
}

bool fatGetDirCluster(const Fat *fs, KStr path, unsigned pathLen, uint16_t *dirCluster) {
	// Root directory?
	if (pathLen==0) {
		*dirCluster=0;
		return true;
	}

	// Find entry for directory (using a temporary copy of the path as it may be followed by more components)
	char dirPath[FATPATHMAX];
	if (pathLen>=FATPATHMAX)
		return false;
	for(unsigned i=0; i<pathLen; ++i)
		dirPath[i]=kstrGetChar(path, i);
	dirPath[pathLen]='\0';

	uint32_t dirEntryOffset=fatGetFileDirEntryOffsetFromPath(fs, dirPath);
	if (dirEntryOffset==0)
		return false;

	// Ensure this entry represents a directory which isn't marked as a 'volume label'
	uint8_t attributes;
	if (!fatReadDirEntryAttributes(fs, dirEntryOffset, &attributes) || (attributes & FatDirEntryAttributesVolumeLabel) || !(attributes & FatDirEntryAttributesSubDir))
		return false;

	// Read location of first data cluster associated with this entry
	uint32_t firstCluster;
	if (!fatReadDirEntryFirstCluster(fs, dirEntryOffset, &firstCluster) || firstCluster<2 || firstCluster>fs->maxCluster)
		return false;

	*dirCluster=firstCluster;
	return true;
}

unsigned fatNameMatchesPath(const char *name, KStr path, unsigned pathOffset) {
	unsigned i;
	for(i=0; name[i]!='\0'; ++i)
		if (tolower((unsigned char)kstrGetChar(path, pathOffset+i))!=tolower((unsigned char)name[i]))
			return 0;
	char c=kstrGetChar(path, pathOffset+i);
	return ((c=='\0' || c=='/') ? i : 0);
}

bool fatIsShortNameChar(char c) {
	if (isalnum((unsigned char)c))
		return true;
	switch(c) {
		case '!': case '#': case '$': case '%': case '&': case '\'': case '(': case ')':
		case '-': case '@': case '^': case '_': case '`': case '{': case '}': case '~':
			return true;
	}
	return false;
}

bool fatMakeShortName(const char *name, uint8_t shortName[11], uint8_t *caseFlags) {
	memset(shortName, ' ', 11);
	*caseFlags=0;

	if (name[0]=='\0' || name[0]=='.')
		return false;

	// Copy base name then extension, uppercasing, and noting whether each part is all lowercase
	bool isExt=false;
	unsigned partLen=0;
	bool hasLower[2]={false, false}, hasUpper[2]={false, false};
	for(const char *c=name; *c!='\0'; ++c) {
		if (*c=='.') {
			if (isExt)
				return false; // only one dot allowed
			isExt=true;
			partLen=0;
			continue;
		}

		// Check character is allowed
		if (!fatIsShortNameChar(*c))
			return false;

		// Too long?
		if (partLen>=(isExt ? 3 : 8))
			return false;

		hasLower[isExt]|=(islower((unsigned char)*c)!=0);
		hasUpper[isExt]|=(isupper((unsigned char)*c)!=0);
		shortName[(isExt ? 8 : 0)+partLen]=toupper((unsigned char)*c);
		++partLen;
	}
	if (isExt && partLen==0)
		return false; // trailing dot

	// Mixed case cannot be represented without a long name, so we store such names as uppercase
	if (hasLower[0] && !hasUpper[0])
		*caseFlags|=FatDirEntryCaseLowerBase;
	if (hasLower[1] && !hasUpper[1])
		*caseFlags|=FatDirEntryCaseLowerExt;

	// 0xE5 is used to mark deleted entries so must be escaped
	if (shortName[0]==0xE5)
		shortName[0]=FatDirEntryNameFirstByteEscape0xE5;

	return true;
}

bool fatReadDirEntryAttributes(const Fat *fs, uint32_t dirEntryOffset, uint8_t *attributes) {
	return fatRead8(fs, dirEntryOffset+11, attributes);
}

bool fatReadDirEntrySize(const Fat *fs, uint32_t dirEntryOffset, uint32_t *size) {
	return fatRead32(fs, dirEntryOffset+28, size);
}

bool fatReadDirEntryFirstCluster(const Fat *fs, uint32_t dirEntryOffset, uint32_t *cluster) {
	switch(fatGetFatType(fs)) {
		case FatTypeFAT12:
		case FatTypeFAT16: {
			uint16_t clusterLower;
			bool result=fatRead16(fs, dirEntryOffset+26, &clusterLower);
			*cluster=clusterLower;
			return result;
		} break;
		case FatTypeFAT32: {
			uint16_t clusterLower, clusterUpper;
			if (!fatRead16(fs, dirEntryOffset+26, &clusterLower) || !fatRead16(fs, dirEntryOffset+20, &clusterUpper))
				return false;
			*cluster=clusterLower|(((uint32_t)clusterUpper)<<16);
			return true;
		} break;
		case FatTypeExFAT:
			// Unsupported
			return false;
		break;
	}

	return false;
}

FatReadDirEntryNameResult fatReadDirEntryName(const Fat *fs, uint32_t dirEntryOffset, char name[FATPATHMAX]) {
	// Read name (and case flags in byte 12)
	if (fatRead(fs, dirEntryOffset+0, (uint8_t *)name, 13)!=13)
		return FatReadDirEntryNameResultError;
	uint8_t caseFlags=name[12];

	// Check for special first byte
	if (((uint8_t)name[0])==FatDirEntryNameFirstByteUnusedFinal)
		return FatReadDirEntryNameResultEnd;
	if (((uint8_t)name[0])==FatDirEntryNameFirstByteDotEntry || ((uint8_t)name[0])==FatDirEntryNameFirstByteUnusedDeleted)
		return FatReadDirEntryNameResultUnused;
	if (((uint8_t)name[0])==FatDirEntryNameFirstByteEscape0xE5)
		name[0]=0xE5;

	// VFAT long name? (in which case the short name is usually of the form 'NAME~1')
	// If the preceding entry turns out not to be part of a long name we fall back on the short name.
	bool maybeLongName=false;
	for(uint8_t i=1; i<7; ++i)
		if (name[i]=='~' && isdigit((unsigned char)name[i+1]))
			maybeLongName=true;
	if (maybeLongName && !fatDirEntryIsFirstInRegion(fs, dirEntryOffset)) {
		uint8_t prevAttributes;
		if (!fatReadDirEntryAttributes(fs, dirEntryOffset-32, &prevAttributes))
			return FatReadDirEntryNameResultError;
		maybeLongName=(prevAttributes==FatDirEntryAttributesLongName);
	} else
		maybeLongName=false;
	if (maybeLongName) {
		char shortName[13];
		memcpy(shortName, name, 13);
		// Loop backwards over preceeding dir entries to accumulate the name
		uint8_t nameIndex=0;
		while(1) {
			// Ready 'phony' dir entry preceeding the last
			dirEntryOffset-=32;
			uint8_t buffer[32];
			if (fatRead(fs, dirEntryOffset, buffer, 32)!=32)
				return FatReadDirEntryNameResultError;

			// Ensure attributes, type and first cluster fields are what we expect (otherwise fall back on the short name)
			if (buffer[11]!=FatDirEntryAttributesLongName || buffer[12]!=0 || buffer[26]!=0 || buffer[27]!=0) {
				memcpy(name, shortName, 13);
				break;
			}

			// Read UCS2 characters and store into name as ASCII
			for(uint8_t i=0; i<10; i+=2) {
				if (nameIndex+1>=FATPATHMAX)
					break;
				name[nameIndex]=buffer[1+i];
				if (buffer[1+i+1]!=0)
					name[nameIndex]='?';
				else if (name[nameIndex]=='\0')
					return FatReadDirEntryNameResultSuccess;
				++nameIndex;
			}
			for(uint8_t i=0; i<12; i+=2) {
				if (nameIndex+1>=FATPATHMAX)
					break;
				name[nameIndex]=buffer[14+i];
				if (buffer[14+i+1]!=0)
					name[nameIndex]='?';
				else if (name[nameIndex]=='\0')
					return FatReadDirEntryNameResultSuccess;
				++nameIndex;
			}
			for(uint8_t i=0; i<4; i+=2) {
				if (nameIndex+1>=FATPATHMAX)
					break;
				name[nameIndex]=buffer[28+i];
				if (buffer[28+i+1]!=0)
					name[nameIndex]='?';
				else if (name[nameIndex]=='\0')
					return FatReadDirEntryNameResultSuccess;
				++nameIndex;
			}

			// Last entry which is part of the long name?
			if ((buffer[0] & 0x40)) {
				name[nameIndex]='\0'; // might not be needed but better safe than sorry
				return FatReadDirEntryNameResultSuccess;
			}

			// Cannot go back any further?
			if (fatDirEntryIsFirstInRegion(fs, dirEntryOffset)) {
				memcpy(name, shortName, 13);
				break;
			}
		}
	}

	// Apply case flags
	for(uint8_t i=0; i<11; ++i)
		if (caseFlags & (i<8 ? FatDirEntryCaseLowerBase : FatDirEntryCaseLowerExt))
			name[i]=tolower((unsigned char)name[i]);

	// Standard 8.3 filename - remove padding and add dot if needed
	uint8_t p1End;
	for (p1End=7; p1End>0; --p1End) {
		// strip padding from name part
		if (name[p1End]!=' ')
			break;
		name[p1End]='\0';
	}

	if (name[8]==' ') {
		// no extension - return now
		name[8]='\0';
		return FatReadDirEntryNameResultSuccess;
	}

	if (name[9]==' ') name[9]='\0'; // truncate extension if it has been padded
	if (name[10]==' ') name[10]='\0';

	name[11]=name[10]; // shift extension to preserve it and make space for the dot in the case where the name uses all 8 bytes
	name[10]=name[9];
	name[9]=name[8];

	name[++p1End]='.'; // concatenate two parts with a dot between
	name[++p1End]=name[9];
	name[++p1End]=name[10];
	name[++p1End]=name[11];
	name[++p1End]='\0';

	return FatReadDirEntryNameResultSuccess;
}

uint32_t fatGetFileDirEntryOffsetFromPath(const Fat *fs, const char *path) {
	assert(path!=NULL);

	return fatGetFileDirEntryOffsetFromPathKStr(fs, kstrS((char *)path));
}

// The last path looked up, as walking the directories again for every small read of a file is slow (e.g. on an SD card)
// (keyed on the volume and a hash of the path - see fatLookupCacheInvalidate)
FatReadFunctor *fatLookupCacheReadFunctor;
void *fatLookupCacheUserData;
uint32_t fatLookupCacheHash;
uint32_t fatLookupCacheOffset=0; // 0 if cache is empty

void fatLookupCacheInvalidate(void) {
	fatLookupCacheOffset=0;
	fatChildCacheOffset=0;
}

uint32_t fatGetFileDirEntryOffsetFromPathKStr(const Fat *fs, KStr path) {
	assert(!kstrIsNull(path));

	// Hash path (FNV-1a, also mixing in its length) and check cache
	uint32_t hash=2166136261u;
	size_t len;
	for(len=0; ; ++len) {
		char c=kstrGetChar(path, len);
		if (c=='\0')
			break;
		hash=(hash^(uint8_t)c)*16777619u;
	}
	hash^=len;
	if (fatLookupCacheOffset!=0 && fatLookupCacheHash==hash && fatLookupCacheReadFunctor==fs->readFunctor && fatLookupCacheUserData==fs->userData)
		return fatLookupCacheOffset;

	uint32_t result=fatGetFileDirEntryOffsetFromPathKStrUncached(fs, path);
	if (result!=0) {
		fatLookupCacheReadFunctor=fs->readFunctor;
		fatLookupCacheUserData=fs->userData;
		fatLookupCacheHash=hash;
		fatLookupCacheOffset=result;
	}
	return result;
}

uint32_t fatGetFileDirEntryOffsetFromPathKStrUncached(const Fat *fs, KStr path) {
	assert(!kstrIsNull(path));

	// Walk down the path one component at a time, starting in the root directory
	uint16_t dirCluster=0;
	unsigned pathOffset=0;
	while(1) {
		// Loop over entries in this directory looking for the next component
		uint32_t offset;
		unsigned matchLen=0;
		uint8_t attributes=0;
		for(offset=fatDirGetFirstEntryOffset(fs, dirCluster); offset!=0; offset=fatDirGetNextEntryOffset(fs, dirCluster, offset)) {
			// Read filename
			char fileName[FATPATHMAX];
			switch(fatReadDirEntryName(fs, offset, fileName)) {
				case FatReadDirEntryNameResultError:
				case FatReadDirEntryNameResultEnd:
					return 0;
				break;
				case FatReadDirEntryNameResultSuccess:
				break;
				case FatReadDirEntryNameResultUnused:
					continue;
				break;
			}

			// Read and check attributes
			if (!fatReadDirEntryAttributes(fs, offset, &attributes))
				return 0;
			if ((attributes & FatDirEntryAttributesVolumeLabel))
				continue;

			// Match? (FAT names are case-insensitive)
			matchLen=fatNameMatchesPath(fileName, path, pathOffset);
			if (matchLen>0)
				break;
		}
		if (offset==0)
			return 0; // not found

		// End of path?
		pathOffset+=matchLen;
		if (kstrGetChar(path, pathOffset)=='\0')
			return offset;

		// Otherwise this must be a directory which we descend into
		uint32_t subDirCluster;
		if (!(attributes & FatDirEntryAttributesSubDir) || !fatReadDirEntryFirstCluster(fs, offset, &subDirCluster) || subDirCluster<2 || subDirCluster>fs->maxCluster)
			return 0;
		dirCluster=subDirCluster;
		++pathOffset; // skip slash
	}
}

uint16_t fatFileAccessFromDirEntryOffset(const Fat *fs, uint32_t dirEntryOffset, uint32_t readOffset, uint8_t *data, uint16_t len, bool write) {
	// Grab first cluster info
	uint32_t cluster, fileSize;
	if (!fatReadDirEntryFirstCluster(fs, dirEntryOffset, &cluster) || !fatReadDirEntrySize(fs, dirEntryOffset, &fileSize))
		return 0;

	uint16_t clusterSize=fatGetClusterSize(fs);
	if (clusterSize==0) // corrupt volume - would otherwise loop forever below
		return 0;

	if (readOffset>=fileSize)
		return 0;
	if (len>fileSize-readOffset)
		len=fileSize-readOffset;

	// Loop over clusters
	uint16_t totalReadCount=0;
	while(1) {
		// Grab cluster info
		uint32_t nextCluster;
		FatClusterType clusterType=fatReadClusterEntry(fs, cluster, &nextCluster);

		switch(clusterType) {
			case FatClusterTypeError:
			case FatClusterTypeFree:
			case FatClusterTypeReserved:
				// These shouldn't be in a file chain
				kernelLog(LogTypeWarning, kstrP("fatFileAccess: unexpected cluster type %u in chain (dirEntryOffset=%"PRIu32", cluster=%"PRIu32")\n"), clusterType, dirEntryOffset, cluster);
				return totalReadCount;
			break;
			case FatClusterTypeData:
			case FatClusterTypeEndOfChain:
				// These are the two expected types - proceed
			break;
		}

		// If readOffset less than the cluster size then we the data we are interested in is in this cluster
		if (readOffset<clusterSize) {
			// Loop over reading data in this cluster
			uint32_t clusterBaseOffset=fatGetOffsetForCluster(fs, cluster);
			uint16_t clusterLoopOffset=readOffset; // if readOffset>0 then we will seek to correct place
			while(clusterLoopOffset<clusterSize) {
				uint16_t readTarget=MIN(len-totalReadCount, clusterSize-clusterLoopOffset);
				uint16_t readCount=(write ? fatWrite(fs, clusterBaseOffset+clusterLoopOffset, data+totalReadCount, readTarget) : fatRead(fs, clusterBaseOffset+clusterLoopOffset, data+totalReadCount, readTarget));

				totalReadCount+=readCount;
				if (readCount<readTarget || totalReadCount>=len)
					return totalReadCount;

				clusterLoopOffset+=readCount;
			}
			readOffset=0; // any following clusters are accessed from their start
		} else
			readOffset-=clusterSize; // we are not interested in this cluster but update readOffset for next iteration

		// End of cluster chain?
		if (clusterType==FatClusterTypeEndOfChain)
			break;

		// Advance to next cluster in chain
		assert(clusterType==FatClusterTypeData);
		cluster=nextCluster;
	}

	return totalReadCount;
}

bool fatFileResizeFromDirEntryOffset(const Fat *fs, uint32_t dirEntryOffset, uint32_t newSize) {
	uint32_t firstCluster, oldSize;
	if (!fatReadDirEntryFirstCluster(fs, dirEntryOffset, &firstCluster) || !fatReadDirEntrySize(fs, dirEntryOffset, &oldSize))
		return false;

	uint16_t clusterSize=fatGetClusterSize(fs);
	if (clusterSize==0)
		return false;

	// Compute number of clusters needed and compare to existing chain
	uint32_t oldCount=fatGetChainLength(fs, firstCluster);
	uint32_t newCount=newSize/clusterSize+(newSize%clusterSize!=0 ? 1 : 0);

	if (newCount>oldCount) {
		// Extend chain one cluster at a time
		uint16_t lastCluster=fatGetChainLastCluster(fs, firstCluster);
		if (oldCount>0 && lastCluster==0)
			return false;
		for(uint32_t i=oldCount; i<newCount; ++i) {
			uint16_t newCluster=fatAllocCluster(fs);
			bool linked=(newCluster!=0 && (lastCluster==0 ? fatWriteDirEntryFirstCluster(fs, dirEntryOffset, newCluster) : fatWriteClusterEntry(fs, lastCluster, newCluster)));
			if (!linked) {
				// Undo any allocations made so far
				if (newCluster!=0)
					fatWriteClusterEntry(fs, newCluster, FatClusterValueFree);
				fatTruncateChain(fs, dirEntryOffset, oldCount);
				return false;
			}
			lastCluster=newCluster;
		}
	} else if (newCount<oldCount) {
		if (!fatTruncateChain(fs, dirEntryOffset, newCount))
			return false;
	}

	// Update size
	if (!fatWrite32(fs, dirEntryOffset+28, newSize))
		return false;

	// Zero any new space
	for(uint32_t offset=oldSize; offset<newSize; ) {
		uint8_t zeros[32];
		memset(zeros, 0, sizeof(zeros));
		uint16_t chunk=(newSize-offset<sizeof(zeros) ? newSize-offset : sizeof(zeros));
		if (fatFileAccessFromDirEntryOffset(fs, dirEntryOffset, offset, zeros, chunk, true)!=chunk)
			return false;
		offset+=chunk;
	}

	return true;
}
