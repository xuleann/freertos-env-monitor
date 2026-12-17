#ifndef __BSP_H
#define __BSP_H

#include "stm32f10x.h"

/* *************************** LED (板载 PC13, 低电平点亮) *************************** */
#define BSP_LED_GPIO_PORT    GPIOC
#define BSP_LED_GPIO_CLK     RCC_APB2Periph_GPIOC
#define BSP_LED_GPIO_PIN     GPIO_Pin_13

void BSP_LED_Init(void);
void BSP_LED_Toggle(void);

/* *************************** USART1 (PA9-TX / PA10-RX, 115200-8-N-1) *************************** */
void BSP_USART1_Init(uint32_t BaudRate);
void BSP_USART1_SendByte(uint8_t Byte);
void BSP_USART1_SendStr(const char *Str);

/* *************************** IWDG 独立看门狗 ***************************
 * 时钟源 LSI ~40kHz(经验值), 预分频 32, 重装载 1250 => 约 1s 溢出
 * 溢出时间需按实测 LSI 校准；本骨架仅验证喂狗路径 */
void BSP_IWDG_Init(void);
void BSP_IWDG_Feed(void);

/* 简单整数转字符串（避免浮点 printf 带来的大栈与代码体积） */
void BSP_UintToStr(uint32_t Value, char *Buffer, uint8_t BufferSize);

#endif /* __BSP_H */
