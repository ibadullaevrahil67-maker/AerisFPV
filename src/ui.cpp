#include "ui.h"
#include "adapter.h"
#include "aeris_menu.h"
#include "launcher.h"
#include "glass_material.h"
#include "nebula/renderer.h"
#include "nebula/widgets.h"
#include "config_library.h"
#include <future>
#include "teleport.h"
#include <condition_variable>
#include "gpu_overlay.h"
#include "../aeris/native/src/menu_window.h"
#include "../aeris/native/src/menu_motion.h"
#include <objidl.h>
#include <gdiplus.h>
#include "../aeris/native/src/brand.h"
#include <algorithm>
#include <thread>
#include <stdexcept>
namespace fpv
{
namespace
{
struct ItemCapture
{
    inline static ItemCapture* current{};
    std::map<std::string,std::pair<ImVec2,ImVec2>> bounds;
    ItemCapture() { current=this; ui::SetItemSink(record); }
    ~ItemCapture() { ui::SetItemSink(nullptr); current=nullptr; }
    static void record(const char* key,ImVec2 a,ImVec2 b) { current->bounds[key]={a,b}; }
    POINT center(const char* key) const {
        const auto found=bounds.find(key);
        if (found==bounds.end()) throw std::runtime_error(std::string("missing_ui_control_")+key);
        const auto& [a,b]=found->second;
        return {LONG((a.x+b.x)*.5f),LONG((a.y+b.y)*.5f)};
    }
};
struct Gdi
{
    ULONG_PTR token{};
    Gdi()
    {
        Gdiplus::GdiplusStartupInput in;
        if (Gdiplus::GdiplusStartup(&token, &in, nullptr) != Gdiplus::Ok)
            throw std::runtime_error("gdiplus_start");
    }
    ~Gdi()
    {
        echo::brand::release_images();
        Gdiplus::GdiplusShutdown(token);
    }
};
std::wstring wide(const std::string &s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring v(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), v.data(), n);
    return v;
}
void png(const std::filesystem::path &path, Gdiplus::Bitmap &image)
{
    CLSID id{};
    UINT count{}, bytes{};
    Gdiplus::GetImageEncodersSize(&count, &bytes);
    std::vector<BYTE> codecs(bytes);
    Gdiplus::GetImageEncoders(count, bytes, reinterpret_cast<Gdiplus::ImageCodecInfo *>(codecs.data()));
    bool found = false;
    for (unsigned i = 0; i < count; ++i)
    {
        auto &c = reinterpret_cast<Gdiplus::ImageCodecInfo *>(codecs.data())[i];
        if (wcscmp(c.MimeType, L"image/png") == 0)
        {
            id = c.Clsid;
            found = true;
            break;
        }
    }
    if (!found || image.Save(path.c_str(), &id) != Gdiplus::Ok)
        throw std::runtime_error("png_save");
}
void png(const std::filesystem::path &path, const echo::Bitmap &b)
{
    std::vector<BYTE> data(b.rgba.begin(), b.rgba.end());
    for (size_t i = 0; i < data.size(); i += 4)
        std::swap(data[i], data[i + 2]);
    Gdiplus::Bitmap image(b.width, b.height, b.width * 4, PixelFormat32bppARGB, data.data());
    png(path, image);
}

HWND game_window(const Snapshot &snapshot)
{
    DWORD owner{};
    const HWND window = snapshot.window;
    if (!window || !IsWindowVisible(window) || !GetWindowThreadProcessId(window, &owner) || owner != snapshot.pid)
        return nullptr;
    return window;
}

LauncherStatus launcher_status(const Snapshot &snapshot)
{
    if (snapshot.state == "incompatible_version")
        return LauncherStatus::incompatible;
    if (snapshot.state == "ambiguous_process")
        return LauncherStatus::ambiguous;
    return LauncherStatus::waiting;
}

// Persistence has a dedicated worker. Pointer callbacks never perform disk I/O.
class ConfigWriter
{
    Application &a_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<Config> pending_;
    Time due_{};
    bool quitting_{};
    std::jthread thread_;

