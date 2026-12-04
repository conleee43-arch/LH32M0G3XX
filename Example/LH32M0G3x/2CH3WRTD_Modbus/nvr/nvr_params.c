/******************************************************************************
 * nvr_params.c - NVR 参数持久化存储驱动实现
 *
 * 设计：追加日志式存储 + 双页切换垃圾回收
 *
 * Task 2 阶段：仅实现骨架和 RAM 镜像
 *             Flash 读写操作预留接口，后续阶段实现
 ******************************************************************************/

#include "nvr_params.h"
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#ifndef NVR_HOST_TEST
#include "lh32m0xx_lhl.h"
#endif

/*============================================================================*
 * PC 运行环境测试切面
 * 在 NVR_HOST_TEST 条件下，用 RAM 数组模拟 Flash Page
 *============================================================================*/
#ifdef NVR_HOST_TEST
#include <stdio.h>
#include <string.h>

/* RAM 模拟 Flash Page（用于 PC 运行环境测试） */
#define NVR_SIM_PAGE_SIZE  NVR_PAGE_SIZE

static uint32_t g_sim_page_a[NVR_SIM_PAGE_SIZE / sizeof(uint32_t)];
static uint32_t g_sim_page_b[NVR_SIM_PAGE_SIZE / sizeof(uint32_t)];
static bool g_sim_initialized = false;  /* 标记模拟 Flash 是否已初始化 */

/* 可注入失败机制 */
static uint8_t g_sim_save_failure_injection = 0;  /* 连续失败的次数 */

#define SIM_PAGE_ADDR(page_id) \
    ((page_id) == 0 ? g_sim_page_a : g_sim_page_b)

void NVR_Sim_Init(void)
{
    memset(g_sim_page_a, 0xFF, sizeof(g_sim_page_a));
    memset(g_sim_page_b, 0xFF, sizeof(g_sim_page_b));
}

void NVR_Sim_ErasePage(uint8_t page_id)
{
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    memset(page, 0xFF, NVR_SIM_PAGE_SIZE);
}

void NVR_Sim_WriteWord(uint8_t page_id, uint32_t offset, uint32_t value)
{
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    page[offset / sizeof(uint32_t)] = value;
}

uint32_t NVR_Sim_ReadWord(uint8_t page_id, uint32_t offset)
{
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    return page[offset / sizeof(uint32_t)];
}

void NVR_Sim_ReadPage(uint8_t page_id, uint32_t* buffer, uint32_t len)
{
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    uint32_t words = len / sizeof(uint32_t);
    memcpy(buffer, page, words * sizeof(uint32_t));
}

/* 测试状态查询（供测试程序使用） */
uint32_t* NVR_Sim_GetPageA(void) { return g_sim_page_a; }
uint32_t* NVR_Sim_GetPageB(void) { return g_sim_page_b; }

/* 设置下一次保存失败（用于测试失败路径） */
void NVR_Sim_SetNextSaveFailure(uint8_t failCount) {
    g_sim_save_failure_injection = failCount;
}

#else /* !NVR_HOST_TEST */
/* MCU 目标平台：使用真实 Flash 驱动 */
/* TODO: 后续 Task 实现 Flash 操作 */
#endif /* NVR_HOST_TEST */

/*============================================================================*
 * 私有变量
 *============================================================================*/

/* RAM 镜像 */
static NVR_Params_t g_nvr_params;

/* NVR 状态 */
static uint32_t g_nextSeq;        /* 下一条记录的序号 */
static uint8_t  g_activePage;      /* 当前活动页 (0=PageA, 1=PageB) */
static uint8_t  g_backupPage;      /* 当前备用页 */

/*============================================================================*
 * 私有函数声明
 *============================================================================*/

