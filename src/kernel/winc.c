#include <assert.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "kernel.h"
#include "kernelfs.h"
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
#define WincHifOpWifiReqCurrentRssi 3 // no payload
#define WincHifOpWifiRespCurrentRssi 4 // payload: signal strength of the network we are connected to (int8_t, dBm) - only 1 byte long
#define WincRssiIntervalMs 5000 // how often to ask for the signal strength while online
#define WincHifOpWifiSysTime 27 // payload: 16 bit year, month, day, hour, minute, second (UTC, from the module's SNTP client, sent once online)

// Socket messages (group 2)
#define WincHifGroupIp 2
#define WincHifOpDataFlag 0x80 // set (in the request register only, not the header) for messages carrying data
#define WincHifOpSocketConnect 0x44 // request: address (16 bit family, 16 bit port in network order, 4 byte IP), socket, SSL flags, 16 bit session id; reply: socket, error, 16 bit data offset
#define WincHifOpSocketSend 0x45 // request: socket, unused, 16 bit length, 8 bytes address, 16 bit session id, 2 unused, then the data at WincSendDataOffset; reply: socket, unused, 16 bit sent bytes, session id
#define WincHifOpSocketRecv 0x46 // request: 32 bit timeout (ms, all 1s for none), socket, unused, 16 bit session id; reply: 8 bytes address, 16 bit status (length, or 0/negative on close/error), 16 bit data offset, socket, unused, 16 bit session id
#define WincHifOpSocketClose 0x49 // request: socket, unused, 16 bit session id (no reply)
#define WincHifOpSocketDnsResolve 0x4A // request: null terminated host name; reply: 64 byte host name, 4 byte IP address (0 on failure)
#define WincHifOpSocketBind 0x41 // request: address (as connect - port is the local port), socket, unused, 16 bit session id; reply: socket, status, 16 bit session id
#define WincHifOpSocketListen 0x42 // request: socket, backlog, 16 bit session id; reply: socket, status, 16 bit session id
#define WincHifOpSocketAccept 0x43 // sent by the module when a listening socket gets a connection: address of the other end (as connect), listening socket, new socket (int8_t, negative on failure), 16 bit data offset
#define WincHifOpSocketSendTo 0x47 // as send, but with the destination address filled in (UDP)
#define WincHifOpSocketRecvFrom 0x48 // as recv (UDP) - the reply's address is the sender's
#define WincHifOpSslConnect 0x4B // TLS versions of connect, send, recv and close - the same layouts, and the module sets the connect request's SSL flags (WincTlsFlag*). Firmware 19.5.2 replies to them with the plain opcodes (seen for connect, send and recv)
#define WincHifOpSslSend 0x4C // data at the offset given by the connect reply (less the HIF header), not WincSendDataOffset
#define WincHifOpSslRecv 0x4D
#define WincHifOpSslClose 0x4E
#define WincHifOpSslCreate 0x50 // request: socket, 3 unused - makes the socket a TLS one (sent before connecting)
#define WincHifOpSslSetSockOpt 0x51 // request: socket, option, 16 bit session id, 32 bit option length, 64 bytes value
#define WincSslOptSni 2 // option: server name to send (the host name)
#define WincHifOpPing 0x52 // request: IP address, 32 bit private value (returned in the reply), 16 bit count, TTL, unused; reply: IP address, private value, 32 bit round trip time (ms), 16 bit success count, 16 bit fail count, error (WincPingError), 3 unused
#define WincSendDataOffset 80 // offset of the data in a send request's payload (TCP - leaving room for the module to add headers)
#define WincSendToDataOffset 68 // as WincSendDataOffset but for sendto (UDP, which has smaller headers)
#define WincSendMax 1400 // max data per send request
#define WincSocketConnAbortedError (-12) // also what the module reports when the other end closes a connection normally
#define WincSocketTimeoutError (-13)

#define WincSocketCacheSize 16

#define WincSocketUdpModuleBase 7 // the module numbers its TCP sockets 0-6 and UDP sockets 7-10
#define WincSocketTcpModuleCount 7
#define WincSocketUdpModuleCount 4
#define WincListenBacklog 2
#define WincSendsPendingMax 3 // how many send requests can wait for a reply before writes wait (so that we do not run the module out of buffers)

typedef enum {
	WincSocketKindTcp, // connection we made
	WincSocketKindUdp,
	WincSocketKindListener, // listening for connections - reading its file gives the device numbers of accepted connections
	WincSocketKindAccepted, // connection made to a listener
	WincSocketKindTls, // connection we made, over TLS (done by the module)
} WincSocketKind;
#define WincUdpLocalPortBase 49152 // first port of the range we bind UDP sockets to (ephemeral ports)
#define WincPingTtl 64

typedef struct {
	uint16_t sessionId; // 0 if unused
	uint8_t state; // WincSocketState
	int8_t error;
	uint8_t recvPending; // recv request sent and not yet answered
	uint8_t ip[4];
	uint16_t port;
	uint32_t rxAddr; // address within the module of received data not yet read (the message is held - see WincSockets.rxHeldSocket)
	uint16_t rxRemaining;
	uint8_t cacheLen, cachePos;
	uint8_t cache[WincSocketCacheSize];
	uint8_t deviceNumber; // for the /dev/tcpN or /dev/udpN file
	uint8_t kind; // WincSocketKind
	uint8_t moduleId; // the module's number for the socket (TCP 0-6, UDP 7-10)
	uint8_t sendsPending; // send requests not yet replied to
	uint8_t listener; // for accepted sockets not yet taken by reading the listener's file, the listener's index, otherwise WincSocketInvalid
	uint8_t tlsFlags; // WincTlsFlag* for TLS sockets
	uint16_t tlsDataOffset; // for TLS sockets, where send requests' data goes (from the connect reply)
	Winc *winc;
} WincSocket;

