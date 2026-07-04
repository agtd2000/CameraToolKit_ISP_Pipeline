// histogram_panel.cpp - 直方图实现。
#include "ui/histogram_panel.h"
#include <wx/dcbuffer.h>
#include <wx/sizer.h>
#include <wx/graphics.h>

namespace isp {

HistogramPanel::HistogramPanel(wxWindow* parent) : wxPanel(parent) {
    SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    hist_gray_.assign(256, 0);
    hist_r_.assign(256, 0);
    hist_g_.assign(256, 0);
    hist_b_.assign(256, 0);

    auto* sizer = new wxBoxSizer(wxVERTICAL);

    // 顶部控制条（彩色图像时显示 R/G/B 通道选择）
    auto* bar_panel = new wxPanel(this, wxID_ANY);
    bar_panel->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    auto* bar = new wxBoxSizer(wxHORIZONTAL);
    auto* title = new wxStaticText(bar_panel, wxID_ANY, "Histogram");
    title->SetFont(wxFont(9, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    bar->Add(title, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);

    bar->AddStretchSpacer(1);

    auto* r_check = new wxCheckBox(bar_panel, wxID_ANY, "R");
    auto* g_check = new wxCheckBox(bar_panel, wxID_ANY, "G");
    auto* b_check = new wxCheckBox(bar_panel, wxID_ANY, "B");
    r_check->SetValue(true);
    g_check->SetValue(true);
    b_check->SetValue(true);

    bar->Add(r_check, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);
    bar->Add(g_check, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);
    bar->Add(b_check, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);

    bar_panel->SetSizer(bar);
    sizer->Add(bar_panel, 0, wxEXPAND);

    // 画布
    auto* canvas = new wxPanel(this, wxID_ANY);
    canvas->SetBackgroundStyle(wxBG_STYLE_PAINT);
    canvas->SetBackgroundColour(*wxWHITE);
    canvas->SetMinSize(wxSize(400, 280));
    sizer->Add(canvas, 1, wxEXPAND);

    SetSizer(sizer);

    canvas->Bind(wxEVT_PAINT, &HistogramPanel::OnPaint, this);
    canvas->Bind(wxEVT_SIZE, &HistogramPanel::OnSize, this);
    r_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { show_r_ = e.IsChecked(); Refresh(); });
    g_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { show_g_ = e.IsChecked(); Refresh(); });
    b_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { show_b_ = e.IsChecked(); Refresh(); });

    // 保存画布指针用于绘制
    canvas_ = canvas;
}

void HistogramPanel::SetImage(const cv::Mat& img) {
    img_ = img;
    Recompute();
    Refresh();
}

void HistogramPanel::Recompute() {
    hist_gray_.assign(256, 0);
    hist_r_.assign(256, 0);
    hist_g_.assign(256, 0);
    hist_b_.assign(256, 0);
    max_count_ = 1;
    if (img_.empty()) return;

    int max_dn = bit_depth_.max_dn();
    if (max_dn <= 0) max_dn = 4095;
    const int bins = 256;
    double scale = static_cast<double>(bins) / (max_dn + 1);

    is_color_ = (img_.channels() >= 3);

    if (!is_color_) {
        // 灰度图像
        if (img_.depth() == CV_16U) {
            for (int r = 0; r < img_.rows; ++r) {
                const uint16_t* p = img_.ptr<uint16_t>(r);
                for (int c = 0; c < img_.cols; ++c) {
                    int b = static_cast<int>(p[c] * scale);
                    if (b < 0) b = 0;
                    if (b >= bins) b = bins - 1;
                    hist_gray_[b]++;
                }
            }
        } else if (img_.depth() == CV_8U) {
            for (int r = 0; r < img_.rows; ++r) {
                const uint8_t* p = img_.ptr<uint8_t>(r);
                for (int c = 0; c < img_.cols; ++c) {
                    int idx = p[c];
                    if (idx >= bins) idx = bins - 1;
                    hist_gray_[idx]++;
                }
            }
        }
        for (long c : hist_gray_) if (c > max_count_) max_count_ = c;
    } else {
        // 彩色图像：分别计算 R/G/B 通道直方图
        if (img_.depth() == CV_16U) {
            for (int r = 0; r < img_.rows; ++r) {
                const cv::Vec3w* p = img_.ptr<cv::Vec3w>(r);
                for (int c = 0; c < img_.cols; ++c) {
                    // OpenCV 默认 BGR 顺序
                    int b = static_cast<int>(p[c][0] * scale);
                    int g = static_cast<int>(p[c][1] * scale);
                    int rr = static_cast<int>(p[c][2] * scale);
                    if (b < 0) b = 0; if (b >= bins) b = bins - 1;
                    if (g < 0) g = 0; if (g >= bins) g = bins - 1;
                    if (rr < 0) rr = 0; if (rr >= bins) rr = bins - 1;
                    hist_b_[b]++;
                    hist_g_[g]++;
                    hist_r_[rr]++;
                }
            }
        } else if (img_.depth() == CV_8U) {
            for (int r = 0; r < img_.rows; ++r) {
                const cv::Vec3b* p = img_.ptr<cv::Vec3b>(r);
                for (int c = 0; c < img_.cols; ++c) {
                    int b = p[c][0]; int g = p[c][1]; int rr = p[c][2];
                    if (b >= bins) b = bins - 1;
                    if (g >= bins) g = bins - 1;
                    if (rr >= bins) rr = bins - 1;
                    hist_b_[b]++;
                    hist_g_[g]++;
                    hist_r_[rr]++;
                }
            }
        }
        for (long c : hist_r_) if (c > max_count_) max_count_ = c;
        for (long c : hist_g_) if (c > max_count_) max_count_ = c;
        for (long c : hist_b_) if (c > max_count_) max_count_ = c;
    }
}

