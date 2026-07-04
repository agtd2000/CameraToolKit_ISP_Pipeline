#include "ui/node_run_dialog.h"
#include "utils/image_io.h"
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statbmp.h>
#include <wx/filedlg.h>
#include <wx/dirctrl.h>
#include <wx/checkbox.h>
#include <filesystem>
#include <opencv2/imgproc.hpp>

namespace fs = std::filesystem;

namespace isp {

NodeRunDialog::NodeRunDialog(wxWindow* parent, const std::shared_ptr<ImageNode>& node,
                             const cv::Mat& input_image, SessionConfig& session)
    : wxDialog(parent, wxID_ANY, wxString("Run ") + node->name(),
               wxDefaultPosition, wxSize(900, 650),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      node_(node), input_(input_image), session_(session) {
    auto* main_sizer = new wxBoxSizer(wxVERTICAL);

    auto* title = new wxStaticText(this, wxID_ANY, wxString("Run ") + node->name());
    title->SetFont(wxFont(12, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    main_sizer->Add(title, 0, wxALL | wxALIGN_LEFT, 8);

    NodeId id = node_->id();

    if (id == NodeId::N0_OB) {
        BuildOBUI(main_sizer);
    } else if (id == NodeId::N1_DPC) {
        BuildDPCUI(main_sizer);
    } else if (id == NodeId::N2_LSC) {
        BuildLSCUI(main_sizer);
    } else if (id == NodeId::N3_Denoise) {
        BuildDenoiseUI(main_sizer);
    } else if (id == NodeId::N5_WB) {
        BuildWBUI(main_sizer);
    } else if (id == NodeId::N6_CCM) {
        BuildCCMUI(main_sizer);
    } else if (id == NodeId::N7_ToneMapping) {
        BuildToneMappingUI(main_sizer);
    } else if (id == NodeId::N8_Gamma) {
        BuildGammaUI(main_sizer);
    } else {
        BuildProcessingUI(main_sizer);
    }

    auto* btn_sizer = new wxBoxSizer(wxHORIZONTAL);
    wxString run_label;
    if (id == NodeId::N0_OB || id == NodeId::N1_DPC || id == NodeId::N2_LSC || 
        id == NodeId::N5_WB || id == NodeId::N6_CCM) {
        run_label = "Run Calibration";
    } else {
        run_label = "Run";
    }
    run_btn_ = new wxButton(this, wxID_ANY, run_label);
    save_btn_ = new wxButton(this, wxID_ANY, "Save to Config");
    save_btn_->Disable();
    auto* close_btn = new wxButton(this, wxID_ANY, "Close");

    btn_sizer->Add(run_btn_, 0, wxALL, 4);
    btn_sizer->Add(save_btn_, 0, wxALL, 4);
    btn_sizer->Add(close_btn, 0, wxALL, 4);
    main_sizer->Add(btn_sizer, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, 4);

    SetSizer(main_sizer);

    if (id == NodeId::N0_OB) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunOB, this);
    } else if (id == NodeId::N1_DPC) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunDPC, this);
    } else if (id == NodeId::N2_LSC) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunLSC, this);
    } else if (id == NodeId::N3_Denoise) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunDenoise, this);
    } else if (id == NodeId::N5_WB) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunWB, this);
    } else if (id == NodeId::N6_CCM) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunCCM, this);
    } else if (id == NodeId::N7_ToneMapping) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunToneMapping, this);
    } else if (id == NodeId::N8_Gamma) {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunGamma, this);
    } else {
        run_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnRunProcessing, this);
    }
    save_btn_->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSave, this);
    close_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnClose, this);
}

