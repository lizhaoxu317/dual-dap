/*
 * MSC（U 盘）功能
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "usb_lib.h"
#include "usb_conf.h"
#include "usb_desc.h"
#include "alink.h"
#include "msc.h"
#include "spi_flash.h"
#include "delay.h"
#include <string.h>

//==============================================================================
// USB 大容量存储（Bulk-Only Transport）
//   EP6 IN  (0x86) Bulk 16B  -> 数据 / CSW
//   EP7 OUT (0x07) Bulk 16B  -> CBW / 数据
//   只在 DAP 身份挂在接口 3；AL-Link 身份描述符不含该接口
//
// 写策略：4KB 扇区缓存。Host 按 512B 写，缓存攒满一整个 4KB 扇区、换扇区、
// 收到 SYNCHRONIZE CACHE 或空闲 1.5s 时才真正擦写，避免 8 倍擦除放大。
//==============================================================================

#define MSC_PKT     16
#define MSC_SECT    512u
#define CACHE_SECT  4096u
#define CACHE_INV   0xFFFFFFFFu

enum { ST_IDLE = 0, ST_DIN, ST_WOUT, ST_CSW };

u8  g_msc_present = 0;
u32 g_msc_sectors = 0;
u8  g_msc_state   = 0;

static u8 s_cbw[31];
static u8 s_buf[MSC_SECT];          /* 一个扇区：读缓冲与写暂存共用 */
static u8 s_csw[13];
static u8 s_cache[CACHE_SECT];      /* 4KB 读-改-写缓存 */

static volatile u16 s_cbw_cnt;
static volatile u8  s_cbw_ready;
static volatile u8  s_rx_mode;      /* 0 = 收 CBW，1 = 收写数据 */
static volatile u16 s_rx_cnt;       /* 已收到的数据字节数（ST_WOUT） */
static volatile u8  s_rx_on;        /* 1 = 允许 EP7 继续收数据 */
static const u8 *s_txp;
static volatile u16 s_tx_len, s_tx_pos;
static volatile u8  s_tx_busy;

static u8  s_state;                 /* 主循环状态机 */
static u32 s_tag;                   /* CBW tag，原样回给 CSW */
static u32 s_dlen;                  /* CBW 声明的数据长度 */
static u32 s_rd_lba;
static u32 s_wr_lba;
static u16 s_left;                  /* 剩余扇区数 */
static u32 s_cache_sec = CACHE_INV;
static u8  s_dirty;
static u8  s_status;
static u8  s_sense;                 /* 上次失败的错误码（REQUEST SENSE 返回） */
static u32 s_residue;               /* CSW 里回报的剩余字节数 */
static u8  s_hw;                    /* SPI / 容量已初始化 */
static u32 s_idle_ms;               /* 写缓存最后一次被写的时刻（millis） */
static u8  s_idle_armed;            /* 是否有待刷新的脏缓存 */

