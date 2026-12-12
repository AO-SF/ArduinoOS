#!/bin/sh
# sdmount SLOT CS [DI DO CLK] - registers an SD card reader and mounts the FAT volume in the
# card's first partition at /media/sd (see man 1 sdmount)
hwreg $1 sdcardreader $2 $3 $4 $5
hwsdmnt $1 /dev/sd
mount partition1 /dev/sd /dev/sd1
mount fat /dev/sd1 /media/sd
