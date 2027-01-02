#!/usr/bin/env bash
set -euo pipefail

RTTY_TARGET="${RTTY_TARGET:-TK11}"
APP_NAME="RTTY"
APP_VER="1.0"
APP_API_MIN=3
APP_VMA=${APP_VMA:-0x20000280}
TARGET_CFLAGS=""
case "$RTTY_TARGET" in
    TK11) ;;
    UVK5V3)
        APP_NAME="RTTY V3"
        TARGET_CFLAGS="-DRTTY_UVK5V3"
        ;;
    *)
        printf 'Unsupported RTTY_TARGET: %s (use TK11 or UVK5V3)\n' "$RTTY_TARGET" >&2
        exit 2
        ;;
esac
OUT="${APP_NAME// /}"

CC=/opt/toolchain/bin/arm-none-eabi-gcc
OBJCOPY=/opt/toolchain/bin/arm-none-eabi-objcopy
command -v arm-none-eabi-gcc >/dev/null 2>&1 && { CC=arm-none-eabi-gcc; OBJCOPY=arm-none-eabi-objcopy; }

CFLAGS="-mcpu=cortex-m0plus -mthumb -Oz -fno-jump-tables -std=gnu11 -ffreestanding -fno-builtin -fno-common \
  -fomit-frame-pointer -ffunction-sections -fdata-sections -Wall -Wextra -DAPP_VERSION=\"${APP_VER}\" $TARGET_CFLAGS"
LDFLAGS="-nostdlib -nostartfiles -T app.ld -Wl,--defsym,APP_VMA=${APP_VMA} \
  -Wl,--gc-sections -Wl,-Map=rtty.map -Wl,--build-id=none -Wl,--no-warn-rwx-segments"

rm -f ./*.app ./*.elf ./*.bin
"$CC" $CFLAGS $LDFLAGS rtty_app.c rtty_codec.c -lgcc -o rtty.elf
"$OBJCOPY" -O binary rtty.elf rtty.bin
python3 ../pack_app.py rtty.bin "${OUT}.app" \
    --name "$APP_NAME" --ver "$APP_VER" --api-min "$APP_API_MIN" \
    --vma "$APP_VMA" --shortcut none >/dev/null

BYTES=$(wc -c < rtty.bin)
if [ "$BYTES" -gt 4096 ]; then
    printf 'RTTY exceeds 4 KiB overlay budget (%s B)\n' "$BYTES"
    exit 1
fi
. ../app_report.sh
app_report "$APP_NAME" "${OUT}.app"
