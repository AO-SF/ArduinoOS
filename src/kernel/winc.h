#ifndef WINC_H
#define WINC_H

// Driver for the Microchip/Atmel ATWINC1500 WiFi module (e.g. the Adafruit ATWINC1500 breakout), which is connected via the SPI bus.
// The module runs its own WiFi and TCP/IP stack - the host sends it commands over SPI.
// Written from the protocol as used by Microchip's WINC host driver (as found in the Arduino WiFi101 library), but much reduced to suit the Arduino's RAM.

#include <stdbool.h>
#include <stdint.h>

#define WincChipIdNone 0

#define WincSsidMax 32 // max SSID length (not including terminator)
#define WincPasswordMax 64 // max WPA password length (not including terminator), 8-63 characters or 64 hex digits

typedef enum {
	WincWifiStateDisconnected,
	WincWifiStateConnecting, // connect request sent
	WincWifiStateConnected, // joined network, waiting for an IP address (DHCP)
	WincWifiStateOnline, // joined network and have IP address
} WincWifiState;

#define WincSocketsMax 2 // TCP sockets per module (each is exposed as a character device file /dev/tcpN while open)
#define WincSocketInvalid 255
#define WincHostMax 63 // max hostname length (not including terminator)

typedef enum {
	WincSocketStateFree,
	WincSocketStateResolving, // waiting for DNS lookup
	WincSocketStateConnectNeeded, // have IP address, connect request not yet sent
	WincSocketStateConnecting, // connect request sent
	WincSocketStateConnected,
	WincSocketStateClosed, // closed by the other end (or failed), reads give end of file
} WincSocketState;

typedef struct WincSockets WincSockets;

typedef struct {
	uint8_t slaveSelectPin, resetPin, enablePin, interruptPin;
	uint8_t crcOff; // the SPI protocol starts with CRC7 on commands - we turn it off during init
	uint32_t chipId; // WincChipIdNone if init failed
	uint16_t firmwareVersion; // (major<<8)|(minor<<4)|patch, as reported by the module once its firmware has started
	uint8_t macAddress[6];
	uint8_t wifiState; // WincWifiState
	uint8_t wifiError; // error code from the module for the last failed connection (or disconnection), 0 if none
	uint8_t ipAddress[4];
	WincSockets *sockets; // malloc'd when the first socket is opened
} Winc;

// Resets the module (using the reset and enable pins), sets up the SPI protocol, checks the chip id, then starts the module's firmware and reads its version and MAC address, returning true on success.
// Blocks for up to a few seconds while the firmware starts.
// All pins should already be outputs. Grabs the SPI bus lock while working.
bool wincInit(Winc *winc, uint8_t slaveSelectPin, uint8_t resetPin, uint8_t enablePin, uint8_t interruptPin);

// Powers the module down (enable and reset pins low).
void wincQuit(Winc *winc);

uint32_t wincGetChipId(const Winc *winc); // returns WincChipIdNone if not initialised
uint16_t wincGetFirmwareVersion(const Winc *winc); // (major<<8)|(minor<<4)|patch

// Handles any messages from the module (it signals these on the interrupt pin), should be called regularly.
void wincTick(Winc *winc);

// Asks the module to join the given network - progress can be followed with wincGetWifiState (connecting, then connected, then online once an IP address has been given via DHCP, or back to disconnected on failure).
// ssid should be 1-32 characters, password NULL or empty for an open network, otherwise 8-63 characters (WPA passphrase) or 64 hex digits (WPA key).
// Returns false if the arguments are bad or the request could not be sent.
bool wincConnect(Winc *winc, const char *ssid, const char *password);
bool wincDisconnect(Winc *winc);

WincWifiState wincGetWifiState(const Winc *winc);
uint8_t wincGetWifiError(const Winc *winc);
const uint8_t *wincGetIpAddress(const Winc *winc); // 4 bytes, all 0 unless online

// Opens a TCP connection to the given host (a name, looked up with DNS, or a dotted IP address) and port, which is exposed as a character device file /dev/tcpN (where N is deviceNumberBase plus the socket's index).
// Returns N, or WincSocketInvalid on failure (e.g. not online, no free sockets, bad host). Connecting continues in the background - until connected, reads and writes on the file wait.
// Once the connection closes or fails, reads give end of file (use wincTcpGetStatus to tell these apart).
uint8_t wincTcpOpen(Winc *winc, const char *host, uint16_t port, uint8_t deviceNumberBase);
bool wincTcpClose(Winc *winc, uint8_t index); // index is N minus deviceNumberBase, also removes the device file
uint16_t wincTcpGetStatus(const Winc *winc, uint8_t index); // WincSocketState in the low byte, error code (as an int8_t, from the module, or -1 for a failed DNS lookup) in the high byte

#endif
