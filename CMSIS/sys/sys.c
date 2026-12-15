/*
 * 时钟 / NVIC / GPIO 位带
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "sys.h"

/*==============================================================================
 * 系统底层实现（时钟 / NVIC / JTAG-SWD 引脚）
 *============================================================================*/

/*--------------------------- 时钟 -------------------------------------------*/
/* 以外部 8MHz 晶振为源，PLL = HSE × PLL，切到 PLL 作为系统时钟。
 * 固定分频：AHB = SYSCLK，APB1 = SYSCLK/2，APB2 = SYSCLK；USBPRE=0 → USB = SYSCLK/1.5。
 * Stm32_Clock_Init(9) → 72MHz，USB 48MHz。
 * HSE 起不来时退回 HSI 8MHz（此时 USB 不能工作，但芯片还活着，便于排查）。 */
void Stm32_Clock_Init(u8 PLL)
{
	u32 retry;

	/* 外设与时钟寄存器恢复到默认，向量表指回 Flash */
	RCC->APB1RSTR = 0;
	RCC->APB2RSTR = 0;
	RCC->AHBENR   = 0x00000014u;                 /* SRAM + FLITF */
	RCC->APB2ENR  = 0;
	RCC->APB1ENR  = 0;
	RCC->CR      |= (1u << 0);                   /* HSION */
	RCC->CFGR    &= 0xF8FF0000u;
	RCC->CR      &= 0xFEF6FFFFu;                 /* HSEON / CSSON / PLLON = 0 */
	RCC->CR      &= 0xFFFBFFFFu;                 /* HSEBYP = 0 */
	RCC->CFGR    &= 0xFF80FFFFu;
	RCC->CIR      = 0;
	SCB->VTOR     = 0x08000000u;

	RCC->CR |= (1u << 16);                       /* HSEON */
	/* 晶振起振时间与板子有关（典型 1~5ms，慢的能到 10ms 以上），
	 * 此时还在 HSI 8MHz，循环 20 万次约 150ms，足够覆盖最慢的晶振 */
	for(retry = 0; retry < 200000u; retry++)
		if(RCC->CR & (1u << 17)) break;          /* 等 HSERDY */
	if(!(RCC->CR & (1u << 17)))
	{
		FLASH->ACR = 0x12;                       /* HSI 8MHz 只需 1 个等待周期 */
		return;
	}

	RCC->CFGR  = 0x00000400u;                    /* APB1/2，APB2/1，AHB/1 */
	RCC->CFGR |= ((u32)(PLL - 2u) & 0x0Fu) << 18;/* PLLMUL：0 表示 ×2 */
	RCC->CFGR |= (1u << 16);                     /* PLLSRC = HSE */
	FLASH->ACR = 0x32;                           /* 2 等待周期 + 预取 */

	RCC->CR |= (1u << 24);                       /* PLLON */
	while(!(RCC->CR & (1u << 25))) { }           /* 等 PLLRDY */

	RCC->CFGR = (RCC->CFGR & ~3u) | 2u;          /* SW = PLL */
	while(((RCC->CFGR >> 2) & 3u) != 2u) { }     /* 等 SWS 确认 */
}

/*--------------------------- NVIC -------------------------------------------*/
/* 优先级分组：组 0~4，分别对应 0/1/2/3/4 位抢占优先级 */
static void nvic_group(u8 group)
{
	SCB->AIRCR = (SCB->AIRCR & 0x0000F8FFu) | 0x05FA0000u
	           | (((u32)(~group) & 0x07u) << 8);
}

/* pre = 抢占优先级，sub = 响应优先级，ch = 中断号，group = 分组 */
void MY_NVIC_Init(u8 pre, u8 sub, u8 ch, u8 group)
{
	u32 pri;

	nvic_group(group);
	pri  = ((u32)pre << (4u - group)) | ((u32)sub & (0x0Fu >> group));
	NVIC->ISER[ch >> 5] = 1u << (ch & 0x1Fu);
	NVIC->IP[ch] = (u8)((pri & 0x0Fu) << 4);
}

/*----------------------- JTAG / SWD 引脚选择 --------------------------------*/
/* 由 AFIO->MAPR 的 SWJ_CFG 决定 PA13/PA14/PA15/PB3/PB4 归调试口还是普通 IO。 */
void JTAG_Set(u8 mode)
{
	RCC->APB2ENR |= (1u << 0);                                   /* AFIO 时钟 */
	AFIO->MAPR = (AFIO->MAPR & ~(7u << 24))
	           | (((u32)mode & 0x07u) << 24);
}
