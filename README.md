# Overview
A kernel/operating system designed to run on Arduino boards (the Mega 2560 in particular), while also providing software emulation to allow running on a standard PC, along with tools such as an assembler to write new programs. The basic idea is that these boards are perfect for this application because they have some persistent memory in the form of EEPROM (which can act as a hard drive) as well as a relatively large amount of read-only memory in the form of flash (which can store static data such as essential binaries and man pages). Plus they can easily be expanded by adding hardware such as SD cards or a WiFi chip.

The kernel provides a basic virtual filesystem, with directories such as ``/bin``, ``/etc`` and ``/tmp``, and can run processes (using preemptive multitasking) written in a 16 bit RISC style custom machine code/bytecode format. The Arduino version also maps e.g. the USB Serial connection to ``/dev/ttyS0`` and the board's pins to ``/dev/pinX``, while the PC version maps stdin/out to ``/dev/ttyS0`` and provides virtual ``/dev/pinX`` files. Reading or writing a pin which the kernel is using (e.g. for the serial connection or SPI bus) fails immediately.

The userspace environment consists of various utilities, such as: ``sh`` - with builtins such as ``exit`` and ``cd`` - ``mount``, ``kill`` and ``cat``, along with a startup script in ``/etc/startup`` mounting the user's home directory (stored in EEPROM). The example home directory contains a few extra example programs and scripts (such as ``fib`` and ``blink.sh``), while games such as the 2D game ``sokoban`` are in ``/usr/games``. In addition, other read-only directories exist, such as ``/usr/man`` with man-pages split into sections (on the Arduino only a few are built in, to save flash - the build creates an ``extras`` folder holding them all, to copy onto an SD card mounted at ``/media/sd``, see ``man 7 sdcard``), and (on the PC build only) ``/lib`` with assembly source files

