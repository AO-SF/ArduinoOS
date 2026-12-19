#ifndef HWDEVICE_H
#define HWDEVICE_H

#include <stdbool.h>
#include <stdint.h>

#define HwDevicePinsMax 8 // max pins per HW device (not including general pins such as those used by the SPI bus)

typedef enum {
	HwDeviceTypeUnused,
	HwDeviceTypeKeypad, // a 4x4 keypad with 0-9 and A-F
	HwDeviceTypeSdCardReader,
	HwDeviceTypeDht22, // DHT22 moisture and humidity sensor
	HwDeviceTypeWinc1500, // ATWINC1500 WiFi module (SPI)
} HwDeviceType;
#define HwDeviceTypeBits 3

typedef uint8_t HwDeviceId;
#define HwDeviceIdMax 4

void hwDeviceInit(void); // should be one of the very first things to be called during kernelBoot (used to ensure pins are output and have the correct state asap)
void hwDeviceTick(void); // ticks all hardware devices which need it

bool hwDeviceRegister(HwDeviceId id, HwDeviceType type, const uint8_t *pins); // number of entries in pins array should be equal to hwDeviceTypeGetPinCount
void hwDeviceDeregister(HwDeviceId id);

HwDeviceType hwDeviceGetType(HwDeviceId id);
uint8_t hwDeviceGetPins(HwDeviceId id, uint8_t pins[HwDevicePinsMax]); // fills pins with the device's pins (PinInvalid for unused entries), returning how many it uses (0 if bad id or unused)
uint8_t hwDeviceGetPinN(HwDeviceId id, unsigned n); // returns PinInvalid on failure (bad id or n too large for device type)

uint8_t hwDeviceKeypadGetRowPin(HwDeviceId id, unsigned n); // n<4
uint8_t hwDeviceKeypadGetColumnPin(HwDeviceId id, unsigned n); // n<4
bool hwDeviceKeypadMount(HwDeviceId id, const char *mountPoint);
void hwDeviceKeypadUnmount(HwDeviceId id);

uint8_t hwDeviceSdCardReaderGetSlaveSelectPin(HwDeviceId id); // returns PinInvalid on failure (bad id)
bool hwDeviceSdCardReaderMount(HwDeviceId id, const char *mountPoint);
void hwDeviceSdCardReaderUnmount(HwDeviceId id);

uint8_t hwDeviceDht22GetPowerPin(HwDeviceId id); // returns PinInvalid on failure (bad id)
uint8_t hwDeviceDht22GetDataPin(HwDeviceId id); // returns PinInvalid on failure (bad id)
int16_t hwDeviceDht22GetTemperature(HwDeviceId id);
int16_t hwDeviceDht22GetHumidity(HwDeviceId id);
uint32_t hwDeviceDht22GetLastReadTime(HwDeviceId id);

uint32_t hwDeviceWinc1500GetChipId(HwDeviceId id); // returns 0 on failure (bad id)
bool hwDeviceWinc1500Connect(HwDeviceId id, const char *ssid, const char *password); // see wincConnect
bool hwDeviceWinc1500Disconnect(HwDeviceId id);
uint16_t hwDeviceWinc1500GetStatus(HwDeviceId id); // WincWifiState in the low byte, error code of the last failed connection in the high byte (0 if bad id)
bool hwDeviceWinc1500GetIpAddr(HwDeviceId id, uint8_t ip[4]);
int8_t hwDeviceWinc1500GetRssi(HwDeviceId id); // see wincGetRssi, 0 if bad id
uint16_t hwDeviceWinc1500TcpOpen(HwDeviceId id, const char *host, uint16_t port); // returns N for the device file /dev/tcpN (each slot has its own range), or 0xFFFF on failure
uint16_t hwDeviceWinc1500TlsOpen(HwDeviceId id, const char *host, uint16_t port, uint16_t flags); // as TcpOpen but over TLS, using the module's own TLS - flags bit 0 skips checking the server's certificate
uint16_t hwDeviceWinc1500TcpListen(HwDeviceId id, uint16_t port); // as TcpOpen but listens for connections (see wincTcpListen)
uint16_t hwDeviceWinc1500UdpOpen(HwDeviceId id, const char *host, uint16_t port); // as TcpOpen but for UDP, and the file is /dev/udpN
bool hwDeviceWinc1500PingStart(HwDeviceId id, const char *host); // see wincPingStart
uint16_t hwDeviceWinc1500PingGetStatus(HwDeviceId id, uint8_t ip[4], uint16_t *rttMs); // see wincPingGetStatus, 0 if bad id
bool hwDeviceWinc1500SocketClose(HwDeviceId id, uint16_t deviceNumber);
uint16_t hwDeviceWinc1500SocketGetStatus(HwDeviceId id, uint16_t deviceNumber); // see wincSocketGetStatus, 0 if bad id/number

unsigned hwDeviceTypeGetPinCount(HwDeviceType type); // number of pins that should be contained in the array passed to hwDeviceRegister

#endif
