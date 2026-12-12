#include <assert.h>
#include <inttypes.h>

#include "kernel.h"
#include "ktime.h"
#include "log.h"
#include "pins.h"
#include "spi.h"
#include "winc.h"

// SPI commands (each followed by an address, and for some data, then optionally a CRC7 byte)
#define WincCmdInternalWrite 0xC3 // 'clockless' register write, used for low addresses
#define WincCmdInternalRead 0xC4 // 'clockless' register read, used for low addresses
#define WincCmdReset 0xCF
#define WincCmdSingleWrite 0xC9 // write a 32 bit register
#define WincCmdSingleRead 0xCA // read a 32 bit register

#define WincResponseRetries 10

// Registers
#define WincRegChipId 0x1000
#define WincRegRfRevisionId 0x13F4
#define WincRegSpiProtocolConfig 0xE824 // bits 2-3 enable CRC checking, bits 4-6 set the data packet size

#define WincSpiClockSpeed SpiClockSpeedDiv4 // 4mhz with a 16mhz clock (the module supports up to 48mhz)

////////////////////////////////////////////////////////////////////////////////
// Private prototypes
////////////////////////////////////////////////////////////////////////////////

uint8_t wincCrc7(uint8_t crc, const uint8_t *data, uint8_t len); // CRC7 (polynomial x^7+x^3+1) as used by the module, start with crc=0x7F

// These must be called with the SPI bus lock held (see wincBegin)
bool wincBegin(const Winc *winc); // grabs SPI lock, sets clock speed and selects the module
void wincEnd(const Winc *winc); // deselects the module and releases the SPI lock
bool wincSendCommand(const Winc *winc, uint8_t cmd, uint32_t addr, uint32_t value, bool clockless);
bool wincReadCommandResponse(uint8_t cmd);
bool wincReadData(const Winc *winc, uint8_t *data, uint8_t len, bool clockless);

bool wincReadReg(Winc *winc, uint32_t addr, uint32_t *value);
bool wincWriteReg(Winc *winc, uint32_t addr, uint32_t value);
bool wincReadRegRaw(Winc *winc, uint32_t addr, uint32_t *value); // as wincReadReg but without retrying/resetting
bool wincWriteRegRaw(Winc *winc, uint32_t addr, uint32_t value);
void wincSpiReset(Winc *winc); // sends the SPI protocol reset command (used after a failed command, before retrying)

////////////////////////////////////////////////////////////////////////////////
// Public functions
////////////////////////////////////////////////////////////////////////////////

bool wincInit(Winc *winc, uint8_t slaveSelectPin, uint8_t resetPin, uint8_t enablePin) {
	assert(winc!=NULL);

	winc->slaveSelectPin=slaveSelectPin;
	winc->resetPin=resetPin;
	winc->enablePin=enablePin;
	winc->crcOff=0;
	winc->chipId=WincChipIdNone;

	// Reset module: deselect, hold in reset while enabling, then release reset
	pinWrite(slaveSelectPin, true);
	pinWrite(resetPin, false);
	pinWrite(enablePin, true);
	ktimeDelayMs(100);
	pinWrite(resetPin, true);
	ktimeDelayMs(100);

	// The SPI protocol starts with CRCs on, but if the module was not actually reset (e.g. the reset pin is not connected) they may already be off
	uint32_t config;
	if (!wincReadReg(winc, WincRegSpiProtocolConfig, &config)) {
		winc->crcOff=1;
		if (!wincReadReg(winc, WincRegSpiProtocolConfig, &config)) {
			kernelLog(LogTypeWarning, kstrP("winc: could not read SPI protocol config (check wiring and power)\n"));
			return false;
		}
	}

	// Turn CRCs off (as the original driver does - this makes every transfer shorter), and set the data packet size to 8kb
	if (!winc->crcOff) {
		config&=~(uint32_t)0x7C;
		config|=(uint32_t)0x50;
		if (!wincWriteReg(winc, WincRegSpiProtocolConfig, config)) {
			kernelLog(LogTypeWarning, kstrP("winc: could not write SPI protocol config\n"));
			return false;
		}
		winc->crcOff=1;
	}

	// Read chip id and RF revision
	uint32_t chipId, rfRevision;
	if (!wincReadReg(winc, WincRegChipId, &chipId) || !wincReadReg(winc, WincRegRfRevisionId, &rfRevision)) {
		kernelLog(LogTypeWarning, kstrP("winc: could not read chip id\n"));
		return false;
	}
	if (chipId==WincChipIdNone || chipId==0xFFFFFFFFu) {
		kernelLog(LogTypeWarning, kstrP("winc: bad chip id %08"PRIx32"\n"), chipId);
		return false;
	}
	winc->chipId=chipId;

	kernelLog(LogTypeInfo, kstrP("winc: found chip id %06"PRIx32" (rf revision %"PRIu32")\n"), chipId, rfRevision);

	return true;
}

void wincQuit(Winc *winc) {
	assert(winc!=NULL);

	pinWrite(winc->slaveSelectPin, true);
	pinWrite(winc->resetPin, false);
	pinWrite(winc->enablePin, false);
	winc->chipId=WincChipIdNone;
}

uint32_t wincGetChipId(const Winc *winc) {
	assert(winc!=NULL);
	return winc->chipId;
}

////////////////////////////////////////////////////////////////////////////////
// Private functions
////////////////////////////////////////////////////////////////////////////////

