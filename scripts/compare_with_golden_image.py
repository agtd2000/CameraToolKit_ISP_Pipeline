#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""compare_with_golden_image.py - 与 Golden Reference 做 PSNR/SSIM 回归 (文档 32.7).

通过标准 (文档要求): PSNR > 30 dB 且 SSIM > 0.95. 任一不达标则打印 FAIL
并以 exit(1) 退出, 可用于 CI 阻断.

用法:
    python compare_with_golden_image.py --test srgb.png \
        --golden golden_image.tiff \
        [--threshold-psnr 30] [--threshold-ssim 0.95]
"""
import argparse
import os
import sys

import cv2
import numpy as np


# ---- PSNR ----
def compute_psnr(a, b):
    """PSNR (dB): 10*log10(255^2 / MSE). MSE=0 时返回 inf."""
    a = a.astype(np.float64)
    b = b.astype(np.float64)
    mse = np.mean((a - b) ** 2)
    if mse <= 1e-12:
        return float("inf")
    return float(10.0 * np.log10((255.0 ** 2) / mse))


# ---- SSIM ----
def _ssim_skimage(a, b):
    """用 scikit-image 计算 SSIM (多通道取平均).

    structural_similarity 默认返回标量 (mssim), 不要解包. 兼容新旧 API:
    channel_axis (新) / multichannel (旧, 已废弃).
    """
    from skimage.metrics import structural_similarity as ssim
    try:
        score = ssim(a, b, channel_axis=2, data_range=255)
    except TypeError:
        # 旧版 skimage 无 channel_axis, 用 multichannel
        score = ssim(a, b, multichannel=True, data_range=255)
    return float(score)


def _ssim_fallback(a, b):
    """无 skimage 时的简化 SSIM (11x11 高斯窗, 逐通道平均).

    标准 SSIM 公式: (2*mu_x*mu_y + C1)(2*sigma_xy + C2) /
                    ((mu_x^2 + mu_y^2 + C1)(sigma_x^2 + sigma_y^2 + C2))
    用 cv2.GaussianBlur 做窗口加权统计.
    """
    C1 = (0.01 * 255.0) ** 2
    C2 = (0.03 * 255.0) ** 2
    a = a.astype(np.float64)
    b = b.astype(np.float64)
    ksize = (11, 11)
    sigma = 1.5
    scores = []
    for ch in range(a.shape[2]):
        x = a[:, :, ch]
        y = b[:, :, ch]
        mu_x = cv2.GaussianBlur(x, ksize, sigma)
        mu_y = cv2.GaussianBlur(y, ksize, sigma)
        mu_x2 = mu_x * mu_x
        mu_y2 = mu_y * mu_y
        mu_xy = mu_x * mu_y
        sigma_x2 = cv2.GaussianBlur(x * x, ksize, sigma) - mu_x2
        sigma_y2 = cv2.GaussianBlur(y * y, ksize, sigma) - mu_y2
        sigma_xy = cv2.GaussianBlur(x * y, ksize, sigma) - mu_xy
        num = (2 * mu_xy + C1) * (2 * sigma_xy + C2)
        den = (mu_x2 + mu_y2 + C1) * (sigma_x2 + sigma_y2 + C2)
        ssim_map = num / np.maximum(den, 1e-12)
        scores.append(float(ssim_map.mean()))
    return float(np.mean(scores))


def compute_ssim(a, b):
    """优先 skimage, 缺失则回退到内置简化 SSIM 实现."""
    try:
        return _ssim_skimage(a, b)
    except ImportError:
        print("[INFO] 未安装 scikit-image, 使用内置简化 SSIM (建议 pip install "
              "scikit-image 以获得更精确结果).", file=sys.stderr)
        return _ssim_fallback(a, b)


# ---- 读图与对齐 ----
def load_image(path):
    """读取图像并统一为 8-bit BGR 三通道."""
    if not os.path.isfile(path):
        print(f"[ERROR] 文件不存在: {path}", file=sys.stderr)
        sys.exit(1)
    img = cv2.imread(path, cv2.IMREAD_UNCHANGED)
    if img is None:
        print(f"[ERROR] 无法读取图像: {path}", file=sys.stderr)
        sys.exit(1)
    # 统一为 8-bit
    if img.dtype != np.uint8:
        mx = float(img.max()) if img.size else 0.0
        if mx <= 0.0:
            img = np.zeros_like(img, dtype=np.uint8)
        elif mx <= 255.0:
            img = np.clip(img, 0, 255).astype(np.uint8)
        else:
            img = np.clip(img.astype(np.float64) * 255.0 / mx, 0, 255).astype(np.uint8)
    # 统一为 BGR 三通道
    if img.ndim == 2:
        img = cv2.cvtColor(img, cv2.COLOR_GRAY2BGR)
    elif img.shape[2] == 4:
        img = cv2.cvtColor(img, cv2.COLOR_BGRA2BGR)
    elif img.shape[2] == 1:
        img = cv2.cvtColor(img, cv2.COLOR_GRAY2BGR)
    return img


def match_size(test, golden):
    """把 test resize 到 golden 尺寸 (尺寸不一致时)."""
    th, tw = test.shape[:2]
    gh, gw = golden.shape[:2]
    if (th, tw) != (gh, gw):
        print(f"[WARN] 尺寸不一致 test={tw}x{th} golden={gw}x{gh}, "
              f"已 resize test 到 golden 尺寸.", file=sys.stderr)
        test = cv2.resize(test, (gw, gh), interpolation=cv2.INTER_AREA)
    return test


# ---- 主流程 ----
def main():
    parser = argparse.ArgumentParser(
        description="用 PSNR/SSIM 与 Golden Reference 做回归对比 (文档 32.7).")
    parser.add_argument("--test", required=True, help="待测 sRGB 图像路径.")
    parser.add_argument("--golden", required=True,
                        help="Golden 图像路径 (golden_image.tiff).")
    parser.add_argument("--threshold-psnr", type=float, default=30.0,
                        help="PSNR 通过阈值 (dB, 默认 30).")
    parser.add_argument("--threshold-ssim", type=float, default=0.95,
                        help="SSIM 通过阈值 (默认 0.95).")
    args = parser.parse_args()

    test = load_image(args.test)
    golden = load_image(args.golden)
    test = match_size(test, golden)

    # 通道数对齐 (兜底, 正常均为 BGR 三通道)
    if test.shape[2] != golden.shape[2]:
        c = min(test.shape[2], golden.shape[2])
        test = test[:, :, :c]
        golden = golden[:, :, :c]

    psnr = compute_psnr(test, golden)
    ssim = compute_ssim(test, golden)

    psnr_ok = psnr > args.threshold_psnr
    ssim_ok = ssim > args.threshold_ssim

    psnr_str = "inf" if np.isinf(psnr) else f"{psnr:.2f}"
    print(f"PSNR = {psnr_str} dB [{'PASS' if psnr_ok else 'FAIL'}] "
          f"(阈值 {args.threshold_psnr})")
    print(f"SSIM = {ssim:.4f}     [{'PASS' if ssim_ok else 'FAIL'}] "
          f"(阈值 {args.threshold_ssim})")

    if psnr_ok and ssim_ok:
        print("总体: PASS")
        sys.exit(0)
    else:
        print("总体: FAIL")
        sys.exit(1)


if __name__ == "__main__":
    main()
