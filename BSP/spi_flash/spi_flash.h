/*
 * SPI Flash（W25Qxx）驱动
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __SPI_FLASH_H
#define __SPI_FLASH_H
#include "sys.h"

//SPI1 总线：PA5=SCK PA6=MISO PA7=MOSI
//W25Q64 片选默认 PB0，可用 SPI1_SetCS() 改成别的脚（如板载 F_CS=PA2）

void SPI1_Init(void);
void SPI1_Release(void);
void SPI1_SetCS(GPIO_TypeDef *port, u8 bit);   //指定 W25Q 片选脚（推挽输出，默认高）
void SPI1_GetCS(GPIO_TypeDef **port, u8 *bit); //读当前片选脚

u32  W25_ReadID(void);              //JEDEC ID
u8   W25_ReadSR(void);
void W25_WriteSR(u8 sr);            //写状态寄存器（可清 BP 保护位）
void W25_WaitBusy(void);
void W25_Read(u32 addr, u8 *buf, u16 len);
void W25_EraseSector(u32 addr);     //4KB 扇区擦除
void W25_ChipErase(void);           //整片擦除（约 20~40 秒）
void W25_WritePage(u32 addr, const u8 *buf, u16 len);  //页内写，len<=256

#endif
