# SPDX-License-Identifier: GPL-3.0-or-later
# WaveX for the Baofeng DM-32
#   make            firmware: build/wavex-dm32.bin (raw image for 0x0300C000) and build/wavex-dm32-baofeng.bin
#   make sim        the PC simulator: build/sim
#   make test       the APRS tests on the PC (AX.25, FX.25, IL2P, the AFSK demodulator, the APRS formats)
#   make demo       build and serve the local browser emulator
TC     ?= $(HOME)/tc/csky-elf/bin/csky-elf-
DEMO_PORT ?= 8766
CC      = $(TC)gcc
OBJCOPY = $(TC)objcopy
SIZE    = $(TC)size
CFLAGS  = $(EXTRA) -mcpu=ck803s -Os -g -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
          -ffreestanding -fno-builtin -std=gnu11
LDFLAGS = -nostdlib -nostartfiles -Wl,--gc-sections -Wl,-Map=build/wavex-dm32.map -T src/link.ld
SRC     = src/start.S src/irq.S src/mini.c src/main.c src/led.c src/boot.c src/board.c src/lcd.c src/keys.c src/gfx.c src/ui.c src/gps.c src/geo.c src/region.c src/tonefind.c src/rf.c src/bcast.c src/rds.c src/radio.c src/ssdv.c src/rs8.c src/chans.c src/track.c src/flash.c src/cal.c src/c7000.c src/settings.c src/repeaters.c src/aprs.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/flex.c src/same.c src/sstv.c src/sstvtx.c src/sats.c src/sgp4.c src/fmath.c src/codec.c src/ambe.c src/dmr.c src/voice.c src/fsk4.c src/nxdn.c src/p25.c src/p25fec.c src/p25tx.c src/phy.c src/nxdnfec.c src/nxdntx.c src/analog.c src/dpmr.c src/ysf.c src/ysftx.c src/conceal.c src/wxtext.c src/crypt.c src/iddb.c src/net.c src/port.c src/pcread.c src/hotspot.c src/rf/dmrFec.c src/rf/dmr_lc.c src/rf/dmrDataFrame.c src/t3.c src/m17.c src/dstar.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c src/c2/pack.c src/mbe/mbe2400.c src/mbe/mbe2400_frame.c src/mbe/mbe2400_tab.c src/mbe/mbe_dsp.c src/mbe/mbe_est.c src/mbe/mbe_q.c src/mbe/mbe_synth.c src/mbe/mbe_tab.c src/mbe/golay.c src/mbe/imbe_enc.c src/mbe/imbe_tab.c src/mbe/imbe_dec.c
IMBE    = $(wildcard src/imbe/*.c)
# EA7JRS: the signal path built for speed (-O2) and the rest for size (-Os). The demodulators, the FEC and the
# vocoders run all the time in the digital modes (Radio check's DSP %: half the CPU on P25), and the flash has room
# (+12 KB). Loops are not turned into calls to mini.c's byte-at-a-time memset / memcpy
# (1.5: not the DMR path, which stays built as in 1.4: dmr.c, ambe.c, rf/dmrFec.c and the speaker side, voice.c)
FAST    = src/fsk4.c src/p25.c src/p25fec.c src/p25tx.c src/phy.c src/nxdn.c src/nxdnfec.c src/nxdntx.c \
          src/conceal.c src/m17.c src/dstar.c src/ysf.c src/ysftx.c src/dpmr.c src/afsk.c \
          src/analog.c src/gfx.c src/c2/codec2_fixed_3200.c src/c2/codec2_hifi_3200_dec.c \
          src/mbe/mbe2400.c src/mbe/mbe2400_frame.c src/mbe/mbe_dsp.c src/mbe/mbe_est.c src/mbe/mbe_q.c \
          src/mbe/mbe_synth.c src/mbe/golay.c src/mbe/imbe_enc.c src/mbe/imbe_dec.c
FASTOBJ = $(patsubst src/%.c,build/fast/%.o,$(FAST))

all: build/wavex-dm32.bin build/wavex-dm32-baofeng.bin

# the IMBE vocoder (third-party, GPL-3.0): its own object, warnings off
build/imbe.o: $(IMBE) src/imbe/*.h | build
	# one unit at -O2: the many small fixed-point helpers (basicop2.c) inline into the vocoder's loops
	cat $(IMBE) > build/imbe_all.c
	$(CC) -mcpu=ck803s -O2 -ffreestanding -std=gnu11 -w -Isrc/imbe -c -o $@ build/imbe_all.c

build/fast/%.o: src/%.c src/*.h | build
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -O2 -fno-tree-loop-distribute-patterns -Wno-maybe-uninitialized -c -o $@ $<

build/wavex-dm32.elf: $(filter-out $(FAST),$(SRC)) $(FASTOBJ) build/imbe.o src/*.h src/*.inc | build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out $(FAST),$(SRC)) $(FASTOBJ) build/imbe.o -lgcc
	$(SIZE) $@

build/wavex-dm32.bin: build/wavex-dm32.elf
	$(OBJCOPY) -O binary $< $@

# The Baofeng firmware file layout: "BFUV32-V2", 0xFF to 0xFD, "END", then the image at 0x100
build/wavex-dm32-baofeng.bin: build/wavex-dm32.bin
	python3 -c "import sys; h=bytearray(b'\xff'*256); h[0:9]=b'BFUV32-V2'; h[0xFD:0x100]=b'END'; \
	open('$@','wb').write(bytes(h)+open('$<','rb').read())"

sim: | build
	gcc $(EXTRA) -O1 -Wall -Wextra -Wno-unused-parameter -o build/sim sim/sim.c sim/sim_hw.c src/gfx.c src/ui.c src/gps.c src/geo.c src/region.c src/tonefind.c src/radio.c src/ssdv.c src/rs8.c src/chans.c src/track.c src/settings.c src/repeaters.c src/aprs.c src/afsk.c src/ax25.c src/fx25.c src/il2p.c src/aprs_fmt.c src/pocsag.c src/flex.c src/same.c src/sstv.c src/sstvtx.c src/sats.c src/sgp4.c src/fmath.c src/mini.c src/analog.c src/wxtext.c src/crypt.c src/t3.c src/boot.c src/iddb.c src/pcread.c

APRS_TEST = src/ax25.c src/fx25.c src/il2p.c src/afsk.c src/aprs_fmt.c
# The tests that run on the PC (the ones that need other projects' reference code are not here)
test: sim
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/aprs_test tests/aprs_test.c tests/aprs_fmt_test.c $(APRS_TEST) -lm
	./build/aprs_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/aprs_core_test tests/aprs_core_test.c src/aprs.c src/gps.c src/geo.c src/fmath.c $(APRS_TEST) -lm
	./build/aprs_core_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/gps_test tests/gps_test.c src/gps.c
	./build/gps_test
	gcc -O2 -Wall -Wextra -Isrc -o build/geo_test tests/geo_test.c src/geo.c -lm
	./build/geo_test
	gcc -O2 -Wall -Wextra -Isrc -o build/dstar_gw_test tests/dstar_gw_test.c src/dstar.c src/fsk4.c -lm
	./build/dstar_gw_test
	gcc -O2 -Wall -Wextra -Isrc -o build/led_test tests/led_test.c src/led.c
	./build/led_test
	gcc -O2 -Wall -Wextra -Isrc -o build/sats_test tests/sats_test.c src/sats.c src/sgp4.c -lm
	./build/sats_test
	gcc -O2 -Wall -Wextra -Isrc -o build/tonefind_test tests/tonefind_test.c src/tonefind.c -lm
	./build/tonefind_test
	gcc -O2 -Wall -Wextra -Isrc -o build/fmpre_test tests/fmpre_test.c
	./build/fmpre_test
	gcc -O2 -Wall -Wextra -Isrc -o build/rds_test tests/rds_test.c src/rds.c
	./build/rds_test
	gcc -O2 -Wall -Wextra -Isrc -o build/vor_test tests/vor_test.c -lm
	./build/vor_test
	gcc -O2 -Wall -Wextra -Isrc -o build/same_test tests/same_test.c src/same.c src/mini.c
	./build/same_test
	gcc -O2 -Wall -Wextra -Isrc -o build/ssdv_test tests/ssdv_test.c src/ssdv.c src/rs8.c -lm
	./build/ssdv_test
	gcc -O2 -Wall -Wextra -Isrc -o build/sstvtx_test tests/sstvtx_test.c src/sstvtx.c src/sstv.c -lm
	./build/sstvtx_test
	gcc -O2 -Wall -Wextra -Isrc -o build/region_test tests/region_test.c src/region.c
	./build/region_test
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
	sh tests/flex_test.sh
	sh tests/flicker_test.sh
	sh tests/roam_test.sh
	sh tests/keylock_test.sh
	sh tests/call_test.sh
	sh tests/irq_test.sh
	sh tests/vox_test.sh
	gcc -O2 -w -Isrc -o build/sstv_test tests/sstv_test.c src/sstv.c -lm
	./build/sstv_test
	gcc -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -o build/dpmr_test tests/dpmr_test.c
	./build/dpmr_test
	gcc -O2 -w -DP25_AIRTEST -Isrc -o build/p25_air_test tests/p25_air_test.c src/p25.c src/fsk4.c src/p25fec.c src/conceal.c src/mini.c -lm
	./build/p25_air_test -c
	python3 tests/asan_ui.py quick

wasm: | build
	sh wasm/build.sh

demo: wasm
	@echo "Local demo: http://127.0.0.1:$(DEMO_PORT)/local-demo/"
	python3 -u -m http.server $(DEMO_PORT) --bind 127.0.0.1

build:
	mkdir -p build

clean:
	rm -rf build
.PHONY: all sim test demo asan clean

# the whole interface under the sanitizers, in full (a few minutes); "make test" runs the short form
asan:
	python3 tests/asan_ui.py
