#pragma once

#include <shobjidl_core.h>
#include <winrt/base.h>

#include "core/player_state.h"
#include "core/taskbar_progress.h"
#include "windows/sink.h"

namespace vni
{
class TaskbarSink final : public Sink
{
public:
    explicit TaskbarSink(Logger log);
    ~TaskbarSink() override;

    TaskbarSink(const TaskbarSink&) = delete;
    TaskbarSink& operator=(const TaskbarSink&) = delete;

    void Apply(const PlayerState& state) override;

private:
    void Clear(HWND window) noexcept;

    Logger log_;
    winrt::com_ptr<ITaskbarList3> taskbar_;
    HWND window_ = nullptr;
    TaskbarProgress shown_;
};
}
