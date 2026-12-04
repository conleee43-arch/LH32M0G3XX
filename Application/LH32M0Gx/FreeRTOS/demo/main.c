/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private Declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);
void EXTI_Config(void);

void vLED_Task(void *param) __attribute__((noreturn));
void vLOG_Task(void *param) __attribute__((noreturn));
void vMON_Task(void *param) __attribute__((noreturn));
void vWDT_Task(void *param) __attribute__((noreturn));
void vPrintTaskInfo(void);

/* Private Variable ----------------------------------------------------------*/
static volatile SemaphoreHandle_t xStatsMutex = NULL; 
static volatile uint32_t ulLastSemaphoreValue = 0;
static volatile uint32_t ulSemaphoreChangeCount = 0;

/* Global Variable -----------------------------------------------------------*/
SemaphoreHandle_t xEXTISemaphore = NULL;
volatile uint32_t uEXTICount = 0;

/* Functions -----------------------------------------------------------------*/
int main(void)
{    
    TaskHandle_t watchdog_handler, led_handler, log_handler, monitor_handler;

    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    
    /* 配置GPIO：LED */
    GPIO_Config(); 
    
    /* 配置GPIO：KEY */
    EXTI_Config();
    
    /* 串口0：位数8/1/0，波特率115200bps */ 
    UART_Config();                 
    
    printf("\n=============== LH32M0Gx FreeRTOS Demonstration ===============\n");
    
    /* 创建信号量 */
    xEXTISemaphore = xSemaphoreCreateCounting(10, 0);               // 最大计数10，初始0
    
    /* 创建互斥量 */
    xStatsMutex = xSemaphoreCreateMutex();
    
    if(xEXTISemaphore == NULL || xStatsMutex == NULL)
    {
        printf("ERROR: Failed to create semaphore/mutex!\n");
        while(1);
    }
    else
    {    
        printf("Semaphore and Mutex initialized successfully.\n");
    }
        
    /* 创建任务 */
    xTaskCreate(vWDT_Task, 
                "watchdog", 
                32, 
                NULL, 
                0, 
                &watchdog_handler);
    
    xTaskCreate(vMON_Task,
                "monitor",
                128,
                NULL,
                2,
                &monitor_handler);
                
    xTaskCreate(vLED_Task, 
                "led", 
                32, 
                NULL, 
                1, 
                &led_handler);
    
    xTaskCreate(vLOG_Task,
                "log",
                256,
                NULL,
                1,
                &log_handler);   

    /* 启动任务 */
    vTaskStartScheduler();
    
    while (1) {
        /* 应该永远不会运行到这里，除非调度器启动失败！ */
        printf("ERROR: RTOS Scheduler failed to start!\n");
        LHL_Delay(1000);
    }
}

/* 配置时钟树：主频4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;        // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;         // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;         // PCKL2 = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                               // Error Handler
    }
}

/* 配置串口0：位数8/1/0，波特率115200bps */
void UART_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
	UART_InitTypeDef UART_InitStructure;

    /* 设置 UART GPIO复用端口 */    
    GPIO_InitStructure.Pin = GPIO_PIN_1;                        // P0.1 -> SIN0(UART_RX)
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;         
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;                        // P0.2 -> SOUT0(UART_TX)
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;        
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                  // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;    // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;         // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;          // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/* 配置GPIO：P0.0->LED */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
}

/* 配置EXTI：P0.3->KEY1(EXTI3) */    
void EXTI_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  
    EXTI_InitTypeDef EXTI_InitStructure;
    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3 -> KEY1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);                   // 设置P0.3为EXTI3
 
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;              // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
	EXTI_InitStructure.LineCmd = ENABLE;                        // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                               // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 1);                          // 设置EXIT3优先级为1    
}

/**
  * @brief  LED定时闪烁：每0.5秒翻转IO一次
  */
