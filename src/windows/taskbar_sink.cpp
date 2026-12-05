#include "windows/taskbar_sink.h"

#include <format>
#include <utility>

#include "windows/player_window.h"

namespace vni
{
namespace
{
TBPFLAG ToFlag(TaskbarProgress::Kind kind)
{
    switch (kind)
    {
    case TaskbarProgress::Kind::Normal: return TBPF_NORMAL;
    case TaskbarProgress::Kind::Paused: return TBPF_PAUSED;
    case TaskbarProgress::Kind::None:   return TBPF_NOPROGRESS;
    }
    std::unreachable();
}
}

TaskbarSink::TaskbarSink(Logger log)
    : log_{ std::move(log) }
    , taskbar_{ winrt::create_instance<ITaskbarList3>(CLSID_TaskbarList) }
{
    winrt::check_hresult(taskbar_->HrInit());
}

TaskbarSink::~TaskbarSink()
{
    Clear(window_);
}

void TaskbarSink::Clear(HWND window) noexcept
{
    if (window && IsWindow(window))
        taskbar_->SetProgressState(window, TBPF_NOPROGRESS);
}

// Pushed on every call because Explorer forgets the progress when it restarts.
void TaskbarSink::Apply(const PlayerState& state)
{
    const TaskbarProgress progress = ComputeTaskbarProgress(state, Clock::now());

    if (progress.kind == TaskbarProgress::Kind::None && shown_.kind == TaskbarProgress::Kind::None)
        return;

    if (const HWND window = FindPlayerWindow(window_); window != window_)
    {
        Clear(window_);
        window_ = window;
        if (window)
            log_(LogLevel::Debug, std::format("taskbar: attached to window {:p}", static_cast<void*>(window)));
    }
    if (!window_)
    {
        shown_ = {};
        return;
    }

    winrt::check_hresult(taskbar_->SetProgressState(window_, ToFlag(progress.kind)));
    if (progress.kind != TaskbarProgress::Kind::None)
        winrt::check_hresult(taskbar_->SetProgressValue(window_, progress.completed, progress.total));
    shown_ = progress;
}
}
