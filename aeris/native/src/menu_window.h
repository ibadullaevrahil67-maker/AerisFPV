#pragma once
#include "menu.h"
#include "focus_return.h"
#include <array>
#include <functional>
#include <memory>

namespace echo {
// The menu owns a normal foreground input window. ESP remains a separate
// nonactivating, click-through window. Its normal input rectangle is independent
// of the DirectComposition pixel alpha; no game hooks or game writes are needed.
class MenuWindow {
public:
    enum class Kind { down, up, move, wheel, key, key_up, character, released, focus_lost, close_requested, activation, cursor_state, cursor_position };
    struct Event {Kind kind;POINT point{};int value{};bool repeat{};uintptr_t other_window{};};
    using Callback=std::function<void(const Event&)>;
    MenuWindow();~MenuWindow();
    MenuWindow(const MenuWindow&)=delete;
    bool open(HWND game,const Bitmap&,Callback);
    fpv::FocusReturn close(bool restore_game) noexcept;
    bool focused() const;
    bool callback_failed() const;
    bool held_input() const;
    static bool defer_close(bool restore_game,bool foreground,bool held){return restore_game&&foreground&&held;}
    // Repair only our foreground menu's system cursor, without mouse movement.
    void ensure_cursor();
    // Accepts real mouse-hook events only while this menu owns foreground.
    // Posts to our own queue; returns true only for buttons/wheel to consume.
    // Observed movement returns false so Windows still updates the cursor.
    // Never forwards input to the game or another app.
    bool route_mouse(UINT message,POINT screen,DWORD data);
    void update(const Bitmap&);
    void patch(int x,int y,const Bitmap&);
    void reposition();
    HWND hwnd() const;
    const std::string& error() const;
    std::string input_state() const;
    // Hidden, self-owned hardware/window fixture; never focuses another app.
    bool hidden_window_test(const Bitmap&);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
