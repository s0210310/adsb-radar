#!/bin/sh
# Makes .pio/release/adsb-radar.bin: one file with everything, to flash at address 0x0.
set -e
cd "$(dirname "$0")/.."
PIO=${PIO:-$HOME/.platformio/penv/bin/pio}
PACKAGES=$HOME/.platformio/packages
OUT=.pio/release
# A separate build that leaves the folder names of this computer out of the file
PLATFORMIO_BUILD_DIR="$PWD/$OUT/build" PLATFORMIO_BUILD_FLAGS="-ffile-prefix-map=$HOME=." "$PIO" run -e radar
B=$OUT/build/radar
"$PACKAGES/tool-esptool/esptool" --chip esp32 merge-bin -o $OUT/adsb-radar.bin \
  --flash-mode dio --flash-freq 40m --flash-size 4MB \
  0x1000 $B/bootloader.bin 0x8000 $B/partitions.bin \
  0xe000 "$PACKAGES/framework-arduinoespressif32/tools/partitions/boot_app0.bin" 0x10000 $B/firmware.bin
if grep -a -q "$HOME" $OUT/adsb-radar.bin; then echo "The file contains $HOME"; exit 1; fi
(cd $OUT && sha256sum adsb-radar.bin | tee adsb-radar.bin.sha256)