static void NVR_LoadDefaults(NVR_Params_t* params);
static bool NVR_IsRecordValid(const NVR_Record_t* record);
static bool NVR_FindLatestRecord(uint8_t page_id, NVR_Record_t* outRecord, uint32_t* outOffset);
static uint32_t NVR_FindNextWriteOffset(uint8_t page_id);
static bool NVR_WriteRecord(uint8_t page_id, uint32_t offset, const NVR_Record_t* record);
static bool NVR_RunGcAndSwitchPage(void);

/*============================================================================*
 * 公共接口实现
 *============================================================================*/

void NVR_Init(void)
{
    /* 初始化状态（初始指向 Page A/B） */
    g_nextSeq = 1U;
    g_activePage = 0U;    /* Page A */
    g_backupPage = 1U;     /* Page B */

#ifdef NVR_HOST_TEST
    /* PC 运行环境：首次调用时初始化模拟 Flash 为全 0xFF（擦除态） */
    /* 后续调用不重复初始化，保留已保存的数据 */
    if (!g_sim_initialized) {
        memset(g_sim_page_a, 0xFF, sizeof(g_sim_page_a));
        memset(g_sim_page_b, 0xFF, sizeof(g_sim_page_b));
        g_sim_initialized = true;
    }
#endif

    /* 上电后从 Flash 恢复参数（如果存在有效记录） */
    NVR_Load();
}

uint8_t NVR_Load(void)
{
    /* 扫描 Page A 和 Page B，找到最新有效记录 */
    NVR_Record_t record_a, record_b;
    uint32_t offset_a, offset_b;
    bool found_a = false, found_b = false;

    /* 扫描两页 */
    found_a = NVR_FindLatestRecord(g_activePage, &record_a, &offset_a);
    found_b = NVR_FindLatestRecord(g_backupPage, &record_b, &offset_b);

    if (found_a && found_b) {
        /* 两页都有有效记录，选择 seq 更大者 */
        if (record_a.seq >= record_b.seq) {
            g_nvr_params = record_a.params;
            g_nextSeq = record_a.seq + 1U;
        } else {
            g_nvr_params = record_b.params;
            g_nextSeq = record_b.seq + 1U;
            /* 交换活动页/备用页，使包含最新记录的页成为活动页 */
            uint8_t temp = g_activePage;
            g_activePage = g_backupPage;
            g_backupPage = temp;
        }
    } else if (found_a) {
        /* 仅 Page A 有有效记录 */
        g_nvr_params = record_a.params;
        g_nextSeq = record_a.seq + 1U;
    } else if (found_b) {
        /* 仅 Page B 有有效记录 */
        g_nvr_params = record_b.params;
        g_nextSeq = record_b.seq + 1U;
        /* 交换活动页/备用页 */
        g_activePage = g_backupPage;
        g_backupPage = (g_backupPage == 0U) ? 1U : 0U;
    } else {
        /* 两页都无有效记录，使用默认值 */
        NVR_LoadDefaults(&g_nvr_params);
        g_nextSeq = 1U;
    }

    return (found_a || found_b) ? 1U : 0U;
}

