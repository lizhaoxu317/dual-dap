/*
 * 软件 JTAG / SVF 播放
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "jtag.h"
#include "delay.h"
#include <string.h>
#include <stdlib.h>

//软件 JTAG —— 与 AL-Link 身份共用同一组引脚（PB12/13/14/15）：
//   PB12 = TMS, PB13 = TCK, PB14 = TDO(输入), PB15 = TDI
//PA6/PA7 让给板载 SPI Flash（SPI1）
//PA0~PA3 未接，不要使用

#define JTAG_TCK  PBout(13)
#define JTAG_TDI  PBout(15)
#define JTAG_TDO  PBin(14)

#ifndef JTAG_NO_SVF
static u8 s_endir = 1;      //0=IRPAUSE, 1=IDLE
static u8 s_enddr = 1;
#endif

//TMS = PB12（与 TCK/TDI 同组）
static void tms_set(u8 v)
{
	if(v) GPIOB->BSRR = (1u << 12);
	else  GPIOB->BRR  = (1u << 12);
}

void JTAG_Init(void)
{
	RCC->APB2ENR |= (1u << 2) | (1u << 3);   //GPIOA + GPIOB
	JTAG_Set(SWD_ENABLE);                   //关闭 JTAG，释放 PA15/PB3/PB4，保留 SWD

	//PA 全部浮空（PA6/PA7 归 SPI Flash）
	GPIOA->CRL = 0x44444444u;
	//PB12=TMS(推挽) PB13=TCK PB14=TDO(上拉输入) PB15=TDI
	//注意：CRH 的 nibble 从高到低是 PB15..PB8，PB12 位于 bit19:16
	GPIOB->CRH = 0x38334444u;
	GPIOB->BSRR = (1u << 14);               //TDO 上拉

	JTAG_TCK = 0;
	JTAG_TDI = 1;
	tms_set(1);
}

static void jtag_clock(u8 tms, u8 tdi, u8 *tdo)
{
	tms_set(tms);
	JTAG_TDI = tdi;
	delay_us(1);
	JTAG_TCK = 1;
	delay_us(1);
	if(tdo) *tdo = JTAG_TDO;
	JTAG_TCK = 0;
	delay_us(1);
}

#ifndef JTAG_NO_SVF
static void jtag_pulse(u8 tms)
{
	jtag_clock(tms, 1, 0);
}
#endif

static void tap_reset(void)
{
	u8 i;
	tms_set(1);
	for(i=0; i<5; i++) jtag_clock(1, 1, 0);
	tms_set(0);
	jtag_clock(0, 1, 0);            //Run-Test/Idle
}

#ifndef JTAG_NO_SVF
//从 RESET 出发走到目标状态
static void tap_goto(u8 state)     //0=IDLE 1=DRSHIFT 2=IRSHIFT 3=DRPAUSE 4=IRPAUSE
{
	tap_reset();
	switch(state)
	{
		case 0: break;
		case 1: jtag_pulse(1); jtag_pulse(0); jtag_pulse(0); break;
		case 2: jtag_pulse(1); jtag_pulse(1); jtag_pulse(0); jtag_pulse(0); break;
		case 3: jtag_pulse(1); jtag_pulse(0); jtag_pulse(1); jtag_pulse(0); break;
		default:jtag_pulse(1); jtag_pulse(1); jtag_pulse(1); jtag_pulse(0); break;
	}
}

//移位完成后进入 ENDIR/ENDDR 指定的暂停态（默认 IDLE）
static void tap_end(u8 pause)
{
	jtag_pulse(1);                  //Exit1
	jtag_pulse(1);                  //Update
	if(pause) jtag_pulse(0);        //回到 IDLE
	else      jtag_pulse(1);        //停在 PAUSE
}
#endif /* JTAG_NO_SVF */

void JTAG_TapReset(void) { JTAG_Init(); tap_reset(); }

