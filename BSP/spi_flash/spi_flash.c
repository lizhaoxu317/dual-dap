/*
 * SPI Flash（W25Qxx）驱动
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "spi_flash.h"
#include "delay.h"

//SPI1 + W25Qxx（PA5=SCK PA6=MISO PA7=MOSI）

//W25Q 片选可运行期指定：默认 PB0，部分板子板载 Flash 用 PA2(F_CS)
static GPIO_TypeDef *s_cs_port = GPIOB;
static u8 s_cs_bit = 0;

static void cs_flash(u8 v)
{
	if(v) s_cs_port->BSRR = (1u << s_cs_bit);
	else  s_cs_port->BRR  = (1u << s_cs_bit);
}

void SPI1_SetCS(GPIO_TypeDef *port, u8 bit)
{
	volatile u32 *cr = (bit < 8) ? &port->CRL : &port->CRH;
	u8 sh = (u8)((bit & 7) * 4);
	if(port == GPIOA)      RCC->APB2ENR |= (1u << 2);
	else if(port == GPIOB) RCC->APB2ENR |= (1u << 3);
	else if(port == GPIOC) RCC->APB2ENR |= (1u << 4);
	*cr = (*cr & ~(0xFu << sh)) | (0x3u << sh);     //推挽输出
	s_cs_port = port;
	s_cs_bit = bit;
	cs_flash(1);
}

void SPI1_GetCS(GPIO_TypeDef **port, u8 *bit)
{
	*port = s_cs_port;
	*bit = s_cs_bit;
}

static __inline u8 spi_rw(u8 d)
{
	u16 t;
	/* 加超时：SPI1 未使能或引脚异常时不至于卡死 */
	for(t = 0; (SPI1->SR & (1<<1)) == 0 && t < 10000u; t++);    //TXE
	SPI1->DR = d;
	for(t = 0; (SPI1->SR & (1<<0)) == 0 && t < 10000u; t++);    //RXNE
	return (u8)SPI1->DR;
}

void SPI1_Init(void)
{
	RCC->APB2ENR |= (1<<2) | (1<<3) | (1<<12);   //GPIOA, GPIOB, SPI1
	//PA5 SCK / PA7 MOSI 复用推挽 50MHz, PA6 MISO 浮空输入
	GPIOA->CRL &= ~((0xFu<<20) | (0xFu<<24) | (0xFu<<28));
	GPIOA->CRL |=  ((0xBu<<20) | (0x4u<<24) | (0xBu<<28));
	//PB1（SD 片选）推挽输出并拉高；W25 片选按当前设置重新初始化
	GPIOB->CRL &= ~(0xF << 4);
	GPIOB->CRL |=  (0x3 << 4);
	GPIOB->BSRR = (1 << 1);
	SPI1_SetCS(s_cs_port, s_cs_bit);

	SPI1->CR1 = 0;
	SPI1->CR1 = (1<<9) | (1<<8) | (1<<6) | (1<<2);  //SSM,SSI,SPE,MSTR
	SPI1->CR1 |= (1<<3);                            //PCLK2/4 = 18MHz（W25Q 0x03 读上限 50MHz）
	SPI1->CR1 &= ~((1<<7) | (1<<1) | (1<<0));       //LSBFIRST=0, CPOL=0, CPHA=0

	//唤醒：UART2 透传期间 PA2 被占用，重新初始化后发 0xAB 释放掉电模式
	cs_flash(0);
	delay_us(5);
	spi_rw(0xAB);
	delay_us(5);
	cs_flash(1);
	delay_ms(1);
}

void SPI1_Release(void)
{
	//把 PB0/PB1 置为浮空输入
	GPIOB->CRL &= ~((0xF<<0) | (0xF<<4));
	GPIOB->CRL |=  ((0x4<<0) | (0x4<<4));
}

u8 W25_ReadSR(void)
{
	u8 v;
	cs_flash(0);
	spi_rw(0x05);
	v = spi_rw(0xFF);
	cs_flash(1);
	return v;
}

void W25_WaitBusy(void)
{
	u16 t = 0;
	while((W25_ReadSR() & 0x01) && (++t < 20000)) delay_us(50);
}

u32 W25_ReadID(void)
{
	u32 id = 0;
	cs_flash(0);
	spi_rw(0x9F);
	id |= (u32)spi_rw(0xFF) << 16;
	id |= (u32)spi_rw(0xFF) << 8;
	id |= (u32)spi_rw(0xFF);
	cs_flash(1);
	return id;
}

void W25_Read(u32 addr, u8 *buf, u16 len)
{
	u16 i;
	cs_flash(0);
	spi_rw(0x03);
	spi_rw((u8)(addr>>16));
	spi_rw((u8)(addr>>8));
	spi_rw((u8)addr);
	for(i=0; i<len; i++) buf[i] = spi_rw(0xFF);
	cs_flash(1);
}

static void w25_write_enable(void)
{
	cs_flash(0);
	spi_rw(0x06);
	cs_flash(1);
}

void W25_WriteSR(u8 sr)
{
	w25_write_enable();
	cs_flash(0);
	spi_rw(0x01);
	spi_rw(sr);
	cs_flash(1);
	W25_WaitBusy();
}

void W25_EraseSector(u32 addr)
{
	w25_write_enable();
	cs_flash(0);
	spi_rw(0x20);
	spi_rw((u8)(addr>>16));
	spi_rw((u8)(addr>>8));
	spi_rw((u8)addr);
	cs_flash(1);
	W25_WaitBusy();
}

//整片擦除（0xC7）。8MB 器件约 20~40 秒，最多等 120 秒
void W25_ChipErase(void)
{
	u32 t0;
	w25_write_enable();
	cs_flash(0);
	spi_rw(0xC7);
	cs_flash(1);
	t0 = millis();
	delay_ms(1);
	while((W25_ReadSR() & 0x01) && (u32)(millis() - t0) < 120000u) delay_ms(20);
}

void W25_WritePage(u32 addr, const u8 *buf, u16 len)
{
	u16 i;
	if(len > 256) len = 256;
	w25_write_enable();
	cs_flash(0);
	spi_rw(0x02);
	spi_rw((u8)(addr>>16));
	spi_rw((u8)(addr>>8));
	spi_rw((u8)addr);
	for(i=0; i<len; i++) spi_rw(buf[i]);
	cs_flash(1);
	W25_WaitBusy();
}
