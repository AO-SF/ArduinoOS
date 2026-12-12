#ifndef SPI_H
#define SPI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef ARDUINO
#include <avr/io.h>
#endif

#include "pins.h"

#define SpiPinMiso PinD50
#define SpiPinMosi PinD51
#define SpiPinSck PinD52
#define SpiPinSlaveSelect PinD53

typedef enum {
	SpiClockSpeedDiv4,
	SpiClockSpeedDiv16,
	SpiClockSpeedDiv64,
	SpiClockSpeedDiv128,
} SpiClockSpeed;

// The default speed, used for /dev/spi and during SD card initialisation (which must be at most 400khz).
// Faster speeds can be set temporarily by a driver which holds the SPI lock (see kernelSpiGrabLock), as releasing the lock restores the default.
#define SpiClockSpeedDefault SpiClockSpeedDiv64 // 250khz with a 16mhz clock

bool spiInit(SpiClockSpeed clockSpeed);
void spiSetClockSpeed(SpiClockSpeed clockSpeed);

// Note: the following functions should only be used directly from kernel space if the SPI bus is 'locked' first - see kernelSpiGrabLock.

uint8_t spiTransmitByte(uint8_t value);

uint8_t spiReadByte(void);

void spiWriteByte(uint8_t value);
void spiWriteStr(const char *str);
void spiWriteBlock(const uint8_t *data, size_t len);

#endif
