/*
 * 软件 JTAG / SVF 播放
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __JTAG_H
#define __JTAG_H
#include "sys.h"

//软件 JTAG（单芯片引脚规划）
//PB12=TMS  PB13=TCK  PB14=TDO(输入)  PB15=TDI
//注意：JTAG 与 SWD 共用引脚冲突时，先调 JTAG_Set(SWD_ENABLE) 关闭 JTAG 保留 SWD

void JTAG_Init(void);
u8   JTAG_ReadID(u32 *ids, u8 max, u8 *count);   //读 IDCODE，最多 max 个 32 位
void JTAG_TapReset(void);                        //把 TAP 拉回 RESET/IDLE
u8   JTAG_SvfLine(char *line);                   //执行一行 SVF，返回错误位数
void JTAG_SvfBegin(void);
void JTAG_SvfEnd(void);

#endif
