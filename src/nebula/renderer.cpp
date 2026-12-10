#include "renderer.h"
#include "glass_material.h"
#include "graphics_failure.h"
#include "app.h"
#include "menu.h"
#include "menu/internal.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace
{
using Microsoft::WRL::ComPtr;

void Check(HRESULT result, const char* stage)
{
    if (FAILED(result))
        throw fpv::GraphicsFailure(result, stage);
}

ImGuiKey MenuKey(int key)
{
    if (key >= 'A' && key <= 'Z') return ImGuiKey(ImGuiKey_A + key - 'A');
    if (key >= '0' && key <= '9') return ImGuiKey(ImGuiKey_0 + key - '0');
    if (key >= VK_F1 && key <= VK_F12) return ImGuiKey(ImGuiKey_F1 + key - VK_F1);
    switch (key)
    {
    case VK_TAB: return ImGuiKey_Tab;
    case VK_LEFT: return ImGuiKey_LeftArrow;
    case VK_RIGHT: return ImGuiKey_RightArrow;
    case VK_UP: return ImGuiKey_UpArrow;
    case VK_DOWN: return ImGuiKey_DownArrow;
    case VK_PRIOR: return ImGuiKey_PageUp;
    case VK_NEXT: return ImGuiKey_PageDown;
    case VK_HOME: return ImGuiKey_Home;
    case VK_END: return ImGuiKey_End;
    case VK_DELETE: return ImGuiKey_Delete;
    case VK_BACK: return ImGuiKey_Backspace;
    case VK_SPACE: return ImGuiKey_Space;
    case VK_RETURN: return ImGuiKey_Enter;
    case VK_ESCAPE: return ImGuiKey_Escape;
    case VK_SHIFT:
    case VK_LSHIFT: return ImGuiKey_LeftShift;
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL: return ImGuiKey_LeftCtrl;
    default: return ImGuiKey_None;
    }
}

int Accent(const std::string& theme)
{
    if (theme == "emerald") return 2;
    if (theme == "crimson_glass") return 3;
    if (theme == "violet") return 4;
    if (theme == "monochrome") return 7;
    return 0;
}

thread_local bool hide_menu = false;
} // namespace

namespace app
{
void Minimize() { hide_menu = true; }
void Close() { menu::changes->push_back({"@app", "exit", true}); }
}

namespace fpv
{
const char* nebula_version() { return "v0.2.9"; }

struct NebulaRenderer::Impl
{
    GlassMaterial glass;
    bool glass_active{};
    ImGuiContext* ui{};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> surface, staging;
    ComPtr<ID3D11RenderTargetView> target;
    int width{}, height{};
    Time last{}, next{};
    int input_frames{};
    int accent{-1};
    bool software_device{};
    HRESULT fixture_readback_error{S_OK};

    ~Impl()
    {
        release_device();
        if (ui) ImGui::DestroyContext(ui);
    }

    void activate() const { ImGui::SetCurrentContext(ui); }

    void release_device()
    {
        if (ui) {
            activate();
            if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplDX11_Shutdown();
        }
        glass.reset();
        glass_active=false;
        if (context) context->ClearState();
        target.Reset(); surface.Reset(); staging.Reset();
        context.Reset(); device.Reset();
        width = height = 0;
    }
    void init()
    {
        if (device && ui)
            return;
        constexpr UINT flags = D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        HRESULT hr = D3D11CreateDevice(nullptr, software_device ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
            nullptr, flags, nullptr, 0,
            D3D11_SDK_VERSION, &device, nullptr, &context);
        if (FAILED(hr) && !software_device) {
            context.Reset(); device.Reset();
            software_device = true;
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0,
                D3D11_SDK_VERSION, &device, nullptr, &context);
        }
        Check(hr, "D3D11 device");
        if (!ui) {
            IMGUI_CHECKVERSION();
            ui = ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            theme::F = {};
            theme::LoadFonts();
            theme::Setup();
            menu::Init();
        }
        activate();
        if (!ImGui_ImplDX11_Init(device.Get(), context.Get()))
            throw std::runtime_error("Nebula D3D11 ImGui backend");
    }

    void resize(int w, int h)
    {
        if (w == width && h == height)
            return;
        context->OMSetRenderTargets(0, nullptr, nullptr);
        target.Reset();
        surface.Reset();
        staging.Reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = UINT(w);
        desc.Height = UINT(h);
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        Check(device->CreateTexture2D(&desc, nullptr, &surface), "render texture");
        Check(device->CreateRenderTargetView(surface.Get(), nullptr, &target), "render target");
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Check(device->CreateTexture2D(&desc, nullptr, &staging), "readback texture");
        width = w;
        height = h;
    }