struct WincSockets {
	WincSocket sockets[WincSocketsMax];
	uint16_t nextSessionId;
	uint8_t rxHeldSocket; // index of the socket whose received data is waiting to be read (in which case the module cannot send any other messages until we have finished with it), or WincSocketInvalid
	uint8_t pingState, pingError; // WincPingState and WincPingError
	uint8_t pingSeq; // sent as the request's private value, to match the reply
	uint8_t pingIp[4];
	uint16_t pingRttMs;
	uint32_t pingStartMs; // (truncated) monotonic time the ping was sent, for the timeout
};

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
bool wincHandleMessage(Winc *winc, uint8_t group, uint8_t opcode, uint32_t addr, uint16_t len); // addr and len are of the payload, returns false if the message should be kept (not marked as done) for now
bool wincHandleSocketMessage(Winc *winc, uint8_t opcode, uint32_t addr, uint16_t len); // as wincHandleMessage
void wincMessageDone(Winc *winc); // tells the module we have finished with the current received message
void wincSocketsUpdate(Winc *winc); // sends any requests sockets are waiting to send (connect, recv)
void wincSocketsCloseAll(Winc *winc, bool removeFiles); // marks all sockets as closed, optionally freeing them (and removing their files) too
WincSocket *wincSocketGet(const Winc *winc, uint8_t index); // returns NULL if bad index or unused
WincSocket *wincSocketGetByModuleId(const Winc *winc, uint8_t moduleId); // as wincSocketGet but takes the module's number for the socket
uint8_t wincSocketPickModuleId(const Winc *winc, bool udp); // returns a module id not used by any of our sockets
WincSocket *wincSocketNew(Winc *winc, uint8_t kind, uint8_t moduleId, uint8_t deviceNumberBase); // finds a free socket and adds its device file, picking a module id if moduleId is WincSocketInvalid, returns NULL on failure
WincSocket *wincSocketListenerFindAccepted(const Winc *winc, uint8_t listenerIndex); // returns an accepted connection waiting to be taken from the given listener, or NULL
static inline bool wincSocketIsUdp(const WincSocket *socket) { return socket->kind==WincSocketKindUdp; }
static inline bool wincSocketIsTls(const WincSocket *socket) { return socket->kind==WincSocketKindTls; }
static inline bool wincSocketIsOutgoing(const WincSocket *socket) { return socket->kind==WincSocketKindTcp || socket->kind==WincSocketKindTls; } // connection we made (connect request rather than bind)
bool wincSocketsAlloc(Winc *winc); // allocates the socket table (also used for pings) if needed, returns false on failure
bool wincDnsBusy(const Winc *winc); // true if a DNS lookup is in progress (we only track one at a time)
bool wincPingSend(Winc *winc); // sends a ping request to sockets->pingIp, setting the state to waiting
bool wincSocketSendSimple(Winc *winc, uint8_t opcode, const uint8_t *payload, uint16_t len); // sends a message with a small payload (len>=2)
bool wincParseIp(const char *str, uint8_t ip[4]);
void wincSocketMakePath(char *path, uint8_t deviceNumber, bool udp); // path should be at least 12 bytes
uint32_t wincSocketFsFunctor(KernelFsDeviceFunctorType type, void *userData, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr);
bool wincSendBegin(Winc *winc, uint8_t group, uint8_t opcode, uint16_t len, uint32_t *addr); // len is of the payload, on success *addr is the buffer address (the payload should be written after the header)
bool wincSendEnd(Winc *winc, uint32_t addr);
bool wincReadMacAddress(Winc *winc);
void wincRequestRssi(Winc *winc); // asks the module for the signal strength (the reply is handled by wincHandleMessage)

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
	winc->sockets=NULL;
	winc->rssi=0;
	winc->rssiRequestTime=0;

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
			kernelLog(LogTypeWarning, logP("winc: could not read SPI protocol config (check wiring and power)\n"));
			return false;
		}
	}

	// Turn CRCs off (as the original driver does - this makes every transfer shorter), and set the data packet size to 8kb
	if (!winc->crcOff) {
		config&=~(uint32_t)0x7C;
		config|=(uint32_t)0x50;
		if (!wincWriteReg(winc, WincRegSpiProtocolConfig, config)) {
			kernelLog(LogTypeWarning, logP("winc: could not write SPI protocol config\n"));
			return false;
		}
		winc->crcOff=1;
	}

	// Read chip id and RF revision
	uint32_t chipId, rfRevision;
	if (!wincReadReg(winc, WincRegChipId, &chipId) || !wincReadReg(winc, WincRegRfRevisionId, &rfRevision)) {
		kernelLog(LogTypeWarning, logP("winc: could not read chip id\n"));
		return false;
	}
	if (chipId==WincChipIdNone || chipId==0xFFFFFFFFu) {
		kernelLog(LogTypeWarning, logP("winc: bad chip id %08"PRIx32"\n"), chipId);
		return false;
	}
	kernelLog(LogTypeInfo, logP("winc: found chip id %06"PRIx32" (rf revision %"PRIu32")\n"), chipId, rfRevision);
	winc->chipId=chipId; // set now as needed below (wincQuit clears it again on failure)

	// Start the module's firmware
	if (!wincStartFirmware(winc))
		return false;

	// Read MAC address (failure is not fatal)
	if (!wincReadMacAddress(winc))
		kernelLog(LogTypeWarning, logP("winc: could not read MAC address\n"));

	kernelLog(LogTypeInfo, logP("winc: firmware %u.%u.%u running, MAC %02X:%02X:%02X:%02X:%02X:%02X\n"), winc->firmwareVersion>>8, (winc->firmwareVersion>>4)&15, winc->firmwareVersion&15, winc->macAddress[0], winc->macAddress[1], winc->macAddress[2], winc->macAddress[3], winc->macAddress[4], winc->macAddress[5]);

	return true;
}

void wincQuit(Winc *winc) {
	assert(winc!=NULL);

	// Close sockets (the module is about to be powered down, so no need to tell it)
	if (winc->sockets!=NULL) {
		wincSocketsCloseAll(winc, true);
		free(winc->sockets);
		winc->sockets=NULL;
	}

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

	// Ask for the signal strength now and then while online
	if (winc->wifiState==WincWifiStateOnline && (uint16_t)(((uint16_t)ktimeGetMonotonicMs())-winc->rssiRequestTime)>=WincRssiIntervalMs)
		wincRequestRssi(winc);

	// Send any requests sockets are waiting to make
	wincSocketsUpdate(winc);

	// Still holding a received message until its data is read? (the module cannot send another until then)
	if (winc->sockets!=NULL && winc->sockets->rxHeldSocket!=WincSocketInvalid)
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
		if (len>=WincHifHeaderSize && !wincHandleMessage(winc, header[0], header[1], addr+WincHifHeaderSize, len-WincHifHeaderSize))
			return; // message kept until its data has been read
	} else
		kernelLog(LogTypeWarning, logP("winc: could not read message (size %u)\n"), size);

	wincMessageDone(winc);

	// Replying to the message may require sending requests
	wincSocketsUpdate(winc);
}

