/*
 * CMSIS-DAP 调试器
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "cmsis_dap.h"
#include "DAP.h"
#include "delay.h"
#include "usb_lib.h"
#include "usb_conf.h"
#include "usb_desc.h"

//==============================================================================
// CMSIS-DAP 命令层：使用 ARM CMSIS-DAP 实现（DAP.c），本文件只做两件事：
//   1. DAP_Init()  —— USB 设备栈初始化 + DAP_Setup()
//   2. DAP_Process() —— 把一包 HID 命令交给 DAP_ProcessCommand()
// 不做任何协议解析，避免与 CMSIS-DAP 实现产生偏差。
//==============================================================================

//USB 初始化：时钟、NVIC、DAP 初始化（时钟延迟/引脚）、设备栈
//注意顺序：必须先把 USB 外设和端点全部配置好，最后才释放 D+。
//反过来（先放 D+ 再初始化）会让主机在设备还没准备好时就发起枚举，
//表现就是上电后大概率出现“未知 USB 设备”，复位一次才正常。
void DAP_Init(void)
{
	Set_USBClock();
	USB_Interrupts_Config();
	DAP_Setup();                 //初始化 DAP_Data 与调试端口引脚
	USB_Init();                  //端点/PMA/中断全部就绪（此时 D+ 仍为低）

	GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x4U << 16);   //PA12 浮空输入 = 放行 D+
	delay_ms(20);
}

//处理一条 CMSIS-DAP 命令，返回响应字节数
u16 DAP_Process(u8 *req, u16 reqlen, u8 *resp)
{
	(void)reqlen;                //按固定包长（DAP_PACKET_SIZE=64）处理
	return (u16)DAP_ProcessCommand(req, resp);
}
