/******************************************************************************
 * nvr_params_test.c - NVR 参数持久化 PC 运行环境测试
 *
 * 使用 clang-cl 编译，在 PC 端验证 NVR 模块核心逻辑
 * 编译: clang-cl /DNVR_HOST_TEST /Fe:nvr_params_test.exe nvr_params_test.c
 ******************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "nvr/nvr_params.h"

/*============================================================================*
 * 测试框架
 *============================================================================*/

static int g_tests_run = 0;
static int g_tests_passed = 0;

#define TEST_ASSERT(cond, msg) do { \
    g_tests_run++; \
    if (cond) { \
        g_tests_passed++; \
        printf("[PASS] %s\n", msg); \
    } else { \
        printf("[FAIL] %s\n", msg); \
    } \
} while(0)

#define TEST_ASSERT_EQ(a, b, msg) do { \
    g_tests_run++; \
    if ((a) == (b)) { \
        g_tests_passed++; \
        printf("[PASS] %s\n", msg); \
    } else { \
        printf("[FAIL] %s (expected %d, got %d)\n", msg, (int)(b), (int)(a)); \
    } \
} while(0)

#define TEST_ASSERT_FLOAT_EQ(a, b, msg) do { \
    g_tests_run++; \
    float diff = (a) > (b) ? (a) - (b) : (b) - (a); \
    if (diff < 0.0001f) { \
        g_tests_passed++; \
        printf("[PASS] %s\n", msg); \
    } else { \
        printf("[FAIL] %s (expected %.6f, got %.6f)\n", msg, (double)(b), (double)(a)); \
    } \
} while(0)

/*============================================================================*
 * 测试用例
 *============================================================================*/

static void test_struct_sizes(void)
{
    printf("\n=== Test: Struct Sizes ===\n");

    TEST_ASSERT_EQ(sizeof(NVR_Params_t), 24U,
        "sizeof(NVR_Params_t) == 24");
    TEST_ASSERT_EQ(sizeof(NVR_Record_t), 36U,
        "sizeof(NVR_Record_t) == 36");
    TEST_ASSERT_EQ(sizeof(NVR_Record_t) % 4U, 0U,
        "NVR_Record_t is 4-byte aligned");
}

static void test_default_values(void)
{
    printf("\n=== Test: Default Values ===\n");

    NVR_Init();

    uint8_t is_valid;
    float gain, offset;

    /* CH1 默认值 */
    NVR_GetCalibParams(0U, &is_valid, &gain, &offset);
    TEST_ASSERT_EQ(is_valid, NVR_DEFAULT_CH_VALID,
        "CH1 default is_valid == 1");
    TEST_ASSERT_FLOAT_EQ(gain, NVR_DEFAULT_CH_GAIN,
        "CH1 default gain == 1.0");
    TEST_ASSERT_FLOAT_EQ(offset, NVR_DEFAULT_CH_OFFSET,
        "CH1 default offset == 0.0");

    /* CH2 默认值 */
    NVR_GetCalibParams(1U, &is_valid, &gain, &offset);
    TEST_ASSERT_EQ(is_valid, NVR_DEFAULT_CH_VALID,
        "CH2 default is_valid == 1");
    TEST_ASSERT_FLOAT_EQ(gain, NVR_DEFAULT_CH_GAIN,
        "CH2 default gain == 1.0");
    TEST_ASSERT_FLOAT_EQ(offset, NVR_DEFAULT_CH_OFFSET,
        "CH2 default offset == 0.0");

    /* 通信配置默认值 */
    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), NVR_DEFAULT_SLAVE_ADDR,
        "default slave_addr == 0x50");
    TEST_ASSERT_EQ(NVR_GetBaudCode(), NVR_DEFAULT_BAUD_CODE,
        "default baud_code == 3 (9600)");
    TEST_ASSERT_EQ(NVR_GetParityCode(), NVR_DEFAULT_PARITY_CODE,
        "default parity_code == 0");
}

