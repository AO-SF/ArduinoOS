#include <assert.h>
#include <inttypes.h>
#include <string.h>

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
#define WincCmdDmaExtRead 0xC8 // read a block of memory (24 bit length)

#define WincResponseRetries 10

// Registers
#define WincRegChipId 0x1000
#define WincRegRfRevisionId 0x13F4
#define WincRegSpiProtocolConfig 0xE824 // bits 2-3 enable CRC checking, bits 4-6 set the data packet size
#define WincRegEfuseStatus 0x1014 // top bit set once the efuses have been loaded after reset
#define WincRegState 0x108C // host<->firmware handshake during boot
#define WincRegGp0 0x149C
#define WincRegGp1 0x14A0 // config for the firmware, written before starting it
#define WincRegPinMux0 0x1408
#define WincRegInterruptEnable 0x1A00
#define WincRegGp2 0xC0008
#define WincRegBootRom 0xC000C
#define WincRegRevision 0x207AC // firmware and minimum driver version once the firmware has started
#define WincRegWaitForHost 0x207BC

#define WincBootRomFinished 0x10ADD09Eu
#define WincBootRomStartFirmware 0xEF522F61u
#define WincStateFirmwareStarted 0x02532636u

#define WincGp1UsePmu 0x002u
#define WincGp1Reserved1 0x100u

// The host driver version we claim to be (that of the Microchip driver whose protocol we follow), as (major<<8)|(minor<<4)|patch
#define WincDriverVersion 0x1352u // 19.5.2

#define WincSpiClockSpeed SpiClockSpeedDiv4 // 4mhz with a 16mhz clock (the module supports up to 48mhz)

////////////////////////////////////////////////////////////////////////////////
// Private prototypes
////////////////////////////////////////////////////////////////////////////////

bool wincStartFirmware(Winc *winc);
bool wincReadMacAddress(Winc *winc);

uint8_t wincCrc7(uint8_t crc, const uint8_t *data, uint8_t len); // CRC7 (polynomial x^7+x^3+1) as used by the module, start with crc=0x7F

// These must be called with the SPI bus lock held (see wincBegin)
bool wincBegin(const Winc *winc); // grabs SPI lock, sets clock speed and selects the module
void wincEnd(const Winc *winc); // deselects the module and releases the SPI lock
bool wincSendCommand(const Winc *winc, uint8_t cmd, uint32_t addr, uint32_t value, bool clockless);
bool wincReadCommandResponse(uint8_t cmd);
bool wincReadData(const Winc *winc, uint8_t *data, uint16_t len, bool clockless);

bool wincReadReg(Winc *winc, uint32_t addr, uint32_t *value);
bool wincWriteReg(Winc *winc, uint32_t addr, uint32_t value);
bool wincReadRegRaw(Winc *winc, uint32_t addr, uint32_t *value); // as wincReadReg but without retrying/resetting
bool wincWriteRegRaw(Winc *winc, uint32_t addr, uint32_t value);
bool wincReadBlock(Winc *winc, uint32_t addr, uint8_t *data, uint16_t len); // len must be at least 2
bool wincReadBlockRaw(Winc *winc, uint32_t addr, uint8_t *data, uint16_t len);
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
	winc->firmwareVersion=0;
	memset(winc->macAddress, 0, sizeof(winc->macAddress));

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
	kernelLog(LogTypeInfo, kstrP("winc: found chip id %06"PRIx32" (rf revision %"PRIu32")\n"), chipId, rfRevision);
	winc->chipId=chipId; // set now as needed below (wincQuit clears it again on failure)

	// Start the module's firmware
	if (!wincStartFirmware(winc))
		return false;

	// Read MAC address (failure is not fatal)
	if (!wincReadMacAddress(winc))
		kernelLog(LogTypeWarning, kstrP("winc: could not read MAC address\n"));

	kernelLog(LogTypeInfo, kstrP("winc: firmware %u.%u.%u running, MAC %02X:%02X:%02X:%02X:%02X:%02X\n"), winc->firmwareVersion>>8, (winc->firmwareVersion>>4)&15, winc->firmwareVersion&15, winc->macAddress[0], winc->macAddress[1], winc->macAddress[2], winc->macAddress[3], winc->macAddress[4], winc->macAddress[5]);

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

uint16_t wincGetFirmwareVersion(const Winc *winc) {
	assert(winc!=NULL);
	return winc->firmwareVersion;
}

////////////////////////////////////////////////////////////////////////////////
// Private functions
////////////////////////////////////////////////////////////////////////////////

