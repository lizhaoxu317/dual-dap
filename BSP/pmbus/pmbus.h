/*
 * PMBus / I2C 软件主机
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __PMBUS_H
#define __PMBUS_H
#include "sys.h"

//PMBus/I2C 主机（软件模拟，PC11=SDA，PC12=SCL）
//注意：该总线与板载 24C02(0x50) 共用，4.7K 上拉到 3.3V
//仅支持 3.3V 目标，不做任何电平转换

//软件 I2C/PMBus 引脚：PB6=SCL，PB7=SDA（C6T6 48 脚没有 PC11/PC12）
#define PM_SDA_OUT   PBout(7)
#define PM_SCL_OUT   PBout(6)
#define PM_SDA_IN    PBin(7)
#define PM_SCL_IN    PBin(6)

//PMBus 常用命令
#define PM_CMD_PAGE            0x00
#define PM_CMD_OPERATION       0x01
#define PM_CMD_CLEAR_FAULTS    0x03
#define PM_CMD_STORE_USER_ALL  0x15
#define PM_CMD_RESTORE_USER_ALL 0x16
#define PM_CMD_VOUT_MODE       0x20
#define PM_CMD_VOUT_COMMAND    0x21
#define PM_CMD_VOUT_MAX        0x24
#define PM_CMD_VOUT_MARGIN_HIGH 0x25
#define PM_CMD_VOUT_MARGIN_LOW  0x26
#define PM_CMD_VOUT_OV_FAULT   0x40
#define PM_CMD_VOUT_UV_FAULT   0x44
#define PM_CMD_OT_FAULT_LIMIT  0x4F
#define PM_CMD_STATUS_WORD     0x79
#define PM_CMD_READ_VOUT       0x8B
#define PM_CMD_READ_IOUT       0x8C
#define PM_CMD_READ_TEMP1      0x8D
#define PM_CMD_REVISION        0x98
#define PM_CMD_MFR_ID          0x99
#define PM_CMD_MFR_MODEL       0x9A
#define PM_CMD_MFR_REVISION    0x9B

void PM_Init(void);                                     //初始化 PC11/PC12 为开漏输出
u8   PM_BusIdle(void);                                  //总线空闲检测（SDA/SCL 都为高返回 1）
u8   PM_Probe(u8 addr7);                                //探测 7 位地址
u8   PM_Scan(u8 *list, u8 max);                         //扫描 0x08~0x77，返回数量
u8   PM_ReadByte(u8 addr7, u8 cmd, u8 *dat);            //读 1 字节
u8   PM_ReadWord(u8 addr7, u8 cmd, u16 *dat);           //读 1 字（PMBus 低字节在前）
u8   PM_ReadBlock(u8 addr7, u8 cmd, u8 *buf, u8 max);   //块读（字符串），返回长度
u8   PM_SendByte(u8 addr7, u8 cmd);                     //只发命令字节（STORE/RESTORE/CLEAR）
u8   PM_WriteByte(u8 addr7, u8 cmd, u8 dat);            //写 1 字节
u8   PM_WriteWord(u8 addr7, u8 cmd, u16 dat);           //写 1 字（低字节在前）


#endif
