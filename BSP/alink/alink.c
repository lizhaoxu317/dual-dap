/*
 * AL-Link 协议引擎
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "sys.h"
#include "delay.h"
#include "usb_lib.h"
#include "usb_conf.h"
#include "usb_desc.h"
#include "alink.h"

//==============================================================================
// AL-Link 协议引擎（详见 alink.h 顶部说明）
// 协议行为与 openFPGALoader 的 anlogicCable 驱动互操作一致
//==============================================================================

//------------------------------------------------------------------------------
// 身份持久化：参数页放在 Flash 最后一页，链接脚本已扣除该区域
//------------------------------------------------------------------------------
#ifdef BOARD_C8T6
#define PERSIST_ADDR    0x0800F800u     //C8T6：62KB 固件之后，最后 2KB 参数页
#else
#define PERSIST_ADDR    0x08007C00u     //C6T6：31KB 固件之后，最后 1KB 参数页
#endif
#define PERSIST_MAGIC   0x4B4E4C41u     // "ALNK"
#define PERSIST_MAGIC2  0x424B4E41u     // "ANKB"
#define BOOT_MARK       0x5A5A5A5Au

typedef struct
{
	u32 magic;
	u32 mode;
	u32 marker;
	u32 magic2;
	u32 cfg;            /* 用户配置，见 main.c 的 cfg 命令 */
	u32 cfg_inv;        /* ~cfg，用于判断配置区是否有效 */
} persist_t;

u8 g_usb_mode = USB_MODE_ALINK;
u32 g_cfg = 0xFFFFFFFFu;

static u8 s_mark_active = 0;
static u32 s_boot_ms = 0;

static void flash_wait(void)
{
	while(FLASH->SR & FLASH_SR_BSY) { }
}

static void persist_write(const persist_t *p)
{
	u32 i;
	u32 primask;

	/* 擦写 Flash 期间代码取指会被硬件暂停，若此时响应 USB 中断，
	 * 中断服务程序也要从 Flash 取指，会造成总线等待甚至挂死。
	 * 整个擦写窗口关中断；一页擦除加工写约几毫秒，不影响 USB。 */
	__asm volatile ("mrs %0, primask" : "=r" (primask) :: "memory");
	__asm volatile ("cpsid i" ::: "memory");

	FLASH->KEYR = 0x45670123u;
	FLASH->KEYR = 0xCDEF89ABu;
	flash_wait();
	FLASH->CR |= FLASH_CR_PER;
	FLASH->AR = PERSIST_ADDR;
	FLASH->CR |= FLASH_CR_STRT;
	flash_wait();
	FLASH->CR &= ~FLASH_CR_PER;
	for(i = 0; i < (u32)(sizeof(persist_t) / 4u); i++)
	{
		u32 w = ((const u32*)p)[i];
		flash_wait();
		FLASH->CR |= 0x0001u;                       // PG
		*(volatile u16*)(PERSIST_ADDR + i*4) = (u16)w;
		flash_wait();
		*(volatile u16*)(PERSIST_ADDR + i*4 + 2) = (u16)(w >> 16);
		flash_wait();
		FLASH->CR &= ~0x0001u;
	}
	FLASH->CR |= FLASH_CR_LOCK;

	__asm volatile ("msr primask, %0" :: "r" (primask) : "memory");   /* 恢复中断状态 */
}

//C6T6 最小系统板只有复位键，没有用户按键：
//不检测外部按键（旧版检测 PC5，但 48 脚封装没有 PC0~PC12，读回恒 0，
//会导致每次上电都误判“按键按住”而翻转身份）。
//手动切换身份统一走“2 秒内二次上电或连续两次复位”这条路。

void ALINK_ModeSet(u8 mode)
{
	persist_t p;
	p.magic  = PERSIST_MAGIC;
	p.magic2 = PERSIST_MAGIC2;
	p.mode   = (mode == USB_MODE_DAP) ? USB_MODE_DAP : USB_MODE_ALINK;
	p.marker = 0;
	p.cfg     = g_cfg;                          /* 身份切换不能丢掉用户配置 */
	p.cfg_inv = ~g_cfg;
	persist_write(&p);
	g_usb_mode = (u8)p.mode;
}

