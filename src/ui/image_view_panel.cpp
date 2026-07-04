// image_view_panel.cpp - 中间图像查看器实现。
#include "ui/image_view_panel.h"
#include <wx/dcbuffer.h>
#include <wx/sizer.h>
#include <opencv2/imgproc.hpp>
#include <cstring>

namespace isp {

namespace {
// 把 8U BGR cv::Mat 转为 wxImage (RGB 顺序)，数据拷贝。
wxImage MatToWxImage(const cv::Mat& bgr8) {
    if (bgr8.empty()) return wxImage();
    cv::Mat rgb;
    if (bgr8.channels() == 1) cv::cvtColor(bgr8, rgb, cv::COLOR_GRAY2RGB);
    else cv::cvtColor(bgr8, rgb, cv::COLOR_BGR2RGB);
    if (!rgb.isContinuous()) rgb = rgb.clone();
    wxImage img(rgb.cols, rgb.rows);
    std::memcpy(img.GetData(), rgb.data, static_cast<size_t>(rgb.total()) * 3);
    return img;
}
} // namespace

ImageViewPanel::ImageViewPanel(wxWindow* parent) : wxPanel(parent) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    // 顶部控制条
    auto* bar = new wxBoxSizer(wxHORIZONTAL);
    choice_ = new wxChoice(this, wxID_ANY);
    choice_->Append("Raw Input (N0)");
    choice_->Append("Final sRGB (N8)");
    choice_->SetSelection(1);
    fc_check_ = new wxCheckBox(this, wxID_ANY, "False Color (over-exposure)");
    bar->Add(new wxStaticText(this, wxID_ANY, "View:"), 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);
    bar->Add(choice_, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);
    bar->Add(fc_check_, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 8);
    bar->AddStretchSpacer(1);
    sizer->Add(bar, 0, wxEXPAND);

    // 画布
    canvas_ = new wxPanel(this, wxID_ANY);
    canvas_->SetBackgroundStyle(wxBG_STYLE_PAINT);
    canvas_->SetBackgroundColour(*wxBLACK);
    canvas_->SetMinSize(wxSize(480, 320));
    canvas_->SetCursor(wxCursor(wxCURSOR_CROSS));
    sizer->Add(canvas_, 1, wxEXPAND);

    SetSizer(sizer);

    canvas_->Bind(wxEVT_PAINT, &ImageViewPanel::OnPaint, this);
    canvas_->Bind(wxEVT_SIZE, &ImageViewPanel::OnSize, this);
    canvas_->Bind(wxEVT_MOUSEWHEEL, &ImageViewPanel::OnMouseWheel, this);
    canvas_->Bind(wxEVT_MOTION, &ImageViewPanel::OnMouseMove, this);
    canvas_->Bind(wxEVT_LEFT_DOWN, &ImageViewPanel::OnMouseDown, this);
    canvas_->Bind(wxEVT_LEFT_UP, &ImageViewPanel::OnMouseUp, this);
    choice_->Bind(wxEVT_CHOICE, &ImageViewPanel::OnChoice, this);
    fc_check_->Bind(wxEVT_CHECKBOX, &ImageViewPanel::OnFalseColor, this);
}

void ImageViewPanel::SetImage(const cv::Mat& img, bool is_raw) {
    if (is_raw) raw_img_ = img;
    else final_img_ = img;
    zoom_ = 1.0;
    offset_x_ = 0;
    offset_y_ = 0;
    RebuildDisplay();
    canvas_->Refresh();
}

void ImageViewPanel::SetViewMode(int mode) {
    if (mode == view_mode_) return;
    view_mode_ = mode;
    choice_->SetSelection(mode);
    RebuildDisplay();
    canvas_->Refresh();
}

void ImageViewPanel::RebuildDisplay() {
    cv::Mat src = (view_mode_ == 0) ? raw_img_ : final_img_;
    if (src.empty()) { display_.release(); base_img_ = wxImage(); return; }

    if (src.depth() == CV_16U) {
        // 16U 归一化到 8U 显示
        double mn, mx;
        cv::minMaxLoc(src, &mn, &mx);
        double scale = mx > 0 ? 255.0 / mx : 1.0;
        src.convertTo(display_, CV_8U, scale);
        if (display_.channels() == 1) {
            cv::cvtColor(display_, display_, cv::COLOR_GRAY2BGR);
        }
    } else {
        if (src.channels() == 1) cv::cvtColor(src, display_, cv::COLOR_GRAY2BGR);
        else display_ = src.clone();
    }

    if (false_color_) {
        // >Max_DN*0.95 染红；归一化后阈值约 0.95*255
        int thr = static_cast<int>(0.95 * 255.0);
        for (int r = 0; r < display_.rows; ++r) {
            cv::Vec3b* p = display_.ptr<cv::Vec3b>(r);
            for (int c = 0; c < display_.cols; ++c) {
                int v = (p[c][0] + p[c][1] + p[c][2]) / 3;
                if (v >= thr) { p[c][0] = 0; p[c][1] = 0; p[c][2] = 255; }  // BGR 红
            }
        }
    }
    base_img_ = MatToWxImage(display_);
}

