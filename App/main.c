/*
 * 命令控制台与主循环
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "sys.h"
#include "delay.h"
#include "usb_lib.h"
#include "usb_conf.h"
#include "usb_cdc.h"
#include "usb_pwr.h"
#include "alink.h"
#ifdef ENABLE_MSC
#include "msc.h"
#endif
#include "pmbus.h"
#include "spi_flash.h"
#include "jtag.h"
#include "cmsis_dap.h"
#include "DAP_config.h"          /* FW_VERSION */
#include "util.h"
#include <string.h>

#if defined(BOARD_C8T6) && defined(C8T6_HSE_10M)
#define PCLK2_HZ     48000000UL
#define FLASH_INFO   "63488B IROM, param@0x0800F800"
#elif defined(BOARD_C8T6)
#define PCLK2_HZ     72000000UL
#define FLASH_INFO   "63488B IROM, param@0x0800F800"
#else
#define PCLK2_HZ     72000000UL
#define FLASH_INFO   "31744B IROM, param@0x08007C00"
#endif

//==============================================================================
// STM32F103 单芯片固件（C6T6 / C8T6 共用，宏 BOARD_C8T6 区分）
//
// USB 一个口提供全部功能（按身份切换，切换靠“软断开 + 复位”，不需要拔插）：
//   AL-Link 身份(336C:1002)：TD 下载器
//   DAP 身份(C251:F001)    ：CMSIS-DAP(SWD) + CDC 虚拟串口（所有命令都在这里）
//
// 引脚（48 脚）：
//   USB      PA11/PA12
//   SWD      PA8=SWCLK  PA4=SWDIO  PA15=nRESET
//   JTAG     PB12=TMS PB13=TCK PB14=TDO PB15=TDI（AL-Link 与 SVF 共用）
//   PMBus    PB6=SCL  PB7=SDA
//   SPI Flash PA5=SCK PA6=MISO PA7=MOSI  PB0=CS
//   User IO  PB5/PB8/PB9/PB10/PB11
//   LED      PC13（低电平点亮）
//==============================================================================

// 串口里显示的标识串：芯片型号 + 固件版本（版本号定义在 DAP_config.h 的 FW_VERSION）
#ifdef BOARD_C8T6
#define VER_STR "C8T6-" FW_VERSION
#else
#define VER_STR "C6T6-" FW_VERSION
#endif

//------------------------------ 输出（CDC） ------------------------------
static char s_tx[128];
static u8   s_tx_len = 0;

static void tx_flush(void)
{
	if(s_tx_len) { CDC_Send((u8*)s_tx, s_tx_len); s_tx_len = 0; }
}

static void pc(char c)
{
	s_tx[s_tx_len++] = c;
	if(c == '\n' || s_tx_len >= 120) tx_flush();
}

static void ps(const char *s) { while(*s) pc(*s++); }

static void phex(u32 v, u8 digits)
{
	char b[9];
	u8 i;
	if(digits > 8) digits = 8;
	for(i = 0; i < digits; i++) b[i] = "0123456789ABCDEF"[(v >> ((digits-1-i)*4)) & 0xF];
	b[digits] = 0;
	ps(b);
}

static void pdec(u32 v)
{
	char b[12];
	int i = 0;
	if(v == 0) { pc('0'); return; }
	while(v) { b[i++] = (char)('0' + v % 10); v /= 10; }
	while(i--) pc(b[i]);
}

//------------------------------ 输入（CDC） ------------------------------
static char s_line[600];                        //够放 255 字节的 hex（510 字符）
static u16  s_line_len = 0;

//取一整行（返回 1 表示有行）
static u8 cdc_getline(char **out)
{
	u8 ch;
	while(CDC_Read(&ch, 1))
	{
		if(ch == '\r' || ch == '\n')
		{
			if(s_line_len)
			{
				s_line[s_line_len] = 0;
				s_line_len = 0;
				*out = s_line;
				return 1;
			}
			continue;
		}
		if(ch == 8 || ch == 127) { if(s_line_len) s_line_len--; continue; }
		if(ch < 32) continue;
		if(s_line_len < 596)
		{
			s_line[s_line_len++] = (char)ch;
			pc((char)ch);           /* 回显 */
			if(s_line_len % 64 == 0) tx_flush();
		}
	}
	return 0;
}