static void test_crc16_stability(void)
{
    printf("\n=== Test: CRC16 Stability ===\n");

    /* 测试固定输入的 CRC16 稳定性 */
    uint8_t data1[] = { 0x01, 0x02, 0x03, 0x04 };
    uint8_t data2[] = { 0x01, 0x02, 0x03, 0x04 };
    uint8_t data3[] = { 0x01, 0x02, 0x03, 0x05 };

    uint16_t crc1 = NVR_CalcCRC16(data1, sizeof(data1));
    uint16_t crc2 = NVR_CalcCRC16(data2, sizeof(data2));
    uint16_t crc3 = NVR_CalcCRC16(data3, sizeof(data3));

    /* 相同输入必须得到相同输出 */
    TEST_ASSERT_EQ(crc1, crc2,
        "CRC16(0x01,0x02,0x03,0x04) is deterministic");

    /* 不同输入应该得到不同输出 */
    TEST_ASSERT(crc1 != crc3,
        "CRC16(0x01,0x02,0x03,0x04) != CRC16(0x01,0x02,0x03,0x05)");

/* 验证特定值（用于回归测试） */
    TEST_ASSERT_EQ(crc1, 3331U,
        "CRC16(0x01,0x02,0x03,0x04) == 3331");
}

static void test_calib_params_get_set(void)
{
    printf("\n=== Test: Calib Params Get/Set ===\n");

    NVR_Init();

    /* 设置 CH1 */
    NVR_SetCalibParams(0U, 1U, 1.5f, 2.5f);
    uint8_t is_valid;
    float gain, offset;
    NVR_GetCalibParams(0U, &is_valid, &gain, &offset);
    TEST_ASSERT_EQ(is_valid, 1U, "CH1 set/get is_valid");
    TEST_ASSERT_FLOAT_EQ(gain, 1.5f, "CH1 set/get gain");
    TEST_ASSERT_FLOAT_EQ(offset, 2.5f, "CH1 set/get offset");

    /* 设置 CH2 */
    NVR_SetCalibParams(1U, 0U, 0.8f, -1.2f);
    NVR_GetCalibParams(1U, &is_valid, &gain, &offset);
    TEST_ASSERT_EQ(is_valid, 0U, "CH2 set/get is_valid");
    TEST_ASSERT_FLOAT_EQ(gain, 0.8f, "CH2 set/get gain");
    TEST_ASSERT_FLOAT_EQ(offset, -1.2f, "CH2 set/get offset");
}

static void test_comm_params_get_set(void)
{
    printf("\n=== Test: Comm Params Get/Set ===\n");

    NVR_Init();

    /* 设置通信参数 */
    NVR_SetSlaveAddr(0x01U);
    NVR_SetBaudCode(5U);
    NVR_SetParityCode(2U);

    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), 0x01U,
        "slave_addr set/get");
    TEST_ASSERT_EQ(NVR_GetBaudCode(), 5U,
        "baud_code set/get");
    TEST_ASSERT_EQ(NVR_GetParityCode(), 2U,
        "parity_code set/get");
}