void HistogramPanel::OnSize(wxSizeEvent& e) {
    Refresh();
    e.Skip();
}

void HistogramPanel::DrawHistogramCurve(wxGraphicsContext* gc, const std::vector<long>& hist,
                                        const wxColour& color, int plot_x, int plot_y,
                                        int plot_w, int plot_h, int bins, double max_scale) {
    if (hist.empty() || max_scale <= 0 || !gc) return;

    double bar_w = static_cast<double>(plot_w) / bins;

    // 收集所有点坐标
    std::vector<wxPoint2DDouble> points;
    points.reserve(bins + 2);
    for (int i = 0; i < bins; ++i) {
        long cnt = hist[i];
        double h = static_cast<double>(cnt) / max_scale * plot_h;
        double x = plot_x + i * bar_w;
        double y = plot_y + plot_h - h;
        points.emplace_back(x, y);
    }
    // 闭合到 X 轴
    points.emplace_back(plot_x + (bins - 1) * bar_w, plot_y + plot_h);
    points.emplace_back(plot_x, plot_y + plot_h);

    // 创建填充路径
    wxGraphicsPath path = gc->CreatePath();
    if (!points.empty()) {
        path.MoveToPoint(points[0]);
        for (size_t i = 1; i < points.size(); ++i) {
            path.AddLineToPoint(points[i]);
        }
        path.CloseSubpath();

        // 填充半透明区域
        wxBrush fill_brush(wxColour(color.Red(), color.Green(), color.Blue(), 80));
        gc->SetBrush(fill_brush);
        gc->FillPath(path);
    }

    // 绘制曲线轮廓
    wxGraphicsPath line_path = gc->CreatePath();
    if (bins > 0) {
        line_path.MoveToPoint(points[0]);
        for (int i = 1; i < bins; ++i) {
            line_path.AddLineToPoint(points[i]);
        }
        gc->SetPen(wxPen(color, 2));
        gc->StrokePath(line_path);
    }
}

