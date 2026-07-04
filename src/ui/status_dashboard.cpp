// status_dashboard.cpp - 顶部状态灯条实现。
#include "ui/status_dashboard.h"
#include <wx/sizer.h>

namespace isp {

namespace {
// 把 NodeStatus 映射为颜色与 ASCII 文字
void StatusVisual(NodeStatus s, wxColour& color, const char*& text) {
    switch (s) {
        case NodeStatus::LoadedEnabled: color = wxColour(40, 200, 80);   text = "OK";   break;
        case NodeStatus::DataMissing:   color = wxColour(220, 50, 50);   text = "MISS"; break;
        case NodeStatus::Bypassed:      color = wxColour(150, 150, 150); text = "BYP";  break;
        default:                        color = wxColour(150, 150, 150); text = "?";    break;
    }
}
} // namespace

StatusDashboard::StatusDashboard(wxWindow* parent) : wxPanel(parent) {
    auto* top = new wxBoxSizer(wxVERTICAL);
    auto* row = new wxBoxSizer(wxHORIZONTAL);

    // 节点短名表（与 N0..N8 对应）
    static const char* kShort[] = {
        "N0 OB", "N1 DPC", "N2 LSC", "N3 DN", "N4 DM",
        "N5 WB", "N6 CCM", "N7 TM", "N8 Gamma"
    };

    for (int i = 0; i < 9; ++i) {
        auto* col = new wxBoxSizer(wxVERTICAL);
        auto* box = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxSize(28, 28));
        box->SetBackgroundColour(wxColour(150, 150, 150));
        auto* name = new wxStaticText(this, wxID_ANY, kShort[i],
                                      wxDefaultPosition, wxDefaultSize, wxALIGN_CENTRE);
        auto* state = new wxStaticText(this, wxID_ANY, "BYP",
                                       wxDefaultPosition, wxDefaultSize, wxALIGN_CENTRE);
        col->Add(box,   0, wxALIGN_CENTRE | wxALL, 2);
        col->Add(name,  0, wxALIGN_CENTRE | wxLEFT | wxRIGHT, 2);
        col->Add(state, 0, wxALIGN_CENTRE | wxLEFT | wxRIGHT, 2);
        row->Add(col, 0, wxALIGN_CENTRE | wxALL, 4);

        Lamp lamp;
        lamp.box   = box;
        lamp.name  = name;
        lamp.state = state;
        lamps_.push_back(lamp);
    }

    row->AddStretchSpacer(1);

    top->Add(row, 1, wxEXPAND | wxALL, 4);
    SetSizer(top);
}

void StatusDashboard::RefreshStatus(const Pipeline& p) {
    auto nodes = p.nodes();
    for (size_t i = 0; i < lamps_.size() && i < nodes.size(); ++i) {
        wxColour color;
        const char* text = "";
        StatusVisual(nodes[i]->status(), color, text);
        lamps_[i].box->SetBackgroundColour(color);
        lamps_[i].box->Refresh();
        lamps_[i].state->SetLabelText(text);
    }
    Refresh();
}

} // namespace isp
