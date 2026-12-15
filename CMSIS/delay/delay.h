/*
 * 延时与时基（DWT + SysTick）
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __DELAY_H
#define __DELAY_H

#include "sys.h"

/* 初始化时基（用 DWT 周期计数器做微秒延时，用 SysTick 1ms 中断做毫秒时基） */
void delay_init(u8 SYSCLK);

/* 毫秒延时：等 SysTick 中断累加的 tick */
void delay_ms(u16 nms);

/* 微秒延时：DWT 忙等，精度高、开销小 */
void delay_us(u32 nus);

/* 上电以来的毫秒数（由 SysTick 1ms 中断维护） */
u32  millis(void);

#endif
