/*
 * USB 设备属性与请求处理
 * 基于 STMicroelectronics STM32 USB-FS-Device 库修改
 * 修改部分 Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 *
 * 本文件是 ST 原文件的衍生作品，整体沿用下方 ST 许可（MCD-ST Liberty V2），
 * 不属于本项目 MIT 许可覆盖的范围。
 */
/**
  ******************************************************************************
  * @file    usb_prop.c
  * @author  MCD Application Team
  * @version V4.0.0
  * @date    21-January-2013
  * @brief   All processing related to Dap Mouse Demo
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


/* Includes ------------------------------------------------------------------*/
#include "usb_lib.h"
#include "usb_conf.h"
#include "usb_prop.h"
#include "usb_desc.h"
#include "usb_pwr.h"
#include "hw_config.h"
#include "alink.h"
#include "usb_cdc.h"
#ifdef ENABLE_MSC
#include "msc.h"
#endif

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
uint32_t ProtocolValue;

/* -------------------------------------------------------------------------- */
/*  Structures initializations */
/* -------------------------------------------------------------------------- */

DEVICE Device_Table =
  {
    EP_NUM,
    1
  };

DEVICE_PROP Device_Property =
  {
    Dap_init,
    Dap_Reset,
    Dap_Status_In,
    Dap_Status_Out,
    Dap_Data_Setup,
    Dap_NoData_Setup,
    Dap_Get_Interface_Setting,
    Dap_GetDeviceDescriptor,
    Dap_GetConfigDescriptor,
    Dap_GetStringDescriptor,
    0,
    0x40 /*MAX PACKET SIZE*/
  };
USER_STANDARD_REQUESTS User_Standard_Requests =
  {
    Dap_GetConfiguration,
    Dap_SetConfiguration,
    Dap_GetInterface,
    Dap_SetInterface,
    Dap_GetStatus,
    Dap_ClearFeature,
    Dap_SetEndPointFeature,
    Dap_SetDeviceFeature,
    Dap_SetDeviceAddress
  };

ONE_DESCRIPTOR Device_Descriptor =
  {
    (uint8_t*)Dap_DeviceDescriptor,
    Dap_SIZ_DEVICE_DESC
  };

ONE_DESCRIPTOR Config_Descriptor =
  {
    (uint8_t*)Dap_ConfigDescriptor,
    Dap_SIZ_CONFIG_DESC
  };

ONE_DESCRIPTOR Dap_Report_Descriptor =
  {
    (uint8_t *)Dap_ReportDescriptor,
    Dap_SIZ_REPORT_DESC
  };

ONE_DESCRIPTOR Mouse_Hid_Descriptor =
  {
    (uint8_t*)Dap_ConfigDescriptor + Dap_OFF_HID_DESC,
    Dap_SIZ_HID_DESC
  };

ONE_DESCRIPTOR String_Descriptor[4] =
  {
    {(uint8_t*)Dap_StringLangID, Dap_SIZ_STRING_LANGID},
    {(uint8_t*)Dap_StringVendor, Dap_SIZ_STRING_VENDOR},
    {(uint8_t*)Dap_StringProduct, Dap_SIZ_STRING_PRODUCT},
    {(uint8_t*)Dap_StringSerial, Dap_SIZ_STRING_SERIAL}
  };

/* AL-Link 身份的描述符（模式切换时使用） */
static ONE_DESCRIPTOR Alink_Device_Descriptor =
  {
    (uint8_t*)Alink_DeviceDescriptor,
    Alink_SIZ_DEVICE_DESC
  };

static ONE_DESCRIPTOR Alink_Config_Descriptor =
  {
    (uint8_t*)Alink_ConfigDescriptor,
    Alink_SIZ_CONFIG_DESC
  };

static ONE_DESCRIPTOR Alink_Wcid_Descriptor =
  {
    (uint8_t*)Alink_WcidDescriptor,
    Alink_SIZ_WCID_DESC
  };

static ONE_DESCRIPTOR Alink_OsString_Descriptor =
  {
    (uint8_t*)Alink_OsStringDescriptor,
    Alink_SIZ_OS_STRING
  };

