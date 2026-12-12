#!/bin/sh
# Run at boot. Add lines with e.g. echo sdmount 0 D26 D28 D29 D30 >> /etc/startup

# Mount user's home directory from EEPROM
mount customminifs /dev/eeprom /home
