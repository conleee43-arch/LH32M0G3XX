/******************************************************************************
 * rtd_calibrate_test.c - 校准模块 PC 运行环境测试
 *
 * 验证 RtdCalibrate_Init/Save 与 NVR 的闭环集成
 * 编译: clang-cl /DNVR_HOST_TEST /Fe:rtd_calibrate_test.exe rtd_calibrate_test.c
 ******************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "rtd/rtd_calibrate.h"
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
 * 辅助函数
 *============================================================================*/

/* 清空模拟 Flash，确保干净状态 */
static void clear_sim_flash(void)
{
    memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
    memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);
}

/*============================================================================*
 * 测试用例
 *============================================================================*/

static void test_default_init_loads_nvr_params(void)
{
    printf("\n=== Test: Default Init Loads NVR Params ===\n");

    /* 清空 Flash，使用默认值 */
    clear_sim_flash();
    NVR_Init();
    RtdCalibrate_Init();

    /* 验证默认值从 NVR 加载 */
    float gain1, offset1, gain2, offset2;
    RtdCalibrate_GetParams(0U, &gain1, &offset1);
    RtdCalibrate_GetParams(1U, &gain2, &offset2);

    TEST_ASSERT_FLOAT_EQ(gain1, NVR_DEFAULT_CH_GAIN, "CH1 default gain == 1.0");
    TEST_ASSERT_FLOAT_EQ(offset1, NVR_DEFAULT_CH_OFFSET, "CH1 default offset == 0.0");
    TEST_ASSERT_FLOAT_EQ(gain2, NVR_DEFAULT_CH_GAIN, "CH2 default gain == 1.0");
    TEST_ASSERT_FLOAT_EQ(offset2, NVR_DEFAULT_CH_OFFSET, "CH2 default offset == 0.0");
}

static void test_save_and_reinit_recovery(void)
{
    printf("\n=== Test: Save -> ReInit -> Recovery ===\n");

    /* 清空 Flash，模拟首次上电 */
    clear_sim_flash();
    NVR_Init();

    /* 设置自定义校准参数 */
    RtdCalibrate_SetParams(0U, 1.5f, 2.5f);
    RtdCalibrate_SetParams(1U, 0.8f, -1.2f);

    /* 保存到 NVR */
    uint8_t save_result = RtdCalibrate_Save();
    TEST_ASSERT_EQ(save_result, 1U, "RtdCalibrate_Save() succeeds");

    /* 重新初始化（模拟重启） */
    NVR_Init();
    RtdCalibrate_Init();

    /* 验证参数已恢复 */
    float gain1, offset1, gain2, offset2;
    RtdCalibrate_GetParams(0U, &gain1, &offset1);
    RtdCalibrate_GetParams(1U, &gain2, &offset2);

    TEST_ASSERT_FLOAT_EQ(gain1, 1.5f, "CH1 gain recovered after re-init");
    TEST_ASSERT_FLOAT_EQ(offset1, 2.5f, "CH1 offset recovered after re-init");
    TEST_ASSERT_FLOAT_EQ(gain2, 0.8f, "CH2 gain recovered after re-init");
    TEST_ASSERT_FLOAT_EQ(offset2, -1.2f, "CH2 offset recovered after re-init");
}

static void test_save_twice_retains_latest(void)
{
    printf("\n=== Test: Save Twice -> Retains Latest ===\n");

    /* 清空 Flash */
    clear_sim_flash();
    NVR_Init();

    /* 第一次设置和保存 */
    RtdCalibrate_SetParams(0U, 1.0f, 0.0f);
    uint8_t result1 = RtdCalibrate_Save();
    TEST_ASSERT_EQ(result1, 1U, "First save succeeds");

    /* 第二次设置和保存 */
    RtdCalibrate_SetParams(0U, 2.0f, 1.0f);
    uint8_t result2 = RtdCalibrate_Save();
    TEST_ASSERT_EQ(result2, 1U, "Second save succeeds");

    /* 重新初始化 */
    NVR_Init();
    RtdCalibrate_Init();

    /* 验证加载的是第二次保存的值 */
    float gain, offset;
    RtdCalibrate_GetParams(0U, &gain, &offset);

    TEST_ASSERT_FLOAT_EQ(gain, 2.0f, "Latest gain (2.0) loaded after re-init");
    TEST_ASSERT_FLOAT_EQ(offset, 1.0f, "Latest offset (1.0) loaded after re-init");
}

static void test_rtd_calibrate_save_returns_success_in_host_mode(void)
{
    printf("\n=== Test: RtdCalibrate_Save Returns Success in Host Mode ===\n");

    /* 清空 Flash */
    clear_sim_flash();
    NVR_Init();

    /* 设置参数 */
    RtdCalibrate_SetParams(0U, 1.5f, 2.5f);

    /* 在 NVR_HOST_TEST 模式下，RtdCalibrate_Save() 应该成功返回 1 */
    uint8_t save_result = RtdCalibrate_Save();
    TEST_ASSERT_EQ(save_result, 1U, "RtdCalibrate_Save returns 1 (success) in NVR_HOST_TEST mode");
}

static void test_apply_calibration(void)
{
    printf("\n=== Test: Apply Calibration ===\n");

    /* 清空 Flash */
    clear_sim_flash();
    NVR_Init();
    RtdCalibrate_Init();

    /* 设置校准参数: gain=2.0, offset=10.0 */
    RtdCalibrate_SetParams(0U, 2.0f, 10.0f);

    /* 应用校准: (100 * 2.0) + 10.0 = 210.0 */
    float raw = 100.0f;
    float calibrated = RtdCalibrate_Apply(0U, raw);

    TEST_ASSERT_FLOAT_EQ(calibrated, 210.0f, "Calibration applied correctly: (100*2.0)+10.0");
}

static void test_calibration_not_valid_skipped(void)
{
    printf("\n=== Test: Calibration Not Valid Skipped ===\n");

    /* 清空 Flash */
    clear_sim_flash();
    NVR_Init();

    /* 先保存一个 is_valid=0 的记录到 NVR */
    NVR_SetCalibParams(0U, 0U, 2.0f, 10.0f);  /* is_valid=0 */
    (void)NVR_Save();

    /* 重新初始化，这会将 is_valid=0 加载到校准 RAM */
    NVR_Init();
    RtdCalibrate_Init();

    float raw = 100.0f;
    float calibrated = RtdCalibrate_Apply(0U, raw);

    /* 当 is_valid=0 时，应该返回原始值 */
    TEST_ASSERT_FLOAT_EQ(calibrated, raw, "When is_valid=0, returns raw value");
}

/*============================================================================*
 * 主函数
 *============================================================================*/

int main(void)
{
    printf("========================================\n");
    printf("RTD Calibrate Test Suite\n");
    printf("========================================\n");

    /* 基础测试 */
    test_default_init_loads_nvr_params();
    test_save_and_reinit_recovery();
    test_save_twice_retains_latest();
    test_rtd_calibrate_save_returns_success_in_host_mode();
    test_apply_calibration();
    test_calibration_not_valid_skipped();

    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n",
           g_tests_passed, g_tests_run);
    printf("========================================\n");

    return (g_tests_passed == g_tests_run) ? 0 : 1;
}

/*********************************End of File**********************************/
