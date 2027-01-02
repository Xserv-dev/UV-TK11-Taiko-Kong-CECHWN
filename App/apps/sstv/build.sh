#!/usr/bin/env bash
set -euo pipefail

APP_NAME="SSTV"
APP_VER="1.1"
APP_API_MIN=4
APP_VMA=${APP_VMA:-0x20000280}
CC=/opt/toolchain/bin/arm-none-eabi-gcc
OBJCOPY=/opt/toolchain/bin/arm-none-eabi-objcopy
command -v arm-none-eabi-gcc >/dev/null 2>&1 && {
    CC=arm-none-eabi-gcc
    OBJCOPY=arm-none-eabi-objcopy
}

CFLAGS="-mcpu=cortex-m0plus -mthumb -Os -fno-jump-tables -std=gnu11 -ffreestanding -fno-builtin -fno-common \
  -fomit-frame-pointer -ffunction-sections -fdata-sections -Wall -Wextra"
LDFLAGS="-nostdlib -nostartfiles -T app.ld -Wl,--defsym,APP_VMA=${APP_VMA} \
  -Wl,--gc-sections -Wl,-Map=sstv.map -Wl,--build-id=none -Wl,--no-warn-rwx-segments"

rm -f ./*.app ./*.elf ./*.bin
python3 ./gen_assets.py sstv_assets.bin sstv_assets.h
"$CC" $CFLAGS $LDFLAGS sstv_app.c -lgcc -o sstv.elf
"$OBJCOPY" -O binary sstv.elf sstv.bin
python3 ../pack_app.py sstv.bin SSTV.app \
    --name "$APP_NAME" --ver "$APP_VER" --api-min "$APP_API_MIN" \
    --vma "$APP_VMA" --shortcut none --save-screen --assets sstv_assets.bin >/dev/null

BYTES=$(wc -c < sstv.bin)
if [ "$BYTES" -gt 4096 ]; then
    printf 'SSTV exceeds 4 KiB overlay budget (%s B)\n' "$BYTES" >&2
    exit 1
fi
. ../app_report.sh
app_report "$APP_NAME" SSTV.app