static u32 hx(const char *s)
{
	u32 v = 0;
	if(!s) return 0;
	if(s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
	while(*s)
	{
		char c = *s++;
		if(c >= '0' && c <= '9') v = (v << 4) | (u32)(c - '0');
		else if(c >= 'a' && c <= 'f') v = (v << 4) | (u32)(c - 'a' + 10);
		else if(c >= 'A' && c <= 'F') v = (v << 4) | (u32)(c - 'A' + 10);
		else break;
	}
	return v;
}

static u32 dec(const char *s)
{
	u32 v = 0;
	if(!s) return 0;
	while(*s >= '0' && *s <= '9') v = v * 10 + (u32)(*s++ - '0');
	return v;
}

//------------------------------ 命令实现 ------------------------------
static void cmd_help(void)
{
	ps("-- System --\r\n");
	ps("help|?                  list commands\r\n");
	ps("info                    identity, version, UID\r\n");
	ps("sys                     clock, reset cause, flash\r\n");
	ps("selftest                clock/tick/param/usb/spi\r\n");
	ps("crash                   fault registers\r\n");
	ps("boot                    soft reset\r\n");
	ps("mode dap|alink|boot     switch identity\r\n");
	ps("script <c1;c2;...>      run commands in sequence\r\n");
	ps("-- Config --\r\n");
	ps("cfg show|save|reset     persist cs/spi/uart config\r\n");
	ps("-- SPI Flash --\r\n");
	ps("spi id|rd|wr|ver|er     JEDEC / read / write / verify / erase\r\n");
	ps("spi slow|fast|cs|       clock / chip select / raw transfer\r\n");
	ps("   xfer <b0..b7>\r\n");
	ps("-- JTAG --\r\n");
	ps("jtag id                 read IDCODE\r\n");
#ifndef JTAG_NO_SVF
	ps("svf begin|end|<line>    SVF playback\r\n");
#endif
	ps("-- Bus --\r\n");
	ps("pm scan|rd|wr|brd       PMBus scan / word / block read\r\n");
	ps("pm vout|mon|dump        voltage / monitor / registers\r\n");
	ps("i2c scan|rd|wr|brd      generic I2C (PB6=SCL PB7=SDA)\r\n");
	ps("uart [baud]             USB-UART1 bridge, +++ exits\r\n");
	ps("-- IO --\r\n");
	ps("gpio <pin> [0|1|?|      pin output / read / toggle / pulse\r\n");
	ps("   toggle|pulse <ms>]\r\n");
	ps("gpio all                print all PA/PB/PC levels\r\n");
	ps("io                      user IO PB5/8/9/10/11\r\n");
	ps("  get|set|dir <hex>|\r\n");
	ps("   <n> 0|1|?\r\n");
	ps("seq <mask> <ms>|off     power-up sequence\r\n");
	ps("-- Utility --\r\n");
#ifndef NO_CRC
	ps("crc <addr> <len>        hardware CRC-32\r\n");
#endif
	ps("adc <ch 0..9>           ADC1 sample (PA0..7 / PB0..1)\r\n");
#ifdef SPI_DIAG
	ps("-- Diag --\r\n");
	ps("spi diag|scan           pin diagnostics\r\n");
#endif
#ifdef ENABLE_MSC
	ps("-- U Disk --\r\n");
	ps("msc                     USB disk status\r\n");
#endif
}

static void cmd_info(void)
{
	ps("mode   : "); ps(g_usb_mode ? "ALINK(336C:1002)" : "DAP(C251:F001)"); ps("\r\n");
	ps("version: " VER_STR "\r\n");
	ps("uid    : "); phex(*(volatile u32*)0x1FFFF7E8, 8);
	ps("-"); phex(*(volatile u32*)0x1FFFF7EC, 8);
	ps("-"); phex(*(volatile u32*)0x1FFFF7F0, 8); ps("\r\n");
	ps("usb    : "); ps(g_usb_mode ? "vendor bulk EP0x06/0x07/0x82" : "HID EP0x81/0x02 + CDC EP0x83/0x04"); ps("\r\n");
}

static void cmd_pm(char *sub, char *a1, char *a2, char *a3)
{
	static u8 inited = 0;
	u8 addr, cmd, i;
	u16 v;

	if(!inited) { PM_Init(); inited = 1; }

	if(!sub) { ps("usage: pm scan|rd|wr|vout\r\n"); return; }

	if(!strcmp(sub, "scan"))
	{
		u8 list[8], n, i;
		n = PM_Scan(list, 8);
		if(n == 0xFF) { ps("no bus: SDA/SCL not pulled up (need 4.7k to 3.3V)\r\n"); return; }
		if(n == 0xFE) { ps("bus error: too many ACKs, check SDA/SCL wiring\r\n"); return; }
		ps("found "); pdec(n); ps("\r\n");
		for(i = 0; i < n; i++) { ps("  0x"); phex(list[i], 2); ps("\r\n"); }
		return;
	}
	if(!strcmp(sub, "rd"))
	{
		addr = (u8)hx(a1);
		cmd  = (u8)hx(a2);
		if(PM_ReadWord(addr, cmd, &v) == 0) { ps("0x"); phex(v, 4); ps("\r\n"); }
		else ps("NACK\r\n");
		return;
	}
	if(!strcmp(sub, "wr"))
	{
		addr = (u8)hx(a1);
		cmd  = (u8)hx(a2);
		v    = (u16)hx(a3);
		ps(PM_WriteWord(addr, cmd, v) ? "NACK\r\n" : "OK\r\n");
		return;
	}
	if(!strcmp(sub, "brd"))                         //SMBus 块读：先长度字节后数据
	{
		u8 buf[36];
		u8 n = PM_ReadBlock((u8)hx(a1), (u8)hx(a2), buf, 32);
		if(n == 0) { ps("NACK/empty\r\n"); return; }
		ps("len "); pdec(n); ps(":");
		for(i = 0; i < n; i++) { ps(" "); phex(buf[i], 2); }
		ps("\r\n");
		return;
	}
	if(!strcmp(sub, "vout"))
	{
		u16 mv = (u16)dec(a1);
		if(PM_WriteWord(0x5A, PM_CMD_VOUT_COMMAND, mv)) { ps("NACK (0x5A)\r\n"); return; }
		if(PM_ReadWord(0x5A, PM_CMD_READ_VOUT, &v) == 0) { ps("readback 0x"); phex(v, 4); ps("\r\n"); }
		return;
	}
	if(!strcmp(sub, "mon"))
	{
		u8  a = a1 ? (u8)hx(a1) : 0x5A;
		u32 per = a2 ? dec(a2) : 500;
		u16 vv, ii, tt;
		u8 ch;
		while(CDC_Read(&ch, 1)) { }         //清掉命令行残留，避免刚进入就退出
		ps("mon 0x"); phex(a, 2); ps(" every "); pdec(per); ps("ms, any key exits\r\n");
		while(CDC_Read(&ch, 1) == 0)
		{
			ps("V=");
			if(PM_ReadWord(a, PM_CMD_READ_VOUT, &vv)) ps("----"); else pdec(vv);
			ps(" I=");
			if(PM_ReadWord(a, PM_CMD_READ_IOUT, &ii)) ps("----"); else pdec(ii);
			ps(" T=");
			if(PM_ReadWord(a, PM_CMD_READ_TEMP1, &tt)) ps("----"); else pdec(tt);
			ps("\r\n");
			tx_flush();
			delay_ms((u16)(per > 1500 ? 1500 : (per < 10 ? 10 : per)));
		}
		ps("mon stopped\r\n");
		return;
	}
	if(!strcmp(sub, "dump"))
	{
		u8  a = a1 ? (u8)hx(a1) : 0x5A;
		u8  k;
		u16 w;
		static const u8 cmds[6] = {0x79, 0x8B, 0x8C, 0x8D, 0x98, 0x20};
		static const char *names[6] = {"STATUS_WORD", "READ_VOUT", "READ_IOUT",
		                               "READ_TEMP1", "REVISION", "VOUT_MODE"};
		for(k = 0; k < 6; k++)
		{
			ps(names[k]); ps(": ");
			if(PM_ReadWord(a, cmds[k], &w)) ps("----");
			else { ps("0x"); phex(w, 4); ps(" ("); pdec(w); ps(")"); }
			ps("\r\n");
		}
		return;
	}
	ps("usage: pm scan|rd|wr|vout|mon|dump\r\n");
}

//---------------- 接线诊断用的软件 SPI（模式 0，MSB first） ----------------
//C6T6 的 30KB 程序区放不下这组诊断工具，默认不编译；
//需要排查接线时在工程 Define 里加 SPI_DIAG 再编译。
#ifdef SPI_DIAG
static u8 bb_xfer(u8 d, u8 mosi, u8 miso)
{
	u8 i, r = 0;
	for(i = 0; i < 8; i++)
	{
		if(d & 0x80) GPIOA->BSRR = (1u << mosi); else GPIOA->BRR = (1u << mosi);
		d = (u8)(d << 1);
		delay_us(2);
		GPIOA->BSRR = (1u << 5);                    //SCK 上升沿
		delay_us(2);
		r = (u8)((r << 1) | ((GPIOA->IDR >> miso) & 1));
		GPIOA->BRR = (1u << 5);
		delay_us(2);
	}
	return r;
}

static u32 bb_jedec(u8 mosi, u8 miso)
{
	u32 id;
	GPIOB->BRR = (1u << 0);                         //CS 低
	delay_us(2);
	(void)bb_xfer(0x9F, mosi, miso);
	id  = (u32)bb_xfer(0xFF, mosi, miso) << 16;
	id |= (u32)bb_xfer(0xFF, mosi, miso) << 8;
	id |= (u32)bb_xfer(0xFF, mosi, miso);
	GPIOB->BSRR = (1u << 0);                        //CS 高
	delay_us(2);
	return id;
}

//---------------- 引脚扫描：找出 Flash 的 DO / CS 到底接在哪根脚上 ----------------
typedef struct { GPIO_TypeDef *port; u8 bit; const char *name; } pin_t;

static const pin_t scan_pins[] =
{
	{GPIOA, 0, "PA0"},  {GPIOA, 1, "PA1"},  {GPIOA, 2, "PA2"},  {GPIOA, 3, "PA3"},
	{GPIOA, 4, "PA4"},  {GPIOA, 8, "PA8"},  {GPIOA, 9, "PA9"},  {GPIOA,10, "PA10"},
	{GPIOA,15, "PA15"}, {GPIOB, 1, "PB1"},  {GPIOB, 3, "PB3"},  {GPIOB, 4, "PB4"},
	{GPIOB, 5, "PB5"},  {GPIOB, 8, "PB8"},  {GPIOB, 9, "PB9"},  {GPIOB,10, "PB10"},
	{GPIOB,11, "PB11"}, {GPIOB,12, "PB12"}, {GPIOB,13, "PB13"}, {GPIOB,14, "PB14"},
	{GPIOB,15, "PB15"}, {GPIOC,13, "PC13"}
};
#define SCAN_N ((u8)(sizeof(scan_pins) / sizeof(scan_pins[0])))

static pin_t pin_mk(GPIO_TypeDef *port, u8 bit)
{
	pin_t p;
	p.port = port; p.bit = bit; p.name = 0;
	return p;
}

static void pin_mode(pin_t p, u8 m)                 //3=推挽输出 4=浮空输入
{
	volatile u32 *cr = (p.bit < 8) ? &p.port->CRL : &p.port->CRH;
	u8 sh = (u8)((p.bit & 7) * 4);
	*cr = (*cr & ~(0xFu << sh)) | ((u32)m << sh);
}

//CS/MOSI 由参数指定，SCK 固定 PA5，采样脚由 miso 指定
static u32 jedec2(pin_t cs, u8 mosi, pin_t miso)
{
	u8 i, k, b, v;
	u32 id = 0;
	pin_mode(cs, 3);
	cs.port->BRR = (1u << cs.bit);
	delay_us(2);
	for(i = 0; i < 4; i++)
	{
		b = i ? 0xFF : 0x9F;
		v = 0;
		for(k = 0; k < 8; k++)
		{
			if(b & 0x80) GPIOA->BSRR = (1u << mosi); else GPIOA->BRR = (1u << mosi);
			b = (u8)(b << 1);
			delay_us(2);
			GPIOA->BSRR = (1u << 5);                //SCK 上升沿
			delay_us(2);
			v = (u8)((v << 1) | ((miso.port->IDR >> miso.bit) & 1));
			GPIOA->BRR = (1u << 5);
			delay_us(2);
		}
		if(i) id = (id << 8) | v;
	}
	pin_mode(cs, 3);
	cs.port->BSRR = (1u << cs.bit);
	delay_us(2);
	return id;
}

#endif

//"pa2" / "PB12" -> 端口和位号
static u8 parse_pin(const char *s, GPIO_TypeDef **port, u8 *bit)
{
	u8 i = 2, b = 0;
	char p;

	if(!s || (s[0] != 'p' && s[0] != 'P') || !s[1] || !s[2]) return 1;
	p = s[1];
	if(p >= 'a' && p <= 'z') p = (char)(p - 32);
	if(p == 'A')      *port = GPIOA;
	else if(p == 'B') *port = GPIOB;
	else if(p == 'C') *port = GPIOC;
	else return 1;
	while(s[i] >= '0' && s[i] <= '9') { b = (u8)(b * 10 + (s[i] - '0')); i++; }
	if(b > 15 || i == 2) return 1;
	*bit = b;
	return 0;
}

#ifdef SPI_DIAG
static void spi_scan(void)
{
	u32 sa[3], sb[3], sc[3];
	GPIO_TypeDef *csp;
	pin_t cs0, miso;
	u8 i, m, csb;
	u32 id;

	sa[0] = GPIOA->CRL; sa[1] = GPIOA->CRH; sa[2] = GPIOA->ODR;
	sb[0] = GPIOB->CRL; sb[1] = GPIOB->CRH; sb[2] = GPIOB->ODR;
	sc[0] = GPIOC->CRL; sc[1] = GPIOC->CRH; sc[2] = GPIOC->ODR;
	RCC->APB2ENR |= (1u << 2) | (1u << 3) | (1u << 4);

	pin_mode(pin_mk(GPIOA, 5), 3);                  //SCK
	SPI1_GetCS(&csp, &csb);
	cs0 = pin_mk(csp, csb);
	pin_mode(cs0, 3);                               //CS 空闲高
	cs0.port->BSRR = (1u << csb);
	miso = pin_mk(GPIOA, 6);

	for(m = 0; m < 2; m++)                          //0=MOSI 在 PA7；1=MOSI 在 PA6（DO/DI 对调）
	{
		u8 mo = m ? 6 : 7;
		pin_mode(pin_mk(GPIOA, mo), 3);
		ps(m ? "scan DO (MOSI=PA6 swapped, CS=P" : "scan DO (MOSI=PA7, CS=P");
		pc(csp == GPIOA ? 'A' : (csp == GPIOB ? 'B' : 'C'));
		pdec(csb); ps("):\r\n");
		for(i = 0; i < SCAN_N; i++)
		{
			if(scan_pins[i].port == GPIOA && scan_pins[i].bit == mo) continue;
			if(scan_pins[i].port == csp && scan_pins[i].bit == csb) continue;
			pin_mode(scan_pins[i], 4);
			delay_us(2);
			id = jedec2(cs0, mo, scan_pins[i]);
			if(id != 0xFFFFFF && id != 0x000000)
			{
				ps("  "); ps(scan_pins[i].name); ps(" -> 0x"); phex(id, 6); ps("\r\n");
			}
		}
	}

	pin_mode(pin_mk(GPIOA, 7), 3);                  //CS 扫描前务必把 MOSI 恢复成输出
	pin_mode(miso, 4);
	ps("scan CS (MISO=PA6):\r\n");
	for(i = 0; i < SCAN_N; i++)
	{
		if(scan_pins[i].port == GPIOA && (scan_pins[i].bit == 5 || scan_pins[i].bit == 6)) continue;
		id = jedec2(scan_pins[i], 7, miso);
		if(id != 0xFFFFFF)
		{
			ps("  "); ps(scan_pins[i].name); ps(" -> 0x"); phex(id, 6); ps("\r\n");
		}
		pin_mode(scan_pins[i], 4);
	}
	ps("scan done\r\n");

	GPIOA->CRL = sa[0]; GPIOA->CRH = sa[1]; GPIOA->ODR = sa[2];
	GPIOB->CRL = sb[0]; GPIOB->CRH = sb[1]; GPIOB->ODR = sb[2];
	GPIOC->CRL = sc[0]; GPIOC->CRH = sc[1]; GPIOC->ODR = sc[2];
	SPI1_Init();                                    //恢复硬件 SPI
}
#endif

//------------------------------ 配置持久化（参数页） ------------------------------
//g_cfg 位定义： [3:0] CS 端口(0=PA 1=PB 2=PC)  [7:4] CS 位号
//              [11:8] SPI1 分频码(0=/2 1=/4 … 6=/128)  [15:12] UART 波特率索引
//              bit16/17/18 = CS / SPI / UART 已保存；0xFFFFFFFF = 全默认
static const u32 s_baud[8] = {9600,19200,38400,57600,115200,230400,460800,921600};
static u32 g_uart_baud = 115200;
static u8  g_spi_ready = 0;

static void spi_cfg_apply(void)
{
	u32 c = g_cfg;
	u8 port, bit;

	if(c == 0xFFFFFFFFu) return;
	if(c & (1u << 17))
	{
		SPI1->CR1 &= ~(1u << 6);
		SPI1->CR1 = (SPI1->CR1 & ~(7u << 3)) | (((c >> 8) & 7u) << 3);
		SPI1->CR1 |= (1u << 6);
	}
	if(c & (1u << 16))
	{
		port = (u8)(c & 3u);
		bit  = (u8)((c >> 4) & 0xFu);
		SPI1_SetCS(port == 0 ? GPIOA : (port == 1 ? GPIOB : GPIOC), bit);
	}
}

static void spi_ensure(void)
{
	if(g_spi_ready) return;
	SPI1_Init();
	g_spi_ready = 1;
	spi_cfg_apply();
}

static void cmd_cfg(char *sub)
{
	GPIO_TypeDef *port;
	u8 bit, i;
	u32 c = g_cfg, n;

	if(!sub || !strcmp(sub, "show"))
	{
		if(c == 0xFFFFFFFFu) { ps("cfg: default (cs=PB0, spi=/4, uart=115200)\r\n"); return; }
		ps("cs  : ");
		if(c & (1u << 16)) { ps("P"); pc("ABC"[(c & 3u)]); pdec((c >> 4) & 0xFu); }
		else ps("default(PB0)");
		ps("\r\nspi : ");
		if(c & (1u << 17)) { ps("PCLK2/"); pdec(1u << (((c >> 8) & 7u) + 1)); }
		else ps("default(/4)");
		ps("\r\nuart: ");
		if(c & (1u << 18)) pdec(s_baud[(c >> 12) & 7u]);
		else ps("default(115200)");
		ps("\r\n");
		return;
	}
	if(!strcmp(sub, "save"))
	{
		spi_ensure();
		SPI1_GetCS(&port, &bit);
		n  = (u32)(port == GPIOA ? 0u : (port == GPIOB ? 1u : 2u));
		n |= ((u32)bit << 4) | (1u << 16);
		n |= (((SPI1->CR1 >> 3) & 7u) << 8) | (1u << 17);
		for(i = 0; i < 8; i++) if(s_baud[i] == g_uart_baud) break;
		n |= ((u32)(i < 8 ? i : 4) << 12) | (1u << 18);
		ALINK_CfgStore(n);
		ps("cfg saved\r\n");
		return;
	}
	if(!strcmp(sub, "reset"))
	{
		ALINK_CfgStore(0xFFFFFFFFu);
		ps("cfg default\r\n");
		return;
	}
	ps("usage: cfg show|save|reset\r\n");
}

static void cmd_spi(char *sub, char *a1, char *a2)
{
	static u8 page[256];                            //spi wr/ver 的页缓冲
	static u8 s_cmp[256];                           //spi ver 的回读缓冲
	u32 addr = 0;
	u16 i, n;

	spi_ensure();

#ifdef SPI_DIAG
	if(!sub) { ps("usage: spi id|rd|wr|er|slow|fast|diag|scan|cs <pin>\r\n"); return; }
#else
	if(!sub) { ps("usage: spi id|rd|wr|er|slow|fast|cs <pin>\r\n"); return; }
#endif

	if(!strcmp(sub, "slow"))                        //降速到 PCLK2/128，长线/劣质模块时用
	{
		SPI1->CR1 &= ~(1u << 6);                    //先关 SPE，避免改分频时产生毛刺
		SPI1->CR1 = (SPI1->CR1 & ~(7u << 3)) | (6u << 3);
		SPI1->CR1 |= (1u << 6);
		ps("spi clk = PCLK2/128\r\n");
		return;
	}

	if(!strcmp(sub, "fast"))                        //PCLK2/2 = 36MHz，短线时用
	{
		SPI1->CR1 &= ~(1u << 6);
		SPI1->CR1 = (SPI1->CR1 & ~(7u << 3)) | (0u << 3);
		SPI1->CR1 |= (1u << 6);
		ps("spi clk = PCLK2/2\r\n");
		return;
	}

#ifdef SPI_DIAG
	//接线诊断：先看 MISO 是否悬空，再用软件 SPI 分别按“正接/反接”读 JEDEC
	if(!strcmp(sub, "diag"))
	{
		u8 pd, pu;
		u32 id;
		GPIOA->CRL = (GPIOA->CRL & ~(0xFu << 24)) | (0x8u << 24);  //PA6 下拉输入
		GPIOA->BRR = (1u << 6);
		delay_ms(2);
		pd = (u8)((GPIOA->IDR >> 6) & 1);
		GPIOA->BSRR = (1u << 6);                                   //PA6 上拉输入
		delay_ms(2);
		pu = (u8)((GPIOA->IDR >> 6) & 1);
		ps("PA6(MISO) pulldn="); pdec(pd); ps(" pullup="); pdec(pu);
		if(pd == 0 && pu == 1) ps("  -> floating (not connected)\r\n");
		else if(pd == 1 && pu == 1) ps("  -> driven high\r\n");
		else ps("  -> driven low / short\r\n");

		GPIOA->CRL = (GPIOA->CRL & ~(0xFu << 20)) | (0x3u << 20);  //PA5 SCK 推挽输出
		GPIOA->CRL = (GPIOA->CRL & ~((0xFu << 24) | (0xFu << 28))) | (0x3u << 24) | (0x4u << 28);
		delay_us(5);
		id = bb_jedec(6, 7);                                       //PA6=MOSI PA7=MISO
		ps("bb PA6=MOSI PA7=MISO -> 0x"); phex(id, 6); ps("\r\n");

		GPIOA->CRL = (GPIOA->CRL & ~((0xFu << 24) | (0xFu << 28))) | (0x4u << 24) | (0x3u << 28);
		delay_us(5);
		id = bb_jedec(7, 6);                                       //PA7=MOSI PA6=MISO（对调）
		ps("bb PA7=MOSI PA6=MISO -> 0x"); phex(id, 6); ps("\r\n");

		SPI1_Init();                                               //恢复硬件 SPI
		return;
	}

	if(!strcmp(sub, "scan"))                        //扫描所有可用引脚，找出 DO/CS 实际位置
	{
		spi_scan();
		return;
	}
#endif

	if(!strcmp(sub, "cs"))                          //spi cs pa2：切换 W25Q 片选脚
	{
		GPIO_TypeDef *port;
		u8 bit;
		if(!a1)
		{
			SPI1_GetCS(&port, &bit);
			ps("cs = P");
			pc(port == GPIOA ? 'A' : (port == GPIOB ? 'B' : 'C'));
			pdec(bit); ps("\r\n");
			return;
		}
		if(parse_pin(a1, &port, &bit)) { ps("bad pin\r\n"); return; }
		SPI1_SetCS(port, bit);
		ps("cs = "); ps(a1); ps("\r\n");
		return;
	}

	if(!strcmp(sub, "id"))
	{
		ps("jedec 0x"); phex(W25_ReadID(), 6); ps("\r\n");
		return;
	}
	if(!strcmp(sub, "rd"))
	{
		u8 buf[16];
		addr = hx(a1);
		n = (u16)(a2 ? dec(a2) : 16);
		if(n > 16 || n == 0) n = 16;
		W25_Read(addr, buf, n);
		ps("0x"); phex(addr, 6); ps(":");
		for(i = 0; i < n; i++) { ps(" "); phex(buf[i], 2); }
		ps("\r\n");
		return;
	}
	if(!strcmp(sub, "wr"))                          //最多 256 字节，自动按 256B 页拆分并校验
	{
		const char *p = a2;
		u16 off = 0;
		n = 0;
		addr = hx(a1);
		while(p && p[0] && p[1] && n < 256)
		{
			char t[3];
			t[0] = p[0]; t[1] = p[1]; t[2] = 0;
			page[n++] = (u8)hx(t);
			p += 2;
		}
		if(n == 0) { ps("ERR: need hex data\r\n"); return; }
		while(off < n)
		{
			u16 chunk = (u16)(256u - (((addr + off) & 0xFFu)));
			if(chunk > (u16)(n - off)) chunk = (u16)(n - off);
			W25_WritePage(addr + off, page + off, chunk);
			off = (u16)(off + chunk);
		}
		W25_Read(addr, s_cmp, n);
		for(i = 0; i < n; i++) if(s_cmp[i] != page[i]) break;
		if(i == n) { ps("OK "); pdec(n); ps(" bytes, verified\r\n"); }
		else
		{
			ps("FAIL at +"); pdec(i); ps(": rd ");
			phex(s_cmp[i], 2); ps(" wr "); phex(page[i], 2); ps("\r\n");
		}
		return;
	}
	if(!strcmp(sub, "ver"))                         //回读校验：spi ver <addr> <hex>
	{
		const char *p = a2;
		n = 0;
		addr = hx(a1);
		while(p && p[0] && p[1] && n < 256)
		{
			char t[3];
			t[0] = p[0]; t[1] = p[1]; t[2] = 0;
			page[n++] = (u8)hx(t);
			p += 2;
		}
		if(n == 0) { ps("ERR: need hex data\r\n"); return; }
		W25_Read(addr, s_cmp, n);
		for(i = 0; i < n; i++) if(s_cmp[i] != page[i]) break;
		if(i == n) { ps("OK match "); pdec(n); ps(" bytes\r\n"); }
		else
		{
			ps("FAIL at +"); pdec(i); ps(": rd ");
			phex(s_cmp[i], 2); ps(" wr "); phex(page[i], 2); ps("\r\n");
		}
		return;
	}
	if(!strcmp(sub, "er"))
	{
		if(a1 && !strcmp(a1, "all"))                //整片擦除（8MB 约 20~40 秒）
		{
			ps("chip erase...\r\n"); tx_flush();
			W25_ChipErase();
			ps("OK\r\n");
			return;
		}
		addr = hx(a1);
		W25_EraseSector(addr);
		ps("OK\r\n");
		return;
	}
	ps("usage: spi id|rd|wr|ver|er|slow|fast|cs\r\n");
}

static void cmd_jtag(void)
{
	u32 ids[4];
	u8 cnt = 0, i, err;
	err = JTAG_ReadID(ids, 4, &cnt);
	if(err) { ps("ERR\r\n"); return; }
	for(i = 0; i < cnt; i++)
	{
		ps("0x"); phex(ids[i], 8);
		if(ids[i] == 0xFFFFFFFFu) ps("  (no device)");
		ps("\r\n");
	}
}

/* spdlog        列出最近记录的命令
 * spdlog clear  清空 */
static void cmd_spdlog(char *a1)
{
	extern volatile u32 g_spdlog[32];
	extern volatile u32 g_spdlog_cnt;
	u32 n = g_spdlog_cnt;
	u32 i = 0, start;

	if(a1 && !strcmp(a1, "clear")) { g_spdlog_cnt = 0; ps("cleared\r\n"); return; }

	if(n == 0) { ps("empty\r\n"); return; }
	if(n > 32) n = 32;
	start = (g_spdlog_cnt - n) & 31u;

	ps("total="); pdec(g_spdlog_cnt); ps("\r\n");
	for(i = 0; i < n; i++)
	{
		u32 e = g_spdlog[(start + i) & 31u];
		u32 c = (e >> 8) & 0xFFu;
		u32 p = e & 0xFFu;
		ps("  cmd="); pdec(c);
		ps(" prm=0x"); phex(p, 2);
		ps("\r\n");
	}
}

//------------------------------ UART1 桥 ------------------------------
// PA9=TX, PA10=RX。CDC <-> USART1 双向透传，任一侧出现 "+++" 退出。
// USART1 侧按批攒包再发 CDC（USB 每 1ms 一帧，逐字节发会严重限速）。
static void cmd_uart(char *a1)
{
	static u8 ubuf[64], tmp[32];
	u32 baud = a1 ? dec(a1) : g_uart_baud;
	u16 brr, i, m, n = 0, idle = 0;
	u8 b1 = 0, b2 = 0, b3 = 0;

	if(baud < 1200 || baud > 921600) baud = g_uart_baud;
	g_uart_baud = baud;                                //cfg save 会持久化这个值
	brr = (u16)((PCLK2_HZ + baud / 2) / baud);         //PCLK2, OVER8=0

	ps("\r\nUART1 bridge "); pdec(baud); ps(" 8N1 (PA9=TX PA10=RX), +++ exits\r\n");
	tx_flush();

	RCC->APB2ENR |= (1u << 14) | (1u << 2);            //USART1 + GPIOA
	GPIOA->CRH = (GPIOA->CRH & ~((0xFu << 4) | (0xFu << 8)))
	           | ((0xBu << 4) | (0x4u << 8));          //PA9 AF推挽, PA10 浮空输入
	USART1->CR1 = 0;
	USART1->BRR = brr;
	USART1->CR1 = (1u << 13) | (1u << 3) | (1u << 2);  //UE TE RE

	while(1)
	{
		u8 quit = 0;

		//USART1 -> CDC（优先处理，避免 DR 溢出丢字节）
		while(USART1->SR & (1u << 5))
		{
			u8 c = (u8)USART1->DR;
			b3 = b2; b2 = b1; b1 = c;
			if(b3 == '+' && b2 == '+' && b1 == '+') { quit = 1; break; }
			ubuf[n++] = c;
			if(n >= (u16)sizeof(ubuf)) { CDC_Send(ubuf, n); n = 0; }
			idle = 0;
		}
		if(quit) break;

		//CDC -> USART1
		m = CDC_Read(tmp, (u16)sizeof(tmp));
		for(i = 0; i < m; i++)
		{
			b3 = b2; b2 = b1; b1 = tmp[i];
			if(b3 == '+' && b2 == '+' && b1 == '+') { quit = 1; break; }
			while(!(USART1->SR & (1u << 7)));
			USART1->DR = tmp[i];
			idle = 0;
		}
		if(quit) break;

		//攒包超时冲刷（约 1ms 无新数据）
		if(n && ++idle > 50) { CDC_Send(ubuf, n); n = 0; idle = 0; }
		if(n == 0 && m == 0) delay_us(20);
	}

	if(n) CDC_Send(ubuf, n);
	USART1->CR1 = 0;
	RCC->APB2ENR &= ~(1u << 14);
	GPIOA->CRH = (GPIOA->CRH & ~((0xFu << 4) | (0xFu << 8)))
	           | ((0x4u << 4) | (0x4u << 8));          //PA9/PA10 复原为浮空输入
	ps("\r\nUART1 bridge closed\r\n");
}

//------------------------------ 系统信息 / 故障 / GPIO ------------------------------
static void cmd_sys(void)
{
	u32 cfgr = RCC->CFGR, csr = RCC->CSR;
	u32 sw = cfgr & 3, sysclk;
	u32 mul = ((cfgr >> 18) & 0xF) + 2;
	u32 base = (cfgr & (1u << 16)) ? 8u : 4u;   //PLLSRC：1=HSE，0=HSI/2

	if(sw == 2) sysclk = base * mul;        //PLL
	else        sysclk = 8;                 //HSI/HSE 均为 8MHz

	ps("sysclk : "); pdec(sysclk); ps(" MHz (PLL x"); pdec(mul); ps(")\r\n");
	ps("reset  : ");
	if(csr & (1u << 27)) ps("pin ");
	if(csr & (1u << 28)) ps("poweron ");
	if(csr & (1u << 29)) ps("software ");
	if(csr & (1u << 30)) ps("iwdg ");
	if(csr & (1u << 31)) ps("wwdg ");
	ps("\r\n");
	ps("flash  : " FLASH_INFO "\r\n");
	ps("build  : " VER_STR "\r\n");
	RCC->CSR |= (1u << 26);                 //清复位标志，下次读到的就是新原因
}

static void cmd_crash(void)
{
	u32 cfsr = SCB->CFSR;
	u32 hfsr = SCB->HFSR;
	ps("CFSR =0x"); phex(cfsr, 8);
	ps("  HFSR =0x"); phex(hfsr, 8); ps("\r\n");
	/*MMFAR/BFAR 只有在对应 valid 位置位时才有效，否则读出来是残留值，别误导*/
	if(cfsr & (1u << 7))  { ps("MMFAR=0x"); phex(SCB->MMFAR, 8); ps("\r\n"); }
	if(cfsr & (1u << 15)) { ps("BFAR =0x"); phex(SCB->BFAR, 8); ps("\r\n"); }
	SCB->CFSR = cfsr;                       //写 1 清除
	SCB->HFSR = hfsr;
}

//gpio <pa0..pb15> [0|1|?]   不带参数或 ? = 浮空输入读电平（逻辑笔）
static void cmd_gpio(char *pin, char *val, char *val2)
{
	GPIO_TypeDef *port;
	u8 bit = 0, i;
	char p;

	if(!pin || !strcmp(pin, "all"))                 //一次看三组端口电平
	{
		RCC->APB2ENR |= (1u << 2) | (1u << 3) | (1u << 4);
		ps("PA=0x"); phex(GPIOA->IDR & 0xFFFFu, 4);
		ps(" PB=0x"); phex(GPIOB->IDR & 0xFFFFu, 4);
		ps(" PC=0x"); phex(GPIOC->IDR & 0xFFFFu, 4); ps("\r\n");
		return;
	}
	if(pin[0] != 'p' && pin[0] != 'P')
	{
		ps("usage: gpio all|<pa0..pc15> [0|1|?|toggle|pulse <ms>]\r\n");
		return;
	}
	p = pin[1];
	if(p >= 'a' && p <= 'z') p = (char)(p - 32);
	if(p == 'A')      { port = GPIOA; RCC->APB2ENR |= (1u << 2); }
	else if(p == 'B') { port = GPIOB; RCC->APB2ENR |= (1u << 3); }
	else if(p == 'C') { port = GPIOC; RCC->APB2ENR |= (1u << 4); }
	else { ps("bad port\r\n"); return; }

	for(i = 2; pin[i] >= '0' && pin[i] <= '9'; i++)
		bit = (u8)(bit * 10 + (pin[i] - '0'));
	if(bit > 15) { ps("bad pin\r\n"); return; }

	if(!val || val[0] == '?')
	{
		if(bit < 8) port->CRL = (port->CRL & ~(0xFu << (bit * 4))) | (0x4u << (bit * 4));
		else        port->CRH = (port->CRH & ~(0xFu << ((bit - 8) * 4))) | (0x4u << ((bit - 8) * 4));
		delay_us(5);
		ps("P"); pc(p); pdec(bit); ps(" = ");
		pdec((port->IDR >> bit) & 1);
		ps("\r\n");
	}
	else if(val[0] == '0' || val[0] == '1' || val[0] == 't' || val[0] == 'p')
	{
		if(bit < 8) port->CRL = (port->CRL & ~(0xFu << (bit * 4))) | (0x3u << (bit * 4));
		else        port->CRH = (port->CRH & ~(0xFu << ((bit - 8) * 4))) | (0x3u << ((bit - 8) * 4));
		if(val[0] == 't')      port->ODR ^= (1u << bit);             //toggle
		else if(val[0] == 'p')                                        //pulse <ms>
		{
			u16 ms = val2 ? (u16)dec(val2) : 10;
			port->BSRR = (1u << bit);
			delay_ms(ms);
			port->BRR = (1u << bit);
		}
		else if(val[0] == '1') port->BSRR = (1u << bit);
		else                   port->BRR = (1u << bit);
		ps("P"); pc(p); pdec(bit); ps(" = "); pdec((port->ODR >> bit) & 1); ps("\r\n");
	}
	else ps("usage: gpio all|<pa0..pc15> [0|1|?|toggle|pulse <ms>]\r\n");
}

//------------------------------ 用户 IO 并口 ------------------------------
//bit0..4 = PB5 PB8 PB9 PB10 PB11（PB12~15 已分配给 JTAG，不能再当 IO）
static const u8 io_pin[5] = {5, 8, 9, 10, 11};
#define IO_N ((u8)(sizeof(io_pin)/sizeof(io_pin[0])))

static void io_pin_cfg(u8 i, u8 mode)      //3=推挽输出 4=浮空输入 8=上/下拉输入
{
	u8 p = io_pin[i];
	u8 sh = (u8)((p & 7) * 4);
	volatile u32 *cr = (p < 8) ? &GPIOB->CRL : &GPIOB->CRH;
	*cr = (*cr & ~(0xFu << sh)) | ((u32)mode << sh);
}

static void io_init(void)
{
	u8 i;

	RCC->APB2ENR |= (1u << 3);
	for(i = 0; i < IO_N; i++)
	{
		GPIOB->BRR = (1u << io_pin[i]);    //先清零 ODR，切输出时无毛刺
		io_pin_cfg(i, 3);
	}
}

static u8 io_bits(u32 reg)
{
	u8 i, v = 0;

	for(i = 0; i < IO_N; i++) if(reg & (1u << io_pin[i])) v |= (u8)(1u << i);
	return v;
}

static void io_show(void)
{
	u8 i, d = 0;

	for(i = 0; i < IO_N; i++)
	{
		u8 p = io_pin[i];
		u32 cr = (p < 8) ? GPIOB->CRL : GPIOB->CRH;
		u8 nib = (u8)((cr >> ((p & 7) * 4)) & 0xFu);
		if(nib == 3u || nib == 7u || nib == 0xBu || nib == 0xFu) d |= (u8)(1u << i);
	}
	ps("dir : 0x"); phex(d, 2); ps(" (1=out)\r\n");
	ps("out : 0x"); phex(io_bits(GPIOB->ODR), 2); ps("\r\n");
	ps("in  : 0x"); phex(io_bits(GPIOB->IDR), 2); ps("\r\n");
}

static void cmd_io(char *a1, char *a2)
{
	u8 i, p;
	u32 v;

	if(!a1 || !strcmp(a1, "get")) { io_show(); return; }

	if(!strcmp(a1, "set"))                  //io set <hex>：并口一起输出
	{
		v = hx(a2) & 0xFFu;
		for(i = 0; i < IO_N; i++)
		{
			if(v & (1u << i)) GPIOB->BSRR = (1u << io_pin[i]);
			else              GPIOB->BRR  = (1u << io_pin[i]);
		}
		io_show();
		return;
	}

	if(!strcmp(a1, "dir"))                  //io dir <hex>：1=输出 0=上拉输入
	{
		v = hx(a2);
		for(i = 0; i < IO_N; i++)
		{
			if(v & (1u << i)) io_pin_cfg(i, 3);
			else { GPIOB->BSRR = (1u << io_pin[i]); io_pin_cfg(i, 8); }
		}
		io_show();
		return;
	}

	i = (u8)dec(a1);                        //io <n> 0/1/?：单位操作
	if(i >= IO_N) { ps("ERR: bit 0..4\r\n"); return; }
	p = io_pin[i];
	if(a2 && a2[0] == '1')      { io_pin_cfg(i, 3); GPIOB->BSRR = (1u << p); }
	else if(a2 && a2[0] == '0') { io_pin_cfg(i, 3); GPIOB->BRR  = (1u << p); }
	else if(a2 && a2[0] == '?') { io_pin_cfg(i, 4); }
	else { ps("usage: io [get|set <hex>|dir <hex>|<n> 0/1/?]\r\n"); return; }
	ps("io"); pdec(i); ps(" = "); pdec((GPIOB->IDR >> p) & 1u); ps("\r\n");
}

//电源上电时序：seq <mask> <ms> 按 bit0..N-1 顺序使能用户 IO 并延时，seq off 全部断开
static void cmd_seq(char *a1, char *a2)
{
	u8 i;
	u32 m, ms;

	if(a1 && !strcmp(a1, "off"))
	{
		for(i = 0; i < IO_N; i++)
		{
			io_pin_cfg(i, 3);
			GPIOB->BRR = (1u << io_pin[i]);
		}
		ps("all off\r\n");
		return;
	}
	if(!a1) { ps("usage: seq <mask> <ms> | seq off\r\n"); return; }
	m  = hx(a1) & 0xFFu;
	ms = a2 ? dec(a2) : 100;
	if(ms > 5000) ms = 5000;
	ps("seq 0x"); phex(m, 2); ps(" step "); pdec(ms); ps(" ms\r\n");
	for(i = 0; i < IO_N; i++)
	{
		if(!(m & (1u << i))) continue;
		io_pin_cfg(i, 3);
		GPIOB->BSRR = (1u << io_pin[i]);
		ps(" io"); pdec(i); ps(" on\r\n");
		delay_ms((u16)ms);
	}
	ps("done\r\n");
}

/* crc <addr> <len>：硬件 CRC-32 校验一段 Flash/RAM */
#ifndef NO_CRC
static void cmd_crc(char *a1, char *a2)
{
	u32 addr, len;
	if(!a1 || !a2) { ps("usage: crc <hex addr> <hex len>\r\n"); return; }
	addr = hx(a1); len = hx(a2);
	if(len == 0 || len > 0x10000u) { ps("ERR: len 1..0x10000\r\n"); return; }
	ps("crc 0x"); phex(addr, 8); ps(" len 0x"); phex(len, 8); ps(" = 0x");
	phex(hw_crc32((const void *)addr, len), 8); ps("\r\n");
}
#endif

/* adc <ch>：采样 ADC1 通道 0..9，输出原始码与换算电压（VDDA=3.3V） */
static void cmd_adc(char *a1)
{
	u32 ch;
	u16 v;
	if(!a1) { ps("usage: adc <ch 0..9>  (ch0..7=PA0..7, ch8/9=PB0/1)\r\n"); return; }
	ch = dec(a1);
	if(ch > 9) { ps("ERR: ch 0..9\r\n"); return; }
	v = adc_read((u8)ch);
	ps("ADC ch"); pdec(ch); ps(" = 0x"); phex(v, 4);
	ps("  ("); pdec((u32)v * 3300u / 4096u); ps(" mV)\r\n");
}

//------------------------------ 通用 I2C / SPI ------------------------------
static void cmd_i2c(char *sub, char *a1, char *a2, char *a3)
{
	static u8 inited = 0;
	u8 addr, reg, b, k;
	u16 n;

	if(!inited) { PM_Init(); inited = 1; }
	if(!sub) { ps("usage: i2c scan|rd <a> <reg> [n]|wr <a> <reg> <v>\r\n"); return; }

	if(!strcmp(sub, "scan"))
	{
		u8 list[8], cnt, i;
		cnt = PM_Scan(list, 8);
		if(cnt == 0xFF) { ps("no bus: SDA/SCL not pulled up\r\n"); return; }
		if(cnt == 0xFE) { ps("bus error\r\n"); return; }
		ps("found "); pdec(cnt); ps("\r\n");
		for(i = 0; i < cnt; i++) { ps("  0x"); phex(list[i], 2); ps("\r\n"); }
		return;
	}
	if(!strcmp(sub, "brd"))                         //块读（同 SMBus Block Read）
	{
		u8 buf[36];
		n = PM_ReadBlock((u8)hx(a1), (u8)hx(a2), buf, 32);
		if(n == 0) { ps("NACK/empty\r\n"); return; }
		ps("len "); pdec(n); ps(":");
		for(k = 0; k < n; k++) { ps(" "); phex(buf[k], 2); }
		ps("\r\n");
		return;
	}
	if(!strcmp(sub, "rd"))
	{
		addr = (u8)hx(a1);
		reg  = (u8)hx(a2);
		n = a3 ? (u16)dec(a3) : 1;
		if(n > 16) n = 16;
		for(k = 0; k < n; k++)
		{
			if(PM_ReadByte(addr, (u8)(reg + k), &b)) { ps("NACK\r\n"); return; }
			phex(b, 2);
			ps((u8)(k + 1) < n ? " " : "\r\n");
		}
		return;
	}
	if(!strcmp(sub, "wr"))
	{
		addr = (u8)hx(a1);
		reg  = (u8)hx(a2);
		ps(PM_WriteByte(addr, reg, (u8)hx(a3)) ? "NACK\r\n" : "OK\r\n");
		return;
	}
	ps("usage: i2c scan|rd <a> <reg> [n]|wr <a> <reg> <v>\r\n");
}

//spi xfer <b0> [b1] [b2] [b3]：拉低 PB0(CS)，逐字节收发并打印回读
static void cmd_spi_xfer(char *a1, char *a2, char *a3, char *a4)
{
	GPIO_TypeDef *cs_port;
	u8 cs_bit;
	char *p[8];
	u8 i;

	spi_ensure();
	if(!a1) { ps("usage: spi xfer <b0> [b1..b7]\r\n"); return; }
	p[0] = a1; p[1] = a2; p[2] = a3; p[3] = a4;
	for(i = 4; i < 8; i++) p[i] = strtok(0, " \t");

	SPI1_GetCS(&cs_port, &cs_bit);
	cs_port->BRR = (1u << cs_bit);
	delay_us(2);
	for(i = 0; i < 8; i++)
	{
		u8 v, r;
		u16 t;
		if(!p[i]) break;
		v = (u8)hx(p[i]);
		for(t = 0; !(SPI1->SR & (1u << 1)) && t < 10000u; t++);
		SPI1->DR = v;
		for(t = 0; !(SPI1->SR & (1u << 0)) && t < 10000u; t++);
		r = (u8)SPI1->DR;
		phex(r, 2); ps(" ");
	}
	cs_port->BSRR = (1u << cs_bit);
	ps("\r\n");
}

#if defined(BOARD_C8T6) && defined(C8T6_HSE_10M)
//==============================================================================
// HSI 校准（仅用于焊 10MHz 晶振的板子，需显式定义 C8T6_HSE_10M）
//   10MHz 无法整数倍频出 48MHz（10x7=70，USB 只有 46.7MHz），改用内部 HSI 并校准
//   基准：LSE 32.768kHz 晶振，RTC 分频成 1Hz
//   测量：TIM2 时钟 = 2 x PCLK1 = 48MHz，分频 960 -> 50kHz
//         1 秒的计数值理论上等于 50000，偏差即 HSI 频率误差
//   调整：HSITRIM 每档约 0.5%，逐次逼近，目标误差 < 0.2%
//   注意：校准期间 D+ 保持低电平，主机不会看到“半成品”设备
//==============================================================================
static u8 rtc_lse_init(void)
{
	u16 t;

	RCC->APB1ENR |= (1u << 27) | (1u << 28);        //PWREN, BKPEN
	PWR->CR |= (1u << 8);                           //DBP：允许写备份域

	RCC->BDCR |= (1u << 16);                        //备份域复位
	delay_ms(1);
	RCC->BDCR &= ~(1u << 16);
	RCC->BDCR |= (1u << 0);                         //LSEON
	t = 3000;
	while(!(RCC->BDCR & (1u << 1)) && --t) delay_ms(1);
	if(!t) return 0;                                //LSE 未起振（可能没焊 32.768k）

	RCC->BDCR = (RCC->BDCR & ~(3u << 8)) | (1u << 8);   //RTCSEL = LSE
	RCC->BDCR |= (1u << 15);                        //RTCEN

	t = 200;
	while(!(RTC->CRL & (1u << 5)) && --t) delay_ms(1);  //等 RTOFF
	if(!t) return 0;
	RTC->CRL |= (1u << 4);                          //进入配置
	RTC->PRLH = 0;
	RTC->PRLL = 32767;                              //32768 -> 1Hz
	RTC->CRL &= ~(1u << 4);
	t = 200;
	while(!(RTC->CRL & (1u << 5)) && --t) delay_ms(1);
	return (u8)(t != 0);
}

static u8 rtc_wait_sec(u16 ms)                      //等秒标志并清除
{
	while(ms--)
	{
		if(RTC->CRL & (1u << 0)) { RTC->CRL &= ~(1u << 0); return 1; }
		delay_ms(1);
	}
	return 0;
}

static u32 hsi_count_1s(void)                       //1 秒内 TIM2 的计数
{
	RCC->APB1ENR |= (1u << 0);                      //TIM2
	TIM2->CR1 = 0;
	TIM2->PSC = 959;                                //48MHz / 960 = 50kHz
	TIM2->ARR = 0xFFFF;
	TIM2->CNT = 0;
	TIM2->EGR = 1;
	TIM2->SR = 0;

	if(!rtc_wait_sec(1500)) return 0;               //对齐到秒边界
	TIM2->CR1 = 1;
	if(!rtc_wait_sec(1500)) { TIM2->CR1 = 0; return 0; }
	TIM2->CR1 = 0;
	return (u32)TIM2->CNT;
}

static u8 hsi_trim_get(void) { return (u8)((RCC->CR >> 3) & 0x1Fu); }

static void hsi_trim_set(u8 v)
{
	RCC->CR = (RCC->CR & ~(0x1Fu << 3)) | ((u32)(v & 0x1Fu) << 3);
}

static void hsi_calibrate(void)
{
	u8 trim, cur, i;
	u32 c0, c1;
	int step, err, steps, t;

	if(!rtc_lse_init()) return;
	if(!rtc_wait_sec(2000)) return;                 //丢掉第一个不完整秒

	trim = hsi_trim_get();
	c0 = hsi_count_1s();
	if(!c0) return;

	cur = (u8)((trim >= 14) ? (trim - 2) : (trim + 2));   //试探方向与步长
	hsi_trim_set(cur);
	delay_ms(1);
	c1 = hsi_count_1s();
	if(!c1) { hsi_trim_set(trim); return; }

	step = ((int)c1 - (int)c0) / ((int)cur - (int)trim);
	if(step == 0) { hsi_trim_set(trim); return; }

	for(i = 0; i < 2; i++)                          //逐次逼近
	{
		err   = (int)c1 - 50000;
		if(err >= -120 && err <= 120) break;        //误差 < 0.24%
		steps = err / step;
		if(steps == 0) steps = (err > 0) ? 1 : -1;
		t = (int)cur - steps;
		if(t < 0) t = 0;
		if(t > 31) t = 31;
		if((u8)t == cur) break;
		cur = (u8)t;
		hsi_trim_set(cur);
		delay_ms(1);
		c1 = hsi_count_1s();
		if(!c1) break;
	}
}
#endif

#ifdef ENABLE_MSC
//msc：显示 U 盘（SPI Flash）状态
static void cmd_msc(void)
{
	ps("flash  : ");
	ps(g_msc_present ? "present\r\n" : "absent (reads return 0xFF)\r\n");
	ps("capacity: ");
	pdec(g_msc_sectors >> 11); ps(" MB ("); pdec(g_msc_sectors); ps(" x 512B)\r\n");
	ps("bot    : state "); pdec(g_msc_state);
	ps(g_msc_state ? " (busy)\r\n" : " (waiting CBW)\r\n");
}
#endif

//------------------------------ USB 启动 ------------------------------
static void usb_boot(void)
{
	//D+ 拉低，让主机先看到“拔出”，复位/烧录后无需手动拔插
	RCC->APB2ENR |= (1u << 2);
	GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x3u << 16);
	GPIOA->BRR = (1u << 12);
	delay_ms(150);

#if defined(BOARD_C8T6) && defined(C8T6_HSE_10M)
	hsi_calibrate();                //用 LSE 校准 HSI（约 4~7 秒，D+ 保持低）
#endif

	if(g_usb_mode == USB_MODE_ALINK) ALINK_Init();
	else                              DAP_Init();
}

