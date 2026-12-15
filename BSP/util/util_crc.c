/*
 * CRC-32 与 ADC 采样工具
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "sys.h"
#include "delay.h"
#include "util.h"

/* STM32F103 硬件 CRC：CRC-32 (poly 0x04C11DB7, 非反射, 初值 0xFFFFFFFF)。
 * 与 zlib crc32 不同，比较时需注意。
 * C6T6（32KB Flash）关闭 CRC 命令以省空间，用 -DNO_CRC 排除。 */
#ifndef NO_CRC
u32 hw_crc32(const void *buf, u32 len)
{
	const u32 *p = (const u32 *)buf;
	u32 n = len / 4, i;

	RCC->AHBENR |= (1u << 6);                  /* CRC 时钟 */
	CRC->CR = 1u;                              /* 复位 CRC 为 0xFFFFFFFF */
	for(i = 0; i < n; i++) CRC->DR = p[i];
	if(len & 3u)                               /* 不足 4 字节按 4 字节补 0 */
	{
		u32 tail = 0;
		const u8 *b = (const u8 *)buf;
		for(i = 0; i < (len & 3u); i++) tail |= (u32)b[(len & ~3u) + i] << (8 * i);
		CRC->DR = tail;
	}
	return CRC->DR;
}
#endif /* NO_CRC */

/* ADC1 单次采样。ch=0..7 对应 PA0..PA7 (ADC12_IN0..7)，ch=8/9 对应 PB0/PB1。 */
u16 adc_read(u8 ch)
{
	ADC_TypeDef *adc = ADC1;

	RCC->APB2ENR |= (1u << 9);                 /* ADC1 */
	RCC->CFGR &= ~(3u << 14);                  /* ADCPRE = PCLK2/2 = 36MHz */
	RCC->CFGR |= (1u << 14);

	adc->SR = 0;                               /* 清 EOC */
	adc->CR1 = 0;                              /* 12 位, 单通道 */
	adc->CR2 = (1u << 0);                      /* ADON，单通道非 DMA */
	adc->SMPR2 = 0xffffffffu;                  /* 所有通道 239.5 周期 */
	adc->SQR1 = 0;                             /* 1 次转换 */
	adc->SQR2 = 0;
	adc->SQR3 = (u32)(ch & 0x1fu);
	delay_us(2);
	adc->CR2 |= (1u << 22);                    /* SWSTART */
	{
		u32 t = 0;
		/* 等 EOC，最多约 1ms（239.5 周期的转换本身只要几十微秒）。
		 * 加超时是为了不因引脚/时钟异常卡死在主循环里。 */
		while(!(adc->SR & (1u << 1)) && ++t < 100000u) { }
		if(t >= 100000u) return 0xFFFFu;
	}
	return (u16)(adc->DR & 0x0fffu);
}