void ALINK_CfgStore(u32 cfg)
{
	persist_t p = *(const persist_t*)PERSIST_ADDR;
	if(p.magic != PERSIST_MAGIC || p.magic2 != PERSIST_MAGIC2) return;
	p.cfg     = cfg;
	p.cfg_inv = ~cfg;
	persist_write(&p);
	g_cfg = cfg;
}

//参数页自检：直接读回 Flash 最后一页，确认 magic 与配置校验都成立
u8 ALINK_ParamValid(void)
{
	const persist_t *p = (const persist_t*)PERSIST_ADDR;

	if(p->magic != PERSIST_MAGIC || p->magic2 != PERSIST_MAGIC2) return 0;
	if(p->cfg_inv != ~p->cfg) return 0;
	if(p->mode > USB_MODE_ALINK) return 0;
	return 1;
}

void ALINK_ModeInit(void)
{
	persist_t p;
	u8 toggle = 0;

	p = *(const persist_t*)PERSIST_ADDR;
	if(p.magic != PERSIST_MAGIC || p.magic2 != PERSIST_MAGIC2)
	{
		p.magic   = PERSIST_MAGIC;
		p.magic2  = PERSIST_MAGIC2;
		p.mode    = USB_MODE_ALINK;
		p.marker  = 0;
		p.cfg     = 0xFFFFFFFFu;
		p.cfg_inv = ~p.cfg;
		persist_write(&p);
	}
	else if(p.cfg_inv != ~p.cfg)
	{
		/* 老固件写的参数页：配置区还是擦除态，按全默认处理 */
		p.cfg     = 0xFFFFFFFFu;
		p.cfg_inv = ~p.cfg;
	}
	g_cfg = p.cfg;
	g_usb_mode = (p.mode == USB_MODE_DAP) ? USB_MODE_DAP : USB_MODE_ALINK;

	//2 秒内二次上电（拔插一次）或连按两次复位键：切换身份
	if(p.marker == BOOT_MARK) toggle = 1;

	if(toggle)
	{
		g_usb_mode = (u8)(g_usb_mode ^ 1u);
		p.mode   = g_usb_mode;
		p.marker = 0;
		persist_write(&p);
	}
	else
	{
		p.marker = BOOT_MARK;                       //上电标记，1 秒后清除
		persist_write(&p);
		s_mark_active = 1;
		s_boot_ms = millis();
	}
}

void ALINK_ModePoll(void)
{
	persist_t p;
	if(!s_mark_active) return;
	if((u32)(millis() - s_boot_ms) < 1000u) return; //1 秒后清除启动标记
	s_mark_active = 0;
	p = *(const persist_t*)PERSIST_ADDR;
	if(p.magic == PERSIST_MAGIC && p.marker == BOOT_MARK)
	{
		p.marker = 0;
		persist_write(&p);
	}
}

void ALINK_ModeSwitch(u8 mode)
{
	ALINK_ModeSet(mode);
	//软断开：D+ 拉低 100ms，让主机看到拔出，复位后重新枚举
	GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x3u << 16);
	GPIOA->BRR = (1u << 12);
	delay_ms(100);
	NVIC_SystemReset();
}

void ALINK_ModeToggle(void)
{
	ALINK_ModeSwitch((u8)(g_usb_mode ^ 1u));
}

//------------------------------------------------------------------------------
// 引脚初始化
//------------------------------------------------------------------------------
void ALINK_JtagPins(void)
{
	/* 本板 JTAG 接线：
	 *   PB12 = TMS, PB13 = TCK, PB14 = TDO(输入), PB15 = TDI
	 * PA6/PA7 让给板载 SPI Flash（SPI1），PA0~PA3 未接。 */
	RCC->APB2ENR |= (1u << 2) | (1u << 3);
	GPIOA->CRL = 0x44444444u;                       //PA6/PA7 浮空（让给 SPI1）
	GPIOB->CRH = 0x34334444u;                       //PB12 TMS, PB13 TCK, PB14 TDO输入, PB15 TDI
}