static u32 rd32le(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u32 rd32be(const u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

static void wr32be(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

static void wr32le(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/*---------------------------- SPI Flash 访问 ----------------------------*/

static void cache_flush(void)
{
    u32 base;
    u8 p;

    if(!s_dirty) return;
    s_dirty = 0;
    s_idle_armed = 0;
    if(!g_msc_present) return;

    base = s_cache_sec << 12;
    W25_EraseSector(base);
    for(p = 0; p < 16; p++)
        W25_WritePage(base + (u32)p * 256u, s_cache + (u16)p * 256u, 256);
}

static void block_read(u32 lba)
{
    u32 addr = lba << 9;

    if(g_msc_present && s_dirty && s_cache_sec == (addr >> 12))
        memcpy(s_buf, s_cache + (addr & 0xFFFu), MSC_SECT);
    else if(g_msc_present)
        W25_Read(addr, s_buf, (u16)MSC_SECT);
    else
        memset(s_buf, 0xFF, MSC_SECT);          /* 无 Flash：返回空数据，不挂起 */
}

static void block_write(u32 lba)
{
    u32 addr = lba << 9;
    u32 sec  = addr >> 12;

    if(!g_msc_present) return;

    if(s_cache_sec != sec)
    {
        cache_flush();
        W25_Read(sec << 12, s_cache, (u16)CACHE_SECT);
        s_cache_sec = sec;
        s_dirty = 0;
    }
    memcpy(s_cache + (addr & 0xFFFu), s_buf, MSC_SECT);
    s_dirty = 1;
    s_idle_ms = millis();
    s_idle_armed = 1;
}

/*------------------------------- IN 方向 --------------------------------*/

static void tx_kick(void)
{
    u16 n;

    if(s_tx_pos >= s_tx_len)
    {
        s_tx_busy = 0;
        SetEPTxStatus(ENDP6, EP_TX_NAK);
        return;
    }
    n = (u16)(s_tx_len - s_tx_pos);
    if(n > MSC_PKT) n = MSC_PKT;
    UserToPMABufferCopy((u8 *)s_txp + s_tx_pos, ENDP6_TXADDR, n);
    SetEPTxCount(ENDP6, n);
    SetEPTxValid(ENDP6);
    s_tx_pos = (u16)(s_tx_pos + n);
}

static void tx_start(const u8 *p, u16 len)
{
    s_txp    = p;
    s_tx_len = len;
    s_tx_pos = 0;
    s_tx_busy = 1;
    tx_kick();
}

/* 端点回调（usb_conf.h 映射到这里） */
void MSC_EP6_IN_Callback(void)
{
    tx_kick();
}

void MSC_EP7_OUT_Callback(void)
{
    u16 n, i;
    u8 t[MSC_PKT];

    n = GetEPRxCount(ENDP7);
    if(n > MSC_PKT) n = MSC_PKT;
    if(n) PMAToUserBufferCopy(t, ENDP7_RXADDR, n);

    if(s_rx_mode == 0)
    {
        /* 收集 31 字节 CBW */
        for(i = 0; i < n && s_cbw_cnt < 31; i++) s_cbw[s_cbw_cnt++] = t[i];
        if(s_cbw_cnt >= 31) s_cbw_ready = 1;
        else SetEPRxStatus(ENDP7, EP_RX_VALID);
    }
    else if((u16)(s_rx_cnt + n) <= MSC_SECT)
    {
        /* 写数据：攒满 512B 后暂停接收，由主循环搬到 4KB 缓存 */
        for(i = 0; i < n; i++) s_buf[s_rx_cnt + i] = t[i];
        s_rx_cnt = (u16)(s_rx_cnt + n);
        if(s_rx_cnt >= MSC_SECT) s_rx_on = 0;
        else SetEPRxStatus(ENDP7, EP_RX_VALID);
    }
    /* 其它情况不重新使能 -> 自然 NAK，形成流控 */
}

/*------------------------------- CSW ----------------------------------*/

static void send_csw(void)
{
    wr32le(s_csw, 0x53425355u);        /* dCSWSignature "USBS" */
    wr32le(s_csw + 4, s_tag);          /* dCSWTag */
    wr32le(s_csw + 8, s_residue);      /* dCSWDataResidue */
    s_csw[12] = s_status;              /* 0=passed 1=failed */

    s_state = ST_CSW;
    tx_start(s_csw, 13);
}

static void fail_csw(void)
{
    s_sense = 0x05;                 /* ILLEGAL REQUEST */
    s_status = 1;
    send_csw();
}

static void din(u8 *p, u16 len)
{
    s_left = 0;
    if(s_dlen > len && s_dlen <= MSC_SECT)
    {
        /* Host 要的比我们给的协议数据多：补零补齐，避免短包被判为传输错误 */
        memset(p + len, 0, (u16)(s_dlen - len));
        len = (u16)s_dlen;
        s_residue = 0;
    }
    else if(s_dlen < len)
    {
        len = (u16)s_dlen;
        s_residue = 0;
    }
    else
    {
        s_residue = s_dlen - len;
    }
    if(len == 0) { send_csw(); return; }
    s_state = ST_DIN;
    tx_start(p, len);
}

/*------------------------------- SCSI ---------------------------------*/

static void bot_cmd(void)
{
    u8 *cdb = s_cbw + 15;
    u32 lba;
    u16 n;

    s_tag  = rd32le(s_cbw + 4);         /* dCBWTag */
    s_dlen = rd32le(s_cbw + 8);
    s_status = 0;
    s_residue = 0;

    switch(cdb[0])
    {
    case 0x00:                          /* TEST UNIT READY */
    case 0x1B:                          /* START STOP UNIT */
    case 0x1E:                          /* PREVENT ALLOW MEDIUM REMOVAL */
    case 0x2F:                          /* VERIFY(10) */
        send_csw();
        break;

    case 0x03:                          /* REQUEST SENSE */
        memset(s_buf, 0, 18);
        s_buf[0] = 0x70;
        s_buf[2] = s_sense;             /* sense key */
        s_buf[7] = 10;                  /* 附加长度 */
        if(s_sense) { s_buf[12] = 0x20; s_buf[13] = 0x00; }  /* ASC/ASCQ */
        s_sense = 0;
        din(s_buf, 18);
        break;

    case 0x12:                          /* INQUIRY */
        if(cdb[1] & 1)
        {
            if(cdb[2] == 0x00)          /* 支持的 VPD 页列表 */
            {
                s_buf[0] = 0x00; s_buf[1] = 0x00;
                s_buf[2] = 0x00; s_buf[3] = 2;
                s_buf[4] = 0x00; s_buf[5] = 0x80;
                din(s_buf, 6);
            }
            else if(cdb[2] == 0x80)     /* 序列号 */
            {
                s_buf[0] = 0x00; s_buf[1] = 0x80;
                s_buf[2] = 0x00; s_buf[3] = 12;
                memcpy(s_buf + 4, "W25QSPI000001", 12);
                din(s_buf, 16);
            }
            else fail_csw();
        }
        else
        {
            memset(s_buf, 0, 36);
            s_buf[0] = 0x00;            /* 直接访问块设备 */
            s_buf[1] = 0x80;            /* 可移动 */
            s_buf[2] = 0x05;            /* SPC-3 */
            s_buf[3] = 0x02;            /* 响应格式 */
            s_buf[4] = 31;              /* 附加长度 */
            memcpy(s_buf + 8,  "W25Q    ", 8);
            memcpy(s_buf + 16, "SPI FLASH DISK  ", 16);
            memcpy(s_buf + 32, "1.00", 4);
            din(s_buf, 36);
        }
        break;

    case 0x25:                          /* READ CAPACITY(10) */
        wr32be(s_buf, g_msc_sectors ? (g_msc_sectors - 1) : 0);
        wr32be(s_buf + 4, MSC_SECT);
        din(s_buf, 8);
        break;

    case 0x1A:                          /* MODE SENSE(6)：不写保护 */
        s_buf[0] = 3; s_buf[1] = 0; s_buf[2] = 0; s_buf[3] = 0;
        din(s_buf, 4);
        break;

    case 0x5A:                          /* MODE SENSE(10)：只有 8 字节头 */
        memset(s_buf, 0, 8);
        s_buf[1] = 6;                   /* mode data length */
        din(s_buf, 8);
        break;

    case 0x23:                          /* READ FORMAT CAPACITIES */
        memset(s_buf, 0, 12);
        s_buf[3] = 8;                   /* 容量列表长度 */
        wr32be(s_buf + 4, g_msc_sectors);
        s_buf[8] = 0x02;                /* 已格式化介质 */
        din(s_buf, 12);
        break;

    case 0x28:                          /* READ(10) */
    case 0x2A:                          /* WRITE(10) */
        lba = rd32be(cdb + 2);
        n   = (u16)(((u16)cdb[7] << 8) | cdb[8]);
        if(n == 0) { send_csw(); break; }
        if(lba >= g_msc_sectors || (u32)n > g_msc_sectors - lba ||
           (u32)n * MSC_SECT > s_dlen)
        {
            fail_csw();
            break;
        }
        if(cdb[0] == 0x28)
        {
            s_rd_lba = lba;
            s_left   = n;
            s_residue = s_dlen - (u32)n * MSC_SECT;
            block_read(s_rd_lba);
            s_rd_lba++;
            s_left--;
            s_state = ST_DIN;
            tx_start(s_buf, (u16)MSC_SECT);
        }
        else
        {
            s_wr_lba = lba;
            s_left   = n;
            s_rx_cnt = 0;
            s_rx_on  = 1;
            s_rx_mode = 1;
            s_state  = ST_WOUT;
            SetEPRxStatus(ENDP7, EP_RX_VALID);
        }
        break;

    case 0x35:                          /* SYNCHRONIZE CACHE(10) */
        cache_flush();
        send_csw();
        break;

    default:
        fail_csw();
        break;
    }
}

/*------------------------------- 状态机 -------------------------------*/

void MSC_Reset(void)
{
    s_state     = ST_IDLE;
    s_cbw_cnt   = 0;
    s_cbw_ready = 0;
    s_rx_mode   = 0;
    s_rx_cnt    = 0;
    s_rx_on     = 0;
    s_tx_busy   = 0;
    s_tx_len    = 0;
    s_tx_pos    = 0;

    /* EP6 IN：数据/CSW */
    SetEPType(ENDP6, EP_BULK);
    SetEPTxAddr(ENDP6, ENDP6_TXADDR);
    SetEPTxCount(ENDP6, 0);
    SetEPRxStatus(ENDP6, EP_RX_DIS);
    SetEPTxStatus(ENDP6, EP_TX_NAK);

    /* EP7 OUT：CBW/数据 */
    SetEPType(ENDP7, EP_BULK);
    SetEPRxAddr(ENDP7, ENDP7_RXADDR);
    SetEPRxCount(ENDP7, MSC_PKT);
    SetEPTxStatus(ENDP7, EP_TX_DIS);
    SetEPRxStatus(ENDP7, EP_RX_VALID);
}

void MSC_BotReset(void)
{
    MSC_Reset();
}

uint8_t *MSC_GetMaxLun(uint16_t Length)
{
    static u8 lun = 0;

    if(Length == 0)
    {
        pInformation->Ctrl_Info.Usb_wLength = 1;
        return 0;
    }
    return &lun;
}

void MSC_Task(void)
{
    if(g_usb_mode != USB_MODE_DAP) return;

    if(!s_hw)
    {
        u32 id;
        u8  cap;

        s_hw = 1;
        SPI1_Init();
        /* U 盘路径固定低速 PCLK2/128：飞线/长线在高速下写 Flash 会出错 */
        SPI1->CR1 &= ~(1u << 6);
        SPI1->CR1 = (SPI1->CR1 & ~(7u << 3)) | (6u << 3);
        SPI1->CR1 |= (1u << 6);
        id = W25_ReadID();
        if(id == 0 || (id & 0xFFFFFFu) == 0xFFFFFFu)
        {
            g_msc_present = 0;
            g_msc_sectors = 16384u;             /* 无 Flash 也报 8MB，读回 0xFF */
        }
        else
        {
            cap = (u8)id;
            if(cap < 0x13 || cap > 0x1C) cap = 0x17;
            g_msc_present = 1;
            g_msc_sectors = (1u << cap) >> 9;   /* JEDEC 容量码 = log2(字节数) */
        }
    }

    if(s_dirty && s_idle_armed && (u32)(millis() - s_idle_ms) > 300u)
    {
        s_idle_armed = 0;
        cache_flush();
    }

    switch(s_state)
    {
    case ST_IDLE:
        if(s_cbw_ready)
        {
            s_cbw_ready = 0;
            s_cbw_cnt   = 0;
            if(rd32le(s_cbw) != 0x43425355u || s_cbw[14] > 16)
            {
                MSC_Reset();                    /* 非法 CBW：复位 BOT */
            }
            else
            {
                bot_cmd();
            }
        }
        break;

    case ST_DIN:
        if(!s_tx_busy)
        {
            if(s_left)
            {
                block_read(s_rd_lba);
                s_rd_lba++;
                s_left--;
                tx_start(s_buf, (u16)MSC_SECT);
            }
            else send_csw();
        }
        break;

    case ST_WOUT:
        if(!s_rx_on && s_rx_cnt >= MSC_SECT)
        {
            block_write(s_wr_lba);
            s_wr_lba++;
            s_rx_cnt = 0;
            if(--s_left == 0)
            {
                cache_flush();                  /* 写完就落盘，拔盘不丢数据 */
                s_status = 0;
                send_csw();
            }
            else
            {
                s_rx_on = 1;
                SetEPRxStatus(ENDP7, EP_RX_VALID);
            }
        }
        break;

    case ST_CSW:
        if(!s_tx_busy)
        {
            s_state   = ST_IDLE;
            s_rx_mode = 0;              /* 下一个 OUT 包是新 CBW */
            SetEPRxStatus(ENDP7, EP_RX_VALID);
        }
        break;

    default:
        MSC_Reset();
        break;
    }

    g_msc_state = s_state;
}