static ONE_DESCRIPTOR Alink_String_Descriptor[4] =
  {
    {(uint8_t*)Alink_StringLangID, Alink_SIZ_STRING_LANGID},
    {(uint8_t*)Alink_StringVendor, Alink_SIZ_STRING_VENDOR},
    {(uint8_t*)Alink_StringProduct, Alink_SIZ_STRING_PRODUCT},
    {(uint8_t*)Alink_StringSerial, Alink_SIZ_STRING_SERIAL}
  };

/* Extern variables ----------------------------------------------------------*/
/* Private function prototypes -----------------------------------------------*/
/* Extern function prototypes ------------------------------------------------*/
/* Private functions ---------------------------------------------------------*/

/*******************************************************************************
* Function Name  : Dap_init.
* Description    : Dap Mouse init routine.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void Dap_init(void)
{

  /* Update the serial number string descriptor with the data from the unique
  ID*/
  Get_SerialNum();
  Alink_BuildSerial();

  pInformation->Current_Configuration = 0;
  /* Connect the device */
  PowerOn();

  /* Perform basic device initialization operations */
  USB_SIL_Init();

  bDeviceState = UNCONNECTED;
}

/*******************************************************************************
* Function Name  : Dap_Reset.
* Description    : Dap Mouse reset routine.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void Dap_Reset(void)
{
  /* Set Dap_DEVICE as not configured */
  pInformation->Current_Configuration = 0;
  pInformation->Current_Interface = 0;/*the default Interface*/

  /* Current Feature initialization */
  pInformation->Current_Feature = Dap_ConfigDescriptor[7];
  SetBTABLE(BTABLE_ADDRESS);
  /* Initialize Endpoint 0 */
  SetEPType(ENDP0, EP_CONTROL);
  SetEPTxStatus(ENDP0, EP_TX_STALL);
  SetEPRxAddr(ENDP0, ENDP0_RXADDR);
  SetEPTxAddr(ENDP0, ENDP0_TXADDR);
  Clear_Status_Out(ENDP0);
  SetEPRxCount(ENDP0, Device_Property.MaxPacketSize);
  SetEPRxValid(ENDP0);

  if (g_usb_mode == USB_MODE_ALINK)
  {
    /* AL-Link：EP2 IN（回读）/ EP6 OUT（数据）/ EP7 OUT（命令），全部 bulk
     * 注意：F103 的 USB 只有 EP0~EP7，命令端点用 EP7 */
    SetEPType(ENDP2, EP_BULK);
    SetEPTxAddr(ENDP2, ENDP2_TXADDR);
    SetEPTxCount(ENDP2, 64);
    SetEPRxStatus(ENDP2, EP_RX_DIS);
    SetEPTxStatus(ENDP2, EP_TX_NAK);

    SetEPType(ENDP6, EP_BULK);
    SetEPRxAddr(ENDP6, ENDP6_RXADDR);
    SetEPRxCount(ENDP6, 64);
    SetEPTxStatus(ENDP6, EP_TX_DIS);
    SetEPRxStatus(ENDP6, EP_RX_VALID);

    SetEPType(ENDP7, EP_BULK);
    SetEPRxAddr(ENDP7, ENDP7_CMD_RXADDR);
    SetEPRxCount(ENDP7, 64);
    SetEPTxStatus(ENDP7, EP_TX_DIS);
    SetEPRxStatus(ENDP7, EP_RX_VALID);

    ALINK_Reset();              /* AL-Link 身份为单接口布局，不带 CDC */
  }
  else
  {
    /* Endpoint 1：IN（DAP 响应） */
    SetEPType(ENDP1, EP_INTERRUPT);
    SetEPTxAddr(ENDP1, ENDP1_TXADDR);
    SetEPTxCount(ENDP1, 64);
    SetEPRxStatus(ENDP1, EP_RX_DIS);
    SetEPTxStatus(ENDP1, EP_TX_NAK);

    /* Endpoint 2：OUT（DAP 命令） */
    SetEPType(ENDP2, EP_INTERRUPT);
    SetEPRxAddr(ENDP2, ENDP2_RXADDR);
    SetEPRxCount(ENDP2, 64);
    SetEPTxStatus(ENDP2, EP_TX_DIS);
    SetEPRxStatus(ENDP2, EP_RX_VALID);

    /* CDC 虚拟串口（接口 1/2） */
    CDC_Init();
#ifdef ENABLE_MSC
    /* U 盘（接口 3）：EP6 IN / EP7 OUT */
    MSC_Reset();
#endif
  }

  /* Set this device to response on default address */
  SetDeviceAddress(0);
  bDeviceState = ATTACHED;
}
/*******************************************************************************
* Function Name  : Dap_SetConfiguration.
* Description    : Update the device state to configured.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void Dap_SetConfiguration(void)
{
  DEVICE_INFO *pInfo = &Device_Info;

  if (pInfo->Current_Configuration != 0)
  {
    /* Device configured */
    bDeviceState = CONFIGURED;
  }
}
/*******************************************************************************
* Function Name  : Dap_SetConfiguration.
* Description    : Update the device state to addressed.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void Dap_SetDeviceAddress (void)
{
  bDeviceState = ADDRESSED;
}
/*******************************************************************************
* Function Name  : Dap_Status_In.
* Description    : Dap status IN routine.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void Dap_Status_In(void)
{}

/*******************************************************************************
* Function Name  : Dap_Status_Out
* Description    : Dap status OUT routine.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void Dap_Status_Out (void)
{}

/*******************************************************************************
* Function Name  : Dap_Data_Setup
* Description    : Handle the data class specific requests.
* Input          : Request Nb.
* Output         : None.
* Return         : USB_UNSUPPORT or USB_SUCCESS.
*******************************************************************************/
/* MS OS 1.0 兼容 ID 描述符（AL-Link 模式下让 Windows 绑定 WinUSB） */
uint8_t *Dap_GetWcidDescriptor(uint16_t Length)
{
  return Standard_GetDescriptorData(Length, &Alink_Wcid_Descriptor);
}