uint16_t NVR_CalcCRC16(const uint8_t* data, uint16_t len)
{
    /* CRC16-CCITT 计算（XModem） */
    uint16_t crc = 0x0000U;
    const uint16_t crc_table[256] = {
        0x0000U, 0x1021U, 0x2042U, 0x3063U, 0x4084U, 0x50A5U, 0x60C6U, 0x70E7U,
        0x8108U, 0x9129U, 0xA14AU, 0xB16BU, 0xC18CU, 0xD1ADU, 0xE1CEU, 0xF1EFU,
        0x1231U, 0x0210U, 0x3273U, 0x2252U, 0x52B5U, 0x4294U, 0x72F7U, 0x62D6U,
        0x9339U, 0x8318U, 0xB37BU, 0xA35AU, 0xD3BDU, 0xC39CU, 0xF3FFU, 0xE3DEU,
        0x2462U, 0x3443U, 0x0420U, 0x1401U, 0x64E6U, 0x74C7U, 0x44A4U, 0x5485U,
        0xA56AU, 0xB54BU, 0x8528U, 0x9509U, 0xE5EEU, 0xF5CFU, 0xC5ACU, 0xD58DU,
        0x3653U, 0x2672U, 0x1611U, 0x0630U, 0x76D7U, 0x66F6U, 0x5695U, 0x46B4U,
        0xB75BU, 0xA77AU, 0x9719U, 0x8738U, 0xF7DFU, 0xE7FEU, 0xD79DU, 0xC7BCU,
        0x48C4U, 0x58E5U, 0x6886U, 0x78A7U, 0x0840U, 0x1861U, 0x2802U, 0x3823U,
        0xC9CCU, 0xD9EDU, 0xE98EU, 0xF9AFU, 0x8948U, 0x9969U, 0xA90AU, 0xB92BU,
        0x5AF5U, 0x4AD4U, 0x7AB7U, 0x6A96U, 0x1A71U, 0x0A50U, 0x3A33U, 0x2A12U,
        0xDBFDU, 0xCBDCU, 0xFBBFU, 0xEB9EU, 0x9B79U, 0x8B58U, 0xBB3BU, 0xAB1AU,
        0x6CA6U, 0x7C87U, 0x4CE4U, 0x5CC5U, 0x2C22U, 0x3C03U, 0x0C60U, 0x1C41U,
        0xEDAEU, 0xFD8FU, 0xCDECU, 0xDDCDU, 0xAD2AU, 0xBD0BU, 0x8D68U, 0x9D49U,
        0x7E97U, 0x6EB6U, 0x5ED5U, 0x4EF4U, 0x3E13U, 0x2E32U, 0x1E51U, 0x0E70U,
        0xFF9FU, 0xEFBEU, 0xDFDDU, 0xCFFCU, 0xBF1BU, 0xAF3AU, 0x9F59U, 0x8F78U,
        0x9188U, 0x81A9U, 0xB1CAU, 0xA1EBU, 0xD10CU, 0xC12DU, 0xF14EU, 0xE16FU,
        0x1080U, 0x00A1U, 0x30C2U, 0x20E3U, 0x5004U, 0x4025U, 0x7046U, 0x6067U,
        0x83B9U, 0x9398U, 0xA3FBU, 0xB3DAU, 0xC33DU, 0xD31CU, 0xE37FU, 0xF35EU,
        0x02B1U, 0x1290U, 0x22F3U, 0x32D2U, 0x4235U, 0x5214U, 0x6277U, 0x7256U,
        0xB5E7U, 0xA5C6U, 0x95A5U, 0x8584U, 0xF563U, 0xE542U, 0xD521U, 0xC500U,
        0x34E2U, 0x24C3U, 0x14A0U, 0x0481U, 0x7466U, 0x6447U, 0x5424U, 0x4405U,
        0xA7DBU, 0xB7FAU, 0x8799U, 0x97B8U, 0xE75FU, 0xF77EU, 0xC71DU, 0xD73CU,
        0x26D3U, 0x36F2U, 0x0691U, 0x16B0U, 0x6657U, 0x7676U, 0x4615U, 0x5634U,
        0xD94CU, 0xC96DU, 0xF90EU, 0xE92FU, 0x99C8U, 0x89E9U, 0xB98AU, 0xA9ABU,
        0x5844U, 0x4865U, 0x7806U, 0x6827U, 0x18C0U, 0x08E1U, 0x3882U, 0x28A3U,
        0xCB7DU, 0xDB5CU, 0xEB3FU, 0xFB1EU, 0x8BF9U, 0x9BD8U, 0xABBBU, 0xBB9AU,
        0x4A75U, 0x5A54U, 0x6A37U, 0x7A16U, 0x0AF1U, 0x1AD0U, 0x2AB3U, 0x3A92U,
        0xFD2EU, 0xED0FU, 0xDD6CU, 0xCD4DU, 0xBDAAU, 0xAD8BU, 0x9DE8U, 0x8DC9U,
        0x7C26U, 0x6C07U, 0x5C64U, 0x4C45U, 0x3CA2U, 0x2C83U, 0x1CE0U, 0x0CC1U,
        0xEF1FU, 0xFF3EU, 0xCF5DU, 0xDF7CU, 0xAF9BU, 0xBFBAU, 0x8FD9U, 0x9FF8U,
        0x6E17U, 0x7E36U, 0x4E55U, 0x5E74U, 0x2E93U, 0x3EB2U, 0x0ED1U, 0x1EF0U
    };

    for (uint16_t i = 0U; i < len; i++) {
        crc = (crc << 8U) ^ crc_table[((crc >> 8U) ^ data[i]) & 0x00FFU];
    }

    return crc;
}

