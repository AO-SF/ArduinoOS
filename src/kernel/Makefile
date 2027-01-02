CFLAGS = -std=gnu11 -Wall -I../../tmp/progmemdata

# Serial (USB) baud rate on the Arduino - the terminal must use the same, e.g. screen /dev/ttyACM0 115200. Override with e.g. make arduino SERIALBAUD=57600
# (115200 needs double speed mode, U2X, with a 2.1% error at 16MHz, hence the 3% tolerance - as the Arduino core uses)
SERIALBAUD ?= 115200
LFLAGS = -lm

pc: CFLAGS += -O2 -DPC -ggdb3
pc: CPP = clang
# Besides -Os, these save ~3.8 KB of flash without slowing the VM (simavr shows it 1-3% faster) or using more stack: -mrelax (shorter calls/jumps where in range), -fshort-enums (8 bit enums where they fit - so syscalls must range check a register before storing it in an enum) and -mstrict-X. Check stack use too when trying others (e.g. -fno-inline-small-functions saves ~600 bytes but takes ~175 bytes more stack)
arduino: CFLAGS += -DNDEBUG -Os -flto -fno-tree-switch-conversion -mrelax -fshort-enums -mstrict-X -mmcu=atmega2560 -Wno-unused-local-typedefs -DF_CPU=16000000UL -DBAUD=$(SERIALBAUD) -DBAUD_TOL=3 -DARDUINO
arduino: CPP = avr-gcc

pc: ALL
arduino: ALL

OBJS = avrlib.o bytecode.o circbuf.o fat.o hwdevice.o kernel.o kernelfs.o kstr.o log.o minifs.o pins.o kernelmount.o procman.o ptable.o sd.o spi.o tty.o uart.o util.o ktime.o winc.o

# The VM's fast path in assembly
ifneq (,$(filter arduino,$(MAKECMDGOALS)))
OBJS += vmrun.o
endif

ALL: $(OBJS)
	$(CPP) $(CFLAGS) $(OBJS) -o ../../bin/kernel $(LFLAGS)

vmrun.o: vmrun.S
	$(CPP) $(CFLAGS) -c -o $@ $<

%.o: %.c %.h
	$(CPP) $(CFLAGS) -c -o $@ $<

%.o: %.c
	$(CPP) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) vmrun.o
