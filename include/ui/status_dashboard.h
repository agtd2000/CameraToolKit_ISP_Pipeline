// status_dashboard.h - 顶部状态灯条 N0..N8。
//
// 每个节点一个彩色小方块 + 文字标签，颜色映射：
//   LoadedEnabled = 绿色 "OK"
//   DataMissing   = 红色 "MISS"
//   Bypassed      = 灰色 "BYP"
#pragma once

#include <wx/wx.h>
#include <vector>
#include "core/pipeline.h"

namespace isp {

class StatusDashboard : public wxPanel {
public:
    explicit StatusDashboard(wxWindow* parent);

    // 遍历 pipeline 节点，按 NodeStatus 更新每个灯的颜色和文字。
    void RefreshStatus(const Pipeline& p);

private:
    struct Lamp {
        wxPanel*      box   = nullptr;  // 彩色小方块
        wxStaticText* name  = nullptr;  // 节点短名 (如 "N0 OB")
        wxStaticText* state = nullptr;  // OK / MISS / BYP
    };

    std::vector<Lamp> lamps_;  // 恰好 9 个
};

} // namespace isp
