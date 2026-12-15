# 更新记录

版本号定义在 [BSP/swd/DAP_config.h](BSP/swd/DAP_config.h) 的 `FW_VERSION`，
主机可通过 `DAP_Info` id=0x09 读取。注意与 `DAP_Info` id=0x04 返回的
`2.1.2` 区分——后者是 ARM 的 CMSIS-DAP **协议**版本，不随本项目升级变化。

## [1.0.1] — 2026-12-15

首个公开版本。

### 功能

- 单颗 STM32F103 提供两种 USB 身份，按参数页中的 mode 运行时切换
  - **CMSIS-DAP**：`C251:F001`，HID 免驱调试接口 + CDC 虚拟串口控制台
  - **AL-Link**：`336C:1002`，Vendor Bulk，端点 `0x82 / 0x06 / 0x07`
- CMSIS-DAP 协议层直接使用 ARM 官方 `DAP.c` / `SW_DP.c`，SWD 引脚
  `PA8=SWCLK`、`PA4=SWDIO`、`PA15=nRESET`
- AL-Link 协议引擎支持 CMD 3/5/6/7，64 字节分包、512 字节分块回读
- C8T6 用 SPI2 硬件移位输出 TCK/TDI/TDO，TMS 恒定时整字节移出；
  C6T6 无 SPI2，退回 GPIO 逐位翻转
- 控制台提供 SPI Flash、JTAG/SVF、PMBus/I2C、GPIO、UART 桥、CRC、ADC 等命令
  - PMBus/I2C 地址扫描范围 `0x03~0x77`
  - `spi wr` 按 256 字节分页并回读校验
- 参数页保存身份与配置，掉电不丢；控制台 `mode dap|alink` 或 1 秒内两次复位切换
- 随仓库分发 C6T6 / C8T6 预编译固件，附 `firmware/MD5SUMS.txt`

### 已知限制

见 [README.md](README.md) 第八节。

[1.0.1]: https://github.com/lizhaoxu317/dual-dap/releases/tag/v1.0.1
