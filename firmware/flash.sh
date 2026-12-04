#!/bin/sh
# Flash the garage door firmware over USB from macOS.
#
# Needs esptool:   pip3 install esptool
# Usage:           sh flash.sh                       (auto-detects the port)
#                  sh flash.sh /dev/cu.usbserial-1420
#
# Only the bootloader, partition table, boot selector and app are written.
# The NVS area (WiFi credentials, HomeKit pairing) is left untouched.

cd "$(dirname "$0")" || exit 1

PORT="$1"
if [ -z "$PORT" ]; then
  PORT=$(ls /dev/cu.usbserial* /dev/cu.wchusbserial* /dev/cu.SLAB_USBtoUART* 2>/dev/null | head -n 1)
fi
if [ -z "$PORT" ]; then
  echo "No USB serial port found. Plug in the ESP32 (data cable) or pass the port as an argument."
  exit 1
fi

echo "Flashing via $PORT"
python3 -m esptool --chip esp32 --port "$PORT" --baud 460800 write_flash \
  0x1000  bootloader.bin \
  0x8000  partitions.bin \
  0xe000  boot_app0.bin \
  0x10000 homespan_garaz.bin