static void test_all_params_get_set(void)
{
    printf("\n=== Test: All Params Get/Set ===\n");

    NVR_Init();

    /* 构造完整参数集 */
    NVR_Params_t params;
    params.ch1_is_valid = 1U;
    params.ch1_gain = 1.1f;
    params.ch1_offset = 0.1f;
    params.ch2_is_valid = 0U;
    params.ch2_gain = 0.9f;
    params.ch2_offset = -0.2f;
    params.slave_addr = 0x02U;
    params.baud_code = 6U;
    params.parity_code = 1U;

    NVR_SetAllParams(&params);

    NVR_Params_t out_params;
    NVR_GetAllParams(&out_params);

    TEST_ASSERT_EQ(out_params.ch1_is_valid, params.ch1_is_valid,
        "ch1_is_valid set/get all");
    TEST_ASSERT_FLOAT_EQ(out_params.ch1_gain, params.ch1_gain,
        "ch1_gain set/get all");
    TEST_ASSERT_FLOAT_EQ(out_params.ch1_offset, params.ch1_offset,
        "ch1_offset set/get all");
    TEST_ASSERT_EQ(out_params.ch2_is_valid, params.ch2_is_valid,
        "ch2_is_valid set/get all");
    TEST_ASSERT_FLOAT_EQ(out_params.ch2_gain, params.ch2_gain,
        "ch2_gain set/get all");
    TEST_ASSERT_FLOAT_EQ(out_params.ch2_offset, params.ch2_offset,
        "ch2_offset set/get all");
    TEST_ASSERT_EQ(out_params.slave_addr, params.slave_addr,
        "slave_addr set/get all");
    TEST_ASSERT_EQ(out_params.baud_code, params.baud_code,
        "baud_code set/get all");
    TEST_ASSERT_EQ(out_params.parity_code, params.parity_code,
        "parity_code set/get all");
}

static void test_sim_flash_pages(void)
{
    printf("\n=== Test: Simulated Flash Pages ===\n");

    /* 验证模拟 Flash 页面地址 */
    uint32_t* page_a = NVR_Sim_GetPageA();
    uint32_t* page_b = NVR_Sim_GetPageB();

    TEST_ASSERT(page_a != NULL, "Page A pointer is not NULL");
    TEST_ASSERT(page_b != NULL, "Page B pointer is not NULL");
    TEST_ASSERT(page_a != page_b, "Page A and Page B are different");

    /* 验证页面大小 */
    size_t page_size = NVR_PAGE_SIZE / sizeof(uint32_t);
    TEST_ASSERT(page_size == 1024U,
        "Page contains 1024 uint32_t words (4KB)");
}

/*============================================================================*
 * Task 3: 启动恢复场景测试
 *============================================================================*/

/* 辅助函数：在模拟 Flash 中写入一条有效记录 */
static void write_valid_record(uint8_t page_id, uint32_t offset,
                               uint32_t seq, const NVR_Params_t* params)
{
    uint32_t* page = (page_id == 0U) ? NVR_Sim_GetPageA() : NVR_Sim_GetPageB();
    NVR_Record_t* record = (NVR_Record_t*)((uint8_t*)page + offset);

    record->seq = seq;
    record->len = sizeof(NVR_Params_t);
    record->params = *params;
    record->crc16 = NVR_CalcCRC16((const uint8_t*)&record->params, sizeof(NVR_Params_t));
    /* 最后写 magic */
    record->magic = NVR_RECORD_MAGIC_VALID;
}

/* 辅助函数：在模拟 Flash 中写入一条半写记录（无 magic） */
static void write_half_record(uint8_t page_id, uint32_t offset,
                              uint32_t seq, const NVR_Params_t* params)
{
    uint32_t* page = (page_id == 0U) ? NVR_Sim_GetPageA() : NVR_Sim_GetPageB();
    NVR_Record_t* record = (NVR_Record_t*)((uint8_t*)page + offset);

    record->seq = seq;
    record->len = sizeof(NVR_Params_t);
    record->params = *params;
    record->crc16 = NVR_CalcCRC16((const uint8_t*)&record->params, sizeof(NVR_Params_t));
    /* 不写 magic，模拟半写状态 */
}

/* 辅助函数：在模拟 Flash 中写入一条 CRC 错误的记录 */
static void write_bad_crc_record(uint8_t page_id, uint32_t offset,
                                 uint32_t seq, const NVR_Params_t* params)
{
    uint32_t* page = (page_id == 0U) ? NVR_Sim_GetPageA() : NVR_Sim_GetPageB();
    NVR_Record_t* record = (NVR_Record_t*)((uint8_t*)page + offset);

    record->seq = seq;
    record->len = sizeof(NVR_Params_t);
    record->params = *params;
    record->crc16 = 0x1234U;  /* 故意写错误的 CRC */
    record->magic = NVR_RECORD_MAGIC_VALID;
}

