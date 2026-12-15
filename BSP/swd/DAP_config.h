/*
 * CMSIS-DAP 硬件配置层
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __DAP_CONFIG_H__
#define __DAP_CONFIG_H__

//==============================================================================
// CMSIS-DAP 硬件配置层（STM32F103C6T6 / C8T6）
//
// 协议层使用 ARM CMSIS-DAP 实现：
//   DAP.c    —— DAP_* 命令处理（DAP_Info / DAP_Connect / DAP_Transfer ...）
//   SW_DP.c  —— SWD 位操作传输 + SWJ_Sequence / SWD_Sequence
// 本文件只提供 CMSIS-DAP 要求的引脚读写宏和设备参数，不包含任何协议逻辑。
//
// 引脚：SWCLK = PA8，SWDIO = PA4，nRESET = PA15（开漏，目标未接时无影响）
//==============================================================================

#include <string.h>
#include "sys.h"

#ifdef __cplusplus
extern "C" {
#endif

//------------------------------------------------------------------------------
// 固件版本
//
// 注意区分两个版本号：
//   DAP_FW_VER  在 DAP.h 里，是 ARM 的 CMSIS-DAP **协议**版本（2.1.2），不要改
//   FW_VERSION  本宏，是本项目的**固件**版本，由本项目自己维护
// 主机侧 Info 0x04 读协议版本，Info 0x09 读固件版本。
//------------------------------------------------------------------------------
#define FW_VERSION              "1.0.1"
#define FW_VERSION_MAJOR        1
#define FW_VERSION_MINOR        0
#define FW_VERSION_PATCH        1

//------------------------------------------------------------------------------
// 设备参数
//------------------------------------------------------------------------------
#if defined(BOARD_C8T6) && defined(C8T6_HSE_10M)
#define CPU_CLOCK               48000000U   //C8T6 + 10MHz 晶振：HSI/2 x12 = 48MHz
#else
#define CPU_CLOCK               72000000U   //HSE 8MHz x9 = 72MHz
#endif
#define IO_PORT_WRITE_CYCLES    2U          // Cortex-M3 端口写需 2 个周期

#define DAP_SWD                 1           // 支持 SWD
#define DAP_JTAG                0           // 不实现 JTAG
#define DAP_JTAG_DEV_CNT        1U

#define DAP_DEFAULT_PORT        1U          // 默认 SWD
#define DAP_DEFAULT_SWJ_CLOCK   4000000U    // 默认 4MHz（主机不设置时）；实际由主机请求换算

#define DAP_PACKET_SIZE         64U         // HID 报文 64 字节
#define DAP_PACKET_COUNT        1U          // 单包

#define SWO_UART                0
#define SWO_UART_MAX_BAUDRATE   0U
#define SWO_MANCHESTER          0
#define SWO_BUFFER_SIZE         256U
#define SWO_STREAM              0
#define TIMESTAMP_CLOCK         0U
#define DAP_UART                0
#define DAP_UART_USB_COM_PORT   0

#define TARGET_FIXED            0

// 不使用时间戳（TIMESTAMP_CLOCK = 0），仅为满足 TIMESTAMP_GET 引用
static __inline uint32_t TIMESTAMP_GET(void)
{
    return (0U);
}

//------------------------------------------------------------------------------
// 引脚读写（直接操作 GPIOA 寄存器）
//------------------------------------------------------------------------------
// SWCLK / TCK（PA8：让出 PA1 给 AL-Link/SVF 的 TMS，两者不再冲突）
#define PIN_SWCLK_TCK_SET()     (GPIOA->BSRR = (1U << 8))
#define PIN_SWCLK_TCK_CLR()     (GPIOA->BRR  = (1U << 8))
#define PIN_SWCLK_TCK_IN()      ((GPIOA->IDR >> 8) & 1U)

// SWDIO / TMS
#define PIN_SWDIO_TMS_SET()     (GPIOA->BSRR = (1U << 4))
#define PIN_SWDIO_TMS_CLR()     (GPIOA->BRR  = (1U << 4))
#define PIN_SWDIO_TMS_IN()      ((GPIOA->IDR >> 4) & 1U)
#define PIN_SWDIO_IN()          ((GPIOA->IDR >> 4) & 1U)
// 注意：SW_WRITE_BIT() 传入的是整个数据字，必须取最低位，不能用 if(bit)
#define PIN_SWDIO_OUT(bit)      do { if ((bit) & 1U) { GPIOA->BSRR = (1U << 4); } else { GPIOA->BRR = (1U << 4); } } while (0U)
#define PIN_SWDIO_OUT_ENABLE()  (GPIOA->CRL = (GPIOA->CRL & ~(0xFU << 16)) | (0x3U << 16))
#define PIN_SWDIO_OUT_DISABLE() do { GPIOA->CRL = (GPIOA->CRL & ~(0xFU << 16)) | (0x8U << 16); GPIOA->BSRR = (1U << 4); } while (0U)

// TDI / TDO / nTRST：未使用（DAP_JTAG = 0）
#define PIN_TDI_IN()            0U
#define PIN_TDI_OUT(bit)        (void)(bit)
#define PIN_TDO_IN()            0U
#define PIN_nTRST_IN()          0U
#define PIN_nTRST_OUT(bit)      (void)(bit)

// nRESET（PA15 开漏）
#define PIN_nRESET_IN()         ((GPIOA->IDR >> 15) & 1U)
#define PIN_nRESET_OUT(bit)     do { if ((bit) & 1U) { GPIOA->BSRR = (1U << 15); } else { GPIOA->BRR = (1U << 15); } } while (0U)

// 状态 LED：本板不接
#define LED_CONNECTED_OUT(bit)  (void)(bit)
#define LED_RUNNING_OUT(bit)    (void)(bit)

//------------------------------------------------------------------------------
// 端口初始化
//------------------------------------------------------------------------------
static __inline void PORT_SWD_SETUP(void)
{
    RCC->APB2ENR |= (1U << 2);          // GPIOA 时钟
    JTAG_Set(SWD_ENABLE);               // 关 JTAG，保留 SWD，释放 PA15

    GPIOA->CRH = (GPIOA->CRH & ~(0xFU << 0))  | (0x3U << 0);    // PA8 推挽输出（SWCLK）
    GPIOA->CRL = (GPIOA->CRL & ~(0xFU << 16)) | (0x3U << 16);   // PA4 推挽输出（SWDIO）
    GPIOA->CRH = (GPIOA->CRH & ~(0xFU << 28)) | (0x7U << 28);   // PA15 开漏输出（nRESET）

    GPIOA->BSRR = (1U << 8) | (1U << 4) | (1U << 15);           // 全部置高（空闲态）
}

static __inline void PORT_JTAG_SETUP(void)
{
    PORT_SWD_SETUP();
}

static __inline void PORT_OFF(void)
{
    GPIOA->CRL = (GPIOA->CRL & ~(0xFU << 16)) | (0x4U << 16);                       // PA4 浮空
    GPIOA->CRH = (GPIOA->CRH & ~((0xFU << 0) | (0xFU << 28))) | (0x4U << 0) | (0x4U << 28);  // PA8/PA15 浮空
}

static __inline void DAP_SETUP(void)
{
    RCC->APB2ENR |= (1U << 2);
    JTAG_Set(SWD_ENABLE);
    PORT_SWD_SETUP();
}

static __inline uint8_t RESET_TARGET(void)
{
    return (0U);                        // 不使用专用复位序列
}

//------------------------------------------------------------------------------
// 字符串（DAP_Info 返回）
//
// 产品名必须含 "CMSIS-DAP" 子串：pyocd、Keil 等主机侧按这个关键字筛选探针
//   （pyocd 的 hidapi 后端：product_string 不含 "CMSIS-DAP" 且 VID/PID 不在已知
//    列表里就直接跳过设备）。名字可以自定义，但 "CMSIS-DAP" 不能少。
//
// 长度用 sizeof(字面量) 直接给出，不依赖 strlen 的运行时结果。
//------------------------------------------------------------------------------
static __inline uint8_t DAP_GetVendorString(char *str)
{
    memcpy(str, "XU", sizeof("XU"));
    return (uint8_t)sizeof("XU");                       /* 3：2 字符 + 结尾 0 */
}

static __inline uint8_t DAP_GetProductString(char *str)
{
    memcpy(str, "CMSIS-DAP", sizeof("CMSIS-DAP"));
    return (uint8_t)sizeof("CMSIS-DAP");                /* 10 */
}

static __inline uint8_t DAP_GetSerNumString(char *str)
{
    (void)str;
    return (0U);                        // 序列号由 USB 描述符提供
}

static __inline uint8_t DAP_GetTargetDeviceVendorString(char *str)
{
    (void)str;
    return (0U);
}

static __inline uint8_t DAP_GetTargetDeviceNameString(char *str)
{
    (void)str;
    return (0U);
}

static __inline uint8_t DAP_GetTargetBoardVendorString(char *str)
{
    (void)str;
    return (0U);
}

static __inline uint8_t DAP_GetTargetBoardNameString(char *str)
{
    (void)str;
    return (0U);
}

static __inline uint8_t DAP_GetProductFirmwareVersionString(char *str)
{
    memcpy(str, FW_VERSION, sizeof(FW_VERSION));
    return (uint8_t)sizeof(FW_VERSION);                 /* "1.0.1" + 结尾 0 = 6 */
}

#ifdef __cplusplus
}
#endif

#endif /* __DAP_CONFIG_H__ */
