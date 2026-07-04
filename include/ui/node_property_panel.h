// node_property_panel.h - 右侧节点属性面板。
//
// 显示选中节点的参数（用 wxSpinCtrlDouble / wxChoice / wxCheckBox），
// 以及参数来源标签：[SCM] / [ColorChar] / [QuickCalib] / [Manual-Override] /
// [Default]。用户修改参数时：
//   1. 调用节点 setter 更新值
//   2. session.mark_override(key, val) 标记手动覆盖
//   3. 节点 + session 的 param_source 置为 ManualOverride
//   4. 标签变 [Manual-Override] 并高亮黄色背景
//   5. 发 ispEVT_PARAM_CHANGED 通知主框架异步保存 TOML
#pragma once

#include <wx/wx.h>
#include <wx/spinctrl.h>
#include <memory>
#include "core/image_node.h"
#include "config/session_config.h"

// 参数变更事件（用户编辑了某个节点参数）。
wxDECLARE_EVENT(ispEVT_PARAM_CHANGED, wxCommandEvent);

namespace isp {

class NodePropertyPanel : public wxPanel {
public:
    explicit NodePropertyPanel(wxWindow* parent);

    // 显示某节点参数；session 用于写入 override 与 param_source。
    void ShowNode(std::shared_ptr<ImageNode> node, SessionConfig& session);
    void Clear();

private:
    // 按当前节点类型重建参数控件
    void Rebuild();
    // 设置来源标签文字与颜色
    void SetSourceTag(ParamSource s);
    // 标记某个 key 已被手动覆盖，更新标签与高亮
    void MarkOverride(const std::string& key, const std::string& val_repr);

    std::shared_ptr<ImageNode> node_;
    SessionConfig*             session_ = nullptr;

    wxStaticText*     title_     = nullptr;  // 节点名标题
    wxStaticText*     source_lbl_= nullptr;  // 来源标签文字
    wxPanel*          tag_panel_ = nullptr;  // 标签容器，用于背景变色
    wxScrolledWindow* scroll_    = nullptr;  // 参数区可滚动
    wxFlexGridSizer*  params_    = nullptr;  // 参数网格布局
};

} // namespace isp