RESULT Dap_Data_Setup(uint8_t RequestNo)
{
  uint8_t *(*CopyRoutine)(uint16_t);

  CopyRoutine = NULL;

#ifdef ENABLE_MSC
  /* MSC 的 Get Max LUN（接口 3） */
  if (g_usb_mode == USB_MODE_DAP &&
      Type_Recipient == (CLASS_REQUEST | INTERFACE_RECIPIENT) &&
      pInformation->USBwIndex0 == 3 && RequestNo == 0xFE)
  {
    CopyRoutine = MSC_GetMaxLun;
    pInformation->Ctrl_Info.CopyData = CopyRoutine;
    pInformation->Ctrl_Info.Usb_wOffset = 0;
    (*CopyRoutine)(0);
    return USB_SUCCESS;
  }
#endif

  /* CDC 虚拟串口的类请求（两种身份都有，接口 1/2） */
  if (Type_Recipient == (CLASS_REQUEST | INTERFACE_RECIPIENT) &&
      (pInformation->USBwIndex0 == 1 || pInformation->USBwIndex0 == 2))
  {
    if (RequestNo == 0x21)                  /* GET_LINE_CODING */
    {
      CopyRoutine = CDC_GetLineCoding;
    }
    else if (RequestNo == 0x20)             /* SET_LINE_CODING（7 字节 OUT，内容不解析） */
    {
      pInformation->Ctrl_Info.CopyData = CDC_GetLineCoding;
      pInformation->Ctrl_Info.Usb_wLength = 7;
      pInformation->Ctrl_Info.Usb_rLength = 7;   /* 必须消费掉 OUT 数据 */
      pInformation->Ctrl_Info.Usb_wOffset = 0;
      return USB_SUCCESS;
    }
    if (CopyRoutine != NULL)
    {
      pInformation->Ctrl_Info.CopyData = CopyRoutine;
      pInformation->Ctrl_Info.Usb_wOffset = 0;
      (*CopyRoutine)(0);
      return USB_SUCCESS;
    }
  }

  /* AL-Link 身份：只处理 MS OS 1.0 的 0x21 厂商请求（wValue=4） */
  if (g_usb_mode == USB_MODE_ALINK)
  {
    if ((pInformation->USBbmRequestType & 0x7Fu) == 0x40u &&
        RequestNo == 0x21 &&
        pInformation->USBwValue0 == 4)
    {
      CopyRoutine = Dap_GetWcidDescriptor;
    }
    if (CopyRoutine == NULL)
    {
      return USB_UNSUPPORT;
    }
    pInformation->Ctrl_Info.CopyData = CopyRoutine;
    pInformation->Ctrl_Info.Usb_wOffset = 0;
    (*CopyRoutine)(0);
    return USB_SUCCESS;
  }

  if ((RequestNo == GET_DESCRIPTOR)
      && (Type_Recipient == (STANDARD_REQUEST | INTERFACE_RECIPIENT))
      && (pInformation->USBwIndex0 == 0))
  {
    if (pInformation->USBwValue1 == REPORT_DESCRIPTOR)
    {
      CopyRoutine = Dap_GetReportDescriptor;
    }
    else if (pInformation->USBwValue1 == HID_DESCRIPTOR_TYPE)
    {
      CopyRoutine = Dap_GetHIDDescriptor;
    }

  } /* End of GET_DESCRIPTOR */

  /*** GET_PROTOCOL ***/
  else if ((Type_Recipient == (CLASS_REQUEST | INTERFACE_RECIPIENT))
           && RequestNo == GET_PROTOCOL)
  {
    CopyRoutine = Dap_GetProtocolValue;
  }

  if (CopyRoutine == NULL)
  {
    return USB_UNSUPPORT;
  }
  pInformation->Ctrl_Info.CopyData = CopyRoutine;
  pInformation->Ctrl_Info.Usb_wOffset = 0;
  (*CopyRoutine)(0);
  return USB_SUCCESS;
}