uint8_t wincSocketOpen(Winc *winc, const char *host, uint16_t port, bool udp, uint8_t tlsFlags, uint8_t deviceNumberBase) {
	assert(winc!=NULL);
	assert(host!=NULL);

	// Not online?
	if (winc->chipId==WincChipIdNone || winc->wifiState!=WincWifiStateOnline) {
		kernelLog(LogTypeInfo, logP("winc: could not open socket - not connected to a network\n"));
		return WincSocketInvalid;
	}

	// Check host
	size_t hostLen=strlen(host);
	if (hostLen<1 || hostLen>WincHostMax || port==0)
		return WincSocketInvalid;

	// Allocate socket table if needed
	if (!wincSocketsAlloc(winc))
		return WincSocketInvalid;
	WincSockets *sockets=winc->sockets;

	// Need a DNS lookup but one already in progress? (we only track one at a time)
	uint8_t ip[4];
	bool isIp=wincParseIp(host, ip);
	if (!isIp && wincDnsBusy(winc)) {
		kernelLog(LogTypeInfo, logP("winc: could not open socket - DNS lookup already running\n"));
		return WincSocketInvalid;
	}

	// Find a free socket and add its device file
	bool tls=(!udp && tlsFlags!=0);
	WincSocket *socket=wincSocketNew(winc, (udp ? WincSocketKindUdp : (tls ? WincSocketKindTls : WincSocketKindTcp)), WincSocketInvalid, deviceNumberBase);
	if (socket==NULL)
		return WincSocketInvalid;
	uint8_t index=socket-sockets->sockets;
	socket->port=port;

	// TLS? Then tell the module to make it a TLS socket, and the server name to send (SNI - needed by servers with several names)
	if (tls) {
		bool sni=!(tlsFlags&WincTlsFlagNoSni);
		tlsFlags&=~WincTlsFlagNoSni;
		socket->tlsFlags=tlsFlags|WincTlsFlagNoTxCopy;
		uint8_t create[4]={socket->moduleId, 0, 0, 0};
		uint8_t opt[8]={socket->moduleId, WincSslOptSni, socket->sessionId&0xFF, socket->sessionId>>8, hostLen&0xFF, 0, 0, 0};
		uint32_t addr;
		if (!wincSocketSendSimple(winc, WincHifOpSslCreate, create, sizeof(create)) || (sni && (
		    !wincSendBegin(winc, WincHifGroupIp, WincHifOpSslSetSockOpt, sizeof(opt)+WincHostMax+1, &addr) ||
		    !wincWriteBlock(winc, addr+WincHifHeaderSize, opt, sizeof(opt)) ||
		    !wincWriteBlock(winc, addr+WincHifHeaderSize+sizeof(opt), (const uint8_t *)host, (hostLen+1<2 ? 2 : hostLen+1)) ||
		    !wincSendEnd(winc, addr)))) {
			kernelLog(LogTypeWarning, logP("winc: could not set up TLS socket\n"));
			socket->state=WincSocketStateConnectNeeded; // (so close does not tell the module)
			wincSocketClose(winc, index);
			return WincSocketInvalid;
		}
	}

	// Have IP address already, or need DNS lookup?
	if (isIp) {
		memcpy(socket->ip, ip, 4);
		socket->state=WincSocketStateConnectNeeded; // sent by wincSocketsUpdate
	}
	else {
		socket->state=WincSocketStateResolving;
		if (!wincSocketSendSimple(winc, WincHifOpSocketDnsResolve, (const uint8_t *)host, hostLen+1)) {
			wincSocketClose(winc, index);
			return WincSocketInvalid;
		}
	}

	kernelLog(LogTypeInfo, logP("winc: opened socket %u to %s port %u\n"), index, host, port);

	wincSocketsUpdate(winc);

	return socket->deviceNumber;
}

uint8_t wincTcpListen(Winc *winc, uint16_t port, uint8_t deviceNumberBase) {
	assert(winc!=NULL);

	// Not online?
	if (winc->chipId==WincChipIdNone || winc->wifiState!=WincWifiStateOnline) {
		kernelLog(LogTypeInfo, logP("winc: could not listen - not connected to a network\n"));
		return WincSocketInvalid;
	}
	if (port==0 || !wincSocketsAlloc(winc))
		return WincSocketInvalid;

	// Find a free socket and add its device file
	WincSocket *socket=wincSocketNew(winc, WincSocketKindListener, WincSocketInvalid, deviceNumberBase);
	if (socket==NULL)
		return WincSocketInvalid;
	socket->port=port;
	socket->state=WincSocketStateConnectNeeded; // bind (then listen) request sent by wincSocketsUpdate

	kernelLog(LogTypeInfo, logP("winc: socket %u listening on port %u\n"), (uint8_t)(socket-winc->sockets->sockets), port);

	wincSocketsUpdate(winc);

	return socket->deviceNumber;
}

bool wincSocketClose(Winc *winc, uint8_t index) {
	assert(winc!=NULL);

	WincSocket *socket=wincSocketGet(winc, index);
	if (socket==NULL)
		return false;

	// Holding a received message for this socket? If so we are done with it now.
	if (winc->sockets->rxHeldSocket==index)
		wincMessageDone(winc);

	// Listener? Then also close any connections it accepted which have not been taken yet
	if (socket->kind==WincSocketKindListener)
		for(uint8_t i=0; i<WincSocketsMax; ++i)
			if (winc->sockets->sockets[i].sessionId!=0 && winc->sockets->sockets[i].listener==index)
				wincSocketClose(winc, i);

	// Tell module (unless it never knew about the socket)
	if (socket->state!=WincSocketStateResolving && socket->state!=WincSocketStateConnectNeeded) {
		uint8_t payload[4]={socket->moduleId, 0, socket->sessionId&0xFF, socket->sessionId>>8};
		wincSocketSendSimple(winc, (wincSocketIsTls(socket) ? WincHifOpSslClose : WincHifOpSocketClose), payload, sizeof(payload));
	}

	// Remove device file and mark as free
	char path[12];
	wincSocketMakePath(path, socket->deviceNumber, wincSocketIsUdp(socket));
	kernelFsFileDelete(path);
	socket->sessionId=0;
	socket->state=WincSocketStateFree;

	kernelLog(LogTypeInfo, logP("winc: closed socket %u\n"), index);

	return true;
}

uint16_t wincSocketGetStatus(const Winc *winc, uint8_t index) {
	assert(winc!=NULL);

	WincSocket *socket=wincSocketGet(winc, index);
	if (socket==NULL)
		return WincSocketStateFree;
	return ((uint16_t)socket->state)|(((uint16_t)(uint8_t)socket->error)<<8);
}

