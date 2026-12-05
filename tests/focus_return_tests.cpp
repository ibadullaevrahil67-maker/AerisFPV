#include "focus_return.h"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
void require(bool value, const char *reason)
{
    if (!value)
    {
        std::cerr << reason << '\n';
        std::exit(1);
    }
}
struct Desktop
{
    enum Window { menu, game, other, none } foreground = menu;
    bool valid = true, direct = false, focus = false, attach_ok = true;
    bool external_on_activate = false, external_on_attach = false, linked = false;
    bool asynchronous = false, acknowledge = true, external_on_confirm = false;
    std::vector<std::string> calls;
    bool menu_foreground() const { return foreground == menu; }
    bool game_foreground() const { return foreground == game; }
    bool target_valid() const { return valid; }
    bool game_ready() const { return game_foreground() && focus; }
    bool activate_game()
    {
        calls.push_back("activate");
        if (external_on_activate) foreground = other;
        else if (direct) foreground = asynchronous ? none : game;
        return direct;
    }
    bool confirm_activation()
    {
        calls.push_back("confirm");
        if (external_on_confirm) foreground = other;
        else if (acknowledge && foreground == none) { foreground = game; focus = true; }
        return acknowledge;
    }
    bool attach(unsigned long &error)
    {
        calls.push_back("attach");
        if (external_on_attach) foreground = other;
        if (!attach_ok) error = 5;
        return linked = attach_ok;
    }
    void focus_game()
    {
        calls.push_back("focus");
        require(linked, "Cannot set a foreign queue's focus without a link");
        foreground = game;
        focus = true;
    }
    bool detach(unsigned long &)
    {
        calls.push_back("detach");
        linked = false;
        return true;
    }
    void hide_menu()
    {
        calls.push_back("hide");
        require(!linked, "Input queues must be detached before hiding");
        if (foreground == menu) foreground = other; // Actual failed 0.2.5 sequence.
    }
};
}
int main()
{
    Desktop rejected;
    auto r = fpv::return_game_focus(rejected, true);
    require(r.ready_after_hide && r.linked && r.detached && !r.direct_accepted,
            "Rejected direct activation must complete linked handoff before hide");
    require(rejected.calls == std::vector<std::string>{"activate", "attach", "focus", "detach", "hide"},
            "Hide-before-handoff or post-hide activation reintroduced");

    Desktop normal; normal.direct = normal.focus = true;
    r = fpv::return_game_focus(normal, true);
    require(r.ready_after_hide && !r.linked && normal.calls.size() == 3,
            "Already successful normal activation must not join queues");

    Desktop pending; pending.direct = true;
    r = fpv::return_game_focus(pending, true);
    require(r.ready_after_hide && r.linked, "Foreground without keyboard focus requires completed handoff");

    Desktop alt_tab; alt_tab.foreground = Desktop::other;
    r = fpv::return_game_focus(alt_tab, true);
    require(!r.attempted && alt_tab.calls == std::vector<std::string>{"hide"},
            "Closing after Alt+Tab must not steal foreground");

    Desktop during; during.external_on_activate = true;
    r = fpv::return_game_focus(during, true);
    require(!r.linked && during.foreground == Desktop::other,
            "A rejected activation followed by external focus must not retry");

    Desktop joined; joined.external_on_attach = true;
    r = fpv::return_game_focus(joined, true);
    require(r.detached && !r.ready_after_hide && joined.foreground == Desktop::other,
            "External focus during attach must be preserved and queues detached");
    require(joined.calls == std::vector<std::string>{"activate", "attach", "detach", "hide"},
            "External focus must not receive a focus_game call");

    Desktop denied; denied.attach_ok = false;
    r = fpv::return_game_focus(denied, true);
    require(!r.ready_after_hide && r.link_error == 5 && !r.detached,
            "Failed link must report failure, not perform linked operations");

    Desktop exited; exited.valid = false;
    r = fpv::return_game_focus(exited, true);
    require(!r.attempted && exited.calls.size() == 1, "Invalid/reused target must not be activated");

    Desktop teardown;
    r = fpv::return_game_focus(teardown, false);
    require(!r.attempted && teardown.calls.size() == 1, "Teardown must not restore foreground");

    Desktop asynchronous; asynchronous.direct = asynchronous.asynchronous = true;
    r = fpv::return_game_focus(asynchronous, true);
    require(r.activation_acknowledged && r.ready_after_hide && !r.linked,
            "Accepted cross-queue activation must be acknowledged before hiding/checking");
    require(asynchronous.calls == std::vector<std::string>{"activate", "confirm", "hide"},
            "Async handoff must not hide before the target processes activation");

    Desktop stalled; stalled.direct = stalled.asynchronous = true; stalled.acknowledge = false;
    r = fpv::return_game_focus(stalled, true);
    require(!r.activation_acknowledged && !r.ready_after_hide && !r.linked,
            "Timed out async activation must not be reported as game-ready");
    Desktop interrupted; interrupted.direct = interrupted.asynchronous = interrupted.external_on_confirm = true;
    r = fpv::return_game_focus(interrupted, true);
    require(!r.ready_after_hide && !r.linked && interrupted.foreground == Desktop::other,
            "Acknowledgement must not retry activation after an external focus change");
    const auto now = std::chrono::steady_clock::now();
    fpv::TeleportFocusWait wait;
    using Result = fpv::TeleportFocusWait::Result;
    wait.arm(now, true);
    require(wait.poll(now, true, false, false, false) == Result::waiting,
            "Transient no-foreground gap must wait without cancelling the teleport");
    require(wait.poll(now + std::chrono::milliseconds(90), true, false, true, false) == Result::release,
            "A delayed keyboard-focus handoff must release the original request exactly once");
    require(wait.poll(now + std::chrono::milliseconds(100), true, false, true, false) == Result::inactive,
            "A released request must never replay");
    wait.arm(now, true);
    require(wait.poll(now, true, true, false, false) == Result::cancelled,
            "Alt+Tab cancels instead of waiting for a later return to the game");
    require(wait.poll(now + std::chrono::milliseconds(50), true, false, true, false) == Result::inactive,
            "Returning after external focus cannot resurrect the cancelled request");
    wait.arm(now, true);
    require(wait.poll(now + std::chrono::seconds(1), true, false, true, false) == Result::cancelled,
            "Focus completion at or after the deadline cannot execute a timed-out action");
    wait.arm(now, true);
    require(wait.poll(now, false, false, true, false) == Result::cancelled,
            "Target loss or respawn cancels even when game focus is ready");
    wait.arm(now, true);
    require(wait.poll(now, true, false, true, true) == Result::cancelled,
            "Menu reopening or teardown cancels the queued action");
    wait.arm(now, false);
    require(wait.poll(now, true, false, true, false) == Result::inactive,
            "Unowned close must never arm an action");
    std::cout << "focus handoff: 21 isolated scenarios passed; no desktop activation performed\n";
}
