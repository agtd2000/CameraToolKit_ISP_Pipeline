// worker_thread.h - 后台流水线运行线程。
//
// 继承 wxThread（detached 模式），在后台调用 Pipeline::run，
// 完成后通过 wxThreadEvent (ispEVT_PIPELINE_COMPLETED) 把 PipelineStats
// 发回主线程的 sink（MainFrame），避免 UI 卡死。
#pragma once

#include <wx/thread.h>
#include <wx/event.h>
#include "core/pipeline.h"
#include "core/image_node.h"

// 流水线运行完成事件。payload 携带 isp::PipelineStats。
wxDECLARE_EVENT(ispEVT_PIPELINE_COMPLETED, wxThreadEvent);

namespace isp {

// 一次运行的完整结果：统计 + 最终输出图像（用于线程向主线程回传）。
struct PipelineRunResult {
    PipelineStats stats;
    cv::Mat       output;
};

class WorkerThread : public wxThread {
public:
    // 创建并启动一个后台线程执行 pipeline.run。
    // input 与 ctx 会被拷贝到线程内部；sink 接收完成事件。
    static void RunPipeline(Pipeline& pipeline, cv::Mat input,
                            NodeContext ctx, wxEvtHandler* sink);

protected:
    wxThread::ExitCode Entry() override;

private:
    WorkerThread(Pipeline& pipeline, cv::Mat input,
                 NodeContext ctx, wxEvtHandler* sink);

    Pipeline&     pipeline_;
    cv::Mat       input_;
    NodeContext   ctx_;
    wxEvtHandler* sink_;
};

} // namespace isp