//USB 枚举自恢复（可靠性优先）：
//  1) 首次数 4 秒后动作，给主机完整的一次枚举时间；
//  2) 断开 300ms——必须让任何 Hub 都能确认到"拔出"再重连，短脉冲反而会被 Hub 当毛刺；
//  3) 只重试 2 次、间隔 4 秒，避免像反复插拔那样把 Hub 端口状态搞死；
//  4) 断开期间 PowerOff 把 USB 宏单元彻底断电，清掉 FSUSP/LPMODE 残留。
static void usb_restart(void)
{
	GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x3u << 16);   //D+ 拉低
	GPIOA->BRR = (1u << 12);
	PowerOff();                                                 //CNTR=FRES|PDWN
	delay_ms(300);
	if(g_usb_mode == USB_MODE_ALINK) ALINK_Init();
	else                             DAP_Init();
	delay_ms(20);
}

static void usb_recover(void)
{
	static u32 t0 = 0;
	static u8 started = 0, retry = 0;

	if(bDeviceState == CONFIGURED) { started = 0; retry = 0; return; }
	if(!started) { started = 1; t0 = millis(); return; }
	if(retry >= 2) return;
	if((u32)(millis() - t0) < 4000u) return;

	retry++;
	t0 = millis();
	usb_restart();
}

