// image_view_panel.h - 中间图像查看面板。
//
// 自定义 wxPaintDC 绘制 cv::Mat（16U 先归一化到 8U 显示）。
// 顶部一个 wxChoice 切换 "Raw Input (N0)" / "Final sRGB (N8)"。
// 一个 wxCheckBox 开关伪彩色过曝映射：>Max_DN*0.95 的像素染红。
#pragma once

#include <wx/wx.h>
#include <wx/choice.h>
#include <wx/checkbox.h>
#include <opencv2/core.hpp>
#include "core/bit_depth.h"

namespace isp {

class ImageViewPanel : public wxPanel {
public:
    explicit ImageViewPanel(wxWindow* parent);

    // 设置图像。is_raw=true 表示原始 16U 输入，false 表示最终 8U sRGB。
    void SetImage(const cv::Mat& img, bool is_raw);

    void SetFalseColor(bool on) { false_color_ = on; RebuildDisplay(); Refresh(); }
    void SetBitDepth(const BitDepthConfig& bd) { bit_depth_ = bd; RebuildDisplay(); Refresh(); }

    int  GetViewMode() const { return view_mode_; }
    // 0 = Raw, 1 = Final
    void SetViewMode(int mode);

private:
    void OnPaint(wxPaintEvent& e);
    void OnChoice(wxCommandEvent& e);
    void OnFalseColor(wxCommandEvent& e);
    void OnSize(wxSizeEvent& e);
    void OnMouseWheel(wxMouseEvent& e);
    void OnMouseMove(wxMouseEvent& e);
    void OnMouseDown(wxMouseEvent& e);
    void OnMouseUp(wxMouseEvent& e);
    // 把当前视图模式对应的图像转为 8U BGR display_ 并重建 base_img_
    void RebuildDisplay();
    // 更新状态栏信息
    void UpdateStatusBar(int mouse_x, int mouse_y);
    // 计算鼠标位置对应的图像像素坐标
    bool ScreenToImage(int screen_x, int screen_y, int& img_x, int& img_y);

    cv::Mat raw_img_;    // 16U 原始输入
    cv::Mat final_img_;  // 8U sRGB 最终输出
    cv::Mat display_;    // 当前用于显示的 8U BGR
    wxImage base_img_;   // 由 display_ 转换的 wxImage（用于缩放绘制）

    BitDepthConfig bit_depth_;
    bool false_color_ = false;
    int  view_mode_   = 1;  // 默认 Final

    wxChoice*   choice_    = nullptr;
    wxCheckBox* fc_check_  = nullptr;
    wxPanel*    canvas_    = nullptr;  // 实际绘制图像的子面板

    double zoom_      = 1.0;   // 当前缩放比例
    int    offset_x_  = 0;     // 图像水平偏移
    int    offset_y_  = 0;     // 图像垂直偏移
    int    mouse_x_   = 0;     // 当前鼠标在画布上的X坐标
    int    mouse_y_   = 0;     // 当前鼠标在画布上的Y坐标

    bool   dragging_  = false; // 是否正在拖动
    int    drag_x_    = 0;     // 拖动开始时的鼠标X坐标
    int    drag_y_    = 0;     // 拖动开始时的鼠标Y坐标
};

} // namespace isp
