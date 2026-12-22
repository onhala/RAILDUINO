#!/bin/bash
# Compiles the copier and stores it as an array to ../copier.h
set -e; cd "$(dirname "$0")"; T=$(mktemp -d)
avr-gcc -mmcu=atmega2560 -DF_CPU=16000000UL -Os -Wall -Wno-main -fno-jump-tables -ffunction-sections -nostartfiles -Wl,--gc-sections \
  -Wl,--section-start=.start=0x3BB00,--section-start=.text=0x3BB08,-Tbss=0x801C00,-estart,-ucopierEntry,-ucopierMain copier.c -o $T/c.elf
avr-objcopy -O binary -j .start -j .text $T/c.elf $T/c.bin
[ "$(avr-size $T/c.elf | awk 'END{print $2}')" = 0 ] || { echo "the copier must not use .data"; exit 1; }
N=$(stat -c %s $T/c.bin); [ $N -le 1024 ] || { echo "too long: $N"; exit 1; }
{ echo "// Created by copier/build.sh, do not edit"; echo "static const uint8_t copierCode[] PROGMEM = {"; od -An -v -tu1 -w24 $T/c.bin | sed -E 's/^ +//; s/ +/,/g; s/$/,/'; echo "};"; } > ../copier.h
echo "copier $N bytes"; cp $T/c.elf /tmp/copier.elf 2>/dev/null || true
