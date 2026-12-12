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
#define WincCmdDmaExtWrite 0xC7 // write a block of memory (24 bit length)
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
#define WincRegHostRxCtrl0 0x1070 // bit 0 set when the module has a message for us (bits 2-13 give its size), we set bit 1 when done with it
#define WincRegHostRxCtrl1 0x1084 // address of the message
#define WincRegHostRxCtrl2 0x1078 // we set bit 1 to request a buffer to send a message, the module clears it once allocated
#define WincRegHostRxCtrl3 0x106C // we write the buffer address (shifted left by 2) with bit 1 set once the message is written
#define WincRegHostRxCtrl4 0x150400 // address of the allocated buffer

// Messages (host interface, 'HIF'): each starts with an 8 byte header (group id, opcode, 16 bit total length, then 4 unused bytes)
#define WincHifHeaderSize 8
#define WincHifGroupWifi 1
#define WincHifOpWifiConnect 40
#define WincHifOpWifiDisconnect 43
#define WincHifOpWifiConStateChanged 44 // payload: state (0 disconnected, 1 connected), error code, 2 bytes padding
#define WincHifOpWifiDhcpConf 50 // payload: IP address, gateway, DNS server, subnet mask, lease time (4 bytes each)
#define WincHifOpWifiSysTime 27 // payload: 16 bit year, month, day, hour, minute, second (UTC, from the module's SNTP client, sent once online)

// Layout of the connect request payload
#define WincConnectOffsetPassword 0 // 65 bytes, null terminated
#define WincConnectOffsetSecurityType 65
#define WincConnectOffsetChannel 68 // 16 bit, 255 for any
#define WincConnectOffsetSsid 70 // 33 bytes, null terminated
#define WincConnectOffsetNoSaveCredentials 103
#define WincConnectSize 108
#define WincSecurityOpen 1
#define WincSecurityWpaPsk 2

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
void wincHandleMessage(Winc *winc, uint8_t group, uint8_t opcode, uint32_t addr, uint16_t len); // addr and len are of the payload
bool wincSendBegin(Winc *winc, uint8_t group, uint8_t opcode, uint16_t len, uint32_t *addr); // len is of the payload, on success *addr is the buffer address (the payload should be written after the header)
bool wincSendEnd(Winc *winc, uint32_t addr);
bool wincReadMacAddress(Winc *winc);

static inline uint8_t wincSpiRead(void) { return spiTransmitByte(0x00); } // the module expects zeros to be sent while reading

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
bool wincWriteBlock(Winc *winc, uint32_t addr, const uint8_t *data, uint16_t len); // len must be at least 2
bool wincWriteBlockRaw(Winc *winc, uint32_t addr, const uint8_t *data, uint16_t len);
void wincSpiReset(Winc *winc); // sends the SPI protocol reset command (used after a failed command, before retrying)

////////////////////////////////////////////////////////////////////////////////
// Public functions
////////////////////////////////////////////////////////////////////////////////