    echo::Bitmap pixels()
    {
        Check(std::exchange(fixture_readback_error, S_OK), "Nebula injected readback fault");
        echo::Bitmap result{width, height, std::string(size_t(width) * height * 4, '\0')};
        context->CopyResource(staging.Get(), surface.Get());
        context->Flush();
        D3D11_MAPPED_SUBRESOURCE map{};
        const auto hr = map_graphics_readback([&] {
            return context->Map(staging.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &map);
        }, std::chrono::milliseconds(20));
        Check(hr, "readback");
        const size_t row_bytes = size_t(width) * 4;
        for (int y = 0; y < height; ++y)
            std::memcpy(result.rgba.data() + size_t(y) * row_bytes,
                static_cast<const char*>(map.pData) + size_t(y) * map.RowPitch, row_bytes);
        context->Unmap(staging.Get(), 0);
        return result;
    }
};

NebulaRenderer::NebulaRenderer() : impl_(std::make_unique<Impl>()) {}
NebulaRenderer::~NebulaRenderer() = default;

bool NebulaRenderer::glass_active() const { return impl_->glass_active; }
int NebulaRenderer::page() const { return menu::S.page; }
bool NebulaRenderer::needs_runtime_data() const { return page() == menu::Page_Drone || page() == menu::Page_Teleport; }
int NebulaRenderer::width() const { return impl_->width; }
int NebulaRenderer::height() const { return impl_->height; }
int NebulaRenderer::view_count() const { return menu::ViewCount(); }

void NebulaRenderer::select_view(int index)
{
    impl_->init();
    impl_->activate();
    menu::SetView(index);
}

void NebulaRenderer::focus(bool active)
{
    if (!impl_->ui)
        return;
    impl_->activate();
    auto& io = ImGui::GetIO();
    if (!active)
    {
        menu::CancelKeyCapture();
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
        ImGui::ClearActiveID();
        if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
            ImGui::ClosePopupToLevel(0, false);
    }
    else menu::RestartTransition();
    io.AddFocusEvent(active);
    impl_->input_frames = 2;
    impl_->next = {};
}

bool NebulaRenderer::capture_escape() const
{
    if (!impl_->ui)
        return false;
    impl_->activate();
    return menu::CapturingKey() || ImGui::GetIO().WantTextInput ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}
bool NebulaRenderer::wants_keyboard() const
{
    if (!impl_->ui) return false;
    impl_->activate();
    return menu::CapturingKey() || ImGui::GetIO().WantTextInput;
}
bool NebulaRenderer::blocks_shortcut(int key) const { return menu::BindingKeyBlocked(key); }

bool NebulaRenderer::frame_due() const { return impl_->ui && Clock::now() >= impl_->next; }

void NebulaRenderer::input(Kind kind, int x, int y, int value)
{
    if (!impl_->ui)
        return;
    impl_->activate();
    auto& io = ImGui::GetIO();
    if ((kind == Kind::key || kind == Kind::key_up) && menu::CaptureKeyInput(value, kind == Kind::key))
    {
        impl_->input_frames = 2;
        impl_->next = {};
        return;
    }
    if (kind == Kind::character && menu::CapturingKey()) return;
    switch (kind)
    {
    case Kind::move:
        io.AddMousePosEvent(float(x), float(y));
        break;
    case Kind::down:
    case Kind::up:
        io.AddMousePosEvent(float(x), float(y));
        io.AddMouseButtonEvent(0, kind == Kind::down);
        break;
    case Kind::wheel:
        io.AddMousePosEvent(float(x), float(y));
        io.AddMouseWheelEvent(0.0f, float(value) / WHEEL_DELTA);
        break;
    case Kind::released:
        io.AddMouseButtonEvent(0, false);
        break;
    case Kind::key:
    case Kind::key_up:
    {
        const auto key = MenuKey(value);
        if (key == ImGuiKey_None)
            return;
        const bool down = kind == Kind::key;
        if (key == ImGuiKey_LeftCtrl)
            io.AddKeyEvent(ImGuiMod_Ctrl, down);
        if (key == ImGuiKey_LeftShift)
            io.AddKeyEvent(ImGuiMod_Shift, down);
        io.AddKeyEvent(key, down);
        break;
    }
    case Kind::character:
        io.AddInputCharacterUTF16(ImWchar16(value));
        break;
    default:
        return;
    }
    impl_->input_frames = 2;
    impl_->next = std::min(impl_->next, impl_->last + std::chrono::milliseconds(16));
}

