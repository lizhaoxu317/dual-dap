/*
 * MSC（U 盘）功能
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __MSC_H
#define __MSC_H

#include "usb_type.h"

//==============================================================================
// USB 大容量存储（Bulk-Only Transport + SCSI 子集）
// 仅 CMSIS-DAP 身份启用：把 SPI Flash 映射成 U 盘（接口 3，EP6 IN / EP7 OUT）
//==============================================================================

void MSC_Reset(void);                    /* USB 复位时配置端点 */
void MSC_Task(void);                     /* 主循环：CBW/数据/CSW 状态机 */
void MSC_BotReset(void);                 /* Bulk-Only Reset 类请求 (0xFF) */
uint8_t *MSC_GetMaxLun(uint16_t Length); /* Get Max LUN 类请求 (0xFE) */

/* 供 CDC 命令 msc 显示状态 */
extern u8  g_msc_present;                /* 1 = 检测到 SPI Flash */
extern u32 g_msc_sectors;                /* 容量（512B 扇区数） */
extern u8  g_msc_state;                  /* 当前 BOT 状态 */

#endif