bool wincInit(Winc *winc, uint8_t slaveSelectPin, uint8_t resetPin, uint8_t enablePin, uint8_t interruptPin) {
	assert(winc!=NULL);

	winc->slaveSelectPin=slaveSelectPin;
	winc->resetPin=resetPin;
	winc->enablePin=enablePin;
	winc->interruptPin=interruptPin;
	winc->wifiState=WincWifiStateDisconnected;
	winc->wifiError=0;
	memset(winc->ipAddress, 0, sizeof(winc->ipAddress));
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

void wincTick(Winc *winc) {
	assert(winc!=NULL);

	// Not running?
	if (winc->chipId==WincChipIdNone)
		return;

	// The module pulls the interrupt pin low when it has a message for us
	if (pinRead(winc->interruptPin))
		return;

	// Check there is really a message
	uint32_t ctrl;
	if (!wincReadReg(winc, WincRegHostRxCtrl0, &ctrl) || !(ctrl&1))
		return;

	// Clear interrupt
	if (!wincWriteReg(winc, WincRegHostRxCtrl0, ctrl&~(uint32_t)1))
		return;

	// Read message header and handle it
	uint16_t size=((ctrl>>2)&0xFFF);
	uint32_t addr;
	uint8_t header[4];
	if (size>=WincHifHeaderSize && wincReadReg(winc, WincRegHostRxCtrl1, &addr) && wincReadBlock(winc, addr, header, sizeof(header))) {
		uint16_t len=(((uint16_t)header[3])<<8)|header[2];
		if (len>size)
			len=size;
		if (len>=WincHifHeaderSize)
			wincHandleMessage(winc, header[0], header[1], addr+WincHifHeaderSize, len-WincHifHeaderSize);
	} else
		kernelLog(LogTypeWarning, kstrP("winc: could not read message (size %u)\n"), size);

	// Tell module we are done with the message
	if (wincReadReg(winc, WincRegHostRxCtrl0, &ctrl))
		wincWriteReg(winc, WincRegHostRxCtrl0, ctrl|2);
}

bool wincConnect(Winc *winc, const char *ssid, const char *password) {
	assert(winc!=NULL);
	assert(ssid!=NULL);

	if (winc->chipId==WincChipIdNone) {
		kernelLog(LogTypeInfo, kstrP("winc: could not connect - module not running\n"));
		return false;
	}

	// Check arguments
	size_t ssidLen=strlen(ssid);
	size_t passwordLen=(password!=NULL ? strlen(password) : 0);
	if (ssidLen<1 || ssidLen>WincSsidMax) {
		kernelLog(LogTypeInfo, kstrP("winc: could not connect - SSID must be 1-%u characters\n"), WincSsidMax);
		return false;
	}
	if (passwordLen>0 && (passwordLen<8 || passwordLen>WincPasswordMax)) {
		kernelLog(LogTypeInfo, kstrP("winc: could not connect - password must be 8-%u characters\n"), WincPasswordMax);
		return false;
	}
	if (passwordLen==WincPasswordMax) {
		// 64 characters must be a hex key
		for(size_t i=0; i<passwordLen; ++i) {
			char c=password[i];
			if (!((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'))) {
				kernelLog(LogTypeInfo, kstrP("winc: could not connect - 64 character passwords must be hex\n"));
				return false;
			}
		}
	}

	// Write the request directly into the module's buffer in pieces, to avoid needing a buffer for the whole thing (padding bytes are left as they are)
	// Note: all pieces are at least 2 bytes, as required by wincWriteBlock
	uint32_t addr;
	if (!wincSendBegin(winc, WincHifGroupWifi, WincHifOpWifiConnect, WincConnectSize, &addr))
		return false;
	uint32_t payload=addr+WincHifHeaderSize;

	uint8_t buf[8];
	memset(buf, 0, sizeof(buf));
	bool result=true;
	if (passwordLen>0)
		result=result && wincWriteBlock(winc, payload+WincConnectOffsetPassword, (const uint8_t *)password, passwordLen+1);
	else
		result=result && wincWriteBlock(winc, payload+WincConnectOffsetPassword, buf, 2);

	buf[WincConnectOffsetSecurityType-64]=(passwordLen>0 ? WincSecurityWpaPsk : WincSecurityOpen);
	buf[WincConnectOffsetChannel-64]=255; // any channel (little endian)
	buf[WincConnectOffsetChannel-64+1]=0;
	result=result && wincWriteBlock(winc, payload+64, buf, WincConnectOffsetSsid-64); // bytes 64-69: password terminator (if 64 long), security type, padding and channel

	result=result && wincWriteBlock(winc, payload+WincConnectOffsetSsid, (const uint8_t *)ssid, ssidLen+1);

	buf[0]=0; // last byte of SSID (only needed as a terminator if 32 characters long)
	buf[1]=1; // do not save credentials in the module's flash
	result=result && wincWriteBlock(winc, payload+WincConnectOffsetNoSaveCredentials-1, buf, 2);

	if (!result || !wincSendEnd(winc, addr)) {
		kernelLog(LogTypeWarning, kstrP("winc: could not send connect request\n"));
		return false;
	}

	winc->wifiState=WincWifiStateConnecting;
	winc->wifiError=0;
	memset(winc->ipAddress, 0, sizeof(winc->ipAddress));

	kernelLog(LogTypeInfo, kstrP("winc: connecting to '%s'\n"), ssid);

	return true;
}

bool wincDisconnect(Winc *winc) {
	assert(winc!=NULL);

	if (winc->chipId==WincChipIdNone)
		return false;

	uint32_t addr;
	if (!wincSendBegin(winc, WincHifGroupWifi, WincHifOpWifiDisconnect, 0, &addr) || !wincSendEnd(winc, addr))
		return false;

	return true;
}

WincWifiState wincGetWifiState(const Winc *winc) {
	assert(winc!=NULL);
	return winc->wifiState;
}

uint8_t wincGetWifiError(const Winc *winc) {
	assert(winc!=NULL);
	return winc->wifiError;
}

const uint8_t *wincGetIpAddress(const Winc *winc) {
	assert(winc!=NULL);
	return winc->ipAddress;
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

void wincHandleMessage(Winc *winc, uint8_t group, uint8_t opcode, uint32_t addr, uint16_t len) {
	uint8_t data[8];

	if (group==WincHifGroupWifi && opcode==WincHifOpWifiSysTime && len>=8 && wincReadBlock(winc, addr, data, 8)) {
		// Set the kernel's real time (if the module's time looks sensible - it is 0 until SNTP has worked)
		KDate date={.year=(((uint16_t)data[1])<<8)|data[0], .month=data[2], .day=data[3], .hour=data[4], .minute=data[5], .second=data[6], .ms=0};
		if (date.year>=2020 && date.year<2200 && date.month>=1 && date.month<=12 && date.day>=1 && date.day<=31 && date.hour<24 && date.minute<60 && date.second<60) {
			ktimeSetRealMs(ktimeDateToTimeMs(&date));
			kernelLog(LogTypeInfo, kstrP("winc: set real time from network to %04"PRIu32"-%02u-%02u %02u:%02u:%02u UTC\n"), date.year, date.month, date.day, date.hour, date.minute, date.second);
		}
	} else if (group==WincHifGroupWifi && opcode==WincHifOpWifiConStateChanged && len>=4 && wincReadBlock(winc, addr, data, 4)) {
		if (data[0]==1) {
			winc->wifiState=WincWifiStateConnected;
			winc->wifiError=0;
			kernelLog(LogTypeInfo, kstrP("winc: connected\n"));
		} else {
			winc->wifiState=WincWifiStateDisconnected;
			winc->wifiError=data[1];
			memset(winc->ipAddress, 0, sizeof(winc->ipAddress));
			kernelLog(LogTypeInfo, kstrP("winc: disconnected (error %u)\n"), data[1]);
		}
	} else if (group==WincHifGroupWifi && opcode==WincHifOpWifiDhcpConf && len>=4 && wincReadBlock(winc, addr, data, 4)) {
		memcpy(winc->ipAddress, data, 4); // already in network order
		winc->wifiState=WincWifiStateOnline;
		kernelLog(LogTypeInfo, kstrP("winc: got IP address %u.%u.%u.%u\n"), data[0], data[1], data[2], data[3]);
	} else
		kernelLog(LogTypeInfo, kstrP("winc: ignoring message group=%u opcode=%u len=%u\n"), group, opcode, len);
}

bool wincSendBegin(Winc *winc, uint8_t group, uint8_t opcode, uint16_t len, uint32_t *addr) {
	len+=WincHifHeaderSize;

	// Ask the module for a buffer
	if (!wincWriteReg(winc, WincRegState, ((uint32_t)group)|(((uint32_t)opcode)<<8)|(((uint32_t)len)<<16)) || !wincWriteReg(winc, WincRegHostRxCtrl2, 2)) {
		kernelLog(LogTypeWarning, kstrP("winc: could not request buffer to send message\n"));
		return false;
	}

	// Wait for it to be allocated
	*addr=0;
	for(uint16_t i=0; i<1000; ++i) {
		uint32_t value;
		if (!wincReadReg(winc, WincRegHostRxCtrl2, &value) || (!(value&2) && !wincReadReg(winc, WincRegHostRxCtrl4, addr))) {
			kernelLog(LogTypeWarning, kstrP("winc: could not read buffer state to send message\n"));
			return false;
		}
		if (!(value&2))
			break;
		if (i>=500)
			ktimeDelayMs(1);
	}
	if (*addr==0) {
		kernelLog(LogTypeWarning, kstrP("winc: could not get buffer to send message\n"));
		return false;
	}

	// Write header
	uint8_t header[4]={group, opcode, len&0xFF, len>>8};
	if (!wincWriteBlock(winc, *addr, header, sizeof(header))) {
		kernelLog(LogTypeWarning, kstrP("winc: could not write message header to %"PRIx32"\n"), *addr);
		return false;
	}
	return true;
}

bool wincSendEnd(Winc *winc, uint32_t addr) {
	return wincWriteReg(winc, WincRegHostRxCtrl3, (addr<<2)|2);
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
		case WincCmdDmaExtWrite:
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
		wincSpiRead();

	// Wait for the command to be echoed back
	uint8_t i;
	for(i=0; i<WincResponseRetries; ++i)
		if (wincSpiRead()==cmd)
			break;
	if (i==WincResponseRetries)
		return false;

	// Then wait for a zero state byte
	for(i=0; i<WincResponseRetries; ++i)
		if (wincSpiRead()==0x00)
			return true;
	return false;
}

bool wincReadData(const Winc *winc, uint8_t *data, uint16_t len, bool clockless) {
	// Wait for data start byte (top 4 bits set)
	// Note: data is sent in packets of up to 8kb (as set in wincInit) each with its own start byte, but we never read that much at once.
	uint8_t i;
	for(i=0; i<WincResponseRetries; ++i)
		if ((wincSpiRead()&0xF0)==0xF0)
			break;
	if (i==WincResponseRetries)
		return false;

	// Read data
	for(uint16_t j=0; j<len; ++j)
		data[j]=wincSpiRead();

	// Skip CRC16 (if enabled - clockless reads never have one)
	if (!clockless && !winc->crcOff) {
		wincSpiRead();
		wincSpiRead();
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

bool wincWriteBlock(Winc *winc, uint32_t addr, const uint8_t *data, uint16_t len) {
	for(uint8_t retry=0; retry<3; ++retry) {
		if (wincWriteBlockRaw(winc, addr, data, len))
			return true;
		wincSpiReset(winc);
	}
	return false;
}

bool wincWriteBlockRaw(Winc *winc, uint32_t addr, const uint8_t *data, uint16_t len) {
	assert(len>=2); // single byte transfers do not work, according to the original driver

	if (!wincBegin(winc))
		return false;

	bool result=(wincSendCommand(winc, WincCmdDmaExtWrite, addr, len, false) && wincReadCommandResponse(WincCmdDmaExtWrite));
	if (result) {
		// Data is sent in packets of up to 8kb, each starting with 0xF0 plus flags for first (1) and last (2) - but we never send that much at once
		spiWriteByte(0xF3);
		spiWriteBlock(data, len);
		if (!winc->crcOff) {
			spiWriteByte(0);
			spiWriteByte(0);
		}

		// Read response (with CRCs off there is an extra byte first)
		if (winc->crcOff)
			wincSpiRead();
		uint8_t response0=wincSpiRead();
		uint8_t response1=wincSpiRead();
		result=(response0==0xC3 && response1==0x00);
		if (!result)
			kernelLog(LogTypeInfo, kstrP("winc: bad block write response %02X %02X\n"), response0, response1);
	}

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