u8 JTAG_ReadID(u32 *ids, u8 max, u8 *count)
{
	u8 n = 0;
	u32 v;
	u8 ir;

	if(max == 0 || ids == 0) return 1;
	JTAG_Init();
	delay_ms(2);

	/* 用已验证的写法直接驱动。
	 * JTAG_SvfBegin() 内部 = JTAG_Init() + tap_reset()，和 AL-Link 一致。 */
	tap_reset();

	/* 加载 IDCODE 指令 0x06，借用 SVF 那套已验证的 SIR 实现 */
	ir = 0x06;
	{
		u8 b;
		/* Select-DR -> Select-IR -> Capture-IR -> Shift-IR */
		jtag_clock(1, 1, 0);
		jtag_clock(1, 1, 0);
		jtag_clock(0, 1, 0);
		jtag_clock(0, 1, 0);
		for(b = 0; b < 8; b++)
			jtag_clock((b == 7) ? 1u : 0u, (u8)((ir >> b) & 1u), 0);
		jtag_clock(1, 1, 0);   /* Update-IR */
		jtag_clock(0, 1, 0);   /* IDLE */
	}

	/* Select-DR -> Capture-DR -> Shift-DR */
	jtag_clock(1, 1, 0);
	jtag_clock(0, 1, 0);
	jtag_clock(0, 1, 0);

	while(n < max)
	{
		u8 b;
		v = 0;
		for(b = 0; b < 32; b++)
		{
			u8 tdo = 0;
			jtag_clock((b == 31) ? 1u : 0u, 0, &tdo);
			v |= ((u32)tdo) << b;
		}
		ids[n++] = v;

		if(n < max)
		{
			/* 链上还有下一个器件：Update-DR -> IDLE -> Select-DR -> Capture-DR -> Shift-DR */
			jtag_clock(1, 1, 0);
			jtag_clock(0, 1, 0);
			jtag_clock(1, 1, 0);
			jtag_clock(0, 1, 0);
			jtag_clock(0, 1, 0);
		}
	}

	jtag_clock(1, 1, 0);   /* Exit1-DR -> Update-DR */
	jtag_clock(0, 1, 0);   /* IDLE */

	*count = n;
	return 0;
}


#ifndef JTAG_NO_SVF

//----------------- 精简 SVF 执行器 -----------------

static u8 hexval(char c)
{
	if(c >= '0' && c <= '9') return (u8)(c - '0');
	if(c >= 'a' && c <= 'f') return (u8)(c - 'a' + 10);
	if(c >= 'A' && c <= 'F') return (u8)(c - 'A' + 10);
	return 0;
}

//取 n 位向量中第 i 个移出的位（i=0 为最先移出，即向量的最高位）
//向量串长度不足 n 位时（SVF 文件损坏或手写），高位补 0，不得越界读取
static u8 vec_bit(const char *s, u16 n, u16 i)
{
	u16 total, pos, idx;
	u8 d;
	if(!s) return 0;
	total = (u16)strlen(s) * 4;
	if(i >= n) return 0;
	pos = (u16)(n - 1 - i);
	if(pos >= total) return 0;              /* 向量串不够长，缺的位按 0 处理 */
	idx = (u16)(total - 1 - pos);
	d = hexval(s[idx / 4]);
	return (u8)((d >> (3 - (idx % 4))) & 1);
}

static u16 shift_vec(u16 n, const char *tdi, const char *tdo, const char *mask)
{
	u16 i, err = 0;
	u8 bit;
	for(i=0; i<n; i++)
	{
		jtag_clock(0, tdi ? vec_bit(tdi, n, i) : 0, &bit);
		if(tdo && mask && vec_bit(mask, n, i))
		{
			if(bit != vec_bit(tdo, n, i)) err++;
		}
	}
	return err;
}

static u8 parse_state(const char *name)
{
	if(!strcmp(name, "IDLE")) return 0;
	if(!strcmp(name, "DRSHIFT")) return 1;
	if(!strcmp(name, "IRSHIFT")) return 2;
	if(!strcmp(name, "DRPAUSE")) return 3;
	if(!strcmp(name, "IRPAUSE")) return 4;
	if(!strcmp(name, "RESET")) return 5;
	return 9;
}

static void get_vec(char *tok, char *out, u16 outsz)
{
	//tok 形如 TDI(000110)，取出括号内容
	char *p1 = strchr(tok, '(');
	char *p2 = strchr(tok, ')');
	u16 n = 0;
	out[0] = 0;
	if(!p1 || !p2 || p2 <= p1) return;
	p1++;
	while(p1 < p2 && n < outsz-1) out[n++] = *p1++;
	out[n] = 0;
}

void JTAG_SvfBegin(void)
{
	JTAG_Init();
	tap_reset();
}

void JTAG_SvfEnd(void)
{
	tap_reset();
}

