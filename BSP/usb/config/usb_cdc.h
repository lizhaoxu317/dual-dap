/*
 * CDC 虚拟串口
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __USB_CDC_H
#define __USB_CDC_H

#include "usb_type.h"

//==============================================================================
// CDC 虚拟串口（仅 CMSIS-DAP 身份下启用，接在接口 1/2）
//   EP3 IN  (0x83) 数据发送 64B
//   EP4 OUT (0x04) 数据接收 32B
//   EP5 IN  (0x85) 通知 16B
//==============================================================================

void CDC_Init(void);                    /* 配置端点（USB 复位时调用） */
void CDC_Reset(void);

uint8_t CDC_Send(uint8_t *buf, uint16_t len);   /* 阻塞发送，返回 1=成功 */
uint16_t CDC_Read(uint8_t *buf, uint16_t max);  /* 从接收缓冲取数据 */

/* 端点回调（由 usb_endp.c 调用） */
void CDC_DataIn(void);
void CDC_DataOut(void);
void CDC_CmdIn(void);

/* CDC 类请求（由 usb_prop.c 调用） */
uint8_t *CDC_GetLineCoding(uint16_t Length);
uint8_t  CDC_SetLineCoding(void);
uint8_t  CDC_SetControlLineState(void);

#endif
