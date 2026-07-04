# CameraToolKit ISP Pipeline

工业相机图像信号处理（ISP）流水线模块，基于 OpenCV、OpenMP 和 wxWidgets 构建。位深自适应、线程安全、内存池+双缓冲架构。

---

## 1. 快速开始

### 1.1 完整工作流（标定 → 处理）

```powershell
# Step 1: SCM 标定（从 dark/bright 图像集计算传感器参数）
scm_calib --root images --bits 16 --out calib_out --flat images/FlatField

# Step 2: 运行 ISP 流水线（使用标定结果）
isp_run --input images/Pipeline/input.png --config calib_out/pipeline_session.toml --output srgb.png --bits 16

# Step 3: 图像质量回归验证
python scripts/compare_with_golden_image.py --test srgb.png --golden golden/golden_image.tiff
```

### 1.2 运行 GUI 程序

双击 `build3/bin/Release/isp_app.exe` 启动图形界面。

### 1.3 命令行处理

```powershell
# 基本用法
isp_run --input raw.png --config config/pipeline_session.toml --output srgb.png --bits 12

# 带调试输出（中间结果）
isp_run --input raw.png --config config/pipeline_session.toml --debug debug_out --bits 12

# 查看帮助
isp_run --help
```

### 1.4 SCM 标定

```powershell
# EMVA 1288 标定（从 dark/bright 图像集自动计算传感器参数）
scm_calib --root images --bits 16 --out calib_out --flat images/FlatField --dpc-thresh 6.0

# 输出：
#   calib_out/pipeline_session.toml  - 标定结果（TOML 配置）
#   calib_out/dark_map.png           - 2D 暗场图（DSNU）
#   calib_out/lsc_gain_map.png       - LSC 增益图（可选）
```

### 1.5 运行测试

```powershell
# 全部单元/集成测试（10 个测试）
ctest --test-dir build3 -C Release --output-on-failure

# 单个测试
build3/bin/Release/test_scm_calib.exe
```

### 1.6 图像质量回归验证

```powershell
# 生成 Golden Reference
python scripts/generate_golden_reference.py --input raw.png --output-dir golden --bits 12

# 对比验证（PSNR > 30dB, SSIM > 0.95）
python scripts/compare_with_golden_image.py --test srgb.png --golden golden/golden_image.tiff
```

---

## 2. 详细操作 SOP

### 2.1 第一步：准备标定图像集

ISP 流水线需要传感器标定参数（SCM）才能正确处理图像。标定数据通过 EMVA 1288 标准的 photon-transfer 方法从多张 dark/bright 图像自动计算。

**必需的图像集**：

| 目录结构 | 说明 | 最少数量 |
|----------|------|----------|
| `images/dark/exp_<X>us/*.png` | 暗场图像（不同曝光时间） | ≥2 个曝光时间，每个 ≥4 张 |
| `images/bright/exp_<X>us/*.png` | 亮场图像（均匀照明） | ≥2 个曝光时间，每个 ≥4 张 |

**可选的图像集**：

| 目录结构 | 说明 | 用途 |
|----------|------|------|
| `images/FlatField/*.tiff` | 平场图像（已预处理） | LSC 标定 |
| `images/DeadPixel/*.tiff` | 暗场图像（用于坏点检测） | DPC 标定 |

**图像格式要求**：
- 16-bit PNG/TIFF（推荐）或 8-bit
- 单通道或多通道（多通道会自动转灰度）
- 所有图像必须相同分辨率
- dark 和 bright 图像必须配对（相同曝光时间）

### 2.2 第二步：运行 SCM 标定

```powershell
scm_calib --root images --bits 16 --out calib_out --flat images/FlatField --dpc-thresh 6.0
```

**参数说明**：

| 参数 | 说明 | 必填 | 默认值 |
|------|------|------|--------|
| `--root` | 图像根目录（包含 dark/ 和 bright/ 子目录） | 是 | - |
| `--bits` | 有效位深 | 否 | 12 |
| `--out` | 输出目录 | 否 | calib_out |
| `--flat` | 平场图像目录（LSC 标定） | 否 | - |
| `--dpc-thresh` | DPC 坏点检测阈值倍数 | 否 | 6.0 |
| `--log` | 日志文件路径 | 否 | - |
| `--quiet` | 仅打印错误 | 否 | - |

**标定算法**（EMVA 1288 标准）：