uint8_t wincCrc7(uint8_t crc, const uint8_t *data, uint8_t len) {
	while(len--) {
		uint8_t d=(crc<<1)^*data++;
		crc=0;
		for(uint8_t i=0; i<8; ++i) {
			uint8_t feedback=((d>>7)^(crc>>6))&1;
			d<<=1;
			crc=(crc<<1)&0x7F;
			if (feedback)
				crc^=0x09;
		}
	}
	return crc;
}

bool wincBegin(const Winc *winc) {
	if (!kernelSpiGrabLockNoSlaveSelect())
		return false;
	spiSetClockSpeed(WincSpiClockSpeed);
	pinWrite(winc->slaveSelectPin, false);
	return true;
}

void wincEnd(const Winc *winc) {
	pinWrite(winc->slaveSelectPin, true);
	kernelSpiReleaseLock();
}

bool wincSendCommand(const Winc *winc, uint8_t cmd, uint32_t addr, uint32_t value, bool clockless) {
	uint8_t buf[9];
	uint8_t len;

	buf[0]=cmd;
	switch(cmd) {
		case WincCmdSingleRead:
			buf[1]=(addr>>16);
			buf[2]=(addr>>8);
			buf[3]=addr;
			len=5;
		break;
		case WincCmdInternalRead:
			buf[1]=(addr>>8)|(clockless ? 0x80 : 0);
			buf[2]=addr;
			buf[3]=0;
			len=5;
		break;
		case WincCmdReset:
			buf[1]=buf[2]=buf[3]=0xFF;
			len=5;
		break;
		case WincCmdInternalWrite:
			buf[1]=(addr>>8)|(clockless ? 0x80 : 0);
			buf[2]=addr;
			buf[3]=(value>>24);
			buf[4]=(value>>16);
			buf[5]=(value>>8);
			buf[6]=value;
			len=8;
		break;
		case WincCmdSingleWrite:
			buf[1]=(addr>>16);
			buf[2]=(addr>>8);
			buf[3]=addr;
			buf[4]=(value>>24);
			buf[5]=(value>>16);
			buf[6]=(value>>8);
			buf[7]=value;
			len=9;
		break;
		default:
			return false;
	}

	// Last byte is the CRC, if enabled
	if (winc->crcOff)
		--len;
	else
		buf[len-1]=(wincCrc7(0x7F, buf, len-1)<<1);

	spiWriteBlock(buf, len);
	return true;
}

bool wincReadCommandResponse(uint8_t cmd) {
	// Some commands have an extra byte first
	if (cmd==WincCmdReset)
		spiReadByte();

	// Wait for the command to be echoed back
	uint8_t i;
	for(i=0; i<WincResponseRetries; ++i)
		if (spiReadByte()==cmd)
			break;
	if (i==WincResponseRetries)
		return false;

	// Then wait for a zero state byte
	for(i=0; i<WincResponseRetries; ++i)
		if (spiReadByte()==0x00)
			return true;
	return false;
}

bool wincReadData(const Winc *winc, uint8_t *data, uint8_t len, bool clockless) {
	// Wait for data start byte (top 4 bits set)
	uint8_t i;
	for(i=0; i<WincResponseRetries; ++i)
		if ((spiReadByte()&0xF0)==0xF0)
			break;
	if (i==WincResponseRetries)
		return false;

	// Read data
	for(i=0; i<len; ++i)
		data[i]=spiReadByte();

	// Skip CRC16 (if enabled - clockless reads never have one)
	if (!clockless && !winc->crcOff) {
		spiReadByte();
		spiReadByte();
	}

	return true;
}

bool wincReadReg(Winc *winc, uint32_t addr, uint32_t *value) {
	for(uint8_t retry=0; retry<3; ++retry) {
		if (wincReadRegRaw(winc, addr, value))
			return true;
		wincSpiReset(winc);
	}
	return false;
}

bool wincWriteReg(Winc *winc, uint32_t addr, uint32_t value) {
	for(uint8_t retry=0; retry<3; ++retry) {
		if (wincWriteRegRaw(winc, addr, value))
			return true;
		wincSpiReset(winc);
	}
	return false;
}

bool wincReadRegRaw(Winc *winc, uint32_t addr, uint32_t *value) {
	// Low addresses are 'clockless' registers which use a different command
	bool clockless=(addr<=0xFF);
	uint8_t cmd=(clockless ? WincCmdInternalRead : WincCmdSingleRead);

	if (!wincBegin(winc))
		return false;
	uint8_t data[4];
	bool result=(wincSendCommand(winc, cmd, addr, 0, clockless) && wincReadCommandResponse(cmd) && wincReadData(winc, data, 4, clockless));
	wincEnd(winc);

	// Registers are little endian
	if (result)
		*value=((uint32_t)data[0])|(((uint32_t)data[1])<<8)|(((uint32_t)data[2])<<16)|(((uint32_t)data[3])<<24);

	return result;
}

bool wincWriteRegRaw(Winc *winc, uint32_t addr, uint32_t value) {
	// Low addresses are 'clockless' registers which use a different command
	bool clockless=(addr<=0x30);
	uint8_t cmd=(clockless ? WincCmdInternalWrite : WincCmdSingleWrite);

	if (!wincBegin(winc))
		return false;
	bool result=(wincSendCommand(winc, cmd, addr, value, clockless) && wincReadCommandResponse(cmd));
	wincEnd(winc);

	return result;
}

void wincSpiReset(Winc *winc) {
	ktimeDelayMs(1);
	if (wincBegin(winc)) {
		wincSendCommand(winc, WincCmdReset, 0, 0, false);
		wincReadCommandResponse(WincCmdReset);
		wincEnd(winc);
	}
	ktimeDelayMs(1);
}