/*******************************************************************************
* Function Name  : Dap_NoData_Setup
* Description    : handle the no data class specific requests
* Input          : Request Nb.
* Output         : None.
* Return         : USB_UNSUPPORT or USB_SUCCESS.
*******************************************************************************/
RESULT Dap_NoData_Setup(uint8_t RequestNo)
{
  if ((Type_Recipient == (CLASS_REQUEST | INTERFACE_RECIPIENT))
      && (RequestNo == SET_PROTOCOL))
  {
    return Dap_SetProtocol();
  }
#ifdef ENABLE_MSC
  /* MSC：Bulk-Only Reset（接口 3） */
  else if (g_usb_mode == USB_MODE_DAP &&
           Type_Recipient == (CLASS_REQUEST | INTERFACE_RECIPIENT) &&
           pInformation->USBwIndex0 == 3 && RequestNo == 0xFF)
  {
    MSC_BotReset();
    return USB_SUCCESS;
  }
#endif
  /* CDC：SET_CONTROL_LINE_STATE（两种身份都有） */
  else if (Type_Recipient == (CLASS_REQUEST | INTERFACE_RECIPIENT) &&
           RequestNo == 0x22)
  {
    return CDC_SetControlLineState();
  }
  else
  {
    return USB_UNSUPPORT;
  }
}

/*******************************************************************************
* Function Name  : Dap_GetDeviceDescriptor.
* Description    : Gets the device descriptor.
* Input          : Length
* Output         : None.
* Return         : The address of the device descriptor.
*******************************************************************************/
uint8_t *Dap_GetDeviceDescriptor(uint16_t Length)
{
  if (g_usb_mode == USB_MODE_ALINK)
  {
    return Standard_GetDescriptorData(Length, &Alink_Device_Descriptor);
  }
  return Standard_GetDescriptorData(Length, &Device_Descriptor);
}

/*******************************************************************************
* Function Name  : Dap_GetConfigDescriptor.
* Description    : Gets the configuration descriptor.
* Input          : Length
* Output         : None.
* Return         : The address of the configuration descriptor.
*******************************************************************************/
uint8_t *Dap_GetConfigDescriptor(uint16_t Length)
{
  if (g_usb_mode == USB_MODE_ALINK)
  {
    return Standard_GetDescriptorData(Length, &Alink_Config_Descriptor);
  }
  return Standard_GetDescriptorData(Length, &Config_Descriptor);
}

