#!/usr/bin/env bash
# GCC 构建脚本（支持 C6T6 / C8T6 双目标）
# 用法: bash build.sh [C6T6|C8T6] [晶振]   (默认 C6T6 8M)
#
#   输出路径：Build/GCC-<BOARD>/STM32F103<BOARD>.bin
#
# 工具链查找顺序：
#   1) 环境变量 ARM_TOOLCHAIN（指向 bin 目录）
#   2) PATH 中的 arm-none-eabi-gcc
#   3) 报错并提示
# 示例: ARM_TOOLCHAIN=/opt/gcc-arm-none-eabi/bin bash build.sh C8T6
set -e
cd "$(dirname "$0")/.."

BOARD="${1:-C6T6}"
XTAL="${2:-8M}"
if [[ "$BOARD" != "C6T6" && "$BOARD" != "C8T6" ]]; then
  echo "用法: bash build.sh [C6T6|C8T6] [8M|10M]" >&2
  exit 1
fi
if [[ "$XTAL" != "8M" && "$XTAL" != "10M" ]]; then
  echo "用法: bash build.sh [C6T6|C8T6] [8M|10M]" >&2
  exit 1
fi

if [ -n "$ARM_TOOLCHAIN" ] && [ -x "$ARM_TOOLCHAIN/arm-none-eabi-gcc" ]; then
  TC="$ARM_TOOLCHAIN"
elif command -v arm-none-eabi-gcc >/dev/null 2>&1; then
  TC="$(dirname "$(command -v arm-none-eabi-gcc)")"
else
  echo "错误: 找不到 arm-none-eabi-gcc。" >&2
  echo "  请把它加入 PATH，或设置 ARM_TOOLCHAIN 指向工具链 bin 目录：" >&2
  echo "    ARM_TOOLCHAIN=/path/to/gcc-arm-none-eabi/bin bash build.sh $BOARD" >&2
  exit 1
fi

CC="$TC/arm-none-eabi-gcc"
OBJCOPY="$TC/arm-none-eabi-objcopy"
SIZE="$TC/arm-none-eabi-size"

# 非默认晶振变体的输出加后缀，避免与默认构建互相覆盖
if [ "$XTAL" = "10M" ]; then
  VARSUFFIX="_10M"
  BUILDDIR_SUFFIX="-10M"
else
  VARSUFFIX=""
  BUILDDIR_SUFFIX=""
fi

if [ "$BOARD" = "C6T6" ]; then
  BUILD="Build/GCC-C6T6$BUILDDIR_SUFFIX"
  LDFLAGS="$MCU -flto -T gcc/stm32f103c6.ld -nostdlib -Wl,--gc-sections -Wl,-Map=$BUILD/STM32F103C6T6$VARSUFFIX.map"
  # C6T6：32KB Flash，无 SVF 播放、无 U 盘；crc 也关闭省空间（adc 保留）
  FEATURE_FLAGS="-DJTAG_NO_SVF -DNO_CRC"
  if [ "$XTAL" = "10M" ]; then
    FEATURE_FLAGS="$FEATURE_FLAGS -DC8T6_HSE_10M"
  fi
else
  BUILD="Build/GCC-C8T6$BUILDDIR_SUFFIX"
  LDFLAGS="$MCU -flto -T gcc/stm32f103c8.ld -nostdlib -Wl,--gc-sections -Wl,-Map=$BUILD/STM32F103C8T6$VARSUFFIX.map"
  # C8T6：64KB Flash，启用 SVF 播放；U 盘（MSC）默认关闭，需手动开启。
  if [ "$XTAL" = "10M" ]; then
    FEATURE_FLAGS="-DC8T6_HSE_10M"
  else
    FEATURE_FLAGS=""
  fi
fi

ELF="$BUILD/STM32F103${BOARD}${VARSUFFIX}.elf"
HEX="$BUILD/STM32F103${BOARD}${VARSUFFIX}.hex"
OUTPUT="$BUILD/STM32F103${BOARD}${VARSUFFIX}.bin"

# U 盘（MSC）默认关闭。如需启用，在上面两个分支之一加 -DENABLE_MSC 并加
# EXTRA_SRCS="BSP/usb/config/msc.c"。
EXTRA_SRCS=""

MCU="-mcpu=cortex-m3 -mthumb"
CFLAGS="$MCU -std=gnu11 -Os -DSTm32F10x_MD -DSTM32F10X_MD -DBOARD_${BOARD} $FEATURE_FLAGS \
  -flto -ffunction-sections -fdata-sections -fno-builtin -fno-common -Wall \
  -I./CMSIS/delay -I./CMSIS/sys -I./BSP/pmbus \
  -I./BSP/spi_flash -I./BSP/jtag -I./BSP/swd -I./BSP/usb/inc -I./BSP/usb/config -I./BSP/alink -I./BSP/util"

SRCS="gcc/newlib_stub.c App/main.c CMSIS/delay/delay.c CMSIS/sys/sys.c \
  BSP/pmbus/pmbus.c BSP/spi_flash/spi_flash.c BSP/jtag/jtag.c BSP/util/util_crc.c \
  BSP/swd/cmsis_dap.c BSP/swd/DAP.c BSP/swd/SW_DP.c BSP/alink/alink.c \
  BSP/usb/src/usb_core.c BSP/usb/src/usb_init.c BSP/usb/src/usb_int.c \
  BSP/usb/src/usb_mem.c BSP/usb/src/usb_regs.c BSP/usb/src/usb_sil.c \
  BSP/usb/config/usb_desc.c BSP/usb/config/usb_endp.c BSP/usb/config/usb_istr.c \
  BSP/usb/config/usb_prop.c BSP/usb/config/usb_pwr.c BSP/usb/config/usb_cdc.c \
  BSP/usb/config/hw_config.c $EXTRA_SRCS"

rm -rf "$BUILD"
mkdir -p "$BUILD"

OBJS=""
for src in $SRCS; do
  obj="$BUILD/${src%.c}.o"
  mkdir -p "$(dirname "$obj")"
  echo "CC  [$BOARD] $src"
  $CC $CFLAGS -c "$src" -o "$obj"
  OBJS="$OBJS $obj"
done

echo "AS  [$BOARD] startup"
$CC $MCU -c -x assembler-with-cpp gcc/startup_stm32f10x.s -o "$BUILD/startup.o"

echo "LD  [$BOARD]"
$CC $MCU $LDFLAGS -o "$ELF" $OBJS "$BUILD/startup.o"

echo "OBJCOPY  [$BOARD]"
$OBJCOPY -O ihex "$ELF" "$HEX"
$OBJCOPY -O binary "$ELF" "$OUTPUT"

echo "SIZE     [$BOARD]"
$SIZE "$ELF"

echo "OK: $OUTPUT"