| 参数 | 计算方法 | 输入 |
|------|----------|------|
| `dark_signal_dn` | 最短曝光暗场的 temporal mean 的空间均值（绝对偏置） | dark/exp_*/  |
| `dark_current_e_per_s` | 暗场均值 vs 曝光时间的线性拟合斜率 / system_gain | dark/exp_*/  |
| `system_gain_dn_per_e` | temporal-variance vs signal 的 PTC 斜率 | dark + bright |
| `dark_noise_dn` | 最短曝光暗场的 temporal stddev（sqrt(temporal_variance)） | dark/exp_*（最短） |
| `full_well_capacity_dn` | 最长曝光亮场的最大非饱和均值 | bright/exp_*（最长） |
| `dynamic_range_bits` | log2(full_well / dark_noise) | 计算值 |
| `dark_map_2d` | 最短曝光暗场均值 - dark_signal_dn（DSNU 残差） | dark/exp_*（最短） |

**标定输出**：

```
=== SCM Calibration Results ===
  dark_offset_dn       = 4.49988 DN          # 光学黑电平
  dark_current_e/s     = 20378.8 e-/s         # 暗电流
  system_gain_dn/e     = 0.0245417 DN/e-      # 系统增益
  dark_noise_dn        = 2.13542 DN           # 暗噪声
  full_well_capacity   = 29999.5 DN           # 满阱容量
  dynamic_range        = 14 bits              # 动态范围

=== DPC Calibration Results ===
  total bad pixels     = 0                    # 坏点总数
    hot  (bright)      = 0                    # 热点
    dead (dark)        = 0                    # 死点
    noisy              = 0                    # 噪点
```

### 2.3 第三步：准备输入图像

**必需文件：**
- **Raw 图像文件**：16-bit 单通道 Bayer 图像，低位对齐，PNG/TIFF/BMP 格式
  - 示例路径：`images/Pipeline/input.png`
  - 数据范围：[0, Max_DN]，Max_DN = (1 << effective_bits) - 1

**注意**：如果输入是 8-bit 或多通道图像，`isp_run` 会自动转换为 16-bit 单通道。

### 2.4 第四步：配置位深参数

位深参数决定数据范围和处理精度：

| 参数 | 说明 | 默认值 |
|------|------|--------|
| `effective_bits` | 传感器有效位深 | 12 |
| `container_bits` | 容器位深（存储格式） | 16 |
| `low_aligned` | 是否低位对齐 | true |

**Max_DN 计算：**
```
Max_DN = (1 << effective_bits) - 1
示例：12-bit → Max_DN = 4095，16-bit → Max_DN = 65535
```

### 2.5 第五步：运行流水线

#### 2.5.1 命令行方式（推荐）

```powershell
isp_run --input images/Pipeline/input.png --config calib_out/pipeline_session.toml --output srgb.png --bits 16 --debug debug_out
```

**参数说明**：

| 参数 | 说明 | 必填 |
|------|------|------|
| `--input` | 输入 raw 图像路径 | 是 |
| `--config` | TOML 配置文件路径（标定结果） | 否 |
| `--output` | 输出 sRGB 图像路径 | 否（默认 out.png） |
| `--bits` | 有效位深 | 否（自动推断） |
| `--exposure` | 曝光时间（微秒） | 否（默认 1000） |
| `--debug` | 调试输出目录 | 否 |
| `--log` | 日志文件路径 | 否 |
| `--quiet` | 仅打印错误 | 否 |

#### 2.5.2 GUI 方式

1. 点击 **[File] → [Open Raw Image]** 选择 raw 图像
2. 点击 **[File] → [Load Calibration]** 选择 TOML 配置
3. 点击 **[🔍 配置预检查]** 验证依赖链
4. 点击 **[▶ Run Pipeline]** 执行流水线
5. 在对比视图面板切换 "Raw" / "sRGB" 查看结果

### 2.6 第六步：查看输出结果

#### 2.6.1 主输出

- **sRGB 图像**：8-bit 三通道 PNG，经过完整流水线处理
- **中间结果**（`--debug` 模式）：每个节点的输出图像和统计信息

#### 2.6.2 调试输出文件格式

| 文件类型 | 说明 |
|----------|------|
| `N*_*_out.png` | 节点输出图像（16-bit 或 8-bit） |
| `N*_*_out.txt` | 节点输出统计（mean, stddev, min, max） |
| `input.png` | 原始输入图像副本 |
| `input.txt` | 输入图像统计 |

