ALL:
	@echo "Error expected argument - try 'make arduino', 'make pc', 'make upload', 'make install', 'make test' or 'make clean'"
	@exit

arduino:
	@echo "Compiling tools..."
	@mkdir -p bin
	@cd src/kernel && make --quiet clean # HACK as kernel may make arduino versions of some of the objects
	@cd src/tools/assembler && make --quiet
	@cd src/tools/disassembler && make --quiet
	@cd src/tools/emulator && make --quiet
	@cd src/tools/minifsbuilder && make --quiet
	@cd src/tools/diskcreator && make --quiet
	@echo "Running builder script..."
	@./builder arduino
	@echo "Compiling kernel..."
	@cd src/kernel && make --quiet clean # HACK as minifsbuilder and others make pc versions of some of the objects
	@cd src/kernel && make --quiet arduino
	@# The Mega's stk500v2 bootloader only erases pages below 0x3C000 (240 KB) before writing them, so anything above that
	@# does not flash correctly once that area has been written (avrdude reports a verification mismatch from 0x3C000)
	@size=$$(avr-size -A ./bin/kernel | awk '$$1==".text" || $$1==".data" {s+=$$2} END {print s}'); \
	if [ $$size -gt 245760 ]; then avr-size -C --mcu=atmega2560 ./bin/kernel; echo "Error: image is $$size bytes, over the 245760 the bootloader can reflash (0x3C000)"; exit 1; fi
	@# Log format strings (logP in log.h) are passed as 16 bit pointers, so must be in the lowest 64 KB of flash (the linker does not check this)
	@last=$$(avr-nm -n -S ./bin/kernel | grep ' _logPStr' | tail -n 1); \
	end=$$(( 0x$$(echo $$last | cut -d' ' -f1) + 0x$$(echo $$last | cut -d' ' -f2) )); \
	if [ $$end -gt 65536 ]; then echo "Error: log format strings end at $$end, past the lowest 64 KB of flash (see logP in src/kernel/log.h)"; exit 1; fi
	@echo "Creating hex file from kernel executable..."
	@avr-objcopy -O ihex ./bin/kernel ./bin/kernel.hex
	@avr-size -C --mcu=atmega2560 ./bin/kernel

pc:
	@echo "Compiling tools..."
	@mkdir -p bin
	@cd src/kernel && make --quiet clean # HACK as kernel may have arduino versions of some of the objects (from a previous 'make arduino')
	@cd src/tools/assembler && make --quiet
	@cd src/tools/disassembler && make --quiet
	@cd src/tools/emulator && make --quiet
	@cd src/tools/minifsbuilder && make --quiet
	@cd src/tools/diskcreator && make --quiet
	@echo "Running builder script..."
	@./builder
	@echo "Compiling kernel..."
	@cd src/kernel && make --quiet pc

test:
	@./tests/checklogformats
	@./tests/checkpintable
	@./tests/checkscriptlines
	@./tests/checkvolumebuild
	@./tests/checkvmrun
	@./tests/run

install:
	@mkdir -p /usr/include/aosf-stdlib
	@cp -f -r src/userspace/bin/lib /usr/include/aosf-stdlib
	@cp bin/aosf-asm /usr/local/bin
	@cp bin/aosf-disassembler /usr/local/bin
	@cp bin/aosf-emu /usr/local/bin
	@cp bin/aosf-minifsbuilder /usr/local/bin
	@cp bin/aosf-diskcreator /usr/local/bin

upload:
	avrdude -Cavrdude.conf -v -patmega2560 -cwiring -P/dev/ttyACM0 -b115200 -D -Uflash:w:./bin/kernel.hex
# EEPROM is not verified (-V): with avrdude 7 and the Mega's stk500v2 bootloader the EEPROM reads back scrambled (each 8 byte page at half its address) even though it was written correctly
	avrdude -Cavrdude.conf -v -patmega2560 -cwiring -P/dev/ttyACM0 -b115200 -D -V -U eeprom:w:eeprom

clean:
	@cd src/tools/assembler && make --quiet clean
	@cd src/tools/minifsbuilder && make --quiet clean
	@cd src/tools/diskcreator && make --quiet clean
	@cd src/tools/disassembler && make --quiet clean
	@cd src/tools/emulator && make --quiet clean
	@cd src/kernel && make --quiet clean
	@rm -rf ./tmp/*
