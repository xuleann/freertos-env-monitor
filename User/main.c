/**
 ******************************************************************************
 * @file    main.c
 * @brief   第二步：采集 → 队列 → 处理 流水线验证
 *          新增：采集任务读光敏(PB13)，打包 SensorData_t 发队列；
 *                处理任务阻塞收队列，打印光照状态与时间戳。
 *          保留：心跳任务(LED) + 串口任务(栈水印)，共 4 个任务。
 ******************************************************************************
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "bsp.h"

/* *************************** 任务句柄（static：仅本文件可见） *************************** */
static TaskHandle_t xHeartbeatTaskHandle = NULL;
static TaskHandle_t xSerialTaskHandle    = NULL;
static TaskHandle_t xCollectTaskHandle   = NULL;
static TaskHandle_t xProcessTaskHandle   = NULL;

/* *************************** 队列句柄与数据结构 ***************************
 * 传感器队列：容量 4 条 SensorData_t，采集任务写、处理任务读 */
static QueueHandle_t xSensorQueue = NULL;

/* *************************** 任务函数声明 *************************** */
static void vHeartbeatTask(void *pvParameters);
static void vSerialTask(void *pvParameters);
static void vCollectTask(void *pvParameters);
static void vProcessTask(void *pvParameters);

/* *************************** 钩子函数 *************************** */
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
    BSP_LightSensor_Init();

    BSP_USART1_SendStr("\r\n=== FreeRTOS pipeline v2.0 ===\r\n");
    BSP_USART1_SendStr("Collect->Queue->Process | 4 tasks\r\n");

    /* IWDG 暂不启动：验证流水线稳定后再启用喂狗 */
    /* BSP_IWDG_Init(); */

    /* 创建传感器队列：4 个元素，每个 sizeof(SensorData_t) 字节 */
    xSensorQueue = xQueueCreate(4, sizeof(SensorData_t));
    configASSERT(xSensorQueue != NULL);

    /* 四个任务 */
    xTaskCreate(vHeartbeatTask, "Heartbeat", 256, NULL, 2, &xHeartbeatTaskHandle);
    xTaskCreate(vSerialTask,    "Serial",    256, NULL, 2, &xSerialTaskHandle);
    xTaskCreate(vCollectTask,   "Collect",   256, NULL, 3, &xCollectTaskHandle);  /* 采集优先级略高 */
    xTaskCreate(vProcessTask,   "Process",   256, NULL, 2, &xProcessTaskHandle);

    vTaskStartScheduler();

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
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(500));
    }
}

/* *************************** 采集任务：2s 读光敏 → 打包 → 发队列 *************************** */
static void vCollectTask(void *pvParameters)
{
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    SensorData_t xData;

    while (1)
    {
        xData.Light = BSP_LightSensor_Get();          /* 读 PB13 */
        xData.Tick  = (uint32_t)xTaskGetTickCount();  /* 打时间戳 */

        /* 发队列，等待最多 100ms；队列满也不死等 */
        xQueueSend(xSensorQueue, &xData, pdMS_TO_TICKS(100));

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(2000));
    }
}

/* *************************** 处理任务：阻塞收队列 → 打印 ***************************
 * 队列空时阻塞，不耗 CPU；有数据才被唤醒 —— 这是 RTOS 事件驱动的核心 */
static void vProcessTask(void *pvParameters)
{
    (void)pvParameters;
    SensorData_t xRecv;
    char buf[24];

    while (1)
    {
        if (xQueueReceive(xSensorQueue, &xRecv, portMAX_DELAY) == pdTRUE)
        {
            BSP_USART1_SendStr("[DATA] light=");
            BSP_UintToStr(xRecv.Light, buf, sizeof(buf));
            BSP_USART1_SendStr(buf);

            BSP_USART1_SendStr(" @tick=");
            BSP_UintToStr(xRecv.Tick, buf, sizeof(buf));
            BSP_USART1_SendStr(buf);
            BSP_USART1_SendStr("\r\n");
        }
    }
}

/* *************************** 串口任务：每秒打印 4 个任务的栈水印 *************************** */
static void vSerialTask(void *pvParameters)
{
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    char buf[32];

    while (1)
    {
        BSP_USART1_SendStr("[HWM] HB=");
        BSP_UintToStr(uxTaskGetStackHighWaterMark(xHeartbeatTaskHandle), buf, sizeof(buf));
        BSP_USART1_SendStr(buf);

        BSP_USART1_SendStr(" Ser=");
        BSP_UintToStr(uxTaskGetStackHighWaterMark(xSerialTaskHandle), buf, sizeof(buf));
        BSP_USART1_SendStr(buf);

        BSP_USART1_SendStr(" Col=");
        BSP_UintToStr(uxTaskGetStackHighWaterMark(xCollectTaskHandle), buf, sizeof(buf));
        BSP_USART1_SendStr(buf);

        BSP_USART1_SendStr(" Pro=");
        BSP_UintToStr(uxTaskGetStackHighWaterMark(xProcessTaskHandle), buf, sizeof(buf));
        BSP_USART1_SendStr(buf);
        BSP_USART1_SendStr("\r\n");

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
    }
}
