#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""generate_golden_reference.py - 为 C++ ISP 流水线生成 Golden Reference.

按文档第 32 章要求, 用 NumPy + OpenCV 高精度 (float64) 实现 9 个节点
(N0 OB -> N1 DPC -> N2 LSC -> N3 Denoise -> N4 Demosaic -> N5 WB ->
 N6 CCM -> N7 ToneMapping -> N8 Gamma) 的参考算法, 输出最终 sRGB 图像
以及各中间节点 .npy 数据, 供 compare_with_golden_image.py 做 PSNR/SSIM 回归.

用法:
    python generate_golden_reference.py --input raw.png --output-dir golden \
        --bits 12 [--config params.toml]
"""
import argparse
import datetime
import json
import os
import sys

import cv2
import numpy as np


# ---- TOML 加载 (可选) ----
def load_toml(path):
    """加载 TOML 配置; 不存在 tomllib/tomli 时返回空 dict 并告警."""
    if not path:
        return {}
    if not os.path.isfile(path):
        print(f"[WARN] 配置文件不存在: {path}, 将使用默认参数", file=sys.stderr)
        return {}
    try:
        import tomllib  # Python 3.11+ 内置
        with open(path, "rb") as f:
            return tomllib.load(f)
    except ImportError:
        try:
            import tomli  # 第三方 backport
            with open(path, "rb") as f:
                return tomli.load(f)
        except ImportError:
            print("[WARN] 未安装 tomllib/tomli, 忽略 --config", file=sys.stderr)
            return {}


# ---- 统计打印 ----
def print_stats(name, arr):
    """打印数组 dtype/shape/min/max/mean, 便于调试对齐 C++ 节点."""
    a = np.asarray(arr)
    print(f"  [{name:>14s}] dtype={a.dtype!s:8s} shape={a.shape} "
          f"min={a.min()} max={a.max()} mean={a.mean():.4f}")


# ---- 节点参考实现 (NumPy float64) ----
def node_ob(raw, black_level, max_dn):
    """N0 Optical Black: 减黑电平并钳位到 [0, max_dn]."""
    out = np.clip(raw.astype(np.int64) - black_level, 0, max_dn).astype(np.uint16)
    return out


def node_dpc(raw, max_dn):
    """N1 Dead Pixel Correction: 简化版 - 跳过.

    Golden 参考为避免引入 scipy 依赖, DPC 直接透传. 如需中值滤波, 可自行
    安装 scipy 并改用 scipy.ndimage.median_filter(raw, size=3).
    """
    return raw.copy()


def node_lsc(raw, gain_map, max_dn):
    """N2 Lens Shading Correction: 有 gain_map 则相乘, 否则透传."""
    if gain_map is None:
        return raw.copy()
    out = np.clip(raw.astype(np.float64) * gain_map, 0, max_dn).astype(np.uint16)
    return out


def node_denoise(raw, max_dn):
    """N3 Denoise: 跳过 (Golden 用无噪参考)."""
    return raw.copy()


def node_demosaic(raw):
    """N4 Demosaic: OpenCV BayerBG->BGR (RGGB sensor 约定).

    注意: OpenCV 的 COLOR_BayerBG2BGR 在历史命名约定下对应 RGGB sensor
    排列, 与 C++ DemosaicNode 默认 BayerPattern::RGGB 保持一致.
    """
    out = cv2.cvtColor(raw, cv2.COLOR_BayerBG2BGR)
    return out


def node_wb(raw, gains_rgb, max_dn):
    """N5 White Balance: 逐通道增益.

    raw 为 BGR (OpenCV 顺序), gains 按 [R, G, B] 给出, 内部反转对齐通道.
    """
    g_bgr = np.array([gains_rgb[2], gains_rgb[1], gains_rgb[0]], dtype=np.float64)
    out = np.clip(raw.astype(np.float64) * g_bgr, 0, max_dn).astype(np.uint16)
    return out


def node_ccm(raw, matrix, offset, max_dn):
    """N6 CCM: out = M @ in + offset, 逐像素. 通道顺序沿用 BGR."""
    h, w, c = raw.shape
    pix = raw.astype(np.float64).reshape(-1, c)  # (N, 3) 行向量
    out = pix @ matrix.T + np.asarray(offset, dtype=np.float64)
    out = np.clip(out, 0, max_dn).astype(np.uint16).reshape(h, w, c)
    return out


def node_tonemapping(raw, max_dn):
    """N7 ToneMapping: 16-bit 线性 -> 8-bit 线性 (归一化到 [0,255])."""
    out = np.clip(np.round(raw.astype(np.float64) * 255.0 / max_dn),
                  0, 255).astype(np.uint8)
    return out


def node_gamma(raw, gamma):
    """N8 Gamma: 线性 -> sRGB 编码, 指数 1/gamma."""
    norm = raw.astype(np.float64) / 255.0
    out = np.clip(np.round(np.power(norm, 1.0 / gamma) * 255.0),
                  0, 255).astype(np.uint8)
    return out


# ---- 主流程 ----
def main():
    parser = argparse.ArgumentParser(
        description="生成 ISP 流水线 Golden Reference (N0..N8).")
    parser.add_argument("--input", required=True,
                        help="输入 16-bit Bayer raw 图像路径 (单通道).")
    parser.add_argument("--output-dir", required=True,
                        help="Golden 输出目录 (自动创建).")
    parser.add_argument("--bits", type=int, default=12,
                        help="传感器有效位深 (默认 12, Max_DN=4095).")
    parser.add_argument("--config", default=None,
                        help="可选 TOML 配置文件 (覆盖默认参数).")
    args = parser.parse_args()

    # 容错: 输入文件不存在
    if not os.path.isfile(args.input):
        print(f"[ERROR] 输入文件不存在: {args.input}", file=sys.stderr)
        sys.exit(1)

    os.makedirs(args.output_dir, exist_ok=True)
    cfg = load_toml(args.config)

    # 位深 -> Max_DN (12-bit -> 4095)
    bits = int(cfg.get("isp", {}).get("bits", args.bits))
    max_dn = (1 << bits) - 1

    # 默认参数 (可被 TOML 覆盖)
    isp_cfg = cfg.get("isp", {})
    black_level = int(isp_cfg.get("black_level", 64))
    gamma = float(isp_cfg.get("gamma", 2.2))

    wb_cfg = cfg.get("wb", {})
    gains_rgb = [float(v) for v in wb_cfg.get("gains", [1.0, 1.0, 1.0])]

    ccm_cfg = cfg.get("ccm", {})
    matrix = np.array(ccm_cfg.get("matrix", [[1, 0, 0], [0, 1, 0], [0, 0, 1]]),
                      dtype=np.float64)
    offset = np.array(ccm_cfg.get("offset", [0, 0, 0]), dtype=np.float64)

    lsc_cfg = cfg.get("lsc", {})
    gain_map_path = lsc_cfg.get("gain_map", "")
    gain_map = None
    if gain_map_path and os.path.isfile(gain_map_path):
        gain_map = np.load(gain_map_path)

    # 读取 raw (16-bit, 单通道, 低位对齐)
    raw = cv2.imread(args.input, cv2.IMREAD_UNCHANGED)
    if raw is None:
        print(f"[ERROR] 无法读取图像: {args.input}", file=sys.stderr)
        sys.exit(1)
    if raw.ndim != 2:
        print(f"[WARN] 输入非单通道 (shape={raw.shape}), 取第 0 通道.",
              file=sys.stderr)
        raw = raw[:, :, 0]

    print("== Golden Reference 生成 ==")
    print(f"input={args.input}  bits={bits}  max_dn={max_dn}")
    print_stats("input_raw", raw)

    saved = {}

    # N0 OB
    n0 = node_ob(raw, black_level, max_dn)
    print_stats("N0_OB", n0)
    np.save(os.path.join(args.output_dir, "golden_N0_ob.npy"), n0)
    saved["N0_ob"] = "golden_N0_ob.npy"

    # N1 DPC (跳过)
    n1 = node_dpc(n0, max_dn)
    print_stats("N1_DPC(skip)", n1)
    np.save(os.path.join(args.output_dir, "golden_N1_dpc.npy"), n1)
    saved["N1_dpc"] = "golden_N1_dpc.npy"

    # N2 LSC
    n2 = node_lsc(n1, gain_map, max_dn)
    print_stats("N2_LSC", n2)
    np.save(os.path.join(args.output_dir, "golden_N2_lsc.npy"), n2)
    saved["N2_lsc"] = "golden_N2_lsc.npy"

    # N3 Denoise (跳过)
    n3 = node_denoise(n2, max_dn)
    print_stats("N3_Denoise(skip)", n3)
    np.save(os.path.join(args.output_dir, "golden_N3_denoise.npy"), n3)
    saved["N3_denoise"] = "golden_N3_denoise.npy"

    # N4 Demosaic (Bayer -> BGR)
    n4 = node_demosaic(n3)
    print_stats("N4_Demosaic", n4)
    np.save(os.path.join(args.output_dir, "golden_N4_demosaic.npy"), n4)
    saved["N4_demosaic"] = "golden_N4_demosaic.npy"

    # N5 WB
    n5 = node_wb(n4, gains_rgb, max_dn)
    print_stats("N5_WB", n5)
    np.save(os.path.join(args.output_dir, "golden_N5_wb.npy"), n5)
    saved["N5_wb"] = "golden_N5_wb.npy"

    # N6 CCM
    n6 = node_ccm(n5, matrix, offset, max_dn)
    print_stats("N6_CCM", n6)
    np.save(os.path.join(args.output_dir, "golden_N6_ccm.npy"), n6)
    saved["N6_ccm"] = "golden_N6_ccm.npy"

    # N7 ToneMapping (-> 8-bit 线性 RGB)
    n7 = node_tonemapping(n6, max_dn)
    print_stats("N7_ToneMap", n7)
    np.save(os.path.join(args.output_dir, "golden_N7_tonemapping.npy"), n7)
    saved["N7_tonemapping"] = "golden_N7_tonemapping.npy"

    # N8 Gamma (-> 8-bit sRGB)
    n8 = node_gamma(n7, gamma)
    print_stats("N8_Gamma", n8)
    np.save(os.path.join(args.output_dir, "golden_N8_gamma.npy"), n8)
    saved["N8_gamma"] = "golden_N8_gamma.npy"

    # 写最终 sRGB TIFF
    golden_path = os.path.join(args.output_dir, "golden_image.tiff")
    cv2.imwrite(golden_path, n8)
    print(f"\n[OK] Golden image -> {golden_path}")

    # 写 meta json (记录全部参数, 便于回溯)
    meta = {
        "input": os.path.abspath(args.input),
        "bits": bits,
        "max_dn": max_dn,
        "black_level": black_level,
        "gains_rgb": gains_rgb,
        "ccm_matrix": matrix.tolist(),
        "ccm_offset": offset.tolist(),
        "gamma": gamma,
        "bayer_pattern": "RGGB (cv2.COLOR_BayerBG2BGR)",
        "lsc_gain_map": gain_map_path if gain_map_path else None,
        "output_dir": os.path.abspath(args.output_dir),
        "golden_image": "golden_image.tiff",
        "intermediate_npy": saved,
        "timestamp": datetime.datetime.now().isoformat(),
    }
    meta_path = os.path.join(args.output_dir, "golden_meta.json")
    with open(meta_path, "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=2, ensure_ascii=False)
    print(f"[OK] Golden meta   -> {meta_path}")


if __name__ == "__main__":
    main()