void vLED_Task(void *param)
{
    (void)param;
    
    while(1)
    {
        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

/**
  * @brief  LOG信息输出：信号量和中断标志位
  */
void vLOG_Task(void *param)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    UBaseType_t uxCurrentSemCount;
    
    (void)param;
    
    printf("Log task started.\n");
    
    /* 获取初始信号量值 */
    ulLastSemaphoreValue = uxSemaphoreGetCount(xEXTISemaphore);
    printf("[0 ms] Initial semaphore value: %d\n", ulLastSemaphoreValue);
    
    while(1)
    {
        /* 每100ms检查一次 */
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(100));
        
        /* 获取当前信号量计数值 */
        uxCurrentSemCount = uxSemaphoreGetCount(xEXTISemaphore);
        
        /* 检测信号量变化 */
        if(uxCurrentSemCount != ulLastSemaphoreValue)
        {
            /* 使用互斥量保护共享变量 */
            if(xSemaphoreTake(xStatsMutex, portMAX_DELAY) == pdTRUE)
            {
                ulSemaphoreChangeCount++;
                xSemaphoreGive(xStatsMutex);
            }
            
            /* 打印变化信息 */
            printf("[%d ms] Semaphore CHANGED: %d -> %lu (Total changes: %d, ISR count: %d)\n",
                   xTaskGetTickCount() * portTICK_PERIOD_MS,
                   ulLastSemaphoreValue,
                   uxCurrentSemCount,
                   ulSemaphoreChangeCount,
                   uEXTICount);
            
            /* 更新上次值 */
            ulLastSemaphoreValue = uxCurrentSemCount;
            
            /* 如果信号量计数值较高，可以尝试消费一些 */
            if(uxCurrentSemCount > 5)
            {
                printf("Warning: Semaphore count high (%lu), consuming...\n", uxCurrentSemCount);
                while(uxSemaphoreGetCount(xEXTISemaphore) > 2)
                {
                    xSemaphoreTake(xEXTISemaphore, 0);
                }
                printf("Semaphore consumed to %lu\n", uxSemaphoreGetCount(xEXTISemaphore));
                ulLastSemaphoreValue = uxSemaphoreGetCount(xEXTISemaphore);
            }
        }
        else
        {
            /* 信号量未变化时的常规状态报告 */
            static uint32_t ulStatusReportCount = 0;
            ulStatusReportCount++;
            
            if(ulStatusReportCount % 10 == 0)  // 每1秒报告一次状态
            {
                printf("[%d ms] Status - Semaphore stable: %lu, Changes: %d, ISRs: %d\n",
                       xTaskGetTickCount() * portTICK_PERIOD_MS,
                       uxCurrentSemCount,
                       ulSemaphoreChangeCount,
                       uEXTICount);
            }
        }
    }
}

/**
  * @brief  监控任务 - 提供系统状态信息
  */
void vMON_Task(void *param)
{
    (void) param;
    
    while(1)
    {        
        /* 打印系统状态摘要 */
        printf("\n====== System Status ======\n");
        printf("Total heap: %d Bytes\n", configTOTAL_HEAP_SIZE);
        printf("Free heap: %d Bytes\n", xPortGetFreeHeapSize());
        
        /* 打印任务状态 */
        vPrintTaskInfo();
        
        printf("============================\n\n");
        
        /* 每10秒打印1次 */
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

/**
  * @brief  手动获取任务信息：使用静态数组避免动态分配
  */
/*  */
void vPrintTaskInfo(void)
{
    #define MAX_TASKS 5                                     /* 最大任务数设置 */
    static TaskStatus_t xTaskStatusArray[MAX_TASKS];
    UBaseType_t uxArraySize, x;
    uint32_t ulTotalRunTime = 0;
    
    /* 获取当前任务数量 */
    uxArraySize = uxTaskGetNumberOfTasks();
    
    /* 检查是否超出静态数组大小 */
    if(uxArraySize > MAX_TASKS)
    {
        printf("WARNING: The number of tasks(%d) exceeds the maximum limit(%d)!\n", (int)uxArraySize, MAX_TASKS);
        uxArraySize = MAX_TASKS;                            /* 只处理前MAX_TASKS个任务 */
    }
    
    /* 获取任务状态信息 */
    uxArraySize = uxTaskGetSystemState(
        xTaskStatusArray,
        uxArraySize,
        &ulTotalRunTime
    );
    
    printf("\n== Task Information ==\n");
    printf("Total Tasks: %u\n", (int)uxArraySize);    
    printf("----------------------\n");
    
    /* 打印每个任务的信息 */
    for(x = 0; x < uxArraySize; x++)
    {
        printf(">Task: %s\n", xTaskStatusArray[x].pcTaskName);
        printf("\tState: ");
        
        /* 任务状态 */
        switch(xTaskStatusArray[x].eCurrentState)
        {
            case eRunning:   printf("Running");   break;
            case eReady:     printf("Ready");     break;
            case eBlocked:   printf("Blocked");   break;
            case eSuspended: printf("Suspended"); break;
            case eDeleted:   printf("Deleted");   break;
            case eInvalid:   printf("Unknown");   break;
        }
        
        printf("\n\tPriority: %d\n", (int)xTaskStatusArray[x].uxCurrentPriority);
        printf("\tHigh Water Mark: %d words", xTaskStatusArray[x].usStackHighWaterMark);        
        /* 转换为字节（对于ARM Cortex-M，1字=4字节） */
        printf(" (%d bytes)\n\n", xTaskStatusArray[x].usStackHighWaterMark * sizeof(StackType_t));
    }
}

/**
  * @brief  定时喂狗：每5秒一次
  */
void vWDT_Task(void *param)
{    
    (void)param;
    
    while(1)
    {
        LHL_IWDG_Reload();
        
        printf("\t\t\t\t\t\t---------> IWDG Reload!\n");
        
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

/*********************************End of File**********************************/
