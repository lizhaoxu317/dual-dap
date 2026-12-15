# 第三方组件声明

本工程包含以下第三方组件，版权归各自所有者所有。分发（源码或二进制）时须保留以下声明。

## 1. ARM Limited — Apache License 2.0

| 文件 | 修改情况 |
| --- | --- |
| `BSP/swd/DAP.c`、`DAP.h`、`SW_DP.c` | 未修改（ARM CMSIS-DAP） |
| `CMSIS/sys/core_cm3.h`、`core_cmFunc.h`、`core_cmInstr.h` | 未修改（CMSIS Core） |

Copyright (c) 2013-2022 ARM Limited。许可全文见 `LICENSES/Apache-2.0.txt`。

`BSP/swd/DAP_config.h` 和 `BSP/swd/cmsis_compiler.h` 由本项目编写（引脚配置、编译期宏兼容层），
按本项目 MIT 许可发布，不属于 ARM 原始文件。

## 2. STMicroelectronics — MCD-ST Liberty SW License Agreement V2

| 文件/目录 | 修改情况 |
| --- | --- |
| `CMSIS/sys/stm32f10x.h`、`system_stm32f10x.h` | 未修改 |
| `BSP/usb/src/*`、`BSP/usb/inc/*` | 未修改（STM32 USB-FS-Device 库） |
| `BSP/usb/config/*` | 在 ST 模板上改写：描述符、端点回调、CDC、电源管理 |

Copyright (c) 2011-2013 STMicroelectronics。各文件头保留了原始版权声明。

`BSP/usb/config/` 下的文件按来源分为两类，文件头已分别标注：

| 文件 | 性质 | 许可 |
| --- | --- | --- |
| `hw_config.c/.h`、`usb_istr.c`、`usb_prop.c/.h`、`usb_pwr.c` | 在 ST 模板上直接修改的衍生作品 | 沿用 MCD-ST Liberty V2，**不适用 MIT** |
| `usb_desc.c/.h`、`usb_endp.c`、`usb_cdc.c/.h`、`msc.c/.h` | 独立重写 | 本项目 MIT |

主要义务：

1. 该软件仅允许在 STMicroelectronics 微控制器上使用。本项目使用 STM32F103，符合。
2. 源码再分发须保留版权声明与许可条件；二进制再分发须在产品文档中复现声明。
3. 未经 ST 书面许可，不得使用 ST 名义为产品背书。
4. 软件按现状提供，无任何明示或默示担保。

许可全文见 `LICENSES/MCD-ST-Liberty-V2.txt`（ST 现行的 SLA0044 Rev5，
与 <https://www.st.com/software_license_agreement_liberty_v2> 同一份协议）。
其中第 5 条限制把 ST 代码整体置于 GPL/EPL/Apache/BSD/MIT 等开源条款之下，
因此本仓库**不把 ST 文件纳入项目的 MIT 许可**——见第 5 节「许可边界」。

`gcc/startup_stm32f10x.s` 为本项目按 ST 启动文件的向量表结构编写的 GCC 汇编版本，
按本项目 MIT 许可发布。

## 3. AL-Link 协议互操作性说明

AL-Link 功能为独立实现，仅按互操作需要复现设备在 USB 上的接口行为，
未复制任何第三方源代码。主机侧可与之配合的开源项目是 `openFPGALoader` 的
`anlogicCable` 驱动（GPL-3.0），本项目仅在同一协议层面与其互操作，
**不包含、不链接、不衍生自** 该项目的任何源代码。

VID `0x336C` / PID `0x1002` 及厂商字符串 `"Anlogic"` 的沿用，是为了让上位机
（安路 TD、openFPGALoader）能够识别并绑定电缆，属于互操作必需的标识。
本项目与安路科技（Anlogic）无任何隶属关系，未获其授权或背书。
"AL-Link"、"Anlogic"、"TD" 为其各自所有者的商标。

## 4. 本项目代码

`App/`、`BSP/alink`、`BSP/jtag`、`BSP/pmbus`、`BSP/spi_flash`、`BSP/util`、
`BSP/swd/cmsis_dap.c`、`BSP/swd/DAP_config.h`、`BSP/swd/cmsis_compiler.h`、
`CMSIS/sys/sys.c`、`CMSIS/delay`、`gcc/`。

Copyright (c) 2026 lizhaoxu (@lizhaoxu317)
SPDX-License-Identifier: MIT

## 5. 使用说明与许可边界

本仓库**不是单一许可的项目**，各文件按自身头部声明生效：

| 范围 | 许可 | 全文 |
| --- | --- | --- |
| 本项目自研文件（第 4 节所列） | MIT | `LICENSE` |
| ARM CMSIS / CMSIS-DAP（`DAP.c`、`SW_DP.c`、`core_cm3.h` 等） | Apache-2.0 | `LICENSES/Apache-2.0.txt` |
| ST USB-FS-Device 库、`stm32f10x.h` | MCD-ST Liberty V2（SLA0044） | `LICENSES/MCD-ST-Liberty-V2.txt` |

- MIT 只覆盖本项目自研文件；不要把 ST、ARM 文件的许可替换成 MIT。
- 使用 ST 组件时遵守 MCD-ST Liberty V2，且仅限 ST 微控制器。
- 不使用 ST、ARM、Arm、Keil 名义为产品背书。
- 预编译固件（`firmware/`）是上述组件的链接产物，分发时同样受 ST 与 ARM 条款约束。

### 关于 USB VID/PID

本固件使用的两组 VID/PID 均**不属于本项目**：

| 身份 | VID:PID | 归属 |
| --- | --- | --- |
| DAP | `0xC251:0xF001` | `0xC251` 是 Keil（ARM）分配的厂商号，`F001` 为其 CMSIS-DAP 通用产品号 |
| AL-Link | `0x336C:0x1002` | 安路科技 AL-Link 电缆所用标识 |

两者都出于**互操作需要**沿用：主机侧软件（Keil MDK、pyocd 等按产品名筛选探针；
安路 TD、openFPGALoader 按 VID/PID 识别电缆）依赖这些固定标识才能工作，换成其他值
会使设备无法被识别。

这不代表获得授权。USB-IF 规定 VID 由厂商申请并独占，未经许可使用他人 VID 的产品
不能合法进入商业流通。**个人学习、研发自用、开源分享不涉及此问题；若计划商业销售，
必须向 USB-IF 申请自有 VID，或改用芯片厂商提供的专用 VID。**

本项目与 Keil、ARM Limited、安路科技均无隶属关系，未获其授权或背书。