void ImageViewPanel::OnChoice(wxCommandEvent& e) {
    int sel = choice_->GetSelection();
    if (sel >= 0) {
        view_mode_ = sel;
        RebuildDisplay();
        canvas_->Refresh();
    }
    e.Skip();
}

void ImageViewPanel::OnFalseColor(wxCommandEvent& e) {
    false_color_ = fc_check_->IsChecked();
    RebuildDisplay();
    canvas_->Refresh();
    e.Skip();
}

void ImageViewPanel::OnSize(wxSizeEvent& e) {
    if (base_img_.IsOk() && zoom_ == 1.0) {
        wxSize sz = canvas_->GetClientSize();
        if (sz.GetWidth() > 0 && sz.GetHeight() > 0) {
            int img_w = base_img_.GetWidth();
            int img_h = base_img_.GetHeight();
            if (img_w > 0 && img_h > 0) {
                double scale_w = static_cast<double>(sz.GetWidth()) / img_w;
                double scale_h = static_cast<double>(sz.GetHeight()) / img_h;
                zoom_ = std::min(scale_w, scale_h);
                offset_x_ = (sz.GetWidth() - static_cast<int>(img_w * zoom_)) / 2;
                offset_y_ = (sz.GetHeight() - static_cast<int>(img_h * zoom_)) / 2;
            }
        }
    }
    canvas_->Refresh();
    e.Skip();
}

void ImageViewPanel::OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(canvas_);
    dc.SetBackground(*wxBLACK_BRUSH);
    dc.Clear();
    if (!base_img_.IsOk()) {
        dc.SetTextForeground(*wxWHITE);
        dc.DrawText("No image", 12, 12);
        return;
    }
    wxSize sz = canvas_->GetClientSize();
    if (sz.GetWidth() <= 0 || sz.GetHeight() <= 0) return;

    int img_w = base_img_.GetWidth();
    int img_h = base_img_.GetHeight();
    if (img_w <= 0 || img_h <= 0) return;

    int draw_w = static_cast<int>(img_w * zoom_);
    int draw_h = static_cast<int>(img_h * zoom_);

    wxImage scaled = base_img_.Scale(draw_w, draw_h, wxIMAGE_QUALITY_HIGH);
    wxBitmap bmp(scaled);
    dc.DrawBitmap(bmp, offset_x_, offset_y_, false);
}

void ImageViewPanel::OnMouseWheel(wxMouseEvent& e) {
    if (!base_img_.IsOk()) { e.Skip(); return; }

    int img_w = base_img_.GetWidth();
    int img_h = base_img_.GetHeight();
    if (img_w <= 0 || img_h <= 0) { e.Skip(); return; }

    wxPoint pos = e.GetPosition();
    int mouse_x = pos.x;
    int mouse_y = pos.y;

    double zoom_delta = e.GetWheelRotation() > 0 ? 1.1 : 0.9;
    double new_zoom = zoom_ * zoom_delta;
    new_zoom = std::max(0.1, std::min(new_zoom, 10.0));

    double img_x = static_cast<double>(mouse_x - offset_x_) / zoom_;
    double img_y = static_cast<double>(mouse_y - offset_y_) / zoom_;

    offset_x_ = static_cast<int>(mouse_x - img_x * new_zoom);
    offset_y_ = static_cast<int>(mouse_y - img_y * new_zoom);

    wxSize sz = canvas_->GetClientSize();
    int draw_w = static_cast<int>(img_w * new_zoom);
    int draw_h = static_cast<int>(img_h * new_zoom);

    offset_x_ = std::min(std::max(offset_x_, sz.GetWidth() - draw_w), 0);
    offset_y_ = std::min(std::max(offset_y_, sz.GetHeight() - draw_h), 0);

    zoom_ = new_zoom;
    canvas_->Refresh();
    e.Skip();
}