bool wincStartFirmware(Winc *winc) {
	uint32_t value;
	uint16_t i;

	// Wait for efuses to load
	for(i=0; i<100; ++i) {
		if (wincReadReg(winc, WincRegEfuseStatus, &value) && (value&0x80000000u))
			break;
		ktimeDelayMs(1);
	}
	if (i==100) {
		kernelLog(LogTypeWarning, kstrP("winc: timed out waiting for efuses\n"));
		return false;
	}

	// Wait for boot ROM to finish (unless the module says it will wait for us anyway)
	if (!wincReadReg(winc, WincRegWaitForHost, &value))
		return false;
	if (!(value&1)) {
		for(i=0; i<2000; ++i) {
			if (wincReadReg(winc, WincRegBootRom, &value) && value==WincBootRomFinished)
				break;
			ktimeDelayMs(1);
		}
		if (i==2000) {
			kernelLog(LogTypeWarning, kstrP("winc: timed out waiting for boot ROM\n"));
			return false;
		}
	}

	// Tell the firmware which driver version we are (firmware version in the low half, driver version in the high half)
	if (!wincWriteReg(winc, WincRegState, (((uint32_t)WincDriverVersion)<<16)|WincDriverVersion))
		return false;

	// Write config (and check it reads back)
	uint32_t config=WincGp1Reserved1|((winc->chipId&0xFFF)>=0x3A0 ? WincGp1UsePmu : 0);
	for(i=0; i<10; ++i)
		if (wincWriteReg(winc, WincRegGp1, config) && wincReadReg(winc, WincRegGp1, &value) && value==config)
			break;
	if (i==10) {
		kernelLog(LogTypeWarning, kstrP("winc: could not write firmware config\n"));
		return false;
	}

	// Start firmware and wait for it to say it is running
	if (!wincWriteReg(winc, WincRegBootRom, WincBootRomStartFirmware))
		return false;
	for(i=0; i<2000; ++i) {
		ktimeDelayMs(2);
		if (wincReadReg(winc, WincRegState, &value) && value==WincStateFirmwareStarted)
			break;
	}
	if (i==2000) {
		kernelLog(LogTypeWarning, kstrP("winc: timed out waiting for firmware to start\n"));
		return false;
	}
	if (!wincWriteReg(winc, WincRegState, 0))
		return false;

	// Enable the interrupt pin
	if (!wincReadReg(winc, WincRegPinMux0, &value) || !wincWriteReg(winc, WincRegPinMux0, value|(((uint32_t)1)<<8)))
		return false;
	if (!wincReadReg(winc, WincRegInterruptEnable, &value) || !wincWriteReg(winc, WincRegInterruptEnable, value|(((uint32_t)1)<<16)))
		return false;

	// Read versions - firmware version in the low half, the minimum driver version it supports in the high half
	if (!wincReadReg(winc, WincRegRevision, &value))
		return false;
	winc->firmwareVersion=(value&0xFFFF);
	uint16_t minDriverVersion=(value>>16);
	if (minDriverVersion>WincDriverVersion)
		kernelLog(LogTypeWarning, kstrP("winc: firmware %u.%u.%u needs driver %u.%u.%u or later (we are %u.%u.%u), it may not work\n"), winc->firmwareVersion>>8, (winc->firmwareVersion>>4)&15, winc->firmwareVersion&15, minDriverVersion>>8, (minDriverVersion>>4)&15, minDriverVersion&15, WincDriverVersion>>8, (WincDriverVersion>>4)&15, WincDriverVersion&15);

	return true;
}

bool wincReadMacAddress(Winc *winc) {
	// GP register 2 points to a pair of words, the first of which holds the address of the MAC address in its low half (older firmware stores this word in GP register 0 instead)
	uint32_t value;
	if (!wincReadReg(winc, WincRegGp2, &value))
		return false;
	if (value!=0) {
		uint8_t gpRegs[8];
		if (!wincReadBlock(winc, value|0x30000u, gpRegs, sizeof(gpRegs)))
			return false;
		value=((uint32_t)gpRegs[0])|(((uint32_t)gpRegs[1])<<8);
	} else if (!wincReadReg(winc, WincRegGp0, &value))
		return false;

	uint8_t mac[8]; // read 8 as block reads should be at least 2 bytes and the extra is harmless
	if (!wincReadBlock(winc, (value&0xFFFFu)|0x30000u, mac, sizeof(mac)))
		return false;
	memcpy(winc->macAddress, mac, 6);
	return true;
}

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
		case WincCmdDmaExtRead:
			buf[1]=(addr>>16);
			buf[2]=(addr>>8);
			buf[3]=addr;
			buf[4]=(value>>16); // value is the length for block commands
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

bool wincReadData(const Winc *winc, uint8_t *data, uint16_t len, bool clockless) {
	// Wait for data start byte (top 4 bits set)
	// Note: data is sent in packets of up to 8kb (as set in wincInit) each with its own start byte, but we never read that much at once.
	uint8_t i;
	for(i=0; i<WincResponseRetries; ++i)
		if ((spiReadByte()&0xF0)==0xF0)
			break;
	if (i==WincResponseRetries)
		return false;

	// Read data
	for(uint16_t j=0; j<len; ++j)
		data[j]=spiReadByte();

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

bool wincReadBlock(Winc *winc, uint32_t addr, uint8_t *data, uint16_t len) {
	for(uint8_t retry=0; retry<3; ++retry) {
		if (wincReadBlockRaw(winc, addr, data, len))
			return true;
		wincSpiReset(winc);
	}
	return false;
}

bool wincReadBlockRaw(Winc *winc, uint32_t addr, uint8_t *data, uint16_t len) {
	assert(len>=2); // single byte transfers do not work, according to the original driver

	if (!wincBegin(winc))
		return false;
	bool result=(wincSendCommand(winc, WincCmdDmaExtRead, addr, len, false) && wincReadCommandResponse(WincCmdDmaExtRead) && wincReadData(winc, data, len, false));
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
