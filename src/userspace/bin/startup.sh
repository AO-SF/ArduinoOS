#!/bin/sh

# Mount user's home directory from EEPROM
mount customminifs /dev/eeprom /home

# Done
exit

# Example Code

# Register SD card reader in HW device slot 0 and attempt to mount SD card
# (mount it at /media/sd, where man looks for the extras - see man 7 sdcard)
hwreg 0 sdcardreader D26 D28 D29 D30 # register an SD card reader in slot 0 (CS D26, with its own SPI bus: DI D28, DO D29, CLK D30)
hwsdmnt 0 /dev/sd
mount fat /dev/sd /media/sd
