#ifndef WINC_H
#define WINC_H

// Driver for the Microchip/Atmel ATWINC1500 WiFi module (e.g. the Adafruit ATWINC1500 breakout), which is connected via the SPI bus.
// The module runs its own WiFi and TCP/IP stack - the host sends it commands over SPI.
// Written from the protocol as used by Microchip's WINC host driver (as found in the Arduino WiFi101 library), but much reduced to suit the Arduino's RAM.

#include <stdbool.h>
#include <stdint.h>

#define WincChipIdNone 0

typedef struct {
	uint8_t slaveSelectPin, resetPin, enablePin;
	uint8_t crcOff; // the SPI protocol starts with CRC7 on commands - we turn it off during init
	uint32_t chipId; // WincChipIdNone if init failed
	uint16_t firmwareVersion; // (major<<8)|(minor<<4)|patch, as reported by the module once its firmware has started
	uint8_t macAddress[6];
} Winc;

// Resets the module (using the reset and enable pins), sets up the SPI protocol, checks the chip id, then starts the module's firmware and reads its version and MAC address, returning true on success.
// Blocks for up to a few seconds while the firmware starts.
// All pins should already be outputs. Grabs the SPI bus lock while working.
bool wincInit(Winc *winc, uint8_t slaveSelectPin, uint8_t resetPin, uint8_t enablePin);

// Powers the module down (enable and reset pins low).
void wincQuit(Winc *winc);

uint32_t wincGetChipId(const Winc *winc); // returns WincChipIdNone if not initialised
uint16_t wincGetFirmwareVersion(const Winc *winc); // (major<<8)|(minor<<4)|patch

#endif
