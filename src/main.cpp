// main.cpp - 应用入口，wxIMPLEMENT_APP。
#include <wx/wx.h>
#include <wx/image.h>
#include "ui/main_frame.h"

// 应用程序类。OnInit 创建并显示主框架。
class App : public wxApp {
public:
    bool OnInit() override {
        // 注册图像处理器，便于 wxImage 读取各种格式
        wxInitAllImageHandlers();

        auto* frame = new isp::MainFrame();
        frame->Show(true);
        SetTopWindow(frame);
        return true;
    }
};

wxIMPLEMENT_APP(App);
