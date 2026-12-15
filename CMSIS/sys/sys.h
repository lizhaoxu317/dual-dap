/*
 * 时钟 / NVIC / GPIO 位带
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __SYS_H
#define __SYS_H

#include "stm32f10x.h"

/*==============================================================================
 * 系统底层：时钟初始化、NVIC、JTAG/SWD 引脚选择、位带 GPIO 访问
 *============================================================================*/

/*----------------------------- 位带访问 -------------------------------------*/
/* Cortex-M3 位带：外设区 0x40000000~0x400FFFFF 的每一位映射到别名区的一个 32 位字，
 * 读写这个字等于单独读写那一位，省掉读-改-写。
 *   别名地址 = 0x42000000 + (外设地址 - 0x40000000) * 32 + 位号 * 4            */
#define BITBAND_PERIPH(addr, bit) \
	(*(volatile u32 *)(0x42000000u + (((u32)(addr) - 0x40000000u) << 5) + ((u32)(bit) << 2)))

#define PAout(n)   BITBAND_PERIPH(&GPIOA->ODR, (n))     /* PA0~15 输出 */
#define PAin(n)    BITBAND_PERIPH(&GPIOA->IDR, (n))     /* PA0~15 输入 */
#define PBout(n)   BITBAND_PERIPH(&GPIOB->ODR, (n))
#define PBin(n)    BITBAND_PERIPH(&GPIOB->IDR, (n))
#define PCout(n)   BITBAND_PERIPH(&GPIOC->ODR, (n))
#define PCin(n)    BITBAND_PERIPH(&GPIOC->IDR, (n))

/*--------------------- JTAG/SWD 引脚配置（AFIO->MAPR 的 SWJ_CFG） -------------*/
#define JTAG_SWD_ENABLE    0x00u    /* 000：JTAG + SWD 全开（复位默认） */
#define SWD_ENABLE         0x02u    /* 010：关 JTAG，保留 SWD，释放 PA15/PB3/PB4 */
#define JTAG_SWD_DISABLE   0x04u    /* 100：全关，PA13/PA14 变普通 IO */

/*----------------------------- 接口 -----------------------------------------*/
void Stm32_Clock_Init(u8 PLL);                              /* HSE × PLL，USB 48MHz */
void MY_NVIC_Init(u8 pre, u8 sub, u8 ch, u8 group);          /* 设优先级分组并使能中断 */
void JTAG_Set(u8 mode);                                     /* 选 JTAG/SWD 引脚模式 */

#endif