/*******************************************************************************
* Function Name  : Dap_GetStringDescriptor
* Description    : Gets the string descriptors according to the needed index
* Input          : Length
* Output         : None.
* Return         : The address of the string descriptors.
*******************************************************************************/
uint8_t *Dap_GetStringDescriptor(uint16_t Length)
{
  uint8_t wValue0 = pInformation->USBwValue0;

  if (g_usb_mode == USB_MODE_ALINK)
  {
    switch (wValue0)
    {
      case 0:    return Standard_GetDescriptorData(Length, &Alink_String_Descriptor[0]);
      case 1:    return Standard_GetDescriptorData(Length, &Alink_String_Descriptor[1]);
      case 2:    return Standard_GetDescriptorData(Length, &Alink_String_Descriptor[2]);
      case 3:    return Standard_GetDescriptorData(Length, &Alink_String_Descriptor[3]);
      case 0xEE: return Standard_GetDescriptorData(Length, &Alink_OsString_Descriptor);
      default:   return NULL;
    }
  }

  if (wValue0 >= 4)
  {
    return NULL;
  }
  else
  {
    return Standard_GetDescriptorData(Length, &String_Descriptor[wValue0]);
  }
}

/*******************************************************************************
* Function Name  : Dap_GetReportDescriptor.
* Description    : Gets the HID report descriptor.
* Input          : Length
* Output         : None.
* Return         : The address of the configuration descriptor.
*******************************************************************************/
uint8_t *Dap_GetReportDescriptor(uint16_t Length)
{
  return Standard_GetDescriptorData(Length, &Dap_Report_Descriptor);
}

/*******************************************************************************
* Function Name  : Dap_GetHIDDescriptor.
* Description    : Gets the HID descriptor.
* Input          : Length
* Output         : None.
* Return         : The address of the configuration descriptor.
*******************************************************************************/
uint8_t *Dap_GetHIDDescriptor(uint16_t Length)
{
  return Standard_GetDescriptorData(Length, &Mouse_Hid_Descriptor);
}

/*******************************************************************************
* Function Name  : Dap_Get_Interface_Setting.
* Description    : tests the interface and the alternate setting according to the
*                  supported one.
* Input          : - Interface : interface number.
*                  - AlternateSetting : Alternate Setting number.
* Output         : None.
* Return         : USB_SUCCESS or USB_UNSUPPORT.
*******************************************************************************/
RESULT Dap_Get_Interface_Setting(uint8_t Interface, uint8_t AlternateSetting)
{
  if (g_usb_mode == USB_MODE_ALINK)
  {
    /* 0=vendor，1=CDC 通信，2=CDC 数据 */
    return (Interface > 2 || AlternateSetting > 0) ? USB_UNSUPPORT : USB_SUCCESS;
  }
  /* DAP 身份：0=HID，1=CDC 通信，2=CDC 数据，3=U 盘 */
  if (AlternateSetting > 0)
  {
    return USB_UNSUPPORT;
  }
  else if (Interface > 3)
  {
    return USB_UNSUPPORT;
  }
  return USB_SUCCESS;
}

/*******************************************************************************
* Function Name  : Dap_SetProtocol
* Description    : Dap Set Protocol request routine.
* Input          : None.
* Output         : None.
* Return         : USB SUCCESS.
*******************************************************************************/
RESULT Dap_SetProtocol(void)
{
  uint8_t wValue0 = pInformation->USBwValue0;
  ProtocolValue = wValue0;
  return USB_SUCCESS;
}

/*******************************************************************************
* Function Name  : Dap_GetProtocolValue
* Description    : get the protocol value
* Input          : Length.
* Output         : None.
* Return         : address of the protocol value.
*******************************************************************************/
uint8_t *Dap_GetProtocolValue(uint16_t Length)
{
  if (Length == 0)
  {
    pInformation->Ctrl_Info.Usb_wLength = 1;
    return NULL;
  }
  else
  {
    return (uint8_t *)(&ProtocolValue);
  }
}

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
