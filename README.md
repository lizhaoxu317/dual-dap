# dual-dap — CMSIS-DAP / AL-Link 双身份固件

[![build](https://github.com/lizhaoxu317/dual-dap/actions/workflows/build.yml/badge.svg)](https://github.com/lizhaoxu317/dual-dap/actions/workflows/build.yml)

**版本 1.0.1**

STM32F103C6T6 / C8T6 单芯片 USB 调试与下载工具固件。一个 USB 口按身份提供两种功能：

- **CMSIS-DAP 调试器**：HID 接口，免驱，兼容 pyocd / OpenOCD / Keil MDK
- **AL-Link 下载器**：AL-Link 协议互操作，可在安路 TD 中选 USB-JTAG-Cable

DAP 身份下另有 CDC 虚拟串口控制台，提供 SPI Flash、JTAG/SVF、PMBus/I2C、GPIO、
UART 桥、CRC、ADC 等操作。

设计目标是**用最低器件成本实现两类 USB 调试工具**：一块 STM32F103最小系统板、
一根 USB 线、若干跳线，无需桥接芯片或专用烧录器。

## 一、硬件

通用 STM32F103 最小系统板即可，不需自制 PCB，也不需额外焊接元器件。

| 功能 | 引脚 |
| --- | --- |
| USB | PA11 / PA12 |
| SWD（DAP 身份） | PA8=SWCLK，PA4=SWDIO，PA15=nRESET |
| JTAG（AL-Link 身份） | PB12=TMS，PB13=TCK，PB14=TDO，PB15=TDI |
| SPI1（Flash） | PA5=SCK，PA6=MISO，PA7=MOSI，PB0=CS（可配置） |
| I2C / PMBus | PB6=SCL，PB7=SDA（需外部 4.7k 上拉） |
| UART1 | PA9=TX，PA10=RX |
| 用户 IO | PB5 / PB8 / PB9 / PB10 / PB11 |
| 状态灯 | PC13（低电平点亮） |

时钟：外部 8MHz 晶振，HSE ×9 = 72MHz，USB 48MHz。

### 接线

最小系统板的引脚以 2.54mm 排针引出，接到目标板需自制线缆。按身份接其中一组：

```
DAP 身份（SWD）
  PA8  SWCLK  ──┐
  PA4  SWDIO  ──┤ 接目标板 SWD
  PA15 nRESET ──┤（可不接）
  GND         ──┘

AL-Link 身份（JTAG）
  PB13 TCK ──┐
  PB12 TMS ──┤
  PB15 TDI ──┤ 接目标板 JTAG
  PB14 TDO ──┤
  GND       ──┘
```

`GND` 必须接。PA11/PA12 通常会引到排针，不要在这两个脚上接任何东西。
部分最小系统板板载调试器（走 PA13/PA14），那是用来烧本板的，与上述两组无关。

## 二、身份与端点

| 身份 | VID:PID | 设备显示名 | 接口 |
| --- | --- | --- | --- |
| DAP | `C251:F001` | `XU` / `CMSIS-DAP` | HID + CDC |
| AL-Link | `336C:1002` | `Anlogic` / `USB-JTAG-Cable` | Vendor Bulk（EP 0x82/0x06/0x07） |

两组字符串都是主机侧识别所必需的，**不可修改**：

- AL-Link 的 `Anlogic` / `USB-JTAG-Cable`：安路 TD 与 openFPGALoader 据此识别电缆
- DAP 的产品名必须含 `CMSIS-DAP` 子串：pyocd、Keil、OpenOCD 按此关键字筛选探针，
  且 `C251:F001` 不在 pyocd 的内置 VID/PID 表里，改名会导致探针从列表消失

身份保存在 Flash 参数页，掉电不丢。切换方式：控制台 `mode dap` / `mode alink`，
或 1 秒内连续两次复位。

### 两个版本号

| 主机读取 | 值 | 含义 |
| --- | --- | --- |
| `DAP_Info` id=0x04 | `2.1.2` | ARM 的 CMSIS-DAP **协议**版本，不应修改 |
| `DAP_Info` id=0x09 | `1.0.1` | 本项目的**固件**版本 |

Keil 界面里的 "Firmware Version" 显示的是前者，不随固件升级变化。

## 三、编译

需要 `arm-none-eabi-gcc`，查找顺序：环境变量 `ARM_TOOLCHAIN`（指向 `bin` 目录）、
PATH、报错提示。

```bash
export ARM_TOOLCHAIN=/opt/gcc-arm-none-eabi/bin

bash gcc/build.sh C6T6       # Build/GCC-C6T6/STM32F103C6T6.bin
bash gcc/build.sh C8T6       # Build/GCC-C8T6/STM32F103C8T6.bin
```

发布前用 `bash gcc/release.sh` 一次性重建两个固件、同步到 `firmware/` 并校验
SHA-256。**改了代码没重跑它，`firmware/` 里就是旧二进制。**

可选宏：`-DENABLE_MSC`（U 盘，需同时把 `EXTRA_SRCS` 设为 `BSP/usb/config/msc.c`）、
`-DSPI_DIAG`（SPI 引脚诊断，约 1.4KB）。

## 四、下载与烧录

### 预编译固件

不想装工具链，直接取发布页的产物：

**[Releases → 最新版本](https://github.com/lizhaoxu317/dual-dap/releases/latest)**

| 文件 | 适用板 |
| --- | --- |
| `STM32F103C6T6.bin` / `.hex` | 32KB Flash / 10KB RAM |
| `STM32F103C8T6.bin` / `.hex` | 64KB Flash / 20KB RAM |
| `MD5SUMS.txt` | 校验值 |

两个 bin **不能互换**：参数页地址不同（C6T6 `0x08007C00`，C8T6 `0x0800F800`），
按板子选对应文件。

### 烧录命令

```bash
pyocd flash -u <探针ID> -t stm32f103rc -f 250k \
    -a 0x08000000 firmware/STM32F103C8T6.bin
```

- pyocd 内置目标只有 `stm32f103rc`，用它烧 C6T6 / C8T6 均可
- **不要加 `-e chip`**：整片擦除会清掉参数页，身份和配置恢复默认
- 自己编译的固件换成 `Build/GCC-C8T6/STM32F103C8T6.bin`
- 其他 SWD 调试器亦可，当作普通 Cortex-M3 烧到 `0x08000000`

## 五、串口命令

115200-8-N-1，回车执行，`help` 列出全部命令。

| 分类 | 命令 |
| --- | --- |
| 系统 | `help` `info` `sys` `crash` `selftest` `boot` `mode` `script` |
| 配置 | `cfg show/save/reset` |
| SPI Flash | `spi id/rd/wr/ver/er/slow/fast/cs/xfer` |
| JTAG / SVF | `jtag id` `svf begin/end/<line>`（SVF 仅 C8T6） |
| PMBus / I2C | `pm scan/rd/wr/vout/brd/mon/dump` `i2c scan/rd/wr/brd` |
| GPIO / IO | `gpio` `io` `seq` |
| 其他 | `uart` `crc`（仅 C8T6）`adc` `spdlog` |

`spi wr` 自动按 256 字节分页并回读校验。

## 六、C6T6 与 C8T6

代码同源，靠 `BOARD_C8T6` 宏区分，引脚定义一致。C6T6 为低密度型号，
**没有 SPI2**，且 Flash 只有 32KB，因此砍掉了部分功能。

| | C6T6 | C8T6 |
| --- | --- | --- |
| Flash / RAM | 32KB / 10KB | 64KB / 20KB |
| 可用 Flash（扣参数页） | 31KB | 62KB |
| 固件占用 | 29268 B | 33984 B |
| 剩余 | 约 2.4KB | 约 28.8KB |
| CMSIS-DAP（SWD）、CDC、SPI Flash、PMBus、I2C、GPIO、UART、ADC | 有 | 有 |
| AL-Link JTAG 时序 | GPIO 逐位翻转 | **SPI2 硬件移位** |
| SVF 播放 | 无 | 有 |
| CRC 命令 | 无 | 有 |
| U 盘（MSC） | 无 | 需手动开启 |

C8T6 把 JTAG 的 TCK/TDI/TDO 接到 SPI2（PB13/PB15/PB14），TMS 恒定时由硬件一次
移出一个字节，TMS 变化时临时切回 GPIO；C6T6 只能逐位软件翻转。引脚定义相同，
但走不同路径，**同一个 `.bin` 不能跨板使用**。

C6T6 靠 `-DJTAG_NO_SVF -DNO_CRC` 排除 SVF 播放器与 CRC 模块，否则超出 32KB。

## 七、参数页结构

24 字节（6 个 32 位字），位于 Flash 最后一页（C8T6 `0x0800F800`，C6T6 `0x08007C00`）。

| 偏移 | 字段 | 说明 |
| --- | --- | --- |
| 0x00 | magic | `0x4B4E4C41`（"ALNK"） |
| 0x04 | mode | 0=DAP，1=AL-Link |
| 0x08 | marker | `0x5A5A5A5A`，表示本次上电需翻转身份，1 秒后清除 |
| 0x0C | magic2 | `0x424B4E41`（"ANKB"） |
| 0x10 | cfg | 用户配置（片选、SPI 分频、UART 波特率） |
| 0x14 | cfg_inv | `~cfg` |

参数页非法时写入默认值（AL-Link 身份），再用"1 秒内两次复位"翻到 DAP。

## 八、已知限制

1. 仅支持 SWD 烧录，无 USB 自更新
2. C6T6 缺少 SVF、CRC、MSC

## 九、许可

本项目**自研文件**为 MIT（`LICENSE`）。仓库不是单一许可工程，各文件按自身头部声明生效：

| 组件 | 版权 | 许可 | 全文 |
| --- | --- | --- | --- |
| 本项目自研文件 | lizhaoxu | MIT | `LICENSE` |
| ARM CMSIS / CMSIS-DAP | ARM Limited | Apache-2.0 | `LICENSES/Apache-2.0.txt` |
| STM32 USB-FS-Device、器件头 | STMicroelectronics | MCD-ST Liberty V2，仅限 ST 微控制器 | `LICENSES/MCD-ST-Liberty-V2.txt` |

`firmware/` 里的预编译固件是上述组件的链接产物，分发时同样受 ST 与 ARM 条款约束。
文件级明细见 `THIRD-PARTY-NOTICES.md`。

本项目与安路科技、Keil、ARM 均无关联，未获其授权或背书。两个身份使用的 VID/PID
（`0xC251` 属 Keil，`0x336C` 属安路）是为主机侧识别而沿用的互操作标识；
个人使用与开源分享不受影响，**商业销售前需向 USB-IF 申请自有 VID**。

## 目录结构

```
App/main.c       控制台、主循环、USB 启动与自恢复
BSP/alink/       AL-Link 协议引擎、身份持久化
BSP/jtag/        软件 JTAG / SVF 播放
BSP/pmbus/       软件 I2C / PMBus
BSP/spi_flash/   SPI1 + NOR Flash
BSP/swd/         CMSIS-DAP（ARM DAP.c / SW_DP.c + 引脚配置）
BSP/usb/         ST USB-FS-Device 库 + 描述符、端点回调、CDC
BSP/util/        硬件 CRC-32、ADC 采样
CMSIS/           时钟、NVIC、GPIO、延时
gcc/             构建脚本、链接脚本、启动文件
firmware/        预编译固件（bin + hex + MD5SUMS + VERSION）
tools/           dap_info_check.py：验证探针身份
LICENSES/        第三方许可原文
```
