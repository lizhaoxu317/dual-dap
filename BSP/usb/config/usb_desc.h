/*
 * USB 描述符（DAP / AL-Link / CH341）
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef __USB_DESC_H
#define __USB_DESC_H

#include "usb_type.h"

#define USB_DEVICE_DESCRIPTOR_TYPE              0x01
#define USB_CONFIGURATION_DESCRIPTOR_TYPE       0x02
#define USB_STRING_DESCRIPTOR_TYPE              0x03
#define USB_INTERFACE_DESCRIPTOR_TYPE           0x04
#define USB_ENDPOINT_DESCRIPTOR_TYPE            0x05
#define HID_DESCRIPTOR_TYPE                     0x21

#define STANDARD_ENDPOINT_DESC_SIZE             0x09

/* 描述符长度宏（CMSIS-DAP HID + CDC 虚拟串口 + MSC U 盘） */
#define Dap_SIZ_DEVICE_DESC        18
#ifdef ENABLE_MSC
#define Dap_SIZ_CONFIG_DESC        130         /* 开启 U 盘：HID + CDC + MSC */
#else
#define Dap_SIZ_CONFIG_DESC        107         /* HID + CDC 通信 + CDC 数据 */
#endif
#define Dap_SIZ_REPORT_DESC        27
#define Dap_SIZ_HID_DESC           0x09
#define Dap_OFF_HID_DESC           0x12        /* config(9)+interface(9) */
#define Dap_SIZ_STRING_LANGID      4
#define Dap_SIZ_STRING_VENDOR      6          /* "XU" */
#define Dap_SIZ_STRING_PRODUCT     20         /* "CMSIS-DAP"：主机靠这个串识别探针 */
#define Dap_SIZ_STRING_SERIAL      26

extern const uint8_t Dap_DeviceDescriptor[Dap_SIZ_DEVICE_DESC];
extern const uint8_t Dap_ConfigDescriptor[Dap_SIZ_CONFIG_DESC];
extern const uint8_t Dap_ReportDescriptor[Dap_SIZ_REPORT_DESC];
extern const uint8_t Dap_StringLangID[Dap_SIZ_STRING_LANGID];
extern const uint8_t Dap_StringVendor[Dap_SIZ_STRING_VENDOR];
extern const uint8_t Dap_StringProduct[Dap_SIZ_STRING_PRODUCT];
extern uint8_t Dap_StringSerial[Dap_SIZ_STRING_SERIAL];

/* ---------------- AL-Link 身份（VID 0x336C / PID 0x1002） ---------------- */
#define Alink_SIZ_DEVICE_DESC      18
#define Alink_SIZ_CONFIG_DESC      39      /* 9 + 9 + 3*7（布局固定） */
#define Alink_SIZ_STRING_LANGID    4
#define Alink_SIZ_STRING_VENDOR    16      /* "Anlogic" */
#define Alink_SIZ_STRING_PRODUCT   30      /* "USB-JTAG-Cable" */
#define Alink_SIZ_STRING_SERIAL    50      /* 24 个十六进制字符 */
#define Alink_SIZ_OS_STRING        0x12    /* MS OS 1.0 字符串 "MSFT100"+0x21 */
#define Alink_SIZ_WCID_DESC        0x28    /* 兼容 ID 描述符（WINUSB）*/

extern const uint8_t Alink_DeviceDescriptor[Alink_SIZ_DEVICE_DESC];
extern const uint8_t Alink_ConfigDescriptor[Alink_SIZ_CONFIG_DESC];
extern const uint8_t Alink_StringLangID[Alink_SIZ_STRING_LANGID];
extern const uint8_t Alink_StringVendor[Alink_SIZ_STRING_VENDOR];
extern const uint8_t Alink_StringProduct[Alink_SIZ_STRING_PRODUCT];
extern uint8_t Alink_StringSerial[Alink_SIZ_STRING_SERIAL];
extern const uint8_t Alink_OsStringDescriptor[Alink_SIZ_OS_STRING];
extern const uint8_t Alink_WcidDescriptor[Alink_SIZ_WCID_DESC];

/* 用芯片唯一 ID 生成 24 字符序列号（写入 Alink_StringSerial） */
void Alink_BuildSerial(void);

#endif
