#!/usr/bin/env bash
# 发布构建：一次产出全部固件并做一致性校验
#
#   bash gcc/release.sh
#
# 产物:
#   firmware/STM32F103C6T6.bin    (8M 晶振，C6T6)
#   firmware/STM32F103C8T6.bin    (8M 晶振，C8T6)
#   firmware/*.hex
#   firmware/MD5SUMS.txt
#   firmware/VERSION.txt          (取自 DAP_config.h 的 FW_VERSION)
#
# 说明:
#   8M 与 10M 是两颗不同的晶振，对应两份不同固件。两者共用同一套源码，
#   只有时钟初始化不同（8M: HSE×9=72MHz；10M: HSI/2×12=48MHz）。
#   本脚本只产出 8M 版本；10M 需用 build.sh C8T6 10M 单独构建。
#
#   改动源码后请重新跑本脚本，避免 firmware/ 里残留旧二进制。
set -e
cd "$(dirname "$0")/.."

if [ -n "$ARM_TOOLCHAIN" ] && [ -x "$ARM_TOOLCHAIN/arm-none-eabi-gcc" ]; then
  TC="$ARM_TOOLCHAIN"
elif command -v arm-none-eabi-gcc >/dev/null 2>&1; then
  TC="$(dirname "$(command -v arm-none-eabi-gcc)")"
else
  echo "错误: 找不到 arm-none-eabi-gcc（设置 ARM_TOOLCHAIN 或加入 PATH）" >&2
  exit 1
fi
export ARM_TOOLCHAIN="$TC"

echo "== 构建 8M 固件 =="
bash gcc/build.sh C6T6
bash gcc/build.sh C8T6

echo
echo "== 同步到 firmware/ =="
mkdir -p firmware
cp Build/GCC-C6T6/STM32F103C6T6.bin   firmware/
cp Build/GCC-C8T6/STM32F103C8T6.bin   firmware/
cp Build/GCC-C6T6/STM32F103C6T6.hex   firmware/
cp Build/GCC-C8T6/STM32F103C8T6.hex   firmware/

echo
echo "== 一致性校验 =="
fail=0
for pair in "STM32F103C6T6:Build/GCC-C6T6" "STM32F103C8T6:Build/GCC-C8T6"; do
  name="${pair%%:*}"; dir="${pair##*:}"
  a=$(sha256sum "$dir/$name.bin" | cut -d' ' -f1)
  b=$(sha256sum "firmware/$name.bin" | cut -d' ' -f1)
  if [ "$a" = "$b" ]; then
    printf "  %-20s 同步 OK  %s\n" "$name.bin" "${a:0:16}"
  else
    printf "  %-20s 不一致!\n" "$name.bin"; fail=1
  fi
done

# 落盘校验和，并记录版本
( cd firmware && md5sum *.bin *.hex > MD5SUMS.txt )

# 版本号从源码里取，保证 VERSION.txt 与实际烧进芯片的版本一致
VER=$(sed -n 's/^#define FW_VERSION[[:space:]]*"\(.*\)"/\1/p' BSP/swd/DAP_config.h | head -1)
if [ -z "$VER" ]; then
  echo "错误: 无法从 BSP/swd/DAP_config.h 读取 FW_VERSION" >&2
  exit 1
fi
printf "%s\n" "$VER" > firmware/VERSION.txt

echo
echo "== firmware/ 内容（版本 $VER） =="
ls -l firmware/ | tail -n +2 | awk '{printf "  %-26s %8s B\n", $9, $5}'
echo
if [ "$fail" -ne 0 ]; then
  echo "校验失败" >&2
  exit 1
fi
echo "完成。"