static void test_recovery_both_pages_empty(void)
{
    printf("\n=== Test: Recovery - Both Pages Empty ===\n");

    NVR_Init();

    /* 两页全空，期望使用默认值 */
    uint8_t result = NVR_Load();

    TEST_ASSERT_EQ(result, 0U, "Load returns 0 when both pages empty");

    /* 验证默认值 */
    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), NVR_DEFAULT_SLAVE_ADDR,
        "slave_addr defaults to 0x50");
    TEST_ASSERT_EQ(NVR_GetBaudCode(), NVR_DEFAULT_BAUD_CODE,
        "baud_code defaults to 3");
}

static void test_recovery_only_page_a_has_record(void)
{
    printf("\n=== Test: Recovery - Only Page A Has Record ===\n");

    NVR_Init();

    /* 在 Page A 写入一条有效记录 */
    NVR_Params_t params_a = {
        .ch1_is_valid = 1U, .ch1_gain = 1.1f, .ch1_offset = 0.1f,
        .ch2_is_valid = 1U, .ch2_gain = 0.9f, .ch2_offset = -0.2f,
        .slave_addr = 0x10U, .baud_code = 4U, .parity_code = 1U
    };
    write_valid_record(0U, 0U, 5U, &params_a);

    /* Page B 保持为空 */

    uint8_t result = NVR_Load();

    TEST_ASSERT_EQ(result, 1U, "Load returns 1 when Page A has record");

    /* 验证参数已恢复 */
    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), 0x10U,
        "slave_addr restored from Page A");
    TEST_ASSERT_EQ(NVR_GetBaudCode(), 4U,
        "baud_code restored from Page A");
    NVR_Params_t restored_a;
    NVR_GetAllParams(&restored_a);
    TEST_ASSERT_FLOAT_EQ(restored_a.ch1_gain, 1.1f,
        "ch1_gain restored from Page A");
}

static void test_recovery_page_b_newer_seq(void)
{
    printf("\n=== Test: Recovery - Page B Has Newer Seq ===\n");

    NVR_Init();

    /* Page A 写入旧记录 */
    NVR_Params_t params_a = {
        .ch1_is_valid = 1U, .ch1_gain = 1.0f, .ch1_offset = 0.0f,
        .ch2_is_valid = 1U, .ch2_gain = 1.0f, .ch2_offset = 0.0f,
        .slave_addr = 0x20U, .baud_code = 5U, .parity_code = 2U
    };
    write_valid_record(0U, 0U, 3U, &params_a);

    /* Page B 写入新记录 */
    NVR_Params_t params_b = {
        .ch1_is_valid = 1U, .ch1_gain = 2.0f, .ch1_offset = 0.5f,
        .ch2_is_valid = 1U, .ch2_gain = 1.5f, .ch2_offset = -0.3f,
        .slave_addr = 0x30U, .baud_code = 6U, .parity_code = 1U
    };
    write_valid_record(1U, 0U, 7U, &params_b);

    uint8_t result = NVR_Load();

    TEST_ASSERT_EQ(result, 1U, "Load returns 1 when both pages have records");

    /* 验证选中了 Page B 的更新记录 */
    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), 0x30U,
        "slave_addr restored from Page B (newer seq)");
    NVR_Params_t restored_b;
    NVR_GetAllParams(&restored_b);
    TEST_ASSERT_FLOAT_EQ(restored_b.ch1_gain, 2.0f,
        "ch1_gain restored from Page B (newer seq)");
}