void ImageViewPanel::OnMouseMove(wxMouseEvent& e) {
    wxPoint pos = e.GetPosition();
    mouse_x_ = pos.x;
    mouse_y_ = pos.y;

    if (dragging_) {
        int dx = pos.x - drag_x_;
        int dy = pos.y - drag_y_;

        offset_x_ += dx;
        offset_y_ += dy;

        int img_w = base_img_.GetWidth();
        int img_h = base_img_.GetHeight();
        wxSize sz = canvas_->GetClientSize();
        int draw_w = static_cast<int>(img_w * zoom_);
        int draw_h = static_cast<int>(img_h * zoom_);

        offset_x_ = std::min(std::max(offset_x_, sz.GetWidth() - draw_w), 0);
        offset_y_ = std::min(std::max(offset_y_, sz.GetHeight() - draw_h), 0);

        drag_x_ = pos.x;
        drag_y_ = pos.y;
        canvas_->Refresh();
    }

    UpdateStatusBar(mouse_x_, mouse_y_);
    e.Skip();
}

void ImageViewPanel::OnMouseDown(wxMouseEvent& e) {
    if (!base_img_.IsOk()) { e.Skip(); return; }

    int img_w = base_img_.GetWidth();
    int img_h = base_img_.GetHeight();
    wxSize sz = canvas_->GetClientSize();
    int draw_w = static_cast<int>(img_w * zoom_);
    int draw_h = static_cast<int>(img_h * zoom_);

    if (draw_w > sz.GetWidth() || draw_h > sz.GetHeight()) {
        dragging_ = true;
        wxPoint pos = e.GetPosition();
        drag_x_ = pos.x;
        drag_y_ = pos.y;
        canvas_->SetCursor(wxCursor(wxCURSOR_HAND));
    }
    e.Skip();
}

void ImageViewPanel::OnMouseUp(wxMouseEvent& e) {
    if (dragging_) {
        dragging_ = false;
        canvas_->SetCursor(wxCursor(wxCURSOR_CROSS));
    }
    e.Skip();
}

bool ImageViewPanel::ScreenToImage(int screen_x, int screen_y, int& img_x, int& img_y) {
    if (!base_img_.IsOk()) return false;

    int img_w = base_img_.GetWidth();
    int img_h = base_img_.GetHeight();
    if (img_w <= 0 || img_h <= 0 || zoom_ <= 0) return false;

    img_x = static_cast<int>((screen_x - offset_x_) / zoom_);
    img_y = static_cast<int>((screen_y - offset_y_) / zoom_);

    return (img_x >= 0 && img_x < img_w && img_y >= 0 && img_y < img_h);
}

void ImageViewPanel::UpdateStatusBar(int mouse_x, int mouse_y) {
    wxFrame* frame = dynamic_cast<wxFrame*>(GetParent()->GetParent());
    if (!frame) return;

    wxStatusBar* sb = frame->GetStatusBar();
    if (!sb) return;

    int img_x, img_y;
    if (ScreenToImage(mouse_x, mouse_y, img_x, img_y)) {
        cv::Mat src = (view_mode_ == 0) ? raw_img_ : final_img_;
        if (!src.empty()) {
            if (src.channels() == 1) {
                if (src.depth() == CV_16U) {
                    uint16_t val = src.at<uint16_t>(img_y, img_x);
                    sb->SetStatusText(wxString::Format("Pixel: (%d, %d) | Value: %d (16-bit)",
                        img_x, img_y, val));
                } else {
                    uint8_t val = src.at<uint8_t>(img_y, img_x);
                    sb->SetStatusText(wxString::Format("Pixel: (%d, %d) | Value: %d",
                        img_x, img_y, val));
                }
            } else if (src.channels() == 3) {
                if (src.depth() == CV_16U) {
                    uint16_t b = src.at<cv::Vec3w>(img_y, img_x)[0];
                    uint16_t g = src.at<cv::Vec3w>(img_y, img_x)[1];
                    uint16_t r = src.at<cv::Vec3w>(img_y, img_x)[2];
                    sb->SetStatusText(wxString::Format("Pixel: (%d, %d) | RGB: (%d, %d, %d) (16-bit)",
                        img_x, img_y, r, g, b));
                } else {
                    uint8_t b = src.at<cv::Vec3b>(img_y, img_x)[0];
                    uint8_t g = src.at<cv::Vec3b>(img_y, img_x)[1];
                    uint8_t r = src.at<cv::Vec3b>(img_y, img_x)[2];
                    sb->SetStatusText(wxString::Format("Pixel: (%d, %d) | RGB: (%d, %d, %d)",
                        img_x, img_y, r, g, b));
                }
            }
        }
    } else {
        sb->SetStatusText("");
    }
}

} // namespace isp
