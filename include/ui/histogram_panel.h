// histogram_panel.h - 直方图面板。
//
// 自定义 wxPaintDC 绘制 256-bin 直方图：
// - 灰度图像：使用灰色曲线描述
// - 彩色图像：使用 R/G/B 三色曲线描述，可选择显示某个通道
#pragma once

#include <wx/wx.h>
#include <wx/graphics.h>
#include <opencv2/core.hpp>
#include <vector>
#include <array>
#include <memory>
#include "core/bit_depth.h"

namespace isp {

class HistogramPanel : public wxPanel {
public:
    explicit HistogramPanel(wxWindow* parent);

    void SetImage(const cv::Mat& img);
    void SetBitDepth(const BitDepthConfig& bd) { bit_depth_ = bd; Recompute(); Refresh(); }

    // 通道显示控制（彩色图像有效）
    void SetShowR(bool on) { show_r_ = on; Refresh(); }
    void SetShowG(bool on) { show_g_ = on; Refresh(); }
    void SetShowB(bool on) { show_b_ = on; Refresh(); }

private:
    void OnPaint(wxPaintEvent& e);
    void OnSize(wxSizeEvent& e);
    // 重新计算 256-bin 直方图
    void Recompute();
    // 绘制直方图曲线（半透明填充 + 轮廓线）
    void DrawHistogramCurve(wxGraphicsContext* gc, const std::vector<long>& hist,
                            const wxColour& color, int plot_x, int plot_y,
                            int plot_w, int plot_h, int bins, double max_scale);

    cv::Mat img_;
    BitDepthConfig bit_depth_;

    // 灰度直方图（单通道或彩色图像的亮度）
    std::vector<long> hist_gray_;
    // RGB 三通道直方图
    std::vector<long> hist_r_;
    std::vector<long> hist_g_;
    std::vector<long> hist_b_;

    long max_count_ = 1;
    bool is_color_ = false;  // 是否为彩色图像

    // 通道显示开关
    bool show_r_ = true;
    bool show_g_ = true;
    bool show_b_ = true;

    wxPanel* canvas_ = nullptr;  // 绘图画布
};

} // namespace isp
