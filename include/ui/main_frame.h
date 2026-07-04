// main_frame.h - 顶层应用框架，使用 wxAuiManager 管理所有面板布局。
//
// 布局：
//   顶部  StatusDashboard   (Top)
//   左侧  NodeListPanel     (Left)
//   右侧  NodePropertyPanel (Right)
//   中间  PipelinePanel     (Center)  含节点流程图 + ImageViewPanel
//   底部  HistogramPanel    (Bottom)
//
// MainFrame 持有 Pipeline / SessionConfig / ImageBufferPool 三个核心对象，
// 负责菜单/工具栏/AUI 布局以及所有跨面板事件路由。
#pragma once

#include <wx/wx.h>
#include <wx/aui/aui.h>
#include <opencv2/core.hpp>

#include "core/pipeline.h"
#include "config/session_config.h"
#include "core/image_buffer_pool.h"

namespace isp {

class StatusDashboard;
class NodeListPanel;
class NodePropertyPanel;
class ImageViewPanel;
class HistogramPanel;
class PipelinePanel;

// 主框架。所有事件路由都在这里完成。
class MainFrame : public wxFrame {
public:
    MainFrame();
    ~MainFrame() override;

    // 暴露核心对象给子面板使用
    Pipeline&        pipeline() { return pipeline_; }
    SessionConfig&   session()  { return session_; }
    ImageBufferPool& pool()     { return pool_; }

    // 子面板访问器
    StatusDashboard*    dashboard()     { return dashboard_; }
    NodeListPanel*      node_list()     { return node_list_; }
    NodePropertyPanel*  node_props()    { return node_props_; }
    PipelinePanel*      pipeline_panel(){ return pipeline_panel_; }
    ImageViewPanel*     image_view()    { return image_view_; }
    HistogramPanel*     histogram()     { return histogram_; }

private:
    // 构建 UI 各部分
    void CreateMenus();
    void CreateToolbar();
    void CreatePanes();
    void BindEvents();

    // 刷新所有面板
    void RefreshAll();
    void SetRunning(bool running);

    // 菜单/工具栏命令
    void OnOpenRaw(wxCommandEvent& e);
    void OnOpenConfig(wxCommandEvent& e);
    void OnSaveConfig(wxCommandEvent& e);
    void OnExit(wxCommandEvent& e);
    void OnRun(wxCommandEvent& e);
    void OnPrecheck(wxCommandEvent& e);
    void OnReload(wxCommandEvent& e);
    void OnToggleView(wxCommandEvent& e);
    void OnAbout(wxCommandEvent& e);
    void OnBitDepthChange(wxCommandEvent& e);

    // 自定义事件
    void OnPipelineCompleted(wxThreadEvent& e);
    void OnNodeSelected(wxCommandEvent& e);
    void OnNodeClicked(wxCommandEvent& e);
    void OnParamChanged(wxCommandEvent& e);

    void OnClose(wxCloseEvent& e);

    // 异步保存 TOML（在后台线程执行）
    void SaveConfigAsync();

    wxAuiManager mgr_;

    Pipeline        pipeline_;
    SessionConfig   session_;
    ImageBufferPool pool_;

    StatusDashboard*   dashboard_      = nullptr;
    NodeListPanel*     node_list_      = nullptr;
    NodePropertyPanel* node_props_     = nullptr;
    PipelinePanel*     pipeline_panel_ = nullptr;
    ImageViewPanel*    image_view_     = nullptr;
    HistogramPanel*    histogram_      = nullptr;

    cv::Mat     raw_input_;
    cv::Mat     final_output_;
    std::string config_path_;     // 当前 TOML 配置路径
    std::string raw_path_;        // 当前 raw 图像路径
    bool        running_ = false; // 流水线是否正在运行
    wxChoice*   bit_depth_choice_ = nullptr;
};

} // namespace isp
