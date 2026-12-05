#include "windows/integration_host.h"

#include <algorithm>
#include <format>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>
#include <winrt/base.h>

#include "windows/exception_message.h"
#include "windows/sink.h"
#include "windows/smtc_sink.h"
#include "windows/taskbar_sink.h"

namespace vni
{
namespace
{
constexpr auto kCoalesceWindow = std::chrono::milliseconds{ 30 };

// Re-applied while something is loaded, so the taskbar progress keeps moving.
constexpr auto kRefreshInterval = std::chrono::seconds{ 1 };

DWORD ToTimeout(Clock::duration remaining)
{
    if (remaining <= Clock::duration::zero())
        return 0;
    return static_cast<DWORD>(std::chrono::ceil<std::chrono::milliseconds>(remaining).count());
}

void PumpMessages()
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

winrt::handle CreateWakeEvent()
{
    winrt::handle event{ CreateEventW(nullptr, FALSE, FALSE, nullptr) };
    if (!event)
        throw std::system_error{ static_cast<int>(GetLastError()), std::system_category(), "CreateEvent" };
    return event;
}

class WorkerHost final : public StatePublisher
{
public:
    WorkerHost(PlaybackCommands& commands, const Settings& settings, Logger log)
        : commands_{ commands }
        , settings_{ settings }
        , log_{ std::move(log) }
        , wake_{ CreateWakeEvent() }
        , worker_{ [this](std::stop_token stop) { Run(std::move(stop)); } }
    {
    }

    WorkerHost(const WorkerHost&) = delete;
    WorkerHost& operator=(const WorkerHost&) = delete;

    ~WorkerHost() override = default;

    void Publish(const PlayerState& state, Clock::time_point not_before) override
    {
        {
            std::lock_guard lock{ mutex_ };
            pending_ = state;
            deadline_ = std::max(not_before, Clock::now() + kCoalesceWindow);
            dirty_ = true;
        }
        SetEvent(wake_.get());
    }

private:
    struct Slot
    {
        std::string name;
        std::unique_ptr<Sink> sink;
        bool failing = false;
    };

    void Run(std::stop_token stop)
    {
        try
        {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
        }
        catch (...)
        {
            log_(LogLevel::Error, "integration thread: COM initialization failed: " + DescribeCurrentException());
            return;
        }

        std::stop_callback on_stop{ stop, [this] { SetEvent(wake_.get()); } };
        CreateSinks();

        std::optional<PlayerState> applied;
        Clock::time_point applied_at{};
        while (!stop.stop_requested())
        {
            const auto now = Clock::now();
            Clock::duration wait = Clock::duration::max();

            if (std::optional<PlayerState> due = TakePendingIfDue(now, wait))
            {
                applied = std::move(due);
                ApplyToSinks(*applied);
                applied_at = now;
                continue;
            }

            if (applied && applied->playback != PlaybackState::Closed)
            {
                const auto refresh_at = applied_at + kRefreshInterval;
                if (now >= refresh_at)
                {
                    ApplyToSinks(*applied);
                    applied_at = now;
                    continue;
                }
                wait = std::min(wait, refresh_at - now);
            }

            HANDLE handles[] = { wake_.get() };
            const DWORD timeout = wait == Clock::duration::max() ? INFINITE : ToTimeout(wait);
            if (MsgWaitForMultipleObjectsEx(1, handles, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0 + 1)
                PumpMessages();
        }

        sinks_.clear();

        // If this is the last apartment of the process, COM unloads the WinRT DLLs on uninit,
        // and the factories C++/WinRT caches would then point into freed memory.
        winrt::clear_factory_cache();
        winrt::uninit_apartment();
    }

    template <typename T, typename... Args>
    void TryCreate(std::string name, Args&&... args)
    {
        try
        {
            sinks_.push_back({ .name = name, .sink = std::make_unique<T>(std::forward<Args>(args)...) });
            log_(LogLevel::Debug, name + ": ready");
        }
        catch (...)
        {
            log_(LogLevel::Error, name + ": unavailable: " + DescribeCurrentException());
        }
    }

    void CreateSinks()
    {
        if (settings_.media_controls)
            TryCreate<SmtcSink>("media controls", commands_, log_, settings_.default_artwork);
        if (settings_.taskbar_progress)
            TryCreate<TaskbarSink>("taskbar", log_);
    }

    void ApplyToSinks(const PlayerState& state)
    {
        for (Slot& slot : sinks_)
        {
            try
            {
                slot.sink->Apply(state);
                if (std::exchange(slot.failing, false))
                    log_(LogLevel::Debug, slot.name + ": recovered");
            }
            catch (...)
            {
                if (!std::exchange(slot.failing, true))
                    log_(LogLevel::Warning, slot.name + ": update failed: " + DescribeCurrentException());
            }
        }
    }

    std::optional<PlayerState> TakePendingIfDue(Clock::time_point now, Clock::duration& wait)
    {
        std::lock_guard lock{ mutex_ };
        if (!dirty_)
            return std::nullopt;

        if (deadline_ > now)
        {
            wait = std::min(wait, deadline_ - now);
            return std::nullopt;
        }

        dirty_ = false;
        return pending_;
    }

    PlaybackCommands& commands_;
    const Settings settings_;
    const Logger log_;

    std::vector<Slot> sinks_;

    std::mutex mutex_;
    PlayerState pending_;
    Clock::time_point deadline_{};
    bool dirty_ = false;
    winrt::handle wake_;

    std::jthread worker_;
};
}

std::unique_ptr<StatePublisher> StartIntegrationHost(PlaybackCommands& commands, const Settings& settings, Logger log)
{
    return std::make_unique<WorkerHost>(commands, settings, std::move(log));
}
}
