/*
 * USB 描述符（DAP / AL-Link / CH341）
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * SPDX-License-Identifier: MIT
 */
#include "usb_lib.h"
#include "usb_desc.h"

/* CMSIS-DAP 设备描述符：VID 0xC251 / PID 0xF001（Keil CMSIS-DAP 通用 ID） */
const uint8_t Dap_DeviceDescriptor[Dap_SIZ_DEVICE_DESC] =
{
    0x12,                       /* bLength */
    USB_DEVICE_DESCRIPTOR_TYPE, /* bDescriptorType */
    0x00, 0x02,                 /* bcdUSB 2.00 */
    0x00,                       /* bDeviceClass (由接口描述) */
    0x00,                       /* bDeviceSubClass */
    0x00,                       /* bDeviceProtocol */
    0x40,                       /* bMaxPacketSize 64 */
    0x51, 0xC2,                 /* idVendor  0xC251 */
    0x01, 0xF0,                 /* idProduct 0xF001 */
    0x00, 0x01,                 /* bcdDevice 1.00 */
    1,                          /* iManufacturer */
    2,                          /* iProduct */
    3,                          /* iSerialNumber */
    0x01                        /* bNumConfigurations */
};

const uint8_t Dap_ConfigDescriptor[Dap_SIZ_CONFIG_DESC] =
{
    /* Configuration */
    0x09, USB_CONFIGURATION_DESCRIPTOR_TYPE, Dap_SIZ_CONFIG_DESC, 0x00,
#ifdef ENABLE_MSC
    0x04,                       /* bNumInterfaces: HID + CDC 通信 + CDC 数据 + MSC */
#else
    0x03,                       /* bNumInterfaces: HID + CDC 通信 + CDC 数据 */
#endif
    0x01,                       /* bConfigurationValue */
    0x00,                       /* iConfiguration */
    0x80,                       /* bmAttributes: bus powered */
    0x32,                       /* MaxPower 100mA */

    /* Interface 0 (HID) */
    0x09, USB_INTERFACE_DESCRIPTOR_TYPE,
    0x00,                       /* bInterfaceNumber */
    0x00,                       /* bAlternateSetting */
    0x02,                       /* bNumEndpoints */
    0x03,                       /* bInterfaceClass: HID */
    0x00,                       /* bInterfaceSubClass */
    0x00,                       /* bInterfaceProtocol */
    0x00,                       /* iInterface */

    /* HID */
    0x09, HID_DESCRIPTOR_TYPE,
    0x11, 0x01,                 /* bcdHID 1.11 */
    0x00,                       /* bCountryCode */
    0x01,                       /* bNumDescriptors */
    0x22,                       /* Report descriptor */
    Dap_SIZ_REPORT_DESC, 0x00,

    /* EP1 IN：命令响应 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x81, 0x03, 0x40, 0x00, 0x01,

    /* EP2 OUT：命令下发 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x02, 0x03, 0x40, 0x00, 0x01,

    /* IAD：把接口 1/2 关联成一个 CDC 功能（复合设备必须） */
    0x08, 0x0B, 0x01, 0x02, 0x02, 0x02, 0x01, 0x00,

    /* Interface 1 (CDC 通信接口) */
    0x09, USB_INTERFACE_DESCRIPTOR_TYPE,
    0x01, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,
    /* Header Functional */
    0x05, 0x24, 0x00, 0x10, 0x01,
    /* Call Management */
    0x05, 0x24, 0x01, 0x00, 0x01,
    /* ACM */
    0x04, 0x24, 0x02, 0x02,
    /* Union */
    0x05, 0x24, 0x06, 0x01, 0x02,
    /* EP5 IN：通知 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x85, 0x03, 0x10, 0x00, 0x10,

    /* Interface 2 (CDC 数据接口) */
    0x09, USB_INTERFACE_DESCRIPTOR_TYPE,
    0x02, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,
    /* EP3 IN：数据发送 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x83, 0x02, 0x20, 0x00, 0x01,
    /* EP4 OUT：数据接收 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x04, 0x02, 0x20, 0x00, 0x01
#ifdef ENABLE_MSC
    ,
    /* Interface 3 (MSC U 盘：SPI Flash) */
    0x09, USB_INTERFACE_DESCRIPTOR_TYPE,
    0x03,                       /* bInterfaceNumber */
    0x00,                       /* bAlternateSetting */
    0x02,                       /* bNumEndpoints */
    0x08,                       /* bInterfaceClass: Mass Storage */
    0x06,                       /* bInterfaceSubClass: SCSI transparent */
    0x50,                       /* bInterfaceProtocol: Bulk-Only */
    0x00,                       /* iInterface */

    /* EP6 IN：Bulk 16 字节 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x86, 0x02, 0x10, 0x00, 0x00,
    /* EP7 OUT：Bulk 16 字节 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE,
    0x07, 0x02, 0x10, 0x00, 0x00
#endif
};

/* Vendor Defined Usage Page，64 字节输入/输出报告 */
const uint8_t Dap_ReportDescriptor[Dap_SIZ_REPORT_DESC] =
{
    0x06, 0x00, 0xFF,
    0x09, 0x01,
    0xA1, 0x01,
    0x15, 0x00,
    0x26, 0xFF, 0x00,
    0x75, 0x08,
    0x95, 0x40,
    0x09, 0x01,
    0x81, 0x02,
    0x95, 0x40,
    0x09, 0x01,
    0x91, 0x02,
    0xC0
};

const uint8_t Dap_StringLangID[Dap_SIZ_STRING_LANGID] =
{
    Dap_SIZ_STRING_LANGID, USB_STRING_DESCRIPTOR_TYPE, 0x09, 0x04
};

const uint8_t Dap_StringVendor[Dap_SIZ_STRING_VENDOR] =
{
    Dap_SIZ_STRING_VENDOR, USB_STRING_DESCRIPTOR_TYPE,
    'X', 0, 'U', 0
};

const uint8_t Dap_StringProduct[Dap_SIZ_STRING_PRODUCT] =
{
    Dap_SIZ_STRING_PRODUCT, USB_STRING_DESCRIPTOR_TYPE,
    'C', 0, 'M', 0, 'S', 0, 'I', 0, 'S', 0, '-', 0, 'D', 0, 'A', 0, 'P', 0
};

uint8_t Dap_StringSerial[Dap_SIZ_STRING_SERIAL] =
{
    Dap_SIZ_STRING_SERIAL, USB_STRING_DESCRIPTOR_TYPE,
    'D', 0, 'A', 0, 'P', 0, '0', 0, '0', 0, '0', 0
};

/*==============================================================================
 * AL-Link 身份：VID/PID 与字符串沿用 AL-Link 下载器的既有约定，保证上位机
 *   （安路 TD、openFPGALoader anlogicCable）能识别并绑定 WinUSB。
 *   设备 336C:1002，单接口 class 0xFF，3 个 bulk 端点
 *   EP 0x82 IN / EP 0x06 OUT / EP 0x07 OUT
 *   附 MS OS 1.0（WCID）描述符，让 Windows 自动绑定 WinUSB，上位机才能直接打开
 *
 *   说明：厂商/产品字符串（"Anlogic" / "USB-JTAG-Cable"）是主机侧识别电缆
 *   所需的互操作标识，本项目与安路科技无隶属关系，未获其授权或背书。
 *============================================================================*/
const uint8_t Alink_DeviceDescriptor[Alink_SIZ_DEVICE_DESC] =
{
    0x12,                       /* bLength */
    USB_DEVICE_DESCRIPTOR_TYPE,
    0x00, 0x02,                 /* bcdUSB 2.00 */
    0x00,                       /* bDeviceClass（由接口描述） */
    0x00, 0x00,                 /* SubClass / Protocol */
    0x40,                       /* bMaxPacketSize0 = 64 */
    0x6C, 0x33,                 /* idVendor  0x336C */
    0x02, 0x10,                 /* idProduct 0x1002 */
    0x00, 0x01,                 /* bcdDevice 1.00 */
    1, 2, 3,                    /* iManufacturer / iProduct / iSerial */
    0x01                        /* bNumConfigurations */
};

const uint8_t Alink_ConfigDescriptor[Alink_SIZ_CONFIG_DESC] =
{
    /* Configuration：布局固定，上位机按此结构解析 */
    0x09, USB_CONFIGURATION_DESCRIPTOR_TYPE, Alink_SIZ_CONFIG_DESC, 0x00,
    0x01,                       /* bNumInterfaces */
    0x01,                       /* bConfigurationValue */
    0x00,                       /* iConfiguration */
    0x80,                       /* bmAttributes: bus powered */
    0x32,                       /* MaxPower 100mA */

    /* Interface 0：厂商自定义，3 个端点 */
    0x09, USB_INTERFACE_DESCRIPTOR_TYPE,
    0x00, 0x00, 0x03, 0xFF, 0x00, 0x00, 0x00,

    /* EP 0x82 IN  bulk 64 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE, 0x82, 0x02, 0x40, 0x00, 0x01,
    /* EP 0x06 OUT bulk 64 */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE, 0x06, 0x02, 0x40, 0x00, 0x01,
    /* EP 0x07 OUT bulk 64（F103 只有 EP0~EP7，命令端点用 EP7） */
    0x07, USB_ENDPOINT_DESCRIPTOR_TYPE, 0x07, 0x02, 0x40, 0x00, 0x01
};

const uint8_t Alink_StringLangID[Alink_SIZ_STRING_LANGID] =
{
    Alink_SIZ_STRING_LANGID, USB_STRING_DESCRIPTOR_TYPE, 0x09, 0x04
};

const uint8_t Alink_StringVendor[Alink_SIZ_STRING_VENDOR] =
{
    Alink_SIZ_STRING_VENDOR, USB_STRING_DESCRIPTOR_TYPE,
    'A', 0, 'n', 0, 'l', 0, 'o', 0, 'g', 0, 'i', 0, 'c', 0
};

const uint8_t Alink_StringProduct[Alink_SIZ_STRING_PRODUCT] =
{
    Alink_SIZ_STRING_PRODUCT, USB_STRING_DESCRIPTOR_TYPE,
    'U', 0, 'S', 0, 'B', 0, '-', 0, 'J', 0, 'T', 0, 'A', 0,
    'G', 0, '-', 0, 'C', 0, 'a', 0, 'b', 0, 'l', 0, 'e', 0
};

/* 序列号：由芯片唯一 ID 生成 24 个十六进制字符（Alink_BuildSerial 填充） */
uint8_t Alink_StringSerial[Alink_SIZ_STRING_SERIAL] =
{
    Alink_SIZ_STRING_SERIAL, USB_STRING_DESCRIPTOR_TYPE,
    'A', 0, 'L', 0, 'I', 0, 'N', 0, 'K', 0, '0', 0, '0', 0, '0', 0,
    '0', 0, '0', 0, '0', 0, '0', 0, '0', 0, 0, 0
};

/* MS OS 1.0 字符串描述符：索引 0xEE，"MSFT100" + 厂商请求码 0x21 */
const uint8_t Alink_OsStringDescriptor[Alink_SIZ_OS_STRING] =
{
    0x12, USB_STRING_DESCRIPTOR_TYPE,
    'M', 0, 'S', 0, 'F', 0, 'T', 0, '1', 0, '0', 0, '0', 0,
    0x21, 0x00
};

/* MS OS 1.0 兼容 ID 描述符：接口 0 = WINUSB */
const uint8_t Alink_WcidDescriptor[Alink_SIZ_WCID_DESC] =
{
    0x28, 0x00, 0x00, 0x00,             /* dwLength */
    0x00, 0x01,                         /* bcdVersion 1.00 */
    0x04, 0x00,                         /* wIndex = 4（扩展兼容 ID 请求）*/
    0x01,                               /* bCount */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00,                               /* bFirstInterfaceNumber */
    0x01,                               /* reserved */
    'W', 'I', 'N', 'U', 'S', 'B', 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

void Alink_BuildSerial(void)
{
    static const char hex[] = "0123456789ABCDEF";
    uint8_t uid[12];
    uint32_t w;
    uint8_t i;

    w = *(volatile uint32_t*)0x1FFFF7F0;  uid[0]  = (uint8_t)w; uid[1]  = (uint8_t)(w >> 8);
                                          uid[2]  = (uint8_t)(w >> 16); uid[3] = (uint8_t)(w >> 24);
    w = *(volatile uint32_t*)0x1FFFF7EC;  uid[4]  = (uint8_t)w; uid[5]  = (uint8_t)(w >> 8);
                                          uid[6]  = (uint8_t)(w >> 16); uid[7] = (uint8_t)(w >> 24);
    w = *(volatile uint32_t*)0x1FFFF7E8;  uid[8]  = (uint8_t)w; uid[9]  = (uint8_t)(w >> 8);
                                          uid[10] = (uint8_t)(w >> 16); uid[11] = (uint8_t)(w >> 24);

    for(i = 0; i < 12; i++)
    {
        Alink_StringSerial[2 + i*4 + 0] = hex[uid[i] >> 4];
        Alink_StringSerial[2 + i*4 + 2] = hex[uid[i] & 0x0F];
    }
}

