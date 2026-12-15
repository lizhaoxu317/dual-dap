/*
 * CRC / ADC 工具接口
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __UTIL_H__
#define __UTIL_H__

#ifndef NO_CRC
u32 hw_crc32(const void *buf, u32 len);
#endif
u16 adc_read(u8 ch);

#endif
