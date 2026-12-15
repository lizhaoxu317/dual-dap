/*
 * 延时与时基（DWT + SysTick）
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "delay.h"

/* 延时与时基
 *   delay_us : 用 DWT 周期计数器忙等，不再每次重装 SysTick（调用开销约 3 个周期）
 *   delay_ms : 等待 SysTick 1ms 中断累加的毫秒数
 *   millis() : 上电以来的毫秒数，供呼吸灯/身份切换等非阻塞逻辑使用
 */

#define DEMCR       (*(volatile u32 *)0xE000EDFC)
#define DWT_CTRL    (*(volatile u32 *)0xE0001000)
#define DWT_CYCCNT  (*(volatile u32 *)0xE0001004)

static u32 fac_us = 0;              //每微秒的 DWT 周期数（= SYSCLK，单位 MHz）
static u32 fac_ms = 0;              //每毫秒的 SysTick 节拍数
volatile u32 g_ms_tick = 0;         //上电以来的毫秒数

void delay_init(u8 SYSCLK)
{
	DEMCR |= (1u << 24);                    //TRCENA：使能 DWT
	DWT_CTRL |= (1u << 0);                  //CYCCNTENA：开始计数
	DWT_CYCCNT = 0;
	fac_us = (u32)SYSCLK;
	fac_ms = (u32)SYSCLK * 1000u;

	//SysTick 1ms 中断作为毫秒时基（最低优先级，不打断 USB）
	NVIC_SetPriority(SysTick_IRQn, 15);
	SysTick->LOAD = fac_ms - 1u;
	SysTick->VAL = 0;
	SysTick->CTRL = 0x07;                   //HCLK / 中断 / 使能
}

void SysTick_Handler(void)
{
	g_ms_tick++;
}

u32 millis(void)
{
	return g_ms_tick;
}

void delay_us(u32 nus)
{
	u32 start = DWT_CYCCNT;
	u32 ticks = nus * fac_us;
	while((DWT_CYCCNT - start) < ticks) { }
}

void delay_ms(u16 nms)
{
	u32 start = g_ms_tick;
	while((u32)(g_ms_tick - start) < (u32)nms) { }
}
