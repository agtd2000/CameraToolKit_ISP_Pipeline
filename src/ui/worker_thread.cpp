// worker_thread.cpp - 后台流水线线程实现。
#include "ui/worker_thread.h"

wxDEFINE_EVENT(ispEVT_PIPELINE_COMPLETED, wxThreadEvent);

namespace isp {

WorkerThread::WorkerThread(Pipeline& pipeline, cv::Mat input,
                           NodeContext ctx, wxEvtHandler* sink)
    : wxThread(wxTHREAD_DETACHED),
      pipeline_(pipeline),
      input_(input),
      ctx_(ctx),
      sink_(sink) {}

void WorkerThread::RunPipeline(Pipeline& pipeline, cv::Mat input,
                               NodeContext ctx, wxEvtHandler* sink) {
    auto* t = new WorkerThread(pipeline, input, ctx, sink);
    if (t->Create() != wxTHREAD_NO_ERROR) {
        delete t;
        // 线程创建失败：仍发一个失败事件，避免主线程一直等待
        PipelineRunResult r;
        r.stats.success = false;
        r.stats.last_error = "Failed to create worker thread";
        wxThreadEvent* e = new wxThreadEvent(ispEVT_PIPELINE_COMPLETED);
        e->SetPayload<PipelineRunResult>(r);
        wxQueueEvent(sink, e);
        return;
    }
    t->Run();
}

wxThread::ExitCode WorkerThread::Entry() {
    PipelineRunResult r;
    r.stats = pipeline_.run(input_, r.output, ctx_);
    wxThreadEvent* e = new wxThreadEvent(ispEVT_PIPELINE_COMPLETED);
    e->SetPayload<PipelineRunResult>(r);
    wxQueueEvent(sink_, e);
    return nullptr;
}

} // namespace isp