  public:
    explicit ConfigWriter(Application &a)
        : a_(a), thread_([this] {
              std::unique_lock lock(mutex_);
              for (;;)
              {
                  cv_.wait(lock, [&] { return quitting_ || pending_.has_value(); });
                  if (quitting_ && !pending_)
                      break;
                  if (!quitting_ && Clock::now() < due_)
                  {
                      cv_.wait_until(lock, due_);
                      continue;
                  }
                  auto c = std::move(*pending_);
                  pending_.reset();
                  lock.unlock();
                  try
                  {
                      c.save(a_.root / L"config.json");
                  }
                  catch (const std::exception &e)
                  {
                      a_.log.write("config_save_error", {{"error", e.what()}});
                  }
                  lock.lock();
              }
          })
    {
    }
    void request(Config c, bool immediate = false)
    {
        {
            std::lock_guard lock(mutex_);
            pending_ = std::move(c);
            due_ = Clock::now() + (immediate ? std::chrono::milliseconds(0) : std::chrono::milliseconds(250));
        }
        cv_.notify_one();
    }
    ~ConfigWriter()
    {
        {
            std::lock_guard lock(mutex_);
            quitting_ = true;
        }
        cv_.notify_one();
        thread_.join();
    }
};
struct Host
{
    Application &a;
    NebulaRenderer menu;
    echo::MenuWindow window;
    ConfigWriter writer;
    HWND anchor{};
    bool dirty = true, want_close{}, open_pending = true;
    std::array<bool, 256> keys{};
    int cw = 1280, ch = 800;
    std::wstring last_status;
    Time status_at{}, menu_log_at{};
    struct ConfigResult { std::vector<std::string> names; std::optional<Config> loaded; std::string message; };
    std::future<ConfigResult> config_task;
    Json config_state={{"names",Json::array()},{"busy",false},{"message",""}};
    unsigned updates{};
    double max_render{}, max_submit{};
    std::string selected_player, selected_drone_target;
    uint64_t drone_id{};
    uint64_t teleport_id{}, teleport_generation{};
    uintptr_t teleport_game_state{};
    std::optional<TeleportRequest> teleport_after_close;
    std::optional<TeleportRequest> teleport_waiting_focus;
    TeleportFocusWait teleport_focus_wait;
    HWND teleport_game{};
    bool close_wait_logged{};
    explicit Host(Application &v) : a(v), writer(v)
    {
        config_action("refresh","");
    }
    Config config()
    {
        std::lock_guard lock(a.mutex);
        return a.config;
    }
    Json settings(const Config &c)
    {
        auto data = aeris_settings(c);
        data["configs"] = config_state;
        std::lock_guard lock(a.mutex);
        if (teleport_generation != a.snapshot->generation || teleport_game_state != a.snapshot->game_state)
        {
            teleport_generation = a.snapshot->generation;
            teleport_game_state = a.snapshot->game_state;
            selected_player.clear();
            selected_drone_target.clear();
        }
        data["teleport"] = teleport_menu_data(*a.snapshot, selected_player, a.bridge.value("teleport", Json::object()));
        data["drone"] = drone_menu_data(*a.snapshot, selected_drone_target, a.drone_request ? a.bridge.value("runtime", Json::object()) : Json::object(), c);
        data["drone"]["allies"] = c.drone_allies;
        data["drone"]["speed_mps"] = c.drone_speed;
        return data;
    }
    std::wstring status()
    {
        std::lock_guard lock(a.mutex);
        if (!a.warning.empty())
            return wide(a.warning);
        if (a.snapshot->state == "incompatible_version")
            return L"Версия игры не поддерживается";
        if (a.snapshot->state == "ambiguous_process")
            return L"Открыто несколько копий игры. Закройте лишние.";
        return {};
    }
    void config_action(const std::string &action, const std::string &name)
    {
        if(config_task.valid()) return;
        config_state["busy"]=true;
        config_state["message"]="";
        const auto snapshot=config();
        config_task=std::async(std::launch::async,[root=a.root,action,name,snapshot]{
            ConfigResult result;
            try
            {
                ConfigLibrary library(root);
                if(action=="save") { library.save(name,snapshot); result.message="saved"; }
                else if(action=="load") { result.loaded=library.load(name); result.message="loaded"; }
                else if(action=="delete") { library.remove(name); result.message="deleted"; }
                result.names=library.list();
            }
            catch(const std::exception& e) { result.message=e.what(); }
            return result;
        });
        dirty=true;
    }
    void poll_configs()
    {
        if(!config_task.valid() || config_task.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        auto result=config_task.get();
        config_state["busy"]=false;
        config_state["message"]=result.message;
        // A failed operation must not discard the current list or live settings.
        if(result.message.empty() || result.message=="saved" || result.message=="loaded" || result.message=="deleted")
            config_state["names"]=result.names;
        if(result.loaded)
        {
            {
                std::lock_guard lock(a.mutex);
                a.config=*result.loaded;
                a.disarm();
                a.warning.clear();
            }
            selected_player.clear(); selected_drone_target.clear();
            teleport_after_close.reset(); teleport_waiting_focus.reset();
            save(true);
        }
        dirty=true;
    }
    void save(bool immediate = false)
    {
        writer.request(config(), immediate);
    }
    void change(const echo::MenuChange &v)
    {
        if (v.section == "@configs")
        {
            config_action(v.key,v.value.get<std::string>());
            return;
        }
        else if (v.section == "@drone")
        {
            std::lock_guard lock(a.mutex);
            if (v.key == "select") { selected_drone_target = v.value.get<std::string>(); a.drone_request.reset(); }
            else if (v.key == "stop") a.drone_request.reset();
            else if (v.key == "start") {
                a.drone_request = request_drone(*a.snapshot, v.value.get<std::string>(), ++drone_id, a.config);
                if (!a.drone_request) a.warning = "Дрон или выбранный противник недоступен";
                else {
                    a.warning.clear();
                    want_close = true;
                    open_pending = false;
                }
            }
            a.log.write("drone_user_command", {{"action", v.key}, {"armed", a.drone_request.has_value()}});
            dirty = true;
            return;
        }
        if (v.section == "@teleport")
        {
            if (v.key == "select")
                selected_player = v.value.get<std::string>();
            else if (!want_close)
            {
                std::lock_guard lock(a.mutex);
                std::string reason;
                auto request = request_teleport(*a.snapshot, v.key, v.value.get<std::string>(), ++teleport_id,
                                                Clock::now(), reason);
                if (request)
                {
                    teleport_after_close = request;
                    a.log.write("teleport_requested", {{"id", request->id},
                                                       {"kind", request->kind},
                                                       {"target", request->label},
                                                       {"generation", request->generation}});
                    want_close = true;
                }
                else
                {
                    a.warning = "Teleport: " + reason;
                    a.log.write("teleport_request_rejected", {{"reason", reason}});
                }
            }
            dirty = true;
        }
        else if (v.section == "@app")
        {
            if (v.key == "exit")
            {
                std::lock_guard lock(a.mutex);
                a.closing = true;
                want_close = true;
            }

        }
        else
        {
            {
                std::lock_guard lock(a.mutex);
                apply_aeris_change(a.config, v);
                if(v.section=="drone"&&v.key=="allies"){
                    // Editing exclusions cancels the armed request immediately.
                    a.drone_request.reset();selected_drone_target.clear();dirty=true;
                }
            }
            save();
        }
        dirty = true;
    }
    void event(const echo::MenuWindow::Event &e)
    {
        using Kind = echo::MenuWindow::Kind;
        if (e.kind == Kind::close_requested ||
            (e.kind == Kind::key && e.value == VK_ESCAPE && !e.repeat && !menu.capture_escape()))
        {
            want_close = true;
            return;
        }
        if (e.kind == Kind::focus_lost)
            return;
        if (e.kind == Kind::key || e.kind == Kind::key_up)
        {
            const auto c = config();
            if (!menu.wants_keyboard() && !menu.blocks_shortcut(e.value) && (e.value == c.menu_key || e.value == c.fly_key || e.value == c.speed_key || e.value == c.aim_key))
                return;
        }
        POINT point = e.point, origin{};
        auto kind = e.kind;
        if (kind == Kind::cursor_position && GetCursorPos(&point))
            kind = Kind::move;
        ClientToScreen(anchor, &origin);
        const int x = point.x - origin.x - (cw - menu.width()) / 2;
        const int y = point.y - origin.y - (ch - menu.height()) / 2;
        menu.input(kind, x, y, e.value);
    }
    void close(bool restore,bool force=false)
    {
        if (!force&&echo::MenuWindow::defer_close(restore, window.focused(), window.held_input()))
        {
            if (!close_wait_logged)
                a.log.write("menu_close_waiting_for_release");
            close_wait_logged = true;
            return;
        }
        close_wait_logged = false;
        HWND expected_game{};
        const bool menu_owned_focus = window.focused();
        const bool released_before_close = !window.held_input();
        {
            std::lock_guard lock(a.mutex);
            expected_game = a.snapshot->window;
        }
        const bool visible = window.hwnd() && IsWindowVisible(window.hwnd());
        const auto focus_return = window.close(restore);
        if (visible && expected_game)
        {
            DWORD game_pid{};
            const auto thread = GetWindowThreadProcessId(expected_game, &game_pid);
            GUITHREADINFO input{sizeof(input)};
            const bool queried = GetGUIThreadInfo(thread, &input) != FALSE;
            DWORD capture_pid{};
            if (queried && input.hwndCapture)
                GetWindowThreadProcessId(input.hwndCapture, &capture_pid);
            a.log.write("menu_focus_return",
                        {{"foreground_is_game", GetForegroundWindow() == expected_game},
                         {"keyboard_focus_is_game",
                          queried && (input.hwndFocus == expected_game || IsChild(expected_game, input.hwndFocus))},
                         {"mouse_capture_is_game", capture_pid != 0 && capture_pid == game_pid},
                         {"physical_input_released", released_before_close},
                         {"menu_owned_focus", menu_owned_focus},
                         {"activation_attempted", focus_return.attempted},
                         {"direct_activation_accepted", focus_return.direct_accepted},
                         {"activation_acknowledged", focus_return.activation_acknowledged},
                         {"input_link_used", focus_return.linked},
                         {"input_link_detached", focus_return.detached},
                         {"input_link_error", focus_return.link_error},
                         {"input_detach_error", focus_return.detach_error},
                         {"game_ready_before_hide", focus_return.ready_before_hide},
                         {"game_ready_after_hide", focus_return.ready_after_hide},
                         {"restore_requested", restore}});
        }
        if (visible)
            a.log.write("menu_closed");
        menu.focus(false);
        want_close = false;
        open_pending = false;
        {
            std::lock_guard lock(a.mutex);
            a.menu_open = false;
            if (teleport_after_close)
            {
                const bool eligible = restore && menu_owned_focus && expected_game &&
                    !teleport_command(*a.snapshot, *teleport_after_close, Clock::now()).is_null();
                if (eligible)
                {
                    teleport_waiting_focus = teleport_after_close;
                    teleport_game = expected_game;
                    teleport_focus_wait.arm(Clock::now(), true);
                    a.log.write("teleport_waiting_for_focus", {{"id", teleport_after_close->id}});
                }
                else
                {
                    a.warning = "Teleport: game_focus_or_context_unavailable";
                    a.log.write("teleport_cancelled",
                                {{"id", teleport_after_close->id}, {"reason", "game_focus_or_context_unavailable"}});
                }
                teleport_after_close.reset();
            }
        }
        advance_teleport_focus();
    }
    void advance_teleport_focus()
    {
        if (!teleport_waiting_focus) return;
        std::lock_guard lock(a.mutex);
        DWORD pid{};
        const auto thread = GetWindowThreadProcessId(teleport_game, &pid);
        GUITHREADINFO input{sizeof(input)};
        const auto foreground = GetForegroundWindow();
        const bool ready = foreground == teleport_game && thread && GetGUIThreadInfo(thread, &input) &&
            input.hwndActive == teleport_game &&
            (input.hwndFocus == teleport_game || IsChild(teleport_game, input.hwndFocus));
        const bool context_valid = teleport_game && IsWindow(teleport_game) && pid == a.snapshot->pid &&
            teleport_game == a.snapshot->window &&
            !teleport_command(*a.snapshot, *teleport_waiting_focus, Clock::now()).is_null();
        const bool external_focus = foreground && foreground != teleport_game;
        const auto decision = teleport_focus_wait.poll(Clock::now(), context_valid, external_focus, ready,
                                                       a.closing || open_pending || a.menu_open);
        if (decision == TeleportFocusWait::Result::waiting) return;
        if (decision == TeleportFocusWait::Result::release)
        {
            a.teleport_request = teleport_waiting_focus;
            if (a.warning.rfind("Teleport:", 0) == 0) a.warning.clear();
            a.log.write("teleport_released_after_focus",
                        {{"id", teleport_waiting_focus->id}, {"foreground_is_game", true}});
        }
        else
        {
            const std::string reason = !context_valid ? "expired_target_or_context" : external_focus ?
                "external_focus_change" : "focus_handoff_timeout_or_interrupted";
            a.warning = "Teleport: " + reason;
            a.log.write("teleport_cancelled", {{"id", teleport_waiting_focus->id}, {"reason", reason}});
        }
        teleport_waiting_focus.reset();
    }
    bool menu_visible() const { return window.hwnd() && IsWindowVisible(window.hwnd()); }

    void tick(HWND game, bool closing)
    {
        if (window.callback_failed())
            throw std::runtime_error(window.error());
        poll_configs();
        const auto c = config();
        const bool has_game_view = game && !IsIconic(game);
        const bool game_foreground = has_game_view && GetForegroundWindow() == game;
        const bool menu_focused = has_game_view && game == anchor && window.focused();
        if (menu_visible() && !menu_focused)
        {
            close(false);
            return;
        }
        const bool foreground = game_foreground || menu_focused;
        for (int key : {c.menu_key, int(VK_RSHIFT), int(VK_F9), c.fly_key, c.speed_key, c.aim_key})
        {
            bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
            bool edge = down && !keys[key];
            keys[key] = down;
            if (!edge || !foreground || closing || (menu_focused && (menu.wants_keyboard() || menu.blocks_shortcut(key))))
                continue;
            if (key == VK_F9) { std::lock_guard lock(a.mutex); a.drone_request.reset(); }
            if (key == c.menu_key || key == VK_RSHIFT)
            {
                if (menu_focused)
                    want_close = true;
                else
                    open_pending = true;
            }
            else
            {
                std::lock_guard lock(a.mutex);
                if (key == c.fly_key)
                    a.config.fly = !a.config.fly;
                if (key == c.speed_key)
                    a.config.speed = !a.config.speed;
                if (key == c.aim_key)
                    a.config.silent = !a.config.silent;
                dirty = true;
            }
        }
        advance_teleport_focus();
        if (want_close || closing)
        {
            close(true);
            return;
        }
        if (open_pending && game_foreground)
        {
            RECT client{};
            if (!GetClientRect(game, &client) || client.right < 100 || client.bottom < 100)
                return;
            anchor = game;
            cw = client.right;
            ch = client.bottom;
            last_status = status();
            // Restart before the first submitted frame so opening has no opaque flash.
            menu.focus(true);
            auto frame = menu.render(settings(c), cw, ch, "", last_status);
            if (window.open(game, frame.pixels, [this](const auto &e) { event(e); }))
            {
                menu.focus(true);
                a.log.write("menu_opened", {{"width", menu.width()}, {"height", menu.height()}, {"anchor", "game"}});
                dirty = false;
                std::lock_guard lock(a.mutex);
                a.menu_open = true;
            }
            else
                a.log.write("menu_open_error", {{"error", window.error()}});
            open_pending = false;
        }
        if (!window.focused())
            return;
        RECT client{};
        if (!IsWindow(anchor) || IsIconic(anchor) || !GetClientRect(anchor, &client) ||
            client.right < 100 || client.bottom < 100)
        {
            close(false);
            return;
        }
        window.ensure_cursor();
        window.reposition();
        if (cw != client.right || ch != client.bottom)
        {
            cw = client.right;
            ch = client.bottom;
            dirty = true;
        }
        const auto now = Clock::now();
        if (now - status_at > std::chrono::seconds(1))
        {
            status_at = now;
            auto value = status();
            dirty |= value != last_status || menu.needs_runtime_data();
            last_status = std::move(value);
        }
        if (dirty || menu.frame_due())
        {
            const auto begin = Clock::now();
            auto frame = menu.render(settings(c), cw, ch, "", last_status);
            max_render = std::max(max_render, std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
            window.update(frame.pixels);
            max_submit = std::max(max_submit, std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
            dirty = false;
            want_close |= frame.close_menu;
            for (const auto& input : frame.changes)
                change(input);
            ++updates;
            if (now - menu_log_at >= std::chrono::seconds(1))
            {
                a.log.write("menu_updates", {{"page", menu.page()}, {"updates", updates},
                    {"max_render_ms", max_render}, {"max_total_ms", max_submit}});
                updates = 0;
                max_render = max_submit = 0;
                menu_log_at = now;
            }
        }
    }
};
} // namespace
int run_ui(Application &a)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Gdi gdi;
    Host h(a);
    LauncherWindow launcher;
    {
        std::lock_guard lock(a.mutex);
        a.menu_open = false;
    }
    std::jthread renderer([&](std::stop_token stop) {
        try
        {
            GpuOverlay gpu;
            LateCamera camera;
            EspPoseHistory poses;
            auto report = Time{};
            while (!stop.stop_requested() && !a.finish)
            {
                std::shared_ptr<const Snapshot> s;
                Config c;
                bool menu;
                {
                    std::lock_guard lock(a.mutex);
                    s = a.snapshot;
                    c = a.config;
                    menu = a.menu_open;
                }
                const bool recording = c.appearance.value("recording_mode", false);
                if (menu || recording)
                {
                    gpu.hide(recording ? "recording_mode" : "menu_open");
                    std::this_thread::sleep_for(std::chrono::milliseconds(8));
                    continue;
                }
                auto project_latest = [&](const RenderFrame *drawn) -> std::optional<RenderFrame> {
                    std::shared_ptr<const Snapshot> latest;
                    std::optional<EspDisplaySample> display;
                    bool menu_or_closing;
                    {
                        std::lock_guard lock(a.mutex);
                        latest = a.snapshot;
                        menu_or_closing = a.menu_open || a.closing;
                        if (!menu_or_closing)
                            display = a.display_history.select(Clock::now());
                    }
                    if (!menu_or_closing)
                    {
                        if (const auto view = camera.read(*latest))
                        {
                            if (drawn && drawn->generation == latest->generation && drawn->sampled_at == latest->sampled &&
                                drawn->camera_at == view->at && latest->window == GetForegroundWindow())
                                return {};
                            if (display)
                            {
                                for (auto sample = display->pose_candidates.rbegin(); sample != display->pose_candidates.rend(); ++sample)
                                    poses.update(*sample, (*sample)->sampled);
                                poses.update(display->scene, std::max(display->at, display->scene->sampled));
                                return build_gpu_frame(*latest, c, *view, &poses, &*display);
                            }
                            auto frame = build_gpu_frame_header(*latest);
                            frame.valid = false;
                            frame.rejection = "awaiting_display_samples";
                            return frame;
                        }
                    }
                    auto frame = build_gpu_frame_header(*latest);
                    if (frame.valid)
                        frame.rejection = menu_or_closing ? "menu_open" : "late_camera_unavailable";
                    frame.valid = false;
                    return frame;
                };
                gpu.present(build_gpu_frame_header(*s), [&] { return *project_latest(nullptr); },
                            [&](const RenderFrame &drawn) { return project_latest(&drawn); });
                if (Clock::now() - report > std::chrono::seconds(2))
                {
                    report = Clock::now();
                    auto d = gpu.diagnostics();
                    auto data = presentation_diagnostic(d);
                    data["observed_steady_ms"] = std::chrono::duration<double,std::milli>(Clock::now().time_since_epoch()).count();
                    a.log.write("renderer", data);
                    { std::lock_guard lock(a.mutex); a.renderer = std::move(data); }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(s->valid ? 1 : 30));
            }
        }
        catch (const std::exception &e)
        {
            a.failure("renderer",e.what());
        }
        catch (...) {a.failure("renderer","unknown_cpp_exception");}
    });
    const auto started = Clock::now();
    while (!a.finish)
    {
        MSG msg{};
        for (int count = 0; count < 64 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++count)
        {
            if (launcher.process(msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        std::shared_ptr<const Snapshot> snapshot;
        bool closing, russian;
        {
            std::lock_guard lock(a.mutex);
            a.closing |= launcher.exit_requested();
            closing = a.closing;
            snapshot = a.snapshot;
            russian = a.config.appearance["language"] == "ru";
        }
        const HWND game = game_window(*snapshot);
        const bool show_launcher = !game && !closing && !h.menu_visible() &&
            a.initial_sample_complete && Clock::now() - started > std::chrono::milliseconds(750);
        if (launcher.update(show_launcher, launcher_status(*snapshot), russian))
        {
            const auto size = launcher.client_size();
            a.log.write(show_launcher ? "launcher_shown" : "launcher_hidden",
                {{"width", size.cx}, {"height", size.cy}, {"game_detected", game != nullptr}});
        }
        component_step([&]{h.tick(game, closing);},[&](const char* reason){
            a.failure("menu",reason);
            {std::lock_guard lock(a.mutex);a.drone_request.reset();a.teleport_request.reset();}
            h.teleport_after_close.reset();h.teleport_waiting_focus.reset();
            h.close(true,true);h.dirty=true;
        });
        if(a.effects_failed){std::lock_guard lock(a.mutex);if(a.closing)a.finish=true;}
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    h.close(false);
    renderer.request_stop();
    renderer.join();
    return 0;
}
Json menu_interaction_tests();
int renderer_check(const std::filesystem::path &root)
{
    try
    {
        std::filesystem::create_directories(root);
        std::filesystem::remove(root / L"renderer-error.txt");
        std::filesystem::remove(root / L"renderer-report.json");
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        Gdi gdi;
        Json report = {{"backend", "nebula_imgui_and_d3d11_directcomposition"}, {"build", FPV_BUILD}};
        if (!LicensesWindow::check(root)) throw std::runtime_error("licenses_window_fixture");
        if (!LauncherWindow::licenses_link_test()) throw std::runtime_error("launcher_licenses_link_fixture");
        report["licenses_window"]=true;
        {
            Application fixture(root/L"named-config-menu");
            Host host(fixture);
            const auto finish=[&] {
                const auto deadline=Clock::now()+std::chrono::seconds(5);
                while(host.config_task.valid() && Clock::now()<deadline)
                { host.poll_configs(); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
                if(host.config_task.valid()) throw std::runtime_error("named_config_background_timeout");
            };
            finish();
            fixture.config.appearance["language"]="en";
            fixture.config.fly_key='G'; fixture.config.aim_distance=135;
            host.change({"@configs","save","Menu fixture"}); finish();
            fixture.config.aim_distance=55; fixture.config.fly=true;
            host.change({"@configs","load","Menu fixture"}); finish();
            if(fixture.config.aim_distance!=135 || fixture.config.fly_key!='G' || fixture.config.fly ||
               host.config_state["message"]!="loaded") throw std::runtime_error("named_config_host_roundtrip");
            host.change({"@configs","save","../invalid"}); finish();
            if(host.config_state["message"]!="invalid_name" || fixture.config.aim_distance!=135)
                throw std::runtime_error("named_config_invalid_name_changed_state");
            host.change({"@configs","delete","Menu fixture"}); finish();
            if(!host.config_state["names"].empty()) throw std::runtime_error("named_config_delete");
            report["named_configurations"]={{"background_io",true},{"save_load_delete",true},{"load_disarmed",true},{"failure_preserves_state",true}};
        }

        {
            Application fixture(root / L"drone-menu-start");
            Host host(fixture);
            auto snapshot = std::make_shared<Snapshot>();
            snapshot->valid = snapshot->gameplay = true;
            snapshot->pid = 42;
            snapshot->generation = 3;
            snapshot->world = 1;
            snapshot->pc = 2;
            snapshot->local = 3;
            snapshot->game_state = 4;
            snapshot->local_team = 0;
            snapshot->drone_control = {{"ready", true}};
            Entity self, enemy;
            self.id = {3, 1, 1};
            self.self = self.alive = self.drone = true;
            enemy.id = {5, 2, 1};
            enemy.alive = true;
            enemy.team = 1;
            enemy.player_state = 6;
            snapshot->entities = {self, enemy};
            snapshot->sampled = Clock::now();
            fixture.snapshot = snapshot;
            host.change({"@drone", "start", "expired-target"});
            if (host.want_close || fixture.drone_request)
                throw std::runtime_error("drone_rejected_start_closed_menu");
            snapshot->sampled = Clock::now();
            const auto target = drone_menu_data(*snapshot, "", Json::object(), fixture.config).at("players").at(0).at(0);
            host.change({"@drone", "start", target});
            if (!host.want_close || host.open_pending || !fixture.drone_request)
                throw std::runtime_error("drone_valid_start_did_not_schedule_menu_close");
            report["drone_start_requests_menu_close"] = true;
        }
        {
            Gdiplus::Bitmap launcher(launcher_width, launcher_height, PixelFormat32bppARGB);
            {
                Gdiplus::Graphics graphics(&launcher);
                draw_launcher(graphics, launcher_width, launcher_height, LauncherStatus::waiting, true);
            }
            png(root / "launcher.png", launcher);
            const auto& glass=launcher_glass_pixels(launcher_width,launcher_height);
            if(glass.size()!=size_t(launcher_width)*launcher_height*4) throw std::runtime_error("launcher_glass_shader_missing");
            const auto* cached=glass.data();
            if(launcher_glass_pixels(launcher_width,launcher_height).data()!=cached) throw std::runtime_error("launcher_glass_cache_missed");
            report["launcher"] = {{"width", launcher_width}, {"height", launcher_height}, {"glass_shader",true}, {"cached_material",true}};
        }
        {
            NebulaRenderer nebula;
            ItemCapture controls;
            Config c;
            c.appearance["ui_scale"] = 1.;
            c.appearance["animations"] = "off";
            auto settings = aeris_settings(c);
            const std::array names{"aim", "visuals", "colors", "autopilot", "movement",
                "teleport", "configs", "appearance", "keys", "capture"};
            if (nebula.view_count() != int(names.size()))
                throw std::runtime_error("nebula_view_count");
            const Json *view_settings = &settings;
            const auto draw = [&] {
                controls.bounds.clear();
                return nebula.render(*view_settings, 1280, 800, "", L"");
            };
            for (int i = 0; i < nebula.view_count(); ++i)
            {
                nebula.select_view(i);
                draw();
                auto frame = draw();
                if (!frame.changes.empty() || frame.pixels.width != 800 || frame.pixels.height != 530)
                    throw std::runtime_error("nebula_idle_frame");
                png(root / (std::string("nebula-") + names[i] + ".png"), frame.pixels);
            }
            if(!nebula.glass_active()) throw std::runtime_error("menu_glass_shader_missing");
            const auto frosted=draw().pixels.rgba;
            auto plain=settings; plain["appearance"]["glass_strength"]=0.;
            view_settings=&plain;
            const auto flat=draw();
            if(nebula.glass_active() || flat.pixels.rgba==frosted || flat.pixels.width!=800)
                throw std::runtime_error("menu_flat_material_fallback");
            png(root/"nebula-flat-fallback.png",flat.pixels);
            view_settings=&settings; draw();
            report["glass_material"]={{"shader_rendered",true},{"plain_fallback",true},{"static_background",true}};
            auto english=settings;
            english["appearance"]["language"]="en";
            view_settings=&english;
            for(int i=0;i<nebula.view_count();++i)
            {
                nebula.select_view(i); draw();
                const auto frame=draw();
                if(!frame.changes.empty()) throw std::runtime_error("english_idle_actions");
                png(root/(std::string("nebula-en-")+names[i]+".png"),frame.pixels);
            }
            view_settings=&settings;
            auto drone_settings = settings;
            drone_settings["drone"]["ready"] = true;
            view_settings = &drone_settings;
            nebula.select_view(3);
            draw();
            const auto drone_without_status = draw().pixels.rgba;
            drone_settings["drone"]["status"] = "Autopilot status fixture";
            if (draw().pixels.rgba != drone_without_status)
                throw std::runtime_error("nebula_drone_status_visible");
            view_settings = &settings;
            using Kind = NebulaRenderer::Kind;
            const auto click = [&](int x, int y) {
                nebula.input(Kind::move, x, y, 0);
                draw();
                nebula.input(Kind::down, x, y, 0);
                if (!draw().changes.empty())
                    throw std::runtime_error("nebula_action_before_release");
                nebula.input(Kind::up, x, y, 0);
                return draw().changes;
            };
            const auto click_control=[&](const char* key) {
                const auto point=controls.center(key);
                return click(point.x,point.y);
            };
            nebula.select_view(8); draw(); draw();
            if(!click_control("fly").empty() || !nebula.capture_escape()) throw std::runtime_error("key_capture_start");
            png(root/"nebula-key-capture.png",draw().pixels);
            nebula.input(Kind::key,0,0,'G');
            const auto assigned=draw().changes;
            if(assigned.size()!=1 || assigned[0].section!="keys" || assigned[0].key!="fly" || assigned[0].value!='G' || !nebula.blocks_shortcut('G'))
                throw std::runtime_error("key_capture_assignment");
            nebula.input(Kind::key_up,0,0,'G'); draw();
            if(nebula.blocks_shortcut('G')) throw std::runtime_error("key_capture_release");
            click_control("fly"); nebula.input(Kind::key,0,0,VK_INSERT);
            if(!draw().changes.empty() || !nebula.capture_escape()) throw std::runtime_error("key_capture_duplicate");
            nebula.input(Kind::key_up,0,0,VK_INSERT); draw();
            nebula.input(Kind::key,0,0,VK_ESCAPE); draw();
            nebula.input(Kind::key_up,0,0,VK_ESCAPE); draw();
            if(nebula.capture_escape()) throw std::runtime_error("key_capture_escape");
            nebula.select_view(6); draw(); draw();
            click_control("config_name");
            if(!nebula.wants_keyboard()) throw std::runtime_error("config_name_typing");
            for(const wchar_t character:std::wstring(L"SaveOne")) nebula.input(Kind::character,0,0,character);
            draw();
            const auto save_config=click_control("config_save");
            if(save_config.size()!=1 || save_config[0].section!="@configs" || save_config[0].key!="save" || save_config[0].value!="SaveOne")
                throw std::runtime_error("config_save_binding");
            settings["configs"]["names"]=Json::array({"SaveOne"}); draw(); draw();
            const auto load_config=click_control("config_load");
            if(load_config.size()!=1 || load_config[0].section!="@configs" || load_config[0].key!="load" || load_config[0].value!="SaveOne")
                throw std::runtime_error("config_load_binding");
            png(root/"nebula-configs-populated.png",draw().pixels);
            nebula.select_view(2);
            draw();
            draw();
            if (!click_control("enemy_box_color").empty() || !nebula.capture_escape())
                throw std::runtime_error("nebula_color_picker_open");
            png(root / "nebula-color-picker.png", draw().pixels);
            nebula.input(Kind::key, 0, 0, VK_ESCAPE);
            draw();
            nebula.input(Kind::key_up, 0, 0, VK_ESCAPE);
            draw();
            if (nebula.capture_escape())
                throw std::runtime_error("nebula_color_picker_close");
            nebula.select_view(0);
            draw();
            draw();
            const auto toggle = click_control("silent_enabled");
            if (toggle.size() != 1 || toggle.front().section != "aim" ||
                toggle.front().key != "silent_enabled" || toggle.front().value != true)
                throw std::runtime_error("nebula_toggle_binding");
            // Production key event path and original sidebar navigation should agree.
            nebula.input(Kind::key, 0, 0, VK_CONTROL);
            nebula.input(Kind::key, 0, 0, '2');
            draw();
            nebula.input(Kind::key_up, 0, 0, '2');
            nebula.input(Kind::key_up, 0, 0, VK_CONTROL);
            draw();
            if (nebula.page() != 1)
                throw std::runtime_error("nebula_keyboard_navigation");
            nebula.input(Kind::key, 0, 0, VK_CONTROL);
            nebula.input(Kind::key, 0, 0, 'K');
            draw();
            nebula.input(Kind::key_up, 0, 0, 'K');
            nebula.input(Kind::key_up, 0, 0, VK_CONTROL);
            draw();
            if (!nebula.capture_escape())
                throw std::runtime_error("nebula_search_popup");
            for (const wchar_t character : std::wstring(L"Скрытие"))
                nebula.input(Kind::character, 0, 0, character);
            draw();
            nebula.input(Kind::key, 0, 0, VK_RETURN);
            draw();
            nebula.input(Kind::key_up, 0, 0, VK_RETURN);
            draw();
            const auto privacy = click_control("recording_mode");
            if (privacy.size() != 1 || privacy.front().section != "appearance" || privacy.front().key != "recording_mode")
                throw std::runtime_error("nebula_capture_privacy_binding");
            const int settings_page = nebula.page();
            nebula.select_view(0);
            draw();
            if (!click_control("nav_6").empty() || nebula.page() != settings_page)
                throw std::runtime_error("nebula_expanded_settings_shortcut");
            if (!click_control("theme").empty() || !nebula.capture_escape())
                throw std::runtime_error("nebula_theme_picker_open");
            png(root / "nebula-theme-picker.png", draw().pixels);
            nebula.input(Kind::key, 0, 0, VK_ESCAPE);
            draw();
            nebula.input(Kind::key_up, 0, 0, VK_ESCAPE);
            draw();
            if (nebula.capture_escape())
                throw std::runtime_error("nebula_theme_picker_close");
            auto animated=settings;
            animated["appearance"]["animations"]="full";
            view_settings=&animated;
            nebula.select_view(0); nebula.focus(true);
            const auto opening=draw().pixels.rgba;
            for(int i=0;i<14;++i) {std::this_thread::sleep_for(std::chrono::milliseconds(20));draw();}
            if(draw().pixels.rgba==opening) throw std::runtime_error("menu_open_animation_missing");
            animated["aim"]["silent_enabled"]=true;
            const auto switch_begin=draw().pixels.rgba;
            for(int i=0;i<14;++i) {std::this_thread::sleep_for(std::chrono::milliseconds(20));draw();}
            if(draw().pixels.rgba==switch_begin) throw std::runtime_error("switch_animation_missing");
            report["menu_animations"]={{"opening_and_page_fade",true},{"toggle_transition",true}};
            auto compact = settings;
            compact["appearance"]["layout"] = "nebula_compact";
            view_settings = &compact;
            nebula.select_view(0);
            draw();
            if (!click_control("nav_6").empty() || nebula.page() != settings_page)
                throw std::runtime_error("nebula_compact_settings_shortcut");
            compact["appearance"]["ui_scale"] = 1.4;
            auto compact_frame = nebula.render(compact, 640, 480, "", L"");
            if (compact_frame.pixels.width > 640 || compact_frame.pixels.height > 480)
                throw std::runtime_error("nebula_window_fit");
            echo::MenuWindow window;
            if (!window.hidden_window_test(nebula.render(compact, 640, 480, "", L"").pixels))
                throw std::runtime_error("nebula_window_fixture:" + window.error());
            if (!nebula.device_recovery_test(settings) || !nebula.glass_active())
                throw std::runtime_error("nebula_software_device_recovery");
            report["nebula_menu"] = {{"views", names.size()}, {"config_binding", true},
                {"keyboard_navigation", true}, {"key_capture",true}, {"key_conflict_and_escape",true}, {"bilingual_views",true}, {"named_config_actions",true}, {"search", true}, {"capture_privacy_binding", true},
                {"settings_shortcut_expanded_and_compact", true}, {"color_picker", true},
                {"drone_status_hidden", true}, {"theme_picker", true}, {"composition_fixture", true},
                {"software_device_recovery", true}, {"layered_presentation_fallback", true}};
        }
        {
            echo::Menu menu;
            Config c;
            c.appearance["ui_scale"] = 1.;
            auto settings = aeris_settings(c);
            for (int page = 0; page < 7; ++page)
            {
                menu.render(settings, 1280, 800, L"renderer fixture — no game data");
                echo::MenuChange change;
                menu.pointer_down(60, 136 + page * 55, settings, change);
                menu.pointer_up();
                if (menu.page() != page)
                    throw std::runtime_error("menu_page_input");
                auto b = menu.render(settings, 1280, 800, L"renderer fixture — no game data");
                png(root / (L"menu-" + std::to_wstring(page) + L".png"), b);
                if (page == 0)
                {
                    echo::MenuWindow window;
                    if (!window.hidden_window_test(b))
                        throw std::runtime_error("original_menu_hidden_window_fixture:" + window.error());
                    report["menu_window_fixture"] = true;
                    echo::MenuChange toggle;
                    if (!menu.pointer_down(400, 140, settings, toggle) || toggle.section != "aim" ||
                        toggle.key != "silent_enabled" || toggle.value != true)
                        throw std::runtime_error("original_toggle_binding");
                    menu.pointer_up();
                    auto enabled = c;
                    apply_aeris_change(enabled, toggle);
                    auto after = menu.render(aeris_settings(enabled), 1280, 800, L"renderer fixture — no game data");
                    echo::MenuMotion animation;
                    if (!animation.begin(b, after, 1000, 120))
                        throw std::runtime_error("original_menu_motion_begin");
                    auto composed = b;
                    echo::MenuMotion::paste(composed, animation.bounds(), animation.frame(1120));
                    if (composed.rgba != after.rgba)
                        throw std::runtime_error("original_menu_motion_destination");
                    report["toggle_and_animation_fixture"] = true;
                }
            }
            for (const auto &theme : {"midnight", "crimson_glass", "monochrome", "emerald", "violet"})
            {
                settings["appearance"]["theme"] = theme;
                auto b = menu.render(settings, 1920, 1080, L"Aeris FPV");
                png(root / (std::string("theme-") + theme + ".png"), b);
            }
            // Render the real allies view for visual inspection without showing
            // windows or sending OS input. Same menu/actions as the live UI.
            menu.select_page(6);
            settings["drone"]["allies"]=Json::array({"Алексей","Example ally"});
            menu.render(settings,1920,1080,L"renderer fixture — no game data");
            const auto tab=menu.action_rect(505);echo::MenuChange unused;
            menu.pointer_down((tab.left+tab.right)/2,(tab.top+tab.bottom)/2,settings,unused);
            png(root/L"drone-allies.png",menu.render(settings,1920,1080,L"renderer fixture — no game data"));
            report["pages"] = 7;
            report["themes"] = 5;
        }
        {
            GpuOverlay gpu;
            RenderFrame f;
            f.lines.push_back({0, 20, 30, 180, 30, 3, {1, 0, 0, 1}});
            f.texts.push_back({0, 100, 80, L"500 m", {1, 1, 1, 1}, true, true});
            f.fov_radius = 50;
            auto pixels = gpu.render_test(f, 320, 200);
            size_t opaque = 0;
            for (size_t i = 3; i < pixels.size(); i += 4)
                if (pixels[i])
                    ++opaque;
            if (opaque < 300)
                throw std::runtime_error("gpu_primitives_missing");
            if (pixels[(30 * 320 + 100) * 4 + 2] < 150)
                throw std::runtime_error("gpu_line_pixel_missing");
            report["gpu_readback_nontransparent"] = opaque;
            RenderFrame labelFrame;
            labelFrame.texts.push_back({0, 160, 100, L"СЫН ШЛЮХИ", {.92f, .96f, .98f, 1}, true, true, 14, true});
            auto smallGlyphs = gpu.render_test(labelFrame, 320, 200);
            labelFrame.texts[0].font_size = 22;
            auto largeGlyphs = gpu.render_test(labelFrame, 320, 200);
            labelFrame.texts[0].font_size = 14;
            auto smallAgain = gpu.render_test(labelFrame, 320, 200);
            auto ink = [](const auto &image) {
                size_t n = 0;
                for (size_t i = 3; i < image.size(); i += 4) if (image[i]) ++n;
                return n;
            };
            if (smallGlyphs != smallAgain || ink(smallGlyphs) < 100 || ink(largeGlyphs) <= ink(smallGlyphs) * 1.5)
                throw std::runtime_error("gpu_unicode_label_size_cache");
            for (int y = 101; y < 200; ++y)
                for (int x = 0; x < 320; ++x)
                    if (largeGlyphs[(y * 320 + x) * 4 + 3])
                        throw std::runtime_error("gpu_name_above_anchor");
            report["unicode_name_pixels"] = ink(smallGlyphs);
            report["larger_operator_pixels"] = ink(largeGlyphs);
            report["label_font_cache_and_above_anchor"] = true;
            if (!gpu.frame_capacity_test(12))
                throw std::runtime_error("gpu_capacity_resize_fixture");
            report["hidden_capacity_resize_cycles"] = 12;
            if (!gpu.moving_clear_test(12)) throw std::runtime_error("gpu_old_frame_pixels_survived");
            report["moving_buffer_clear_cycles"] = 12;
            if (!gpu.timeout_hides_test()) throw std::runtime_error("gpu_old_frame_visible_on_timeout");
            report["capacity_timeout_hides_stale_overlay"] = true;
            if(!gpu.frame_validation_test())throw std::runtime_error("gpu_invalid_focus_stale_frame_fixture");
            report["invalid_focus_minimize_late_stale_frame_checks"]=7;
            if (!gpu.late_reprojection_test()) throw std::runtime_error("gpu_late_reprojection_fixture");
            report["late_reprojection_before_present"] = true;
            if(!gpu.device_recovery_test())throw std::runtime_error("gpu_device_recovery_fixture");
            report["injected_device_reset_rebuild_readback"]=true;
            report["hidden_menu_callback_exception_isolated"]=true;
            report["hidden_menu_injected_device_reset_rebuild"]=true;
            report["feature_level"] = gpu.diagnostics().feature_level;
            if(!gpu.layered_fallback_test())throw std::runtime_error("gpu_layered_fallback_alpha_recovery_fixture");
            report["layered_fallback_same_pixels"]=true;
            report["layered_hidden_upload_clear_cycles"]=12;
            report["layered_stale_rejected_and_fullhd_resize"]=true;
            report["layered_test_readback_ms"]=gpu.diagnostics().layered_readback_ms;
            report["layered_test_update_ms"]=gpu.diagnostics().layered_update_ms;
            if (!gpu.compatibility_recovery_test())
                throw std::runtime_error("gpu_compatibility_recovery_fixture");
            report["composition_failure_selects_layered"] = true;
            report["hardware_failure_selects_warp"] = true;
            report["warp_pixels_and_hidden_layered_upload"] = true;
            report["repeated_device_errors_recover_after_cooldown"] = true;
            report["repeated_readback_stalls_select_warp"] = true;
        }
        report["interactive_menu"] = menu_interaction_tests();
        std::ofstream(root / L"renderer-report.json") << report.dump(2);
        return 0;
    }
    catch (const std::exception &e)
    {
        std::ofstream(root / L"renderer-error.txt") << e.what();
        return 1;
    }
}
} // namespace fpv