void ALINK_SpiPins(void)
{
	ALINK_JtagPins();                               //本板一律用 PB12/13/14/15 位操作
}

//------------------------------------------------------------------------------
// JTAG 位操作：一个字节 = 2 个相位，bit[2:0]/bit[6:4] = {TCK,TDI,TMS}
// 回读字节：bit0 = 相位A 前采样，bit4 = 采样点（主机只取 bit4）
//------------------------------------------------------------------------------
static void bb_delay(u16 d)
{
	volatile u16 i;
	for(i = d; i != 0; i--) { }
}

#define TMS_BIT (1u << 12)   /* PB12 = TMS，与 PB13/14/15 同组 */

/* 一次 JTAG 相位：驱动 TMS/TDI/TCK。TDO 从 PB14 读。 */
static void jtag_drive(u8 tms, u8 tdi, u8 tck)
{
	u32 sb = (tms ? TMS_BIT : 0) | (tck ? (1u << 13) : 0) | (tdi ? (1u << 15) : 0);
	u32 rb = (tms ? 0 : TMS_BIT) | (tck ? 0 : (1u << 13)) | (tdi ? 0 : (1u << 15));
	GPIOB->BSRR = sb | (rb << 16);
}

static u8 jtag_tdo(void)
{
	return (u8)((GPIOB->IDR >> 14) & 1u);
}

/* TCK 建立/保持延时：CPLD 的 TDO 在 TCK 边沿后才更新，
 * 采样前必须给足建立时间，否则会读到上一位（表现为 read=1 ref=0）。 */
#ifndef JTAG_DLY
#define JTAG_DLY 0u
#endif
static void jtag_delay(void)
{
#if JTAG_DLY > 0
	volatile u32 i;
	for(i = 0; i < JTAG_DLY; i++) { }
#endif
}

/* TMS 恒为 0 的快路径：省掉每比特的 GPIO 写和分支。
 * RUNTEST 的 1500 万个时钟、以及 SDR 的绝大多数比特都走这里。
 * BSRR 取值：
 *   TCK=0,TDI=d : d? 0x20008000(置PB15/清PB13) : 0xA0000000(清PB13/PB15)
 *   TCK=1,TDI=d : d? 0x0000A000(置PB13/15)     : 0x80002000(置PB13/清PB15)
 *   TCK=0       : 0x20000000(只清PB13)
 */
static u8 jtag_shift0(u8 tdi)
{
	u8 r = 0, j;
	GPIOB->BSRR = TMS_BIT << 16;                     /* PB12 = 0 (TMS) */
	for(j = 0; j < 8; j++)
	{
		u8 d = (u8)(tdi & 1u);
		tdi >>= 1;
		GPIOB->BSRR = d ? 0x20008000u : 0xA0000000u;
		jtag_delay();
		GPIOB->BSRR = d ? 0x0000A000u : 0x80002000u;
		jtag_delay();
		if(GPIOB->IDR & 0x4000u) r |= (u8)(1u << j);
		GPIOB->BSRR = 0x20000000u;
	}
	return r;
}

/* 移位一个字节：TDI/TMS 都按 LSB 先出，返回 8 位 TDO（LSB 先） */
static u8 jtag_shift(u8 tdi, u8 tms)
{
	u8 r = 0, j;
	if(tms == 0u) return jtag_shift0(tdi);
	for(j = 0; j < 8; j++)
	{
		u8 t = (u8)((tms >> j) & 1u);
		u8 d = (u8)((tdi >> j) & 1u);
		jtag_drive(t, d, 0);
		jtag_delay();
		jtag_drive(t, d, 1);
		jtag_delay();
		if(jtag_tdo()) r |= (u8)(1u << j);
		jtag_drive(t, d, 0);
	}
	return r;
}

/* 一个字节 = 2 个相位：bit[2:0]={TCK,TDI,TMS}，bit[6:4]={TCK,TDI,TMS}
 * 采样顺序：采样 -> 驱动低相位 -> 延时 -> 采样 -> 驱动高相位 -> 延时 */