//呼吸灯：PC13 低电平点亮，软件 PWM（20 档 / 50Hz），约 2 秒渐亮 + 2 秒渐暗
//非阻塞：每次进来只在跨过 1ms 时推进一步，主循环不再被 delay 拖住
static void breath_led(void)
{
	static u8 duty = 0, up = 1, pwm = 0, tick = 0;
	static u32 last = 0;
	u32 now = millis();

	if(now == last) return;
	last = now;

	if(pwm < duty) GPIOC->BRR  = (1u << 13);        //低电平：亮
	else           GPIOC->BSRR = (1u << 13);        //高电平：灭
	if(++pwm >= 20) pwm = 0;

	if(++tick >= 100)                               //每 100ms 变一档亮度
	{
		tick = 0;
		if(up) { if(++duty >= 20) up = 0; }
		else   { if(duty) duty--; else up = 1; }
	}
}

#if defined(BOARD_C8T6) && defined(C8T6_HSE_10M)
//仅用于焊 10MHz 晶振的 C8T6 板（需显式定义 C8T6_HSE_10M）。
//10MHz 无法整数倍频出 48MHz（10x7=70 只能做 46.7MHz USB），
//改用内部 HSI/2 = 4MHz x12 = 48MHz：系统 48MHz、APB1 24MHz、APB2 48MHz，
//USB 时钟 USBPRE=1（PLL 直通 48MHz）。HSI 精度约 ±1%，USB 属“能试”级别。
static void Clock_Init_48M(void)
{
	RCC->CR |= (1u << 0);                  //HSION
	while(!(RCC->CR & (1u << 1)));         //HSIRDY
	RCC->CFGR = 0x00000400;                //AHB=DIV1, APB1=DIV2, APB2=DIV1
	RCC->CFGR |= (1u << 22);               //USBPRE=1 -> USB = PLL/1
	RCC->CFGR |= (10u << 18);              //PLLMUL=12 -> 4MHz x 12 = 48MHz
	FLASH->ACR = 0x11;                     //1 个等待周期 + 预取
	RCC->CR |= (1u << 24);                 //PLLON
	while(!(RCC->CR & (1u << 25)));        //PLLRDY
	RCC->CFGR |= 0x00000002;               //SW=PLL
	while(((RCC->CFGR >> 2) & 3u) != 2u);
}
#endif

