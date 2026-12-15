/*
 * CMSIS-DAP 调试器
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __CMSIS_DAP_H
#define __CMSIS_DAP_H
#include "sys.h"

//CMSIS-DAP 上层：USB 初始化 + 把命令转发给 CMSIS-DAP 实现（DAP.c）
void DAP_Init(void);
u16  DAP_Process(u8 *req, u16 reqlen, u8 *resp);

#endif