There are also a few tools (which run on a standard PC, not the Arduino) such as an assembler, a disassembler and an emulator. A compiler is also being developed at [AOSCompiler](https://github.com/AO-SF/AOSCompiler).

# Guides and Documentation
See the [wiki](https://github.com/AO-SF/ArduinoOS/wiki/Home).

<img src="https://github.com/AO-SF/ArduinoOS/raw/master/images/sdcard_bb.png" height="200"> <img src="https://github.com/AO-SF/ArduinoOS/raw/master/images/ArdOsBytecodeMemoryLayout.png" height="200">

# Compiling and Building
Run either ``make arduino`` or ``make pc`` from the root directory.
This will:

* compile initial tools - the assembler, disassembler, emulator and a minifs volume creator
* run the builder script, which will:
	* create a local temporary version of the file system by copying files and assembling all userspace programs
	* generate C source files for the kernel, with data representing read-only volumes containing said file system
	* generate a local file representing the EEPROM data with ``/etc`` and ``/home`` in it, ready to be flashed to an Arduino
* compile the kernel (which requies the the generated progmem* files from the builder)

# Testing
After ``make pc``, run ``make test`` to run the regression tests in ``tests/cases``. Each test boots a copy of the PC kernel built with AddressSanitizer and UndefinedBehaviorSanitizer (requires clang), types some commands into the shell, and compares the output with the expected output. See ``CLAUDE.md`` for how to add a test.

# Running
## Tools and Emulated Kernel
All compiled tools and the kernel are placed in the ``bin`` directory after compiling. The assembler and disassembler work as one would expect. The emulator takes compiled machine code and runs it on a standard PC - although it is far from a full virtual environment (e.g. there are no other processes, and files are simply the host's), and with ``--profile`` it records how often each instruction runs, which the disassembler can show.

The kernel boots into a shell (sh.s) via init (init.s). From there standard commands such as ``cd``, ``ls``, ``cat``, ``mkdir``, ``grep``, ``head``, ``wc``, ``touch``, ``which``, ``df`` and ``clear`` can be used, and programs on the file system can be executed. The shell can run commands in the background (``sleep 10 &``) join two commands with a pipe (``ls /bin | grep sh``) and redirect input and output to files (``ls /bin > /tmp/list``, ``>>`` to append, ``wc < /tmp/list``). Several commands can go on one line, separated by ``;``, ``&&`` or ``||`` (``test -d /media/sd || sdmount 0 D26 D28 D29 D30``), ``$?`` gives the last command's exit status, quotes group words into one argument (``grep "two words" file``), ``*`` matches file names (``rm /tmp/*.txt``), scripts can use ``if``/``else``/``fi`` and ``while``/``done`` and the up arrow key recalls the previous line. Scripts can use their arguments as ``$1`` to ``$9``. As an example application, ``dhtlog`` logs a DHT22 sensor's temperature and humidity to a CSV file on an SD card, and ``httpd`` can serve a web page charting it (``man 7 sdcard`` describes the setup). Use ``man`` to read the manual pages, e.g. ``man 1 sh``. Note: The local EEPROM file - which is generated during a build - is stored in the project root so run the kernel from there as ``./bin/kernel`` so it can find it. Logs are written to ``kernel.log``.

The PC kernel accepts the following optional arguments:

* ``--Winfo``, ``--Wwarning`` (default), ``--Werror``, ``--Wnone`` - set the kernel logging level
* ``--profile`` - write per-process instruction counts to ``profile.*`` files when each process exits
* ``--mountfile DEST SRC`` - expose the host file ``SRC`` as a read-only file at ``DEST`` inside the virtual filesystem (e.g. ``--mountfile /media/prog ./prog.bin``), handy for running a freshly assembled program (``--mountfilerw DEST SRC`` is the same but writable, e.g. for a FAT disk image)
* ``--noecho`` - do not echo terminal input back to the screen (useful when piping input in, as the tests do)
* ``--fast`` - do not wait out the 10ms minimum time per scheduler tick, so CPU-bound programs run as fast as the host allows (at the cost of using a whole CPU core, even when idle)

## Arduino
Note: Currently only the Arduino Mega 2560 is supported.

### Uploading
After running ``make arduino``, the hex file ``./bin/kernel.hex`` is produced, which needs flashing to the Arduino with ``make upload``. Note: if your device is not at ``/dev/ttyACM0`` then the root makefile will need modifying. This will also flash the local EEPROM file to setup things such as the user's home directory.

### Interfacing
Kernel logging and stdin/stout uses the Mega's USB serial, baud rate 115200 (set by ``SERIALBAUD`` in ``src/kernel/Makefile``, e.g. ``make arduino SERIALBAUD=57600``) and a carriage return plus newline ``'\r\n'`` pair for line endings. It accepts either ``\r`` OR ``\n``, but both will result in a double 'return'.

Example: ``screen /dev/ttyACM0 115200``

Please note that it can take a while to boot (5-20s), and if logging is set to only warnings or worse, nothing will be printed until after booting is complete. If your board appears to be stuck consider changing the logging level to include info entries (see ``kernelBoot`` function in ``kernel.c``). Also, if a process appears to be hanging or is taking a long time to complete, it can be terminated either by pressing ``ctrl+c`` if it is running in the shell (may take several seconds), or by running ``kill PID`` to invoke the kill syscall (use ``ps`` to find PID).

# Examples
```
/bin$ cd
/home$ ls
fib bomb pipetest blink blinkonce.sh blink.sh 
/home$ fib
0, 1, 1, 2, 3, 5, 8, 13, 21, 34, 55, 89, 144, 233, 377, 610, 987, 1597, 2584, 4181, 6765, 10946, 17711, 28657, 46368, 75025, 121393, 196418, 317811, 514229, 832040, 1346269, 2178309, 3524578, 5702887, 9227465, 14930352, 24157817, 39088169, 63245986, 102334155, 165580141, 267914296, 433494437, 701408733, 1134903170, 1836311903, 2971215073
/home$ cat blinkonce.sh
#!/bin/sh
setpin D13 1
sleep 1
setpin D13 0
sleep 1
exit
/home$ ls /dev
ram eeprom full null ttyS0 urandom zero pin0 pin1 pin2 pin3 pin4 pin5 pin6 pin7 pin8 pin9 pin10 pin11 pin12 pin13 pin14 pin15 pin16 pin17 pin18 pin19 pin20 pin21 pin22 pin23 pin24 pin25 pin26 pin27 pin31 pin32 pin33 pin35 pin36 pin37 pin40 pin41 pin42 pin43 pin44 pin45 pin46 pin47 pin48 pin49 pin50 pin53 pin56 pin57 pin59 pin60 pin61 pin62 pin72 pin73 pin80 pin81 pin82 pin83 pin84 pin85 pin86 pin87 pin88 pin89 pin90 pin91 pin92 pin93 pin94 pin95 
/home$ sleep 100 &
/home$ ps
PID CPU RAM     STATE COMMAND
00  000 0096  waiting /bin/init
01  084 0428  waiting /bin/sh
02  009 0098  waiting /bin/sleep
03  006 0273   active /usr/bin/ps
/home$ kill 2
/home$ ps
PID CPU RAM     STATE COMMAND
00  000 0096  waiting /bin/init
01  078 0428  waiting /bin/sh
02  021 0273   active /usr/bin/ps
/home$ shutdown
```

![Screenshot of Arduino Game](https://raw.githubusercontent.com/AO-SF/ArduinoOS/master/images/gamess.png)

# License
Copyright (C) 2018-2019 Daniel White

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.
