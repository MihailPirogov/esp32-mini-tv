#!/usr/bin/env bash
# Build the firmware with arduino-cli (ESP32 core 3.3.12).
# Usage: scripts/build.sh            -> build into ./build-out
#        PORT=/dev/ttyACM0 scripts/build.sh upload
set -euo pipefail
cd "$(dirname "$0")/.."
SKETCH=firmware/esp32_minitv
[ -f "$SKETCH/secrets.h" ] || { echo "Create $SKETCH/secrets.h from secrets.example.h first"; exit 1; }
FQBN="esp32:esp32:esp32s3:PartitionScheme=huge_app,PSRAM=enabled,CDCOnBoot=cdc,FlashSize=4M"
# TFT_eSPI configuration without editing the library's User_Setup.h
TFT="-DUSER_SETUP_LOADED=1 -DST7789_DRIVER=1 -DTFT_WIDTH=240 -DTFT_HEIGHT=280 \
-DTFT_MOSI=11 -DTFT_SCLK=12 -DTFT_CS=10 -DTFT_DC=9 -DTFT_RST=8 -DTFT_BL=7 -DTFT_BACKLIGHT_ON=HIGH -DTFT_MISO=-1 \
-DSPI_FREQUENCY=40000000 -DUSE_HSPI_PORT=1 -DLOAD_GLCD=1 -DLOAD_FONT2=1 -DSMOOTH_FONT=1"
arduino-cli compile --fqbn "$FQBN" \
  --build-property "compiler.cpp.extra_flags=$TFT" --build-property "compiler.c.extra_flags=$TFT" \
  --output-dir build-out "$SKETCH"
if [ "${1:-}" = "upload" ]; then
  arduino-cli upload --fqbn "$FQBN" -p "${PORT:?set PORT}" --input-dir build-out "$SKETCH"
fi
