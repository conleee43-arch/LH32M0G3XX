#!/usr/bin/env python3
"""
构建 LH32M0G3x LanShi 多通道 AFE 硬件同步采样与双 DMA 乒乓切换 PPT 演示资产：
1. 启动 headless Chromium 逐帧渲染 120 帧 (1280x720, t = i / 120)
2. 校验 DOM 无视口溢出 (scrollWidth <= 1280, scrollHeight <= 720)，导出 4 张关键帧 PNG:
   ppt_demo/keyframes/phase1.png ~ phase4.png (t = 0.12, 0.38, 0.62, 0.88)
3. 基于 4 阶段拼图构建 256 色 FASTOCTREE 调色板，合成 12 秒无缝循环 GIF:
   ppt_demo/LH32M0G3x_LanShi_Signal_Chain.gif (duration=100ms, loop=0, optimize=True)
4. 生成 16:9 演示文稿:
   ppt_demo/LH32M0G3x_LanShi_Signal_Chain_Demo.pptx (13.333" x 7.5", #F8FAFC 背景, 居中 GIF + 底部图注 + 60秒演讲者备注)
"""

from __future__ import annotations

import io
import time
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright
from pptx import Presentation
from pptx.dml.color import RGBColor
from pptx.enum.text import PP_ALIGN
from pptx.util import Inches, Pt


ROOT_DIR = Path(__file__).resolve().parent.parent
PPT_DEMO_DIR = Path(__file__).resolve().parent
HTML_PATH = PPT_DEMO_DIR / "lanshi_signal_chain.html"
KEYFRAMES_DIR = PPT_DEMO_DIR / "keyframes"
GIF_PATH = PPT_DEMO_DIR / "LH32M0G3x_LanShi_Signal_Chain.gif"
PPTX_PATH = PPT_DEMO_DIR / "LH32M0G3x_LanShi_Signal_Chain_Demo.pptx"

VIEWPORT_W = 1280
VIEWPORT_H = 720
TOTAL_FRAMES = 120
FRAME_DURATION_MS = 100
KEYFRAME_TS = {
    "phase1.png": 0.12,
    "phase2.png": 0.38,
    "phase3.png": 0.62,
    "phase4.png": 0.88,
}
PALETTE_SAMPLE_INDICES = (14, 46, 74, 106)


def launch_chromium(playwright):
    """启动 headless Chromium，若默认不可用则依次回退到 msedge / chrome。"""
    last_err = None
    for channel in (None, "msedge", "chrome"):
        try:
            kwargs = {"headless": True}
            if channel is not None:
                kwargs["channel"] = channel
            browser = playwright.chromium.launch(**kwargs)
            print(f"[Browser] 已启动 Chromium (channel={channel or 'default'})")
            return browser
        except Exception as exc:  # noqa: BLE001
            last_err = exc
    raise RuntimeError(f"无法启动任何 Chromium 浏览器: {last_err}")