bool wincPingStart(Winc *winc, const char *host) {
	assert(winc!=NULL);
	assert(host!=NULL);

	// Not online?
	if (winc->chipId==WincChipIdNone || winc->wifiState!=WincWifiStateOnline)
		return false;

	size_t hostLen=strlen(host);
	if (hostLen<1 || hostLen>WincHostMax)
		return false;

	if (!wincSocketsAlloc(winc))
		return false;
	WincSockets *sockets=winc->sockets;

	// Waiting for a DNS lookup for a previous ping? (otherwise a previous ping can be replaced - e.g. if the program waiting for it was killed - its reply is recognised by its sequence number and ignored)
	if (sockets->pingState==WincPingStateResolving)
		return false;

	// Have IP address already, or need DNS lookup?
	sockets->pingError=WincPingErrorNone;
	sockets->pingRttMs=0;
	if (wincParseIp(host, sockets->pingIp)) {
		if (!wincPingSend(winc))
			return false;
	} else {
		if (wincDnsBusy(winc))
			return false;
		if (!wincSocketSendSimple(winc, WincHifOpSocketDnsResolve, (const uint8_t *)host, hostLen+1))
			return false;
		sockets->pingState=WincPingStateResolving;
		sockets->pingStartMs=ktimeGetMonotonicMs();
	}

	return true;
}

uint16_t wincPingGetStatus(Winc *winc, uint8_t ip[4], uint16_t *rttMs) {
	assert(winc!=NULL);

	WincSockets *sockets=winc->sockets;
	if (sockets==NULL)
		return WincPingStateIdle;

	// Given up waiting? (the module should reply with a timeout error itself, but just in case)
	if ((sockets->pingState==WincPingStateResolving || sockets->pingState==WincPingStateWaiting) && ((uint32_t)ktimeGetMonotonicMs())-sockets->pingStartMs>WincPingTimeoutMs) {
		sockets->pingError=(sockets->pingState==WincPingStateResolving ? WincPingErrorHostNotFound : WincPingErrorTimeout);
		sockets->pingState=WincPingStateDone;
	}

	memcpy(ip, sockets->pingIp, 4);
	*rttMs=sockets->pingRttMs;
	return ((uint16_t)sockets->pingState)|(((uint16_t)sockets->pingError)<<8);
}

