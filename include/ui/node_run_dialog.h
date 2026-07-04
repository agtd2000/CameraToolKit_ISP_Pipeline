#pragma once

#include <wx/wx.h>
#include "core/pipeline.h"
#include "core/image_node.h"
#include "config/session_config.h"
#include "calib/scm_calib.h"
#include "calib/dpc_calib.h"
#include "calib/lsc_calib.h"

namespace isp {

class NodeRunDialog : public wxDialog {
public:
    NodeRunDialog(wxWindow* parent, const std::shared_ptr<ImageNode>& node,
                  const cv::Mat& input_image, SessionConfig& session);

    cv::Mat GetOutput() const { return output_; }
    const PipelineStats& GetStats() const { return stats_; }

private:
    void BuildOBUI(wxSizer* main_sizer);
    void BuildDPCUI(wxSizer* main_sizer);
    void BuildLSCUI(wxSizer* main_sizer);
    void BuildWBUI(wxSizer* main_sizer);
    void BuildCCMUI(wxSizer* main_sizer);
    void BuildProcessingUI(wxSizer* main_sizer);
    void BuildDenoiseUI(wxSizer* main_sizer);
    void BuildToneMappingUI(wxSizer* main_sizer);
    void BuildGammaUI(wxSizer* main_sizer);
    
    void OnSelectOBRoot(wxCommandEvent&);
    void OnSelectDPCRoot(wxCommandEvent&);
    void OnSelectLSCRoot(wxCommandEvent&);
    void OnSelectWBImage(wxCommandEvent&);
    void OnSelectCCMImage(wxCommandEvent&);
    void OnSelectDenoiseFile(wxCommandEvent&);
    void OnSelectToneMappingFile(wxCommandEvent&);
    void OnSelectGammaFile(wxCommandEvent&);
    
    void OnRunOB(wxCommandEvent&);
    void OnRunDPC(wxCommandEvent&);
    void OnRunLSC(wxCommandEvent&);
    void OnRunWB(wxCommandEvent&);
    void OnRunCCM(wxCommandEvent&);
    void OnRunProcessing(wxCommandEvent&);
    void OnRunDenoise(wxCommandEvent&);
    void OnRunToneMapping(wxCommandEvent&);
    void OnRunGamma(wxCommandEvent&);
    
    void OnSave(wxCommandEvent&);
    void OnClose(wxCommandEvent&);

    void UpdatePreview(const cv::Mat& img, wxStaticBitmap* bmp, wxStaticText* stats);
    wxBitmap MatToBitmap(const cv::Mat& img);

    std::shared_ptr<ImageNode> node_;
    cv::Mat input_;
    cv::Mat output_;
    PipelineStats stats_;
    SessionConfig& session_;

    wxStaticBitmap* input_bmp_ = nullptr;
    wxStaticBitmap* output_bmp_ = nullptr;
    wxStaticText* input_stats_ = nullptr;
    wxStaticText* output_stats_ = nullptr;
    wxStaticText* run_time_ = nullptr;
    wxButton* run_btn_ = nullptr;
    wxButton* save_btn_ = nullptr;

    wxTextCtrl* root_dir_ctrl_ = nullptr;
    wxListBox* group_list_ = nullptr;
    wxStaticText* results_text_ = nullptr;
    std::vector<calib::ExposureGroup> exposure_groups_;

    wxTextCtrl* dpc_dir_ctrl_ = nullptr;
    wxTextCtrl* lsc_dir_ctrl_ = nullptr;
    wxTextCtrl* wb_file_ctrl_ = nullptr;
    wxTextCtrl* ccm_file_ctrl_ = nullptr;
    wxStaticText* wb_preview_text_ = nullptr;
    wxStaticText* ccm_preview_text_ = nullptr;

    wxTextCtrl* wb_r_input_ = nullptr;
    wxTextCtrl* wb_g_input_ = nullptr;
    wxTextCtrl* wb_b_input_ = nullptr;

    wxTextCtrl* denoise_file_ctrl_ = nullptr;
    wxTextCtrl* tone_mapping_file_ctrl_ = nullptr;
    wxTextCtrl* gamma_file_ctrl_ = nullptr;

    calib::SCMCalibReport scm_report_;
    calib::DPCCalibReport dpc_report_;
    calib::LSCCalibReport lsc_report_;
};

} // namespace isp
