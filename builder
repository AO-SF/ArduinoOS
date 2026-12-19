#!/bin/bash

# Stop on the first failure (e.g. a program which does not assemble) rather than building a kernel with missing files
set -e

# Usage: ./builder [arduino] - with 'arduino', volumes which are not useful on the device are left out of flash

# Create mock directories
echo "	Creating mockup directories in tmp..."

rm -rf ./tmp/*
mkdir -p ./tmp

rm -rf ./tmp/progmemdata/*
rm -rf ./tmp/mockups/binmockup/*
rm -rf ./tmp/mockups/usrbinmockup/*
rm -rf ./tmp/mockups/usrnetmockup/*
rm -rf ./tmp/mockups/homemockup/*
rm -rf ./tmp/mockups/etcmockup/*
rm -rf ./tmp/mockups/usrgamesmockup/*
rm -rf ./tmp/mockups/usrlocalmockup/*
rm -rf ./tmp/mockups/extrasmockup/*
rm -rf ./tmp/mockups/usrman1mockup/*
rm -rf ./tmp/mockups/usrman1bmockup/*
rm -rf ./tmp/mockups/usrman2mockup/*
rm -rf ./tmp/mockups/usrman3mockup/*
rm -rf ./tmp/mockups/usrman6mockup/*
rm -rf ./tmp/mockups/usrman7mockup/*
mkdir -p ./tmp/progmemdata
mkdir -p ./tmp/mockups/binmockup
mkdir -p ./tmp/mockups/usrbinmockup
mkdir -p ./tmp/mockups/usrnetmockup
mkdir -p ./tmp/mockups/homemockup
mkdir -p ./tmp/mockups/etcmockup
mkdir -p ./tmp/mockups/usrgamesmockup
mkdir -p ./tmp/mockups/usrlocalmockup
mkdir -p ./tmp/mockups/extrasmockup
mkdir -p ./tmp/mockups/usrman1mockup
mkdir -p ./tmp/mockups/usrman1bmockup
mkdir -p ./tmp/mockups/usrman2mockup
mkdir -p ./tmp/mockups/usrman3mockup
mkdir -p ./tmp/mockups/usrman6mockup
mkdir -p ./tmp/mockups/usrman7mockup

# Fill mock directories
echo "	Creating /bin mockup..."
./bin/aosf-asm ./src/userspace/bin/cat.s ./tmp/mockups/binmockup/cat
./bin/aosf-asm ./src/userspace/bin/cp.s ./tmp/mockups/binmockup/cp
./bin/aosf-asm ./src/userspace/bin/echo.s ./tmp/mockups/binmockup/echo
./bin/aosf-asm ./src/userspace/bin/false.s ./tmp/mockups/binmockup/false
./bin/aosf-asm ./src/userspace/bin/init.s ./tmp/mockups/binmockup/init
./bin/aosf-asm ./src/userspace/bin/kill.s ./tmp/mockups/binmockup/kill
./bin/aosf-asm ./src/userspace/bin/ls.s ./tmp/mockups/binmockup/ls
./bin/aosf-asm ./src/userspace/bin/mkdir.s ./tmp/mockups/binmockup/mkdir
./bin/aosf-asm ./src/userspace/bin/mount.s ./tmp/mockups/binmockup/mount
./bin/aosf-asm ./src/userspace/bin/pwd.s ./tmp/mockups/binmockup/pwd
./bin/aosf-asm ./src/userspace/bin/remount.s ./tmp/mockups/binmockup/remount
./bin/aosf-asm ./src/userspace/bin/rm.s ./tmp/mockups/binmockup/rm
./bin/aosf-asm ./src/userspace/bin/sh.s ./tmp/mockups/binmockup/sh
./bin/aosf-asm ./src/userspace/bin/shutdown.s ./tmp/mockups/binmockup/shutdown
./bin/aosf-asm ./src/userspace/bin/signal.s ./tmp/mockups/binmockup/signal
./bin/aosf-asm ./src/userspace/bin/size.s ./tmp/mockups/binmockup/size
./bin/aosf-asm ./src/userspace/bin/sleep.s ./tmp/mockups/binmockup/sleep
./bin/aosf-asm ./src/userspace/bin/test.s ./tmp/mockups/binmockup/test
./bin/aosf-asm ./src/userspace/bin/true.s ./tmp/mockups/binmockup/true
./bin/aosf-asm ./src/userspace/bin/truncate.s ./tmp/mockups/binmockup/truncate
./bin/aosf-asm ./src/userspace/bin/tty.s ./tmp/mockups/binmockup/tty
./bin/aosf-asm ./src/userspace/bin/unmount.s ./tmp/mockups/binmockup/unmount
./bin/aosf-asm ./src/userspace/bin/yes.s ./tmp/mockups/binmockup/yes
./bin/aosf-asm ./src/userspace/bin/cp.s ./tmp/mockups/binmockup/mv
./bin/aosf-asm ./src/userspace/bin/touch.s ./tmp/mockups/binmockup/touch
./bin/aosf-asm ./src/userspace/bin/clear.s ./tmp/mockups/binmockup/clear
./bin/aosf-asm ./src/userspace/bin/which.s ./tmp/mockups/binmockup/which
./bin/aosf-asm ./src/userspace/bin/df.s ./tmp/mockups/binmockup/df

echo "	Creating /etc mockup..."
cp ./src/userspace/bin/startup.sh ./tmp/mockups/etcmockup/startup
cp ./src/userspace/bin/shutdown.sh ./tmp/mockups/etcmockup/shutdown

echo "	Creating /home mockup..."
./bin/aosf-asm ./src/userspace/bin/fib.s ./tmp/mockups/homemockup/fib
cp ./src/userspace/home/* ./tmp/mockups/homemockup/
./bin/aosf-asm ./src/userspace/bin/bomb.s ./tmp/mockups/homemockup/bomb
./bin/aosf-asm ./src/userspace/bin/blink.s ./tmp/mockups/homemockup/blink
./bin/aosf-asm ./src/userspace/bin/pipetest.s ./tmp/mockups/homemockup/pipetest

echo "	Creating /usr/bin mockup..."
./bin/aosf-asm ./src/userspace/bin/burn.s ./tmp/mockups/usrbinmockup/burn
./bin/aosf-asm ./src/userspace/bin/dht22read.s ./tmp/mockups/usrbinmockup/dht22read
./bin/aosf-asm ./src/userspace/bin/dhtlog.s ./tmp/mockups/usrbinmockup/dhtlog
./bin/aosf-asm ./src/userspace/bin/ed.s ./tmp/mockups/usrbinmockup/ed
./bin/aosf-asm ./src/userspace/bin/factor.s ./tmp/mockups/usrbinmockup/factor
./bin/aosf-asm ./src/userspace/bin/getpin.s ./tmp/mockups/usrbinmockup/getpin
./bin/aosf-asm ./src/userspace/bin/hash.s ./tmp/mockups/usrbinmockup/hash
./bin/aosf-asm ./src/userspace/bin/hexdump.s ./tmp/mockups/usrbinmockup/hexdump
./bin/aosf-asm ./src/userspace/bin/kloglevel.s ./tmp/mockups/usrbinmockup/kloglevel
./bin/aosf-asm ./src/userspace/bin/lsof.s ./tmp/mockups/usrbinmockup/lsof
./bin/aosf-asm ./src/userspace/bin/man.s ./tmp/mockups/usrbinmockup/man
./bin/aosf-asm ./src/userspace/bin/ps.s ./tmp/mockups/usrbinmockup/ps
./bin/aosf-asm ./src/userspace/bin/reset.s ./tmp/mockups/usrbinmockup/reset
cp ./src/userspace/bin/sdmount.sh ./tmp/mockups/usrbinmockup/sdmount
./bin/aosf-asm ./src/userspace/bin/setpin.s ./tmp/mockups/usrbinmockup/setpin
./bin/aosf-asm ./src/userspace/bin/hwdereg.s ./tmp/mockups/usrbinmockup/hwdereg
./bin/aosf-asm ./src/userspace/bin/hwinfo.s ./tmp/mockups/usrbinmockup/hwinfo
./bin/aosf-asm ./src/userspace/bin/hwreg.s ./tmp/mockups/usrbinmockup/hwreg
./bin/aosf-asm ./src/userspace/bin/hwkeypadmnt.s ./tmp/mockups/usrbinmockup/hwkeypadmnt
./bin/aosf-asm ./src/userspace/bin/hwsdmnt.s ./tmp/mockups/usrbinmockup/hwsdmnt
./bin/aosf-asm ./src/userspace/bin/time.s ./tmp/mockups/usrbinmockup/time
./bin/aosf-asm ./src/userspace/bin/uptime.s ./tmp/mockups/usrbinmockup/uptime
./bin/aosf-asm ./src/userspace/bin/watch.s ./tmp/mockups/usrbinmockup/watch
./bin/aosf-asm ./src/userspace/bin/date.s ./tmp/mockups/usrbinmockup/date
./bin/aosf-asm ./src/userspace/bin/fdisk.s ./tmp/mockups/usrbinmockup/fdisk
./bin/aosf-asm ./src/userspace/bin/tree.s ./tmp/mockups/usrbinmockup/tree
./bin/aosf-asm ./src/userspace/bin/wc.s ./tmp/mockups/usrbinmockup/wc
./bin/aosf-asm ./src/userspace/bin/head.s ./tmp/mockups/usrbinmockup/head
./bin/aosf-asm ./src/userspace/bin/tail.s ./tmp/mockups/usrbinmockup/tail
./bin/aosf-asm ./src/userspace/bin/logrange.s ./tmp/mockups/usrbinmockup/logrange
./bin/aosf-asm ./src/userspace/bin/grep.s ./tmp/mockups/usrbinmockup/grep


echo "	Creating /usr/net mockup..."
./bin/aosf-asm ./src/userspace/bin/wifi.s ./tmp/mockups/usrnetmockup/wifi
./bin/aosf-asm ./src/userspace/bin/tcp.s ./tmp/mockups/usrnetmockup/tcp
./bin/aosf-asm ./src/userspace/bin/udp.s ./tmp/mockups/usrnetmockup/udp
./bin/aosf-asm ./src/userspace/bin/ping.s ./tmp/mockups/usrnetmockup/ping
./bin/aosf-asm ./src/userspace/bin/httpget.s ./tmp/mockups/usrnetmockup/httpget
./bin/aosf-asm ./src/userspace/bin/httpd.s ./tmp/mockups/usrnetmockup/httpd
./bin/aosf-asm ./src/userspace/bin/telnetd.s ./tmp/mockups/usrnetmockup/telnetd
echo "	Creating /usr/games mockup..."
cp ./src/userspace/usrgames/* ./tmp/mockups/usrgamesmockup
./bin/aosf-asm ./src/userspace/bin/sokoban.s ./tmp/mockups/usrgamesmockup/sokoban
./bin/aosf-asm ./src/userspace/bin/highlow.s ./tmp/mockups/usrgamesmockup/highlow

echo "	Creating /usr/man mockups..."
cp ./src/userspace/man/1/* ./tmp/mockups/usrman1mockup
cp ./src/userspace/man/2/* ./tmp/mockups/usrman2mockup
cp ./src/userspace/man/3/* ./tmp/mockups/usrman3mockup
cp ./src/userspace/man/6/* ./tmp/mockups/usrman6mockup
cp ./src/userspace/man/7/* ./tmp/mockups/usrman7mockup

# Install packages
# (each sub-directory with an install script - see packages/README; AOSTARGET tells them whether this is the Arduino or PC build)
if [ "$1" == "arduino" ]
then
	export AOSTARGET=arduino
else
	export AOSTARGET=pc
fi
for filename in ./packages/*; do
	if [ -x "$filename/install" ]
	then
		(cd "$filename" && ./install "../../")
	fi
done

# Create the extras folder, to be copied onto an SD card (see man 7 sdcard), holding every man page
echo "	Creating extras folder for SD cards..."
rm -rf ./extras
for section in 1 2 3 6 7
do
	mkdir -p "./extras/man/$section"
	cp ./tmp/mockups/usrman${section}mockup/* "./extras/man/$section/"
done

# and the example data logger web site and startup script (see man 7 sdcard)
cp -r ./src/userspace/www ./extras/www
cp ./src/userspace/bin/datalog.sh ./extras/datalog.sh
# plus any files packages put in the extras mockup (e.g. data files too big for flash)
cp -r ./tmp/mockups/extrasmockup/. ./extras/

# On the Arduino only the man pages listed in src/userspace/man/builtin are built into flash, the rest are only in the extras
if [ "$1" == "arduino" ]
then
	for section in 1 2 3 6 7
	do
		for page in ./tmp/mockups/usrman${section}mockup/*
		do
			if ! grep -qx "$section/$(basename "$page")" ./src/userspace/man/builtin
			then
				rm "$page"
			fi
		done
	done
fi

# Section 1 is too big for one MiniFs volume (32kb), so pages from n to z go in a second one, /usr/man/1b (which man also searches)
for page in ./tmp/mockups/usrman1mockup/[n-z]*
do
	if [ -e "$page" ]
	then
		mv "$page" ./tmp/mockups/usrman1bmockup/
	fi
done

# Build progmem volumes
echo "	Formatting static PROGMEM data files from userspace files and mockups..."

# The assembly library sources (/lib) are only useful for reading on the PC, as there is no assembler
# inside the OS, so they are left out of the Arduino build where they would fill over a quarter of flash.
if [ "$1" != "arduino" ]
then
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/curses" "_lib_curses" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/pin" "_lib_pin" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/dht22" "_lib_dht22" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/int32" "_lib_std_int32" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/io" "_lib_std_io" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/math" "_lib_std_math" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/mem" "_lib_std_mem" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/proc" "_lib_std_proc" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/rand" "_lib_std_rand" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/spi" "_lib_spi" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/str" "_lib_std_str" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/std/time" "_lib_std_time" "./tmp/progmemdata"
	./bin/aosf-minifsbuilder -fcheader "./src/userspace/bin/lib/sys" "_lib_sys" "./tmp/progmemdata"
fi
for section in 1 1b 2 3 6 7
do
	# (a section with no built in pages gets no volume)
	if [ -n "$(ls ./tmp/mockups/usrman${section}mockup)" ]
	then
		./bin/aosf-minifsbuilder -fcheader "./tmp/mockups/usrman${section}mockup" "_usr_man_${section}" "./tmp/progmemdata"
	fi
done
./bin/aosf-minifsbuilder -fcheader "./tmp/mockups/binmockup" "_bin" "./tmp/progmemdata"
./bin/aosf-minifsbuilder -fcheader "./tmp/mockups/usrbinmockup" "_usr_bin" "./tmp/progmemdata"
./bin/aosf-minifsbuilder -fcheader "./tmp/mockups/usrnetmockup" "_usr_net" "./tmp/progmemdata"
./bin/aosf-minifsbuilder -fcheader "./tmp/mockups/usrgamesmockup" "_usr_games" "./tmp/progmemdata"
# /usr/local holds programs from packages which do not fit elsewhere (e.g. /usr/games is nearly full); it is last on PATH, and always built (even empty) so it is the same with or without local packages
./bin/aosf-minifsbuilder -fcheader "./tmp/mockups/usrlocalmockup" "_usr_local" "./tmp/progmemdata"

echo "	Creating common header file to describe all static PROGMEM data files..."
./builderprogmem

# Build other volumes
echo "	Formatting eeprom data file from /etc and /home mockups..."

./bin/aosf-minifsbuilder --size=1024 -fflatfile "./tmp/mockups/etcmockup" "etc" "./tmp"
./bin/aosf-minifsbuilder --size=3072 -fflatfile "./tmp/mockups/homemockup" "home" "./tmp"

cat ./tmp/etc ./tmp/home > ./eeprom