#### 2.6.3 统计信息示例

```
N0_OB ok (0.17ms) mean=[4.50, 0, 0, 0]         # 黑电平扣除后
N1_DPC ok (0.94ms) mean=[4.50, 0, 0, 0]         # 坏点修复后
N3_Denoise ok (0.47ms) mean=[4.50, 0, 0, 0]     # 降噪后
N4_Demosaic ok (7.57ms) mean=[63.54, 63.54, 63.54, 0]  # 去马赛克后
N5_WB ok (0.43ms) mean=[63.54, 63.54, 63.54, 0]  # 白平衡后
N6_CCM ok (0.42ms) mean=[63.54, 63.54, 63.54, 0] # 色彩校正后
N7_ToneMapping ok (0.59ms) mean=[3.92, 3.92, 3.92, 0] # 动态范围映射后
N8_Gamma ok (0.19ms) mean=[34.12, 34.11, 34.11, 0]    # Gamma 校正后
```

---

## 3. 详细功能介绍

### 3.1 核心流水线架构

基于虚基类 `ImageNode` 的模块化设计，支持：
- **位深自适应**：通过 `BitDepthConfig` 自动适配 8/10/12/14/16-bit
- **线程安全**：`std::atomic` 保证参数热更新无数据撕裂
- **内存池**：`ImageBufferPool` + `DoubleBuffer` 避免动态内存分配
- **调试友好**：每个节点可独立启用/禁用，支持中间结果导出

### 3.2 节点执行顺序

```
线性物理空间（纯线性数据，可矩阵运算）
┌─────────────────────────────────────────────────────────────────┐
│ N0: OB           → N1: DPC           → N2: LSC                 │
│ 光学黑电平扣除     坏点校正             镜头阴影+PRNU校正        │
│ 输入: Raw+SCM     输入: N0+SCM        输入: N1+GainMap         │
│ 输出: 16-bit Raw  输出: 16-bit Raw   输出: 16-bit Raw         │
├─────────────────────────────────────────────────────────────────┤
│ N3: Denoise      → N4: Demosaicing                             │
│ Raw空间降噪        去马赛克+色度降噪                            │
│ 输入: N2          输入: N3（单通道）    输出: 16-bit RGB       │
└─────────────────────────────────────────────────────────────────┘

线性 RGB 空间（Gamma 之前执行）
┌─────────────────────────────────────────────────────────────────┐
│ N5: WhiteBalance → N6: CCM           → N7: ToneMapping         │
│ 白平衡            色彩校正矩阵          动态范围映射             │
│ 输入: N4+WB增益   输入: N5+CCM矩阵     输入: N6+Max_DN         │
│ 输出: 16-bit RGB  输出: 16-bit RGB    输出: 8-bit RGB          │
└─────────────────────────────────────────────────────────────────┘

非线性显示空间
┌─────────────────────────────────────────────────────────────────┐
│ N8: Gamma Correction                                           │
│ Gamma校正                                                       │
│ 输入: N7（8-bit RGB）+ Gamma值                                 │
│ 输出: 最终8-bit sRGB                                           │
└─────────────────────────────────────────────────────────────────┘
```

### 3.3 状态 Dashboard

顶部状态指示灯显示每个节点的状态：

| 状态 | 指示 | 含义 |
|------|------|------|
| `LoadedEnabled` | 🟢 | 数据已加载，节点启用 |
| `DataMissing` | 🔴 | 必需标定数据缺失（预检查拦截） |
| `Bypassed` | ⚪ | 节点已禁用/绕过 |

### 3.4 防呆预检查

点击 **[🔍 配置预检查]** 按钮，自动验证依赖链：
- N0_OB 启用但无 SCM 数据 → 🔴 阻断
- N1_DPC 启用但无 SCM 数据 → 🔴 阻断
- N2_LSC 启用但无 Gain Map → 🔴 阻断
- N5_WB 启用但无 ColorChar/QuickCalib → 🔴 阻断
- N6_CCM 启用但无 ColorChar/QuickCalib → 🔴 阻断

### 3.5 对比视图面板

- **一键切换**："Raw"（N0 输出）↔ "sRGB"（N8 输出）
- **16-bit 直方图**：基于线性数据的直方图显示
- **伪彩色过曝映射**（False Color Mapping）：高亮显示过曝区域
- **图像缩放**：鼠标滚轮以鼠标位置为中心缩放图像（0.1x ~ 10x）
- **图像拖动**：放大后按住鼠标左键拖动图像移动
- **像素信息**：鼠标移动时状态栏实时显示像素坐标和 RGB/灰度值

