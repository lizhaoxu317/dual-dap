/*
 * AL-Link 协议引擎
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __ALINK_H
#define __ALINK_H

#include "sys.h"

//==============================================================================
// AL-Link 协议引擎（USB-JTAG-Cable, VID 0x336C / PID 0x1002）
//
// 协议行为与 openFPGALoader 的 anlogicCable 主机侧驱动互操作：
//   EP 0x07 OUT : 2 字节命令 {cmd, param}
//   EP 0x06 OUT : 数据，512 字节（USB 自动拆成 8 个 64 字节包）
//   EP 0x82 IN  : 回读，512 字节
//   数据字节：每字节 2 个相位，bit[2:0]=相位A、bit[6:4]=相位B，均为 {TCK,TDI,TMS}
//            回读字节 bit4 = 相位B 之后采到的 TDO
//   引脚：PB12=TMS  PB13=TCK  PB14=TDO  PB15=TDI  PC13=状态灯
//
// 同一份固件里还有 CMSIS-DAP / PMBus / 串口 / SPI，两种 USB 身份二选一
// （一个 USB 设备只能有一个 VID/PID），上电时由 g_usb_mode 决定。
//==============================================================================

#define USB_MODE_DAP        0
#define USB_MODE_ALINK      1

extern u8 g_usb_mode;
extern u32 g_cfg;               /* 用户配置（Flash 持久化，0xFFFFFFFF = 全默认） */

/* 保存用户配置到参数页（保留身份/标记字段） */
void ALINK_CfgStore(u32 cfg);

/* 参数页内容是否有效（magic/magic2 与配置校验都对得上） */
u8 ALINK_ParamValid(void);

//上电选择身份：读 Flash 持久化模式 + 1 秒内二次上电检测
void ALINK_ModeInit(void);
//主循环调用：启动 1 秒后清除“刚上电”标记（只写一次 Flash）
void ALINK_ModePoll(void);
//切换并持久化身份（掉电保持）
void ALINK_ModeSet(u8 mode);
//切换到指定身份：软断开 USB + 复位（复位后按新身份枚举）
void ALINK_ModeSwitch(u8 mode);
//强制切换到另一种身份并软复位
void ALINK_ModeToggle(void);

//USB 设备栈启动（AL-Link 身份）
void ALINK_Init(void);
//USB 复位时清空引擎状态
void ALINK_Reset(void);
//丢弃 EP2 尚未发完的回读数据（新会话开始时调用）
void ALINK_FlushReadback(void);

//EP 0x07 OUT 的 2 字节命令
void ALINK_CmdPacket(const u8 *p, u16 n);
//EP 0x06 OUT 的数据包
void ALINK_DataPacket(const u8 *p, u16 n);
//取下一块待发送的 IN 数据（最多 64 字节），返回长度，0 表示没有
u16  ALINK_NextChunk(u8 *dst);
//是否还有待发送数据
u8   ALINK_HasData(void);

#endif