void NVR_GetCalibParams(uint8_t channel, uint8_t* is_valid, float* gain, float* offset)
{
    if (channel >= NVR_CALIB_CHANNEL_COUNT) {
        return;
    }

    if (is_valid != NULL && gain != NULL && offset != NULL) {
        *is_valid = (channel == 0U) ? g_nvr_params.ch1_is_valid : g_nvr_params.ch2_is_valid;
        *gain = (channel == 0U) ? g_nvr_params.ch1_gain : g_nvr_params.ch2_gain;
        *offset = (channel == 0U) ? g_nvr_params.ch1_offset : g_nvr_params.ch2_offset;
    }
}

void NVR_SetCalibParams(uint8_t channel, uint8_t is_valid, float gain, float offset)
{
    if (channel >= NVR_CALIB_CHANNEL_COUNT) {
        return;
    }

    if (channel == 0U) {
        g_nvr_params.ch1_is_valid = is_valid;
        g_nvr_params.ch1_gain = gain;
        g_nvr_params.ch1_offset = offset;
    } else {
        g_nvr_params.ch2_is_valid = is_valid;
        g_nvr_params.ch2_gain = gain;
        g_nvr_params.ch2_offset = offset;
    }
}

uint16_t NVR_GetSlaveAddr(void)
{
    return g_nvr_params.slave_addr;
}

void NVR_SetSlaveAddr(uint16_t addr)
{
    g_nvr_params.slave_addr = addr;
}

uint16_t NVR_GetBaudCode(void)
{
    return g_nvr_params.baud_code;
}

void NVR_SetBaudCode(uint16_t code)
{
    g_nvr_params.baud_code = code;
}

uint16_t NVR_GetParityCode(void)
{
    return g_nvr_params.parity_code;
}

void NVR_SetParityCode(uint16_t code)
{
    g_nvr_params.parity_code = code;
}

void NVR_GetAllParams(NVR_Params_t* params)
{
    if (params != NULL) {
        *params = g_nvr_params;
    }
}

void NVR_SetAllParams(const NVR_Params_t* params)
{
    if (params != NULL) {
        g_nvr_params = *params;
    }
}

/* 运行时参数注入：在 NVR_Init() 之后调用，直接设置 g_nvr_params。
 * ModbusPort_Init() 内部会再次调用 NVR_Init() -> NVR_Load()，
 * 此函数必须在 NVR_Init() 之后、ModbusPort_Init() 之前被调用，
 * 用于在两次 Init 之间注入参数。 */
void NVR_SetRuntimeParams(const NVR_Params_t* params)
{
    if (params != NULL) {
        g_nvr_params = *params;
    }
}

/*============================================================================*
 * 私有函数实现
 *============================================================================*/

