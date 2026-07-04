// node_list_panel.h - 左侧节点列表面板 N0..N8。
//
// 每节点一行：一个 wxCheckBox 控制 enable（标签含节点名 + 状态）。
// 点击复选框即选中该节点并切换 enable，同时发出 ispEVT_NODE_SELECTED 事件
// 通知主框架刷新右侧属性面板。
#pragma once

#include <wx/wx.h>
#include <vector>
#include "core/pipeline.h"
#include "core/image_node.h"

// 节点选中事件：通过 GetInt() 携带 NodeId 的整数值。
wxDECLARE_EVENT(ispEVT_NODE_SELECTED, wxCommandEvent);

namespace isp {

class NodeListPanel : public wxPanel {
public:
    explicit NodeListPanel(wxWindow* parent);

    void SetPipeline(Pipeline* p);
    void RefreshList();
    NodeId GetSelected() const { return selected_; }

private:
    void OnCheck(wxCommandEvent& e);

    Pipeline* pipeline_ = nullptr;
    std::vector<wxCheckBox*>   checks_;  // 9 个 enable 复选框
    std::vector<wxStaticText*> states_;  // 9 个状态文字
    NodeId selected_ = NodeId::N0_OB;
};

} // namespace isp