### 3.6 参数来源标签

每个参数显示来源，支持手动覆盖：

| 来源 | 标签 | 说明 |
|------|------|------|
| `SCM` | [SCM] | 自动从系统标定获取 |
| `ColorChar` | [ColorChar] | 自动从色彩标定获取 |
| `QuickCalib` | [QuickCalib] | 自动从快速标定获取 |
| `ManualOverride` | [Manual-Override] | 用户手动修改（高亮） |
| `Default` | [Default] | 内置默认值 |

### 3.7 TOML 双向同步

**UI → 数据**：
1. 用户修改参数（如 WB R-Gain 从 1.2 改为 1.3）
2. 触发 `wxEVT_SPINCTRLDOUBLE` 事件
3. 更新内存中的 `SessionConfig`
4. 异步触发 `SaveToTOML` 覆盖文件
5. 标记参数来源为 `[Manual-Override]`

**数据 → UI**：
1. 点击 **[Reload Calibration Results]** 按钮
2. 从 TOML 重新读取数据到 `SessionConfig`
3. 清除 `Manual-Override` 状态
4. 调用 `TransferDataToWindow()` 更新 UI 控件

---

## 4. 详细算法介绍

### 4.1 N0: OB（光学黑电平扣除）

**输入**：原始 Bayer Raw（16-bit 低位对齐），SCM 数据
**输出**：扣除底噪的 16-bit 线性 Raw

**算法**：
```
output[x,y] = max(0, input[x,y] - dark_signal_dn - dark_current_contribution)
```

**暗电流贡献**：
```
dark_current_contribution = dark_current_e_per_sec * exposure_s * system_gain_dn_per_e
```

**2D Dark Map 模式**（可选）：
```
output[x,y] = max(0, input[x,y] - dark_map_2d[x,y] - dark_current_contribution)
```

**关键特性**：
- 逐像素操作，支持原地修改（in-place）
- 强制执行下限截断 `max(0, val)`，防止下溢回绕

### 4.2 N1: DPC（坏点校正）

**输入**：N0 输出图像，SCM 数据（`dark_noise_dn` 计算的动态阈值）
**输出**：修复坏点后的 16-bit 线性 Raw

**算法**：
1. **静态坏点**：使用 `DeadPixelMap` 中的坐标列表，用邻域均值替换
2. **动态坏点**：计算局部标准差，超过阈值（`dark_noise_dn * 3`）的像素标记为坏点，用邻域中值替换

**邻域选择**：4 邻域或 8 邻域，避免跨 Bayer 相位污染

### 4.3 N2: LSC（镜头阴影与 PRNU 校正）

**输入**：N1 输出图像，Gain Map 配置文件
**输出**：亮度均匀化的 16-bit 线性 Raw

**算法**：
```
output[x,y] = input[x,y] * gain_map[x,y]
```

**PRNU 提取**（可选）：
```
output[x,y] = input[x,y] * gain_map[x,y] * prnu_map[x,y]
```

**特性**：
- Gain Map 为 CV_32F 浮点格式
- 默认禁用，需提供有效 Gain Map

### 4.4 N3: Denoise（Raw 空间降噪）

**输入**：N2 输出图像，SCM 数据（`dark_noise_dn` 用于自适应强度）
**输出**：降噪后的 16-bit 线性 Raw

**算法**：
1. **自适应强度缩放**（基于 SCM `dark_noise_dn`）：
   ```
   ratio = dark_noise_dn / Max_DN
   ratio < 0.5%  -> strength * 0.6  (clean sensor, 弱降噪保护细节)
   ratio < 1.5%  -> strength * 0.8
   ratio < 3.0%  -> strength * 1.0
   ratio >= 3.0% -> strength * 1.2  (noisy sensor, 加强降噪)
   ```
   用户设置的 `strength` 作为上界，最终值 clamp 到 [0, 1]。

2. **Bayer 相位感知中值滤波**：
   - 将图像按 Bayer 相位 (y%2, x%2) 拆分为 4 个子图
   - 对每个子图独立进行 `cv::medianBlur` 中值滤波
   - 核大小 `ksize = 2*int(strength*3)+1`，范围 {3, 5, 7}
   - 保持边缘细节，避免跨相位污染

