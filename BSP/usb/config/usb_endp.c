/*
 * USB 端点回调
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "usb_lib.h"
#include "usb_desc.h"
#include "usb_pwr.h"
#include "usb_istr.h"
#include "cmsis_dap.h"
#include "alink.h"

#define ENDP7_CMD_NUM   ((u8)7)

#ifdef ENABLE_MSC
void MSC_EP7_OUT_Callback(void);        /* msc.c：U 盘数据输出 */
#endif

//==============================================================================
// USB 端点回调
//   DAP 模式：EP1 IN = 响应，EP2 OUT = 命令
//   AL-Link 模式：EP6 OUT = 数据，EP7 OUT = 命令，EP2 IN = 回读
//==============================================================================

/*----------------------------- DAP 模式 -----------------------------*/
static u8 DAP_Req[64];
static u8 DAP_Resp[64];
volatile u8 DAP_TxBusy = 0;

volatile u32 g_ep2_out_cnt = 0;
volatile u32 g_ep2_len = 0;
volatile u32 g_ep2_cmd = 0;
volatile u32 g_ep1_in_cnt = 0;
volatile u32 g_ep_resp_len = 0;

void EP1_IN_Callback(void)
{
	DAP_TxBusy = 0;
	g_ep1_in_cnt++;
}

void EP2_OUT_Callback(void)
{
	u16 cnt, rlen;

	if(g_usb_mode != USB_MODE_DAP) return;

	g_ep2_out_cnt++;
	cnt = GetEPRxCount(ENDP2);
	if(cnt > 64) cnt = 64;
	g_ep2_len = cnt;
	PMAToUserBufferCopy(DAP_Req, ENDP2_RXADDR, cnt);
	SetEPRxStatus(ENDP2, EP_RX_VALID);          /* 重新使能接收 */
	if(cnt > 0) g_ep2_cmd = DAP_Req[0];

	rlen = DAP_Process(DAP_Req, cnt, DAP_Resp);
	if(rlen > 64) rlen = 64;
	g_ep_resp_len = rlen;
	{
		u16 i;
		for(i = rlen; i < 64; i++) DAP_Resp[i] = 0;   /* HID 输入报告必须整包 64 字节 */
		UserToPMABufferCopy(DAP_Resp, ENDP1_TXADDR, 64);
		SetEPTxCount(ENDP1, 64);
		SetEPTxValid(ENDP1);
		DAP_TxBusy = 1;
	}
}

/*--------------------------- AL-Link 模式 ---------------------------*/
static u8  s_in_busy = 0;
static u8  s_in_tmp[64];
static u8  s_out_buf[64];

volatile u32 g_al_cmd_cnt = 0;
volatile u32 g_al_data_cnt = 0;
volatile u32 g_al_in_cnt = 0;
volatile u32 g_al_last_cmd = 0;

//把下一块回读数据装进 EP2 IN；没有数据就 NAK
static void alink_in_poll(void)
{
	u16 n;
	if(s_in_busy) return;
	n = ALINK_NextChunk(s_in_tmp);
	if(n == 0)
	{
		SetEPTxStatus(ENDP2, EP_TX_NAK);
		return;
	}
	UserToPMABufferCopy(s_in_tmp, ENDP2_TXADDR, n);
	SetEPTxCount(ENDP2, n);
	SetEPTxValid(ENDP2);
	s_in_busy = 1;
}

void ALINK_EP2_IN_Callback(void)
{
	s_in_busy = 0;
	g_al_in_cnt++;
	alink_in_poll();
}

/* 丢弃尚未发完的回读数据。
 * TD 每次新开一次下载都会先发 cmd 1，此时必须把上一轮残留的 IN 数据清掉，
 * 否则新会话读到的头几个 64 字节是旧数据，IDCODE 比对会整体错位
 * （表现为 "read = 0x00 ref = 0x01"，而且只有断电/复位才能恢复）。 */
void ALINK_FlushReadback(void)
{
	s_in_busy = 0;
	SetEPTxStatus(ENDP2, EP_TX_NAK);
}

void ALINK_EP7_OUT_Callback(void)
{
	u16 cnt;
	cnt = GetEPRxCount(ENDP7_CMD_NUM);
	if(cnt > 64) cnt = 64;
	if(cnt > 0) PMAToUserBufferCopy(s_out_buf, ENDP7_CMD_RXADDR, cnt);
	SetEPRxStatus(ENDP7_CMD_NUM, EP_RX_VALID);
	g_al_cmd_cnt++;
	if(cnt >= 2) g_al_last_cmd = s_out_buf[0];
	ALINK_CmdPacket(s_out_buf, cnt);
	alink_in_poll();
}

/* EP7 两种身份共用：DAP 身份（开了 ENABLE_MSC）时归 U 盘，AL-Link 身份时归命令端点。
 * 两边用的 PMA 缓冲地址不同，但都由各自的身份初始化流程设置，这里只做分发。 */
void USB_EP7_OUT_Dispatch(void)
{
#ifdef ENABLE_MSC
	if(g_usb_mode == USB_MODE_DAP) { MSC_EP7_OUT_Callback(); return; }
#endif
	ALINK_EP7_OUT_Callback();
}

void ALINK_EP6_OUT_Callback(void)
{
	u16 cnt;
	cnt = GetEPRxCount(ENDP6);
	if(cnt > 64) cnt = 64;
	if(cnt > 0) PMAToUserBufferCopy(s_out_buf, ENDP6_RXADDR, cnt);
	SetEPRxStatus(ENDP6, EP_RX_VALID);
	g_al_data_cnt++;
	ALINK_DataPacket(s_out_buf, cnt);
	alink_in_poll();
}
