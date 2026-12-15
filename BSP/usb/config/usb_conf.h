/**
  ******************************************************************************
  * @file    usb_conf.h
  * @author  MCD Application Team
  * @version V4.0.0
  * @date    21-January-2013
  * @brief   Dap Mouse demo configuration file
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; COPYRIGHT 2013 STMicroelectronics</center></h2>
  *
  * Licensed under MCD-ST Liberty SW License Agreement V2, (the "License");
  * You may not use this file except in compliance with the License.
  * You may obtain a copy of the License at:
  *
  *        http://www.st.com/software_license_agreement_liberty_v2
  *
  * Unless required by applicable law or agreed to in writing, software 
  * distributed under the License is distributed on an "AS IS" BASIS, 
  * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  * See the License for the specific language governing permissions and
  * limitations under the License.
  *
  ******************************************************************************
  */


/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __USB_CONF_H
#define __USB_CONF_H

/* Includes ------------------------------------------------------------------*/
/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/* Exported macro ------------------------------------------------------------*/
/* Exported functions ------------------------------------------------------- */
/* External variables --------------------------------------------------------*/
/*-------------------------------------------------------------*/
/* EP_NUM */
/* defines how many endpoints are used by the device */
/*-------------------------------------------------------------*/
#define EP_NUM     (8)

/*-------------------------------------------------------------*/
/* --------------   Buffer Description Table  -----------------*/
/*-------------------------------------------------------------*/
/* 本库 PMA 表项布局：每个端点占 8 个单位（1 单位 = 2 字节 = CPU 地址 4 字节）
 * EP0..EP7 共 8 个端点 -> 0x00..0x3F（64 字节）
 * 缓冲区（单位）：
 *   0x48 EP0 RX 64B          0x68 EP0 TX 64B
 *   0x88 EP1 TX(DAP) / EP2 TX(ALink) 64B
 *   0xA8 EP2 RX(DAP) / EP6 RX(ALink) 64B
 *   0xC8 EP4 RX(CDC 32B) / EP7 RX(ALink 命令 64B)
 *   0xD8 EP3 TX(CDC) 32B     0xE8 EP5 TX(CDC 通知) 16B
 *   0xF0 EP6 TX(MSC U 盘) 16B  0xF8 EP7 RX(MSC U 盘) 16B
 * 合计正好 0x100 单位 = 512 字节
 */
#define BTABLE_ADDRESS      (0x00)

/* EP0  */
#define ENDP0_RXADDR        (0x48)
#define ENDP0_TXADDR        (0x68)

/* EP1  */
#define ENDP1_TXADDR        (0x88)
/* EP2  */
#define ENDP2_RXADDR        (0xA8)
#define ENDP2_TXADDR        (0x88)
/* EP6 / EP7（AL-Link）：EP7 是命令端点，用独立缓冲，不与 MSC 的 EP7 冲突 */
#define ENDP6_RXADDR        (0xA8)
#define ENDP7_CMD_RXADDR    (0xC8)
/* EP3/EP4/EP5：CDC 虚拟串口（EP4 与 AL-Link 的 EP7 命令缓冲共用地址） */
#define ENDP3_TXADDR        (0xD8)
#define ENDP4_RXADDR        (0xC8)
#define ENDP5_TXADDR        (0xE8)

/* EP6 IN / EP7 OUT：USB 大容量存储（仅 DAP 身份，16 字节端点省 PMA） */
#define ENDP6_TXADDR        (0xF0)
#define ENDP7_RXADDR        (0xF8)


/*-------------------------------------------------------------*/
/* -------------------   ISTR events  -------------------------*/
/*-------------------------------------------------------------*/
/* IMR_MSK */
/* mask defining which events has to be handled */
/* by the device application software */
#define IMR_MSK (CNTR_CTRM  | CNTR_WKUPM | CNTR_SUSPM | CNTR_ERRM  | CNTR_SOFM \
                 | CNTR_ESOFM | CNTR_RESETM )

/* CTR service routines */
/* associated to defined endpoints */
/* EP1_IN / EP2_OUT / EP2_IN / EP6_OUT / EP7_OUT 回调在 usb_endp.c 中实现 */
#define  EP2_IN_Callback   ALINK_EP2_IN_Callback
#define  EP3_IN_Callback   CDC_DataIn
#define  EP4_IN_Callback   NOP_Process
#define  EP5_IN_Callback   CDC_CmdIn
#ifdef ENABLE_MSC
#define  EP6_IN_Callback   MSC_EP6_IN_Callback
#else
#define  EP6_IN_Callback   NOP_Process
#endif
#define  EP7_IN_Callback   NOP_Process
#define  EP8_IN_Callback   NOP_Process

#define  EP1_OUT_Callback   NOP_Process
#define  EP3_OUT_Callback   NOP_Process
#define  EP4_OUT_Callback   CDC_DataOut
#define  EP5_OUT_Callback   NOP_Process
#define  EP6_OUT_Callback   ALINK_EP6_OUT_Callback
/* EP7 在 DAP 身份（U 盘 MSC）与 AL-Link 身份（命令端点）之间复用，按当前身份运行时分派 */
#define  EP7_OUT_Callback   USB_EP7_OUT_Dispatch
#define  EP8_OUT_Callback   NOP_Process

void ALINK_EP2_IN_Callback(void);
void ALINK_EP6_OUT_Callback(void);
void ALINK_EP7_OUT_Callback(void);
void USB_EP7_OUT_Dispatch(void);
#ifdef ENABLE_MSC
void MSC_EP6_IN_Callback(void);
void MSC_EP7_OUT_Callback(void);
#endif
void CDC_DataIn(void);
void CDC_DataOut(void);
void CDC_CmdIn(void);

#endif /*__USB_CONF_H*/

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