static void test_recovery_bad_crc_ignored(void)
{
    printf("\n=== Test: Recovery - Bad CRC Ignored ===\n");

    /* 清空 Flash，确保干净状态 */
    memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
    memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);

    /* 先用 NVR_Save() 创建一条有效记录 */
    NVR_Init();
    NVR_SetSlaveAddr(0xFFU);
    NVR_SetBaudCode(7U);
    NVR_SetCalibParams(0U, 1U, 3.0f, 1.0f);
    uint8_t save_result = NVR_Save();
    TEST_ASSERT_EQ(save_result, 1U, "Save valid record first");

    /* 手动破坏 CRC（将 Page A 首条记录的 crc16 改错） */
    uint32_t* page_a = NVR_Sim_GetPageA();
    NVR_Record_t* record = (NVR_Record_t*)page_a;
    record->crc16 = 0x1234U;  /* 故意写错误的 CRC */

    /* 重新初始化，应该回退默认值 */
    NVR_Init();

    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), NVR_DEFAULT_SLAVE_ADDR,
        "Falls back to defaults when CRC is invalid");
}

static void test_recovery_half_record_ignored(void)
{
    printf("\n=== Test: Recovery - Half Record (no magic) Ignored ===\n");

    /* 清空 Flash，确保干净状态 */
    memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
    memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);

    /* 先用 NVR_Save() 创建一条有效记录 */
    NVR_Init();
    NVR_SetSlaveAddr(0xEEU);
    NVR_SetBaudCode(8U);
    NVR_SetCalibParams(0U, 1U, 4.0f, 2.0f);
    uint8_t save_result = NVR_Save();
    TEST_ASSERT_EQ(save_result, 1U, "Save valid record first");

    /* 手动破坏 magic（将 Page A 首条记录的 magic 擦除） */
    uint32_t* page_a = NVR_Sim_GetPageA();
    NVR_Record_t* record = (NVR_Record_t*)page_a;
    record->magic = NVR_RECORD_MAGIC_ERASED;  /* 模拟半写状态 */

    /* 重新初始化，应该回退默认值 */
    NVR_Init();

    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), NVR_DEFAULT_SLAVE_ADDR,
        "Falls back to defaults when magic is missing");
}

/*============================================================================*
 * Task 4: 保存后恢复场景测试
 *============================================================================*/

/* 辅助函数：写入一条 len 错误的记录 */
static void write_bad_len_record(uint8_t page_id, uint32_t offset,
                                 uint32_t seq, const NVR_Params_t* params)
{
    uint32_t* page = (page_id == 0U) ? NVR_Sim_GetPageA() : NVR_Sim_GetPageB();
    NVR_Record_t* record = (NVR_Record_t*)((uint8_t*)page + offset);

    record->seq = seq;
    record->len = 99U;  /* 故意写错误的长度 */
    record->params = *params;
    record->crc16 = NVR_CalcCRC16((const uint8_t*)&record->params, sizeof(NVR_Params_t));
    record->magic = NVR_RECORD_MAGIC_VALID;
}

static void test_first_boot_save(void)
{
    printf("\n=== Test: First Boot -> Save (No Prior memset) ===\n");

    /* 模拟首次上电：只调用 NVR_Init()，不显式清空 Flash */
    /* 此时 g_sim_page_a/b 是全 0（静态变量初始化），不是全 0xFF */
    NVR_Init();

    /* 设置参数并保存 */
    NVR_SetSlaveAddr(0x55U);
    NVR_SetBaudCode(5U);
    NVR_SetCalibParams(0U, 1U, 2.5f, -1.0f);

    uint8_t save_result = NVR_Save();
    TEST_ASSERT_EQ(save_result, 1U, "First boot save succeeds");

    /* 验证参数已保存 */
    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), 0x55U,
        "slave_addr correct after first boot save");
}

