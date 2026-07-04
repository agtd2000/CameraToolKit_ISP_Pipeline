// pipeline_panel.h - 中间面板：节点流程图 + 图像查看器。
//
// 顶部是一个自定义绘制的节点流程图（N0 -> N1 -> ... -> N8），
// 显示每节点是否启用及最近一次运行的耗时；下方是 ImageViewPanel。
// 作为 wxAuiManager 的 Center pane。
#pragma once

#include <wx/wx.h>
#include "core/pipeline.h"
#include "core/image_node.h"

namespace isp {

class ImageViewPanel;

wxDECLARE_EVENT(ispEVT_NODE_CLICKED, wxCommandEvent);

class PipelinePanel : public wxPanel {
public:
    explicit PipelinePanel(wxWindow* parent);

    ImageViewPanel* GetImageView() const { return image_view_; }

    void UpdateStats(const PipelineStats& stats);
    void RefreshFlow(const Pipeline& p);

private:
    void OnPaintFlow(wxPaintEvent& e);
    void OnNodeClick(wxMouseEvent& e);

    ImageViewPanel* image_view_ = nullptr;
    wxPanel*        flow_panel_ = nullptr;
    PipelineStats   last_stats_;
    NodeStatus      node_status_[9] = {NodeStatus::LoadedEnabled, NodeStatus::LoadedEnabled, NodeStatus::LoadedEnabled,
                                       NodeStatus::LoadedEnabled, NodeStatus::LoadedEnabled, NodeStatus::LoadedEnabled,
                                       NodeStatus::LoadedEnabled, NodeStatus::LoadedEnabled, NodeStatus::LoadedEnabled};
    wxRect          node_rects_[9];
};

} // namespace isp