static void NVR_LoadDefaults(NVR_Params_t* params)
{
    if (params != NULL) {
        params->ch1_is_valid = NVR_DEFAULT_CH_VALID;
        params->ch1_gain = NVR_DEFAULT_CH_GAIN;
        params->ch1_offset = NVR_DEFAULT_CH_OFFSET;
        params->ch2_is_valid = NVR_DEFAULT_CH_VALID;
        params->ch2_gain = NVR_DEFAULT_CH_GAIN;
        params->ch2_offset = NVR_DEFAULT_CH_OFFSET;
        params->slave_addr = NVR_DEFAULT_SLAVE_ADDR;
        params->baud_code = NVR_DEFAULT_BAUD_CODE;
        params->parity_code = NVR_DEFAULT_PARITY_CODE;
    }
}

#ifdef NVR_HOST_TEST
/* PC 运行环境：记录有效性判断 */
static bool NVR_IsRecordValid(const NVR_Record_t* record)
{
    if (record == NULL) {
        return false;
    }

    /* 检查 magic 标记 */
    if (record->magic != NVR_RECORD_MAGIC_VALID) {
        return false;
    }

    /* 检查长度 */
    if (record->len != sizeof(record->params)) {
        return false;
    }

    /* 检查 CRC */
    uint16_t expected_crc = NVR_CalcCRC16((const uint8_t*)&record->params,
                                           sizeof(record->params));
    return (record->crc16 == expected_crc);
}

/* PC 运行环境：查找最新有效记录 */
static bool NVR_FindLatestRecord(uint8_t page_id, NVR_Record_t* outRecord, uint32_t* outOffset)
{
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    uint32_t offset = 0U;
    NVR_Record_t* record = (NVR_Record_t*)page;
    NVR_Record_t latest;
    uint32_t latest_offset = 0U;
    bool found = false;

    /* 顺序扫描整页 */
    while (offset + sizeof(NVR_Record_t) <= NVR_PAGE_SIZE) {
        /* 检查 magic 标记（未写入区域全是 0xFF） */
        if (record->magic == NVR_RECORD_MAGIC_VALID) {
            /* magic 正确，检查 CRC */
            uint16_t expected_crc = NVR_CalcCRC16((const uint8_t*)&record->params,
                                                   sizeof(record->params));
            if (record->crc16 == expected_crc && record->len == sizeof(record->params)) {
                /* 有效记录 */
                if (!found || record->seq > latest.seq) {
                    latest = *record;
                    latest_offset = offset;
                    found = true;
                }
            }
        }
        record++;
        offset += sizeof(NVR_Record_t);
    }

    if (found && outRecord != NULL) {
        *outRecord = latest;
    }
    if (outOffset != NULL) {
        *outOffset = latest_offset;
    }

    return found;
}

/* PC 运行环境：查找下一个可写入偏移 */
static uint32_t NVR_FindNextWriteOffset(uint8_t page_id)
{
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    uint32_t offset = 0U;
    NVR_Record_t* record = (NVR_Record_t*)page;

    while (offset + sizeof(NVR_Record_t) <= NVR_PAGE_SIZE) {
        /* 找到 magic 不为 VALID 的位置 */
        if (record->magic != NVR_RECORD_MAGIC_VALID) {
            /* 检查是否是完全擦除态（未写入区域） */
            if (record->magic == NVR_RECORD_MAGIC_ERASED) {
                return offset;
            }
            /* magic 不为 VALID 且不为擦除态，说明有半写记录 */
            /* 继续查找下一个位置 */
        }
        record++;
        offset += sizeof(NVR_Record_t);
    }

    return offset;  /* 返回页末尾 */
}