def capture_frames_and_keyframes() -> list[Image.Image]:
    """使用 Playwright 确定性时间轴截取 4 个关键帧 PNG 与 120 帧动画序列。"""
    if not HTML_PATH.exists():
        raise FileNotFoundError(f"未找到 HTML 文件: {HTML_PATH}")

    KEYFRAMES_DIR.mkdir(parents=True, exist_ok=True)
    file_url = HTML_PATH.resolve().as_uri() + "?record=1"

    frames: list[Image.Image] = []
    with sync_playwright() as p:
        browser = launch_chromium(p)
        try:
            context = browser.new_context(
                viewport={"width": VIEWPORT_W, "height": VIEWPORT_H},
                device_scale_factor=1,
            )
            page = context.new_page()
            page.goto(file_url, wait_until="load")
            page.wait_for_function("typeof window.setTimelineProgress === 'function'")

            # 导出 4 个关键帧并校验 DOM 尺寸无视口溢出
            for fname, t_val in KEYFRAME_TS.items():
                page.evaluate(f"window.setTimelineProgress({t_val})")
                page.wait_for_timeout(20)
                dims = page.evaluate(
                    "() => ({sw: document.documentElement.scrollWidth, sh: document.documentElement.scrollHeight})"
                )
                if dims["sw"] > VIEWPORT_W or dims["sh"] > VIEWPORT_H:
                    raise RuntimeError(
                        f"关键帧 {fname} (t={t_val}) 出现视口溢出: "
                        f"scrollWidth={dims['sw']}, scrollHeight={dims['sh']}"
                    )
                kf_path = KEYFRAMES_DIR / fname
                page.screenshot(path=str(kf_path), type="png")
                print(
                    f"[Keyframe] 已保存 {kf_path.relative_to(ROOT_DIR)} "
                    f"(t={t_val}, {dims['sw']}x{dims['sh']})"
                )

            # 逐帧截取 120 帧用于 GIF 合成
            rgb_frames: list[Image.Image] = []
            for i in range(TOTAL_FRAMES):
                t_val = i / TOTAL_FRAMES
                page.evaluate(f"window.setTimelineProgress({t_val:.8f})")
                png_bytes = page.screenshot(type="png")
                rgb_frames.append(Image.open(io.BytesIO(png_bytes)).convert("RGB"))
                if (i + 1) % 30 == 0:
                    print(f"[Capture] 已截取 {i + 1}/{TOTAL_FRAMES} 帧")

            # 基于 4 个关键阶段拼图构建共享 256 色 FASTOCTREE 调色板
            collage = Image.new("RGB", (VIEWPORT_W, VIEWPORT_H))
            for idx, f_idx in enumerate(PALETTE_SAMPLE_INDICES):
                sub = rgb_frames[f_idx].resize(
                    (VIEWPORT_W // 2, VIEWPORT_H // 2),
                    Image.Resampling.BILINEAR,
                )
                collage.paste(
                    sub,
                    ((idx % 2) * (VIEWPORT_W // 2), (idx // 2) * (VIEWPORT_H // 2)),
                )
            palette_img = collage.quantize(
                colors=256,
                method=Image.Quantize.FASTOCTREE,
                dither=Image.Dither.NONE,
            )
            for img in rgb_frames:
                frames.append(img.quantize(palette=palette_img, dither=Image.Dither.NONE))
        finally:
            browser.close()

    return frames


def save_gif(frames: list[Image.Image]) -> float:
    """将量化后的 120 帧合成为 12 秒无限循环 GIF，返回体积 (MB)。"""
    if not frames:
        raise ValueError("frames 为空，无法生成 GIF")

    frames[0].save(
        GIF_PATH,
        save_all=True,
        append_images=frames[1:],
        duration=FRAME_DURATION_MS,
        loop=0,
        optimize=True,
    )
    size_mb = GIF_PATH.stat().st_size / (1024 * 1024)
    print(f"[GIF] 已生成 {GIF_PATH.relative_to(ROOT_DIR)} | 帧数={len(frames)} | 大小={size_mb:.2f} MB")
    if size_mb >= 8.0:
        raise RuntimeError(f"GIF 体积 {size_mb:.2f} MB 达到或超过 8 MB 上限，请优化画面静态面积或调色板。")
    return size_mb


def build_pptx() -> None:
    """生成 16:9 PPTX 演示文稿，居中嵌入 GIF、底部单行技术图注与 60 秒演讲者备注。"""
    prs = Presentation()
    prs.slide_width = Inches(13.333)
    prs.slide_height = Inches(7.5)

    blank_layout = prs.slide_layouts[6]
    slide = prs.slides.add_slide(blank_layout)

    # 幻灯片背景与画布 #F8FAFC 保持一致
    bg = slide.background
    fill = bg.fill
    fill.solid()
    fill.fore_color.rgb = RGBColor(0xF8, 0xFA, 0xFC)

    # 居中嵌入 16:9 GIF（高 7.16"，宽 12.729"，保持 16:9 原比例）
    gif_height = Inches(7.16)
    gif_width = Inches(12.729)
    gif_left = Inches((13.333 - 12.729) / 2.0)
    gif_top = Inches(0.03)
    slide.shapes.add_picture(str(GIF_PATH), gif_left, gif_top, width=gif_width, height=gif_height)

    # 底部单行居中技术图注（Microsoft YaHei 10.5pt）
    caption_box = slide.shapes.add_textbox(Inches(0.30), Inches(7.20), Inches(12.733), Inches(0.28))
    tf = caption_box.text_frame
    tf.word_wrap = False
    tf.margin_left = Pt(0)
    tf.margin_right = Pt(0)
    tf.margin_top = Pt(0)
    tf.margin_bottom = Pt(0)
    p = tf.paragraphs[0]
    p.alignment = PP_ALIGN.CENTER
    run = p.add_run()
    run.text = (
        "图：LH32M0G3x 多通道 AFE 硬件同步采样与双 DMA 乒乓切换动态演示（4 MHz · TIM2 320 ms · "
        "10 SPS · 200 uA · VREF 2.5 V · 48B 跳读 · 单帧中断低 CPU 占用）"
    )
    run.font.name = "Microsoft YaHei"
    run.font.size = Pt(10.5)
    run.font.color.rgb = RGBColor(0x33, 0x41, 0x55)

    # 60 秒演讲者备注（所有参数严格对照 main.c / afe_dma_sync.h / lh32m0xx_it.c）
    notes_slide = slide.notes_slide
    notes_tf = notes_slide.notes_text_frame
    notes_tf.text = (
        "【60秒演示口播与技术要点】\n"
        "1. 系统时钟与同步触发（Phase 1）：LH32M0G3x 主频通过内部 HSI/2 经 AHB DIV4、APB1/APB2 DIV1 "
        "统一配置为 4 MHz；TIM2 设 PSC=3999、ARR=319（计数时钟 1 kHz），以 320 ms 固定周期产生更新事件 TRGO，"
        "经 XLINK0（TIM2_TRGO -> ADC0_TRIG）硬件触发 ADC0，并通过 LHL_ADC_SetSync(ENABLE) 使能 SIMU 位，"
        "驱动 ADC1 与 ADC0 严格同步启动单次双极性采样（10 SPS，PGA=1，内部基准 VREF=2.5 V）。\n"
        "2. 三组通道分配与组 3 锁定：两路恒流源均固定 200 uA 档位。组 3 由 IEXC0=AIN3 与 ADC0=AIN4-AVSS 承担，"
        "全程锁定不切换以保障主测量链稳定；组 1（步骤一）与组 2（步骤二）分时复用 IEXC1（AIN2 <-> AIN5）与 "
        "ADC1（AIN0-AIN1 <-> AIN7-AIN8），循环交替实现“步骤一(组1+组3)”与“步骤二(组2+组3)”同步采集。\n"
        "3. DMA0 结果链（16B 间隔 48B 跳读 + 128B 乒乓双缓冲，Phase 2/4）：DMAMUX 将 REQUEST_SOURCE_ADC0 "
        "映射至 DMA_CHANNEL_0。DMA0 采用 4 个 32B 对齐 Scatter-Gather TCD，从 &pADC->IO_CONTROL_IOUT 以 16B "
        "数据宽度、Src_Interval_Factor=3（跨越 48B 地址间隔从 ADC0 跳读至 ADC1 结果窗口）连续写入 "
        "Dest_Interval_Factor=1 的 128B 对齐双缓冲 g_afeFrameBuffer（frameA.step1/step2 与 frameB.step1/step2，各 32B）。\n"
        "4. DMA1 脚本链（成对 Auto_Start 切换逻辑，Phase 2/4）：每拍 DMA0 完成即通过 MAJORELINK（TO_DMA_CHANNEL_1）"
        "硬件触发 DMA1（4 个 32B 对齐 TCD）。TCD0 写入步骤二 IEXC_RANGE/IEXC_CTRL 后由硬件加载并触发 Auto_Start=ENABLE "
        "的 TCD1 写入 ADC_CONTROL_1/CHANNEL_CFG_1（切换至 IEXC1=AIN5, ADC1=AIN7-AIN8）；下一拍再由 TCD2->TCD3(Auto_Start=ENABLE) "
        "自动切回步骤一（IEXC1=AIN2, ADC1=AIN0-AIN1），全程零 CPU 搬运与重配开销。\n"
        "5. 切采分离时序与低 CPU 占用机制（Phase 3/4）：320 ms 采样周期包含数字滤波器最小建立 300,000 us、"
        "DMA 切换预留 10 us、模拟建立预留 10 us 及 10,000 us 裕量，在每次转换结束后立即完成寄存器切换并在下个周期充分建立，"
        "实现“切采分离”。仅 DMA0 TCD1（frameA.step2）与 TCD3（frameB.step2）开启 INT_Major，CPU 每 640 ms（完整一帧）"
        "才进入一次 DMA1_CH0_IRQHandler：ISR 内仅清挂起、判定就绪帧、置位 g_afeFrameReadyFlag/g_afeLogRequestFlag 并翻转 "
        "LED P0.0，绝不执行 printf；主循环消费就绪帧后经 UART0（P0.1/P0.2，115200-8N1）输出定点 mV 摘要日志。"
    )

    prs.save(str(PPTX_PATH))
    print(f"[PPTX] 已生成 {PPTX_PATH.relative_to(ROOT_DIR)}")


def main() -> None:
    t0 = time.perf_counter()
    frames = capture_frames_and_keyframes()
    save_gif(frames)
    build_pptx()
    elapsed = time.perf_counter() - t0
    print(f"[Done] 全流程资产生成完毕，总耗时 {elapsed:.2f} s")


if __name__ == "__main__":
    main()
