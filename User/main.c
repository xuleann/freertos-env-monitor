/**
 ******************************************************************************
 * @file    main.c
 * @brief   第三步：采集 → 队列 → 处理 → 显示队列 → OLED 显示
 *          新增：显示任务独占软件 I2C OLED，事件驱动 + 周期刷新，不进控制环
 *                UART 互斥量保护共享串口，避免多任务输出字符交叠
 *          任务：Heartbeat / Serial / Collect / Process / Display（共 5 个）
 *          队列：xSensorQueue（采集→处理）、xDisplayQueue（处理→显示）
 ******************************************************************************
 */
#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "bsp.h"
#include "OLED.h"

/* *************************** 任务句柄（static：仅本文件可见） *************************** */
static TaskHandle_t xHeartbeatTaskHandle = NULL;
static TaskHandle_t xSerialTaskHandle    = NULL;
static TaskHandle_t xCollectTaskHandle   = NULL;
static TaskHandle_t xProcessTaskHandle   = NULL;
static TaskHandle_t xDisplayTaskHandle   = NULL;

/* *************************** 队列句柄 ***************************
 * xSensorQueue  ：采集任务写、处理任务读，容量 4
 * xDisplayQueue ：处理任务写、显示任务读，容量 2（显示慢时允许丢弃旧帧）
 */
static QueueHandle_t xSensorQueue  = NULL;
static QueueHandle_t xDisplayQueue = NULL;

/* 串口互斥量：USART1 被 Process 和 Serial 两个任务共享，必须加锁保护整行输出 */
static SemaphoreHandle_t xUartMutex = NULL;
#define UART_LOCK()   xSemaphoreTake(xUartMutex, portMAX_DELAY)
#define UART_UNLOCK() xSemaphoreGive(xUartMutex)

/* *************************** 任务函数声明 *************************** */
static void vHeartbeatTask(void *pvParameters);
static void vSerialTask(void *pvParameters);
static void vCollectTask(void *pvParameters);
static void vProcessTask(void *pvParameters);
static void vDisplayTask(void *pvParameters);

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
    OLED_Init();                    /* 软件 I2C：SCL=PB8, SDA=PB9；仅在调度器启动前执行 */

    BSP_USART1_SendStr("\r\n=== FreeRTOS monitor v3.0 ===\r\n");
    BSP_USART1_SendStr("Collect->Queue->Process->Display | 5 tasks\r\n");

    /* IWDG 暂不启动：验证完整链路稳定后再启用喂狗 */
    /* BSP_IWDG_Init(); */

    /* 创建两条队列 */
    xSensorQueue  = xQueueCreate(4, sizeof(SensorData_t));
    xDisplayQueue = xQueueCreate(2, sizeof(SensorData_t));
    xUartMutex = xSemaphoreCreateMutex();
    configASSERT(xSensorQueue  != NULL);
    configASSERT(xDisplayQueue != NULL);
    configASSERT(xUartMutex    != NULL);

    /* 五个任务：数值越大优先级越高；OLED 显示优先级最低，不进控制环 */
    xTaskCreate(vHeartbeatTask, "Heartbeat", 256, NULL, 2, &xHeartbeatTaskHandle);
    xTaskCreate(vSerialTask,    "Serial",    256, NULL, 2, &xSerialTaskHandle);
    xTaskCreate(vCollectTask,   "Collect",   256, NULL, 3, &xCollectTaskHandle);
    xTaskCreate(vProcessTask,   "Process",   256, NULL, 2, &xProcessTaskHandle);
    xTaskCreate(vDisplayTask,   "Display",   384, NULL, 2, &xDisplayTaskHandle);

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

/* *************************** 处理任务：收队列 → 串口打印 → 转发显示队列 ***************************
 * 关键：向显示队列发送时超时设为 0（非阻塞）。
 * 显示刷新慢或队列满时直接丢弃旧帧，绝不拖慢处理链路。 */
static void vProcessTask(void *pvParameters)
{
    (void)pvParameters;
    SensorData_t xRecv;
    char buf[24];

    while (1)
    {
        if (xQueueReceive(xSensorQueue, &xRecv, portMAX_DELAY) == pdTRUE)
        {
            /* 整行输出必须一次性锁住串口，否则会被同优先级任务的时间片切断 */
            UART_LOCK();
            BSP_USART1_SendStr("[DATA] light=");
            BSP_UintToStr(xRecv.Light, buf, sizeof(buf));
            BSP_USART1_SendStr(buf);

            BSP_USART1_SendStr(" @tick=");
            BSP_UintToStr(xRecv.Tick, buf, sizeof(buf));
            BSP_USART1_SendStr(buf);
            BSP_USART1_SendStr("\r\n");
            UART_UNLOCK();

            /* 非阻塞转发给显示任务 */
            xQueueSend(xDisplayQueue, &xRecv, 0);
        }
    }
}

/* *************************** 显示任务：独占 OLED，事件驱动 + 周期刷新 ***************************
 * 1) 阻塞在显示队列上，最多等 200ms；有新数据立刻刷新光照行
 * 2) 无新数据时每 500ms 刷新一次 tick 行，证明任务存活
 * 3) OLED 总线只由本任务访问，无需互斥量；不清屏直接覆盖，避免闪烁 */
static void vDisplayTask(void *pvParameters)
{
    (void)pvParameters;
    SensorData_t xLatest = {0, 0};
    uint8_t ucHasData = 0;
    TickType_t xLastRefresh = xTaskGetTickCount();

    OLED_Clear();
    OLED_ShowString(1, 1, "FreeRTOS Monitor");
    OLED_ShowString(2, 1, "Light: WAIT     ");
    OLED_ShowString(3, 1, "Tick: 0000000000");
    OLED_ShowString(4, 1, "Tasks:5 Q:OK    ");

    while (1)
    {
        BaseType_t xGot = xQueueReceive(xDisplayQueue, &xLatest, pdMS_TO_TICKS(200));
        TickType_t xNow = xTaskGetTickCount();

        if (xGot == pdTRUE)
        {
            ucHasData = 1;
        }

        /* 有新数据，或距上次刷新超过 500ms 才写屏，降低软件 I2C 的 CPU 占用 */
        if (xGot == pdTRUE || (xNow - xLastRefresh) >= pdMS_TO_TICKS(500))
        {
            xLastRefresh = xNow;

            if (ucHasData)
            {
                OLED_ShowString(2, 1, xLatest.Light ? "Light: BRIGHT   " : "Light: DARK     ");
            }
            OLED_ShowNum(3, 7, (uint32_t)xNow, 10);
        }
    }
}

/* *************************** 串口任务：每秒打印 5 个任务的栈水印 *************************** */
static void vSerialTask(void *pvParameters)
{
    (void)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    char buf[32];

    while (1)
    {
        UART_LOCK();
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

        BSP_USART1_SendStr(" Dis=");
        BSP_UintToStr(uxTaskGetStackHighWaterMark(xDisplayTaskHandle), buf, sizeof(buf));
        BSP_USART1_SendStr(buf);
        BSP_USART1_SendStr("\r\n");
        UART_UNLOCK();

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
    }
}
