/* STM32F10x MD (medium-density) GCC startup — C6T6 / C8T6 均为 medium-density
 *
 * 按 ST 启动文件的向量表结构编写的 GCC 汇编版本（非 ST 原始文件）。
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 * SPDX-License-Identifier: MIT
 */
    .syntax unified
    .cpu cortex-m3
    .fpu softvfp
    .thumb

.global g_pfnVectors
.global Default_Handler

/* 与 Keil 工程一致：Stack 0x400, Heap 0x200 */
.equ Stack_Size, 0x00000400
.equ Heap_Size,  0x00000200

.section .isr_vector,"a",%progbits
    .align 2
g_pfnVectors:
    .word  _estack
    .word  Reset_Handler
    .word  NMI_Handler
    .word  HardFault_Handler
    .word  MemManage_Handler
    .word  BusFault_Handler
    .word  UsageFault_Handler
    .word  0
    .word  0
    .word  0
    .word  0
    .word  SVC_Handler
    .word  DebugMon_Handler
    .word  0
    .word  PendSV_Handler
    .word  SysTick_Handler

    /* STM32F10x HD 外部中断 */
    .word  WWDG_IRQHandler
    .word  PVD_IRQHandler
    .word  TAMPER_IRQHandler
    .word  RTC_IRQHandler
    .word  FLASH_IRQHandler
    .word  RCC_IRQHandler
    .word  EXTI0_IRQHandler
    .word  EXTI1_IRQHandler
    .word  EXTI2_IRQHandler
    .word  EXTI3_IRQHandler
    .word  EXTI4_IRQHandler
    .word  DMA1_Channel1_IRQHandler
    .word  DMA1_Channel2_IRQHandler
    .word  DMA1_Channel3_IRQHandler
    .word  DMA1_Channel4_IRQHandler
    .word  DMA1_Channel5_IRQHandler
    .word  DMA1_Channel6_IRQHandler
    .word  DMA1_Channel7_IRQHandler
    .word  ADC1_2_IRQHandler
    .word  USB_HP_CAN1_TX_IRQHandler
    .word  USB_LP_CAN1_RX0_IRQHandler
    .word  CAN1_RX1_IRQHandler
    .word  CAN1_SCE_IRQHandler
    .word  EXTI9_5_IRQHandler
    .word  TIM1_BRK_IRQHandler
    .word  TIM1_UP_IRQHandler
    .word  TIM1_TRG_COM_IRQHandler
    .word  TIM1_CC_IRQHandler
    .word  TIM2_IRQHandler
    .word  TIM3_IRQHandler
    .word  TIM4_IRQHandler
    .word  I2C1_EV_IRQHandler
    .word  I2C1_ER_IRQHandler
    .word  I2C2_EV_IRQHandler
    .word  I2C2_ER_IRQHandler
    .word  SPI1_IRQHandler
    .word  SPI2_IRQHandler
    .word  USART1_IRQHandler
    .word  USART2_IRQHandler
    .word  USART3_IRQHandler
    .word  EXTI15_10_IRQHandler
    .word  RTCAlarm_IRQHandler
    .word  USBWakeUp_IRQHandler

.section .text.Reset_Handler
.weak Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    ldr   sp, =_estack
    /* 复制 data 段 */
    ldr   r1, =_sidata
    ldr   r2, =_sdata
    ldr   r3, =_edata
    cmp   r2, r3
    bge   .L_data_done
.L_copy_data:
    ldr   r0, [r1]
    str   r0, [r2]
    adds  r1, #4
    adds  r2, #4
    cmp   r2, r3
    blt   .L_copy_data
.L_data_done:
    /* 清零 bss */
    ldr   r2, =_sbss
    ldr   r3, =_ebss
    movs  r0, #0
    cmp   r2, r3
    bge   .L_bss_done
.L_zero_bss:
    str   r0, [r2]
    adds  r2, #4
    cmp   r2, r3
    blt   .L_zero_bss
.L_bss_done:
    /* 时钟在 main() 内由 Stm32_Clock_Init 配置 */
    bl    main
    bx    lr
.size Reset_Handler, .-Reset_Handler

.section .bss
.align 3
    .space Heap_Size
    .global _heap_end
_heap_end:

/*******************************************************************************
 * 默认异常/中断处理：弱定义，用户代码里的同名 handler 会覆盖
 *******************************************************************************/
.macro def_irq name
    .weak \name
    .thumb_func
    .type \name, %function
\name:
    b \name
    .size \name, .-\name
.endm

def_irq NMI_Handler
def_irq HardFault_Handler
def_irq MemManage_Handler
def_irq BusFault_Handler
def_irq UsageFault_Handler
def_irq SVC_Handler
def_irq DebugMon_Handler
def_irq PendSV_Handler
def_irq SysTick_Handler

def_irq WWDG_IRQHandler
def_irq PVD_IRQHandler
def_irq TAMPER_IRQHandler
def_irq RTC_IRQHandler
def_irq FLASH_IRQHandler
def_irq RCC_IRQHandler
def_irq EXTI0_IRQHandler
def_irq EXTI1_IRQHandler
def_irq EXTI2_IRQHandler
def_irq EXTI3_IRQHandler
def_irq EXTI4_IRQHandler
def_irq DMA1_Channel1_IRQHandler
def_irq DMA1_Channel2_IRQHandler
def_irq DMA1_Channel3_IRQHandler
def_irq DMA1_Channel4_IRQHandler
def_irq DMA1_Channel5_IRQHandler
def_irq DMA1_Channel6_IRQHandler
def_irq DMA1_Channel7_IRQHandler
def_irq ADC1_2_IRQHandler
def_irq USB_HP_CAN1_TX_IRQHandler
def_irq USB_LP_CAN1_RX0_IRQHandler
def_irq CAN1_RX1_IRQHandler
def_irq CAN1_SCE_IRQHandler
def_irq EXTI9_5_IRQHandler
def_irq TIM1_BRK_IRQHandler
def_irq TIM1_UP_IRQHandler
def_irq TIM1_TRG_COM_IRQHandler
def_irq TIM1_CC_IRQHandler
def_irq TIM2_IRQHandler
def_irq TIM3_IRQHandler
def_irq TIM4_IRQHandler
def_irq I2C1_EV_IRQHandler
def_irq I2C1_ER_IRQHandler
def_irq I2C2_EV_IRQHandler
def_irq I2C2_ER_IRQHandler
def_irq SPI1_IRQHandler
def_irq SPI2_IRQHandler
def_irq USART1_IRQHandler
def_irq USART2_IRQHandler
def_irq USART3_IRQHandler
def_irq EXTI15_10_IRQHandler
def_irq RTCAlarm_IRQHandler
def_irq USBWakeUp_IRQHandler
