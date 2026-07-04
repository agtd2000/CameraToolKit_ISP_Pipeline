// node_property_panel.cpp - 右侧节点属性面板实现。
#include "ui/node_property_panel.h"
#include <wx/sizer.h>
#include <wx/scrolwin.h>
#include <functional>
#include <string>
#include <memory>

#include "nodes/ob_node.h"
#include "nodes/dpc_node.h"
#include "nodes/lsc_node.h"
#include "nodes/denoise_node.h"
#include "nodes/demosaic_node.h"
#include "nodes/white_balance_node.h"
#include "nodes/ccm_node.h"
#include "nodes/tone_mapping_node.h"
#include "nodes/gamma_node.h"

wxDEFINE_EVENT(ispEVT_PARAM_CHANGED, wxCommandEvent);

namespace isp {

namespace {
const char* SourceTagText(ParamSource s) {
    switch (s) {
        case ParamSource::SCM:            return "[SCM]";
        case ParamSource::ColorChar:      return "[ColorChar]";
        case ParamSource::QuickCalib:     return "[QuickCalib]";
        case ParamSource::ManualOverride: return "[Manual-Override]";
        case ParamSource::Default:        return "[Default]";
        default:                          return "[None]";
    }
}
wxColour SourceTagColor(ParamSource s) {
    switch (s) {
        case ParamSource::ManualOverride: return wxColour(255, 220, 80);   // 黄色高亮
        case ParamSource::SCM:            return wxColour(180, 220, 255);
        case ParamSource::ColorChar:      return wxColour(200, 255, 200);
        case ParamSource::QuickCalib:     return wxColour(255, 220, 200);
        case ParamSource::Default:        return wxColour(220, 220, 220);
        default:                          return wxColour(220, 220, 220);
    }
}
} // namespace

NodePropertyPanel::NodePropertyPanel(wxWindow* parent) : wxPanel(parent) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    title_ = new wxStaticText(this, wxID_ANY, "(no node selected)");
    title_->SetFont(wxFont(11, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    sizer->Add(title_, 0, wxALL | wxALIGN_LEFT, 6);

    // 来源标签行
    auto* tag_row = new wxBoxSizer(wxHORIZONTAL);
    tag_row->Add(new wxStaticText(this, wxID_ANY, "Source:"), 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);
    tag_panel_ = new wxPanel(this, wxID_ANY);
    tag_panel_->SetBackgroundColour(wxColour(220, 220, 220));
    source_lbl_ = new wxStaticText(tag_panel_, wxID_ANY, "[None]");
    auto* tag_sizer = new wxBoxSizer(wxHORIZONTAL);
    tag_sizer->Add(source_lbl_, 0, wxALL, 4);
    tag_panel_->SetSizer(tag_sizer);
    tag_row->Add(tag_panel_, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 4);
    sizer->Add(tag_row, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // 参数区（可滚动）
    scroll_ = new wxScrolledWindow(this, wxID_ANY);
    scroll_->SetScrollRate(5, 5);
    params_ = new wxFlexGridSizer(2, 4, 4);
    params_->AddGrowableCol(1);
    scroll_->SetSizer(params_);
    sizer->Add(scroll_, 1, wxEXPAND | wxALL, 4);

    SetSizer(sizer);
}

void NodePropertyPanel::Clear() {
    node_.reset();
    session_ = nullptr;
    title_->SetLabelText("(no node selected)");
    source_lbl_->SetLabelText("[None]");
    tag_panel_->SetBackgroundColour(wxColour(220, 220, 220));
    tag_panel_->Refresh();
    params_->Clear(true);
}

void NodePropertyPanel::ShowNode(std::shared_ptr<ImageNode> node, SessionConfig& session) {
    node_ = node;
    session_ = &session;
    title_->SetLabelText(node ? node->name() : "(no node selected)");
    SetSourceTag(node ? node->param_source() : ParamSource::None);
    Rebuild();
    Layout();
}

void NodePropertyPanel::SetSourceTag(ParamSource s) {
    source_lbl_->SetLabelText(SourceTagText(s));
    tag_panel_->SetBackgroundColour(SourceTagColor(s));
    tag_panel_->Refresh();
}

void NodePropertyPanel::MarkOverride(const std::string& key, const std::string& val_repr) {
    if (!session_ || !node_) return;
    session_->mark_override(key, val_repr);
    session_->set_node_param_source(node_->id(), ParamSource::ManualOverride);
    node_->set_param_source(ParamSource::ManualOverride);
    SetSourceTag(ParamSource::ManualOverride);
    // 通知主框架异步保存 TOML
    wxCommandEvent evt(ispEVT_PARAM_CHANGED);
    evt.SetEventObject(this);
    wxPostEvent(GetParent(), evt);
}

void NodePropertyPanel::Rebuild() {
    // 清空旧参数控件
    params_->Clear(true);
    if (!node_) return;

    auto add_label = [&](const char* text) {
        params_->Add(new wxStaticText(scroll_, wxID_ANY, text), 0, wxALL | wxALIGN_CENTRE_VERTICAL, 2);
    };
    auto add_double_spin = [&](double val, double minv, double maxv, double inc,
                               const std::string& key, std::function<void(double)> setter) {
        auto* sp = new wxSpinCtrlDouble(scroll_, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                        wxSize(120, -1), wxSP_ARROW_KEYS, minv, maxv, val, inc);
        sp->SetDigits(4);
        params_->Add(sp, 0, wxALL | wxEXPAND, 2);
        sp->Bind(wxEVT_SPINCTRLDOUBLE, [this, key, setter](wxSpinDoubleEvent& e) {
            setter(e.GetValue());
            MarkOverride(key, std::to_string(e.GetValue()));
        });
    };

    if (auto ob = std::dynamic_pointer_cast<OBNode>(node_)) {
        add_label("Black Level (DN)");
        add_double_spin(ob->GetBlackLevel(), 0.0, 65535.0, 1.0, "ob.black_level",
                        [ob](double v){ ob->SetBlackLevel(v); });
    } else if (auto dpc = std::dynamic_pointer_cast<DPCNode>(node_)) {
        add_label("Threshold K");
        add_double_spin(6.0, 0.0, 100.0, 0.1, "dpc.threshold_k",
                        [dpc](double v){ dpc->SetThresholdK(v); });
    } else if (auto dns = std::dynamic_pointer_cast<DenoiseNode>(node_)) {
        add_label("Strength");
        add_double_spin(0.3, 0.0, 1.0, 0.05, "denoise.strength",
                        [dns](double v){ dns->SetStrength(v); });
    } else if (auto dm = std::dynamic_pointer_cast<DemosaicNode>(node_)) {
        add_label("Bayer Pattern");
        auto* ch = new wxChoice(scroll_, wxID_ANY);
        ch->Append("BGGR"); ch->Append("GBRG"); ch->Append("RGGB"); ch->Append("GRBG");
        ch->SetSelection(static_cast<int>(dm->pattern()));
        params_->Add(ch, 0, wxALL | wxEXPAND, 2);
        ch->Bind(wxEVT_CHOICE, [this, dm](wxCommandEvent& e) {
            dm->SetBayerPattern(static_cast<BayerPattern>(e.GetSelection()));
            MarkOverride("demosaic.pattern", std::to_string(e.GetSelection()));
        });
        add_label("Algorithm");
        auto* ch2 = new wxChoice(scroll_, wxID_ANY);
        ch2->Append("Bilinear"); ch2->Append("EdgeAware"); ch2->Append("AHD");
        ch2->SetSelection(1);
        params_->Add(ch2, 0, wxALL | wxEXPAND, 2);
        ch2->Bind(wxEVT_CHOICE, [this, dm](wxCommandEvent& e) {
            dm->SetAlgorithm(static_cast<DemosaicAlgo>(e.GetSelection()));
            MarkOverride("demosaic.algo", std::to_string(e.GetSelection()));
        });
        add_label("FCS");
        auto* fcs = new wxCheckBox(scroll_, wxID_ANY, "False Color Suppression");
        params_->Add(fcs, 0, wxALL | wxEXPAND, 2);
        fcs->Bind(wxEVT_CHECKBOX, [this, dm](wxCommandEvent& e) {
            dm->EnableFCS(e.IsChecked());
            MarkOverride("demosaic.fcs", e.IsChecked() ? "1" : "0");
        });
    } else if (auto wb = std::dynamic_pointer_cast<WhiteBalanceNode>(node_)) {
        cv::Vec3f g = wb->gains();
        add_label("R Gain");
        add_double_spin(g[0], 0.0, 16.0, 0.01, "wb.r_gain",
                        [wb](double v){ cv::Vec3f c = wb->gains(); wb->SetGains(v, c[1], c[2]); });
        add_label("G Gain");
        add_double_spin(g[1], 0.0, 16.0, 0.01, "wb.g_gain",
                        [wb](double v){ cv::Vec3f c = wb->gains(); wb->SetGains(c[0], v, c[2]); });
        add_label("B Gain");
        add_double_spin(g[2], 0.0, 16.0, 0.01, "wb.b_gain",
                        [wb](double v){ cv::Vec3f c = wb->gains(); wb->SetGains(c[0], c[1], v); });
    } else if (auto ccm = std::dynamic_pointer_cast<CCMNode>(node_)) {
        // CCMNode 未暴露矩阵 getter，初始用单位矩阵；用户编辑后用本地状态重建矩阵。
        auto ccm_state = std::make_shared<cv::Matx33d>(cv::Matx33d::eye());
        auto ccm_off = std::make_shared<cv::Vec3d>(0, 0, 0);
        static const char* mnames[9] = {"M00","M01","M02","M10","M11","M12","M20","M21","M22"};
        for (int idx = 0; idx < 9; ++idx) {
            int r = idx / 3, c = idx % 3;
            add_label(mnames[idx]);
            add_double_spin((*ccm_state)(r, c), -4.0, 4.0, 0.01,
                            std::string("ccm.") + mnames[idx],
                            [ccm, ccm_state, r, c](double v) {
                                (*ccm_state)(r, c) = v;
                                ccm->SetMatrix(*ccm_state);
                            });
        }
        static const char* onames[3] = {"Offset R","Offset G","Offset B"};
        for (int i = 0; i < 3; ++i) {
            add_label(onames[i]);
            add_double_spin(0.0, -1024.0, 1024.0, 1.0,
                            std::string("ccm.off") + std::to_string(i),
                            [ccm, ccm_off, i](double v) {
                                (*ccm_off)[i] = v;
                                ccm->SetOffset(*ccm_off);
                            });
        }
    } else if (auto tm = std::dynamic_pointer_cast<ToneMappingNode>(node_)) {
        add_label("Input Range (DN)");
        add_double_spin(tm->input_range(), 1.0, 65535.0, 1.0, "tm.input_range",
                        [tm](double v){ tm->SetInputRange(v); });
    } else if (auto gm = std::dynamic_pointer_cast<GammaNode>(node_)) {
        add_label("Gamma");
        add_double_spin(gm->gamma(), 0.1, 4.0, 0.01, "gamma",
                        [gm](double v){ gm->SetGamma(v); });
    }
    // LSCNode 仅依赖地图，无可调标量参数，保持空白
}

} // namespace isp