/*------------------------------ 批量执行 ------------------------------*/
static char s_script[192];
static u8   s_script_act = 0;
static u8   s_script_mute = 0;                  /* 脚本期间的串口输入已提示过忽略 */

static void run_script(char *s)
{
	u16 n = (u16)strlen(s);
	if(n >= (u16)sizeof(s_script)) n = (u16)sizeof(s_script) - 1u;
	memcpy(s_script, s, n);
	s_script[n] = 0;
	s_script_act = 1;
	s_script_mute = 0;
	ps("script: running\r\n");
}

/* 取下一条命令放进 s_line，返回 1 表示取到 */
static u8 script_next(char **out)
{
	u16 i = 0, j = 0;

	while(s_script[i] == ';' || s_script[i] == ' ') i++;
	if(!s_script[i]) { s_script_act = 0; return 0; }
	while(s_script[i] && s_script[i] != ';' && j < (u16)(sizeof(s_line) - 1u)) s_line[j++] = s_script[i++];
	s_line[j] = 0;
	s_line_len = 0;
	while(s_script[i] == ';') i++;
	memmove(s_script, s_script + i, (u16)(sizeof(s_script) - i));
	*out = s_line;
	return 1;
}

/*------------------------------ 自检 ------------------------------*/
static void cmd_selftest(void)
{
	u32 cfgr = RCC->CFGR;
	u32 t0;
	u8 ok = 1;

	ps("selftest\r\n");

	ps("  clock  : ");
	if(((cfgr >> 2) & 3u) == 2u && ((cfgr >> 18) & 0xFu) == 7u) ps("PASS (72MHz)\r\n");
	else { ps("FAIL\r\n"); ok = 0; }

	ps("  tick   : ");
	t0 = millis();
	{ volatile u32 i; for(i = 0; i < 30000u; i++) { } }
	if(millis() != t0) ps("PASS\r\n"); else { ps("FAIL\r\n"); ok = 0; }

	ps("  param  : ");
	if(ALINK_ParamValid()) ps("PASS\r\n"); else { ps("FAIL\r\n"); ok = 0; }

	ps("  usb    : ");
	if(bDeviceState == CONFIGURED) ps("PASS (configured)\r\n"); else ps("IDLE\r\n");

	ps("  spi1   : ");
	if(!(SPI1->CR1 & 0x0040u)) SPI1_Init();     /* 只在尚未初始化时初始化，避免改掉用户设置的分频 */
	if(SPI1->CR1 & 0x0040u) ps("PASS\r\n"); else { ps("FAIL\r\n"); ok = 0; }

	ps("  result : "); ps(ok ? "PASS\r\n" : "FAIL\r\n");
}