static void bb_byte(u8 b, u8 *out, u16 d)
{
	u8 s0, s1;

	s0 = jtag_tdo();
	jtag_drive((u8)(b & 1u), (u8)((b >> 1) & 1u), (u8)((b >> 2) & 1u));
	bb_delay(d ? d : 1);
	s1 = jtag_tdo();
	jtag_drive((u8)((b >> 4) & 1u), (u8)((b >> 5) & 1u), (u8)((b >> 6) & 1u));
	bb_delay(d ? d : 1);
	*out = (u8)((s0 & 1u) | ((s1 & 1u) << 4));
}

//------------------------------------------------------------------------------
// SPI2 硬件快路径（仅 C8T6 有 SPI2）
//   PB13 = SPI2_SCK (TCK)
//   PB15 = SPI2_MOSI (TDI)
//   PB14 = SPI2_MISO (TDO)
//   PB12 = TMS（GPIO 静态拉好，不走 SPI2）
//------------------------------------------------------------------------------
#if defined(BOARD_C8T6)

#ifndef FAST_BAUD
#define FAST_BAUD 0x18u                 /* BR=011：PCLK1(36MHz)/16 = 2.25 MHz */
#endif

/* CRH nibble（从高到低 PB15..PB8）。TMS 在 PB12，SPI2 不对它做复用，
 * 两种模式下 PB12 都必须保持普通推挽输出 0x3，否则快路径下 TMS 驱动失效：
 *   fast_pin_af  : PB15=B(SCK AF) PB14=4(TDO输入) PB13=B(MOSI AF) PB12=3(TMS)
 *   fast_pin_gpio: PB15=3         PB14=4          PB13=3          PB12=3(TMS) */
static void fast_pin_af(void)   { GPIOB->CRH = 0xB4B34444u; }   /* PB12 TMS=输出, PB13/PB15 = AF 推挽 */
static void fast_pin_gpio(void) { GPIOB->CRH = 0x34334444u; }   /* PB12 TMS / PB13/PB15 = 普通推挽 */

static u8  s_fast = 0;                          /* SPI2 快路径使能 */

static void fast_init(void)
{
	RCC->APB2ENR |= (1u << 2) | (1u << 3);
	RCC->APB1ENR |= (1u << 14);

	/* 先把 TCK/TDI 拉低再切到 AF，避免切换瞬间冒出一个多余的 TCK 上升沿 */
	SPI2->CR1 &= ~0x0040u;                          /* SPE = 0 */
	fast_pin_gpio();
	GPIOB->BSRR = (1u << 29) | (1u << 31);          /* 复位 PB13(TCK) / PB15(TDI) */
	fast_pin_af();

	RCC->APB1RSTR |=  (1u << 14);
	RCC->APB1RSTR &= ~(1u << 14);

	/* SPI 模式 0：CPOL=0（TCK 空闲低，与位操作一致）、CPHA=0
	 *   TCK 上升沿 -> 双方采样；TCK 下降沿 -> MOSI 换下一位
	 *   正好对应 JTAG：CPLD 在 TCK 上升沿采 TDI/TMS，下降沿更新 TDO */
	SPI2->CR2 = 0x0004u;
	SPI2->CR1 = (u32)FAST_BAUD | 0x0384u;           /* MSTR|LSBFIRST|SSI|SSM */
	(void)SPI2->DR;
	(void)SPI2->SR;
	SPI2->CR1 |= 0x0040u;                           /* SPE */
	s_fast = 1;                                     /* 使能 SPI2 快路径 */
}

static u8 spi_xchg(u8 tdi)
{
	u16 t;
	/* SPI2 只用于 JTAG 移位；若 SPI2 未正确初始化（C8T6 之外的板子误入此路径）
	 * 会永远等不到 TXE/RXNE，这里加超时兜底，避免主循环卡死。 */
	for(t = 0; (SPI2->SR & 0x02u) == 0 && t < 10000u; t++) { }
	SPI2->DR = (u32)tdi;
	for(t = 0; (SPI2->SR & 0x01u) == 0 && t < 10000u; t++) { }
	return (u8)SPI2->DR;
}

