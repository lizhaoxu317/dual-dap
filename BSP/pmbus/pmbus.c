/*
 * PMBus / I2C 软件主机
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "pmbus.h"
#include "delay.h"

//PMBus/I2C 软件主机
//PB7 = SDA, PB6 = SCL, 开漏输出, 外部 4.7K 上拉, 100kHz 左右
//总线与 24C02(0x50) 共用, 总线上不要挂 5V 器件

#define I2C_DELAY()  delay_us(3)

static void sda_hi(void){ PM_SDA_OUT = 1; }
static void sda_lo(void){ PM_SDA_OUT = 0; }
static void scl_hi(void){ PM_SCL_OUT = 1; }
static void scl_lo(void){ PM_SCL_OUT = 0; }

//初始化：PB6(SCL)/PB7(SDA) 推挽输出先置高，再切成开漏输出
void PM_Init(void)
{
	RCC->APB2ENR |= 1<<3;              //GPIOB 时钟
	//先输出高电平再切开漏，避免总线出现低脉冲
	GPIOB->BSRR = (1<<6) | (1<<7);
	GPIOB->CRL &= ~(((u32)0xF<<24) | ((u32)0xF<<28));   //PB6: bit27:24, PB7: bit31:28
	GPIOB->CRL |=  (((u32)0x1<<24) | ((u32)0x1<<28));   //先设为通用输出(推挽) 10MHz
	PM_SDA_OUT = 1;
	PM_SCL_OUT = 1;
	GPIOB->CRL &= ~(((u32)0xF<<24) | ((u32)0xF<<28));
	GPIOB->CRL |=  (((u32)0x6<<24) | ((u32)0x6<<28));   //开漏输出 50MHz
	PM_SDA_OUT = 1;
	PM_SCL_OUT = 1;
	delay_us(10);
}

u8 PM_BusIdle(void)
{
	//开漏总线拉高后必须能被外部上拉拉成高电平；读实际引脚电平，不是输出寄存器
	return (PM_SDA_IN && PM_SCL_IN) ? 1 : 0;
}

static void i2c_start(void)
{
	sda_hi(); I2C_DELAY();
	scl_hi(); I2C_DELAY();
	sda_lo(); I2C_DELAY();
	scl_lo(); I2C_DELAY();
}

static void i2c_stop(void)
{
	sda_lo(); I2C_DELAY();
	scl_hi(); I2C_DELAY();
	sda_hi(); I2C_DELAY();
}

//返回 0:收到 ACK, 1:NACK
static u8 i2c_write_byte(u8 dat)
{
	u8 i, ack;
	for(i=0;i<8;i++)
	{
		if(dat & 0x80) sda_hi(); else sda_lo();
		dat <<= 1;
		I2C_DELAY();
		scl_hi(); I2C_DELAY();
		scl_lo(); I2C_DELAY();
	}
	sda_hi(); I2C_DELAY();          //释放 SDA 等 ACK
	scl_hi(); I2C_DELAY();
	ack = PM_SDA_IN;                 //0 = ACK
	scl_lo(); I2C_DELAY();
	return ack ? 1 : 0;
}

//ack=0: 读完后给 ACK; ack=1: 给 NACK
static u8 i2c_read_byte(u8 nack)
{
	u8 i, dat = 0;
	sda_hi(); I2C_DELAY();
	for(i=0;i<8;i++)
	{
		dat <<= 1;
		scl_hi(); I2C_DELAY();
		if(PM_SDA_IN) dat |= 1;
		scl_lo(); I2C_DELAY();
	}
	if(nack) sda_hi(); else sda_lo();
	I2C_DELAY();
	scl_hi(); I2C_DELAY();
	scl_lo(); I2C_DELAY();
	sda_hi();
	return dat;
}

//总线恢复：SDA 被从机拉死时补 9 个时钟
static void i2c_bus_recover(void)
{
	u8 i;
	sda_hi();
	for(i=0;i<9;i++)
	{
		scl_lo(); I2C_DELAY();
		scl_hi(); I2C_DELAY();
	}
	i2c_stop();
}

u8 PM_Probe(u8 addr7)
{
	u8 ack;
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	ack = i2c_write_byte((u8)(addr7<<1));
	i2c_stop();
	return ack ? 0 : 1;             //1 = 器件应答
}

u8 PM_Scan(u8 *list, u8 max)
{
	u8 addr, n = 0;

	//先做上拉自检：两条线都要能被读取为高，否则说明没有外部上拉或不在此板上
	sda_hi(); scl_hi();
	I2C_DELAY();
	if(!PM_BusIdle()) return 0xFF;

	for(addr=0x03; addr<=0x77; addr++)
	{
		if(PM_Probe(addr))
		{
			if(n < max) list[n] = addr;
			n++;
		}
	}
	//应答数量超过缓冲上限，正常总线不可能出现，说明 SDA 被拉死或上拉异常
	return (n > max) ? 0xFE : n;
}

u8 PM_ReadByte(u8 addr7, u8 cmd, u8 *dat)
{
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	if(i2c_write_byte((u8)(addr7<<1))) { i2c_stop(); return 1; }
	if(i2c_write_byte(cmd))             { i2c_stop(); return 1; }
	i2c_start();
	if(i2c_write_byte((u8)((addr7<<1)|1))) { i2c_stop(); return 1; }
	*dat = i2c_read_byte(1);
	i2c_stop();
	return 0;
}

u8 PM_ReadWord(u8 addr7, u8 cmd, u16 *dat)
{
	u8 lo, hi;
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	if(i2c_write_byte((u8)(addr7<<1))) { i2c_stop(); return 1; }
	if(i2c_write_byte(cmd))             { i2c_stop(); return 1; }
	i2c_start();
	if(i2c_write_byte((u8)((addr7<<1)|1))) { i2c_stop(); return 1; }
	lo = i2c_read_byte(0);
	hi = i2c_read_byte(1);
	i2c_stop();
	*dat = ((u16)hi<<8) | lo;
	return 0;
}

u8 PM_WriteByte(u8 addr7, u8 cmd, u8 dat)
{
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	if(i2c_write_byte((u8)(addr7<<1))) { i2c_stop(); return 1; }
	if(i2c_write_byte(cmd))             { i2c_stop(); return 1; }
	if(i2c_write_byte(dat))             { i2c_stop(); return 1; }
	i2c_stop();
	return 0;
}

u8 PM_WriteWord(u8 addr7, u8 cmd, u16 dat)
{
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	if(i2c_write_byte((u8)(addr7<<1))) { i2c_stop(); return 1; }
	if(i2c_write_byte(cmd))             { i2c_stop(); return 1; }
	if(i2c_write_byte((u8)(dat & 0xFF))){ i2c_stop(); return 1; }
	if(i2c_write_byte((u8)(dat >> 8)))  { i2c_stop(); return 1; }
	i2c_stop();
	return 0;
}

//块读：先读长度字节，再读数据；返回实际读取的字节数
u8 PM_ReadBlock(u8 addr7, u8 cmd, u8 *buf, u8 max)
{
	u8 n, i;
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	if(i2c_write_byte((u8)(addr7<<1))) { i2c_stop(); buf[0]=0; return 0; }
	if(i2c_write_byte(cmd))             { i2c_stop(); buf[0]=0; return 0; }
	i2c_start();
	if(i2c_write_byte((u8)((addr7<<1)|1))) { i2c_stop(); buf[0]=0; return 0; }
	n = i2c_read_byte(0);
	if(n > max) n = max;
	for(i=0; i<n; i++)
		buf[i] = i2c_read_byte((i == (u8)(n-1)) ? 1 : 0);
	i2c_stop();
	buf[n] = 0;
	return n;
}

//只发送命令（无数据字节），用于 STORE_USER_ALL / RESTORE_USER_ALL / CLEAR_FAULTS
u8 PM_SendByte(u8 addr7, u8 cmd)
{
	if(!PM_BusIdle()) i2c_bus_recover();
	i2c_start();
	if(i2c_write_byte((u8)(addr7<<1))) { i2c_stop(); return 1; }
	if(i2c_write_byte(cmd))             { i2c_stop(); return 1; }
	i2c_stop();
	return 0;
}

