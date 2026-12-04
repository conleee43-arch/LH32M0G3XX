/******************************************************************************
 * nvr_params.h - NVR 参数持久化存储驱动
 *
 * LH32M0G3x Flash: Page 28-29 (0x0801C000 - 0x0801DFFF, 8KB total)
 * 采用追加日志式存储 + 双页切换垃圾回收设计
 ******************************************************************************/

#ifndef NVR_PARAMS_H
#define NVR_PARAMS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

/* Flash Page 定义（对应 LH32M0G3x 128KB Flash） */
#define NVR_PAGE_A_ADDR            0x0801C000UL
#define NVR_PAGE_B_ADDR            0x0801D000UL
#define NVR_PAGE_SIZE              0x1000U       /* 4KB per page */
#define NVR_TOTAL_SIZE             0x2000U       /* 8KB total for NVR */

/* 记录有效性标记 */
#define NVR_RECORD_MAGIC_VALID     0xA5C3E9F1UL
#define NVR_RECORD_MAGIC_ERASED    0xFFFFFFFFUL

/* 默认值 - 必须与现有固件预期一致 */
#define NVR_DEFAULT_CH_GAIN        1.0f
#define NVR_DEFAULT_CH_OFFSET      0.0f
#define NVR_DEFAULT_CH_VALID       1U
#define NVR_DEFAULT_SLAVE_ADDR     0x50U
#define NVR_DEFAULT_BAUD_CODE       3U            /* 9600 */
#define NVR_DEFAULT_PARITY_CODE     0U

/* 校准通道数量 */
#define NVR_CALIB_CHANNEL_COUNT    2U

/* 单条记录大小约束 */
#define NVR_MAX_RECORDS_PER_PAGE   (NVR_PAGE_SIZE / sizeof(NVR_Record_t))

/**
 * @brief 业务参数结构体（24 bytes）
 *
 * 结构体布局：
 *   ch1_is_valid: 1 byte
 *   ch1_gain:     4 bytes
 *   ch1_offset:   4 bytes
 *   ch2_is_valid: 1 byte
 *   ch2_gain:     4 bytes
 *   ch2_offset:   4 bytes
 *   slave_addr:   2 bytes
 *   baud_code:    2 bytes
 *   parity_code:  2 bytes
 *   Total:       24 bytes
 */
typedef struct __attribute__((packed)) {
    /* 校准参数 */
    uint8_t  ch1_is_valid;
    float    ch1_gain;
    float    ch1_offset;
    uint8_t  ch2_is_valid;
    float    ch2_gain;
    float    ch2_offset;

    /* 通信配置 */
    uint16_t slave_addr;
    uint16_t baud_code;
    uint16_t parity_code;
} NVR_Params_t;

/**
 * @brief 追加日志记录结构体（36 bytes, 4字节对齐）
 *
 * 结构体布局：
 *   seq:     4 bytes (偏移 0)
 *   crc16:   2 bytes (偏移 4)
 *   len:     2 bytes (偏移 6)
 *   params: 24 bytes (偏移 8)
 *   magic:   4 bytes (偏移 32, 最后写入作为提交标记)
 *   Total:  36 bytes
 */
typedef struct __attribute__((packed, aligned(4))) {
    uint32_t     seq;
    uint16_t     crc16;
    uint16_t     len;
    NVR_Params_t params;
    uint32_t     magic;
} NVR_Record_t;

/* 静态大小约束验证 */
_Static_assert(sizeof(NVR_Params_t) == 24, "NVR_Params_t must be 24 bytes");
_Static_assert(sizeof(NVR_Record_t) == 36, "NVR_Record_t must be 36 bytes");
_Static_assert((sizeof(NVR_Record_t) % 4U) == 0U,
                "NVR_Record_t must be 4-byte aligned for AHB Flash writes");

/**
 * @brief NVR 模块初始化
 * @note  上电后应首先调用，加载 Flash 参数到 RAM 或回退默认值
 */
void NVR_Init(void);

/**
 * @brief 从 Flash 加载上次保存的参数
 * @return 0=失败/无有效记录, 1=成功
 */
uint8_t NVR_Load(void);

/**
 * @brief 保存当前 RAM 参数到 Flash
 * @return 0=失败, 1=成功
 * @note 采用追加日志方式，触发垃圾回收时可能耗时较长
 */
uint8_t NVR_Save(void);

/**
 * @brief 计算 CRC16
 * @param data 数据指针
 * @param len  数据长度（字节）
 * @return CRC16 值
 */
uint16_t NVR_CalcCRC16(const uint8_t* data, uint16_t len);

/* 校准参数访问接口 */
void NVR_GetCalibParams(uint8_t channel, uint8_t* is_valid, float* gain, float* offset);
void NVR_SetCalibParams(uint8_t channel, uint8_t is_valid, float gain, float offset);

/* 通信配置访问接口 */
uint16_t NVR_GetSlaveAddr(void);
void     NVR_SetSlaveAddr(uint16_t addr);
uint16_t NVR_GetBaudCode(void);
void     NVR_SetBaudCode(uint16_t code);
uint16_t NVR_GetParityCode(void);
void     NVR_SetParityCode(uint16_t code);

/* 完整参数访问 */
void NVR_GetAllParams(NVR_Params_t* params);
void NVR_SetAllParams(const NVR_Params_t* params);

/* 运行时参数注入：在 NVR_Init() 之后调用，直接设置 RAM 镜像，绕过 Flash 重载。
 * ModbusPort_Init() 内部会再次调用 NVR_Init()，此函数可在两次 Init 之间注入参数。 */
void NVR_SetRuntimeParams(const NVR_Params_t* params);

#ifdef NVR_HOST_TEST
uint32_t* NVR_Sim_GetPageA(void);
uint32_t* NVR_Sim_GetPageB(void);

/* 可注入失败机制（供测试使用） */
void NVR_Sim_SetNextSaveFailure(uint8_t failCount);
#endif

#ifdef __cplusplus
}
#endif

#endif /* NVR_PARAMS_H */

/*********************************End of File**********************************/