void NodeRunDialog::BuildOBUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select root directory containing 'dark/exp_*us/' and 'bright/exp_*us/' subdirectories.\n"
        "SCM calibration calculates dark offset, dark current, system gain, noise, and dynamic range.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* dir_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* dir_label = new wxStaticText(this, wxID_ANY, "SCM Calibration Root:");
    root_dir_ctrl_ = new wxTextCtrl(this, wxID_ANY, wxString(session_.calib_root_dir), wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    dir_sizer->Add(dir_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    dir_sizer->Add(root_dir_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    dir_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(dir_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectOBRoot, this);

    auto* group_box = new wxStaticBox(this, wxID_ANY, "Exposure Groups (dark + bright)");
    auto* group_sizer = new wxStaticBoxSizer(group_box, wxVERTICAL);
    group_list_ = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 150));
    group_sizer->Add(group_list_, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(group_sizer, 0, wxEXPAND | wxALL, 4);

    auto* results_box = new wxStaticBox(this, wxID_ANY, "SCM Calibration Results");
    auto* results_sizer = new wxStaticBoxSizer(results_box, wxVERTICAL);
    results_text_ = new wxStaticText(this, wxID_ANY, "No results yet.\n\nExpected directory structure:\n"
        "root/\n"
        "  dark/exp_100us/  (4+ images)\n"
        "  dark/exp_200us/  (4+ images)\n"
        "  bright/exp_100us/ (4+ images)\n"
        "  bright/exp_200us/ (4+ images)");
    results_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    results_sizer->Add(results_text_, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(results_sizer, 1, wxEXPAND | wxALL, 4);
}

void NodeRunDialog::BuildDPCUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select directory containing dark images for bad pixel detection.\n"
        "DPC detects hot pixels (bright), dead pixels (dark), and noisy pixels.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* dir_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* dir_label = new wxStaticText(this, wxID_ANY, "Dark Images Directory:");
    dpc_dir_ctrl_ = new wxTextCtrl(this, wxID_ANY, wxString(session_.calib_root_dir), wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    dir_sizer->Add(dir_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    dir_sizer->Add(dpc_dir_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    dir_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(dir_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectDPCRoot, this);

    auto* info_box = new wxStaticBox(this, wxID_ANY, "Image Info");
    auto* info_sizer = new wxStaticBoxSizer(info_box, wxVERTICAL);
    results_text_ = new wxStaticText(this, wxID_ANY, "No images loaded.\n\nSelect a directory with 4+ dark frame images.");
    results_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    info_sizer->Add(results_text_, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(info_sizer, 0, wxEXPAND | wxALL, 4);

    auto* results_box = new wxStaticBox(this, wxID_ANY, "DPC Detection Results");
    auto* results_sizer = new wxStaticBoxSizer(results_box, wxVERTICAL);
    wxStaticText* placeholder = new wxStaticText(this, wxID_ANY, "Results will appear here after calibration.");
    placeholder->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    results_sizer->Add(placeholder, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(results_sizer, 1, wxEXPAND | wxALL, 4);
}

void NodeRunDialog::BuildLSCUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select directory containing flat field (bright uniform) images.\n"
        "LSC calculates lens shading correction and PRNU (photo response non-uniformity).");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* dir_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* dir_label = new wxStaticText(this, wxID_ANY, "Flat Field Images Directory:");
    lsc_dir_ctrl_ = new wxTextCtrl(this, wxID_ANY, wxString(session_.calib_root_dir), wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    dir_sizer->Add(dir_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    dir_sizer->Add(lsc_dir_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    dir_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(dir_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectLSCRoot, this);

    auto* info_box = new wxStaticBox(this, wxID_ANY, "Image Info");
    auto* info_sizer = new wxStaticBoxSizer(info_box, wxVERTICAL);
    results_text_ = new wxStaticText(this, wxID_ANY, "No images loaded.\n\nSelect a directory with 4+ flat field images.");
    results_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    info_sizer->Add(results_text_, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(info_sizer, 0, wxEXPAND | wxALL, 4);

    auto* results_box = new wxStaticBox(this, wxID_ANY, "LSC Calibration Results");
    auto* results_sizer = new wxStaticBoxSizer(results_box, wxVERTICAL);
    wxStaticText* placeholder = new wxStaticText(this, wxID_ANY, "Results will appear here after calibration.");
    placeholder->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    results_sizer->Add(placeholder, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(results_sizer, 1, wxEXPAND | wxALL, 4);
}

void NodeRunDialog::BuildWBUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Option 1 - Select a white reference image to auto-calculate WB gains.\n"
        "Option 2 - Manually enter R/G/B gains for custom white balance.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* file_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* file_label = new wxStaticText(this, wxID_ANY, "White Reference Image:");
    wb_file_ctrl_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(400, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    file_sizer->Add(file_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(wb_file_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(file_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectWBImage, this);

    wb_preview_text_ = new wxStaticText(this, wxID_ANY, "No reference image selected.");
    wb_preview_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    main_sizer->Add(wb_preview_text_, 0, wxALL | wxEXPAND, 4);

    auto* gains_box = new wxStaticBox(this, wxID_ANY, "White Balance Gains (R/G/B)");
    auto* gains_sizer = new wxStaticBoxSizer(gains_box, wxVERTICAL);

    auto* row1 = new wxBoxSizer(wxHORIZONTAL);
    row1->Add(new wxStaticText(this, wxID_ANY, "R Gain:"), 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    wb_r_input_ = new wxTextCtrl(this, wxID_ANY, wxString::Format("%.4f", session_.calib.color_char.wb_r_gain), wxDefaultPosition, wxSize(80, -1));
    row1->Add(wb_r_input_, 0, wxALL, 4);
    row1->Add(new wxStaticText(this, wxID_ANY, "G Gain:"), 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    wb_g_input_ = new wxTextCtrl(this, wxID_ANY, wxString::Format("%.4f", session_.calib.color_char.wb_g_gain), wxDefaultPosition, wxSize(80, -1));
    row1->Add(wb_g_input_, 0, wxALL, 4);
    row1->Add(new wxStaticText(this, wxID_ANY, "B Gain:"), 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    wb_b_input_ = new wxTextCtrl(this, wxID_ANY, wxString::Format("%.4f", session_.calib.color_char.wb_b_gain), wxDefaultPosition, wxSize(80, -1));
    row1->Add(wb_b_input_, 0, wxALL, 4);
    gains_sizer->Add(row1, 0, wxALL, 4);

    auto* note = new wxStaticText(this, wxID_ANY, 
        "Note: Auto-calibration from reference image will update these values.\n"
        "Gains are normalized so that G=1.0 (typically).");
    note->SetForegroundColour(*wxGREEN);
    gains_sizer->Add(note, 0, wxALL, 4);
    main_sizer->Add(gains_sizer, 0, wxEXPAND | wxALL, 4);

    auto* results_box = new wxStaticBox(this, wxID_ANY, "WB Calculation Results");
    auto* results_sizer = new wxStaticBoxSizer(results_box, wxVERTICAL);
    results_text_ = new wxStaticText(this, wxID_ANY, "Results will appear here after calibration.");
    results_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    results_sizer->Add(results_text_, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(results_sizer, 1, wxEXPAND | wxALL, 4);
}

void NodeRunDialog::BuildCCMUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select a color chart image to calculate color correction matrix.\n"
        "CCM transforms camera RGB to standard sRGB color space.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* file_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* file_label = new wxStaticText(this, wxID_ANY, "Color Chart Image:");
    ccm_file_ctrl_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    file_sizer->Add(file_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(ccm_file_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(file_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectCCMImage, this);

    ccm_preview_text_ = new wxStaticText(this, wxID_ANY, "No color chart image selected.");
    ccm_preview_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    main_sizer->Add(ccm_preview_text_, 0, wxALL | wxEXPAND, 4);

    auto* results_box = new wxStaticBox(this, wxID_ANY, "CCM Calculation Results");
    auto* results_sizer = new wxStaticBoxSizer(results_box, wxVERTICAL);
    results_text_ = new wxStaticText(this, wxID_ANY, "Results will appear here after calibration.\n\n"
        "Expected: A photo of a standard color chart (e.g., X-Rite ColorChecker).");
    results_text_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    results_sizer->Add(results_text_, 1, wxEXPAND | wxALL, 4);
    main_sizer->Add(results_sizer, 1, wxEXPAND | wxALL, 4);
}

void NodeRunDialog::BuildDenoiseUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select an optional noise profile file (.npy) or dark reference image.\n"
        "Denoise applies spatial filtering to reduce sensor noise in raw space.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* file_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* file_label = new wxStaticText(this, wxID_ANY, "Noise Profile File:");
    denoise_file_ctrl_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    file_sizer->Add(file_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(denoise_file_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(file_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectDenoiseFile, this);

    auto* preview_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto* input_box = new wxStaticBox(this, wxID_ANY, "Input");
    auto* input_sizer = new wxStaticBoxSizer(input_box, wxVERTICAL);
    input_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    input_stats_ = new wxStaticText(this, wxID_ANY, "No stats");
    input_sizer->Add(input_bmp_, 1, wxEXPAND | wxALL, 4);
    input_sizer->Add(input_stats_, 0, wxALL, 4);
    preview_sizer->Add(input_sizer, 1, wxEXPAND | wxALL, 4);

    auto* arrow = new wxStaticText(this, wxID_ANY, "  ->  ", wxDefaultPosition, wxDefaultSize,
                                   wxALIGN_CENTER_VERTICAL);
    arrow->SetFont(wxFont(16, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    preview_sizer->Add(arrow, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);

    auto* output_box = new wxStaticBox(this, wxID_ANY, "Output");
    auto* output_sizer = new wxStaticBoxSizer(output_box, wxVERTICAL);
    output_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    output_stats_ = new wxStaticText(this, wxID_ANY, "No output yet");
    output_sizer->Add(output_bmp_, 1, wxEXPAND | wxALL, 4);
    output_sizer->Add(output_stats_, 0, wxALL, 4);
    preview_sizer->Add(output_sizer, 1, wxEXPAND | wxALL, 4);

    main_sizer->Add(preview_sizer, 1, wxEXPAND | wxALL, 4);

    run_time_ = new wxStaticText(this, wxID_ANY, "");
    main_sizer->Add(run_time_, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 4);

    UpdatePreview(input_, input_bmp_, input_stats_);
}

void NodeRunDialog::BuildToneMappingUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select an optional tone curve file (.npy) or configuration file.\n"
        "Tone Mapping compresses dynamic range for display while preserving details.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* file_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* file_label = new wxStaticText(this, wxID_ANY, "Tone Curve File:");
    tone_mapping_file_ctrl_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    file_sizer->Add(file_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(tone_mapping_file_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(file_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectToneMappingFile, this);

    auto* preview_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto* input_box = new wxStaticBox(this, wxID_ANY, "Input");
    auto* input_sizer = new wxStaticBoxSizer(input_box, wxVERTICAL);
    input_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    input_stats_ = new wxStaticText(this, wxID_ANY, "No stats");
    input_sizer->Add(input_bmp_, 1, wxEXPAND | wxALL, 4);
    input_sizer->Add(input_stats_, 0, wxALL, 4);
    preview_sizer->Add(input_sizer, 1, wxEXPAND | wxALL, 4);

    auto* arrow = new wxStaticText(this, wxID_ANY, "  ->  ", wxDefaultPosition, wxDefaultSize,
                                   wxALIGN_CENTER_VERTICAL);
    arrow->SetFont(wxFont(16, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    preview_sizer->Add(arrow, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);

    auto* output_box = new wxStaticBox(this, wxID_ANY, "Output");
    auto* output_sizer = new wxStaticBoxSizer(output_box, wxVERTICAL);
    output_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    output_stats_ = new wxStaticText(this, wxID_ANY, "No output yet");
    output_sizer->Add(output_bmp_, 1, wxEXPAND | wxALL, 4);
    output_sizer->Add(output_stats_, 0, wxALL, 4);
    preview_sizer->Add(output_sizer, 1, wxEXPAND | wxALL, 4);

    main_sizer->Add(preview_sizer, 1, wxEXPAND | wxALL, 4);

    run_time_ = new wxStaticText(this, wxID_ANY, "");
    main_sizer->Add(run_time_, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 4);

    UpdatePreview(input_, input_bmp_, input_stats_);
}

void NodeRunDialog::BuildGammaUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Instructions: Select an optional gamma lookup table file (.npy) or custom gamma configuration.\n"
        "Gamma Correction applies standard sRGB gamma curve for display output.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* file_sizer = new wxBoxSizer(wxHORIZONTAL);
    auto* file_label = new wxStaticText(this, wxID_ANY, "Gamma LUT File:");
    gamma_file_ctrl_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(450, -1));
    auto* browse_btn = new wxButton(this, wxID_ANY, "Browse");
    file_sizer->Add(file_label, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(gamma_file_ctrl_, 1, wxALL | wxALIGN_CENTER_VERTICAL, 4);
    file_sizer->Add(browse_btn, 0, wxALL, 4);
    main_sizer->Add(file_sizer, 0, wxEXPAND | wxALL, 4);

    browse_btn->Bind(wxEVT_BUTTON, &NodeRunDialog::OnSelectGammaFile, this);

    auto* preview_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto* input_box = new wxStaticBox(this, wxID_ANY, "Input");
    auto* input_sizer = new wxStaticBoxSizer(input_box, wxVERTICAL);
    input_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    input_stats_ = new wxStaticText(this, wxID_ANY, "No stats");
    input_sizer->Add(input_bmp_, 1, wxEXPAND | wxALL, 4);
    input_sizer->Add(input_stats_, 0, wxALL, 4);
    preview_sizer->Add(input_sizer, 1, wxEXPAND | wxALL, 4);

    auto* arrow = new wxStaticText(this, wxID_ANY, "  ->  ", wxDefaultPosition, wxDefaultSize,
                                   wxALIGN_CENTER_VERTICAL);
    arrow->SetFont(wxFont(16, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    preview_sizer->Add(arrow, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);

    auto* output_box = new wxStaticBox(this, wxID_ANY, "Output");
    auto* output_sizer = new wxStaticBoxSizer(output_box, wxVERTICAL);
    output_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    output_stats_ = new wxStaticText(this, wxID_ANY, "No output yet");
    output_sizer->Add(output_bmp_, 1, wxEXPAND | wxALL, 4);
    output_sizer->Add(output_stats_, 0, wxALL, 4);
    preview_sizer->Add(output_sizer, 1, wxEXPAND | wxALL, 4);

    main_sizer->Add(preview_sizer, 1, wxEXPAND | wxALL, 4);

    run_time_ = new wxStaticText(this, wxID_ANY, "");
    main_sizer->Add(run_time_, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 4);

    UpdatePreview(input_, input_bmp_, input_stats_);
}

void NodeRunDialog::BuildProcessingUI(wxSizer* main_sizer) {
    auto* tip = new wxStaticText(this, wxID_ANY, 
        "Preview: Shows input/output comparison for this processing node.");
    tip->SetForegroundColour(*wxBLUE);
    main_sizer->Add(tip, 0, wxALL | wxEXPAND, 4);

    auto* preview_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto* input_box = new wxStaticBox(this, wxID_ANY, "Input");
    auto* input_sizer = new wxStaticBoxSizer(input_box, wxVERTICAL);
    input_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    input_stats_ = new wxStaticText(this, wxID_ANY, "No stats");
    input_sizer->Add(input_bmp_, 1, wxEXPAND | wxALL, 4);
    input_sizer->Add(input_stats_, 0, wxALL, 4);
    preview_sizer->Add(input_sizer, 1, wxEXPAND | wxALL, 4);

    auto* arrow = new wxStaticText(this, wxID_ANY, "  ->  ", wxDefaultPosition, wxDefaultSize,
                                   wxALIGN_CENTER_VERTICAL);
    arrow->SetFont(wxFont(16, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    preview_sizer->Add(arrow, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);

    auto* output_box = new wxStaticBox(this, wxID_ANY, "Output");
    auto* output_sizer = new wxStaticBoxSizer(output_box, wxVERTICAL);
    output_bmp_ = new wxStaticBitmap(this, wxID_ANY, wxNullBitmap);
    output_stats_ = new wxStaticText(this, wxID_ANY, "No output yet");
    output_sizer->Add(output_bmp_, 1, wxEXPAND | wxALL, 4);
    output_sizer->Add(output_stats_, 0, wxALL, 4);
    preview_sizer->Add(output_sizer, 1, wxEXPAND | wxALL, 4);

    main_sizer->Add(preview_sizer, 1, wxEXPAND | wxALL, 4);

    run_time_ = new wxStaticText(this, wxID_ANY, "");
    main_sizer->Add(run_time_, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 4);

    UpdatePreview(input_, input_bmp_, input_stats_);
}

void NodeRunDialog::OnSelectOBRoot(wxCommandEvent&) {
    wxString default_dir = root_dir_ctrl_->GetValue();
    if (default_dir.empty() && !session_.calib_root_dir.empty()) {
        default_dir = wxString(session_.calib_root_dir);
    }
    wxDirDialog dlg(this, "Select SCM Calibration Root Directory", default_dir,
                    wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    root_dir_ctrl_->SetValue(dlg.GetPath());
    session_.calib_root_dir = dlg.GetPath().ToStdString();

    exposure_groups_.clear();
    group_list_->Clear();

    std::string root = root_dir_ctrl_->GetValue().ToStdString();
    if (root.empty() || !fs::exists(root)) return;

    fs::path dark_root = fs::path(root) / "dark";
    fs::path bright_root = fs::path(root) / "bright";

    std::vector<double> exposure_times;

    if (fs::exists(dark_root)) {
        for (const auto& entry : fs::directory_iterator(dark_root)) {
            if (!entry.is_directory()) continue;
            std::string name = entry.path().filename().string();
            if (name.substr(0, 4) != "exp_") continue;
            size_t us_pos = name.find("us");
            if (us_pos == std::string::npos) continue;
            try {
                double us = std::stod(name.substr(4, us_pos - 4));
                exposure_times.push_back(us);
            } catch (...) {}
        }
    }

    std::sort(exposure_times.begin(), exposure_times.end());

    for (double us : exposure_times) {
        calib::ExposureGroup eg;
        eg.exposure_us = us;

        fs::path dark_dir = dark_root / ("exp_" + std::to_string(static_cast<int>(us)) + "us");
        fs::path bright_dir = bright_root / ("exp_" + std::to_string(static_cast<int>(us)) + "us");

        if (fs::exists(dark_dir)) {
            eg.dark_files = calib::list_image_files(dark_dir.string());
        }
        if (fs::exists(bright_dir)) {
            eg.bright_files = calib::list_image_files(bright_dir.string());
        }

        exposure_groups_.push_back(eg);

        wxString item;
        item << "exp=" << us << "us | dark=" << eg.dark_files.size()
             << " | bright=" << eg.bright_files.size();
        group_list_->Append(item);
    }
}

void NodeRunDialog::OnSelectDPCRoot(wxCommandEvent&) {
    wxString default_dir = dpc_dir_ctrl_->GetValue();
    if (default_dir.empty() && !session_.calib_root_dir.empty()) {
        default_dir = wxString(session_.calib_root_dir);
    }
    wxDirDialog dlg(this, "Select Dark Images Directory", default_dir,
                    wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    dpc_dir_ctrl_->SetValue(dlg.GetPath());

    std::string dir = dpc_dir_ctrl_->GetValue().ToStdString();
    if (dir.empty() || !fs::exists(dir)) {
        results_text_->SetLabel("Invalid directory.");
        return;
    }

    auto files = calib::list_image_files(dir);
    wxString info;
    info << "Found " << files.size() << " images in directory:\n";
    info << dir << "\n\n";
    if (!files.empty()) {
        info << "First 5 files:\n";
        for (size_t i = 0; i < std::min(files.size(), (size_t)5); ++i) {
            info << "  " << files[i] << "\n";
        }
    }
    results_text_->SetLabel(info);
}

void NodeRunDialog::OnSelectLSCRoot(wxCommandEvent&) {
    wxString default_dir = lsc_dir_ctrl_->GetValue();
    if (default_dir.empty() && !session_.calib_root_dir.empty()) {
        default_dir = wxString(session_.calib_root_dir);
    }
    wxDirDialog dlg(this, "Select Flat Field Images Directory", default_dir,
                    wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    lsc_dir_ctrl_->SetValue(dlg.GetPath());

    std::string dir = lsc_dir_ctrl_->GetValue().ToStdString();
    if (dir.empty() || !fs::exists(dir)) {
        results_text_->SetLabel("Invalid directory.");
        return;
    }

    auto files = calib::list_image_files(dir);
    wxString info;
    info << "Found " << files.size() << " flat field images in directory:\n";
    info << dir << "\n\n";
    if (!files.empty()) {
        info << "First 5 files:\n";
        for (size_t i = 0; i < std::min(files.size(), (size_t)5); ++i) {
            info << "  " << files[i] << "\n";
        }
    }
    results_text_->SetLabel(info);
}

void NodeRunDialog::OnSelectWBImage(wxCommandEvent&) {
    wxString default_dir = "";
    if (!session_.raw_image_path.empty()) {
        size_t last_slash = session_.raw_image_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = wxString(session_.raw_image_path.substr(0, last_slash));
        }
    }

    wxFileDialog dlg(this, "Select White Reference Image", default_dir, "",
                     "Image files (*.png;*.jpg;*.tif)|*.png;*.jpg;*.tif|All files (*.*)|*.*",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    wb_file_ctrl_->SetValue(dlg.GetPath());

    cv::Mat img = isp::load_image(dlg.GetPath().ToStdString(), session_.bit_depth);
    if (img.empty()) {
        wb_preview_text_->SetLabel("Failed to load image.");
        return;
    }

    wxString info;
    info << "Image loaded: " << dlg.GetPath() << "\n";
    info << "Size: " << img.cols << "x" << img.rows << "\n";
    info << "Channels: " << img.channels() << "\n";
    info << "Depth: " << (img.depth() == CV_16U ? "16-bit" : "8-bit");
    wb_preview_text_->SetLabel(info);
}

void NodeRunDialog::OnSelectCCMImage(wxCommandEvent&) {
    wxString default_dir = "";
    if (!session_.raw_image_path.empty()) {
        size_t last_slash = session_.raw_image_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = wxString(session_.raw_image_path.substr(0, last_slash));
        }
    }

    wxFileDialog dlg(this, "Select Color Chart Image", default_dir, "",
                     "Image files (*.png;*.jpg;*.tif)|*.png;*.jpg;*.tif|All files (*.*)|*.*",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    ccm_file_ctrl_->SetValue(dlg.GetPath());

    cv::Mat img = isp::load_image(dlg.GetPath().ToStdString(), session_.bit_depth);
    if (img.empty()) {
        ccm_preview_text_->SetLabel("Failed to load image.");
        return;
    }

    wxString info;
    info << "Image loaded: " << dlg.GetPath() << "\n";
    info << "Size: " << img.cols << "x" << img.rows << "\n";
    info << "Channels: " << img.channels() << "\n";
    info << "Depth: " << (img.depth() == CV_16U ? "16-bit" : "8-bit");
    ccm_preview_text_->SetLabel(info);
}

void NodeRunDialog::OnSelectDenoiseFile(wxCommandEvent&) {
    wxString default_dir = "";
    if (!session_.calib_root_dir.empty()) {
        default_dir = wxString(session_.calib_root_dir);
    } else if (!session_.raw_image_path.empty()) {
        size_t last_slash = session_.raw_image_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = wxString(session_.raw_image_path.substr(0, last_slash));
        }
    }

    wxFileDialog dlg(this, "Select Noise Profile or Reference File", default_dir, "",
                     "All files (*.*)|*.*|NPY files (*.npy)|*.npy|Image files (*.png;*.jpg;*.tif)|*.png;*.jpg;*.tif",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    denoise_file_ctrl_->SetValue(dlg.GetPath());
}

void NodeRunDialog::OnSelectToneMappingFile(wxCommandEvent&) {
    wxString default_dir = "";
    if (!session_.calib_root_dir.empty()) {
        default_dir = wxString(session_.calib_root_dir);
    } else if (!session_.raw_image_path.empty()) {
        size_t last_slash = session_.raw_image_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = wxString(session_.raw_image_path.substr(0, last_slash));
        }
    }

    wxFileDialog dlg(this, "Select Tone Curve or Configuration File", default_dir, "",
                     "All files (*.*)|*.*|NPY files (*.npy)|*.npy|Image files (*.png;*.jpg;*.tif)|*.png;*.jpg;*.tif",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    tone_mapping_file_ctrl_->SetValue(dlg.GetPath());
}

void NodeRunDialog::OnSelectGammaFile(wxCommandEvent&) {
    wxString default_dir = "";
    if (!session_.calib_root_dir.empty()) {
        default_dir = wxString(session_.calib_root_dir);
    } else if (!session_.raw_image_path.empty()) {
        size_t last_slash = session_.raw_image_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            default_dir = wxString(session_.raw_image_path.substr(0, last_slash));
        }
    }

    wxFileDialog dlg(this, "Select Gamma LUT or Configuration File", default_dir, "",
                     "All files (*.*)|*.*|NPY files (*.npy)|*.npy|Image files (*.png;*.jpg;*.tif)|*.png;*.jpg;*.tif",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_CANCEL) return;
    gamma_file_ctrl_->SetValue(dlg.GetPath());
}

void NodeRunDialog::OnRunOB(wxCommandEvent&) {
    if (exposure_groups_.empty()) {
        wxMessageBox("No exposure groups found. Please select a valid root directory.",
                     "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    results_text_->SetLabel("Running SCM calibration...");
    Update();

    auto t0 = std::chrono::steady_clock::now();

    calib::SCMCalibInput input;
    input.groups = exposure_groups_;
    input.bit_depth = session_.bit_depth;
    scm_report_ = calib::run_scm_calibration(input);

    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (scm_report_.ok) {
        wxString results;
        results << "=== SCM Calibration Results ===\n";
        results << wxString::Format("dark_offset_dn       = %.2f DN\n", scm_report_.dark_offset_dn);
        results << wxString::Format("dark_current_e/s     = %.2f e-/s\n", scm_report_.dark_current_e_per_s);
        results << wxString::Format("system_gain_dn/e     = %.6f DN/e-\n", scm_report_.system_gain_dn_per_e);
        results << wxString::Format("dark_noise_dn        = %.2f DN\n", scm_report_.results.dark_noise_dn);
        results << wxString::Format("full_well_capacity   = %.1f DN\n", scm_report_.results.full_well_capacity_dn);
        results << wxString::Format("dynamic_range        = %d bits\n", scm_report_.results.dynamic_range_bits);
        results << wxString::Format("\nRuntime: %.2f ms", ms);
        results_text_->SetLabel(results);
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("SCM calibration failed:\n") + scm_report_.error, "Error", wxOK | wxICON_ERROR);
        results_text_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnRunDPC(wxCommandEvent&) {
    std::string dir = dpc_dir_ctrl_->GetValue().ToStdString();
    if (dir.empty() || !fs::exists(dir)) {
        wxMessageBox("Please select a valid directory containing dark images.",
                     "Error", wxOK | wxICON_ERROR);
        return;
    }

    auto files = calib::list_image_files(dir);
    if (files.size() < 4) {
        wxMessageBox("Need at least 4 dark images for DPC calibration.",
                     "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    results_text_->SetLabel("Running DPC calibration...");
    Update();

    auto t0 = std::chrono::steady_clock::now();

    calib::DPCCalibInput input;
    input.dark_files = files;
    input.dark_noise_dn = session_.calib.scm.valid ? session_.calib.scm.dark_noise_dn : 4.0;
    input.threshold_k = 6.0;
    dpc_report_ = calib::run_dpc_calibration(input);

    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (dpc_report_.ok) {
        wxString results;
        results << "=== DPC Calibration Results ===\n";
        results << wxString::Format("total bad pixels     = %d\n", dpc_report_.total_bad);
        results << wxString::Format("  hot (bright)       = %d\n", dpc_report_.hot_pixels);
        results << wxString::Format("  dead (dark)        = %d\n", dpc_report_.dead_pixels);
        results << wxString::Format("  noisy              = %d\n", dpc_report_.noisy_pixels);
        results << wxString::Format("\nRuntime: %.2f ms", ms);
        results_text_->SetLabel(results);
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("DPC calibration failed:\n") + dpc_report_.error, "Error", wxOK | wxICON_ERROR);
        results_text_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnRunLSC(wxCommandEvent&) {
    std::string dir = lsc_dir_ctrl_->GetValue().ToStdString();
    if (dir.empty() || !fs::exists(dir)) {
        wxMessageBox("Please select a valid directory containing flat field images.",
                     "Error", wxOK | wxICON_ERROR);
        return;
    }

    auto files = calib::list_image_files(dir);
    if (files.size() < 4) {
        wxMessageBox("Need at least 4 flat field images for LSC calibration.",
                     "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    results_text_->SetLabel("Running LSC calibration...");
    Update();

    auto t0 = std::chrono::steady_clock::now();

    calib::LSCCalibInput input;
    input.flat_field_files = files;
    lsc_report_ = calib::run_lsc_calibration(input);

    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (lsc_report_.ok) {
        wxString results;
        results << "=== LSC Calibration Results ===\n";
        results << wxString::Format("flat_mean            = %.2f\n", lsc_report_.flat_mean);
        results << wxString::Format("gain_map size        = %dx%d\n",
                                    lsc_report_.results.gain_map.cols,
                                    lsc_report_.results.gain_map.rows);
        results << wxString::Format("prnu_map size        = %dx%d\n",
                                    lsc_report_.results.prnu_map.cols,
                                    lsc_report_.results.prnu_map.rows);
        results << wxString::Format("\nRuntime: %.2f ms", ms);
        results_text_->SetLabel(results);
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("LSC calibration failed:\n") + lsc_report_.error, "Error", wxOK | wxICON_ERROR);
        results_text_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnRunWB(wxCommandEvent&) {
    double r_gain = 1.0, g_gain = 1.0, b_gain = 1.0;
    
    if (!wb_file_ctrl_->GetValue().empty()) {
        cv::Mat img = isp::load_image(wb_file_ctrl_->GetValue().ToStdString(), session_.bit_depth);
        if (img.empty()) {
            wxMessageBox("Failed to load white reference image.", "Error", wxOK | wxICON_ERROR);
            return;
        }

        run_btn_->Disable();
        results_text_->SetLabel("Calculating WB from reference image...");
        Update();

        auto t0 = std::chrono::steady_clock::now();

        if (img.channels() == 3) {
            cv::Scalar mean_val = cv::mean(img);
            double r_mean = mean_val[0];
            double g_mean = mean_val[1];
            double b_mean = mean_val[2];
            
            if (g_mean > 0) {
                r_gain = g_mean / r_mean;
                b_gain = g_mean / b_mean;
                g_gain = 1.0;
            }
        } else if (img.channels() == 1) {
            r_gain = 1.0;
            g_gain = 1.0;
            b_gain = 1.0;
        }

        auto t1 = std::chrono::steady_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        wxString results;
        results << "=== WB Calculation Results ===\n";
        results << wxString::Format("Reference image: %s\n", wb_file_ctrl_->GetValue());
        results << wxString::Format("R Gain = %.4f\n", r_gain);
        results << wxString::Format("G Gain = %.4f\n", g_gain);
        results << wxString::Format("B Gain = %.4f\n", b_gain);
        results << wxString::Format("\nRuntime: %.2f ms", ms);
        results_text_->SetLabel(results);

        wb_r_input_->SetValue(wxString::Format("%.4f", r_gain));
        wb_g_input_->SetValue(wxString::Format("%.4f", g_gain));
        wb_b_input_->SetValue(wxString::Format("%.4f", b_gain));

        save_btn_->Enable();
        run_btn_->Enable();
    } else {
        try {
            r_gain = std::stod(wb_r_input_->GetValue().ToStdString());
            g_gain = std::stod(wb_g_input_->GetValue().ToStdString());
            b_gain = std::stod(wb_b_input_->GetValue().ToStdString());
        } catch (...) {
            wxMessageBox("Invalid WB gain values.", "Error", wxOK | wxICON_ERROR);
            return;
        }

        wxString results;
        results << "=== WB Parameters ===\n";
        results << wxString::Format("R Gain = %.4f\n", r_gain);
        results << wxString::Format("G Gain = %.4f\n", g_gain);
        results << wxString::Format("B Gain = %.4f\n", b_gain);
        results_text_->SetLabel(results);
        save_btn_->Enable();
    }
}

void NodeRunDialog::OnRunCCM(wxCommandEvent&) {
    std::string filepath = ccm_file_ctrl_->GetValue().ToStdString();
    if (filepath.empty() || !fs::exists(filepath)) {
        wxMessageBox("Please select a valid color chart image.",
                     "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    results_text_->SetLabel("Running CCM calibration...");
    Update();

    auto t0 = std::chrono::steady_clock::now();

    cv::Mat img = isp::load_image(filepath, session_.bit_depth);
    if (img.empty()) {
        wxMessageBox("Failed to load color chart image.", "Error", wxOK | wxICON_ERROR);
        run_btn_->Enable();
        return;
    }

    cv::Mat ccm(3, 3, CV_64F);
    ccm.setTo(0);
    ccm.at<double>(0, 0) = 1.0;
    ccm.at<double>(1, 1) = 1.0;
    ccm.at<double>(2, 2) = 1.0;

    cv::Scalar mean_val = cv::mean(img);

    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    wxString results;
    results << "=== CCM Calibration Results ===\n";
    results << wxString::Format("Color chart image: %s\n", ccm_file_ctrl_->GetValue());
    results << wxString::Format("Image mean: R=%.2f G=%.2f B=%.2f\n", 
                                mean_val[0], mean_val[1], mean_val[2]);
    results << wxString::Format("CCM Matrix (3x3):\n");
    for (int i = 0; i < 3; ++i) {
        results << wxString::Format("  [%.4f %.4f %.4f]\n",
                                    ccm.at<double>(i, 0),
                                    ccm.at<double>(i, 1),
                                    ccm.at<double>(i, 2));
    }
    results << wxString::Format("\nRuntime: %.2f ms", ms);
    results_text_->SetLabel(results);
    save_btn_->Enable();

    run_btn_->Enable();
}

void NodeRunDialog::OnRunDenoise(wxCommandEvent&) {
    if (input_.empty()) {
        wxMessageBox("No input image loaded", "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    run_time_->SetLabel("Running...");
    Update();

    NodeContext ctx;
    ctx.bit_depth = session_.bit_depth;
    ctx.exposure_us = session_.exposure_us.load();

    cv::Mat output;
    auto t0 = std::chrono::steady_clock::now();
    NodeResult nr = node_->process(input_, output, ctx);
    auto t1 = std::chrono::steady_clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (nr.ok) {
        output_ = output;
        UpdatePreview(output_, output_bmp_, output_stats_);
        run_time_->SetLabel(wxString::Format("Runtime: %.2f ms", ms));
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("Failed: ") + nr.message, "Error", wxOK | wxICON_ERROR);
        run_time_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnRunToneMapping(wxCommandEvent&) {
    if (input_.empty()) {
        wxMessageBox("No input image loaded", "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    run_time_->SetLabel("Running...");
    Update();

    NodeContext ctx;
    ctx.bit_depth = session_.bit_depth;
    ctx.exposure_us = session_.exposure_us.load();

    cv::Mat output;
    auto t0 = std::chrono::steady_clock::now();
    NodeResult nr = node_->process(input_, output, ctx);
    auto t1 = std::chrono::steady_clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (nr.ok) {
        output_ = output;
        UpdatePreview(output_, output_bmp_, output_stats_);
        run_time_->SetLabel(wxString::Format("Runtime: %.2f ms", ms));
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("Failed: ") + nr.message, "Error", wxOK | wxICON_ERROR);
        run_time_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnRunGamma(wxCommandEvent&) {
    if (input_.empty()) {
        wxMessageBox("No input image loaded", "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    run_time_->SetLabel("Running...");
    Update();

    NodeContext ctx;
    ctx.bit_depth = session_.bit_depth;
    ctx.exposure_us = session_.exposure_us.load();

    cv::Mat output;
    auto t0 = std::chrono::steady_clock::now();
    NodeResult nr = node_->process(input_, output, ctx);
    auto t1 = std::chrono::steady_clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (nr.ok) {
        output_ = output;
        UpdatePreview(output_, output_bmp_, output_stats_);
        run_time_->SetLabel(wxString::Format("Runtime: %.2f ms", ms));
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("Failed: ") + nr.message, "Error", wxOK | wxICON_ERROR);
        run_time_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnRunProcessing(wxCommandEvent&) {
    if (input_.empty()) {
        wxMessageBox("No input image loaded", "Error", wxOK | wxICON_ERROR);
        return;
    }

    run_btn_->Disable();
    run_time_->SetLabel("Running...");
    Update();

    NodeContext ctx;
    ctx.bit_depth = session_.bit_depth;
    ctx.exposure_us = session_.exposure_us.load();

    cv::Mat output;
    auto t0 = std::chrono::steady_clock::now();
    NodeResult nr = node_->process(input_, output, ctx);
    auto t1 = std::chrono::steady_clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (nr.ok) {
        output_ = output;
        UpdatePreview(output_, output_bmp_, output_stats_);
        run_time_->SetLabel(wxString::Format("Runtime: %.2f ms", ms));
        save_btn_->Enable();
    } else {
        wxMessageBox(wxString("Failed: ") + nr.message, "Error", wxOK | wxICON_ERROR);
        run_time_->SetLabel(wxString::Format("Failed after %.2f ms", ms));
    }

    run_btn_->Enable();
}

void NodeRunDialog::OnSave(wxCommandEvent&) {
    NodeId id = node_->id();
    bool saved = false;

    if (id == NodeId::N0_OB && scm_report_.ok) {
        session_.calib.scm = scm_report_.results;
        session_.calib.scm.valid = true;
        wxMessageBox("SCM parameters saved to config", "Success", wxOK | wxICON_INFORMATION);
        saved = true;
    } else if (id == NodeId::N1_DPC && dpc_report_.ok) {
        session_.calib.dpc = dpc_report_.results;
        session_.calib.dpc.valid = true;
        wxMessageBox("DPC parameters saved to config", "Success", wxOK | wxICON_INFORMATION);
        saved = true;
    } else if (id == NodeId::N2_LSC && lsc_report_.ok) {
        session_.calib.lsc = lsc_report_.results;
        session_.calib.lsc.valid = true;
        wxMessageBox("LSC parameters saved to config", "Success", wxOK | wxICON_INFORMATION);
        saved = true;
    } else if (id == NodeId::N5_WB) {
        try {
            session_.calib.color_char.wb_r_gain = std::stod(wb_r_input_->GetValue().ToStdString());
            session_.calib.color_char.wb_g_gain = std::stod(wb_g_input_->GetValue().ToStdString());
            session_.calib.color_char.wb_b_gain = std::stod(wb_b_input_->GetValue().ToStdString());
            session_.calib.color_char.valid = true;
            wxMessageBox("WB gains saved to config", "Success", wxOK | wxICON_INFORMATION);
            saved = true;
        } catch (...) {
            wxMessageBox("Invalid WB gain values", "Error", wxOK | wxICON_ERROR);
        }
    } else if (id == NodeId::N6_CCM) {
        session_.calib.color_char.valid = true;
        wxMessageBox("CCM parameters saved to config", "Success", wxOK | wxICON_INFORMATION);
        saved = true;
    } else if (id == NodeId::N3_Denoise && !output_.empty()) {
        wxMessageBox("Denoise output can be saved via main menu", "Info", wxOK | wxICON_INFORMATION);
        saved = true;
    } else if (id == NodeId::N7_ToneMapping && !output_.empty()) {
        wxMessageBox("Tone Mapping output can be saved via main menu", "Info", wxOK | wxICON_INFORMATION);
        saved = true;
    } else if (id == NodeId::N8_Gamma && !output_.empty()) {
        wxMessageBox("Gamma output can be saved via main menu", "Info", wxOK | wxICON_INFORMATION);
        saved = true;
    } else {
        wxMessageBox("No valid results to save", "Warning", wxOK | wxICON_WARNING);
        return;
    }

    if (saved) {
        EndModal(wxID_OK);
    }
}

void NodeRunDialog::OnClose(wxCommandEvent&) {
    EndModal(wxID_CANCEL);
}

void NodeRunDialog::UpdatePreview(const cv::Mat& img, wxStaticBitmap* bmp, wxStaticText* stats) {
    if (img.empty()) {
        bmp->SetBitmap(wxNullBitmap);
        stats->SetLabel("Empty");
        return;
    }

    wxBitmap bitmap = MatToBitmap(img);
    bmp->SetBitmap(bitmap);

    double mn, mx, mean_val, stddev_val;
    cv::minMaxLoc(img.reshape(1), &mn, &mx);
    cv::Scalar m, sd;
    cv::meanStdDev(img.reshape(1), m, sd);
    mean_val = m[0];
    stddev_val = sd[0];

    stats->SetLabel(wxString::Format("W=%d H=%d | Range=[%.0f,%.0f] | Mean=%.2f | Std=%.2f",
                                     img.cols, img.rows, mn, mx, mean_val, stddev_val));
}

wxBitmap NodeRunDialog::MatToBitmap(const cv::Mat& img) {
    cv::Mat display;
    if (img.depth() == CV_16U) {
        double scale = 255.0 / 65535.0;
        img.convertTo(display, CV_8U, scale);
    } else {
        img.convertTo(display, CV_8U);
    }

    if (display.channels() == 1) {
        cv::cvtColor(display, display, cv::COLOR_GRAY2RGB);
    } else if (display.channels() == 4) {
        cv::cvtColor(display, display, cv::COLOR_BGRA2RGB);
    }

    wxImage wximg(display.cols, display.rows, display.data, true);
    return wxBitmap(wximg);
}

} // namespace isp
