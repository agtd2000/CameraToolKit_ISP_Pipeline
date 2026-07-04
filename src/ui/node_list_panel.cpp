// node_list_panel.cpp - 左侧节点列表实现。
#include "ui/node_list_panel.h"
#include <wx/sizer.h>

wxDEFINE_EVENT(ispEVT_NODE_SELECTED, wxCommandEvent);

namespace isp {

namespace {
const char* NodeShortLabel(int i) {
    static const char* k[] = {
        "N0 OB", "N1 DPC", "N2 LSC", "N3 DN", "N4 DM",
        "N5 WB", "N6 CCM", "N7 TM", "N8 Gamma"
    };
    return k[i];
}
const char* StatusText(NodeStatus s) {
    switch (s) {
        case NodeStatus::LoadedEnabled: return "OK";
        case NodeStatus::DataMissing:   return "MISS";
        case NodeStatus::Bypassed:      return "BYP";
        default:                        return "?";
    }
}
} // namespace

NodeListPanel::NodeListPanel(wxWindow* parent) : wxPanel(parent) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    auto* title = new wxStaticText(this, wxID_ANY, "Pipeline Nodes");
    title->SetFont(wxFont(10, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    sizer->Add(title, 0, wxALL | wxALIGN_LEFT, 6);

    for (int i = 0; i < 9; ++i) {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* cb = new wxCheckBox(this, wxID_HIGHEST + i, NodeShortLabel(i));
        cb->SetValue(true);
        auto* st = new wxStaticText(this, wxID_ANY, "OK", wxDefaultPosition, wxSize(50, -1));
        row->Add(cb, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 2);
        row->Add(st, 0, wxALL | wxALIGN_CENTRE_VERTICAL, 2);
        sizer->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
        checks_.push_back(cb);
        states_.push_back(st);

        cb->Bind(wxEVT_CHECKBOX, &NodeListPanel::OnCheck, this);
    }

    sizer->AddStretchSpacer(1);
    SetSizer(sizer);
}

void NodeListPanel::SetPipeline(Pipeline* p) {
    pipeline_ = p;
    RefreshList();
}

void NodeListPanel::RefreshList() {
    if (!pipeline_) return;
    auto nodes = pipeline_->nodes();
    // SetValue 程序化设置不会触发 wxEVT_CHECKBOX，无需解绑
    for (size_t i = 0; i < checks_.size() && i < nodes.size(); ++i) {
        checks_[i]->SetValue(nodes[i]->enabled());
        checks_[i]->SetLabel(NodeShortLabel(static_cast<int>(i)));
        states_[i]->SetLabelText(StatusText(nodes[i]->status()));
    }
}

void NodeListPanel::OnCheck(wxCommandEvent& e) {
    int idx = e.GetId() - wxID_HIGHEST;
    if (idx < 0 || idx >= 9) { e.Skip(); return; }
    bool en = checks_[idx]->IsChecked();
    NodeId id = static_cast<NodeId>(idx);
    if (pipeline_) {
        pipeline_->set_node_enabled(id, en);
    }
    selected_ = id;
    // 通知主框架选中节点变更
    wxCommandEvent evt(ispEVT_NODE_SELECTED);
    evt.SetInt(idx);
    evt.SetEventObject(this);
    wxPostEvent(GetParent(), evt);
}

} // namespace isp
