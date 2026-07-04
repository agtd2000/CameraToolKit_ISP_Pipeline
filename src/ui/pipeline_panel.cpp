// pipeline_panel.cpp - 中间面板（节点流程图 + 图像查看器）实现。
#include "ui/pipeline_panel.h"
#include "ui/image_view_panel.h"
#include <wx/sizer.h>
#include <wx/dcbuffer.h>

namespace isp {

wxDEFINE_EVENT(ispEVT_NODE_CLICKED, wxCommandEvent);

namespace {
const char* NodeShort(int i) {
    static const char* k[] = {"OB","DPC","LSC","DN","DM","WB","CCM","TM","Gamma"};
    return k[i];
}
} // namespace

PipelinePanel::PipelinePanel(wxWindow* parent) : wxPanel(parent) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    flow_panel_ = new wxPanel(this, wxID_ANY);
    flow_panel_->SetBackgroundStyle(wxBG_STYLE_PAINT);
    flow_panel_->SetBackgroundColour(wxColour(245, 245, 250));
    flow_panel_->SetMinSize(wxSize(400, 90));
    flow_panel_->Bind(wxEVT_PAINT, &PipelinePanel::OnPaintFlow, this);
    flow_panel_->Bind(wxEVT_LEFT_DOWN, &PipelinePanel::OnNodeClick, this);
    sizer->Add(flow_panel_, 0, wxEXPAND);

    image_view_ = new ImageViewPanel(this);
    sizer->Add(image_view_, 1, wxEXPAND);

    SetSizer(sizer);
}

void PipelinePanel::UpdateStats(const PipelineStats& stats) {
    last_stats_ = stats;
    flow_panel_->Refresh();
}

void PipelinePanel::RefreshFlow(const Pipeline& p) {
    auto nodes = p.nodes();
    for (size_t i = 0; i < nodes.size() && i < 9; ++i) {
        node_status_[i] = nodes[i]->status();
    }
    flow_panel_->Refresh();
}

void PipelinePanel::OnPaintFlow(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(flow_panel_);
    dc.SetBackground(wxBrush(wxColour(245, 245, 250)));
    dc.Clear();

    wxSize sz = flow_panel_->GetClientSize();
    const int n = 9;
    int margin = 10;
    int total_w = sz.GetWidth() - 2 * margin;
    int box_w = (total_w - (n - 1) * 8) / n;
    if (box_w < 30) box_w = 30;
    int box_h = 56;
    int y = (sz.GetHeight() - box_h) / 2;
    if (y < 4) y = 4;

    double max_ms = 0.0;
    for (const auto& nr : last_stats_.per_node) {
        if (nr.elapsed_ms > max_ms) max_ms = nr.elapsed_ms;
    }

    dc.SetFont(wxFont(8, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));

    for (int i = 0; i < n; ++i) {
        int x = margin + i * (box_w + 8);
        NodeStatus status = node_status_[i];

        node_rects_[i] = wxRect(x, y, box_w, box_h);

        dc.SetPen(*wxBLACK_PEN);
        wxColour bg_color;
        wxColour text_color;
        const char* status_text = "";
        switch (status) {
            case NodeStatus::LoadedEnabled:
                bg_color = wxColour(220, 240, 220);
                text_color = *wxBLACK;
                status_text = "OK";
                break;
            case NodeStatus::DataMissing:
                bg_color = wxColour(255, 220, 220);
                text_color = wxColour(200, 50, 50);
                status_text = "MISS";
                break;
            case NodeStatus::Bypassed:
                bg_color = wxColour(220, 220, 220);
                text_color = wxColour(150, 150, 150);
                status_text = "BYP";
                break;
            default:
                bg_color = wxColour(220, 220, 220);
                text_color = *wxBLACK;
                status_text = "?";
                break;
        }
        dc.SetBrush(wxBrush(bg_color));
        dc.DrawRectangle(x, y, box_w, box_h);

        wxString label;
        label << "N" << i << " " << NodeShort(i);
        dc.SetTextForeground(text_color);
        dc.DrawText(label, x + 3, y + 3);

        dc.DrawText(status_text, x + 3, y + 18);

        if (status == NodeStatus::LoadedEnabled && i < static_cast<int>(last_stats_.per_node.size())) {
            double ms = last_stats_.per_node[i].elapsed_ms;
            dc.DrawText(wxString::Format("%.2f ms", ms), x + 3, y + 32);
            int bar_max = box_h - 48;
            int bar_h = (max_ms > 0) ? static_cast<int>(ms / max_ms * bar_max) : 0;
            if (bar_h < 1 && ms > 0) bar_h = 1;
            dc.SetBrush(wxBrush(wxColour(80, 140, 220)));
            dc.DrawRectangle(x + 3, y + box_h - bar_h - 3, box_w - 6, bar_h);
        }

        if (i < n - 1) {
            int ax = x + box_w;
            int ay = y + box_h / 2;
            dc.SetPen(*wxBLACK_PEN);
            dc.DrawLine(ax, ay, ax + 8, ay);
            dc.DrawLine(ax + 8, ay, ax + 4, ay - 3);
            dc.DrawLine(ax + 8, ay, ax + 4, ay + 3);
        }
    }
}

void PipelinePanel::OnNodeClick(wxMouseEvent& e) {
    wxPoint pt = e.GetPosition();
    for (int i = 0; i < 9; ++i) {
        if (node_rects_[i].Contains(pt)) {
            wxCommandEvent evt(ispEVT_NODE_CLICKED);
            evt.SetInt(i);
            evt.SetEventObject(this);
            wxPostEvent(GetParent(), evt);
            return;
        }
    }
}

} // namespace isp
