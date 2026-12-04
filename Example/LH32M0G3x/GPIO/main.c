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

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;                    // GPIO配置结构体

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    
    /* 1. 复位所有GPIO默认状态 */
    LHL_GPIO_DeInit();    

    /* 2. 配置引脚参数 */    
    GPIO_InitStructure.Pin = GPIO_PIN_0;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;          // 推挽输出模式
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;          // 驱动能力4mA（可根据负载调整，2~16mA）
    GPIO_InitStructure.Pull = GPIO_NOPULL;                  // 无上拉/下拉电阻
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;           // AF为普通IO功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);             // 初始化P0.5为推挽输出
 
    
    while(1)
    {
		LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);                 // LED亮     
		LHL_Delay_uS(1500000);
		LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                   // LED关
		LHL_Delay_uS(1500000);
    }
}
/*********************************End of File**********************************/