**关键特性**：
- 位深无关：自适应比例基于 `dark_noise / Max_DN`
- OpenMP 并行处理 4 个 Bayer 相位
- 输出像素值 clamp 到 `[0, Max_DN]` 防止溢出

### 4.5 N4: Demosaicing（去马赛克 + 色度降噪）

**输入**：N3 单通道 Bayer 图像
**输出**：16-bit 三通道线性 RGB 图像

**算法**：
1. **双线性插值**：基础去马赛克，计算缺失通道值
2. **Freeman 边缘感知插值**：在边缘区域使用方向插值，减少拉链效应
3. **FCS（Frequency-Consistent Sharpening）**：频率一致性锐化，增强细节
4. **色度中值滤波**：对插值后的色度通道进行中值滤波，去除插值噪声

**关键约束**：
- 必须复用 `ImageBufferPool`
- 禁止内部动态 `new` 内存

### 4.6 N5: WhiteBalance（白平衡）

**输入**：N4 输出图像，R/G/B 增益
**输出**：色温校正后的 16-bit 线性 RGB

**算法**：
```
output_R = input_R * wb_r_gain
output_G = input_G * wb_g_gain
output_B = input_B * wb_b_gain
```

**特性**：
- 线性运算，不改变数据范围（但可能溢出，由下游节点处理）
- 使用 `cv::saturate_cast` 防止溢出

### 4.7 N6: CCM（色彩校正矩阵）

**输入**：N5 输出图像，3x3 CCM 矩阵
**输出**：标准色彩空间下的 16-bit 线性 RGB

**算法**：
```
[R_out]   [CCM[0,0] CCM[0,1] CCM[0,2]] [R_in]   [offset_R]
[G_out] = [CCM[1,0] CCM[1,1] CCM[1,2]] [G_in] + [offset_G]
[B_out]   [CCM[2,0] CCM[2,1] CCM[2,2]] [B_in]   [offset_B]
```

**预检查**：
- 验证矩阵每行和约为 1.0（防止亮度偏移）
- 验证矩阵行列式不为零（可逆性）

**特性**：
- 使用 `cv::saturate_cast` 处理溢出
- 必须通过逆 Gamma 预处理标定得出

### 4.8 N7: ToneMapping（动态范围映射）

**输入**：N6 输出图像，当前位深的 Max_DN
**输出**：映射后的 8-bit 线性 RGB

**算法**：
1. **预检查**：使用 `cv::threshold(..., THRESH_TRUNC)` 防止 ADC 溢出破坏映射
2. **归一化**：`output = input / Max_DN`
3. **缩放**：`output = output * 255`
4. **类型转换**：CV_16U → CV_8U

**关键参数**：
- `Max_DN`：当前位深的最大值（如 12-bit 为 4095）

### 4.9 N8: Gamma Correction（Gamma 校正）

**输入**：N7 8-bit 线性 RGB，Gamma 值（通常为 2.2）
**输出**：最终 8-bit sRGB 图像

**算法**：
```
output = 255 * (input / 255) ^ (1 / gamma)
```

**优化**：
- 使用 256 级 LUT（查找表）加速计算
- LUT 在 Gamma 值变化时重新生成

---

## 5. 程序文件结构和内容简介

