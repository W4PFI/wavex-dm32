# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX for the Baofeng DM-32
#   make            firmware: build/wavex-dm32.bin (raw image for 0x0300C000) and build/wavex-dm32-baofeng.bin
#   make sim        the PC simulator: build/sim
#   make test       the APRS tests on the PC (AX.25, FX.25, IL2P, the AFSK demodulator, the APRS formats)
TC     ?= $(HOME)/tc/csky-elf/bin/csky-elf-
CC      = $(TC)gcc
OBJCOPY = $(TC)objcopy
SIZE    = $(TC)size
CFLAGS  = $(EXTRA) -mcpu=ck803s -Os -g -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
          -ffreestanding -fno-builtin -std=gnu11
LDFLAGS = -nostdlib -nostartfiles -Wl,--gc-sections -Wl,-Map=build/wavex-dm32.map -T src/link.ld
SRC     = src/start.S src/irq.S src/mini.c src/main.c src/boot.c src/board.c src/lcd.c src/keys.c src/gfx.c src/ui.c src/gps.c src/geo.c src/rf.c src/bcast.c src/radio.c src/chans.c src/track.c src/flash.c src/cal.c src/c7000.c src/settings.c src/repeaters.c src/aprs.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/sstv.c src/sats.c src/sgp4.c src/fmath.c src/codec.c src/ambe.c src/dmr.c src/voice.c src/fsk4.c src/nxdn.c src/p25.c src/p25fec.c src/p25tx.c src/phy.c src/nxdnfec.c src/nxdntx.c src/analog.c src/dpmr.c src/ysf.c src/ysftx.c src/conceal.c src/wxtext.c src/crypt.c src/iddb.c src/net.c src/port.c src/pcread.c src/hotspot.c src/rf/dmrFec.c src/rf/dmr_lc.c src/rf/dmrDataFrame.c src/t3.c src/m17.c src/dstar.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mbe/mbe2400.c src/mbe/mbe2400_frame.c src/mbe/mbe2400_tab.c src/mbe/mbe_dsp.c src/mbe/mbe_est.c src/mbe/mbe_q.c src/mbe/mbe_synth.c src/mbe/mbe_tab.c src/mbe/golay.c src/mbe/imbe_enc.c src/mbe/imbe_tab.c src/mbe/imbe_dec.c
IMBE    = $(wildcard src/imbe/*.c)

all: build/wavex-dm32.bin build/wavex-dm32-baofeng.bin

# the IMBE vocoder (third-party, GPL-3.0): its own object, warnings off
build/imbe.o: $(IMBE) src/imbe/*.h | build
	# one unit at -O2: the many small fixed-point helpers (basicop2.c) inline into the vocoder's loops
	cat $(IMBE) > build/imbe_all.c
	$(CC) -mcpu=ck803s -O2 -ffreestanding -std=gnu11 -w -Isrc/imbe -c -o $@ build/imbe_all.c

build/wavex-dm32.elf: $(SRC) build/imbe.o src/*.h src/*.inc | build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC) build/imbe.o -lgcc
	$(SIZE) $@

build/wavex-dm32.bin: build/wavex-dm32.elf
	$(OBJCOPY) -O binary $< $@

# The Baofeng firmware file layout: "BFUV32-V2", 0xFF to 0xFD, "END", then the image at 0x100
build/wavex-dm32-baofeng.bin: build/wavex-dm32.bin
	python3 -c "import sys; h=bytearray(b'\xff'*256); h[0:9]=b'BFUV32-V2'; h[0xFD:0x100]=b'END'; \
	open('$@','wb').write(bytes(h)+open('$<','rb').read())"

sim: | build
	gcc $(EXTRA) -O1 -Wall -Wextra -Wno-unused-parameter -o build/sim sim/sim.c sim/sim_hw.c src/gfx.c src/ui.c src/gps.c src/geo.c src/radio.c src/chans.c src/track.c src/settings.c src/repeaters.c src/aprs.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/sstv.c src/sats.c src/sgp4.c src/fmath.c src/mini.c src/analog.c src/wxtext.c src/crypt.c src/t3.c src/boot.c src/iddb.c src/pcread.c

APRS_TEST = src/ax25.c src/fx25.c src/il2p.c src/afsk.c src/aprs_fmt.c
# The tests that run on the PC (the ones that need other projects' reference code are not here)
test: sim
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/aprs_test tests/aprs_test.c tests/aprs_fmt_test.c $(APRS_TEST) -lm
	./build/aprs_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/aprs_core_test tests/aprs_core_test.c src/aprs.c $(APRS_TEST) -lm
	./build/aprs_core_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/gps_test tests/gps_test.c src/gps.c
	./build/gps_test
	gcc -O2 -Wall -Wextra -Isrc -o build/geo_test tests/geo_test.c src/geo.c -lm
	./build/geo_test
	gcc -O2 -Wall -Wextra -Isrc -o build/dstar_gw_test tests/dstar_gw_test.c src/dstar.c src/fsk4.c -lm
	./build/dstar_gw_test
	gcc -O1 -w -Isrc -o build/rf_test tests/rf_test.c
	./build/rf_test
	gcc -O1 -w -Isrc -o build/m17_loop tests/m17_loop.c src/m17.c src/fsk4.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mini.c -lm
	./build/m17_loop
	gcc -O1 -w -Isrc -o build/chans_test tests/chans_test.c src/chans.c src/mini.c
	./build/chans_test
	gcc -O1 -w -Isrc -o build/dmr_host tests/dmr_host.c tests/dmr_host_c7.c
	./build/dmr_host
	gcc -O1 -w -Isrc -o build/conceal_test tests/conceal_test.c tests/conceal_stubs.c src/conceal.c src/p25.c src/p25fec.c src/ambe.c src/mini.c
	./build/conceal_test
	gcc -O1 -w -Isrc -o build/txpace_test tests/txpace_test.c src/p25tx.c src/p25fec.c src/mbe/*.c src/mini.c -lm
	./build/txpace_test
	gcc -O1 -w -Isrc -o build/nxdn_loop tests/nxdn_loop.c src/nxdn.c src/nxdntx.c src/nxdnfec.c src/fsk4.c src/ambe.c src/conceal.c src/mini.c -lm
	./build/nxdn_loop
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/ysftx_wx_test tests/ysftx_wx_test.c src/ysftx.c
	./build/ysftx_wx_test
	sh tests/rows_test.sh
	sh tests/scan_test.sh
	sh tests/chmode_test.sh
	python3 tests/asan_ui.py quick

build:
	mkdir -p build

clean:
	rm -rf build
.PHONY: all sim test asan clean

# the whole interface under the sanitizers, in full (a few minutes); "make test" runs the short form
asan:
	python3 tests/asan_ui.py
