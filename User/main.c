/**
 ******************************************************************************
 * @file    main.c
 * @brief   第一步：最小系统骨架验证
 *          目标：① 双任务并发证明调度在跑
 *                ② 栈水印余量 >= 20%
 *                ③ 喂狗路径可用（默认关闭，调度验证后启用）
 ******************************************************************************
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "bsp.h"

/* *************************** 任务句柄 *************************** */
static TaskHandle_t xHeartbeatTaskHandle = NULL;
static TaskHandle_t xSerialTaskHandle    = NULL;

/* *************************** 任务函数声明 *************************** */
static void vHeartbeatTask(void *pvParameters);
static void vSerialTask(void *pvParameters);

/* *************************** 钩子函数（配置错误时停这里打断点） *************************** */
void vAssertCalled(const char *pcFile, unsigned long ulLine)
{
    (void)pcFile;
    (void)ulLine;
    taskDISABLE_INTERRUPTS();
    while (1);
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;
    taskDISABLE_INTERRUPTS();
    while (1);
}

void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    while (1);
}

/* *************************** main *************************** */
int main(void)
{
    /* SystemInit() 已由 startup 调用，SystemCoreClock = 72MHz */

    BSP_LED_Init();
    BSP_USART1_Init(115200);

    BSP_USART1_SendStr("\r\n=== FreeRTOS skeleton v1.0 ===\r\n");
    BSP_USART1_SendStr("Core: 72MHz | Heap: 10KB | Tasks: 2\r\n");

    /* IWDG 暂不启动：第一步先验证调度与栈，避免喂狗时序掩盖问题。
     * 调度稳定后取消这两处注释（main 中与心跳任务内）即可启用喂狗。 */
    /* BSP_IWDG_Init(); */

    xTaskCreate(vHeartbeatTask,
                "Heartbeat",
                256,             /* 字(4B) = 1024B 栈 */
                NULL,
                2,               /* 优先级 2 */
                &xHeartbeatTaskHandle);

    xTaskCreate(vSerialTask,
                "Serial",
                256,             /* 字(4B) = 1024B 栈 */
                NULL,
                2,               /* 同优先级，时间片轮转 */
                &xSerialTaskHandle);

    vTaskStartScheduler();

    /* 正常不会到这里（调度器接管） */
    while (1);
}

/* *************************** 心跳任务：500ms 翻转 LED *************************** */
static void vHeartbeatTask(void *pvParameters)
{
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();

    while (1)
    {
        BSP_LED_Toggle();
        /* BSP_IWDG_Feed(); */   /* 调度验证通过后启用 */

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(500));
    }
}

/* *************************** 串口任务：1s 打印栈水印 ***************************
 * 栈余量单位：字(4B)。256 字栈，余量 > 51 字(约20%)即为合格。
 *************************** */
static void vSerialTask(void *pvParameters)
{
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    char buf[32];
    uint32_t tick;
    uint32_t hwmHeartbeat;
    uint32_t hwmSerial;

    while (1)
    {
        tick         = (uint32_t)xTaskGetTickCount();
        hwmHeartbeat = (uint32_t)uxTaskGetStackHighWaterMark(xHeartbeatTaskHandle);
        hwmSerial    = (uint32_t)uxTaskGetStackHighWaterMark(xSerialTaskHandle);

        BSP_USART1_SendStr("tick=");
        BSP_UintToStr(tick, buf, sizeof(buf));
        BSP_USART1_SendStr(buf);

        BSP_USART1_SendStr(" | HB_hwm=");
        BSP_UintToStr(hwmHeartbeat, buf, sizeof(buf));
        BSP_USART1_SendStr(buf);

        BSP_USART1_SendStr(" | Ser_hwm=");
        BSP_UintToStr(hwmSerial, buf, sizeof(buf));
        BSP_USART1_SendStr(buf);

        BSP_USART1_SendStr("\r\n");

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
    }
}
