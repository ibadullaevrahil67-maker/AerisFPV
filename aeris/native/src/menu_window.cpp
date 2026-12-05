#include "menu_window.h"
#include "component_guard.h"
#include "graphics_failure.h"
#include <windowsx.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <sstream>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <vector>
#include <atomic>
#include <future>
#include <thread>

namespace echo {
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT routed_pointer=WM_APP+0x51,routed_move=WM_APP+0x52,cursor_refresh=WM_APP+0x54,cursor_place=WM_APP+0x55;
bool mouse_down(UINT message) {
    return message==WM_LBUTTONDOWN||message==WM_RBUTTONDOWN||message==WM_MBUTTONDOWN||message==WM_XBUTTONDOWN;
}
bool mouse_up(UINT message) {
    return message==WM_LBUTTONUP||message==WM_RBUTTONUP||message==WM_MBUTTONUP||message==WM_XBUTTONUP;
}
bool route_allowed(bool active,bool foreground,bool inside,unsigned held,UINT message) {
    if(!active||!foreground) return false;
    const bool supported=mouse_down(message)||mouse_up(message)||message==WM_MOUSEWHEEL||message==WM_MOUSEMOVE;
    return supported&&(inside||(held&&(mouse_up(message)||message==WM_MOUSEMOVE)));
}
bool consume_after_enqueue(UINT message,bool queued) {
    // Observing/coalescing a movement must not suppress the system's physical
    // cursor update or its normal WM_SETCURSOR path. Only queued buttons/wheel
    // bypass the mouse-activation path that was clearing menu foreground.
    return queued&&message!=WM_MOUSEMOVE;
}
unsigned tracked_menu_key(WPARAM key,LPARAM detail) {
    if(key>=256)return 0;
    if(key==VK_SHIFT) {
        const UINT scan=UINT((uint64_t(detail)>>16)&0xff);
        key=MapVirtualKeyW(scan,MAPVK_VSC_TO_VK_EX);
    }
    // Focus handoff can deliver an already queued Shift key-down after the
    // global hotkey hook has consumed its matching key-up. Menu hotkeys must
    // never become held controls that prevent the menu itself from closing.
    return key==VK_RSHIFT||key==VK_INSERT||key==VK_ESCAPE?0:unsigned(key);
}
bool input_link_foreground_allowed(HWND foreground,HWND game,HWND prior_active,DWORD foreground_thread,DWORD own_thread,HWND menu=nullptr) {
    // Attaching the game's input queue may select this thread's previously
    // active launcher. Accept only that exact known window, never another app.
    return foreground&&(foreground==game||
        (menu&&foreground==menu&&foreground_thread==own_thread)||
        (prior_active&&foreground==prior_active&&foreground_thread==own_thread));
}
bool make_cursor_visible(int& additions,const std::function<int(bool)>& show) {
    for(int attempt=0;attempt<64;++attempt) {
        const int count=show(true);
        if(count>0){show(false);return true;}
        ++additions;
        if(count==0)return true;
    }
    return false;
}
POINT menu_cursor_position(POINT origin,int width,int height,int menu_width,int menu_height) {
    return {origin.x+(width-menu_width)/2+menu_width/2,
            origin.y+(height-menu_height)/2+menu_height/2};
}
bool cursor_placement_allowed(bool active,bool foreground,bool pending,uint32_t generation,uint32_t current,unsigned held) {
    return active&&foreground&&pending&&generation==current&&!held;
}
}
struct MenuWindow::Impl {
    HWND window{},game{};DWORD game_pid{};Callback callback;
    std::vector<unsigned char> storage;unsigned char* pixels{};
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> submitted_copy;bool capture_submissions{};
    ComPtr<IDXGISwapChain1> swap;ComPtr<IDCompositionDevice> composition;
    ComPtr<IDCompositionTarget> target;ComPtr<IDCompositionVisual> visual;
    int gpu_width{},gpu_height{};
    int width{},height{},menu_width{},menu_height{},cursor_additions{};
    bool input_link_used{},cursor_sampled{},cursor_showing{},cursor_placement_pending{};
    POINT origin{};RECT original_clip{},released_clip{};std::atomic<bool> active{};bool clip_saved{},clip_restore_valid{};
    std::atomic<unsigned> buttons{},routed_buttons{};std::array<bool,256> keys{};
    std::atomic<uint32_t> input_generation{1};std::atomic<bool> move_pending{};std::atomic<uint64_t> routed_position{};
    std::thread mouse_thread;DWORD mouse_thread_id{};std::atomic<unsigned> hook_pings{};
    static thread_local Impl* hook_instance;
    std::string error;bool callback_failed{};
    HCURSOR previous_cursor{};
    fpv::GraphicsRecovery recovery;unsigned device_recoveries{};HRESULT fixture_present_error{S_OK};
    bool layered_backend{};
    HDC layered_dc{};
    HBITMAP layered_bitmap{};
    HGDIOBJ layered_previous{};
    void* layered_pixels{};
    int layered_width{}, layered_height{};
    void release_layered() noexcept {
        if (layered_dc && layered_previous) SelectObject(layered_dc, layered_previous);
        if (layered_bitmap) DeleteObject(layered_bitmap);
        if (layered_dc) DeleteDC(layered_dc);
        layered_dc = nullptr; layered_bitmap = nullptr; layered_previous = nullptr; layered_pixels = nullptr;
        layered_width = layered_height = 0;
    }
    void present_layered() {
        if (layered_width != width || layered_height != height) {
            release_layered();
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = width; info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            layered_dc = CreateCompatibleDC(nullptr);
            layered_bitmap = CreateDIBSection(layered_dc, &info, DIB_RGB_COLORS, &layered_pixels, nullptr, 0);
            if (!layered_dc || !layered_bitmap || !layered_pixels)
                throw std::runtime_error("Menu layered bitmap allocation");
            layered_previous = SelectObject(layered_dc, layered_bitmap);
            if (!layered_previous || layered_previous == HGDI_ERROR)
                throw std::runtime_error("Menu layered bitmap selection");
            layered_width = width; layered_height = height;
        }
        GdiFlush();
        std::memcpy(layered_pixels, pixels, storage.size());
        POINT source{};
        SIZE size{width, height};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (!UpdateLayeredWindow(window, nullptr, &origin, &size, layered_dc, &source, 0, &blend, ULW_ALPHA))
            throw std::runtime_error("Menu layered presentation error=" + std::to_string(GetLastError()));
    }
    void use_layered() {
        release_gpu();
        const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(window, GWL_EXSTYLE, style | WS_EX_LAYERED) &&
            GetLastError() != ERROR_SUCCESS)
            throw std::runtime_error("Menu layered window style error=" + std::to_string(GetLastError()));
        layered_backend = true;
    }
    void ensure_cursor() {
        POINT point{};
        if(!active||!window||GetForegroundWindow()!=window||!IsWindowVisible(window)||
           !GetCursorPos(&point)||WindowFromPoint(point)!=window)return;
        CURSORINFO info{sizeof(info)};
        if(!GetCursorInfo(&info))return;
        const bool showing=(info.flags&CURSOR_SHOWING)!=0;
        if(!cursor_sampled||showing!=cursor_showing) {
            cursor_sampled=true;cursor_showing=showing;
            send({Kind::cursor_state,{},int(info.flags)});
        }
        if(!(info.flags&CURSOR_SHOWING)) {
            // Undo a redundant positive increment without lowering the old
            // count. A late reset from the detached game's queue must not
            // increase our count on every tick. Close restores kept increments.
            make_cursor_visible(cursor_additions,[](bool show){return ShowCursor(show);});
        }
        const auto arrow=LoadCursorW(nullptr,IDC_ARROW);
        if(!(info.flags&CURSOR_SHOWING)||info.hCursor!=arrow)SetCursor(arrow);
    }
    ~Impl() {stop_hook();release_gpu();release_layered();release_bitmap();if(window) DestroyWindow(window);}
    bool route_mouse(UINT,POINT,DWORD);
    void track_enqueued_button(UINT message,DWORD data,bool queued) {
        if(!queued)return;
        const unsigned bit=(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)?1u:
            (message==WM_RBUTTONDOWN||message==WM_RBUTTONUP)?2u:
            (message==WM_MBUTTONDOWN||message==WM_MBUTTONUP)?4u:HIWORD(data)==XBUTTON1?8u:16u;
        if(mouse_down(message))routed_buttons.fetch_or(bit);
        else if(mouse_up(message))routed_buttons.fetch_and(~bit);
    }
    static LRESULT CALLBACK mouse_proc(int code,WPARAM message,LPARAM data) {
        if(code==HC_ACTION&&hook_instance) {
            const auto* mouse=reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
            if(hook_instance->route_mouse(UINT(message),mouse->pt,mouse->mouseData))return 1;
        }
        return CallNextHookEx(nullptr,code,message,data);
    }
    void start_hook() {
        if(mouse_thread.joinable())return;
        std::promise<DWORD> ready;auto future=ready.get_future();
        mouse_thread=std::thread([this,ready=std::move(ready)]() mutable {
            MSG message{};PeekMessageW(&message,nullptr,0,0,PM_NOREMOVE);
            hook_instance=this;
            HHOOK hook=SetWindowsHookExW(WH_MOUSE_LL,&Impl::mouse_proc,GetModuleHandleW(nullptr),0);
            ready.set_value(hook?GetCurrentThreadId():0);
            if(hook){while(GetMessageW(&message,nullptr,0,0)>0){
                if(message.message==WM_APP+0x53)++hook_pings;
                else {TranslateMessage(&message);DispatchMessageW(&message);}
            }UnhookWindowsHookEx(hook);}
            hook_instance=nullptr;
        });
        mouse_thread_id=future.get();
        if(!mouse_thread_id){mouse_thread.join();throw std::runtime_error("Menu mouse thread hook installation failed");}
    }
    void stop_hook() noexcept {
        active=false;
        if(mouse_thread.joinable()){PostThreadMessageW(mouse_thread_id,WM_QUIT,0,0);mouse_thread.join();}
        mouse_thread_id=0;
    }
    static void require(HRESULT result,const char* operation) {
        if(FAILED(result)) throw fpv::GraphicsFailure(result,operation);
    }
    void release_gpu() noexcept {
        if(target) target->SetRoot(nullptr);if(visual) visual->SetContent(nullptr);
        if(composition) composition->Commit();visual.Reset();target.Reset();composition.Reset();submitted_copy.Reset();swap.Reset();
        if(context) {context->ClearState();context->Flush();}context.Reset();device.Reset();gpu_width=gpu_height=0;
    }
    void ensure_gpu() {
        if(device)require(device->GetDeviceRemovedReason(),"Menu device removed");
        if(swap) return;
        // A regular HWND owns rectangular input independently of pixel alpha.
        // Transparency lives only in the DirectComposition surface.
        release_gpu();
        require(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context),"Menu D3D11 device");
        ComPtr<IDXGIDevice> dxgi;require(device.As(&dxgi),"Menu DXGI device");
        ComPtr<IDXGIAdapter> adapter;require(dxgi->GetAdapter(&adapter),"Menu adapter");
        ComPtr<IDXGIFactory2> factory;require(adapter->GetParent(IID_PPV_ARGS(&factory)),"Menu DXGI factory");
        DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=width;desc.Height=height;desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
        desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;desc.Scaling=DXGI_SCALING_STRETCH;
        desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
        require(factory->CreateSwapChainForComposition(device.Get(),&desc,nullptr,&swap),"Menu composition swapchain");
        require(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(&composition)),"Menu composition device");
        require(composition->CreateTargetForHwnd(window,TRUE,&target),"Menu composition target");
        require(composition->CreateVisual(&visual),"Menu composition visual");
        require(visual->SetContent(swap.Get()),"Menu composition content");require(target->SetRoot(visual.Get()),"Menu composition root");
        require(composition->Commit(),"Menu composition commit");gpu_width=width;gpu_height=height;
    }
    void release_bitmap() {
        storage.clear();pixels=nullptr;width=height=0;
    }
    void create() {
        if(window) return;
        WNDCLASSEXW wc{sizeof(wc)};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"AerisInteractiveMenu";
        if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) throw std::runtime_error("Menu window class");
        window=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP|WS_EX_TOPMOST|WS_EX_TOOLWINDOW,wc.lpszClassName,L"Aeris menu",WS_POPUP,
            0,0,1,1,nullptr,nullptr,wc.hInstance,this);
        if(!window) throw std::runtime_error("Menu input window creation");
    }
    void resize(int w,int h) {
        if(w==width&&h==height&&pixels) return;
        if(w<100||h<100||w>16384||h>16384||uint64_t(w)*h>64*1024*1024) throw std::runtime_error("Menu input surface bounds");
        release_bitmap();storage.assign(size_t(w)*h*4,0);pixels=storage.data();width=w;height=h;
    }
    void copy(int x,int y,const Bitmap& image) {
        if(image.width<1||image.height<1||image.rgba.size()!=size_t(image.width)*image.height*4||
           x<0||y<0||x+image.width>width||y+image.height>height) throw std::runtime_error("Menu image bounds");
        for(int row=0;row<image.height;++row) for(int col=0;col<image.width;++col) {
            const auto from=(size_t(row)*image.width+col)*4,to=(size_t(y+row)*width+x+col)*4;
            const auto* rgba=reinterpret_cast<const unsigned char*>(image.rgba.data()+from);const unsigned alpha=rgba[3];
            pixels[to]=static_cast<unsigned char>(rgba[2]*alpha/255);
            pixels[to+1]=static_cast<unsigned char>(rgba[1]*alpha/255);
            pixels[to+2]=static_cast<unsigned char>(rgba[0]*alpha/255);pixels[to+3]=static_cast<unsigned char>(alpha);
        }
    }
    void present_once() {
        require(std::exchange(fixture_present_error,S_OK),"Menu test present fault");
        if (layered_backend) { present_layered(); return; }
        ensure_gpu();
        if(width!=gpu_width||height!=gpu_height) {
            submitted_copy.Reset();
            context->ClearState();context->Flush();
            require(swap->ResizeBuffers(2,width,height,DXGI_FORMAT_B8G8R8A8_UNORM,0),"Menu composition resize");
            gpu_width=width;gpu_height=height;
        }
        if(!SetWindowPos(window,HWND_TOPMOST,origin.x,origin.y,width,height,SWP_NOACTIVATE))
            throw std::runtime_error("Menu composition window bounds");
        ComPtr<ID3D11Texture2D> buffer;require(swap->GetBuffer(0,IID_PPV_ARGS(&buffer)),"Menu composition buffer");
        context->UpdateSubresource(buffer.Get(),0,nullptr,pixels,UINT(width*4),0);
        if(capture_submissions) {
            D3D11_TEXTURE2D_DESC desc{};buffer->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;
            desc.BindFlags=desc.MiscFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(!submitted_copy) require(device->CreateTexture2D(&desc,nullptr,&submitted_copy),"Menu test submission copy");
            // Flip-model buffer zero is reused after Present. Capture GPU
            // contents before that rotation; retaining its COM pointer alone
            // does not preserve the image submitted by the previous Present.
            context->CopyResource(submitted_copy.Get(),buffer.Get());
        }
        require(swap->Present(0,DXGI_PRESENT_DO_NOT_WAIT),"Menu composition present");
        require(device->GetDeviceRemovedReason(),"Menu device status");
    }
    void present() {
        try {present_once();recovery.success(std::chrono::steady_clock::now());}
        catch(const fpv::GraphicsFailure& e){
            if (!fpv::recoverable_graphics(e.code) || !recovery.failure()) {
                use_layered();
                present_once();
                return;
            }
            release_gpu();++device_recoveries;
            try { present_once(); recovery.success(std::chrono::steady_clock::now()); }
            catch (const fpv::GraphicsFailure&) { use_layered(); present_once(); }
        }
    }
    bool uploaded_pixels_match() {
        if (layered_backend)
            return layered_pixels && storage.size() == size_t(layered_width) * layered_height * 4 &&
                std::memcmp(layered_pixels, pixels, storage.size()) == 0;
        if(!submitted_copy) return false;
        // Map the GPU copy made by the production presentation path, without
        // a second upload or reading a recycled flip-model buffer.
        D3D11_MAPPED_SUBRESOURCE mapped{};require(context->Map(submitted_copy.Get(),0,D3D11_MAP_READ,0,&mapped),"Menu test map");
        bool matches=true;
        for(int row=0;row<height&&matches;++row) for(int byte=0;byte<width*4;++byte) {
            const auto actual=static_cast<const unsigned char*>(mapped.pData)[size_t(row)*mapped.RowPitch+byte];
            const auto expected=pixels[size_t(row)*width*4+byte];
            if(actual!=expected) {matches=false;error="Menu GPU pixels differ row="+std::to_string(row)+" byte="+
                std::to_string(byte)+" expected="+std::to_string(expected)+" actual="+std::to_string(actual);break;}
        }
        context->Unmap(submitted_copy.Get(),0);return matches;
    }
    void send(Event event) noexcept {
        if(callback_failed)return;
        fpv::component_step([&]{if(active&&callback){auto handler=callback;handler(event);}},[&](const char* reason){
            callback_failed=true;error=std::string("Menu callback: ")+reason;
        });
    }
    bool pointer_event(UINT msg,WPARAM data,POINT point) {
        if(msg==WM_LBUTTONDOWN) {buttons|=1;SetCapture(window);send({Kind::down,point});return true;}
        if(msg==WM_LBUTTONUP) {buttons&=~1u;send({Kind::up,point});if(!buttons&&GetCapture()==window) ReleaseCapture();return true;}
        if(msg==WM_RBUTTONDOWN||msg==WM_MBUTTONDOWN||msg==WM_XBUTTONDOWN) {
            buttons|=msg==WM_RBUTTONDOWN?2u:msg==WM_MBUTTONDOWN?4u:GET_XBUTTON_WPARAM(data)==XBUTTON1?8u:16u;
            SetCapture(window);return true;
        }
        if(msg==WM_RBUTTONUP||msg==WM_MBUTTONUP||msg==WM_XBUTTONUP) {
            buttons&=~(msg==WM_RBUTTONUP?2u:msg==WM_MBUTTONUP?4u:GET_XBUTTON_WPARAM(data)==XBUTTON1?8u:16u);
            send({Kind::released,point});if(!buttons&&GetCapture()==window) ReleaseCapture();return true;
        }
        if(msg==WM_MOUSEMOVE) {send({Kind::move,point});return true;}
        if(msg==WM_MOUSEWHEEL) {send({Kind::wheel,point,GET_WHEEL_DELTA_WPARAM(data)});return true;}
        return false;
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<Impl*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {self=static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self) return DefWindowProcW(h,msg,w,l);
        if(msg==cursor_refresh){self->ensure_cursor();return 0;}
        if(msg==cursor_place) {
            if(uint32_t(w)!=self->input_generation)return 0;
            const bool allowed=cursor_placement_allowed(self->active,GetForegroundWindow()==h,
                self->cursor_placement_pending,uint32_t(w),self->input_generation,self->buttons|self->routed_buttons);
            self->cursor_placement_pending=false;
            if(allowed) {
                const auto position=menu_cursor_position(self->origin,self->width,self->height,self->menu_width,self->menu_height);
                if(!SetCursorPos(position.x,position.y))self->error="Menu cursor placement failed";
                self->ensure_cursor();self->send({Kind::cursor_position});
            }
            return 0;
        }
        if(msg==routed_pointer||msg==routed_move) {
            if(uint32_t(uint64_t(w)>>32)!=self->input_generation) return 0;
            const bool move=msg==routed_move;
            if(move) self->move_pending=false;
            const uint64_t position=self->routed_position.load();
            POINT point=move?POINT{LONG(uint32_t(position)),LONG(uint32_t(position>>32))}:POINT{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            // A queued click must not survive closing/reopening or Alt+Tab.
            if(!self->active||GetForegroundWindow()!=h) return 0;
            const auto original=move?WM_MOUSEMOVE:UINT(w&0xffff);
            const auto data=WPARAM(uint32_t((uint64_t(w)>>16)&0xffff)<<16);
            self->pointer_event(original,data,point);return 0;
        }
        if(msg==WM_ERASEBKGND) return 1;
        if(msg==WM_PAINT) {PAINTSTRUCT paint{};BeginPaint(h,&paint);EndPaint(h,&paint);return 0;}
        if(msg==WM_ACTIVATE) self->send({Kind::activation,{},int(LOWORD(w)),false,uintptr_t(l)});
        if(msg==WM_NCHITTEST) return HTCLIENT;
        if(msg==WM_SETCURSOR) {
            // Delayed messages from an old opening must not overwrite the
            // cursor of the game or an app which has since gained foreground.
            if(self->active&&GetForegroundWindow()==h)self->ensure_cursor();
            return TRUE;
        }
        if(msg==WM_MOUSEACTIVATE) return MA_ACTIVATE;
        // Keyboard focus notifications can precede the foreground transition
        // during mouse activation. Resolve ownership on the application's
        // next tick; never hide a foreground menu from an intermediate event.
        if(msg==WM_KILLFOCUS&&self->active) {self->send({Kind::focus_lost});return 0;}
        POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        if(msg!=WM_MOUSEWHEEL) ClientToScreen(h,&point);
        if(self->pointer_event(msg,w,point)) return 0;
        if(msg==WM_CAPTURECHANGED) {self->buttons=0;self->send({Kind::released});return 0;}
        if(msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN) {
            const auto key=tracked_menu_key(w,l);
            if (!key && w != VK_ESCAPE) return 0;
            if (key) self->keys[key] = true;
            // Alt+Tab/Alt+F4 remain normal OS focus/close operations.
            if(msg==WM_SYSKEYDOWN) return DefWindowProcW(h,msg,w,l);
            self->send({Kind::key,{},int(key ? key : w),(l&(1LL<<30))!=0});return 0;
        }
        if(msg==WM_KEYUP||msg==WM_SYSKEYUP) {
            const auto key=tracked_menu_key(w,l);
            if (key) self->keys[key] = false;
            if (key || w == VK_ESCAPE) self->send({Kind::key_up, {}, int(key ? key : w)});return 0;
        }
        if(msg==WM_CLOSE) {self->send({Kind::close_requested});return 0;}
        if(msg==WM_CHAR){self->send({Kind::character,{},int(w)});return 0;}
        return DefWindowProcW(h,msg,w,l);
    }
};
thread_local MenuWindow::Impl* MenuWindow::Impl::hook_instance=nullptr;
MenuWindow::MenuWindow():impl_(std::make_unique<Impl>()) {}
MenuWindow::~MenuWindow() {close(false);}
bool MenuWindow::callback_failed() const {return impl_->callback_failed;}
bool MenuWindow::focused() const {return impl_->active&&GetForegroundWindow()==impl_->window;}
bool MenuWindow::held_input() const {return impl_->buttons||std::any_of(impl_->keys.begin(),impl_->keys.end(),[](bool x){return x;});}
void MenuWindow::ensure_cursor() {impl_->ensure_cursor();}
bool MenuWindow::route_mouse(UINT message,POINT screen,DWORD data) {return impl_->route_mouse(message,screen,data);}
bool MenuWindow::Impl::route_mouse(UINT message,POINT screen,DWORD data) {
    auto& p=*this;RECT rect{};
    if(!p.active||!p.window||GetForegroundWindow()!=p.window||!IsWindowVisible(p.window)||
       !GetWindowRect(p.window,&rect)) return false;
    const bool inside=PtInRect(&rect,screen)!=FALSE;
    if(!route_allowed(p.active,true,inside,p.routed_buttons,message)) return false;
    if(inside&&WindowFromPoint(screen)!=p.window) {
        GUITHREADINFO input{sizeof(input)};
        if(!GetGUIThreadInfo(GetWindowThreadProcessId(p.window,nullptr),&input)||input.hwndCapture!=p.window)return false;
    }
    const WPARAM packet=(uint64_t(p.input_generation)<<32)|(uint64_t(HIWORD(data))<<16)|message;
    if(message==WM_MOUSEMOVE) {
        p.routed_position=uint64_t(uint32_t(screen.x))|(uint64_t(uint32_t(screen.y))<<32);
        if(p.move_pending.exchange(true)) return consume_after_enqueue(message,true);
        if(!PostMessageW(p.window,routed_move,packet,0)) {p.move_pending=false;return false;}
        return consume_after_enqueue(message,true);
    }
    // Win32 button message coordinates are signed 16-bit. Do not truncate an
    // unsupported virtual-desktop coordinate and swallow the original event.
    if(screen.x<-32768||screen.x>32767||screen.y<-32768||screen.y>32767) return false;
    const bool queued=PostMessageW(p.window,routed_pointer,packet,MAKELPARAM(screen.x,screen.y))!=FALSE;
    p.track_enqueued_button(message,data,queued);
    return consume_after_enqueue(message,queued);
}
HWND MenuWindow::hwnd() const {return impl_->window;}
const std::string& MenuWindow::error() const {return impl_->error;}
std::string MenuWindow::input_state() const {
    const auto& p=*impl_;RECT rect{};POINT cursor{};GetWindowRect(p.window,&rect);GetCursorPos(&cursor);
    CURSORINFO cursor_info{sizeof(cursor_info)};const bool cursor_info_ok=GetCursorInfo(&cursor_info)!=FALSE;
    const auto hit=WindowFromPoint(cursor);DWORD hit_pid{},focus_pid{};
    GetWindowThreadProcessId(hit,&hit_pid);GetWindowThreadProcessId(GetForegroundWindow(),&focus_pid);
    GUITHREADINFO own{sizeof(own)},game{sizeof(game)};GetGUIThreadInfo(GetCurrentThreadId(),&own);
    if(p.game)GetGUIThreadInfo(GetWindowThreadProcessId(p.game,nullptr),&game);
    std::ostringstream out;out<<"visible="<<IsWindowVisible(p.window)<<" rect="<<rect.left<<','<<rect.top<<','<<rect.right<<','<<rect.bottom
        <<" cursor="<<cursor.x<<','<<cursor.y<<" hitOwn="<<(hit==p.window)<<" hitPid="<<hit_pid<<" fgPid="<<focus_pid
        <<" cursorInfo="<<cursor_info_ok<<" cursorFlags="<<cursor_info.flags<<" cursorHandle="<<cursor_info.hCursor
        <<" gpuRecoveries="<<p.device_recoveries<<" gpuRecoveryAttempts="<<p.recovery.attempts()<<" callbackFault="<<p.callback_failed
        <<" inputLink="<<p.input_link_used<<" cursorAdditions="<<p.cursor_additions
        <<" exstyle="<<std::hex<<GetWindowLongPtrW(p.window,GWL_EXSTYLE)<<" own="<<p.window<<" hit="<<hit
        <<" ownActive="<<own.hwndActive<<" ownFocus="<<own.hwndFocus<<" ownCapture="<<own.hwndCapture
        <<" ownFlags="<<own.flags<<" gameActive="<<game.hwndActive<<" gameFocus="<<game.hwndFocus
        <<" gameCapture="<<game.hwndCapture<<" heldButtons="<<p.buttons.load()<<" heldKeys=";
    for(unsigned key=0;key<p.keys.size();++key)if(p.keys[key])out<<key<<',';
    return out.str();
}
void MenuWindow::reposition() {
    auto& p=*impl_;RECT r{};POINT point{};DWORD pid{};
    if(!p.game||!IsWindow(p.game)||!GetWindowThreadProcessId(p.game,&pid)||pid!=p.game_pid||
       !GetClientRect(p.game,&r)||!ClientToScreen(p.game,&point)) throw std::runtime_error("Menu game window expired");
    const bool resized=r.right!=p.width||r.bottom!=p.height;
    if(resized||point.x!=p.origin.x||point.y!=p.origin.y) p.clip_restore_valid=false;
    p.origin=point;p.resize(r.right,r.bottom);
    if(p.active) SetWindowPos(p.window,HWND_TOPMOST,point.x,point.y,p.width,p.height,SWP_NOACTIVATE);
}
void MenuWindow::update(const Bitmap& bitmap) {
    auto& p=*impl_;p.create();p.menu_width=bitmap.width;p.menu_height=bitmap.height;
    // Clear the previous menu extent as well when UI scale changes.
    std::fill(p.storage.begin(),p.storage.end(),static_cast<unsigned char>(0));
    p.copy((p.width-bitmap.width)/2,(p.height-bitmap.height)/2,bitmap);p.present();
}
void MenuWindow::patch(int x,int y,const Bitmap& bitmap) {
    auto& p=*impl_;p.copy((p.width-p.menu_width)/2+x,(p.height-p.menu_height)/2+y,bitmap);p.present();
}
bool MenuWindow::open(HWND game,const Bitmap& bitmap,Callback callback) {
    close(false);auto& p=*impl_;p.error.clear();p.callback_failed=false;
    p.input_link_used=false;p.cursor_sampled=false;
    try {
        if(!game||GetForegroundWindow()!=game) {p.error="game lost foreground before opening";return false;}
        p.game=game;GetWindowThreadProcessId(game,&p.game_pid);p.callback=std::move(callback);p.create();reposition();update(bitmap);
        p.clip_saved=GetClipCursor(&p.original_clip)!=FALSE;
        // Preserve held physical inputs across opening. Their later releases
        // belong to the menu; closing waits rather than forwarding a key-up
        // or a still-held button to the game.
        for(unsigned key=1;key<256;++key)
            if((key<VK_LSHIFT||key>VK_RMENU)&&key!=VK_SHIFT&&key!=VK_ESCAPE&&key!=VK_LBUTTON&&key!=VK_RBUTTON&&
               key!=VK_MBUTTON&&key!=VK_XBUTTON1&&key!=VK_XBUTTON2) p.keys[key]=(GetAsyncKeyState(key)&0x8000)!=0;
        // Window key messages use generic modifier codes. Right Shift's
        // global toggle edge is consumed by the hook, including its release.
        p.keys[VK_LSHIFT]=(GetAsyncKeyState(VK_LSHIFT)&0x8000)!=0;
        for(auto entry:{std::pair{VK_LBUTTON,1u},std::pair{VK_RBUTTON,2u},std::pair{VK_MBUTTON,4u},
                       std::pair{VK_XBUTTON1,8u},std::pair{VK_XBUTTON2,16u}})
            if(GetAsyncKeyState(entry.first)&0x8000) p.buttons|=entry.second;
        // Share focus only during the explicit user-requested handoff. Capture
        // physical held inputs first: AttachThreadInput resets queue key state.
        const auto game_thread=GetWindowThreadProcessId(game,nullptr),own_thread=GetCurrentThreadId();
        const auto prior_active=GetActiveWindow();
        struct InputLink {
            DWORD own{},game{};bool linked{};
            ~InputLink(){if(linked) AttachThreadInput(own,game,FALSE);}
        };
        // Prefer the normal Win32 foreground transition. Joining input queues
        // also joins cursor/input state; do not impose that extra handoff when
        // Windows already permits the user-requested activation.
        if(GetForegroundWindow()!=game||IsHungAppWindow(game))
            throw std::runtime_error("Game lost foreground before menu activation");
        ShowWindow(p.window,SW_SHOWNOACTIVATE);
        SetForegroundWindow(p.window);
        if(GetForegroundWindow()!=p.window) {
            InputLink link{own_thread,game_thread};
            auto handoff_error=[&](const char* phase,bool hung){
                DWORD foreground_pid{};const auto foreground=GetForegroundWindow();GetWindowThreadProcessId(foreground,&foreground_pid);
                return std::runtime_error(std::string("Menu handoff ")+phase+" game="+std::to_string(uintptr_t(game))+
                    " foreground="+std::to_string(uintptr_t(foreground))+" foreground_pid="+std::to_string(foreground_pid)+
                    " prior_active="+std::to_string(uintptr_t(prior_active))+" menu="+std::to_string(uintptr_t(p.window))+
                    " game_hung="+std::to_string(hung));
            };
            const bool hung=IsHungAppWindow(game)!=FALSE;
            if(GetForegroundWindow()!=game||hung)throw handoff_error("before input link",hung);
            if(game_thread!=own_thread) {
                link.linked=AttachThreadInput(own_thread,game_thread,TRUE)!=FALSE;
                if(!link.linked) throw std::runtime_error("Menu input queue handoff rejected");
                p.input_link_used=true;
            }
            const auto foreground_after_link=GetForegroundWindow();
            if(!input_link_foreground_allowed(foreground_after_link,game,prior_active,
                GetWindowThreadProcessId(foreground_after_link,nullptr),own_thread,p.window))
                throw handoff_error("after input link",false);
            SetForegroundWindow(p.window);SetFocus(p.window);
        }
        if(GetForegroundWindow()!=p.window) {p.error="Windows rejected menu foreground activation";close(false);return false;}
        // Detaching splits the shared active/focus state back into independent
        // queues. Establish the local state after that split, while we still
        // own foreground; never reacquire it after an external focus change.
        SetActiveWindow(p.window);SetFocus(p.window);
        if(GetForegroundWindow()!=p.window||GetActiveWindow()!=p.window||GetFocus()!=p.window)
            throw std::runtime_error("Menu detached input queue has no activation/focus");
        // The game can keep capture across focus loss. Transfer only capture
        // belonging to the recorded game, after queues are independent again.
        GUITHREADINFO game_input{sizeof(game_input)};DWORD capture_pid{};
        if(GetGUIThreadInfo(game_thread,&game_input)&&game_input.hwndCapture)
            GetWindowThreadProcessId(game_input.hwndCapture,&capture_pid);
        if(capture_pid==p.game_pid) {
            SetCapture(p.window);
            if(GetCapture()==p.window) ReleaseCapture();
        }
        p.active=true;
        if(!ClipCursor(nullptr)||!GetClipCursor(&p.released_clip)) throw std::runtime_error("Menu cursor release");
        p.clip_restore_valid=p.clip_saved;
        p.previous_cursor=GetCursor();
        if(!make_cursor_visible(p.cursor_additions,[](bool show){return ShowCursor(show);}))
            throw std::runtime_error("Menu cursor count");
        SetCursor(LoadCursorW(nullptr,IDC_ARROW));
        // Activation can deliver a final cursor reset after this callback.
        // Reconcile it after queued notifications, even without mouse motion.
        PostMessageW(p.window,cursor_refresh,0,0);
        p.routed_buttons=p.buttons.load();p.start_hook();
        // Complete placement on our own queue, after the opening callback and
        // its focus/runtime publication have finished. Exactly one placement
        // belongs to this opening; an old queued request cannot move the
        // pointer after closing/reopening, Alt+Tab, or the start of a drag.
        p.cursor_placement_pending=true;
        if(!PostMessageW(p.window,cursor_place,p.input_generation,0))throw std::runtime_error("Menu cursor placement enqueue");
        return true;
    }catch(const std::exception& e) {p.error=e.what();close(false);return false;}
}
fpv::FocusReturn MenuWindow::close(bool restore_game) noexcept {
    auto& p=*impl_;const bool owned=focused();p.active=false;p.cursor_placement_pending=false;p.buttons=0;p.keys={};
    p.stop_hook();
    p.routed_buttons=0;
    ++p.input_generation;p.move_pending=false;
    if(GetCapture()==p.window&&p.window) ReleaseCapture();
    struct NativeHandoff {
        HWND menu{},game{};DWORD pid{},thread{},own=GetCurrentThreadId();
        bool menu_foreground() const {return menu&&GetForegroundWindow()==menu;}
        bool game_foreground() const {return game&&GetForegroundWindow()==game;}
        bool target_valid() {
            DWORD actual{};thread=GetWindowThreadProcessId(game,&actual);
            return game&&IsWindow(game)&&pid&&actual==pid&&thread&&!IsHungAppWindow(game);
        }
        bool game_ready() const {
            if(!game_foreground())return false;
            GUITHREADINFO input{sizeof(input)};
            const auto target_thread=GetWindowThreadProcessId(game,nullptr);
            return target_thread&&GetGUIThreadInfo(target_thread,&input)&&
                input.hwndActive==game&&(input.hwndFocus==game||IsChild(game,input.hwndFocus));
        }
        bool activate_game() {
            if(IsIconic(game))ShowWindow(game,SW_RESTORE);
            return SetForegroundWindow(game)!=FALSE;
        }
        bool confirm_activation() {
            // Foreground activation of another input queue is asynchronous.
            // WM_NULL acknowledges preceding activation without injecting input.
            // Keep the wait bounded even if the game stops dispatching messages.
            DWORD_PTR ignored{};
            return SendMessageTimeoutW(game,WM_NULL,0,0,SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,
                100,&ignored)!=0;
        }
        bool attach(unsigned long& error) {
            if(thread==own)return true;
            if(AttachThreadInput(own,thread,TRUE))return true;
            error=GetLastError();return false;
        }
        void focus_game() {
            SetForegroundWindow(game);SetActiveWindow(game);SetFocus(game);
        }
        bool detach(unsigned long& error) {
            if(thread==own)return true;
            if(AttachThreadInput(own,thread,FALSE))return true;
            error=GetLastError();return false;
        }
        void hide_menu() {if(menu)ShowWindow(menu,SW_HIDE);}
    } handoff{p.window,p.game,p.game_pid};
    // The user's real 0.2.5 trace: hide -> no foreground -> rejected
    // SetForegroundWindow(game) -> desktop app. Transfer while we still own
    // foreground; complete a rejected/incomplete handoff on shared queues.
    // Release this queue's visibility increments before linking/activating the
    // game's input queue. Never install our old cursor over another foreground app.
    while(p.cursor_additions>0) {ShowCursor(FALSE);--p.cursor_additions;}
    if(owned)SetCursor(p.previous_cursor);
    p.previous_cursor=nullptr;
    const auto result=fpv::return_game_focus(handoff,restore_game&&owned);
    // Ask the game's own window procedure to choose its cursor after handoff.
    if(result.ready_after_hide&&GetForegroundWindow()==p.game)
        PostMessageW(p.game,WM_SETCURSOR,WPARAM(p.game),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
    RECT current{};
    if(result.ready_after_hide&&p.clip_restore_valid&&GetClipCursor(&current)&&
       std::memcmp(&current,&p.released_clip,sizeof current)==0)ClipCursor(&p.original_clip);
    p.clip_saved=p.clip_restore_valid=false;p.game=nullptr;p.callback={};p.callback_failed=false;
    return result;
}
bool MenuWindow::hidden_window_test(const Bitmap& bitmap) {
    const auto expect=[](bool ok,const std::string& reason){if(!ok)throw std::runtime_error(reason);};
    auto& p=*impl_;p.capture_submissions=true;p.create();p.origin={0,0};p.resize(bitmap.width+40,bitmap.height+40);update(bitmap);
    DWORD affinity{};
    expect(GetWindowDisplayAffinity(p.window, &affinity) && affinity == WDA_NONE,
           "Menu window must allow normal capture");
    expect(defer_close(true,true,true),"Foreground menu close must defer held input");
    expect(!defer_close(true,true,false),"Released click must permit close");
    expect(!defer_close(true,false,true),"External focus change must not hold a hidden menu open");
    expect(!defer_close(false,true,true),"Non-restoring teardown must not wait for foreground input");
    const auto style=GetWindowLongPtrW(p.window,GWL_EXSTYLE);
    const auto cursor=GetCursor();const auto additions=p.cursor_additions;
    POINT cursor_point{};expect(GetCursorPos(&cursor_point)!=FALSE,"Hidden fixture cursor position query");
    LASTINPUTINFO input_before{sizeof(LASTINPUTINFO)};const bool input_before_valid=GetLastInputInfo(&input_before)!=FALSE;
    for(unsigned cycle=0;cycle<1000;++cycle) {
        ensure_cursor();SendMessageW(p.window,cursor_refresh,0,0);
        SendMessageW(p.window,WM_SETCURSOR,WPARAM(p.window),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
        SendMessageW(p.window,cursor_place,p.input_generation,0);
    }
    expect(GetCursor()==cursor&&p.cursor_additions==additions,
        "Hidden/inactive cursor reconciliation must never alter another app's cursor or its own count");
    for(int initial:{-3,-1,0,2}) {
        int count=initial,kept=0;
        const auto show=[&](bool visible){return count+=visible?1:-1;};
        for(unsigned cycle=0;cycle<1000;++cycle)
            expect(make_cursor_visible(kept,show),"Cursor must become visible without a movement message");
        expect(count==std::max(initial,0)&&kept==std::max(-initial,0),
            "Repeated cursor repair must not accumulate visibility-count increments");
        while(kept-- >0)show(false);
        expect(count==initial,"Closing must restore the original cursor display count exactly");
    }
    for(POINT origin:{POINT{0,0},POINT{-1920,-200},POINT{1800,120}})for(int width:{1280,1281}) {
        const auto position=menu_cursor_position(origin,width,720,1000,640);
        expect(position.x==origin.x+640&&position.y==origin.y+360,
            "Opening cursor must target the menu center on odd widths and negative monitor origins");
    }
    expect(cursor_placement_allowed(true,true,true,7,7,0),"A current opening may center its cursor once");
    expect(!cursor_placement_allowed(false,true,true,7,7,0)&&
        !cursor_placement_allowed(true,false,true,7,7,0)&&
        !cursor_placement_allowed(true,true,false,7,7,0)&&
        !cursor_placement_allowed(true,true,true,6,7,0)&&
        !cursor_placement_allowed(true,true,true,7,7,1),
        "Inactive/foreign/duplicate/old-generation/drag placement must never move the cursor");
    p.cursor_placement_pending=true;
    SendMessageW(p.window,cursor_place,p.input_generation+1,0);
    expect(p.cursor_placement_pending,"An old opening must not clear current placement state");
    SendMessageW(p.window,cursor_place,p.input_generation,0);
    expect(!p.cursor_placement_pending&&GetCursor()==cursor,
        "Inactive current placement must cancel without moving or replacing another app's cursor");
    POINT after_point{};const bool after_valid=GetCursorPos(&after_point)!=FALSE;
    LASTINPUTINFO input_after{sizeof(LASTINPUTINFO)};const bool input_after_valid=GetLastInputInfo(&input_after)!=FALSE;
    expect(after_valid&&after_point.x==cursor_point.x&&after_point.y==cursor_point.y,
        "Hidden queued cursor placement must preserve the physical cursor position; before="+std::to_string(cursor_point.x)+","+std::to_string(cursor_point.y)+
        "; after="+std::to_string(after_point.x)+","+std::to_string(after_point.y)+
        "; lastInputBefore="+(input_before_valid?std::to_string(input_before.dwTime):"unavailable")+
        "; lastInputAfter="+(input_after_valid?std::to_string(input_after.dwTime):"unavailable")+
        "; active="+std::to_string(p.active));
    // Replay the observed orphaned right-Shift window key-down, with no
    // matching window key-up: the global hotkey hook owns that release.
    // These are private hidden-window messages, never physical input.
    const auto right_shift=LPARAM(MapVirtualKeyW(VK_RSHIFT,MAPVK_VK_TO_VSC))<<16;
    const auto left_shift=LPARAM(MapVirtualKeyW(VK_LSHIFT,MAPVK_VK_TO_VSC))<<16;
    for(unsigned cycle=0;cycle<1000;++cycle) {
        SendMessageW(p.window,WM_KEYDOWN,VK_SHIFT,right_shift);
        SendMessageW(p.window,WM_KEYDOWN,VK_SHIFT,right_shift|(LPARAM(1)<<30));
        SendMessageW(p.window,WM_KEYDOWN,VK_INSERT,0);
        SendMessageW(p.window,WM_KEYDOWN,VK_INSERT,LPARAM(1)<<30);
        SendMessageW(p.window,WM_KEYDOWN,VK_ESCAPE,0);
        expect(!held_input(),"Orphaned menu hotkey blocks closing after rapid toggles");
    }
    SendMessageW(p.window,WM_KEYDOWN,VK_SHIFT,left_shift);
    expect(held_input()&&p.keys[VK_LSHIFT]&&!p.keys[VK_SHIFT],"Left Shift remains a real held menu control");
    SendMessageW(p.window,WM_KEYDOWN,VK_SHIFT,right_shift);
    SendMessageW(p.window,WM_KEYUP,VK_SHIFT,right_shift);
    expect(held_input()&&p.keys[VK_LSHIFT],"Right Shift release must not clear held Left Shift");
    SendMessageW(p.window,WM_KEYUP,VK_SHIFT,left_shift);
    expect(!held_input(),"Left Shift release must unblock deferred closing");
    SendMessageW(p.window,WM_KEYDOWN,'W',0);
    SendMessageW(p.window,WM_KEYDOWN,VK_SHIFT,right_shift);
    SendMessageW(p.window,WM_KEYDOWN,VK_INSERT,0);
    SendMessageW(p.window,WM_KEYUP,VK_INSERT,0);
    expect(held_input()&&p.keys['W'],"Menu hotkeys must preserve other held controls");
    SendMessageW(p.window,WM_KEYUP,'W',0);
    expect(!held_input(),"Ordinary key release must unblock deferred closing");
    p.buttons=1;SendMessageW(p.window,WM_KEYDOWN,VK_SHIFT,right_shift);
    expect(held_input(),"Menu hotkeys must preserve a held mouse button");p.buttons=0;
    {
        const auto game=reinterpret_cast<HWND>(uintptr_t(1)),launcher=reinterpret_cast<HWND>(uintptr_t(2)),
            foreign=reinterpret_cast<HWND>(uintptr_t(3));
        expect(input_link_foreground_allowed(game,game,launcher,10,20),"Input link keeps the original foreground game");
        const auto menu=reinterpret_cast<HWND>(uintptr_t(4));
        expect(input_link_foreground_allowed(menu,game,nullptr,20,20,menu),"Already activated exact menu must survive the input-link race");
        expect(!input_link_foreground_allowed(menu,game,nullptr,30,20,menu),"Menu handle with foreign thread must be rejected");
        expect(!input_link_foreground_allowed(foreign,game,nullptr,20,20,menu),"Unrelated own window must remain rejected");
        expect(input_link_foreground_allowed(launcher,game,launcher,20,20),"Input link accepts its known prior active launcher");
        expect(!input_link_foreground_allowed(foreign,game,launcher,30,20),"Input link must not reacquire after foreign foreground");
        expect(!input_link_foreground_allowed(foreign,game,launcher,20,20),"Another own window is not the captured handoff destination");
        expect(!input_link_foreground_allowed(launcher,game,launcher,30,20),"Known handle with foreign thread ownership is rejected");
        expect(!input_link_foreground_allowed(nullptr,game,launcher,0,20),"Input link rejects a missing foreground");
        expect(!input_link_foreground_allowed(launcher,game,nullptr,20,20),"Input link cannot invent a prior active window");
    }
    for(const auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP,WM_RBUTTONDOWN,WM_RBUTTONUP,
                           WM_MBUTTONDOWN,WM_MBUTTONUP,WM_XBUTTONDOWN,WM_XBUTTONUP,WM_MOUSEWHEEL}) {
        expect(!route_allowed(false,true,true,1,message)&&!route_allowed(true,false,true,1,message),"Menu route inactive/foreign foreground");
        expect(!route_allowed(true,true,false,0,message),"Menu route outside window without drag");
        expect(route_allowed(true,true,true,0,message),"Menu route inside own window");
        expect(route_allowed(true,true,false,1,message)==(mouse_up(message)||message==WM_MOUSEMOVE),"Menu route drag release excludes outside clicks/wheel");
        expect(!route_mouse(message,{10,10},0),"Hidden menu must not consume mouse input");
        expect(!consume_after_enqueue(message,false),"Failed enqueue must never consume physical input");
        expect(consume_after_enqueue(message,true)==(message!=WM_MOUSEMOVE),"Physical movement must reach Windows even after successful menu enqueue");
    }
    expect(!route_allowed(true,true,true,1,WM_KEYDOWN),"Menu route rejects unrelated messages");
    p.track_enqueued_button(WM_LBUTTONDOWN,0,false);expect(!p.routed_buttons,"Failed enqueue holds a physical button");
    p.track_enqueued_button(WM_LBUTTONDOWN,0,true);
    expect(!p.buttons&&route_allowed(true,true,false,p.routed_buttons,WM_LBUTTONUP),"Queued down cannot route outside release before the UI catches up");
    p.track_enqueued_button(WM_LBUTTONUP,0,true);expect(!p.routed_buttons,"Queued release leaves held routing state");
    // The disabled, self-owned hook must keep processing its own queue while
    // this UI thread is deliberately not dispatching messages. No input is injected.
    p.start_hook();expect(p.mouse_thread_id!=GetCurrentThreadId(),"Mouse hook shares the UI thread");
    const auto ping=p.hook_pings.load();expect(PostThreadMessageW(p.mouse_thread_id,WM_APP+0x53,0,0)!=FALSE,"Mouse hook ping enqueue");
    Sleep(50);expect(p.hook_pings.load()>ping,"Mouse hook stalls with the UI thread");
    unsigned delivered{};p.callback=[&](const Event&){++delivered;};
    SendMessageW(p.window,routed_pointer,(uint64_t(p.input_generation)<<32)|WM_LBUTTONDOWN,MAKELPARAM(10,10));
    expect(!delivered&&!held_input(),"Inactive menu drops queued clicks");
    p.move_pending=true;
    SendMessageW(p.window,routed_move,(uint64_t(p.input_generation+1)<<32)|WM_MOUSEMOVE,0);
    expect(p.move_pending&&!delivered,"Old menu generation cannot alter current pending movement");
    p.move_pending=false;p.callback={};
    expect(!(style&(WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_LAYERED))&&(style&WS_EX_NOREDIRECTIONBITMAP),"Menu test input/composition styles");
    expect(p.pixels[3]==0,"Menu test transparent corner");
    if(!p.uploaded_pixels_match()) throw std::runtime_error(p.error.empty()?"Menu test full GPU upload":p.error);
    expect(SendMessageW(p.window,WM_NCHITTEST,0,0)==HTCLIENT,"Menu test transparent corner hit region");
    expect(GetClassLongPtrW(p.window,GCLP_HCURSOR)!=0&&!IsWindowVisible(p.window),"Menu test hidden cursor/window");
    Bitmap changed{1,1,std::string("\xff\x64\x32\x80",4)};
    patch(10,10,changed);const auto patched=(size_t((p.height-p.menu_height)/2+10)*p.width+(p.width-p.menu_width)/2+10)*4;
    if(!p.uploaded_pixels_match()) throw std::runtime_error(p.error.empty()?"Menu test patch GPU upload":p.error);
    expect(p.pixels[patched]==25&&p.pixels[patched+1]==50&&p.pixels[patched+2]==128&&p.pixels[patched+3]==128,"Menu test premultiplied patch");
    p.resize(bitmap.width+64,bitmap.height+56);update(bitmap);RECT rect{};GetWindowRect(p.window,&rect);
    if(!p.uploaded_pixels_match()) throw std::runtime_error(p.error.empty()?"Menu test resize GPU upload":p.error);
    expect(rect.right-rect.left==p.width&&rect.bottom-rect.top==p.height,"Menu test resized window bounds");
    expect(SendMessageW(p.window,WM_NCHITTEST,0,MAKELPARAM(rect.right-1,rect.bottom-1))==HTCLIENT,"Menu test resized transparent hit region");
    const auto recovered=p.device_recoveries;
    p.fixture_present_error=DXGI_ERROR_DEVICE_RESET;update(bitmap);
    expect(p.device_recoveries==recovered+1&&p.uploaded_pixels_match(),
        "Menu device reset must rebuild and resubmit retained pixels exactly once");
    p.fixture_present_error = DXGI_ERROR_UNSUPPORTED;
    update(bitmap);
    expect(p.layered_backend && !p.swap && p.uploaded_pixels_match() && !IsWindowVisible(p.window),
        "Unsupported menu composition must preserve pixels in a hidden layered window");
    update(bitmap);
    expect(p.uploaded_pixels_match(), "Layered menu stopped updating after compatibility fallback");
    // Exercise the real callback boundary using only the fixture's hidden HWND.
    p.active=true;p.callback=[](const Event&){throw std::runtime_error("fixture_callback_failure");};
    bool escaped=false;
    try {p.send({Kind::released});}catch(...){escaped=true;}
    p.active=false;
    expect(!escaped&&p.callback_failed&&p.error.find("fixture_callback_failure")!=std::string::npos,
        "A menu callback exception escaped or lost its diagnostic");
    close(false);expect(!p.mouse_thread.joinable(),"Menu close leaves the mouse hook thread running");return true;
}
}