/* 整字节 TMS 恒定时走 SPI2，否则临时切回 GPIO 位操作 */
#if defined(BOARD_C8T6)
static u8 jtag_byte(u8 tdi, u8 tms)
{
	if(s_fast && (tms == 0x00u || tms == 0xFFu))
	{
		GPIOB->BSRR = tms ? TMS_BIT : (TMS_BIT << 16);
		return spi_xchg(tdi);
	}
	if(s_fast)
	{
		u8 r;
		SPI2->CR1 &= ~0x0040u;                      /* SPE = 0 */
		fast_pin_gpio();
		r = jtag_shift(tdi, tms);
		fast_pin_af();
		SPI2->CR1 |= 0x0040u;
		return r;
	}
	return jtag_shift(tdi, tms);
}
#endif /* BOARD_C8T6 */

#endif /* BOARD_C8T6 */

/* 数据路径统一入口：C8T6 走 SPI2 快路径，C6T6 只有位操作 */
#if defined(BOARD_C8T6)
#define JTAG_BYTE(tdi,tms) jtag_byte((tdi),(tms))
#else
#define JTAG_BYTE(tdi,tms) jtag_shift((tdi),(tms))
#endif

//------------------------------------------------------------------------------
// 命令与数据（协议状态机）
//------------------------------------------------------------------------------
static u8  s_state;         // 0..5
static u16 s_delay;         // 位操作延时（频率码 >> 3）
static u16 s_blocks;        // 已填充的 64 字节块数
static u8  s_buf[512];      // 回读缓冲
static u16 s_rsp_len;
static u16 s_rsp_pos;

/* ---- 命令日志（记录 -spd 0~7 对应的命令）----
 * TD 每次下载前会发 cmd 1/5 等，记录 {cmd, prm} 便于对照各 -spd 档的行为。
 * 用 "spdlog" 命令读出来。 */
#define SPDLOG_N 32
volatile u32 g_spdlog[SPDLOG_N];   /* (cmd << 8) | prm */
volatile u32 g_spdlog_cnt;         /* 总条数（环形覆盖） */

void ALINK_Reset(void)
{
	s_state = 0;
	s_delay = 0;
	s_blocks = 0;
	s_rsp_len = 0;
	s_rsp_pos = 0;
#if defined(BOARD_C8T6)
	s_fast = 0;                               /* 复位时关闭 SPI2 快路径 */
#endif
}

u8 ALINK_HasData(void)
{
	return (u8)(s_rsp_pos < s_rsp_len);
}

u16 ALINK_NextChunk(u8 *dst)
{
	u16 n = 0, i;
	if(s_rsp_pos >= s_rsp_len) return 0;
	n = (u16)(s_rsp_len - s_rsp_pos);
	if(n > 64) n = 64;
	for(i = 0; i < n; i++) dst[i] = s_buf[s_rsp_pos + i];
	s_rsp_pos = (u16)(s_rsp_pos + n);
	return n;
}

