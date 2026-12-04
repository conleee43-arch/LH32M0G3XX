/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    // 1. IWDG上电后默认是运行状态，时钟源32K LSI，默认复位周期约20秒
	LHL_IWDG_Stop();
    
    // 2. 写入WDG必须先解锁，注意WDG一旦Reload就自动启用写保护
    LHL_IWDG_Unlock();   
    
    // 3. 设定LSI 32分频（约1KHz），默认为256分频
    LHL_IWDG_SetPrescaler(IWDG_PRESCALER_32, LHL_NRM_TIMEOUT);
    
    // 4. IWDG是12bit寄存器，最大值4095（默认重装载值0x9C0）
    LHL_IWDG_SetReload(4000, LHL_NRM_TIMEOUT);
   
    // 5. 自动装载并开始运行，大约4000*1KHz=4S复位
	LHL_IWDG_Start();  
    
    // LED亮灯1秒 
    GPIO_InitStructure.Pin = GPIO_PIN_0;                    // Pin0
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;          // 输出模式
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;          // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;                  // 无上拉/下拉电阻
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;           // AF为普通IO功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);             // 初始化P0.0为LED输出
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);        
    LHL_Delay_uS(1000000);    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0); 

    while(1)
    {
        /* 6. 检查P0.0的LED灯，上电后自动亮起，1S后熄灭，4S后因IWDG复位重复亮起 */
    }
}

/*********************************End of File**********************************/