//返回错误位数（TDO 比较失败），0 表示成功
u8 JTAG_SvfLine(char *line)
{
	char work[512];
	char *tok, *save;
	u16 n = 0;
	const char *tdi = 0, *tdo = 0, *mask = 0, *smask = 0;
	static char tdi_buf[256], tdo_buf[256], mask_buf[256], smask_buf[256];
	u8 err = 0;
	int cmd = 0;    //1=SIR 2=SDR

	//去注释
	{
		char *c1 = strchr(line, '!');
		char *c2 = strstr(line, "//");
		if(c1) *c1 = 0;
		if(c2) *c2 = 0;
	}
	strncpy(work, line, sizeof(work)-1);
	work[sizeof(work)-1] = 0;

	tok = strtok_r(work, " \t\r\n;", &save);
	if(!tok) return 0;

	if(!strcmp(tok, "STATE"))
	{
		tok = strtok_r(0, " \t\r\n;", &save);
		if(tok)
		{
			u8 st = parse_state(tok);
			if(st == 5) tap_reset();
			else if(st <= 4) tap_goto(st);
		}
		return 0;
	}
	if(!strcmp(tok, "ENDIR"))
	{
		tok = strtok_r(0, " \t\r\n;", &save);
		if(tok) s_endir = (strcmp(tok, "IRPAUSE") == 0) ? 0 : 1;
		return 0;
	}
	if(!strcmp(tok, "ENDDR"))
	{
		tok = strtok_r(0, " \t\r\n;", &save);
		if(tok) s_enddr = (strcmp(tok, "DRPAUSE") == 0) ? 0 : 1;
		return 0;
	}
	if(!strcmp(tok, "RUNTEST"))
	{
		/* SVF 里的 "RUNTEST 50000 TCK" 意思是"在 Run-Test/Idle 打 5 万个时钟"，
		 * 不是"等 50000 毫秒"。原来的 delay_ms(50000) 会让一行卡 50 秒。
		 * 正确做法：TMS 保持 0，真打 n 个 TCK。
		 * 单位可能是 TCK / SCK（打时钟）或 MS / US / S（真延时）。 */
		u32 cnt = 0;
		char *unit;
		tok = strtok_r(0, " \t\r\n;", &save);
		if(tok) cnt = (u32)atoi(tok);
		unit = strtok_r(0, " \t\r\n;", &save);   /* TCK / MS / US / S */
		if(cnt == 0) cnt = 1;

		if(unit && (unit[0] == 'M' || unit[0] == 'm') &&
		           (unit[1] == 'S' || unit[1] == 's'))
		{
			delay_ms((u16)(cnt > 60000u ? 60000u : cnt));   /* 毫秒延时 */
		}
		else if(unit && (unit[0] == 'U' || unit[0] == 'u'))
		{
			u32 i; for(i = 0; i < cnt && i < 100000u; i++) delay_us(1);
		}
		else
		{
			/* 默认按时钟数（TCK / SCK / 无单位） */
			while(cnt--) jtag_clock(0, 1, 0);
		}
		return 0;
	}
	if(!strcmp(tok, "FREQUENCY") || !strcmp(tok, "TRST") || !strcmp(tok, "HDR") ||
	   !strcmp(tok, "TDR") || !strcmp(tok, "HIR") || !strcmp(tok, "TIR"))
	{
		return 0;
	}

	if(!strcmp(tok, "SIR")) cmd = 1;
	else if(!strcmp(tok, "SDR")) cmd = 2;
	else return 0;

	tok = strtok_r(0, " \t\r\n;", &save);
	if(!tok) return 0;
	n = (u16)atoi(tok);

	while((tok = strtok_r(0, " \t\r\n;", &save)) != 0)
	{
		/* 兼容两种写法：TDI(0000) 和 TDI (0000)。
		 * TD 生成的 SVF 用后者，分词后 "TDI" 和 "(0000)" 是两个 token。 */
		char *val = 0;
		if(!strncmp(tok, "TDI(", 4))       { get_vec(tok, tdi_buf, sizeof(tdi_buf));  tdi = tdi_buf; continue; }
		if(!strncmp(tok, "TDO(", 4))       { get_vec(tok, tdo_buf, sizeof(tdo_buf));  tdo = tdo_buf; continue; }
		if(!strncmp(tok, "MASK(", 5))      { get_vec(tok, mask_buf, sizeof(mask_buf)); mask = mask_buf; continue; }
		if(!strncmp(tok, "SMASK(", 6))     { get_vec(tok, smask_buf, sizeof(smask_buf)); smask = smask_buf; continue; }

		if(!strcmp(tok, "TDI") || !strcmp(tok, "TDO") ||
		   !strcmp(tok, "MASK") || !strcmp(tok, "SMASK"))
		{
			val = strtok_r(0, " \t\r\n;", &save);   /* 下一个 token 形如 (0000) */
			if(!val) break;
			if(tok[0] == 'T' && tok[1] == 'D' && tok[2] == 'I')
				{ get_vec(val, tdi_buf, sizeof(tdi_buf)); tdi = tdi_buf; }
			else if(tok[0] == 'T' && tok[1] == 'D' && tok[2] == 'O')
				{ get_vec(val, tdo_buf, sizeof(tdo_buf)); tdo = tdo_buf; }
			else if(tok[1] == 'A')   /* MASK */
				{ get_vec(val, mask_buf, sizeof(mask_buf)); mask = mask_buf; }
			else                     /* SMASK */
				{ get_vec(val, smask_buf, sizeof(smask_buf)); smask = smask_buf; }
		}
	}

	if(n == 0) return 0;

	if(cmd == 1)
	{
		tap_goto(2);
		err = (u8)shift_vec(n, tdi, tdo, mask ? mask : smask);
		tap_end(s_endir);
	}
	else
	{
		tap_goto(1);
		err = (u8)shift_vec(n, tdi, tdo, mask ? mask : smask);
		tap_end(s_enddr);
	}
	return err;
}

#endif /* JTAG_NO_SVF */