void ALINK_CmdPacket(const u8 *p, u16 n)
{
	u8 cmd, prm;
	u16 d;

	if(n < 2) return;
	cmd = p[0];
	prm = p[1];

	/* 会话级复位：TD 每新开一次下载都会先发 cmd 1（偶见 3/4）。
	 * 必须连 EP2 里还没发完的回读数据一起丢掉，否则新会话读到的头几个
	 * 字节是上一轮的残留，整条校验流会错位——实测表现就是 IDCODE 那一条
	 * 读回全 0、报 10 个 "read = 0x00 ref = 0x01"，且只有复位/断电才恢复。 */
	if(cmd == 1 || cmd == 3 || cmd == 4)
	{
		ALINK_Reset();
		ALINK_FlushReadback();
	}

	if(prm == 0xFF)      d = 0x14;
	else if(prm <= 0x24) d = 0;
	else                 d = (u16)(prm >> 3);
	s_delay = d;

	switch(cmd)
	{
		case 3:                                 /* -spd <= 4：纯位操作（可靠兜底） */
			ALINK_JtagPins();
			s_state = 1;
			break;
		case 5:                                 /* -spd 6：C8T6 走 SPI2 硬件快路径，C6T6 走位操作 */
#if defined(BOARD_C8T6)
			fast_init();                          /* SPI2 硬件初始化 */
#else
			ALINK_JtagPins();                     /* 位操作 */
#endif
			s_state = 3;
			break;
		case 6:
#if defined(BOARD_C8T6)
			fast_init();
#else
			ALINK_JtagPins();
#endif
			s_state = 4;
			break;
		case 7:
#if defined(BOARD_C8T6)
			fast_init();
#else
			ALINK_JtagPins();
#endif
			s_state = 5;
			break;
		case 4:
			ALINK_JtagPins();
			s_state = 0;
			break;
		case 1:
			ALINK_JtagPins();
			s_state = 2;
			break;
		default:
			break;
	}

/* 记录命令（用于查看 -spd 映射） */
	g_spdlog[g_spdlog_cnt & (SPDLOG_N - 1)] = ((u32)cmd << 8) | (u32)prm;
	g_spdlog_cnt++;

	if(cmd == 0x5A && prm == 0xA5)
	{
		//重启电缆：只复位，身份保持 ALINK。
		//复位后 usb_boot() 会先拉低 D+ 150ms，主机侧能正确看到拔出/重插。
		NVIC_SystemReset();
	}

	s_blocks = 0;
}

void ALINK_DataPacket(const u8 *p, u16 n)
{
	u16 i;

	if(n == 0) return;

	switch(s_state)
	{
		case 1:                                     //CMD=3：前 32B=TDI，后 32B=TMS
		{
			const u8 *tdi = p;
			const u8 *tms = (n >= 0x40) ? (p + 0x20) : 0;
			for(i = 0; i < 32; i++)
				s_buf[(u16)(s_blocks * 32) + i] = JTAG_BYTE(tdi[i], tms ? tms[i] : 0u);
			s_blocks++;
			break;
		}
		case 3:                                     //CMD=5：前 32B=TDI，后 32B=TMS
		{
			const u8 *tdi = p;
			const u8 *tms = (n >= 0x40) ? (p + 0x20) : 0;
			for(i = 0; i < 32; i++)
				s_buf[(u16)(s_blocks * 32) + i] = JTAG_BYTE(tdi[i], tms ? tms[i] : 0u);
			s_blocks++;
			break;
		}
		case 4:                                     //CMD=6：TDI=p[i]，TMS=0，64 字节
		case 5:                                     //CMD=7：TDI=0，TMS=0（纯时钟）
			for(i = 0; i < 64 && i < n; i++)
				s_buf[(u16)(s_blocks * 64) + i] = JTAG_BYTE((s_state == 4) ? p[i] : 0u, 0u);
			s_blocks++;
			break;
		case 0:                                     //慢速位操作（带延时）
			for(i = 0; i < n; i++)
				bb_byte(p[i], &s_buf[i], s_delay);
			break;
		case 2:                                     //快速位操作 + 累积回读
			for(i = 0; i < 64 && i < n; i++)
				bb_byte(p[i], &s_buf[(u16)(s_blocks * 64) + i], s_delay);
			s_blocks++;
			break;
		default:
			break;
	}

	//攒够 512 字节才回传（状态 1/3 是 16 块 × 32 字节）。
	//注意：状态 1 原来漏在条件外，s_blocks 会无限增长、写穿 s_buf[512]。
	if(s_blocks > 7 &&
	   (s_state == 2 || s_state == 4 || s_state == 5 ||
	    ((s_state == 1 || s_state == 3) && s_blocks > 0xF)))
	{
		s_rsp_len = 512;
		s_rsp_pos = 0;
		s_blocks = 0;
	}
}

//------------------------------------------------------------------------------
// USB 启动（AL-Link 身份）
//------------------------------------------------------------------------------
void ALINK_Init(void)
{
	g_usb_mode = USB_MODE_ALINK;

	Set_USBClock();
	USB_Interrupts_Config();
	ALINK_Reset();
	USB_Init();                                  //全部就绪后再放行 D+，避免主机抢跑枚举

	GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x4u << 16);   //PA12 浮空 = 放行 D+
	delay_ms(20);
}
