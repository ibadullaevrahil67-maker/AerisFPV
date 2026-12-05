#pragma once
#include <chrono>

namespace fpv
{
struct FocusReturn
{
    bool owned{}, attempted{}, direct_accepted{}, activation_acknowledged{}, linked{}, detached{};
    bool ready_before_hide{}, ready_after_hide{};
    unsigned long link_error{}, detach_error{};
};
// Only observes completion of an already requested handoff. It never activates
// a window and permanently cancels this one-shot wait on external focus.
class TeleportFocusWait
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point deadline_{};
    bool pending_{};
  public:
    enum class Result { inactive, waiting, release, cancelled };
    void arm(Clock::time_point now, bool eligible)
    {
        pending_ = eligible;
        deadline_ = now + std::chrono::seconds(1);
    }
    Result poll(Clock::time_point now, bool valid_context, bool external_focus,
                bool game_ready, bool interrupted)
    {
        if (!pending_) return Result::inactive;
        if (!valid_context || external_focus || interrupted || now >= deadline_)
        {
            pending_ = false;
            return Result::cancelled;
        }
        if (game_ready)
        {
            pending_ = false;
            return Result::release;
        }
        return Result::waiting;
    }
};

// This sequence is shared by the native window and the isolated OS model test.
// Never hide the foreground popup before handing its input ownership back.
// Never retry activation after focus has moved to an unrelated application.
template <class Operations> FocusReturn return_game_focus(Operations &os, bool restore) noexcept
{
    FocusReturn result;
    result.owned = os.menu_foreground();
    if (restore && result.owned && os.target_valid())
    {
        result.attempted = true;
        result.direct_accepted = os.activate_game();
        // SetForegroundWindow crosses input queues asynchronously. Its TRUE
        // result is permission/dispatch, not proof the target processed it.
        if (result.direct_accepted)
            result.activation_acknowledged = os.confirm_activation();
        if (!os.game_ready() && (os.menu_foreground() || os.game_foreground()))
        {
            result.linked = os.attach(result.link_error);
            if (result.linked)
            {
                // Joining queues can itself change foreground. Revalidate before
                // changing their shared active/focus window, and always detach.
                if (os.menu_foreground() || os.game_foreground())
                    os.focus_game();
                result.detached = os.detach(result.detach_error);
            }
        }
        result.ready_before_hide = os.game_ready();
    }
    os.hide_menu();
    result.ready_after_hide = os.game_ready();
    return result;
}
} // namespace fpv
