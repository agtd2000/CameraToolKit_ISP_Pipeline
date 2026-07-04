// main_frame.cpp - 主框架实现：菜单/工具栏/AUI 布局/事件路由。
#include "ui/main_frame.h"
#include "ui/status_dashboard.h"
#include "ui/node_list_panel.h"
#include "ui/node_property_panel.h"
#include "ui/image_view_panel.h"
#include "ui/histogram_panel.h"
#include "ui/pipeline_panel.h"
#include "ui/worker_thread.h"
#include "ui/node_run_dialog.h"
#include "../logo/resource.h"

#include <wx/menu.h>
#include <wx/toolbar.h>
#include <wx/artprov.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/log.h>
#include <wx/sizer.h>

#include "config/toml_io.h"
#include "utils/image_io.h"

#include <thread>
#include <mutex>
#include <filesystem>

namespace isp {

namespace {
// 菜单/工具栏命令 ID
enum {
    ID_OPEN_RAW = wxID_HIGHEST + 1,
    ID_OPEN_CONFIG,
    ID_SAVE_CONFIG,
    ID_RUN,
    ID_PRECHECK,
    ID_RELOAD,
    ID_TOGGLE_VIEW,
    ID_ABOUT
};
} // namespace

MainFrame::MainFrame()
    : wxFrame(nullptr, wxID_ANY, "ISP Pipeline Toolkit",
              wxDefaultPosition, wxSize(1472, 800)) {
    config_path_ = "config/pipeline_session.toml";

    wxIcon icon(wxICON(IDI_ICON1));
    if (icon.IsOk()) {
        SetIcon(icon);
    }

    if (std::filesystem::exists(config_path_)) {
        isp::CalibrationDataPack calib;
        isp::BitDepthConfig bd;
        auto result = isp::LoadFromTOML(config_path_, calib, bd, &session_);
        if (result.ok) {
            if (!session_.config_path.empty()) {
                config_path_ = session_.config_path;
            }
            session_.calib = calib;
            session_.bit_depth = bd;
            session_.reload_from_calib();
        }
    }

    pipeline_.build_default_chain();
    pipeline_.apply_session(session_);

    CreateMenus();
    CreateToolBar(wxTB_HORIZONTAL | wxTB_TEXT);
    CreateToolbar();
    CreateStatusBar(1);
    CreatePanes();
    BindEvents();

    RefreshAll();

    if (bit_depth_choice_) {
        int idx = 0;
        if (session_.bit_depth.effective_bits == 8)    idx = 0;
        else if (session_.bit_depth.effective_bits == 10) idx = 1;
        else if (session_.bit_depth.effective_bits == 12) idx = 2;
        else if (session_.bit_depth.effective_bits == 16) idx = 3;
        bit_depth_choice_->SetSelection(idx);
    }

    SetStatusText("Ready");
}

MainFrame::~MainFrame() {
    mgr_.UnInit();
}

void MainFrame::CreateMenus() {
    auto* mb = new wxMenuBar;

    auto* fileMenu = new wxMenu;
    fileMenu->Append(ID_OPEN_RAW,    "Open Raw...\tCtrl+O");
    fileMenu->Append(ID_OPEN_CONFIG, "Open Config...\tCtrl+L");
    fileMenu->Append(ID_SAVE_CONFIG, "Save Config\tCtrl+S");
    fileMenu->AppendSeparator();
    fileMenu->Append(wxID_EXIT, "Exit");
    mb->Append(fileMenu, "File");

    auto* pipeMenu = new wxMenu;
    pipeMenu->Append(ID_RUN,      "Run Pipeline\tF5");
    pipeMenu->Append(ID_PRECHECK, "Pre-check\tF6");
    pipeMenu->Append(ID_RELOAD,   "Reload Calibration\tF7");
    mb->Append(pipeMenu, "Pipeline");

    auto* viewMenu = new wxMenu;
    viewMenu->Append(ID_TOGGLE_VIEW, "Toggle Raw/Final\tCtrl+T");
    mb->Append(viewMenu, "View");

    auto* helpMenu = new wxMenu;
    helpMenu->Append(ID_ABOUT, "About...");
    mb->Append(helpMenu, "Help");

    SetMenuBar(mb);
}

void MainFrame::CreateToolbar() {
    auto* tb = GetToolBar();
    if (!tb) return;

    // 使用 wxBitmapBundle 获取高分辨率图标，支持 DPI 缩放，显示更精美
    const wxSize icon_size(24, 24);
    tb->SetToolBitmapSize(icon_size);

    tb->AddTool(ID_OPEN_RAW,    "Open Raw",    wxArtProvider::GetBitmapBundle(wxART_FILE_OPEN,    wxART_TOOLBAR));
    tb->AddTool(ID_OPEN_CONFIG, "Open Config", wxArtProvider::GetBitmapBundle(wxART_FOLDER_OPEN, wxART_TOOLBAR));
    tb->AddTool(ID_SAVE_CONFIG, "Save Config", wxArtProvider::GetBitmapBundle(wxART_FILE_SAVE,   wxART_TOOLBAR));
    tb->AddTool(ID_RUN,         "Run Pipeline",wxArtProvider::GetBitmapBundle(wxART_GO_FORWARD,  wxART_TOOLBAR));
    tb->AddTool(ID_PRECHECK,    "Config Pre-check", wxArtProvider::GetBitmapBundle(wxART_TICK_MARK,   wxART_TOOLBAR));
    tb->AddTool(ID_RELOAD,      "Reload Config",    wxArtProvider::GetBitmapBundle(wxART_REFRESH,     wxART_TOOLBAR));
    tb->AddTool(ID_TOGGLE_VIEW, "Toggle View", wxArtProvider::GetBitmapBundle(wxART_REPORT_VIEW, wxART_TOOLBAR));

    tb->AddSeparator();
    tb->AddControl(new wxStaticText(tb, wxID_ANY, "Bit Depth:"));
    bit_depth_choice_ = new wxChoice(tb, wxID_ANY);
    bit_depth_choice_->Append("8-bit");
    bit_depth_choice_->Append("10-bit");
    bit_depth_choice_->Append("12-bit");
    bit_depth_choice_->Append("16-bit");
    tb->AddControl(bit_depth_choice_);

    tb->Realize();
}

void MainFrame::CreatePanes() {
    dashboard_      = new StatusDashboard(this);
    node_list_      = new NodeListPanel(this);
    pipeline_panel_ = new PipelinePanel(this);
    image_view_     = pipeline_panel_->GetImageView();

    node_list_->SetPipeline(&pipeline_);

    auto* right_panel = new wxPanel(this);
    auto* right_sizer = new wxBoxSizer(wxVERTICAL);

    node_props_ = new NodePropertyPanel(right_panel);
    right_sizer->Add(node_props_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    right_sizer->AddSpacer(4);

    histogram_ = new HistogramPanel(right_panel);
    right_sizer->Add(histogram_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    right_panel->SetSizer(right_sizer);

    mgr_.SetManagedWindow(this);
    mgr_.AddPane(dashboard_,      wxAuiPaneInfo().Name("status").Caption("Status").Top()
                 .Layer(0).Row(0).MinSize(wxSize(-1, 90)));
    mgr_.AddPane(node_list_,      wxAuiPaneInfo().Name("nodes").Caption("Nodes").Left()
                 .Layer(1).MinSize(wxSize(200, -1)));
    mgr_.AddPane(right_panel,     wxAuiPaneInfo().Name("right").Caption("Properties").Right()
                 .Layer(1).MinSize(wxSize(280, -1)));
    mgr_.AddPane(pipeline_panel_, wxAuiPaneInfo().Name("view").Caption("Pipeline View").CenterPane());

    mgr_.Update();
}

void MainFrame::BindEvents() {
    // 菜单
    Bind(wxEVT_MENU, &MainFrame::OnOpenRaw,    this, ID_OPEN_RAW);
    Bind(wxEVT_MENU, &MainFrame::OnOpenConfig, this, ID_OPEN_CONFIG);
    Bind(wxEVT_MENU, &MainFrame::OnSaveConfig, this, ID_SAVE_CONFIG);
    Bind(wxEVT_MENU, &MainFrame::OnExit,       this, wxID_EXIT);
    Bind(wxEVT_MENU, &MainFrame::OnRun,        this, ID_RUN);
    Bind(wxEVT_MENU, &MainFrame::OnPrecheck,   this, ID_PRECHECK);
    Bind(wxEVT_MENU, &MainFrame::OnReload,     this, ID_RELOAD);
    Bind(wxEVT_MENU, &MainFrame::OnToggleView, this, ID_TOGGLE_VIEW);
    Bind(wxEVT_MENU, &MainFrame::OnAbout,      this, ID_ABOUT);

    // 工具栏
    Bind(wxEVT_TOOL, &MainFrame::OnOpenRaw,    this, ID_OPEN_RAW);
    Bind(wxEVT_TOOL, &MainFrame::OnOpenConfig, this, ID_OPEN_CONFIG);
    Bind(wxEVT_TOOL, &MainFrame::OnSaveConfig, this, ID_SAVE_CONFIG);
    Bind(wxEVT_TOOL, &MainFrame::OnRun,        this, ID_RUN);
    Bind(wxEVT_TOOL, &MainFrame::OnPrecheck,   this, ID_PRECHECK);
    Bind(wxEVT_TOOL, &MainFrame::OnReload,     this, ID_RELOAD);
    Bind(wxEVT_TOOL, &MainFrame::OnToggleView, this, ID_TOGGLE_VIEW);

    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::OnClose, this);

    if (bit_depth_choice_) {
        bit_depth_choice_->Bind(wxEVT_CHOICE, &MainFrame::OnBitDepthChange, this);
    }

    // 自定义事件
    Bind(ispEVT_PIPELINE_COMPLETED, &MainFrame::OnPipelineCompleted, this);
    Bind(ispEVT_NODE_SELECTED,      &MainFrame::OnNodeSelected,      this);
    Bind(ispEVT_NODE_CLICKED,       &MainFrame::OnNodeClicked,       this);
    Bind(ispEVT_PARAM_CHANGED,      &MainFrame::OnParamChanged,      this);
}

void MainFrame::RefreshAll() {
    dashboard_->RefreshStatus(pipeline_);
    node_list_->RefreshList();
    pipeline_panel_->RefreshFlow(pipeline_);
    image_view_->SetBitDepth(session_.bit_depth);
    histogram_->SetBitDepth(session_.bit_depth);
}

void MainFrame::SetRunning(bool running) {
    running_ = running;
    GetToolBar()->EnableTool(ID_RUN, !running);
}

void MainFrame::OnOpenRaw(wxCommandEvent&) {
    std::string default_dir = session_.raw_image_path;
    if (!default_dir.empty()) {
        size_t last_slash = default_dir.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = default_dir.substr(0, last_slash);
        }
    }
    wxFileDialog dlg(this, "Open Raw Image", default_dir, "",
                     "Image files (*.png;*.tif;*.tiff;*.bmp)|*.png;*.tif;*.tiff;*.bmp|All files (*.*)|*.*",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    raw_path_ = dlg.GetPath().ToStdString();
    session_.raw_image_path = raw_path_;

    isp::BitDepthConfig bd;
    cv::Mat img = isp::load_image(raw_path_, bd);
    if (img.empty()) {
        wxLogError(wxString("Failed to load image: ") + raw_path_.c_str());
        return;
    }
    raw_input_ = img;
    session_.bit_depth = bd;
    image_view_->SetBitDepth(bd);
    image_view_->SetImage(img, true);
    image_view_->SetViewMode(0);
    histogram_->SetBitDepth(bd);
    histogram_->SetImage(img);
    if (bit_depth_choice_) {
        int bits = bd.effective_bits;
        int sel = 2;
        if (bits == 8) sel = 0;
        else if (bits == 10) sel = 1;
        else if (bits == 12) sel = 2;
        else if (bits == 16) sel = 3;
        bit_depth_choice_->SetSelection(sel);
    }

    wxString msg;
    msg << "Loaded raw: " << raw_path_.c_str()
        << " (" << img.cols << "x" << img.rows
        << ", " << bd.effective_bits << "-bit)";
    SetStatusText(msg);
}

void MainFrame::OnOpenConfig(wxCommandEvent&) {
    std::string default_dir = "";
    std::string default_filename = "";
    if (!session_.config_path.empty()) {
        size_t last_slash = session_.config_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = session_.config_path.substr(0, last_slash);
            default_filename = session_.config_path.substr(last_slash + 1);
        } else {
            default_filename = session_.config_path;
        }
    } else if (!config_path_.empty()) {
        size_t last_slash = config_path_.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = config_path_.substr(0, last_slash);
            default_filename = config_path_.substr(last_slash + 1);
        } else {
            default_filename = config_path_;
        }
    }
    wxFileDialog dlg(this, "Open Config", default_dir, default_filename,
                     "TOML files (*.toml)|*.toml|All files (*.*)|*.*",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    config_path_ = dlg.GetPath().ToStdString();
    session_.config_path = config_path_;

    isp::CalibrationDataPack calib;
    isp::BitDepthConfig bd;
    isp::TomlLoadResult res = isp::LoadFromTOML(config_path_, calib, bd, &session_);
    if (!res.ok) {
        wxMessageBox(wxString("Config load failed:\n") + res.error.c_str(),
                     "Error", wxICON_ERROR);
        return;
    }
    session_.calib = calib;
    session_.bit_depth = bd;
    pipeline_.apply_session(session_);
    if (bit_depth_choice_) {
        int bits = bd.effective_bits;
        int sel = 2;
        if (bits == 8) sel = 0;
        else if (bits == 10) sel = 1;
        else if (bits == 12) sel = 2;
        else if (bits == 16) sel = 3;
        bit_depth_choice_->SetSelection(sel);
    }
    RefreshAll();
    SetStatusText(wxString("Config loaded: ") + config_path_.c_str());
}

void MainFrame::OnSaveConfig(wxCommandEvent&) {
    if (config_path_.empty()) {
        wxFileDialog dlg(this, "Save Config", "", "pipeline_session.toml",
                         "TOML files (*.toml)|*.toml", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dlg.ShowModal() == wxID_CANCEL) return;
        config_path_ = dlg.GetPath().ToStdString();
    }
    if (isp::SaveToTOML(config_path_, session_.calib, session_.bit_depth, &session_)) {
        SetStatusText(wxString("Config saved: ") + config_path_.c_str());
    } else {
        wxLogError(wxString("Failed to save config: ") + config_path_.c_str());
    }
}

void MainFrame::OnExit(wxCommandEvent&) {
    Close();
}

void MainFrame::OnRun(wxCommandEvent&) {
    if (running_) return;
    if (raw_input_.empty()) {
        wxMessageBox("Please open a raw image first.", "No Input", wxICON_INFORMATION);
        return;
    }
    // 防呆：先 preflight，blockers 拦截
    auto pf = pipeline_.preflight();
    if (!pf.ok) {
        wxString msg = "Pipeline pre-flight failed:\n\n";
        for (const auto& b : pf.blockers) {
            msg += wxString("- ") + b.c_str() + "\n";
        }
        wxMessageBox(msg, "Pre-flight Blocker", wxICON_ERROR);
        return;
    }

    SetRunning(true);
    SetStatusText("Running pipeline...");

    isp::NodeContext ctx;
    ctx.bit_depth = session_.bit_depth;
    ctx.exposure_us = session_.exposure_us.load();
    ctx.pool = &pool_;
    ctx.debug_enabled = false;

    // 拷贝输入，避免运行期间被替换
    cv::Mat input_copy = raw_input_.clone();
    isp::WorkerThread::RunPipeline(pipeline_, input_copy, ctx, this);
}

void MainFrame::OnPrecheck(wxCommandEvent&) {
    auto pf = pipeline_.preflight();
    wxString msg;
    if (pf.ok) {
        msg = "Pre-flight OK.\n";
    } else {
        msg = "Pre-flight BLOCKED:\n\n";
        for (const auto& b : pf.blockers) {
            msg += wxString("- ") + b.c_str() + "\n";
        }
    }
    if (!pf.warnings.empty()) {
        msg += "\nWarnings:\n";
        for (const auto& w : pf.warnings) {
            msg += wxString("- ") + w.c_str() + "\n";
        }
    }
    wxMessageBox(msg, "Pre-flight Report", pf.ok ? wxICON_INFORMATION : wxICON_WARNING);
}

void MainFrame::OnReload(wxCommandEvent&) {
    if (config_path_.empty()) {
        wxMessageBox("No config path set. Open a config first.", "Reload", wxICON_INFORMATION);
        return;
    }
    isp::CalibrationDataPack calib;
    isp::BitDepthConfig bd;
    isp::TomlLoadResult res = isp::LoadFromTOML(config_path_, calib, bd, &session_);
    if (!res.ok) {
        wxMessageBox(wxString("Reload failed:\n") + res.error.c_str(),
                     "Error", wxICON_ERROR);
        return;
    }
    session_.calib = calib;
    session_.bit_depth = bd;
    session_.reload_from_calib();
    pipeline_.apply_session(session_);
    RefreshAll();
    SetStatusText("Calibration reloaded.");
}

void MainFrame::OnToggleView(wxCommandEvent&) {
    int mode = image_view_->GetViewMode();
    image_view_->SetViewMode(mode == 0 ? 1 : 0);
}

void MainFrame::OnAbout(wxCommandEvent&) {
    wxMessageBox("ISP Pipeline Toolkit\nwxWidgets UI\nNodes N0..N8",
                 "About", wxOK | wxICON_INFORMATION);
}

void MainFrame::OnPipelineCompleted(wxThreadEvent& e) {
    SetRunning(false);
    auto r = e.GetPayload<isp::PipelineRunResult>();
    if (r.stats.success) {
        final_output_ = r.output;
        image_view_->SetImage(r.output, false);
        image_view_->SetViewMode(1);
        histogram_->SetImage(r.output);
        pipeline_panel_->UpdateStats(r.stats);
        wxString msg;
        msg << "Pipeline done: " << r.stats.total_ms << " ms";
        SetStatusText(msg);
    } else {
        wxMessageBox(wxString("Pipeline failed:\n") + r.stats.last_error.c_str(),
                     "Run Failed", wxICON_ERROR);
        wxLogError(wxString("Pipeline failed: ") + r.stats.last_error.c_str());
    }
    RefreshAll();
}

void MainFrame::OnNodeSelected(wxCommandEvent& e) {
    int idx = e.GetInt();
    if (idx < 0 || idx >= 9) return;
    NodeId id = static_cast<NodeId>(idx);
    auto node = pipeline_.node(id);
    if (node) {
        node_props_->ShowNode(node, session_);
    }
}

void MainFrame::OnParamChanged(wxCommandEvent&) {
    dashboard_->RefreshStatus(pipeline_);
    SaveConfigAsync();
}

void MainFrame::OnNodeClicked(wxCommandEvent& e) {
    int idx = e.GetInt();
    if (idx < 0 || idx >= 9) return;
    NodeId id = static_cast<NodeId>(idx);
    auto node = pipeline_.node(id);
    if (!node) return;

    NodeRunDialog dlg(this, node, raw_input_, session_);
    int result = dlg.ShowModal();
    if (result == wxID_OK) {
        pipeline_.apply_session(session_);
        SaveConfigAsync();
        RefreshAll();
    }
}

void MainFrame::SaveConfigAsync() {
    if (config_path_.empty()) return;
    isp::SaveToTOML(config_path_, session_.calib, session_.bit_depth, &session_);
}

void MainFrame::OnClose(wxCloseEvent& e) {
    if (!config_path_.empty()) {
        isp::SaveToTOML(config_path_, session_.calib, session_.bit_depth, &session_);
    }
    e.Skip();
}

void MainFrame::OnBitDepthChange(wxCommandEvent& e) {
    int sel = bit_depth_choice_->GetSelection();
    if (sel < 0 || sel >= 4) return;
    int bits[] = {8, 10, 12, 16};
    int effective_bits = bits[sel];
    session_.bit_depth = isp::make_bit_depth(effective_bits);
    image_view_->SetBitDepth(session_.bit_depth);
    histogram_->SetBitDepth(session_.bit_depth);
    pipeline_.apply_session(session_);
    if (!raw_input_.empty()) {
        histogram_->SetImage(raw_input_);
    }
    SaveConfigAsync();
}

} // namespace isp
