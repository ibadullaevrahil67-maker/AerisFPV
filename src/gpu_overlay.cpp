#include "gpu_overlay.h"
#include "graphics_failure.h"
#include <tuple>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace fpv
{
using Microsoft::WRL::ComPtr;
namespace
{
using GpuFailure=GraphicsFailure;
void require(HRESULT h,const char* operation){if(FAILED(h))throw GpuFailure(h,operation);}
bool recoverable(HRESULT h){return recoverable_graphics(h);}
D2D1_COLOR_F color(Color c)
{
    return {c.r, c.g, c.b, c.a};
}
LRESULT CALLBACK window_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}
bool window_above(uintptr_t a, uintptr_t b)
{
    for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT))
    {
        if (w == reinterpret_cast<HWND>(a))
            return true;
        if (w == reinterpret_cast<HWND>(b))
            return false;
    }
    return false;
}
bool same_geometry(const WindowState &a, const WindowState &b)
{
    return a.hwnd == b.hwnd && a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height && a.dpi == b.dpi;
}
} // namespace
struct GpuOverlay::Impl
{
    HWND hwnd{};
    RendererDiagnostics d;
    uint64_t process_generation{}, world_generation{};
    PresentationFence fence;
    std::optional<WindowState> positioned;
    TimePoint recover_after{};
    bool recovering{};
    GraphicsRecovery recovery;
    CapacityHealth capacity_health, readback_health;
    bool layered_backend{},fallback_pending{},software_device{},software_pending{};
    TimePoint next_software_frame{};
    ComPtr<ID3D11Texture2D> layered_texture,layered_staging;
    HDC layered_dc{};HBITMAP layered_dib{};HGDIOBJ layered_previous{};void* layered_bits{};
    void release_layered_pixels(){
        if(layered_dc&&layered_previous)SelectObject(layered_dc,layered_previous);
        if(layered_dib)DeleteObject(layered_dib);
        if(layered_dc)DeleteDC(layered_dc);
        layered_dc=nullptr;layered_dib=nullptr;layered_previous=nullptr;layered_bits=nullptr;
    }
    void select_layered_backend(bool software, const char* reason)
    {
        release_device();
        layered_backend = true;
        software_device = software;
        fallback_pending = software_pending = false;
        recovery = {};
        ++d.backend_switches;
        d.presentation_backend = software ? "aeris_warp_layered" : "aeris_d3d11_layered";
        d.software_device = software;
        d.fallback_reason = reason;
        d.maximum_frame_latency = 0;
    }
    void activate_layered_backend()
    {
        if (layered_backend) return;
        select_layered_backend(false, "repeated_dxgi_capacity_timeout");
        initialize();
    }
    TimePoint display_observed_at{};
    void observe_display()
    {
        if(!swap)return;
        const auto now = Clock::now();
        if (display_observed_at != TimePoint{} && now - display_observed_at < std::chrono::milliseconds(250))
            return;
        display_observed_at = now;
        // Submission count is not screen FPS. These are actual own-swapchain
        // display statistics when supported, never the game's display time.
        UINT submitted{};
        if (SUCCEEDED(swap->GetLastPresentCount(&submitted)))
            d.submitted_present_id = submitted;
        DXGI_FRAME_STATISTICS frame{};
        const auto result = swap->GetFrameStatistics(&frame);
        d.frame_statistics_result = result;
        if (SUCCEEDED(result))
        {
            d.displayed_present_id = frame.PresentCount;
            d.display_refresh_count = frame.PresentRefreshCount;
            d.display_sync_refresh_count = frame.SyncRefreshCount;
            d.display_sync_qpc = frame.SyncQPCTime.QuadPart;
        }
        DWM_TIMING_INFO timing{};
        timing.cbSize = sizeof(timing);
        LARGE_INTEGER frequency{};
        if (SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &timing)) && QueryPerformanceFrequency(&frequency) &&
            frequency.QuadPart > 0)
        {
            d.compositor_refresh_ms = 1000. * timing.qpcRefreshPeriod / frequency.QuadPart;
            d.compositor_pending_frames = timing.cFramesPending;
        }
    }
    bool acquire_capacity()
    {
        if(layered_backend)return true;
        if (capacity_acquired)
            return true;
        const auto start = Clock::now();
        const auto ready = WaitForSingleObjectEx(frame_ready, 20, FALSE);
        d.capacity_wait_ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (ready == WAIT_TIMEOUT)
        {
            ++d.capacity_timeouts;
            fallback_pending=capacity_health.timeout(Clock::now());
            return false;
        }
        if (ready != WAIT_OBJECT_0)
            throw std::runtime_error("Frame capacity wait");
        return capacity_acquired = true;
    }
    void ensure_layer(uintptr_t game)
    {
        if (!window_above(reinterpret_cast<uintptr_t>(hwnd), game))
        {
            if (!SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                              SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER))
                throw std::runtime_error("Overlay layer restoration");
            ++d.restack_calls;
        }
        d.above_game = window_above(reinterpret_cast<uintptr_t>(hwnd), game);
    }
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> immediate;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<IDXGISwapChain2> latency_swap;
    HANDLE frame_ready{};
    bool capacity_acquired{};
    ComPtr<IDCompositionDevice> composition;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<ID2D1Factory1> factory;
    ComPtr<ID2D1Device> drawing_device;
    ComPtr<ID2D1DeviceContext> context;
    ComPtr<ID2D1Bitmap1> bitmap;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<IDWriteFactory> writing;
    ComPtr<IDWriteTextFormat> text;
    std::map<std::tuple<std::wstring, bool, float>, ComPtr<IDWriteTextLayout>> labels;
    ComPtr<ID2D1Bitmap1> menu_bitmap;
    MenuPtr menu;
    ~Impl()
    {
        release_device();
    }
    void release_device()
    {
        if (context)
            context->SetTarget(nullptr);
        if (bitmap)
            ++d.buffer_releases;
        bitmap.Reset();
        layered_texture.Reset();layered_staging.Reset();release_layered_pixels();
        menu_bitmap.Reset();
        menu.reset();
        brush.Reset();
        labels.clear();
        text.Reset();
        writing.Reset();
        context.Reset();
        drawing_device.Reset();
        factory.Reset();
        if (target)
            target->SetRoot(nullptr);
        if (visual)
            visual->SetContent(nullptr);
        if (composition)
            composition->Commit();
        visual.Reset();
        target.Reset();
        composition.Reset();
        if (frame_ready)
            CloseHandle(frame_ready);
        frame_ready = nullptr;
        capacity_acquired = false;
        capacity_health = readback_health = {};
        next_software_frame = {};
        latency_swap.Reset();
        swap.Reset();
        display_observed_at = {};
        d.submitted_present_id = d.displayed_present_id = d.display_sync_qpc = 0;
        if (immediate)
        {
            immediate->ClearState();
            immediate->Flush();
        }
        immediate.Reset();
        device.Reset();
        if (hwnd)
        {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        positioned.reset();
        d.width = d.height = 0;
        d.overlay_hwnd = 0;
        d.above_game = false;
    }
    void lose_device(HRESULT hr, bool initializing = false)
    {
        if (!recoverable(hr) && !initializing)
            throw GpuFailure(hr, "Unrecoverable renderer error");
        ++d.device_errors;
        d.last_device_error = hr;
        const bool retry = recovery.failure();
        auto delay = std::chrono::milliseconds(100 * std::min(recovery.attempts(), 3u));
        if (initializing && !recoverable(hr) && !software_device)
        {
            const bool software = layered_backend;
            select_layered_backend(software, software ? "hardware_initialization_failed" : "composition_initialization_failed");
        }
        else if (!retry)
        {
            if (!software_device)
                select_layered_backend(true, "repeated_graphics_device_failure");
            else
                delay = std::chrono::seconds(5);
        }
        release_device();
        recovering = true;
        recover_after = Clock::now() + delay;
    }
    void initialize()
    {
        if (bitmap && text && (layered_backend||composition))
            return;
        if (device || hwnd)
            release_device();
        // Thread-local awareness keeps launcher DPI/layout behavior unchanged.
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = window_proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"AerisExternalOverlay";
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Overlay window class");
        hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                                   (layered_backend?0:WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED,
                               wc.lpszClassName, L"Aeris external renderer", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                               wc.hInstance, nullptr);
        if (!hwnd)
            throw std::runtime_error("Overlay window creation");
        // Register a conventional layered host as well as the GPU composition
        // tree, so fullscreen optimizations can recognize the overlay window.
        // Alpha is retained per pixel in the premultiplied composition surface.
        if (!layered_backend&&!SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA))
            throw std::runtime_error("Overlay layered host");
        d.overlay_hwnd = reinterpret_cast<uintptr_t>(hwnd);
        D3D_FEATURE_LEVEL level{};
        D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1};
        require(D3D11CreateDevice(nullptr, software_device ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
                                  nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                  2, D3D11_SDK_VERSION, &device, &level, &immediate),
                software_device ? "D3D11CreateDevice WARP" : "D3D11CreateDevice hardware");
        d.feature_level = level;
        ComPtr<IDXGIDevice> dxgi;
        require(device.As(&dxgi), "DXGI device");
        ComPtr<IDXGIAdapter> adapter;
        require(dxgi->GetAdapter(&adapter), "DXGI adapter");
        DXGI_ADAPTER_DESC description{};
        if(SUCCEEDED(adapter->GetDesc(&description))){d.adapter_description=description.Description;d.vendor_id=description.VendorId;d.device_id=description.DeviceId;}
        if(!layered_backend){
        ComPtr<IDXGIFactory2> dxgi_factory;
        require(adapter->GetParent(IID_PPV_ARGS(&dxgi_factory)), "DXGI factory");
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 1;
        sd.Height = 1;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        require(dxgi_factory->CreateSwapChainForComposition(device.Get(), &sd, nullptr, &swap),
                "Own composition swapchain");
        require(swap.As(&latency_swap), "Latency swapchain");
        require(latency_swap->SetMaximumFrameLatency(1), "Maximum frame latency");
        frame_ready = latency_swap->GetFrameLatencyWaitableObject();
        if (!frame_ready)
            throw std::runtime_error("Frame capacity event");
        d.maximum_frame_latency = 1;
        require(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition)), "DCompositionCreateDevice");
        require(composition->CreateTargetForHwnd(hwnd, TRUE, &target), "Composition window target");
        require(composition->CreateVisual(&visual), "Composition visual");
        require(visual->SetContent(swap.Get()), "Composition content");
        require(target->SetRoot(visual.Get()), "Composition root");
        require(composition->Commit(), "Composition commit");
        }
        require(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&factory)), "D2D factory");
        require(factory->CreateDevice(dxgi.Get(), &drawing_device), "D2D device");
        require(drawing_device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context), "D2D context");
        context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        require(context->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &brush), "D2D brush");
        require(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                    reinterpret_cast<IUnknown **>(writing.GetAddressOf())),
                "DWrite factory");
        require(writing->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                          DWRITE_FONT_STRETCH_NORMAL, 14, L"en-us", &text),
                "DWrite format");
        require(text->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "DWrite no wrap");
        labels.clear();
        resize(1, 1);
        ++d.device_generation;
        if (recovering)
        {
            ++d.device_recoveries;
            recovering = false;
        }
    }
    void resize(unsigned w, unsigned h)
    {
        if (w == d.width && h == d.height && bitmap)
            return;
        context->SetTarget(nullptr);
        if (bitmap)
            ++d.buffer_releases;
        bitmap.Reset();
        immediate->ClearState();
        immediate->Flush();
        layered_texture.Reset();layered_staging.Reset();release_layered_pixels();
        ComPtr<IDXGISurface> surface;
        if(layered_backend){
            D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=1;
            desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
            desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            require(device->CreateTexture2D(&desc,nullptr,&layered_texture),"Layered offscreen texture");
            require(layered_texture.As(&surface),"Layered offscreen surface");
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            require(device->CreateTexture2D(&desc,nullptr,&layered_staging),"Layered staging texture");
            BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=LONG(w);
            info.bmiHeader.biHeight=-LONG(h);info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
            layered_dc=CreateCompatibleDC(nullptr);
            if(!layered_dc)throw std::runtime_error("Layered memory DC");
            layered_dib=CreateDIBSection(layered_dc,&info,DIB_RGB_COLORS,&layered_bits,nullptr,0);
            if(!layered_dib||!layered_bits)throw std::runtime_error("Layered DIB section");
            layered_previous=SelectObject(layered_dc,layered_dib);
            if(!layered_previous||layered_previous==HGDI_ERROR)throw std::runtime_error("Layered select DIB");
            ++d.layered_buffer_creations;
        }else{
            require(swap->ResizeBuffers(2,w,h,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT),"ResizeBuffers");
            require(swap->GetBuffer(0,IID_PPV_ARGS(&surface)),"Composition buffer");
        }
        auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        require(context->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap), "Composition bitmap");
        context->SetTarget(bitmap.Get());
        context->SetDpi(96, 96);
        d.width = w;
        d.height = h;
        ++d.buffer_creations;
    }
    void draw(const RenderFrame &f)
    {
        context->BeginDraw();
        context->Clear(D2D1::ColorF(0, 0, 0, 0));
        for (const auto &l : f.lines)
        {
            if (!std::isfinite(l.x1) || !std::isfinite(l.y1) || !std::isfinite(l.x2) || !std::isfinite(l.y2) ||
                !std::isfinite(l.width) || l.width <= 0 || l.width > 32)
                continue;
            brush->SetColor(color(l.color));
            context->DrawLine({l.x1, l.y1}, {l.x2, l.y2}, brush.Get(), l.width);
        }
        for (const auto &t : f.texts)
        {
            if (t.text.empty() || t.text.size() > 256 || !std::isfinite(t.x) || !std::isfinite(t.y) ||
                !std::isfinite(t.font_size) || t.font_size < 8 || t.font_size > 40)
                continue;
            const auto key = std::tuple{t.text, t.outlined, t.font_size};
            if (!labels.contains(key))
            {
                if (labels.size() >= 256)
                    labels.clear();
                ComPtr<IDWriteTextLayout> layout;
                require(writing->CreateTextLayout(t.text.c_str(), UINT32(t.text.size()), text.Get(), 2048, 64, &layout),
                        "DWrite label layout");
                require(layout->SetFontSize(t.font_size, {0, UINT32(t.text.size())}), "DWrite label size");
                if (t.outlined)
                    require(layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, UINT32(t.text.size())}),
                            "DWrite distance weight");
                labels.emplace(key, std::move(layout));
            }
            const auto &layout = labels.at(key);
            DWRITE_TEXT_METRICS metrics{};
            require(layout->GetMetrics(&metrics), "DWrite label metrics");
            const float padding = t.outlined ? 1.f : 4.f;
            const float width = std::ceil(metrics.widthIncludingTrailingWhitespace) + padding * 2,
                        height = std::ceil(metrics.height) + (t.outlined ? 2.f : 4.f);
            const float x =
                std::clamp(t.centered ? t.x - width * .5f : t.x, 0.f, std::max(0.f, float(d.width) - width));
            const float y = std::clamp(t.above ? t.y - height : t.y, 0.f, std::max(0.f, float(d.height) - height));
            const D2D1_POINT_2F origin{x + padding, y + (t.outlined ? 1.f : 2.f)};
            brush->SetColor(D2D1::ColorF(.05f, .05f, .05f));
            if (t.outlined)
            {
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (dx || dy)
                            context->DrawTextLayout({origin.x + dx, origin.y + dy}, layout.Get(), brush.Get());
            }
            else
                context->FillRectangle(D2D1::RectF(x, y, x + width, y + height), brush.Get());
            brush->SetColor(color(t.color));
            context->DrawTextLayout(origin, layout.Get(), brush.Get());
        }
        if (std::isfinite(f.fov_radius) && f.fov_radius > 0 && f.fov_radius <= 1e7)
        {
            brush->SetColor(D2D1::ColorF(.86f, .27f, .33f));
            context->DrawEllipse(
                D2D1::Ellipse({d.width * .5f, d.height * .5f}, float(f.fov_radius), float(f.fov_radius)), brush.Get(),
                2);
        }
        if (f.menu && f.menu->width <= d.width && f.menu->height <= d.height)
        {
            if (menu != f.menu)
            {
                const auto &m = *f.menu;
                if (m.width < 1 || m.height < 1 || m.width > 2048 || m.height > 2048 ||
                    m.rgba.size() != size_t(m.width) * m.height * 4)
                    throw std::runtime_error("Invalid immutable menu buffer");
                std::vector<unsigned char> bgra(m.rgba.size());
                for (size_t i = 0; i < bgra.size(); i += 4)
                {
                    unsigned a = static_cast<unsigned char>(m.rgba[i + 3]);
                    bgra[i] = static_cast<unsigned char>(static_cast<unsigned char>(m.rgba[i + 2]) * a / 255);
                    bgra[i + 1] = static_cast<unsigned char>(static_cast<unsigned char>(m.rgba[i + 1]) * a / 255);
                    bgra[i + 2] = static_cast<unsigned char>(static_cast<unsigned char>(m.rgba[i]) * a / 255);
                    bgra[i + 3] = static_cast<unsigned char>(a);
                }
                menu_bitmap.Reset();
                require(context->CreateBitmap(D2D1::SizeU(m.width, m.height), bgra.data(), m.width * 4,
                                              D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                                                                      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                                                        D2D1_ALPHA_MODE_PREMULTIPLIED)),
                                              &menu_bitmap),
                        "Menu bitmap");
                menu = f.menu;
            }
            float x = float((d.width - menu->width) / 2), y = float((d.height - menu->height) / 2);
            context->DrawBitmap(menu_bitmap.Get(), D2D1::RectF(x, y, x + menu->width, y + menu->height));
        }
        require(context->EndDraw(), "External render EndDraw");
        ++d.drawn;
    }
    void readback_timeout(TimePoint now)
    {
        ++d.readback_timeouts;
        software_pending = !software_device && readback_health.timeout(now);
    }
    bool upload_layered(const RenderFrame &frame,bool reveal=true)
    {
        const auto begin=Clock::now();
        immediate->CopyResource(layered_staging.Get(),layered_texture.Get());
        immediate->Flush();
        D3D11_MAPPED_SUBRESOURCE mapped{};
        // A blocking Map can stall the entire renderer behind a saturated driver.
        // Poll briefly, then discard this frame and let the next iteration recover.
        const auto result = map_graphics_readback([&] {
            return immediate->Map(layered_staging.Get(), 0, D3D11_MAP_READ,
                                  D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
        }, std::chrono::milliseconds(8));
        if (result == DXGI_ERROR_WAIT_TIMEOUT)
        {
            readback_timeout(Clock::now());
            d.layered_readback_ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
            return false;
        }
        require(result, "Layered GPU map");
        GdiFlush();
        for(unsigned row=0;row<d.height;++row)
            std::memcpy(static_cast<unsigned char*>(layered_bits)+size_t(row)*d.width*4,
                static_cast<unsigned char*>(mapped.pData)+size_t(row)*mapped.RowPitch,size_t(d.width)*4);
        immediate->Unmap(layered_staging.Get(),0);
        d.layered_readback_ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
        // Never extend the lifetime of a submitted camera/entity image just to
        // keep the fallback visible. Readback is included in the same deadline.
        if(!frame.valid||!frame.window.focused||frame.window.minimized||
           !fresh(frame.sampled_at,Clock::now(),std::chrono::milliseconds(50))||
           !fresh(frame.camera_at,Clock::now(),std::chrono::milliseconds(50)))return false;
        POINT destination{frame.window.x,frame.window.y},source{};SIZE size{LONG(d.width),LONG(d.height)};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};const auto update=Clock::now();
        if(!UpdateLayeredWindow(hwnd,nullptr,&destination,&size,layered_dc,&source,0,&blend,ULW_ALPHA))
            throw std::runtime_error("Layered alpha update error="+std::to_string(GetLastError()));
        if(reveal)ShowWindow(hwnd,SW_SHOWNOACTIVATE);
        ++d.layered_submissions;
        d.layered_update_ms=std::chrono::duration<double,std::milli>(Clock::now()-update).count();
        return true;
    }
    std::vector<unsigned char> readback()
    {
        ComPtr<ID3D11Texture2D> back;
        if(layered_backend)back=layered_texture;
        else require(swap->GetBuffer(0, IID_PPV_ARGS(&back)), "Readback buffer");
        D3D11_TEXTURE2D_DESC desc{};
        back->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        require(device->CreateTexture2D(&desc, nullptr, &staging), "Readback staging");
        immediate->CopyResource(staging.Get(), back.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        require(immediate->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Readback map");
        std::vector<unsigned char> out(size_t(d.width) * d.height * 4);
        for (unsigned y = 0; y < d.height; ++y)
            std::memcpy(out.data() + size_t(y) * d.width * 4,
                        static_cast<unsigned char *>(mapped.pData) + size_t(y) * mapped.RowPitch, size_t(d.width) * 4);
        immediate->Unmap(staging.Get(), 0);
        return out;
    }
};

Json presentation_diagnostic(const RendererDiagnostics &d)
{
    return {{"backend",d.presentation_backend},{"presented",d.presented},{"render_ms",d.render_ms},
            {"camera_age_ms",d.camera_age_ms},{"entity_age_ms",d.projection_age_ms},
            {"late_camera_updates",d.late_updates},{"capacity_wait_ms",d.capacity_wait_ms},
            {"capacity_timeouts",d.capacity_timeouts},{"device_errors",d.device_errors},
            {"reprojected_frames",d.reprojected_frames},
            {"aligned_view_age_ms",d.aligned_view_age_ms},
            {"backend_switches",d.backend_switches},{"fallback_reason",d.fallback_reason},
            {"software_device",d.software_device},{"readback_timeouts",d.readback_timeouts},
            {"present_busy",d.present_busy},
            {"layered_submissions",d.layered_submissions},{"layered_buffer_creations",d.layered_buffer_creations},
            {"layered_readback_ms",d.layered_readback_ms},{"layered_update_ms",d.layered_update_ms},
            {"maximum_frame_latency",d.maximum_frame_latency},{"submitted_present_id",d.submitted_present_id},
            {"frame_statistics_result",d.frame_statistics_result},{"displayed_present_id",d.displayed_present_id},
            {"display_sync_qpc",d.display_sync_qpc},{"compositor_refresh_ms",d.compositor_refresh_ms},
            {"compositor_pending_frames",d.compositor_pending_frames},{"hide_reasons",d.hide_reasons},
            {"device_generation",d.device_generation},{"device_recoveries",d.device_recoveries},
            {"last_device_error",d.last_device_error},{"feature_level",d.feature_level},
            {"vendor_id",d.vendor_id},{"device_id",d.device_id},
            {"invalid_frames",d.invalid_frames},{"inactive_windows",d.inactive_windows},{"stale_frames",d.stale},
            {"viewport",{d.width,d.height}},
            {"hidden",d.hidden},{"last_hide_reason",d.last_hide_reason},{"last_snapshot_state",d.last_snapshot_state},
            {"last_hidden_sample_age_ms",d.last_hidden_sample_age_ms},{"last_hidden_camera_age_ms",d.last_hidden_camera_age_ms},
            {"last_foreground_pid",d.last_foreground_pid},
            {"timing_scope",d.presentation_backend=="aeris_d3d11_dcomp"?"own_swapchain_only_not_game_display_latency":"own_layered_submissions_only_not_game_display_latency"}};
}
GpuOverlay::GpuOverlay() : impl_(std::make_unique<Impl>())
{
}
GpuOverlay::~GpuOverlay() = default;
void GpuOverlay::hide(const char* reason)
{
    if (impl_->hwnd && IsWindowVisible(impl_->hwnd))
        ShowWindow(impl_->hwnd, SW_HIDE);
    ++impl_->d.hidden;
    if(reason){++impl_->d.hide_reasons[reason];impl_->d.last_hide_reason=reason;}
}
RendererDiagnostics GpuOverlay::diagnostics() const
{
    return impl_->d;
}
void GpuOverlay::present(RenderFrame frame, std::function<RenderFrame()> late,
                         std::function<std::optional<RenderFrame>(const RenderFrame &)> revise)
{
    auto &p = *impl_;
    auto begin = Clock::now();
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    auto record_hidden=[&](const std::string &reason){
        hide(reason.c_str());
        p.d.last_snapshot_state=frame.snapshot_state;
        const auto now=Clock::now();
        p.d.last_hidden_sample_age_ms=frame.sampled_at==Time{}?-1.:std::chrono::duration<double,std::milli>(now-frame.sampled_at).count();
        p.d.last_hidden_camera_age_ms=frame.camera_at==Time{}?-1.:std::chrono::duration<double,std::milli>(now-frame.camera_at).count();
        DWORD foregroundPid{};GetWindowThreadProcessId(GetForegroundWindow(),&foregroundPid);p.d.last_foreground_pid=foregroundPid;
    };
    auto invalid_reason=[&]()->std::string {
        return !frame.valid?(!frame.rejection.empty()?frame.rejection:"invalid_game_frame"):
            !frame.window.focused?"game_not_foreground":frame.window.minimized?"game_minimized":"expired_snapshot";
    };
    auto eligible = [&] {
        if (frame.valid && frame.window.focused && !frame.window.minimized &&
            fresh(frame.sampled_at, Clock::now(), std::chrono::milliseconds(50)))
            return true;
        record_hidden(invalid_reason());
        ++p.d.invalid_frames;
        if (!frame.window.focused || frame.window.minimized)
            ++p.d.inactive_windows;
        else if (frame.valid)
            ++p.d.stale;
        return false;
    };
    bool initializing = false;
    try
    {
        // The cheap seed can expire while waiting for this thread. Give the
        // independent current camera/snapshot provider a chance before hiding.
        // The same freshness/context guards apply to its returned frame.
        if(late&&(!frame.valid||!fresh(frame.sampled_at,Clock::now(),std::chrono::milliseconds(50))||
                  !fresh(frame.camera_at,Clock::now(),std::chrono::milliseconds(50)))){
            frame=late();++p.d.late_updates;
        }
        if (!eligible())
            return;
        if (p.recovering && Clock::now() < p.recover_after)
            return;
        initializing = true;
        if (p.software_pending)
            p.select_layered_backend(true, "repeated_gpu_readback_timeout");
        else if (p.fallback_pending)
            p.select_layered_backend(false, "repeated_dxgi_capacity_timeout");
        p.initialize();
        initializing = false;
        if (p.software_device && Clock::now() < p.next_software_frame)
            return;
        if (!p.acquire_capacity())
        {
            // Do not leave old camera-projected labels visible under GPU pressure.
            record_hidden("frame_capacity_timeout");
            return;
        }
        // Preserve Aeris's late-latch principle after the frame-capacity wait.
        if (late)
        {
            frame = late();
            ++p.d.late_updates;
        }
        if (!eligible())
            return;
        auto draw = [&] {
            const auto &w = frame.window;
            if (!p.positioned || !same_geometry(*p.positioned, w))
            {
                if (!SetWindowPos(p.hwnd, HWND_TOPMOST, w.x, w.y, w.width, w.height, SWP_NOACTIVATE | SWP_NOOWNERZORDER))
                    throw std::runtime_error("overlay_position");
                p.positioned = w;
                ++p.d.set_window_pos_calls;
            }
            p.resize(w.width, w.height);
            p.draw(frame);
            p.ensure_layer(w.hwnd);
        };
        draw();
        if (revise)
        {
            if (auto updated = revise(frame))
            {
                frame = std::move(*updated);
                if (!eligible())
                    return;
                draw();
                ++p.d.reprojected_frames;
            }
        }
        const auto ready = Clock::now();
        if (!fresh(frame.camera_at, ready, std::chrono::milliseconds(50)) ||
            !fresh(frame.sampled_at, ready, std::chrono::milliseconds(50))) {
            record_hidden("expired_after_draw"); ++p.d.stale; return;
        }
        p.d.camera_age_ms = std::chrono::duration<double, std::milli>(ready - frame.camera_at).count();
        p.d.projection_age_ms = std::chrono::duration<double, std::milli>(ready - frame.sampled_at).count();
        p.d.aligned_view_age_ms = frame.display_sample_at == Time{} ? 0. :
            std::chrono::duration<double, std::milli>(ready - frame.display_sample_at).count();
        if(p.layered_backend){
            const auto timeouts = p.d.readback_timeouts;
            if (!p.upload_layered(frame)) {
                if (p.d.readback_timeouts != timeouts)
                    record_hidden("gpu_readback_timeout");
                else {
                    record_hidden("expired_after_readback");
                    ++p.d.stale;
                }
                return;
            }
        }else{
            ShowWindow(p.hwnd, SW_SHOWNOACTIVATE);
            const auto result = p.swap->Present(0, DXGI_PRESENT_DO_NOT_WAIT);
            if (result == DXGI_ERROR_WAS_STILL_DRAWING) {
                ++p.d.present_busy;
                p.fallback_pending = p.capacity_health.timeout(Clock::now());
                record_hidden("present_queue_busy");
                return;
            }
            require(result, "External Present");
            p.capacity_acquired=false;
        }
        ++p.d.presented;
        if (p.software_device)
            p.next_software_frame = Clock::now() + std::chrono::milliseconds(16);
        p.recovery.success(Clock::now());
        p.observe_display();
        p.d.render_ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    }
    catch (const GpuFailure &e)
    {
        hide();
        if (recoverable(e.code) || initializing)
            p.lose_device(e.code, initializing);
        else
            throw;
    }
}
std::vector<unsigned char> GpuOverlay::render_test(const RenderFrame &f, int w, int h)
{
    if (w <= 0 || h <= 0 || w > 7680 || h > 4320)
        throw std::runtime_error("test_size");
    auto &p = *impl_;
    p.initialize();
    p.resize(w, h);
    p.draw(f);
    return p.readback();
}
bool GpuOverlay::frame_capacity_test(unsigned cycles)
{
    if (!cycles || cycles > 100)
        throw std::runtime_error("cycles");
    auto &p = *impl_;
    p.initialize();
    DWORD affinity{};
    if (!GetWindowDisplayAffinity(p.hwnd, &affinity) || affinity != WDA_NONE)
        throw std::runtime_error("Overlay window must allow normal capture");
    RenderFrame f;
    for (unsigned i = 0; i < cycles; ++i)
    {
        if (!p.acquire_capacity())
            return false;
        p.resize(80 + i % 3 * 16, 80 + i % 3 * 16);
        p.draw(f);
        require(p.swap->Present(0, 0), "Hidden test Present");
        p.capacity_acquired = false;
    }
    return !IsWindowVisible(p.hwnd) && !p.d.capacity_timeouts;
}
bool GpuOverlay::moving_clear_test(unsigned cycles)
{
    if (!cycles || cycles > 16) throw std::runtime_error("moving clear cycles");
    auto &p = *impl_; p.initialize(); p.resize(320, 200);
    for (unsigned i=0;i<cycles;++i) {
        if (!p.acquire_capacity()) return false;
        const int x=20+int(i)*16;
        RenderFrame frame;
        frame.lines.push_back({0,float(x),30,float(x+6),30,3,{1,0,0,1}});
        p.draw(frame);
        const auto pixels=p.readback();
        if (pixels[(30*320+x+2)*4+3] < 100) return false;
        for (unsigned old=0;old<i;++old)
            if (pixels[(30*320+20+old*16+2)*4+3] != 0) return false;
        require(p.swap->Present(0,0),"Moving clear test Present");p.capacity_acquired=false;
    }
    return !IsWindowVisible(p.hwnd);
}
bool GpuOverlay::frame_validation_test()
{
    auto &p=*impl_;p.initialize();
    const auto drawn=p.d.drawn,submitted=p.d.presented;
    bool lateCalled=false;
    RenderFrame invalidSeed;
    present(invalidSeed,[&]{lateCalled=true;return invalidSeed;});
    if(!lateCalled)throw std::runtime_error("invalid_seed_skipped_current_camera_acquisition");
    RenderFrame frame;frame.window={reinterpret_cast<uintptr_t>(p.hwnd),0,0,80,80,96,true,false};
    frame.sampled_at=frame.camera_at=Clock::now();
    present(frame); // invalid acquisition
    frame.valid=true;frame.window.focused=false;present(frame);
    frame.window.focused=true;frame.window.minimized=true;present(frame);
    frame.window.minimized=false;frame.sampled_at=Clock::now()-std::chrono::seconds(1);present(frame);
    frame.sampled_at=frame.camera_at=Clock::now();
    present(frame,[&]{auto late=frame;late.valid=false;return late;});
    const bool rejected=p.d.drawn==drawn&&p.d.presented==submitted&&!IsWindowVisible(p.hwnd);
    frame.sampled_at=Clock::now();frame.camera_at=Clock::now()-std::chrono::seconds(1);
    present(frame); // fresh acquisition with expired camera must be rejected after draw.
    return rejected&&p.d.drawn==drawn+1&&p.d.presented==submitted&&!IsWindowVisible(p.hwnd)&&
        p.d.hide_reasons["invalid_game_frame"]>=2&&p.d.hide_reasons["game_not_foreground"]>0&&
        p.d.hide_reasons["game_minimized"]>0&&p.d.hide_reasons["expired_snapshot"]>0&&p.d.hide_reasons["expired_after_draw"]>0;
}
bool GpuOverlay::device_recovery_test()
{
    auto &p=*impl_;p.initialize();
    const auto generation=p.d.device_generation;
    p.lose_device(DXGI_ERROR_DEVICE_RESET);p.recover_after=Clock::now();p.initialize();
    RenderFrame frame;frame.lines.push_back({0,10,20,60,20,3,{1,0,0,1}});
    p.resize(80,80);p.draw(frame);const auto pixels=p.readback();
    return !IsWindowVisible(p.hwnd)&&p.d.device_generation==generation+1&&p.d.device_recoveries>0&&pixels[(20*80+30)*4+3]>100;
}
bool GpuOverlay::late_reprojection_test()
{
    auto &p = *impl_;
    p.initialize();
    RenderFrame first;
    first.valid = true;
    first.window = {reinterpret_cast<uintptr_t>(p.hwnd), 0, 0, 80, 80, 96, true, false};
    first.sampled_at = first.camera_at = Clock::now();
    first.lines.push_back({0, 10, 20, 50, 20, 3, {1, 0, 0, 1}});
    const auto drawn = p.d.drawn, presented = p.d.presented, reprojected = p.d.reprojected_frames;
    bool read_after_draw = false;
    present(first, {}, [&](const RenderFrame &shown) -> std::optional<RenderFrame> {
        read_after_draw = p.d.drawn == drawn + 1 && p.d.presented == presented;
        auto updated = shown;
        updated.sampled_at = updated.camera_at = Clock::now();
        updated.lines[0].y1 = updated.lines[0].y2 = 40;
        return updated;
    });
    hide();
    if (!read_after_draw || p.d.drawn != drawn + 2 || p.d.presented != presented + 1 ||
        p.d.reprojected_frames != reprojected + 1)
        return false;
    first.sampled_at = first.camera_at = Clock::now();
    present(first, {}, [](const RenderFrame &shown) -> std::optional<RenderFrame> {
        auto updated = shown;
        updated.window.focused = false;
        return updated;
    });
    return p.d.drawn == drawn + 3 && p.d.presented == presented + 1 && !IsWindowVisible(p.hwnd) &&
           p.d.last_hide_reason == "game_not_foreground";
}
bool GpuOverlay::layered_fallback_test()
{
    const auto expect=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto &p=*impl_;p.initialize();
    CapacityHealth sparse;const auto sparseNow=Clock::now();
    expect(!sparse.timeout(sparseNow)&&!sparse.timeout(sparseNow+std::chrono::seconds(3))&&
           !sparse.timeout(sparseNow+std::chrono::seconds(6)),"isolated capacity timeouts selected fallback");
    RenderFrame frame;frame.valid=true;frame.lines.push_back({0,20,30,80,30,3,{1,0,0,1}});
    frame.texts.push_back({0,160,100,L"500 m",{1,1,1,1},true,true});frame.fov_radius=40;
    const auto reference=render_test(frame,320,200);
    const auto original=p.frame_ready;const auto acquired=p.capacity_acquired;
    auto blocked=CreateEventW(nullptr,FALSE,FALSE,nullptr);expect(blocked!=nullptr,"fallback fixture event");
    p.frame_ready=blocked;p.capacity_acquired=false;p.capacity_health={};
    const auto drawn=p.d.drawn,presented=p.d.presented;
    try{
        for(unsigned cycle=0;cycle<3;++cycle){
            RenderFrame seed;seed.valid=true;seed.sampled_at=seed.camera_at=Clock::now();
            seed.window={reinterpret_cast<uintptr_t>(p.hwnd),0,0,320,200,96,true,false};present(seed);
            expect(p.fallback_pending==(cycle==2),"fallback must be selected on exactly the third timeout");
        }
    }catch(...){p.frame_ready=original;p.capacity_acquired=acquired;CloseHandle(blocked);throw;}
    p.frame_ready=original;p.capacity_acquired=acquired;CloseHandle(blocked);
    expect(p.d.drawn==drawn&&p.d.presented==presented,"capacity timeout rendered an unqualified frame");
    p.activate_layered_backend();p.resize(320,200);p.draw(frame);
    expect(p.readback()==reference,"layered offscreen pixels differ from DComp");
    expect(!p.swap&&!p.frame_ready&&p.d.backend_switches==1,"fallback retained DXGI queue or rebuilt twice");
    const auto buffers=p.d.layered_buffer_creations,generation=p.d.device_generation;
    for(unsigned cycle=0;cycle<12;++cycle){
        RenderFrame moving;moving.valid=true;moving.sampled_at=moving.camera_at=Clock::now();
        moving.window={reinterpret_cast<uintptr_t>(p.hwnd),0,0,320,200,96,true,false};
        const float x=20+cycle*16.f;moving.lines.push_back({0,x,30,x+6,30,3,{1,0,0,1}});
        p.draw(moving);expect(p.upload_layered(moving,false),"hidden layered upload failed freshness");
        const auto pixels=p.readback();
        expect(std::memcmp(pixels.data(),p.layered_bits,pixels.size())==0,"layered DIB differs from actual GPU pixels");
        expect(pixels[(30*320+size_t(x)+2)*4+3]>100,"layered primitive missing");
        for(unsigned old=0;old<cycle;++old)expect(pixels[(30*320+20+old*16+2)*4+3]==0,"layered old primitive survived");
    }
    expect(p.d.layered_buffer_creations==buffers&&p.d.device_generation==generation,"layered resources recreated every frame");
    frame.window={reinterpret_cast<uintptr_t>(p.hwnd),0,0,320,200,96,true,false};
    frame.sampled_at=frame.camera_at=Clock::now()-std::chrono::seconds(1);
    const auto submissions=p.d.layered_submissions;
    expect(!p.upload_layered(frame,false)&&p.d.layered_submissions==submissions,"layered stale frame submitted");
    p.resize(1920,1080);frame.window.width=1920;frame.window.height=1080;
    frame.sampled_at=frame.camera_at=Clock::now();p.draw(frame);
    expect(p.upload_layered(frame,false),"full HD layered upload failed");
    expect(!IsWindowVisible(p.hwnd)&&p.d.layered_submissions==submissions+1,"layered fixture became visible or missed submission");
    return true;
}
bool GpuOverlay::timeout_hides_test()
{
    auto &p = *impl_;p.initialize();
    const auto original=p.frame_ready;
    auto blocked=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!blocked) throw std::runtime_error("timeout fixture event");
    const bool acquired=p.capacity_acquired;
    p.frame_ready=blocked;p.capacity_acquired=false;
    const auto hidden=p.d.hidden,timeouts=p.d.capacity_timeouts,drawn=p.d.drawn;
    RenderFrame frame;frame.valid=true;frame.sampled_at=frame.camera_at=Clock::now();
    frame.window={reinterpret_cast<uintptr_t>(p.hwnd),0,0,80,80,96,true,false};
    try { present(frame); }
    catch (...) {p.frame_ready=original;p.capacity_acquired=acquired;CloseHandle(blocked);throw;}
    p.frame_ready=original;p.capacity_acquired=acquired;CloseHandle(blocked);
    return p.d.hidden==hidden+1 && p.d.capacity_timeouts==timeouts+1 && p.d.drawn==drawn &&
           p.d.hide_reasons["frame_capacity_timeout"]==1 && !IsWindowVisible(p.hwnd);
}
bool GpuOverlay::compatibility_recovery_test()
{
    const auto expect = [](bool ok, const char* reason) {
        if (!ok) throw std::runtime_error(reason);
    };
    auto &p = *impl_;
    // Use the production error handler, then exercise present on the real
    // replacement D3D11 device. Fixtures never reveal their overlay window.
    p.release_device();
    p.layered_backend = p.software_device = false;
    p.recovery = {};
    p.lose_device(DXGI_ERROR_UNSUPPORTED, true);
    expect(p.layered_backend && !p.software_device && p.recovering,
           "unsupported composition did not select the layered presenter");
    p.recover_after = Clock::now();
    p.initialize();
    p.lose_device(DXGI_ERROR_UNSUPPORTED, true);
    expect(p.software_device && p.d.fallback_reason == "hardware_initialization_failed",
           "unsupported hardware did not select WARP");
    p.recover_after = Clock::now();
    p.initialize();
    expect(p.device && !p.swap && !p.frame_ready && p.d.software_device,
           "software fallback retained the failing composition queue");
    RenderFrame frame;
    frame.lines.push_back({0, 10, 20, 60, 20, 3, {1, 0, 0, 1}});
    p.resize(80, 80);
    p.draw(frame);
    const auto reference = p.readback();
    expect(reference[(20 * 80 + 30) * 4 + 3] > 100, "WARP rendered no pixels");
    frame.valid = true;
    frame.window = {reinterpret_cast<uintptr_t>(p.hwnd), 0, 0, 80, 80, 96, true, false};
    frame.sampled_at = frame.camera_at = Clock::now();
    expect(p.upload_layered(frame, false), "WARP layered upload failed");
    expect(!std::memcmp(reference.data(), p.layered_bits, reference.size()),
           "WARP upload changed the rendered pixels");
    p.recovery = {};
    for (unsigned attempt = 0; attempt < 6; ++attempt)
        p.lose_device(DXGI_ERROR_DEVICE_RESET);
    expect(p.recovering && p.recover_after - Clock::now() > std::chrono::seconds(4),
           "repeated software device errors stopped recovery or lost cooldown");
    frame.sampled_at = frame.camera_at = Clock::now();
    const auto generations = p.d.device_generation;
    present(frame);
    expect(p.d.device_generation == generations && !p.hwnd,
           "recovery cooldown created another device immediately");
    p.recover_after = Clock::now();
    p.initialize();
    p.resize(80, 80);
    p.draw(frame);
    expect(p.readback() == reference, "software renderer did not recover after cooldown");

    p.select_layered_backend(false, "fixture_hardware_retry");
    for (unsigned attempt = 0; attempt < 4; ++attempt)
        p.lose_device(DXGI_ERROR_DEVICE_REMOVED);
    expect(p.software_device && p.d.fallback_reason == "repeated_graphics_device_failure",
           "repeated hardware errors permanently stopped the renderer");
    p.recover_after = Clock::now();
    p.initialize();

    p.select_layered_backend(false, "fixture_readback");
    const auto now = Clock::now();
    p.readback_timeout(now);
    p.readback_timeout(now + std::chrono::milliseconds(20));
    expect(!p.software_pending, "isolated readback pressure selected WARP too early");
    p.readback_timeout(now + std::chrono::milliseconds(40));
    expect(p.software_pending, "repeated readback stalls did not request WARP");
    // An invalid frame must stay hidden even while a backend switch is pending.
    const auto switches = p.d.backend_switches;
    present({});
    expect(p.software_pending && p.d.backend_switches == switches && !p.hwnd,
           "invalid frame bypassed compatibility guards");
    frame.window.hwnd = 0;
    frame.sampled_at = frame.camera_at = Clock::now();
    frame.camera_at -= std::chrono::seconds(1);
    present(frame);
    expect(p.software_device && p.d.fallback_reason == "repeated_gpu_readback_timeout" &&
               !IsWindowVisible(p.hwnd),
           "readback fallback bypassed the stale camera guard");
    return true;
}
} // namespace fpv