static void test_save_then_reinit_recovery(void)
{
    printf("\n=== Test: Save -> ReInit -> Recovery ===\n");

    /* 清空 Flash，模拟首次上电 */
    memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
    memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);

    /* 第一次初始化（全空页） */
    NVR_Init();

    /* 设置自定义参数 */
    NVR_SetSlaveAddr(0x55U);
    NVR_SetBaudCode(5U);
    NVR_SetCalibParams(0U, 1U, 2.5f, -1.0f);

    /* 保存到 Flash */
    uint8_t save_result = NVR_Save();
    TEST_ASSERT_EQ(save_result, 1U, "Save returns 1 on success");

    /* 再次初始化（模拟重启） */
    NVR_Init();

    /* 验证参数已恢复 */
    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), 0x55U,
        "slave_addr restored after re-init");
    TEST_ASSERT_EQ(NVR_GetBaudCode(), 5U,
        "baud_code restored after re-init");
    NVR_Params_t restored;
    NVR_GetAllParams(&restored);
    TEST_ASSERT_FLOAT_EQ(restored.ch1_gain, 2.5f,
        "ch1_gain restored after re-init");
    TEST_ASSERT_FLOAT_EQ(restored.ch1_offset, -1.0f,
        "ch1_offset restored after re-init");
}

static void test_save_twice_seq_increases(void)
{
    printf("\n=== Test: Save Twice -> Seq Increases ===\n");

    /* 清空 Flash，确保干净状态 */
    memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
    memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);

    NVR_Init();

    /* 第一次保存 */
    NVR_SetSlaveAddr(0x11U);
    uint8_t result1 = NVR_Save();
    TEST_ASSERT_EQ(result1, 1U, "First save succeeds");

    /* 第二次保存 */
    NVR_SetSlaveAddr(0x22U);
    uint8_t result2 = NVR_Save();
    TEST_ASSERT_EQ(result2, 1U, "Second save succeeds");

    /* 重新初始化，验证加载的是第二次保存的记录 */
    NVR_Init();

    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), 0x22U,
        "Latest record (seq2) loaded after re-init");
}

static void test_recovery_bad_len_ignored(void)
{
    printf("\n=== Test: Recovery - Bad Len Ignored ===\n");

    /* 清空 Flash，确保干净状态 */
    memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
    memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);

    /* 先用 NVR_Save() 创建一条有效记录 */
    NVR_Init();
    NVR_SetSlaveAddr(0x88U);
    NVR_SetBaudCode(9U);
    NVR_SetCalibParams(0U, 1U, 5.0f, 1.5f);
    uint8_t save_result = NVR_Save();
    TEST_ASSERT_EQ(save_result, 1U, "Save valid record first");

    /* 手动破坏 len（将 Page A 首条记录的 len 改错） */
    uint32_t* page_a = NVR_Sim_GetPageA();
    NVR_Record_t* record = (NVR_Record_t*)page_a;
    /* len 在偏移 6，低 16 位 */
    uint32_t* word_ptr = (uint32_t*)((uint8_t*)page_a + 4);
    *word_ptr = (0x1234U << 16U) | record->crc16;  /* 高 16 位写入错误的 len */

    /* 重新初始化，应该回退默认值 */
    NVR_Init();

    TEST_ASSERT_EQ(NVR_GetSlaveAddr(), NVR_DEFAULT_SLAVE_ADDR,
        "Falls back to defaults when len is invalid");
}

int main(void)
{
    printf("========================================\n");
    printf("NVR Params Test Suite\n");
    printf("========================================\n");

    test_struct_sizes();
    test_default_values();
    test_crc16_stability();
    test_calib_params_get_set();
    test_comm_params_get_set();
    test_all_params_get_set();
    test_sim_flash_pages();

    /* Task 3: 启动恢复场景测试 */
    test_recovery_both_pages_empty();
    test_recovery_only_page_a_has_record();
    test_recovery_page_b_newer_seq();
    test_recovery_bad_crc_ignored();
    test_recovery_half_record_ignored();

    /* Task 4: 保存后恢复场景测试 */
    test_first_boot_save();
    test_save_then_reinit_recovery();
    test_save_twice_seq_increases();
    test_recovery_bad_len_ignored();

    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n",
           g_tests_passed, g_tests_run);
    printf("========================================\n");

    return (g_tests_passed == g_tests_run) ? 0 : 1;
}

/*********************************End of File**********************************/
