/*
 * CDC 虚拟串口
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "usb_lib.h"
#include "usb_conf.h"
#include "usb_desc.h"
#include "usb_cdc.h"
#include "usb_pwr.h"                    /* bDeviceState：枚举完成前不能写端点 */
#include "alink.h"                      /* g_usb_mode：AL-Link 身份无 CDC 端点 */

//==============================================================================
// CDC 虚拟串口实现（环形发送队列 + 环形接收缓冲）
//   发送：CDC_Send 只入队，不阻塞；EP3 空闲时就地 kick 首包，
//         每包发完由 CDC_DataIn（EP3_IN 回调）出队续发。
//         长输出（如 spi rd 0 256、help）不再被截断。
//==============================================================================

#define CDC_RX_SIZE     256
/* 发送等待队列：防止忙时整段丢弃。
 * C6T6 只有 10KB RAM，队列按板子缩放（每项 32B + 1B 长度）。
 *   64 项 = 2KB，足以缓冲一条 256B 数据的 hex 回显（约 24 包）。 */
#if defined(BOARD_C8T6)
#define CDC_TX_QUEUE    128
#else
#define CDC_TX_QUEUE    64
#endif

static u8  s_rx[CDC_RX_SIZE];
static u16 s_rx_head = 0, s_rx_tail = 0;

static volatile u8  s_tx_busy = 0;

/* 发送等待队列（环形缓冲），每项最大 32 B（EP3 bulk max） */
static u8  s_tx_q[CDC_TX_QUEUE * 32];
static u16 s_tx_q_head = 0, s_tx_q_tail = 0;
static u8  s_tx_q_len[CDC_TX_QUEUE];

static u8  s_line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08 };  /* 115200 8N1 */

void CDC_Init(void)
{
    s_rx_head = s_rx_tail = 0;
    s_tx_busy = 0;
    s_tx_q_head = s_tx_q_tail = 0;

    /* EP3 IN：数据发送（32 字节，节省 PMA） */
    SetEPType(ENDP3, EP_BULK);
    SetEPTxAddr(ENDP3, ENDP3_TXADDR);
    SetEPTxCount(ENDP3, 0);
    SetEPRxStatus(ENDP3, EP_RX_DIS);
    SetEPTxStatus(ENDP3, EP_TX_NAK);

    /* EP4 OUT：数据接收（32 字节即可，节省 PMA） */
    SetEPType(ENDP4, EP_BULK);
    SetEPRxAddr(ENDP4, ENDP4_RXADDR);
    SetEPRxCount(ENDP4, 32);
    SetEPTxStatus(ENDP4, EP_TX_DIS);
    SetEPRxStatus(ENDP4, EP_RX_VALID);

    /* EP5 IN：通知（串口状态变化） */
    SetEPType(ENDP5, EP_INTERRUPT);
    SetEPTxAddr(ENDP5, ENDP5_TXADDR);
    SetEPTxCount(ENDP5, 16);
    SetEPRxStatus(ENDP5, EP_RX_DIS);
    SetEPTxStatus(ENDP5, EP_TX_NAK);
}

void CDC_Reset(void)
{
    s_rx_head = s_rx_tail = 0;
    s_tx_busy = 0;
    s_tx_q_head = s_tx_q_tail = 0;
}

/* 若 EP3 空闲则取出队首一项发出；返回 1=已启动一包，0=空闲中/队列空 */
static u8 tx_kick(void)
{
    u16 slot;
    u8  n;

    if (s_tx_busy) return 0;
    if (s_tx_q_head == s_tx_q_tail) return 0;

    slot = s_tx_q_tail;
    n    = s_tx_q_len[slot];
    s_tx_q_tail = (u16)((s_tx_q_tail + 1) % CDC_TX_QUEUE);
    if (n == 0) return 0;

    s_tx_busy = 1;                              /* 先置忙，避免重入抢发 */
    UserToPMABufferCopy(&s_tx_q[slot * 32], ENDP3_TXADDR, n);
    SetEPTxCount(ENDP3, n);
    SetEPTxValid(ENDP3);
    return 1;
}

uint8_t CDC_Send(uint8_t *buf, uint16_t len)
{
    /* 枚举完成前 EP3 的 PMA 地址还没由 CDC_Init 写入，写端点会冲出窗口；
     * AL-Link 身份根本没有 CDC 端点，一律丢弃。 */
    if (bDeviceState != CONFIGURED || g_usb_mode != USB_MODE_DAP)
        return 0;
    if (len == 0) return 1;

    /* 只入队，不阻塞主循环；每项最多 32 B */
    while (len)
    {
        u16 n = (len > 32) ? 32 : len;
        if ((s_tx_q_head + 1) % CDC_TX_QUEUE == s_tx_q_tail)
            break;                              /* 队列满，停止入队 */
        {
            u16 slot = s_tx_q_head;
            u16 i;
            for (i = 0; i < n; i++)
                s_tx_q[slot * 32 + i] = buf[i];
            s_tx_q_len[slot] = (u8)n;
            s_tx_q_head = (u16)((s_tx_q_head + 1) % CDC_TX_QUEUE);
        }
        buf += n;
        len = (u16)(len - n);
    }

    tx_kick();                                  /* 若此前空闲，立即发首包 */
    return 1;
}

uint16_t CDC_Read(uint8_t *buf, uint16_t max)
{
    u16 n = 0;
    while(n < max && s_rx_tail != s_rx_head)
    {
        buf[n++] = s_rx[s_rx_tail];
        s_rx_tail = (u16)((s_rx_tail + 1) % CDC_RX_SIZE);
    }
    return n;
}

void CDC_DataIn(void)
{
    s_tx_busy = 0;
    tx_kick();                                  /* 上一包发完，续发队列下一项 */
}

void CDC_DataOut(void)
{
    u16 cnt, i;
    u8 tmp[32];

    cnt = GetEPRxCount(ENDP4);
    if(cnt > 32) cnt = 32;
    if(cnt) PMAToUserBufferCopy(tmp, ENDP4_RXADDR, cnt);
    SetEPRxStatus(ENDP4, EP_RX_VALID);
    for(i = 0; i < cnt; i++)
    {
        u16 next = (u16)((s_rx_head + 1) % CDC_RX_SIZE);
        if(next != s_rx_tail)
        {
            s_rx[s_rx_head] = tmp[i];
            s_rx_head = next;
        }
    }
}

void CDC_CmdIn(void)
{
}

uint8_t *CDC_GetLineCoding(uint16_t Length)
{
    if(Length == 0)
    {
        pInformation->Ctrl_Info.Usb_wLength = 7;
        return 0;
    }
    return s_line_coding;
}

uint8_t CDC_SetLineCoding(void)
{
    /* 本固件不解析波特率（实际速率由 USB 决定），只需接受请求即可 */
    return USB_SUCCESS;
}

uint8_t CDC_SetControlLineState(void)
{
    return USB_SUCCESS;
}