void HistogramPanel::OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(canvas_);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();

    wxSize sz = canvas_->GetClientSize();
    if (hist_gray_.empty() && hist_r_.empty()) return;

    const int bins = 256;

    // 留出边距给坐标轴
    const int margin_left = 40;
    const int margin_right = 10;
    const int margin_top = 15;
    const int margin_bottom = 25;

    int plot_x = margin_left;
    int plot_y = margin_top;
    int plot_w = sz.GetWidth() - margin_left - margin_right;
    int plot_h = sz.GetHeight() - margin_top - margin_bottom;

    if (plot_w <= 0 || plot_h <= 0) return;

    // 获取 Max_DN 用于 X 轴标签
    int max_dn = bit_depth_.max_dn();
    if (max_dn <= 0) max_dn = 4095;

    // 绘制坐标轴
    dc.SetPen(*wxBLACK_PEN);
    dc.DrawLine(plot_x, plot_y, plot_x, plot_y + plot_h);
    dc.DrawLine(plot_x, plot_y + plot_h, plot_x + plot_w, plot_y + plot_h);

    // 绘制坐标轴名称
    wxFont axis_font(8, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);
    wxFont label_font(9, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
    dc.SetFont(label_font);

    dc.SetTextForeground(*wxBLACK);
    wxSize count_sz = dc.GetTextExtent("Count");
    dc.DrawText("Count", plot_x, plot_y - count_sz.GetHeight() - 2);

    wxSize pv_sz = dc.GetTextExtent("Pixel Value");
    dc.DrawText("Pixel Value", plot_x + plot_w - pv_sz.GetWidth(), plot_y + plot_h + 12);

    // 绘制 X 轴刻度数值
    dc.SetFont(axis_font);
    double bar_w = static_cast<double>(plot_w) / bins;
    for (int tick = 0; tick <= 4; ++tick) {
        int bin_idx = tick * (bins - 1) / 4;
        int x = plot_x + static_cast<int>(bin_idx * bar_w);
        int dn_value = static_cast<int>(static_cast<double>(bin_idx) / (bins - 1) * max_dn);

        dc.DrawLine(x, plot_y + plot_h, x, plot_y + plot_h + 4);

        wxString label = wxString::Format("%d", dn_value);
        wxSize text_sz = dc.GetTextExtent(label);
        dc.DrawText(label, x - text_sz.GetWidth() / 2, plot_y + plot_h + 5);
    }

    // 计算当前显示通道的最大值，用于 Y 轴范围
    long max_visible = 1;
    if (!is_color_) {
        for (long c : hist_gray_) if (c > max_visible) max_visible = c;
    } else {
        if (show_r_) { for (long c : hist_r_) if (c > max_visible) max_visible = c; }
        if (show_g_) { for (long c : hist_g_) if (c > max_visible) max_visible = c; }
        if (show_b_) { for (long c : hist_b_) if (c > max_visible) max_visible = c; }
    }
    // 纵轴最大值 = 显示通道最大值 * 1.05
    double max_scale = static_cast<double>(max_visible) * 1.05;
    if (max_scale < 1.0) max_scale = 1.0;

    // 绘制 Y 轴刻度数值
    for (int tick = 0; tick <= 4; ++tick) {
        int y = plot_y + plot_h - tick * plot_h / 4;
        long count_value = static_cast<long>(static_cast<double>(tick) / 4 * max_scale);

        dc.DrawLine(plot_x - 4, y, plot_x, y);

        wxString label;
        if (count_value >= 1000000) {
            label = wxString::Format("%.1fM", count_value / 1000000.0);
        } else if (count_value >= 1000) {
            label = wxString::Format("%.1fK", count_value / 1000.0);
        } else {
            label = wxString::Format("%ld", count_value);
        }
        wxSize text_sz = dc.GetTextExtent(label);
        dc.DrawText(label, plot_x - text_sz.GetWidth() - 6, y - text_sz.GetHeight() / 2);
    }

    // 设置裁剪区域
    dc.SetClippingRegion(plot_x, plot_y, plot_w, plot_h);

    // 使用 wxGraphicsContext 绘制半透明填充
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromUnknownDC(dc));
    if (gc) {
        gc->Clip(plot_x, plot_y, plot_w, plot_h);

        // 绘制直方图曲线
        if (!is_color_) {
            // 灰度图像：使用灰色曲线
            DrawHistogramCurve(gc.get(), hist_gray_, wxColour(128, 128, 128),
                              plot_x, plot_y, plot_w, plot_h, bins, max_scale);
        } else {
            // 彩色图像：使用 R/G/B 三色曲线
            if (show_r_) {
                DrawHistogramCurve(gc.get(), hist_r_, wxColour(220, 40, 40),
                                  plot_x, plot_y, plot_w, plot_h, bins, max_scale);
            }
            if (show_g_) {
                DrawHistogramCurve(gc.get(), hist_g_, wxColour(40, 180, 40),
                                  plot_x, plot_y, plot_w, plot_h, bins, max_scale);
            }
            if (show_b_) {
                DrawHistogramCurve(gc.get(), hist_b_, wxColour(40, 80, 220),
                                  plot_x, plot_y, plot_w, plot_h, bins, max_scale);
            }
        }
    }

    dc.DestroyClippingRegion();
}

} // namespace isp