bool wincConnect(Winc *winc, const char *ssid, const char *password) {
	assert(winc!=NULL);
	assert(ssid!=NULL);

	if (winc->chipId==WincChipIdNone) {
		kernelLog(LogTypeInfo, logP("winc: could not connect - module not running\n"));
		return false;
	}

	// Check arguments
	size_t ssidLen=strlen(ssid);
	size_t passwordLen=(password!=NULL ? strlen(password) : 0);
	if (ssidLen<1 || ssidLen>WincSsidMax) {
		kernelLog(LogTypeInfo, logP("winc: could not connect - SSID must be 1-%u characters\n"), WincSsidMax);
		return false;
	}
	if (passwordLen>0 && (passwordLen<8 || passwordLen>WincPasswordMax)) {
		kernelLog(LogTypeInfo, logP("winc: could not connect - password must be 8-%u characters\n"), WincPasswordMax);
		return false;
	}
	if (passwordLen==WincPasswordMax) {
		// 64 characters must be a hex key
		for(size_t i=0; i<passwordLen; ++i) {
			char c=password[i];
			if (!((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'))) {
				kernelLog(LogTypeInfo, logP("winc: could not connect - 64 character passwords must be hex\n"));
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
		kernelLog(LogTypeWarning, logP("winc: could not send connect request\n"));
		return false;
	}

	winc->wifiState=WincWifiStateConnecting;
	winc->wifiError=0;
	memset(winc->ipAddress, 0, sizeof(winc->ipAddress));

	kernelLog(LogTypeInfo, logP("winc: connecting to '%s'\n"), ssid);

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

int8_t wincGetRssi(const Winc *winc) {
	assert(winc!=NULL);
	return winc->rssi;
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
		kernelLog(LogTypeWarning, logP("winc: timed out waiting for efuses\n"));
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
			kernelLog(LogTypeWarning, logP("winc: timed out waiting for boot ROM\n"));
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
		kernelLog(LogTypeWarning, logP("winc: could not write firmware config\n"));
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
		kernelLog(LogTypeWarning, logP("winc: timed out waiting for firmware to start\n"));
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
		kernelLog(LogTypeWarning, logP("winc: firmware %u.%u.%u needs driver %u.%u.%u+ (not %u.%u.%u), may not work\n"), winc->firmwareVersion>>8, (winc->firmwareVersion>>4)&15, winc->firmwareVersion&15, minDriverVersion>>8, (minDriverVersion>>4)&15, minDriverVersion&15, WincDriverVersion>>8, (WincDriverVersion>>4)&15, WincDriverVersion&15);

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

void wincRequestRssi(Winc *winc) {
	winc->rssiRequestTime=ktimeGetMonotonicMs();
	uint32_t addr;
	if (!wincSendBegin(winc, WincHifGroupWifi, WincHifOpWifiReqCurrentRssi, 0, &addr) || !wincSendEnd(winc, addr))
		kernelLog(LogTypeWarning, logP("winc: could not request signal strength\n"));
}

bool wincHandleMessage(Winc *winc, uint8_t group, uint8_t opcode, uint32_t addr, uint16_t len) {
	if (group==WincHifGroupIp)
		return wincHandleSocketMessage(winc, opcode, addr, len);

	uint8_t data[8];

	if (group==WincHifGroupWifi && opcode==WincHifOpWifiSysTime && len>=8 && wincReadBlock(winc, addr, data, 8)) {
		// Set the kernel's real time (if the module's time looks sensible - it is 0 until SNTP has worked)
		KDate date={.year=(((uint16_t)data[1])<<8)|data[0], .month=data[2], .day=data[3], .hour=data[4], .minute=data[5], .second=data[6], .ms=0};
		if (date.year>=2020 && date.year<2200 && date.month>=1 && date.month<=12 && date.day>=1 && date.day<=31 && date.hour<24 && date.minute<60 && date.second<60) {
			ktimeSetRealMs(ktimeDateToTimeMs(&date));
			kernelLog(LogTypeInfo, logP("winc: set real time from network to %04"PRIu32"-%02u-%02u %02u:%02u:%02u UTC\n"), date.year, date.month, date.day, date.hour, date.minute, date.second);
		}
	} else if (group==WincHifGroupWifi && opcode==WincHifOpWifiConStateChanged && len>=4 && wincReadBlock(winc, addr, data, 4)) {
		if (data[0]==1) {
			winc->wifiState=WincWifiStateConnected;
			winc->wifiError=0;
			kernelLog(LogTypeInfo, logP("winc: connected\n"));
		} else {
			winc->wifiState=WincWifiStateDisconnected;
			winc->wifiError=data[1];
			winc->rssi=0;
			memset(winc->ipAddress, 0, sizeof(winc->ipAddress));
			if (winc->sockets!=NULL)
				wincSocketsCloseAll(winc, false); // so that readers see end of file
			kernelLog(LogTypeInfo, logP("winc: disconnected (error %u)\n"), data[1]);
		}
	} else if (group==WincHifGroupWifi && opcode==WincHifOpWifiRespCurrentRssi && len>=1 && wincReadBlock(winc, addr, data, 2)) { // (block reads must be at least 2 bytes)
		if (winc->wifiState==WincWifiStateConnected || winc->wifiState==WincWifiStateOnline)
			winc->rssi=(int8_t)data[0];
	} else if (group==WincHifGroupWifi && opcode==WincHifOpWifiDhcpConf && len>=4 && wincReadBlock(winc, addr, data, 4)) {
		memcpy(winc->ipAddress, data, 4); // already in network order
		winc->wifiState=WincWifiStateOnline;
		wincRequestRssi(winc);
		kernelLog(LogTypeInfo, logP("winc: got IP address %u.%u.%u.%u\n"), data[0], data[1], data[2], data[3]);
	} else
		kernelLog(LogTypeInfo, logP("winc: ignoring message group=%u opcode=%u len=%u\n"), group, opcode, len);

	return true;
}

bool wincHandleSocketMessage(Winc *winc, uint8_t opcode, uint32_t addr, uint16_t len) {
	uint8_t data[16];

	// No sockets? Then nothing to do
	WincSockets *sockets=winc->sockets;
	if (sockets==NULL)
		return true;

	switch(opcode) {
		case WincHifOpSocketDnsResolve: {
			// Read IP address (after the 64 byte host name), and pass to the socket or ping waiting for it
			if (len<68 || !wincReadBlock(winc, addr+64, data, 4))
				break;
			bool found=(data[0]!=0 || data[1]!=0 || data[2]!=0 || data[3]!=0);
			if (sockets->pingState==WincPingStateResolving) {
				kernelLog(LogTypeInfo, logP("winc: ping DNS lookup gave %u.%u.%u.%u\n"), data[0], data[1], data[2], data[3]);
				memcpy(sockets->pingIp, data, 4);
				if (!found || !wincPingSend(winc)) {
					sockets->pingState=WincPingStateDone;
					sockets->pingError=(found ? WincPingErrorUnreachable : WincPingErrorHostNotFound);
				}
				break;
			}
			for(uint8_t i=0; i<WincSocketsMax; ++i) {
				WincSocket *socket=&winc->sockets->sockets[i];
				if (socket->sessionId==0 || socket->state!=WincSocketStateResolving)
					continue;
				if (!found) {
					kernelLog(LogTypeInfo, logP("winc: socket %u DNS lookup failed\n"), i);
					socket->state=WincSocketStateClosed;
					socket->error=-1;
				} else {
					kernelLog(LogTypeInfo, logP("winc: socket %u DNS lookup gave %u.%u.%u.%u\n"), i, data[0], data[1], data[2], data[3]);
					memcpy(socket->ip, data, 4);
					socket->state=WincSocketStateConnectNeeded;
				}
				break;
			}
		} break;
		case WincHifOpSocketConnect:
		case WincHifOpSslConnect:
		case WincHifOpSocketBind: {
			// All three replies start with the socket then the status (an error code, or 0 on success) - connect's then give the data offset for sends
			if (len<4 || !wincReadBlock(winc, addr, data, 4))
				break;
			WincSocket *socket=wincSocketGetByModuleId(winc, data[0]);
			if (socket==NULL || socket->state!=WincSocketStateConnecting || wincSocketIsOutgoing(socket)!=(opcode!=WincHifOpSocketBind)) // (firmware 19.5.2 answers a TLS connect with the plain connect opcode)
				break;
			if (wincSocketIsTls(socket)) {
				socket->tlsDataOffset=((((uint16_t)data[3])<<8)|data[2])-WincHifHeaderSize;
				kernelLog(LogTypeInfo, logP("winc: TLS connect status %i, data offset %u\n"), (int8_t)data[1], socket->tlsDataOffset);
			}
			uint8_t index=socket-sockets->sockets;
			if (data[1]==0 && socket->kind==WincSocketKindListener) {
				// Bound - now listen (the listen reply is handled below)
				uint8_t payload[4]={socket->moduleId, WincListenBacklog, socket->sessionId&0xFF, socket->sessionId>>8};
				if (!wincSocketSendSimple(winc, WincHifOpSocketListen, payload, sizeof(payload))) {
					socket->state=WincSocketStateClosed;
					socket->error=-1;
				}
			} else if (data[1]==0) {
				socket->state=WincSocketStateConnected;
				kernelLog(LogTypeInfo, logP("winc: socket %u connected\n"), index);
			} else {
				socket->state=WincSocketStateClosed;
				socket->error=(int8_t)data[1];
				kernelLog(LogTypeInfo, logP("winc: socket %u could not connect (error %i)\n"), index, socket->error);
			}
		} break;
		case WincHifOpSocketListen: {
			if (len<4 || !wincReadBlock(winc, addr, data, 4))
				break;
			WincSocket *socket=wincSocketGetByModuleId(winc, data[0]);
			if (socket==NULL || socket->state!=WincSocketStateConnecting || socket->kind!=WincSocketKindListener)
				break;
			if (data[1]==0)
				socket->state=WincSocketStateConnected;
			else {
				socket->state=WincSocketStateClosed;
				socket->error=(int8_t)data[1];
			}
			kernelLog(LogTypeInfo, logP("winc: socket %u listen status %i\n"), (uint8_t)(socket-sockets->sockets), (int8_t)data[1]);
		} break;
		case WincHifOpSocketAccept: {
			// Reply: address of the other end, listening socket, new socket, data offset
			if (len<12 || !wincReadBlock(winc, addr, data, 12))
				break;
			WincSocket *listener=wincSocketGetByModuleId(winc, data[8]);
			int8_t moduleId=(int8_t)data[9];
			if (moduleId<0 || moduleId>=WincSocketTcpModuleCount)
				break;
			// Clashes with a socket of ours which the module does not know about yet? Then that one is moved to another id once this one is set up
			WincSocket *clash=wincSocketGetByModuleId(winc, moduleId);
			bool clashMovable=(clash!=NULL && (clash->state==WincSocketStateResolving || clash->state==WincSocketStateConnectNeeded));
			WincSocket *socket=NULL;
			if (listener!=NULL && listener->kind==WincSocketKindListener && listener->state==WincSocketStateConnected && (clash==NULL || clashMovable)) {
				uint8_t listenerIndex=listener-sockets->sockets;
				socket=wincSocketNew(winc, WincSocketKindAccepted, moduleId, listener->deviceNumber-listenerIndex);
				if (socket!=NULL) {
					socket->listener=listenerIndex;
					socket->port=(((uint16_t)data[2])<<8)|data[3];
					memcpy(socket->ip, data+4, 4);
					socket->state=WincSocketStateConnected;
					kernelLog(LogTypeInfo, logP("winc: socket %u accepted %u.%u.%u.%u as socket %u\n"), listenerIndex, data[4], data[5], data[6], data[7], (uint8_t)(socket-sockets->sockets));
					if (clashMovable) {
						clash->moduleId=WincSocketInvalid;
						clash->moduleId=wincSocketPickModuleId(winc, false);
					}
				}
			}
			if (socket==NULL) {
				// Cannot take it (e.g. no free sockets) - close it
				kernelLog(LogTypeInfo, logP("winc: rejecting accepted connection\n"));
				uint8_t payload[4]={moduleId, 0, 0, 0};
				wincSocketSendSimple(winc, WincHifOpSocketClose, payload, sizeof(payload));
			}
		} break;
		case WincHifOpSocketRecv:
		case WincHifOpSslRecv:
		case WincHifOpSocketRecvFrom: {
			if (len<16 || !wincReadBlock(winc, addr, data, 16))
				break;
			WincSocket *socket=wincSocketGetByModuleId(winc, data[12]);
			uint16_t sessionId=(((uint16_t)data[15])<<8)|data[14];
			if (socket==NULL || socket->sessionId!=sessionId)
				break; // stale (e.g. socket since closed)
			uint8_t index=socket-sockets->sockets;
			socket->recvPending=0;
			int16_t status=(int16_t)((((uint16_t)data[9])<<8)|data[8]);
			uint16_t offset=(((uint16_t)data[11])<<8)|data[10];
			if (status>0 && offset+(uint16_t)status<=len) {
				// Keep message until the data has been read by the user (via wincSocketFsFunctor), to avoid needing a buffer for it
				socket->rxAddr=addr+offset;
				socket->rxRemaining=status;
				sockets->rxHeldSocket=index;
				return false;
			} else if (status==WincSocketTimeoutError || (wincSocketIsUdp(socket) && status==0)) {
				// Nothing received yet (or an empty datagram) - another recv request will be sent by wincSocketsUpdate
			} else if (socket->state==WincSocketStateConnected) {
				// Closed by the other end (or an error - but the module reports even a normal close by the other end as 'connection aborted')
				socket->state=WincSocketStateClosed;
				socket->error=(status<0 && status!=WincSocketConnAbortedError ? status : 0);
				kernelLog(LogTypeInfo, logP("winc: socket %u closed (status %i)\n"), index, status);
			}
		} break;
		case WincHifOpSocketSend:
		case WincHifOpSslSend:
		case WincHifOpSocketSendTo: {
			// Reply: socket, unused, 16 bit sent bytes (or negative error), 16 bit session id
			if (len<6 || !wincReadBlock(winc, addr, data, 6))
				break;
			int16_t sent=(int16_t)((((uint16_t)data[3])<<8)|data[2]);
			WincSocket *socket=wincSocketGetByModuleId(winc, data[0]);
			if (socket!=NULL && socket->sessionId==((((uint16_t)data[5])<<8)|data[4]) && socket->sendsPending>0)
				--socket->sendsPending;
			if (sent<0)
				kernelLog(LogTypeInfo, logP("winc: socket (module id %u) send failed (error %i)\n"), data[0], sent);
		} break;
		case WincHifOpPing: {
			// Reply: IP address, private value, 32 bit round trip time, success and fail counts, error
			if (len<20 || !wincReadBlock(winc, addr+4, data, 16))
				break;
			if (sockets->pingState!=WincPingStateWaiting || data[0]!=sockets->pingSeq)
				break;
			uint32_t rtt=((uint32_t)data[4])|(((uint32_t)data[5])<<8)|(((uint32_t)data[6])<<16)|(((uint32_t)data[7])<<24);
			sockets->pingRttMs=(rtt>0xFFFFu ? 0xFFFFu : rtt);
			sockets->pingError=data[12];
			sockets->pingState=WincPingStateDone;
			kernelLog(LogTypeInfo, logP("winc: ping reply (error %u, time %"PRIu32"ms)\n"), data[12], rtt);
		} break;
		default:
			kernelLog(LogTypeInfo, logP("winc: ignoring socket message opcode=%u len=%u\n"), opcode, len);
		break;
	}

	return true;
}

void wincMessageDone(Winc *winc) {
	if (winc->sockets!=NULL)
		winc->sockets->rxHeldSocket=WincSocketInvalid;

	uint32_t ctrl;
	if (wincReadReg(winc, WincRegHostRxCtrl0, &ctrl))
		wincWriteReg(winc, WincRegHostRxCtrl0, ctrl|2);
}

void wincSocketsUpdate(Winc *winc) {
	if (winc->sockets==NULL)
		return;

	for(uint8_t i=0; i<WincSocketsMax; ++i) {
		WincSocket *socket=&winc->sockets->sockets[i];
		if (socket->sessionId==0)
			continue;

		uint8_t moduleId=socket->moduleId;
		bool udp=wincSocketIsUdp(socket);
		if (socket->state==WincSocketStateConnectNeeded) {
			// Send connect request for TCP, or bind for listeners (to the port given) and UDP (to a local port picked from the ephemeral range using the session id, so it differs from recent sockets)
			uint8_t payload[12]={2, 0, socket->port>>8, socket->port&0xFF, socket->ip[0], socket->ip[1], socket->ip[2], socket->ip[3], moduleId, socket->tlsFlags, socket->sessionId&0xFF, socket->sessionId>>8};
			if (udp) {
				uint16_t localPort=WincUdpLocalPortBase+(socket->sessionId&0x3FFF);
				payload[2]=localPort>>8;
				payload[3]=localPort&0xFF;
			}
			if (!wincSocketIsOutgoing(socket))
				memset(payload+4, 0, 4); // any local address
			if (wincSocketSendSimple(winc, (wincSocketIsTls(socket) ? WincHifOpSslConnect : (socket->kind==WincSocketKindTcp ? WincHifOpSocketConnect : WincHifOpSocketBind)), payload, sizeof(payload)))
				socket->state=WincSocketStateConnecting;
		} else if (socket->state==WincSocketStateConnected && socket->kind!=WincSocketKindListener && !socket->recvPending && socket->rxRemaining==0) {
			// Ask for more data (with no timeout)
			uint8_t payload[8]={0xFF, 0xFF, 0xFF, 0xFF, moduleId, 0, socket->sessionId&0xFF, socket->sessionId>>8};
			if (wincSocketSendSimple(winc, (udp ? WincHifOpSocketRecvFrom : (wincSocketIsTls(socket) ? WincHifOpSslRecv : WincHifOpSocketRecv)), payload, sizeof(payload)))
				socket->recvPending=1;
		}
	}
}

void wincSocketsCloseAll(Winc *winc, bool removeFiles) {
	for(uint8_t i=0; i<WincSocketsMax; ++i) {
		WincSocket *socket=&winc->sockets->sockets[i];
		if (socket->sessionId==0)
			continue;
		if (removeFiles) {
			char path[12];
			wincSocketMakePath(path, socket->deviceNumber, wincSocketIsUdp(socket));
			kernelFsFileDelete(path);
			socket->sessionId=0;
			socket->state=WincSocketStateFree;
		} else if (socket->state!=WincSocketStateClosed) {
			socket->state=WincSocketStateClosed;
			socket->error=0;
		}
	}
}

WincSocket *wincSocketGet(const Winc *winc, uint8_t index) {
	if (winc->sockets==NULL || index>=WincSocketsMax || winc->sockets->sockets[index].sessionId==0)
		return NULL;
	return &winc->sockets->sockets[index];
}

WincSocket *wincSocketGetByModuleId(const Winc *winc, uint8_t moduleId) {
	if (winc->sockets==NULL)
		return NULL;
	for(uint8_t i=0; i<WincSocketsMax; ++i) {
		WincSocket *socket=&winc->sockets->sockets[i];
		if (socket->sessionId!=0 && socket->moduleId==moduleId)
			return socket;
	}
	return NULL;
}

uint8_t wincSocketPickModuleId(const Winc *winc, bool udp) {
	// TCP ids are picked from the top down, as the module seems to pick ids for accepted connections from the bottom up
	for(uint8_t i=0; i<(udp ? WincSocketUdpModuleCount : WincSocketTcpModuleCount); ++i) {
		uint8_t id=(udp ? WincSocketUdpModuleBase+i : WincSocketTcpModuleCount-1-i);
		if (wincSocketGetByModuleId(winc, id)==NULL)
			return id;
	}
	return WincSocketInvalid; // cannot happen as we have fewer sockets than the module
}

WincSocket *wincSocketNew(Winc *winc, uint8_t kind, uint8_t moduleId, uint8_t deviceNumberBase) {
	WincSockets *sockets=winc->sockets;

	// Find a free socket
	uint8_t index;
	for(index=0; index<WincSocketsMax; ++index)
		if (sockets->sockets[index].sessionId==0)
			break;
	if (index==WincSocketsMax) {
		kernelLog(LogTypeInfo, logP("winc: could not open socket - all %u in use\n"), WincSocketsMax);
		return NULL;
	}
	WincSocket *socket=&sockets->sockets[index];

	// Add device file
	char path[12];
	wincSocketMakePath(path, deviceNumberBase+index, kind==WincSocketKindUdp);
	if (!kernelFsAddCharacterDeviceFile(kstrC(path), &wincSocketFsFunctor, socket, true, true)) {
		kernelLog(LogTypeWarning, logP("winc: could not open socket - could not add device file %s\n"), path);
		return NULL;
	}

	// Initialise socket (picking module id before setting the session id, so this socket is not seen as using one)
	if (moduleId==WincSocketInvalid)
		moduleId=wincSocketPickModuleId(winc, kind==WincSocketKindUdp);
	memset(socket, 0, sizeof(WincSocket));
	socket->winc=winc;
	socket->deviceNumber=deviceNumberBase+index;
	socket->kind=kind;
	socket->moduleId=moduleId;
	socket->listener=WincSocketInvalid;
	if (++sockets->nextSessionId==0)
		++sockets->nextSessionId;
	socket->sessionId=sockets->nextSessionId;

	return socket;
}

WincSocket *wincSocketListenerFindAccepted(const Winc *winc, uint8_t listenerIndex) {
	for(uint8_t i=0; i<WincSocketsMax; ++i) {
		WincSocket *socket=&winc->sockets->sockets[i];
		if (socket->sessionId!=0 && socket->listener==listenerIndex)
			return socket;
	}
	return NULL;
}

bool wincSocketsAlloc(Winc *winc) {
	if (winc->sockets!=NULL)
		return true;
	winc->sockets=malloc(sizeof(WincSockets));
	if (winc->sockets==NULL) {
		kernelLog(LogTypeWarning, logP("winc: no RAM for socket table\n"));
		return false;
	}
	memset(winc->sockets, 0, sizeof(WincSockets));
	winc->sockets->rxHeldSocket=WincSocketInvalid;
	return true;
}

bool wincDnsBusy(const Winc *winc) {
	if (winc->sockets==NULL)
		return false;
	if (winc->sockets->pingState==WincPingStateResolving)
		return true;
	for(uint8_t i=0; i<WincSocketsMax; ++i)
		if (winc->sockets->sockets[i].sessionId!=0 && winc->sockets->sockets[i].state==WincSocketStateResolving)
			return true;
	return false;
}

bool wincPingSend(Winc *winc) {
	WincSockets *sockets=winc->sockets;
	const uint8_t *ip=sockets->pingIp;
	++sockets->pingSeq;
	uint8_t payload[12]={ip[0], ip[1], ip[2], ip[3], sockets->pingSeq, 0, 0, 0, 1, 0, WincPingTtl, 0}; // sequence number as the private value, count of 1
	if (!wincSocketSendSimple(winc, WincHifOpPing, payload, sizeof(payload)))
		return false;
	sockets->pingState=WincPingStateWaiting;
	sockets->pingStartMs=ktimeGetMonotonicMs();
	return true;
}

bool wincSocketSendSimple(Winc *winc, uint8_t opcode, const uint8_t *payload, uint16_t len) {
	uint32_t addr;
	if (!wincSendBegin(winc, WincHifGroupIp, opcode, len, &addr) || !wincWriteBlock(winc, addr+WincHifHeaderSize, payload, len) || !wincSendEnd(winc, addr)) {
		kernelLog(LogTypeWarning, logP("winc: could not send socket request %u\n"), opcode);
		return false;
	}
	return true;
}

bool wincParseIp(const char *str, uint8_t ip[4]) {
	// Parse dotted quad, e.g. 192.168.0.1
	for(uint8_t i=0; i<4; ++i) {
		if (*str<'0' || *str>'9')
			return false;
		uint16_t value=0;
		while(*str>='0' && *str<='9') {
			value=value*10+(*str++-'0');
			if (value>255)
				return false;
		}
		ip[i]=value;
		if (i<3 && *str++!='.')
			return false;
	}
	return (*str=='\0');
}

void wincSocketMakePath(char *path, uint8_t deviceNumber, bool udp) {
	if (udp)
		kstrStrcpy(path, kstrP("/dev/udp"));
	else
		kstrStrcpy(path, kstrP("/dev/tcp"));
	char *end=path+8;
	if (deviceNumber>=10)
		*end++='0'+deviceNumber/10;
	*end++='0'+deviceNumber%10;
	*end='\0';
}

uint32_t wincSocketFsFunctor(KernelFsDeviceFunctorType type, void *userData, uint8_t *data, KernelFsFileOffset len, KernelFsFileOffset addr) {
	WincSocket *socket=(WincSocket *)userData;
	Winc *winc=socket->winc;
	uint8_t index=socket-winc->sockets->sockets;
	(void)addr;

	switch(type) {
		case KernelFsDeviceFunctorTypeCommonFlush:
			return true;
		break;
		case KernelFsDeviceFunctorTypeCharacterCanRead:
			// Listener: an accepted connection waiting to be taken
			if (socket->kind==WincSocketKindListener)
				return (wincSocketListenerFindAccepted(winc, index)!=NULL || socket->state==WincSocketStateClosed);
			// Data waiting, or closed (in which case a read gives end of file)
			return (socket->cachePos<socket->cacheLen || socket->rxRemaining>0 || socket->state==WincSocketStateClosed);
		break;
		case KernelFsDeviceFunctorTypeCharacterRead: {
			// Listener: give device number of an accepted connection (which the reader then owns)
			if (socket->kind==WincSocketKindListener) {
				WincSocket *accepted=wincSocketListenerFindAccepted(winc, index);
				if (accepted==NULL)
					return -1;
				accepted->listener=WincSocketInvalid;
				return accepted->deviceNumber;
			}

			// Refill cache if needed
			if (socket->cachePos>=socket->cacheLen) {
				if (socket->rxRemaining==0)
					return -1;

				// Read from the module (at least 2 bytes - the cache is big enough to read one too many)
				uint8_t count=(socket->rxRemaining<WincSocketCacheSize ? socket->rxRemaining : WincSocketCacheSize);
				if (!wincReadBlock(winc, socket->rxAddr, socket->cache, (count<2 ? 2 : count)))
					return -1;
				socket->cacheLen=count;
				socket->cachePos=0;
				socket->rxAddr+=count;
				socket->rxRemaining-=count;

				// Finished with the received message? Then tell the module (and ask for more data - done by wincSocketsUpdate)
				if (socket->rxRemaining==0 && winc->sockets->rxHeldSocket==index) {
					wincMessageDone(winc);
					wincSocketsUpdate(winc);
				}
			}
			return socket->cache[socket->cachePos++];
		} break;
		case KernelFsDeviceFunctorTypeCharacterCanWrite:
			// Connected and not too many sends waiting for replies, or closed (in which case writes fail rather than waiting forever)
			// (if any socket's received data is being held then the module cannot reply to sends until it is read, so do not wait for those replies)
			if (socket->kind==WincSocketKindListener)
				return true;
			return ((socket->state==WincSocketStateConnected && (socket->sendsPending<WincSendsPendingMax || winc->sockets->rxHeldSocket!=WincSocketInvalid)) || socket->state==WincSocketStateClosed);
		break;
		case KernelFsDeviceFunctorTypeCharacterWrite: {
			if (socket->state!=WincSocketStateConnected || socket->kind==WincSocketKindListener || len==0)
				return 0;
			if (len>WincSendMax)
				len=WincSendMax;

			// Send request: header, then data at offset 80 (data must be written at least 2 bytes at a time)
			uint32_t msgAddr;
			bool udp=wincSocketIsUdp(socket);
			bool tls=wincSocketIsTls(socket);
			uint16_t dataOffset=(udp ? WincSendToDataOffset : (tls ? socket->tlsDataOffset : WincSendDataOffset));
			if (!wincSendBegin(winc, WincHifGroupIp, (udp ? WincHifOpSocketSendTo : (tls ? WincHifOpSslSend : WincHifOpSocketSend))|WincHifOpDataFlag, dataOffset+len, &msgAddr))
				return 0;
			uint32_t payloadAddr=msgAddr+WincHifHeaderSize;
			uint8_t header[16]={socket->moduleId, 0, len&0xFF, len>>8, 2, 0, socket->port>>8, socket->port&0xFF, socket->ip[0], socket->ip[1], socket->ip[2], socket->ip[3], socket->sessionId&0xFF, socket->sessionId>>8, 0, 0}; // destination address for sendto (UDP)
			if (!udp)
				memset(header+4, 0, 8);
			bool result=wincWriteBlock(winc, payloadAddr, header, sizeof(header));
			if (len>=2)
				result=result && wincWriteBlock(winc, payloadAddr+dataOffset, data, len);
			else {
				uint8_t pair[2]={data[0], 0};
				result=result && wincWriteBlock(winc, payloadAddr+dataOffset, pair, 2);
			}
			if (!result || !wincSendEnd(winc, msgAddr))
				return 0;
			++socket->sendsPending;
			return len;
		} break;
		default:
		break;
	}

	return 0;
}

bool wincSendBegin(Winc *winc, uint8_t group, uint8_t opcode, uint16_t len, uint32_t *addr) {
	len+=WincHifHeaderSize;

	// Ask the module for a buffer
	if (!wincWriteReg(winc, WincRegState, ((uint32_t)group)|(((uint32_t)opcode)<<8)|(((uint32_t)len)<<16)) || !wincWriteReg(winc, WincRegHostRxCtrl2, 2)) {
		kernelLog(LogTypeWarning, logP("winc: could not request buffer to send message\n"));
		return false;
	}

	// Wait for it to be allocated
	*addr=0;
	for(uint16_t i=0; i<1000; ++i) {
		uint32_t value;
		if (!wincReadReg(winc, WincRegHostRxCtrl2, &value) || (!(value&2) && !wincReadReg(winc, WincRegHostRxCtrl4, addr))) {
			kernelLog(LogTypeWarning, logP("winc: could not read buffer state to send message\n"));
			return false;
		}
		if (!(value&2))
			break;
		if (i>=500)
			ktimeDelayMs(1);
	}
	if (*addr==0) {
		kernelLog(LogTypeWarning, logP("winc: could not get buffer to send message\n"));
		return false;
	}

	// Write header
	uint8_t header[4]={group, opcode&~WincHifOpDataFlag, len&0xFF, len>>8};
	if (!wincWriteBlock(winc, *addr, header, sizeof(header))) {
		kernelLog(LogTypeWarning, logP("winc: could not write message header to %"PRIx32"\n"), *addr);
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
			kernelLog(LogTypeInfo, logP("winc: bad block write response %02X %02X\n"), response0, response1);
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
