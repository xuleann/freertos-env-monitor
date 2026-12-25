/*
 * FreeRTOSConfig.h — 多任务环境监测终端（STM32F103C8T6 / Cortex-M3）
 * 内核版本：FreeRTOS V10.3.1（来自 STM32Cube_FW_F1_V1.8.6）
 *
 * 资源预算（估算，需实测复核）：
 *   configTOTAL_HEAP_SIZE = 10KB，20KB SRAM 中留约 10KB 给全局/栈/主栈
 *   configMAX_PRIORITIES  = 6（0~5，数值越大优先级越高）
 * 本文件为学习原型配置，产品落地须经硬件+安全评审。
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "stm32f10x.h"

/* 让 configASSERT 等使用标准断言；不引入 stdio 以免占用栈 */
#define configUSE_PREEMPTION                    1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configCPU_CLOCK_HZ                      ( SystemCoreClock ) //72MHZ
#define configTICK_RATE_HZ                      ( ( TickType_t ) 1000 )  //1ms
#define configMAX_PRIORITIES                    ( 6 )	
#define configMINIMAL_STACK_SIZE                ( ( unsigned short ) 128 )   /* 字(4B)， idle/最小任务 = 512B */
#define configTOTAL_HEAP_SIZE                   ( ( size_t ) ( 10 * 1024 ) ) /* 堆空间heap_4：10KB，实测后按需微调 */
#define configMAX_TASK_NAME_LEN                 12
#define configUSE_TRACE_FACILITY                1
#define configUSE_16_BIT_TICKS                  0
#define configIDLE_SHOULD_YIELD                 1
#define configUSE_MUTEXES                       1
#define configCHECK_FOR_STACK_OVERFLOW          2     /* 双检查：栈顶标记+末16字节校验 */
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configQUEUE_REGISTRY_SIZE               4
#define configUSE_QUEUE_SETS                    0
#define configUSE_TIME_SLICING                  1
#define configUSE_NEWLIB_REENTRANT              0
#define configENABLE_BACKWARD_COMPATIBILITY     0
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 0
#define configSUPPORT_STATIC_ALLOCATION         0
#define configSUPPORT_DYNAMIC_ALLOCATION        1

/* 软件定时器（用于周期性上报节拍，回调内禁止阻塞） */
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               ( 2 )
#define configTIMER_QUEUE_LENGTH                4
#define configTIMER_TASK_STACK_DEPTH            128

/* 事件组 / 任务通知 */
#define configUSE_EVENT_GROUPS                  1
#define configUSE_TASK_NOTIFICATIONS            1

/* 第一步验证需要的 API：默认关闭，必须显式打开 */
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_uxTaskGetStackHighWaterMark     1

/* 中断优先级：Cortex-M3 有 4 位优先级（16 级）。数值越小越高。 */
#define configPRIO_BITS                         4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY 15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY         ( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )

/* 中断向量重定向：FreeRTOS 接管 SysTick/PendSV/SVC，
 * 与 stm32f10x_it.c 中的空 handler 二选一（本工程已在 it.c 中移除空实现） */
#define vPortSVCHandler        SVC_Handler
#define xPortPendSVHandler     PendSV_Handler
#define xPortSysTickHandler    SysTick_Handler

/* 断言：失败时停在 vAssertCalled，可打断点定位配置错误 */
#define configASSERT( x )      if ( ( x ) == 0 ) { vAssertCalled( __FILE__, __LINE__ ); }
void vAssertCalled( const char * pcFile, unsigned long ulLine );

/* 钩子函数声明由内核 tasks.c / heap_4.c 自带 extern，config 不重复声明，
 * 否则会因 TaskHandle_t 未定义或与内核声明不一致而编译失败。 */
#define configUSE_MALLOC_FAILED_HOOK 1

#endif /* FREERTOS_CONFIG_H */