int main(void)
{
	char *line;

#if defined(BOARD_C8T6) && defined(C8T6_HSE_10M)
	Clock_Init_48M();
	delay_init(48);
#else
	Stm32_Clock_Init(9);
	delay_init(72);
#endif

	//固件就绪前先按住 D+（PA12 推挽拉低）：参数页读写、外设初始化期间主机不应看到设备，
	//否则主机会在 USB 栈还没配置好时抢跑枚举，表现就是上电后“未知 USB 设备”
	RCC->APB2ENR |= (1u << 2);
	GPIOA->CRH = (GPIOA->CRH & ~(0xFu << 16)) | (0x3u << 16);
	GPIOA->BRR = (1u << 12);

	ALINK_ModeInit();                 //身份（Flash 持久化 + 按键/快速插拔）

	//状态灯 PC13
	RCC->APB2ENR |= (1u << 4);
	GPIOC->CRH = (GPIOC->CRH & ~(0xFu << 20)) | (0x3u << 20);
	GPIOC->BSRR = (1u << 13);

	usb_boot();
	io_init();                        //用户 IO 并口 PB5/8/9/10/11，默认输出低
	tx_flush();
	ps("\r\n" VER_STR " ready, mode=");
	ps(g_usb_mode ? "ALINK" : "DAP");
	ps(", type 'help'\r\n");
	tx_flush();

	while(1)
	{
		ALINK_ModePoll();
		usb_recover();
#ifdef ENABLE_MSC
		MSC_Task();
#endif

		if(1)
		{
			/* 脚本执行期间不处理串口输入，但要取走丢弃，避免 CDC 环形缓冲溢出丢字 */
			if(s_script_act)
			{
				u8 ch;
				while(CDC_Read(&ch, 1))
				{
					if(!s_script_mute) { s_script_mute = 1; ps("script: input ignored\r\n"); }
				}
			}

			if((s_script_act && script_next(&line)) || cdc_getline(&line))
			{
				char *cmd, *a1, *a2, *a3;
				ps("\r\n");
				if(!strncmp(line, "script ", 7)) run_script(line + 7);
				#ifndef JTAG_NO_SVF
				else if(!strncmp(line, "svf ", 4))
				{
					if(g_usb_mode != USB_MODE_DAP) { ps("ERR: DAP mode only\r\n"); }
					else if(!strcmp(line + 4, "begin")) JTAG_SvfBegin();
					else if(!strcmp(line + 4, "end")) JTAG_SvfEnd();
					else { u8 e = JTAG_SvfLine(line + 4); if(e) { ps("ERR "); pdec(e); ps("\r\n"); } }
				}
#endif
				else
				{
					cmd = strtok(line, " \t");
					a1 = strtok(0, " \t");
					a2 = strtok(0, " \t");
					a3 = strtok(0, " \t");
					if(!cmd) { }
					else if(!strcmp(cmd, "help") || !strcmp(cmd, "?")) cmd_help();
					else if(!strcmp(cmd, "info")) cmd_info();
					else if(!strcmp(cmd, "boot")) { ps("reboot...\r\n"); tx_flush(); delay_ms(30); ALINK_ModeSwitch(g_usb_mode); }
					else if(!strcmp(cmd, "mode"))
					{
						if(!a1) { ps(g_usb_mode ? "alink\r\n" : "dap\r\n"); }
						else if(!strcmp(a1, "dap")) { ps("switch to DAP...\r\n"); tx_flush(); delay_ms(30); ALINK_ModeSwitch(USB_MODE_DAP); }
						else if(!strcmp(a1, "alink")) { ps("switch to ALINK...\r\n"); tx_flush(); delay_ms(30); ALINK_ModeSwitch(USB_MODE_ALINK); }
						else if(!strcmp(a1, "boot")) { ps("reboot...\r\n"); tx_flush(); delay_ms(30); ALINK_ModeSwitch(g_usb_mode); }
						else ps("ERR\r\n");
					}
					else if(!strcmp(cmd, "pm"))
					{
						if(g_usb_mode != USB_MODE_DAP) ps("ERR: DAP mode only (try 'mode dap')\r\n");
						else cmd_pm(a1, a2, a3, strtok(0, " \t"));
					}
					else if(!strcmp(cmd, "jtag"))
					{
						if(g_usb_mode != USB_MODE_DAP) ps("ERR: DAP mode only (try 'mode dap')\r\n");
						else cmd_jtag();
					}
					else if(!strcmp(cmd, "spdlog")) cmd_spdlog(a1);
					else if(!strcmp(cmd, "uart"))
					{
						if(g_usb_mode != USB_MODE_DAP) ps("ERR: DAP mode only (try 'mode dap')\r\n");
						else cmd_uart(a1);
					}
					else if(!strcmp(cmd, "sys")) cmd_sys();
					else if(!strcmp(cmd, "selftest")) cmd_selftest();
					else if(!strcmp(cmd, "crash")) cmd_crash();
					else if(!strcmp(cmd, "cfg")) cmd_cfg(a1);
					else if(!strcmp(cmd, "gpio")) cmd_gpio(a1, a2, a3);
					else if(!strcmp(cmd, "io")) cmd_io(a1, a2);
					else if(!strcmp(cmd, "seq")) cmd_seq(a1, a2);
#ifndef NO_CRC
					else if(!strcmp(cmd, "crc")) cmd_crc(a1, a2);
#endif
					else if(!strcmp(cmd, "adc")) cmd_adc(a1);
#ifdef ENABLE_MSC
					else if(!strcmp(cmd, "msc")) cmd_msc();
#endif
					else if(!strcmp(cmd, "i2c")) cmd_i2c(a1, a2, a3, strtok(0, " \t"));
					else if(!strcmp(cmd, "spi"))
					{
						if(g_usb_mode != USB_MODE_DAP) ps("ERR: DAP mode only (try 'mode dap')\r\n");
						else if(a1 && !strcmp(a1, "xfer")) cmd_spi_xfer(a2, a3, strtok(0, " \t"), strtok(0, " \t"));
						else cmd_spi(a1, a2, a3);
					}
					else ps("ERR: unknown, try help\r\n");
				}
				ps("> ");
				tx_flush();
			}
		}

		breath_led();                                              /* 呼吸灯，兼作 5ms 节拍 */
	}
}