```
CameraToolKit_pipeline/
├── CMakeLists.txt              # CMake 构建配置
├── vcpkg.json                  # vcpkg 依赖声明
├── config/
│   └── pipeline_session.toml   # 示例 TOML 配置文件
├── docs/
│   └── pipeline_dependency_analysis.md  # 完整需求文档
├── images/                     # 测试图像（暗场、亮场、色卡等）
├── include/                    # 头文件
│   ├── config/                 # 数据持久化
│   │   ├── calibration_data.h  # CalibrationDataPack, SCMResults, ColorCharResults
│   │   ├── session_config.h    # SessionConfig（线程安全配置）
│   │   └── toml_io.h           # LoadFromTOML/SaveToTOML 声明
│   ├── core/                   # 核心基础设施
│   │   ├── bit_depth.h         # BitDepthConfig（位深配置）
│   │   ├── image_buffer_pool.h # ImageBufferPool + DoubleBuffer（内存池）
│   │   ├── image_node.h        # ImageNode 虚基类
│   │   └── pipeline.h          # Pipeline 编排器
│   ├── nodes/                  # 9 个算法节点
│   │   ├── ob_node.h           # N0: OB
│   │   ├── dpc_node.h          # N1: DPC
│   │   ├── lsc_node.h          # N2: LSC
│   │   ├── denoise_node.h      # N3: Denoise
│   │   ├── demosaic_node.h     # N4: Demosaicing
│   │   ├── white_balance_node.h # N5: WB
│   │   ├── ccm_node.h          # N6: CCM
│   │   ├── tone_mapping_node.h # N7: ToneMapping
│   │   └── gamma_node.h        # N8: Gamma
│   ├── calib/                  # 标定模块（EMVA 1288）
│   │   ├── scm_calib.h         # SCM 标定（dark/bright → 传感器参数）
│   │   ├── lsc_calib.h         # LSC 标定（flat-field → gain/prnu map）
│   │   └── dpc_calib.h         # DPC 标定（dark stack → bad pixel list）
│   ├── ui/                     # wxWidgets UI 组件
│   │   ├── main_frame.h        # 主窗口（wxAuiManager）
│   │   ├── pipeline_panel.h    # 流水线控制面板
│   │   ├── node_list_panel.h   # 节点列表（N0-N8）
│   │   ├── node_property_panel.h # 属性面板
│   │   ├── status_dashboard.h  # 状态指示灯
│   │   ├── image_view_panel.h  # 对比视图
│   │   ├── histogram_panel.h   # 直方图面板
│   │   └── worker_thread.h     # Worker 线程
│   └── utils/                  # 工具类
│       ├── logger.h            # ISP_LOG_INFO/DEBUG/WARN/ERROR 宏
│       ├── image_io.h          # load_image/save_image
│       └── debug_dump.h        # dump_image/compute_stats
├── src/                        # 实现文件
│   ├── config/                 # → include/config/
│   ├── core/                   # → include/core/
│   ├── nodes/                  # → include/nodes/
│   ├── calib/                  # → include/calib/
│   │   ├── scm_calib.cpp       # SCM 标定实现（EMVA 1288 photon-transfer）
│   │   ├── lsc_calib.cpp       # LSC + PRNU 标定实现
│   │   └── dpc_calib.cpp       # 静态坏点检测实现
│   ├── ui/                     # → include/ui/
│   ├── utils/                  # → include/utils/
│   ├── main.cpp                # GUI 入口（wxIMPLEMENT_APP）
│   ├── run_main.cpp            # 命令行 ISP 运行器（isp_run）
│   └── scm_calib_main.cpp      # SCM 标定工具入口（scm_calib）
├── tests/                      # 测试文件
│   ├── CMakeLists.txt          # 测试构建配置
│   ├── integration/            # 集成测试
│   │   ├── test_pipeline.cpp   # 流水线集成测试
│   │   └── test_concurrency.cpp # 多线程竞态测试
│   └── unit/                   # 单元测试
│       ├── test_ob.cpp         # OB 节点测试
│       ├── test_dpc.cpp        # DPC 节点测试
│       ├── test_ccm.cpp        # CCM 节点测试
│       ├── test_gamma.cpp      # Gamma 节点测试
│       ├── test_wb.cpp         # WB 节点测试
│       ├── test_tone_mapping.cpp # ToneMapping 节点测试
│       ├── test_demosaic.cpp   # Demosaic 节点测试
│       └── test_scm_calib.cpp  # SCM 标定算法测试（参数恢复精度）
├── scripts/                    # Python 自动化脚本
│   ├── generate_golden_reference.py  # 生成 Golden Reference
│   └── compare_with_golden_image.py  # PSNR/SSIM 对比验证
└── build3/                     # 构建输出目录（Release）
    ├── bin/Release/            # 可执行文件
    └── lib/Release/            # 静态库
```

---

## 6. 编译指南

### 6.1 环境要求

- **操作系统**：Windows 10/11（x64）
- **编译器**：MSVC 2022（v19.44+）
- **CMake**：3.20+
- **vcpkg**：已安装以下包
  - opencv4 (4.12.0)
  - wxwidgets (3.3.1)
  - tomlplusplus
  - gtest

### 6.2 经典模式构建（推荐，绕过沙箱限制）