/* PC 运行环境：写单条记录（先写 payload，最后写 magic） */
static bool NVR_WriteRecord(uint8_t page_id, uint32_t offset, const NVR_Record_t* record)
{
    if (record == NULL || offset + sizeof(NVR_Record_t) > NVR_PAGE_SIZE) {
        return false;
    }

    /* 固定顺序：
     * 1. 写 seq/crc16/len/params
     * 2. 最后单独写 magic
     */
    uint32_t* page = SIM_PAGE_ADDR(page_id);
    uint32_t word_offset = offset / sizeof(uint32_t);

    /* 写入 seq (4 bytes) */
    page[word_offset++] = record->seq;
    /* 写入 crc16/len (4 bytes)
     * 小端布局：偏移4= crc16(低16位), 偏移6= len(高16位) */
    page[word_offset++] = ((uint32_t)record->len << 16U) | record->crc16;
    /* 写入 params (24 bytes = 6 * 4 bytes) */
    const uint32_t* params_words = (const uint32_t*)&record->params;
    for (int i = 0; i < 6; i++) {
        page[word_offset++] = params_words[i];
    }
    /* 最后写入 magic (4 bytes) */
    page[word_offset++] = NVR_RECORD_MAGIC_VALID;

    return true;
}

/* PC 运行环境：双页切换垃圾回收 */
static bool NVR_RunGcAndSwitchPage(void)
{
    /* 步骤：
     * 1. 擦除备用页
     * 2. 从活动页取最后一条有效记录
     * 3. 拷贝到备用页首条
     * 4. 交换活动页/备用页
     */
    NVR_Record_t latest_record;
    uint32_t latest_offset;

    if (!NVR_FindLatestRecord(g_activePage, &latest_record, &latest_offset)) {
        /* 活动页无有效记录，无法执行垃圾回收 */
        return false;
    }

    /* 1. 擦除备用页 */
    NVR_Sim_ErasePage(g_backupPage);

    /* 2-3. 拷贝到备用页首条 */
    if (!NVR_WriteRecord(g_backupPage, 0U, &latest_record)) {
        return false;
    }

    /* 4. 交换活动页/备用页 */
    uint8_t temp = g_activePage;
    g_activePage = g_backupPage;
    g_backupPage = temp;

return true;
}
#else /* !NVR_HOST_TEST - 固件版本，后续 Task 接入真实 Flash 驱动 */
static uint32_t NVR_GetPageBaseAddress(uint8_t page_id)
{
    return (page_id == 0U) ? NVR_PAGE_A_ADDR : NVR_PAGE_B_ADDR;
}

static FLASH_PAGE_t NVR_GetFlashPage(uint8_t page_id)
{
    return (page_id == 0U) ? FLASH_PAGE_28 : FLASH_PAGE_29;
}

static bool NVR_IsRecordValid(const NVR_Record_t* record)
{
    if (record == NULL) {
        return false;
    }
    /* 检查 magic 标记 */
    if (record->magic != NVR_RECORD_MAGIC_VALID) {
        return false;
    }
    /* 检查长度 */
    if (record->len != sizeof(record->params)) {
        return false;
    }
    /* 检查 CRC */
    uint16_t expected_crc = NVR_CalcCRC16((const uint8_t*)&record->params,
                                           sizeof(record->params));
    return (record->crc16 == expected_crc);
}

static bool NVR_FindLatestRecord(uint8_t page_id, NVR_Record_t* outRecord, uint32_t* outOffset)
{
    const uint8_t* page = (const uint8_t*)NVR_GetPageBaseAddress(page_id);
    uint32_t offset = 0U;
    const NVR_Record_t* record = (const NVR_Record_t*)page;
    NVR_Record_t latest = {0};
    uint32_t latest_offset = 0U;
    bool found = false;

    while (offset + sizeof(NVR_Record_t) <= NVR_PAGE_SIZE) {
        if (NVR_IsRecordValid(record)) {
            if (!found || record->seq > latest.seq) {
                latest = *record;
                latest_offset = offset;
                found = true;
            }
        }
        record++;
        offset += sizeof(NVR_Record_t);
    }

    if (found && outRecord != NULL) {
        *outRecord = latest;
    }
    if (outOffset != NULL) {
        *outOffset = latest_offset;
    }

    return found;
}

