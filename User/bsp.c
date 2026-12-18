#include "bsp.h"

/* *************************** LED *************************** */
void BSP_LED_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(BSP_LED_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = BSP_LED_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(BSP_LED_GPIO_PORT, &GPIO_InitStructure);

    GPIO_SetBits(BSP_LED_GPIO_PORT, BSP_LED_GPIO_PIN);   /* 灭 */
}

void BSP_LED_Toggle(void)
{
    if (GPIO_ReadOutputDataBit(BSP_LED_GPIO_PORT, BSP_LED_GPIO_PIN) == Bit_SET)
        GPIO_ResetBits(BSP_LED_GPIO_PORT, BSP_LED_GPIO_PIN);
    else
        GPIO_SetBits(BSP_LED_GPIO_PORT, BSP_LED_GPIO_PIN);
}

/* *************************** USART1 *************************** */
void BSP_USART1_Init(uint32_t BaudRate)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1 | RCC_APB2Periph_AFIO, ENABLE);

    /* PA9 - TX */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_9;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* PA10 - RX */
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_10;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    USART_InitStructure.USART_BaudRate            = BaudRate;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(USART1, &USART_InitStructure);

    USART_Cmd(USART1, ENABLE);
}

void BSP_USART1_SendByte(uint8_t Byte)
{
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
    USART_SendData(USART1, Byte);
}

void BSP_USART1_SendStr(const char *Str)
{
    while (*Str != '\0')
    {
        BSP_USART1_SendByte((uint8_t)(*Str));
        Str++;
    }
}

/* *************************** IWDG *************************** */
void BSP_IWDG_Init(void)
{
    /* 开启 LSI */
    RCC_LSICmd(ENABLE);
    while (RCC_GetFlagStatus(RCC_FLAG_LSIRDY) == RESET);

    /* 解锁 */
    IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);

    /* LSI/32 = 1.25kHz, 1250 => 1s (经验值, LSI 典型 40kHz) */
    IWDG_SetPrescaler(IWDG_Prescaler_32);
    IWDG_SetReload(1250);

    IWDG_ReloadCounter();
    IWDG_Enable();
}

void BSP_IWDG_Feed(void)
{
    IWDG_ReloadCounter();
}

/* *************************** 光敏传感器 (PB13) *************************** */
void BSP_LightSensor_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_13;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;   /* 上拉输入 */
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
}

uint8_t BSP_LightSensor_Get(void)
{
    return (uint8_t)GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_13);
}

/* *************************** 整数转字符串 *************************** */
void BSP_UintToStr(uint32_t Value, char *Buffer, uint8_t BufferSize)
{
    uint8_t i = 0;
    uint8_t j;
    char tmp;

    if (BufferSize == 0) return;

    if (Value == 0)
    {
        Buffer[i++] = '0';
    }
    else
    {
        while (Value > 0 && i < BufferSize - 1)
        {
            Buffer[i++] = (char)('0' + (Value % 10));
            Value /= 10;
        }
    }
    Buffer[i] = '\0';

    /* 反转 */
    for (j = 0; j < i / 2; j++)
    {
        tmp = Buffer[j];
        Buffer[j] = Buffer[i - 1 - j];
        Buffer[i - 1 - j] = tmp;
    }
}