```powershell
# 创建构建目录
mkdir build3
cd build3

# 配置 CMake（经典模式）
cmake .. -G "Visual Studio 17 2022" -A x64 `
    -DCMAKE_PREFIX_PATH="D:/vcpkg/installed/x64-windows" `
    -DwxWidgets_ROOT_DIR="D:/vcpkg/installed/x64-windows" `
    -DwxWidgets_LIB_DIR="D:/vcpkg/installed/x64-windows/lib" `
    -DwxWidgets_CONFIGURATION="mswu" `
    -DwxWidgets_USE_REL_AND_DBG=OFF

# 全量构建
cmake --build . --config Release -- /m

# 仅构建特定目标
cmake --build . --target isp_core --config Release
cmake --build . --target isp_app --config Release
cmake --build . --target isp_run --config Release
```

### 6.3 构建产物

| 目标 | 输出路径 | 说明 |
|------|----------|------|
| isp_core | `build3/lib/Release/isp_core.lib` | 静态库 |
| isp_app | `build3/bin/Release/isp_app.exe` | GUI 程序 |
| isp_run | `build3/bin/Release/isp_run.exe` | 命令行工具 |
| test_* | `build3/bin/Release/test_*.exe` | 测试可执行文件 |

### 6.4 Debug 构建

```powershell
cmake --build . --config Debug -- /m
```

注意：vcpkg 安装的 wxWidgets 仅包含 Release 库，Debug 构建需手动安装 Debug 版本。

---

## 7. 错误信息问答

### 7.1 运行时错误

#### Q: `ERROR: preflight blockers: N0_OB (OB) enabled but calibration data missing`

**原因**：启用了 N0_OB 节点但未提供 SCM 标定数据

**解决方法**：
1. 在 TOML 配置文件中添加 `[scm]` 章节
2. 或在 `[pipeline.nodes]` 中将 `N0_OB = false` 禁用该节点

#### Q: `ERROR: preflight blockers: N6_CCM (CCM) enabled but calibration data missing`

**原因**：启用了 N6_CCM 节点但未提供 ColorChar 数据

**解决方法**：
1. 在 TOML 配置文件中添加完整的 `[color_char]` 章节（必须同时包含 WB 和 CCM）
2. 或启用 `[quick_calib]` 提供完整数据
3. 或在 `[pipeline.nodes]` 中将 `N6_CCM = false`

#### Q: `ERROR: failed to load input image: xxx.png`

**原因**：输入图像文件不存在或格式不支持

**解决方法**：
1. 确认文件路径正确
2. 确认文件格式为 16-bit 单通道 PNG/TIFF/BMP

#### Q: `WARN: TOML load reported issues: [color_char] incomplete: missing wb_r_gain`

**原因**：ColorChar 数据不完整（原子加载要求 WB 和 CCM 同时存在）

**解决方法**：在 `[color_char]` 中补充缺失的字段

#### Q: `ERROR: need >=2 exposure groups for photon-transfer fit`

**原因**：SCM 标定要求至少 2 个不同曝光时间的图像组

**解决方法**：
1. 确认 `--root` 目录下有至少 2 个 `dark/exp_<X>us/` 和 `bright/exp_<X>us/` 子目录
2. 每个曝光时间对应一组 dark + bright 图像

#### Q: `ERROR: group N needs >=4 dark and >=4 bright frames`

**原因**：某个曝光组的图像数量不足（标定需要统计意义）

**解决方法**：每个曝光时间至少拍摄 4 张 dark 和 4 张 bright 图像

#### Q: `PTC fit non-positive, using single-point gain=...`

**原因**：PTC 拟合斜率非正（合成图像或信号范围过窄时可能出现）

**解决方法**：
1. 此为警告而非错误，标定会继续使用单点估计
2. 为提高精度，建议扩大曝光时间范围，使 bright 信号覆盖更大区间
3. 确认 bright 图像未饱和（mean < 0.98 * Max_DN）

#### Q: `cannot estimate system gain (no valid PTC points)`

**原因**：所有曝光组的 `bright_var - dark_var <= 0` 或 `bright_mean - dark_mean <= 0`

**解决方法**：
1. 检查 bright 图像是否真的比 dark 图像亮（照明是否正常）
2. 确认 bright 图像未饱和
3. 增加图像数量以提高 temporal variance 估计精度

### 7.2 编译错误

#### Q: `Could NOT find wxWidgets (missing: core base aui adv)`

**原因**：CMake 无法找到 wxWidgets 库

**解决方法**：
```powershell
cmake .. -DwxWidgets_ROOT_DIR="D:/vcpkg/installed/x64-windows" `
    -DwxWidgets_LIB_DIR="D:/vcpkg/installed/x64-windows/lib" `
    -DwxWidgets_CONFIGURATION="mswu" `
    -DwxWidgets_USE_REL_AND_DBG=OFF
```