static uint32_t NVR_FindNextWriteOffset(uint8_t page_id)
{
    const uint8_t* page = (const uint8_t*)NVR_GetPageBaseAddress(page_id);
    uint32_t offset = 0U;
    const NVR_Record_t* record = (const NVR_Record_t*)page;

    while (offset + sizeof(NVR_Record_t) <= NVR_PAGE_SIZE) {
        if (record->magic != NVR_RECORD_MAGIC_VALID) {
            if (record->magic == NVR_RECORD_MAGIC_ERASED) {
                return offset;
            }
        }
        record++;
        offset += sizeof(NVR_Record_t);
    }

    return offset;
}

static bool NVR_WriteRecord(uint8_t page_id, uint32_t offset, const NVR_Record_t* record)
{
    uint32_t payload_words[8];
    uint32_t page_base;
    uint32_t magic_word = NVR_RECORD_MAGIC_VALID;

    if (record == NULL || offset + sizeof(NVR_Record_t) > NVR_PAGE_SIZE) {
        return false;
    }

    page_base = NVR_GetPageBaseAddress(page_id);
    payload_words[0] = record->seq;
    payload_words[1] = ((uint32_t)record->len << 16U) | record->crc16;
    memcpy(&payload_words[2], &record->params, sizeof(record->params));

    if (LHL_FLASH_Program(page_base + offset, payload_words,
                          (uint16_t)(sizeof(payload_words) / sizeof(payload_words[0])),
                          LHL_LNG_TIMEOUT) != LHL_OK) {
        return false;
    }

    if (LHL_FLASH_Program(page_base + offset + offsetof(NVR_Record_t, magic),
                          &magic_word, 1U, LHL_LNG_TIMEOUT) != LHL_OK) {
        return false;
    }

    return true;
}

static bool NVR_RunGcAndSwitchPage(void)
{
    NVR_Record_t latest_record;
    uint32_t latest_offset;

    if (!NVR_FindLatestRecord(g_activePage, &latest_record, &latest_offset)) {
        return false;
    }

    if (LHL_FLASH_Erase(NVR_GetFlashPage(g_backupPage),
                        NVR_GetFlashPage(g_backupPage),
                        LHL_LNG_TIMEOUT) != LHL_OK) {
        return false;
    }

    if (!NVR_WriteRecord(g_backupPage, 0U, &latest_record)) {
        return false;
    }

    {
        uint8_t temp = g_activePage;
        g_activePage = g_backupPage;
        g_backupPage = temp;
    }

    return true;
}
#endif /* !NVR_HOST_TEST */

/*============================================================================*
 * NVR_Save 实现
 *============================================================================*/
uint8_t NVR_Save(void)
{
#ifdef NVR_HOST_TEST
    /* 检查是否需要注入失败 */
    if (g_sim_save_failure_injection > 0) {
        g_sim_save_failure_injection--;
        return 0U;  /* 注入失败 */
    }
#endif

    /* 1. 构造记录 */
    NVR_Record_t record;
    uint32_t write_offset;

    record.seq = g_nextSeq;
    record.len = sizeof(record.params);
    record.params = g_nvr_params;
    record.crc16 = NVR_CalcCRC16((const uint8_t*)&record.params, sizeof(record.params));
    /* magic 稍后写入 */

    /* 2. 查找下一个写入位置 */
    write_offset = NVR_FindNextWriteOffset(g_activePage);

    /* 3. 检查空间是否足够（需要 36 bytes） */
    if (write_offset + sizeof(NVR_Record_t) > NVR_PAGE_SIZE) {
        if (!NVR_RunGcAndSwitchPage()) {
            return 0U;
        }
        write_offset = NVR_FindNextWriteOffset(g_activePage);
    }

    /* 4. 追加写入（先写 payload，最后写 magic） */
    if (!NVR_WriteRecord(g_activePage, write_offset, &record)) {
        return 0U;
    }

    /* 5. 更新序列号 */
    g_nextSeq++;

    return 1U;
}

/*********************************End of File**********************************/