NebulaRenderer::Frame NebulaRenderer::render(const Json& settings, int client_width, int client_height,
    const std::string& graphics_feedback, const std::wstring& status)
{
    Frame result;
    try {
        render_once(settings, client_width, client_height, graphics_feedback, status, result);
    }
    catch (const GraphicsFailure&) {
        impl_->release_device();
        impl_->software_device = true;
        Frame recovered;
        render_once(settings, client_width, client_height, graphics_feedback, status, recovered);
        // Input was already consumed by ImGui before readback failed. Keep its
        // actions exactly once while rebuilding the visual frame on WARP.
        recovered.changes.insert(recovered.changes.begin(), result.changes.begin(), result.changes.end());
        recovered.close_menu |= result.close_menu;
        return recovered;
    }
    return result;
}

void NebulaRenderer::render_once(const Json& settings, int client_width, int client_height,
    const std::string& graphics_feedback, const std::wstring& status, Frame& result)
{
    auto& state = *impl_;
    state.init();
    state.activate();
    const auto& appearance = settings.at("appearance");
    const auto size = float(appearance.at("ui_scale").get<double>());
    const float scale = std::min({size, float(std::max(48, client_width - 48)) / 800.f,
        float(std::max(48, client_height - 48)) / 530.f});
    state.resize(int(std::lround(800 * scale)), int(std::lround(530 * scale)));
    theme::SetDpi(scale);
    const int accent = Accent(appearance.at("theme").get<std::string>());
    if (accent != state.accent)
        theme::SetAccent(accent, state.accent < 0);
    state.accent = accent;
    theme::animations = appearance.at("animations") == "full";
    theme::glow_strength = appearance.at("glass_strength").get<float>();
    menu::SetLanguage(appearance.at("language") == "ru");
    auto& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(state.width), float(state.height));
    const auto now = Clock::now();
    io.DeltaTime = state.last == Time{} ? 1.f / 60.f :
        std::clamp(std::chrono::duration<float>(now - state.last).count(), 0.001f, 0.066f);
    state.last = now;
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    menu::settings = &settings;
    menu::feedback = &graphics_feedback;
    menu::application_status = &status;
    menu::changes = &result.changes;
    menu::Render();
    menu::settings = nullptr;
    menu::feedback = nullptr;
    menu::application_status = nullptr;
    menu::changes = nullptr;
    result.close_menu = std::exchange(hide_menu, false);
    ImGui::Render();

    auto* target = state.target.Get();
    state.context->OMSetRenderTargets(1, &target, nullptr);
    const float clear[] = {theme::P.bg.x, theme::P.bg.y, theme::P.bg.z, 1.f};
    state.context->ClearRenderTargetView(target, clear);
    state.glass_active = theme::glow_strength > 0 && state.glass.draw(state.device.Get(),state.context.Get(),target,state.width,state.height,theme::glow_strength);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    result.pixels = state.pixels();

    const float delay = state.input_frames > 0 ? 0.f : menu::IdleDelay();
    state.input_frames = std::max(0, state.input_frames - 1);
    state.next = now + std::chrono::milliseconds(std::max(16, int(delay * 1000.f)));
}

bool NebulaRenderer::device_recovery_test(const Json& settings)
{
    impl_->fixture_readback_error = DXGI_ERROR_DEVICE_RESET;
    const int selected = page();
    const auto frame = render(settings, 1280, 800, "", L"");
    if (!impl_->software_device || page() != selected || frame.pixels.width != 800 ||
        frame.pixels.height != 530 || frame.pixels.rgba.size() != 800 * 530 * 4)
        return false;
    select_view(0);
    render(settings, 1280, 800, "", L"");
    input(Kind::move, 250, 132, 0);
    render(settings, 1280, 800, "", L"");
    input(Kind::down, 250, 132, 0);
    render(settings, 1280, 800, "", L"");
    input(Kind::up, 250, 132, 0);
    impl_->fixture_readback_error = DXGI_ERROR_DEVICE_RESET;
    const auto clicked = render(settings, 1280, 800, "", L"");
    return clicked.changes.size() == 1 && clicked.changes.front().section == "aim" &&
        clicked.changes.front().key == "silent_enabled" && clicked.changes.front().value == true;
}
} // namespace fpv