#### Q: `error C2662: cannot convert 'this' pointer from 'const ImageBufferPool' to 'ImageBufferPool &'`

**原因**：`free_count` 方法声明为 const 但调用了非 const 的 `find_slot`

**解决方法**：已修复，`free_count` 改为直接遍历 slots_

### 7.3 图像质量问题

#### Q: 输出图像偏暗/偏亮

**原因**：位深配置或 ToneMapping 参数不正确

**解决方法**：
1. 确认 `effective_bits` 设置正确
2. 确认 `Max_DN = (1 << effective_bits) - 1`
3. 检查 SCM 的 `dark_signal_dn` 是否过大

#### Q: 输出图像颜色偏色

**原因**：WB 增益或 CCM 矩阵不正确

**解决方法**：
1. 校准 WB 增益（使用标准白色参考）
2. 使用 ColorChecker 重新标定 CCM 矩阵

#### Q: 输出图像有明显的马赛克/拉链效应

**原因**：Demosaicing 算法参数不合适

**解决方法**：
1. 检查输入是否为正确的 Bayer 格式
2. 确认 Bayer 相位（RGGB/GBRG/GRBG/BGGR）设置正确

### 7.4 性能问题

#### Q: 处理速度慢

**原因**：OpenMP 未启用或线程数不足

**解决方法**：
1. 确认 CMake 配置了 `-fopenmp`（MSVC 自动处理）
2. 设置环境变量 `OMP_NUM_THREADS` 控制线程数

#### Q: 内存占用过高

**原因**：图像尺寸过大或内存池配置不当

**解决方法**：
1. 使用 `--debug` 模式查看内存使用统计
2. 调整 `ImageBufferPool` 的预分配数量

---

## 8. 测试与验证

### 8.1 单元测试

```powershell
# 全部单元测试（10 个）
ctest -C Release --output-on-failure

# 仅运行 SCM 标定测试
build3/bin/Release/test_scm_calib.exe
```

**测试覆盖**：
- **边界测试**：全 0（死黑）、全 Max_DN（过曝）、Max_DN+1（溢出）
- **精度测试**：16-bit 线性阶段要求 AbsDiff == 0；浮点运算误差 < 1 LSB
- **SCM 标定测试**：合成带已知参数的 dark/bright 图像栈，验证参数恢复精度
  - `dark_offset_dn`、`dark_current_e_per_s`、`system_gain_dn_per_e`、`dark_noise_dn` 误差 < 5%

### 8.2 集成测试

- **线性空间一致性**：检查 N0-N6 中间数据，确保无负值下溢、无超过 Max_DN 的值
- **多线程竞态测试**：模拟高频曝光时间调整，验证参数热更新的原子操作

### 8.3 Python 自动化回归

```powershell
# 生成 Golden Reference（NumPy 高精度实现）
python scripts/generate_golden_reference.py --input raw.png --output-dir golden --bits 12

# 运行 C++ 流水线生成测试图像
isp_run --input raw.png --config config/pipeline_session.toml --output test_srgb.png --bits 12

# PSNR/SSIM 对比（阈值：PSNR > 30dB, SSIM > 0.95）
python scripts/compare_with_golden_image.py --test test_srgb.png --golden golden/golden_image.tiff
```

---

## 9. 技术栈

| 组件 | 版本 | 用途 |
|------|------|------|
| C++ | 20 | 核心算法实现 |
| OpenCV | 4.12.0 | 图像处理、矩阵运算 |
| OpenMP | 2.0 | 并行加速 |
| wxWidgets | 3.3.1 | GUI 框架 |
| toml++ | latest | TOML 配置文件解析 |
| GoogleTest | 1.17.0 | 单元测试框架 |
| Python | 3.12 | 自动化脚本 |
| NumPy | 2.1.3 | Golden Reference 计算 |
| scikit-image | 0.25.0 | SSIM 计算 |

---

## 10. 参考文档

- [docs/pipeline_dependency_analysis.md](docs/pipeline_dependency_analysis.md)：完整需求规格文档
- [config/pipeline_session.toml](config/pipeline_session.toml)：示例配置文件

---

*CameraToolKit ISP Pipeline - Bit-depth agnostic, thread-safe, production-ready industrial camera ISP pipeline.*
